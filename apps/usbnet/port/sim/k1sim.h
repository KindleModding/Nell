/* Sends register accesses of pdc.c and k1ether.c to the simulated ISP1761 (k1simhc.c). */
#ifndef K1SIM_H
#define K1SIM_H
extern u32 k1sim_read(unsigned reg, int size);
extern void k1sim_write(unsigned reg, u32 val, int size);
extern void k1sim_set_isr(irqreturn_t (*isr)(int, void *, struct pt_regs *), void *data);
extern void k1sim_event(int code);
#define K1SIM_BASE 0x51000000
#undef readw
#undef readl
#undef writew
#undef writel
#define readw(a)	((u16) k1sim_read((unsigned) (a) - K1SIM_BASE, 2))
#define readl(a)	k1sim_read((unsigned) (a) - K1SIM_BASE, 4)
#define writew(v, a)	k1sim_write((unsigned) (a) - K1SIM_BASE, (v) & 0xffff, 2)
#define writel(v, a)	k1sim_write((unsigned) (a) - K1SIM_BASE, v, 4)
#undef ioremap_nocache
#define ioremap_nocache(a, l)	((void *) K1SIM_BASE)
#undef iounmap
#define iounmap(a)	do { } while (0)
#undef request_mem_region
#define request_mem_region(a, l, n)	((struct resource *) 1)
#undef release_mem_region
#define release_mem_region(a, l)	do { } while (0)
#define request_irq(irq, isr, fl, name, data)	(k1sim_set_isr(isr, data), 0)
#define free_irq(irq, data)	k1sim_set_isr(NULL, NULL)
#define set_irq_type(irq, type)	do { } while (0)
#define handle_fiona_event(code)	k1sim_event(code)
#endif
