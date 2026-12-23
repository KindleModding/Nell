/*
 * k1simhc.c - simulated ISP1761 device controller, with a PC's USB port on the
 * other end. For testing only. The host half follows dummy_hcd.c (GPL).
 *
 * The chip model covers what pdc.c uses. Interrupts are delivered at once, with
 * interrupts off. Things a real chip would not forgive are reported with "SIM-BUG".
 * Module parameters: cable (0/1, writable), fullspeed (PC port without high speed), cpuoff (0/1, writable):
 * the Kindle's processor is off, as in deep sleep, but the chip isn't. An interrupt raised meanwhile is lost, and
 * as the driver waits for an edge, it gets no other until the chip's line has gone away and come back.
 */
#include <linux/config.h>
#include <linux/module.h>
#include <linux/moduleparam.h>
#include <linux/kernel.h>
#include <linux/delay.h>
#include <linux/slab.h>
#include <linux/timer.h>
#include <linux/list.h>
#include <linux/interrupt.h>
#include <linux/usb.h>
#include <linux/usb_ch9.h>
#include <linux/usb_gadget.h>
#include <linux/device.h>
#include "../core/hcd.h"
#include "../core/hub.h"
#include "pdc_types.h"

static int cable, fullspeed, cpuoff;
module_param(cable, int, 0644);
module_param(fullspeed, int, 0644);
module_param(cpuoff, int, 0644);
static int bugs, events, naks;
module_param(bugs, int, 0444);
module_param(events, int, 0444);

#define BUG_NOTE(fmt, a...) do { bugs++; printk(KERN_ERR "SIM-BUG: " fmt "\n", ## a); } while (0)

/* ---- the chip ---- */
#define NEP 17			/* index 0-15 as in EP0RX..EP7TX, 16 is SETUP */
static struct chip {
	u32 ints, inten, otg;
	u16 addr, mode, intcfg, scratch, dmaidx, dmacfg;
	int idx, locked, asleep, vbus;
	struct { u8 buf[516]; int len, pos, full, stall, ack; u16 type, maxp; } ep[NEP];
} c;
static irqreturn_t (*isr)(int, void *, struct pt_regs *);
static void *isr_data;
static int stuck, in_isr;

static void raise(u32 bits)
{
	c.ints |= bits;
	if (isr && !c.asleep && (c.ints & (c.inten | IE_BRST)) && (c.mode & MODE_GLINTENA || bits & IE_VBUS)) {
		if (cpuoff && !stuck) { stuck = 1; printk(KERN_INFO "sim: interrupt %x lost\n", c.ints); }
		if (stuck) return;
		in_isr++;
		isr(3, isr_data, NULL);
		in_isr--;
	}
}
static void line_changed(void)	/* after a register write */
{
	if (!(c.mode & MODE_GLINTENA) || !(c.ints & (c.inten | IE_BRST))) stuck = 0;
}
static void clear_ep(int i) { c.ep[i].len = c.ep[i].pos = c.ep[i].full = 0; }
static void chip_reset(void)
{
	int i;
	for (i = 0; i < NEP; i++) { clear_ep(i); c.ep[i].stall = c.ep[i].ack = c.ep[i].type = 0; }
	c.addr = 0;
}
static int ep_on(int i) { return i < 2 || i == 16 || (c.ep[i].type & EP_TYP_ENABLE); }

u32 k1sim_read(unsigned reg, int size)
{
	int i = c.idx; u32 v = 0;

	if (reg >= 0x400) { BUG_NOTE("read of %x", reg); return 0; }
	if (c.asleep) { c.asleep = 0; c.locked = 1; return 0; }
	switch (reg) {
	case DC_ADDRESS_REG: return c.addr;
	case DC_MAX_PKT_SIZE_REG: return c.ep[i].maxp;
	case DC_EP_TYPE_REG: return c.ep[i].type;
	case DC_MODE_REG: return c.mode | (c.vbus ? MODE_VBUSSTAT : 0);
	case DC_INTR_ENABLE_REG: return c.inten;
	case DC_INTERRUPT_REG: return c.ints;
	case DC_BUFFER_LENGTH_REG:
		return (c.ep[i].len - c.ep[i].pos) | (size == 4 ? c.ep[i].full << 16 : 0);
	case DC_BUFFER_STATUS_REG: return c.ep[i].full;
	case DC_CTRLFN_REG: return c.ep[i].stall;
	case DC_EP_INDEX_REG: return i == 16 ? EP0SETUP : i;
	case DC_SCRATCH_REG: return c.scratch;
	case DC_CHIP_ID_REG: return 0x00158210;
	case OTG_CONTROL_REG: return c.otg;
	case DC_DATAPORT_REG:
		if (size != 4) BUG_NOTE("16-bit data read");
		if (!c.ep[i].full || (i & 1 && i < 16)) { BUG_NOTE("read from empty endpoint %d", i); return 0; }
		memcpy(&v, c.ep[i].buf + c.ep[i].pos, 4);
		c.ep[i].pos += 4;
		if (c.ep[i].pos >= c.ep[i].len) clear_ep(i);
		return v;
	}
	return 0;
}
void k1sim_write(unsigned reg, u32 val, int size)
{
	int i = c.idx;

	if (reg >= 0x400) { BUG_NOTE("write to %x", reg); return; }
	if (reg == DC_UNLOCK_DEVICE_REG) { if (val == 0xAA37) c.locked = 0; return; }
	if (c.asleep || c.locked) {
		if (reg < 0x300) { printk(KERN_INFO "sim: write %x to %x ignored, chip asleep\n", val, reg); return; }
	}
	switch (reg) {
	case DC_ADDRESS_REG: c.addr = val; break;
	case DC_MAX_PKT_SIZE_REG: c.ep[i].maxp = val; break;
	case DC_EP_TYPE_REG: c.ep[i].type = val; if (!(val & EP_TYP_ENABLE)) clear_ep(i); break;
	case DC_MODE_REG:
		if (val & MODE_SFRESET) { chip_reset(); c.ints = 0; c.inten = 0; }
		if (c.mode & MODE_GOSUSP && !(val & MODE_GOSUSP)) c.asleep = 1;
		i = c.mode;
		c.mode = val & ~MODE_SFRESET;
		line_changed();
		if (!in_isr && !(i & MODE_GLINTENA) && c.mode & MODE_GLINTENA) raise(0);
		break;
	case DC_INTR_CONFIG_REG: c.intcfg = val; break;
	case DC_INTR_ENABLE_REG: c.inten = val; line_changed(); break;
	case DC_INTERRUPT_REG: c.ints &= ~val; line_changed(); break;
	case DC_EP_INDEX_REG:
		if (val != EP0SETUP && val > 15) BUG_NOTE("endpoint index %x", val);
		c.idx = val == EP0SETUP ? 16 : val & 15; break;
	case DC_BUFFER_LENGTH_REG:
		if (i & 1) {
			if (!ep_on(i)) break;
			if (c.ep[i].full) BUG_NOTE("endpoint %d written while full", i);
			if (val > 512) BUG_NOTE("length %d", val);
			clear_ep(i); c.ep[i].len = val;
			if (val == 0) c.ep[i].full = 1;
		}
		break;
	case DC_DATAPORT_REG:
		if (size != 4) BUG_NOTE("16-bit data write");
		if (!(i & 1) || !ep_on(i) || c.ep[i].full) { BUG_NOTE("write to endpoint %d (full %d)", i, c.ep[i].full); break; }
		memcpy(c.ep[i].buf + c.ep[i].pos, &val, 4); c.ep[i].pos += 4;
		if (c.ep[i].pos >= c.ep[i].len) { c.ep[i].full = 1; c.ep[i].pos = 0; }
		break;
	case DC_CTRLFN_REG:
		c.ep[i].stall = val & CNTRLFN_STALL;
		if (val & CNTRLFN_STATUS_EM_ACK) c.ep[i].ack = 1;
		if (val & CNTRLFN_CLBUF) clear_ep(i);
		break;
	case DC_SCRATCH_REG: c.scratch = val; break;
	case OTG_CONTROL_REG:	/* low half sets bits, high half clears them */
		c.otg = (c.otg | (val & 0xffff)) & ~(val >> 16); break;
	}
}
void k1sim_set_isr(irqreturn_t (*f)(int, void *, struct pt_regs *), void *data) { isr = f; isr_data = data; }
void k1sim_event(int code) { events++; printk(KERN_INFO "SIM-EVENT %#x to the Kindle's interface\n", code); }
EXPORT_SYMBOL(k1sim_read); EXPORT_SYMBOL(k1sim_write);
EXPORT_SYMBOL(k1sim_set_isr); EXPORT_SYMBOL(k1sim_event);

/* ---- the PC's port ---- */
static struct {
	struct usb_hcd hcd;
	struct platform_device pdev;
	struct timer_list timer;
	u32 port;
	unsigned long reset_end;
	struct usb_device *udev;
	int connected, stage;		/* control stage: 0 setup, 1 data, 2 status */
} h;
#define PORT(x) (1 << USB_PORT_FEAT_##x)

static void set_status(struct urb *u, int st) { if (u->status == -EINPROGRESS) u->status = st; }

/* One packet from the gadget. Returns its length, -EAGAIN (NAK) or -EPIPE. */
static int pkt_in(int i, u8 *to, int room)
{
	int n;
	if (c.ep[i].stall) return -EPIPE;
	if (!ep_on(i) || !c.ep[i].full) { naks++; return -EAGAIN; }
	n = c.ep[i].len;
	if (n > room) { BUG_NOTE("%d bytes sent, room for %d", n, room); return -EOVERFLOW; }
	memcpy(to, c.ep[i].buf, n); clear_ep(i);
	raise(1 << (10 + i));
	return n;
}
static int pkt_out(int i, const u8 *from, int n)
{
	if (c.ep[i].stall) return -EPIPE;
	if (!ep_on(i) || c.ep[i].full) { naks++; return -EAGAIN; }
	memcpy(c.ep[i].buf, from, n); c.ep[i].len = n; c.ep[i].pos = 0; c.ep[i].full = 1;
	raise(i == 16 ? IE_EP0SETUP : 1 << (10 + i));
	return n;
}

static int run_urb(struct urb *u)	/* true if something moved */
{
	int ep = usb_pipeendpoint(u->pipe), in = usb_pipein(u->pipe), n, len;
	int left = u->transfer_buffer_length - u->actual_length;
	u8 *p = (u8 *) u->transfer_buffer + u->actual_length;

	/* A new address counts from the next transfer, so a control transfer under way goes on. */
	if (!h.connected || !(h.port & PORT(ENABLE)) || !(c.addr & 0x80) ||
	    ((c.addr & 0x7f) != usb_pipedevice(u->pipe) &&
	     (usb_pipetype(u->pipe) != PIPE_CONTROL || u->error_count))) {
		set_status(u, -ETIMEDOUT); return 1;
	}
	if (usb_pipetype(u->pipe) == PIPE_CONTROL) {
		struct usb_ctrlrequest *r = (void *) u->setup_packet;
		if (u->error_count) { h.stage = 0; u->error_count = 0; }
		in = r->bRequestType & 0x80 && r->wLength;
		if (h.stage == 0) {
			clear_ep(0); clear_ep(1); clear_ep(16);
			c.ep[0].stall = c.ep[1].stall = c.ep[0].ack = c.ep[1].ack = 0;
			h.stage = in ? 1 : 2;
			if (!in && r->wLength) BUG_NOTE("control OUT data, pdc.c can't do that");
			pkt_out(16, (u8 *) r, 8);
			return 1;
		}
		if (h.stage == 1) {
			n = pkt_in(1, p, left);
			if (n == -EAGAIN) return 0;
			if (n < 0) { set_status(u, n); return 1; }
			u->actual_length += n;
			if (n < 64 || u->actual_length == u->transfer_buffer_length) h.stage = 2;
			return 1;
		}
		if (in) { pkt_out(0, NULL, 0); clear_ep(0); set_status(u, 0); return 1; }
		if (c.ep[1].stall) { set_status(u, -EPIPE); return 1; }
		if (c.ep[1].ack) { c.ep[1].ack = 0; set_status(u, 0); return 1; }
		n = pkt_in(1, NULL, 0);
		if (n == 0) { set_status(u, 0); return 1; }
		return 0;
	}
	len = usb_maxpacket(u->dev, u->pipe, !in);
	if (in) {
		if (ep != 1) { set_status(u, -EPIPE); return 1; }
		n = pkt_in(3, p, left);
		if (n == -EAGAIN) return 0;
		if (n < 0) { set_status(u, n); return 1; }
		u->actual_length += n;
		if (n < len || u->actual_length == u->transfer_buffer_length) set_status(u, 0);
	} else {
		if (ep != 2) { set_status(u, -EPIPE); return 1; }
		n = min(left, len);
		n = pkt_out(4, p, n);
		if (n == -EAGAIN) return 0;
		if (n < 0) { set_status(u, n); return 1; }
		u->actual_length += n;
		if (u->actual_length == u->transfer_buffer_length && (n < len || !(u->transfer_flags & URB_ZERO_PACKET)))
			set_status(u, 0);
	}
	return 1;
}

static void sim_timer(unsigned long x)
{
	unsigned long flags;
	struct urb *u;
	struct hcd_dev *hd;
	int budget = 60, moved, seen, on;

	local_irq_save(flags);
	if (!!cable != c.vbus) {
		c.vbus = !!cable;
		printk(KERN_INFO "sim: cable %s\n", cable ? "in" : "out");
		if (cable) { if (c.asleep) { c.asleep = 0; c.locked = 1; } raise(IE_VBUS); }
	}
	on = c.vbus && (c.otg & 1);
	if (on != h.connected) {
		h.connected = on;
		printk(KERN_INFO "sim: PC sees the device %s\n", on ? "appear" : "go");
		h.port |= PORT(C_CONNECTION);
		if (on) h.port |= PORT(CONNECTION); else h.port &= ~(PORT(CONNECTION) | PORT(ENABLE) | USB_PORT_STAT_HIGH_SPEED);
	}
	do {
		moved = 0; seen = 0;
restart:
		if (!h.udev) break;
		hd = h.udev->hcpriv;
		list_for_each_entry(u, &hd->urb_list, urb_list) {
			int id = usb_pipetype(u->pipe) == PIPE_CONTROL ? 1 : usb_pipein(u->pipe) ? 2 : 4;
			if (u->status == -EINPROGRESS) {
				if (seen & id) continue;
				seen |= id;
				moved |= run_urb(u);
			}
			if (u->status != -EINPROGRESS) {
				u->hcpriv = NULL;
				usb_hcd_giveback_urb(&h.hcd, u, NULL);
				if (list_empty(&hd->urb_list)) { usb_put_dev(h.udev); h.udev = NULL; }
				goto restart;
			}
		}
	} while (moved && --budget);
	mod_timer(&h.timer, jiffies + 1);
	local_irq_restore(flags);
}

static int sim_enqueue(struct usb_hcd *hcd, struct urb *u, int fl)
{
	unsigned long flags;
	local_irq_save(flags);
	if (!h.udev) h.udev = usb_get_dev(u->dev);
	u->hcpriv = &h;
	if (usb_pipetype(u->pipe) == PIPE_CONTROL) u->error_count = 1;
	local_irq_restore(flags);
	return 0;
}
static int sim_dequeue(struct usb_hcd *hcd, struct urb *u) { return 0; }
static int sim_frame(struct usb_hcd *hcd) { return jiffies; }

static int sim_hub_status(struct usb_hcd *hcd, char *buf)
{
	if (!(h.port & 0xffff0000)) return 0;
	*buf = 2; return 1;
}
static int sim_hub_control(struct usb_hcd *hcd, u16 req, u16 val, u16 idx, char *buf, u16 len)
{
	unsigned long flags;
	int ret = 0;

	local_irq_save(flags);
	switch (req) {
	case ClearHubFeature: break;
	case ClearPortFeature: h.port &= ~(1 << val); break;
	case GetHubDescriptor: {
		struct usb_hub_descriptor *d = (void *) buf;
		memset(d, 0, sizeof *d); d->bDescriptorType = 0x29; d->bDescLength = 9;
		d->wHubCharacteristics = 1; d->bNbrPorts = 1; d->bitmap[0] = d->bitmap[1] = 0xff; break; }
	case GetHubStatus: *(u32 *) buf = 0; break;
	case GetPortStatus:
		if (h.port & PORT(RESET) && time_after(jiffies, h.reset_end)) {
			h.port = (h.port | PORT(C_RESET)) & ~PORT(RESET);
			if (h.connected) {
				h.port |= PORT(ENABLE) | (fullspeed ? 0 : USB_PORT_STAT_HIGH_SPEED);
				c.addr = 0; c.inten = IE_BRST;
				raise(IE_BRST | (fullspeed ? 0 : IE_HS_STA));
			}
		}
		*(u32 *) buf = h.port; break;
	case SetPortFeature:
		if (val == USB_PORT_FEAT_RESET) { h.port &= ~(PORT(ENABLE) | USB_PORT_STAT_HIGH_SPEED); h.reset_end = jiffies + HZ / 20; }
		h.port |= 1 << val; break;
	default: ret = -EPIPE;
	}
	local_irq_restore(flags);
	return ret;
}

static struct hc_driver sim_hc = {
	.description = "k1sim", .flags = HCD_USB2,
	.urb_enqueue = sim_enqueue, .urb_dequeue = sim_dequeue,
	.get_frame_number = sim_frame, .hub_status_data = sim_hub_status, .hub_control = sim_hub_control,
};
static struct device_driver sim_driver = { .name = "k1sim", .bus = &platform_bus_type };
static void sim_release(struct device *d) { }

static int __init sim_init(void)
{
	struct usb_bus *bus = hcd_to_bus(&h.hcd);
	struct usb_device *root;
	int err;

	c.locked = 1;
	if ((err = driver_register(&sim_driver))) return err;
	h.pdev.name = "k1simhc"; h.pdev.dev.driver = &sim_driver; h.pdev.dev.release = sim_release;
	if ((err = platform_device_register(&h.pdev))) return err;
	h.hcd.self.controller = &h.pdev.dev;
	h.hcd.driver = &sim_hc; h.hcd.description = "k1sim"; h.hcd.product_desc = "Simulated PC port";
	bus->bus_name = h.pdev.dev.bus_id;
	usb_bus_init(bus); bus->op = &usb_hcd_operations; bus->hcpriv = &h.hcd;
	if ((err = hcd_buffer_create(&h.hcd))) return err;
	INIT_LIST_HEAD(&h.hcd.dev_list);
	usb_register_bus(bus);
	h.port = PORT(POWER);
	h.hcd.state = USB_STATE_RUNNING;
	init_timer(&h.timer); h.timer.function = sim_timer; mod_timer(&h.timer, jiffies + 1);
	root = usb_alloc_dev(NULL, bus, 0);
	root->speed = USB_SPEED_HIGH;
	return hcd_register_root(root, &h.hcd);
}
module_init(sim_init);	/* can't be unloaded */
MODULE_LICENSE("GPL");
