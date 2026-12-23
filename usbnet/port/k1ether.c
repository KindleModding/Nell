/*
 * k1ether.c - USB network (CDC Ethernet) gadget for the first Kindle.
 *
 * Runs on Amazon's own, unmodified pdc.ko (ISP1761 device controller).
 * Structure after Gadget Zero and the Ethernet gadget by David Brownell.
 * License: GPL v2.
 *
 * What is special about pdc.ko, and what is done about it here:
 *  - It has one bulk IN and one bulk OUT endpoint. CDC Ethernet's third
 *    (interrupt) endpoint is optional, so it is left out.
 *  - Choosing configuration 1 makes it send a "USB plugged in" event, and the
 *    Kindle goes into USB drive mode. Any other number is passed on to us
 *    without the event. So our only configuration is number 2.
 *  - It never sends zero-length packets: frames are padded by a byte instead.
 *  - It copies 32-bit words, so buffers must be word aligned: frames are copied.
 *  - It writes to an OUT endpoint if a request is queued from a completion
 *    while no other request is waiting and the host then clears a halt. So
 *    several OUT requests are kept queued.
 *  - The power manager resets the controller whenever the interface goes idle.
 *    suspend_enabled in its data turns that off while we are loaded.
 *  - When the cable goes, a timer of pdc.ko sends a "USB removed" event, which can
 *    make the Kindle check and mount a drive that is in use. While we are loaded
 *    that timer runs vbus_check() below: the same steps without the event.
 *  - It swaps the last 1 to 3 bytes of a packet whose length isn't a multiple
 *    of 4. USB drives never notice (their only such packet ends in zeros), but
 *    it ruins most network frames. While we are loaded, the one instruction
 *    that does it is replaced by a no-op; see fix_tail().
 *  - It waits for the interrupt line to change. In deep sleep the processor is off but the
 *    chip isn't: a packet from the PC raises the line unseen, it stays that way, and nothing
 *    would ever arrive again. vbus_check() looks for that; see missed_interrupt().
 *  - Unloading leaves the pull-up on, so the PC wouldn't notice. We drop it.
 */
#include <linux/config.h>
#include <linux/module.h>
#include <linux/moduleparam.h>
#include <linux/kernel.h>
#include <linux/delay.h>
#include <linux/slab.h>
#include <linux/init.h>
#include <linux/timer.h>
#include <linux/list.h>
#include <linux/interrupt.h>
#include <linux/device.h>
#include <linux/netdevice.h>
#include <linux/etherdevice.h>
#include <asm/io.h>
#include <asm/irq.h>
#include <asm/cacheflush.h>
#include <asm/arch/hardware.h>
#include <asm/arch/pxa-regs.h>
#include <linux/usb_ch9.h>
#include <linux/usb_gadget.h>
#ifdef K1_SIM
#include "k1sim.h"
#endif

/* Only the types and register names are wanted from pdc.h, not its static prototypes. */
#include "pdc_types.h"

#define VENDOR_ID	0x0525		/* NetChip, as used by Linux gadgets */
#define PRODUCT_ID	0xa4a1		/* "Linux-USB Ethernet Gadget" */
#define CONFIG_NUMBER	2		/* not 1, see above */

/* CDC Ethernet, from the USB CDC specification 1.1 (this kernel has no usb_cdc.h). */
#define USB_DT_CS_INTERFACE			0x24
#define USB_CDC_SUBCLASS_ETHERNET		0x06
#define USB_CDC_HEADER_TYPE			0x00
#define USB_CDC_UNION_TYPE			0x06
#define USB_CDC_ETHERNET_TYPE			0x0f
#define USB_CDC_SET_ETHERNET_PACKET_FILTER	0x43
struct usb_cdc_header_desc {
	u8 bLength, bDescriptorType, bDescriptorSubType;
	u16 bcdCDC;
} __attribute__ ((packed));
struct usb_cdc_union_desc {
	u8 bLength, bDescriptorType, bDescriptorSubType, bMasterInterface0, bSlaveInterface0;
} __attribute__ ((packed));
struct usb_cdc_ether_desc {
	u8 bLength, bDescriptorType, bDescriptorSubType, iMACAddress;
	u32 bmEthernetStatistics;
	u16 wMaxSegmentSize, wNumberMCFilters;
	u8 bNumberPowerFilters;
} __attribute__ ((packed));

#define TX_REQS		4
#define RX_REQS		4
#define BUF_SIZE	1536		/* a whole number of packets, 64 or 512 */
#define EP0_BUF		256

static char *dev_addr = "02:4b:31:00:00:01";
module_param(dev_addr, charp, 0444);
MODULE_PARM_DESC(dev_addr, "Ethernet address of the Kindle");
static char *host_addr = "02:4b:31:00:00:02";
module_param(host_addr, charp, 0444);
MODULE_PARM_DESC(host_addr, "Ethernet address given to the PC");

static int fix = 1;
module_param(fix, int, 0444);
MODULE_PARM_DESC(fix, "1: correct pdc.ko's handling of odd packet lengths (default), 0: leave it");

static int missed;
module_param(missed, int, 0444);
MODULE_PARM_DESC(missed, "how often missed_interrupt() stepped in (only to read)");

struct k1dev {
	spinlock_t		lock;
	struct usb_gadget	*gadget;
	struct usb_request	*ep0req;
	struct usb_ep		*in, *out;
	struct usb_request	*tx[TX_REQS], *rx[RX_REQS];
	struct usb_request	*tx_free[TX_REQS];
	int			tx_nfree;
	int			config;		/* 0 or CONFIG_NUMBER */
	int			running;	/* data interface is on */
	int			ep_on;
	int			registered;
	int			old_suspend;
	void			(*old_vbus_check)(unsigned long);
	u32			*tail_insn;	/* the instruction we replaced, or NULL */
	struct net_device	*net;
	struct net_device_stats	stats;
};
static struct k1dev k1;
static u8 host_mac[ETH_ALEN];
static char host_mac_str[13];

/* ---- descriptors ---- */

enum { STR_MANUFACTURER = 1, STR_PRODUCT, STR_MAC, STR_CONFIG };

/* Lengths matter: pdc.ko can't end a transfer that is a multiple of 64 bytes and
   shorter than asked for, so no string may have 31 characters. */
static struct usb_string strings_en[] = {
	{ STR_MANUFACTURER,	"Kindle homebrew" },
	{ STR_PRODUCT,		"Kindle 1 USB network" },
	{ STR_MAC,		host_mac_str },
	{ STR_CONFIG,		"CDC Ethernet" },
	{ }
};
static struct usb_gadget_strings stringtab = { .language = 0x0409, .strings = strings_en };

static struct usb_device_descriptor device_desc = {
	.bLength =		sizeof device_desc,
	.bDescriptorType =	USB_DT_DEVICE,
	.bcdUSB =		__constant_cpu_to_le16(0x0200),
	.bDeviceClass =		USB_CLASS_COMM,
	.bMaxPacketSize0 =	64,
	.idVendor =		__constant_cpu_to_le16(VENDOR_ID),
	.idProduct =		__constant_cpu_to_le16(PRODUCT_ID),
	.bcdDevice =		__constant_cpu_to_le16(0x0100),
	.iManufacturer =	STR_MANUFACTURER,
	.iProduct =		STR_PRODUCT,
	.bNumConfigurations =	1,
};
static struct usb_qualifier_descriptor qualifier_desc = {
	.bLength =		sizeof qualifier_desc,
	.bDescriptorType =	USB_DT_DEVICE_QUALIFIER,
	.bcdUSB =		__constant_cpu_to_le16(0x0200),
	.bDeviceClass =		USB_CLASS_COMM,
	.bMaxPacketSize0 =	64,
	.bNumConfigurations =	1,
};
static struct usb_config_descriptor config_desc = {
	.bLength =		sizeof config_desc,
	.bDescriptorType =	USB_DT_CONFIG,
	.bNumInterfaces =	2,
	.bConfigurationValue =	CONFIG_NUMBER,
	.iConfiguration =	STR_CONFIG,
	.bmAttributes =		USB_CONFIG_ATT_ONE | USB_CONFIG_ATT_SELFPOWER,
	.bMaxPower =		100 / 2,
};
static struct usb_interface_descriptor control_intf = {
	.bLength =		sizeof control_intf,
	.bDescriptorType =	USB_DT_INTERFACE,
	.bInterfaceNumber =	0,
	.bInterfaceClass =	USB_CLASS_COMM,
	.bInterfaceSubClass =	USB_CDC_SUBCLASS_ETHERNET,
};
static struct usb_cdc_header_desc header_desc = {
	.bLength =		sizeof header_desc,
	.bDescriptorType =	USB_DT_CS_INTERFACE,
	.bDescriptorSubType =	USB_CDC_HEADER_TYPE,
	.bcdCDC =		__constant_cpu_to_le16(0x0110),
};
static struct usb_cdc_union_desc union_desc = {
	.bLength =		sizeof union_desc,
	.bDescriptorType =	USB_DT_CS_INTERFACE,
	.bDescriptorSubType =	USB_CDC_UNION_TYPE,
	.bMasterInterface0 =	0,
	.bSlaveInterface0 =	1,
};
static struct usb_cdc_ether_desc ether_desc = {
	.bLength =		sizeof ether_desc,
	.bDescriptorType =	USB_DT_CS_INTERFACE,
	.bDescriptorSubType =	USB_CDC_ETHERNET_TYPE,
	.iMACAddress =		STR_MAC,
	.wMaxSegmentSize =	__constant_cpu_to_le16(ETH_FRAME_LEN),
};
static struct usb_interface_descriptor data_off_intf = {
	.bLength =		sizeof data_off_intf,
	.bDescriptorType =	USB_DT_INTERFACE,
	.bInterfaceNumber =	1,
	.bAlternateSetting =	0,
	.bInterfaceClass =	USB_CLASS_CDC_DATA,
};
static struct usb_interface_descriptor data_on_intf = {
	.bLength =		sizeof data_on_intf,
	.bDescriptorType =	USB_DT_INTERFACE,
	.bInterfaceNumber =	1,
	.bAlternateSetting =	1,
	.bNumEndpoints =	2,
	.bInterfaceClass =	USB_CLASS_CDC_DATA,
};

#define BULK(name, addr, size)						\
static struct usb_endpoint_descriptor name = {				\
	.bLength =		USB_DT_ENDPOINT_SIZE,			\
	.bDescriptorType =	USB_DT_ENDPOINT,			\
	.bEndpointAddress =	addr,					\
	.bmAttributes =		USB_ENDPOINT_XFER_BULK,			\
	.wMaxPacketSize =	__constant_cpu_to_le16(size),		\
}
BULK(fs_in,  USB_DIR_IN | 1, 64);	/* the addresses are fixed in pdc.ko */
BULK(fs_out, USB_DIR_OUT | 2, 64);
BULK(hs_in,  USB_DIR_IN | 1, 512);
BULK(hs_out, USB_DIR_OUT | 2, 512);

#define FUNCTION(name, epin, epout)					\
static const struct usb_descriptor_header *name[] = {			\
	(struct usb_descriptor_header *) &control_intf,			\
	(struct usb_descriptor_header *) &header_desc,			\
	(struct usb_descriptor_header *) &union_desc,			\
	(struct usb_descriptor_header *) &ether_desc,			\
	(struct usb_descriptor_header *) &data_off_intf,		\
	(struct usb_descriptor_header *) &data_on_intf,			\
	(struct usb_descriptor_header *) &epin,				\
	(struct usb_descriptor_header *) &epout,			\
	NULL,								\
}
FUNCTION(fs_function, fs_in, fs_out);
FUNCTION(hs_function, hs_in, hs_out);

/* ---- pdc.ko's private data ---- */

/* The gadget we are given is the first member of pdc.ko's own structure. */
static struct pdc_globals *pdc_of(struct usb_gadget *g)
{
	struct pdc_globals *p = container_of(g, struct pdc_globals, gadget);

	/* A wrong layout must never be written to. */
	if (p->base_address == NULL || p->ep[0].dev != p || p->ep[1].dev != p ||
	    p->ep[2].dev != p || p->ep[1].ep_index != EP1TX ||
	    p->ep[2].ep_index != EP2RX || p->suspend_enabled > 1)
		return NULL;
	return p;
}

/*
 * pdc_read_ep() reads the end of a packet as a 32-bit word w and then stores its bytes, lowest first,
 * but turns w around before that. These are the six instructions that do so; the last one puts the
 * result in r0, where w already was, so without it the bytes come out in the right order.
 */
static const u32 tail_code[] = {
	0xe2003cff,	/* and r3, r0, #0xff00     */
	0xe20028ff,	/* and r2, r0, #0xff0000   */
	0xe1a03403,	/* mov r3, r3, lsl #8      */
	0xe1833c00,	/* orr r3, r3, r0, lsl #24 */
	0xe1833422,	/* orr r3, r3, r2, lsr #8  */
	0xe1830c20,	/* orr r0, r3, r0, lsr #24 */
};
#define TAIL_LAST	(ARRAY_SIZE(tail_code) - 1)
#define ARM_NOP		0xe1a00000	/* mov r0, r0 */
#define QUEUE_OFFSET	0xce4		/* pdc_ep_queue() from the start of pdc.ko's code */

static void set_insn(u32 *where, u32 insn)
{
	unsigned long flags;

	local_irq_save(flags);
	*where = insn;
	flush_icache_range((unsigned long) where, (unsigned long) (where + 1));
	local_irq_restore(flags);
}

static int fix_tail(struct k1dev *d, struct usb_ep *ep)
{
	u32 *end = (u32 *) ep->ops->queue, *p, *found = NULL;

	for (p = end - QUEUE_OFFSET / 4; p < end - TAIL_LAST; p++)
		if (memcmp(p, tail_code, sizeof tail_code) == 0) {
			if (found)
				return -ENODEV;
			found = p;
		}
	if (!found)
		return -ENODEV;
	d->tail_insn = found + TAIL_LAST;
	set_insn(d->tail_insn, ARM_NOP);
	return 0;
}
static void unfix_tail(struct k1dev *d)
{
	if (d->tail_insn)
		set_insn(d->tail_insn, tail_code[TAIL_LAST]);
	d->tail_insn = NULL;
}

/* The controller is usually asleep when we are loaded. Same steps as pdc.ko's own. */
static void wake_controller(struct pdc_globals *p)
{
	readl(p->base_address + DC_MODE_REG);
	mdelay(3);
	writel(0xAA37, p->base_address + DC_UNLOCK_DEVICE_REG);
	readl(p->base_address + DC_MODE_REG);
	writel(MODE_SFRESET, p->base_address + DC_MODE_REG);
	mdelay(2);
	writel(0, p->base_address + DC_MODE_REG);
	mdelay(5);
	p->controller_suspended = 0;
}

/* ---- data ---- */

static void tx_complete(struct usb_ep *ep, struct usb_request *req)
{
	struct k1dev *d = &k1;
	unsigned long flags;

	spin_lock_irqsave(&d->lock, flags);
	if (req->status == 0) {
		d->stats.tx_packets++;
		d->stats.tx_bytes += req->actual;
	} else
		d->stats.tx_errors++;
	d->tx_free[d->tx_nfree++] = req;
	if (d->running)
		netif_wake_queue(d->net);
	spin_unlock_irqrestore(&d->lock, flags);
}

static int k1_xmit(struct sk_buff *skb, struct net_device *net)
{
	struct k1dev *d = &k1;
	struct usb_request *req;
	unsigned long flags;
	unsigned len = skb->len;

	spin_lock_irqsave(&d->lock, flags);
	if (!d->running || len > ETH_FRAME_LEN) {
		d->stats.tx_dropped++;
		spin_unlock_irqrestore(&d->lock, flags);
		dev_kfree_skb_any(skb);
		return 0;
	}
	if (d->tx_nfree == 0) {
		netif_stop_queue(net);
		spin_unlock_irqrestore(&d->lock, flags);
		return 1;
	}
	req = d->tx_free[--d->tx_nfree];
	if (d->tx_nfree == 0)
		netif_stop_queue(net);
	spin_unlock_irqrestore(&d->lock, flags);

	memcpy(req->buf, skb->data, len);
	dev_kfree_skb_any(skb);
	net->trans_start = jiffies;
	if (len % d->in->maxpacket == 0)
		((u8 *) req->buf)[len++] = 0;
	req->length = len;
	req->complete = tx_complete;

	if (usb_ep_queue(d->in, req, GFP_ATOMIC)) {
		spin_lock_irqsave(&d->lock, flags);
		d->stats.tx_dropped++;
		d->tx_free[d->tx_nfree++] = req;
		if (d->running)
			netif_wake_queue(net);
		spin_unlock_irqrestore(&d->lock, flags);
	}
	return 0;
}

static void rx_complete(struct usb_ep *ep, struct usb_request *req)
{
	struct k1dev *d = &k1;
	struct sk_buff *skb;

	if (req->status)
		return;			/* switched off; queued again by data_on() */

	if (req->actual < ETH_HLEN || req->actual > ETH_FRAME_LEN + 1) {
		d->stats.rx_errors++;
		d->stats.rx_length_errors++;
	} else if ((skb = dev_alloc_skb(req->actual + 2)) == NULL) {
		d->stats.rx_dropped++;
	} else {
		skb_reserve(skb, 2);	/* aligns the IP header */
		memcpy(skb_put(skb, req->actual), req->buf, req->actual);
		skb->dev = d->net;
		skb->protocol = eth_type_trans(skb, d->net);
		d->stats.rx_packets++;
		d->stats.rx_bytes += req->actual;
		d->net->last_rx = jiffies;
		netif_rx(skb);
	}
	if (d->running)
		usb_ep_queue(ep, req, GFP_ATOMIC);
}

/* data_on/data_off run from the USB interrupt, or with interrupts off. */

static void data_off(struct k1dev *d)
{
	unsigned long flags;

	spin_lock_irqsave(&d->lock, flags);
	d->running = 0;
	spin_unlock_irqrestore(&d->lock, flags);
	if (d->registered) {
		netif_carrier_off(d->net);
		netif_stop_queue(d->net);
	}
	if (d->ep_on) {
		d->ep_on = 0;
		usb_ep_disable(d->in);	/* gives back all requests */
		usb_ep_disable(d->out);
	}
}

static int data_on(struct k1dev *d)
{
	int hs = d->gadget->speed == USB_SPEED_HIGH, i, err;

	data_off(d);
	d->ep_on = 1;
	err = usb_ep_enable(d->in, hs ? &hs_in : &fs_in);
	if (err == 0)
		err = usb_ep_enable(d->out, hs ? &hs_out : &fs_out);
	if (err) {
		printk(KERN_ERR "k1ether: can't use the endpoints (%d)\n", err);
		data_off(d);
		return err;
	}
	d->running = 1;
	for (i = 0; i < RX_REQS; i++) {
		d->rx[i]->length = BUF_SIZE;
		d->rx[i]->complete = rx_complete;
		usb_ep_queue(d->out, d->rx[i], GFP_ATOMIC);
	}
	netif_carrier_on(d->net);
	if (netif_running(d->net))
		netif_wake_queue(d->net);
	printk(KERN_INFO "k1ether: connected, %s speed\n", hs ? "high" : "full");
	return 0;
}

/* ---- control requests ---- */

static int config_buf(struct usb_gadget *g, u8 *buf, u8 type, unsigned index)
{
	int hs = g->speed == USB_SPEED_HIGH, len;

	if (index > 0)
		return -EINVAL;
	if (type == USB_DT_OTHER_SPEED_CONFIG)
		hs = !hs;
	len = usb_gadget_config_buf(&config_desc, buf, EP0_BUF, hs ? hs_function : fs_function);
	if (len > 0)
		((struct usb_config_descriptor *) buf)->bDescriptorType = type;
	return len;
}

static void ep0_complete(struct usb_ep *ep, struct usb_request *req)
{
}

static int k1_setup(struct usb_gadget *g, const struct usb_ctrlrequest *ctrl)
{
	struct k1dev *d = &k1;
	struct usb_request *req = d->ep0req;
	u8 *buf = req->buf;
	u16 value = le16_to_cpu(ctrl->wValue), index = le16_to_cpu(ctrl->wIndex);
	u16 length = le16_to_cpu(ctrl->wLength);
	int len = -EOPNOTSUPP;

	switch (ctrl->bRequestType) {
	case USB_DIR_IN | USB_TYPE_STANDARD | USB_RECIP_DEVICE:
		if (ctrl->bRequest == USB_REQ_GET_CONFIGURATION) {
			buf[0] = d->config;
			len = 1;
		} else if (ctrl->bRequest == USB_REQ_GET_DESCRIPTOR) {
			switch (value >> 8) {
			case USB_DT_DEVICE:
				len = sizeof device_desc;
				memcpy(buf, &device_desc, len);
				break;
			case USB_DT_DEVICE_QUALIFIER:
				len = sizeof qualifier_desc;
				memcpy(buf, &qualifier_desc, len);
				break;
			case USB_DT_CONFIG:
			case USB_DT_OTHER_SPEED_CONFIG:
				len = config_buf(g, buf, value >> 8, value & 0xff);
				break;
			case USB_DT_STRING:
				len = usb_gadget_get_string(&stringtab, value & 0xff, buf);
				break;
			}
		}
		break;
	case USB_DIR_OUT | USB_TYPE_STANDARD | USB_RECIP_DEVICE:
		if (ctrl->bRequest == USB_REQ_SET_CONFIGURATION &&
		    (value == 0 || value == CONFIG_NUMBER)) {
			data_off(d);
			d->config = value;
			len = 0;
		}
		break;
	case USB_DIR_IN | USB_TYPE_STANDARD | USB_RECIP_INTERFACE:
		if (ctrl->bRequest == USB_REQ_GET_INTERFACE && d->config && index < 2) {
			buf[0] = index == 1 && d->running;
			len = 1;
		}
		break;
	case USB_DIR_OUT | USB_TYPE_STANDARD | USB_RECIP_INTERFACE:
		if (ctrl->bRequest != USB_REQ_SET_INTERFACE || !d->config)
			break;
		if (index == 0 && value == 0)
			len = 0;
		else if (index == 1 && value == 0) {
			data_off(d);
			len = 0;
		} else if (index == 1 && value == 1)
			len = data_on(d);
		break;
	case USB_DIR_OUT | USB_TYPE_CLASS | USB_RECIP_INTERFACE:
		/* Everything is passed on, whatever the filter. */
		if (ctrl->bRequest == USB_CDC_SET_ETHERNET_PACKET_FILTER && length == 0)
			len = 0;
		break;
	}
	if (len < 0)
		return len;		/* pdc.ko answers with a stall */

	req->length = min(len, (int) length);
	req->complete = ep0_complete;
	len = usb_ep_queue(g->ep0, req, GFP_ATOMIC);
	return len < 0 ? len : 0;
}

static void k1_disconnect(struct usb_gadget *g)
{
	struct k1dev *d = &k1;

	if (d->config)
		printk(KERN_INFO "k1ether: disconnected\n");
	data_off(d);
	d->config = 0;
}

/*
 * An interrupt that is still waiting here, with interrupts off, was missed or is just coming in. Switching the
 * chip's interrupt output off and on makes a new edge. At worst pdc.ko's handler runs once more and finds nothing.
 */
static void missed_interrupt(struct pdc_globals *p)
{
	u16 mode = readw(p->base_address + DC_MODE_REG) & ~MODE_VBUSSTAT;

	if (!(mode & MODE_GLINTENA) ||
	    !(readl(p->base_address + DC_INTERRUPT_REG) & (p->intr_enables | p->intr_enables_bulk)))
		return;
	writew(mode & ~MODE_GLINTENA, p->base_address + DC_MODE_REG);
	udelay(5);
	writew(mode, p->base_address + DC_MODE_REG);
	missed++;
}

/* Runs every second while there is power on the cable, in place of pdc.ko's own check. */
#define GPIO_USB_SUSPEND 56	/* no current from USB, as in pdc.c */

static void vbus_check(unsigned long data)
{
	struct pdc_globals *p = (struct pdc_globals *) data;
	unsigned long flags;

	local_irq_save(flags);
	if (readw(p->base_address + DC_MODE_REG) & MODE_VBUSSTAT) {
		missed_interrupt(p);
		mod_timer(&p->vbus_timer, jiffies + VBUS_TIMER_INTERVAL);
	} else {
		writel(0x00170000, p->base_address + OTG_CONTROL_REG);
		writel(0x00000080, p->base_address + OTG_CONTROL_REG);
		p->device_state = STATE_DETACHED;
		p->device_address = p->device_configuration = 0;
		p->configured_vbus_draw = 100;
		p->current_vbus_draw = 1;
		GPSR(GPIO_USB_SUSPEND) = GPIO_bit(GPIO_USB_SUSPEND);
		k1_disconnect(&p->gadget);
		p->intr_enables = IE_STATE_DETACHED;
		writel(p->intr_enables, p->base_address + DC_INTR_ENABLE_REG);
		writel(ADDRESS_DEVEN, p->base_address + DC_ADDRESS_REG);
		p->gadget.speed = USB_SPEED_UNKNOWN;
	}
	local_irq_restore(flags);
}

/* ---- network interface ---- */

static int k1_open(struct net_device *net)
{
	if (k1.running)
		netif_start_queue(net);
	return 0;
}

static int k1_stop(struct net_device *net)
{
	netif_stop_queue(net);
	return 0;
}

static struct net_device_stats *k1_stats(struct net_device *net)
{
	return &k1.stats;
}

static int parse_mac(const char *s, u8 *mac)
{
	unsigned v[ETH_ALEN];
	int i;

	if (sscanf(s, "%x:%x:%x:%x:%x:%x", v, v + 1, v + 2, v + 3, v + 4, v + 5) != ETH_ALEN)
		return -EINVAL;
	for (i = 0; i < ETH_ALEN; i++)
		mac[i] = v[i];
	return is_valid_ether_addr(mac) ? 0 : -EINVAL;
}

/* ---- loading and unloading ---- */

static struct usb_request *new_request(struct usb_ep *ep, unsigned size)
{
	struct usb_request *req = usb_ep_alloc_request(ep, GFP_KERNEL);

	if (req) {
		req->buf = kmalloc(size, GFP_KERNEL);
		if (req->buf == NULL) {
			usb_ep_free_request(ep, req);
			req = NULL;
		}
	}
	return req;
}

static void free_request(struct usb_ep *ep, struct usb_request *req)
{
	if (req) {
		kfree(req->buf);
		usb_ep_free_request(ep, req);
	}
}

static void free_all(struct k1dev *d)
{
	int i;

	for (i = 0; i < TX_REQS; i++) {
		free_request(d->in, d->tx[i]);
		d->tx[i] = NULL;
	}
	for (i = 0; i < RX_REQS; i++) {
		free_request(d->out, d->rx[i]);
		d->rx[i] = NULL;
	}
	free_request(d->gadget->ep0, d->ep0req);
	d->ep0req = NULL;
	d->tx_nfree = 0;
}

static int k1_bind(struct usb_gadget *g)
{
	struct k1dev *d = &k1;
	struct pdc_globals *p = pdc_of(g);
	struct usb_ep *ep;
	int i, err = -ENOMEM;

	if (p == NULL) {
		printk(KERN_ERR "k1ether: this is not the USB driver of firmware 1.2\n");
		return -ENODEV;
	}
	d->gadget = g;
	d->in = d->out = NULL;
	list_for_each_entry(ep, &g->ep_list, ep_list) {
		if (strcmp(ep->name, "ep1in-bulk") == 0)
			d->in = ep;
		else if (strcmp(ep->name, "ep2out-bulk") == 0)
			d->out = ep;
	}
	if (!d->in || !d->out)
		return -ENODEV;

	d->ep0req = new_request(g->ep0, EP0_BUF);
	if (!d->ep0req)
		goto fail;
	for (i = 0; i < TX_REQS; i++)
		if ((d->tx[i] = new_request(d->in, BUF_SIZE)) == NULL)
			goto fail;
		else
			d->tx_free[d->tx_nfree++] = d->tx[i];
	for (i = 0; i < RX_REQS; i++)
		if ((d->rx[i] = new_request(d->out, BUF_SIZE)) == NULL)
			goto fail;

	if (fix && (err = fix_tail(d, d->out)) != 0) {
		printk(KERN_ERR "k1ether: the code to correct isn't in this pdc.ko\n");
		goto fail;
	}
	netif_carrier_off(d->net);
	err = register_netdev(d->net);
	if (err)
		goto fail;
	d->registered = 1;

	d->old_suspend = p->suspend_enabled;
	p->suspend_enabled = 0;
	d->old_vbus_check = p->vbus_timer.function;
	p->vbus_timer.function = vbus_check;
	wake_controller(p);
	return 0;
fail:
	unfix_tail(d);
	free_all(d);
	return err;
}

static void k1_unbind(struct usb_gadget *g)
{
	struct k1dev *d = &k1;
	struct pdc_globals *p = pdc_of(g);

	data_off(d);
	if (p) {
		/* Take the pull-up off, as pdc.ko does when the cable is removed. */
		writel(0x00170000, p->base_address + OTG_CONTROL_REG);
		writel(0x00000080, p->base_address + OTG_CONTROL_REG);
		p->suspend_enabled = d->old_suspend;
		p->vbus_timer.function = d->old_vbus_check;	/* pdc.ko has stopped it */
	}
	unfix_tail(d);
	d->registered = 0;
	unregister_netdev(d->net);
	free_all(d);
}

static struct usb_gadget_driver k1_driver = {
	.speed		= USB_SPEED_HIGH,
	.function	= "Kindle 1 USB network",
	.bind		= k1_bind,
	.unbind		= k1_unbind,
	.setup		= k1_setup,
	.disconnect	= k1_disconnect,
	.driver		= { .name = "k1ether" },
};

static int __init k1_init(void)
{
	struct net_device *net;
	int err;

	spin_lock_init(&k1.lock);
	net = alloc_etherdev(0);
	if (net == NULL)
		return -ENOMEM;
	SET_MODULE_OWNER(net);
	strcpy(net->name, "usb%d");
	if (parse_mac(dev_addr, net->dev_addr) || parse_mac(host_addr, host_mac)) {
		free_netdev(net);
		return -EINVAL;
	}
	snprintf(host_mac_str, sizeof host_mac_str, "%02X%02X%02X%02X%02X%02X", host_mac[0],
		 host_mac[1], host_mac[2], host_mac[3], host_mac[4], host_mac[5]);
	net->open = k1_open;
	net->stop = k1_stop;
	net->hard_start_xmit = k1_xmit;
	net->get_stats = k1_stats;
	k1.net = net;

	err = usb_gadget_register_driver(&k1_driver);
	if (err) {
		printk(KERN_ERR "k1ether: can't start (%d)%s\n", err,
		       err == -EBUSY ? ", is g_file_storage still loaded?" : "");
		free_netdev(net);
	}
	return err;
}
module_init(k1_init);

static void __exit k1_exit(void)
{
	usb_gadget_unregister_driver(&k1_driver);
	free_netdev(k1.net);
}
module_exit(k1_exit);

MODULE_DESCRIPTION("USB network for the first Kindle");
MODULE_LICENSE("GPL");
