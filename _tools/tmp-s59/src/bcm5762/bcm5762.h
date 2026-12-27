/*
 * bcm5762.h -- GT-S59 (2026-12-26)
 *
 * Camada de compatibilidade entre o codigo tg3 (portado do iPXE:
 * tg3.h/tg3_hw.c/tg3_phy.c) e o MINIX 3.4 (userland, libnetdriver).
 *
 * No HP EliteDesk 705 G1 a placa de rede e' uma Broadcom BCM5762
 * (14e4:1687, sub 103c:2215).  Nao existe driver Broadcom no MINIX
 * (rtl8139/rtl8169/e1000/virtio_net/atl2/fxp/dp8390/dec21140A/orinoco),
 * logo o driver tem de ser novo.  O nucleo (registos, reset, PHY, aneis)
 * e' o tg3 do iPXE (GPL2, derivado do tg3 da Linux/Broadcom), com o
 * tratamento do ASIC 5762 acrescentado a partir do tg3 da Linux 6.6.
 */
#ifndef _BCM5762_H
#define _BCM5762_H

#include <minix/drivers.h>
#include <minix/netdriver.h>
#include <minix/syslib.h>
#include <minix/sysutil.h>
#include <minix/vm.h>
#include <minix/ds.h>
#include <minix/type.h>
#include <minix/endpoint.h>
#include <minix/timers.h>
#include <sys/mman.h>
#include <sys/types.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdarg.h>
#include <stdbool.h>
#include <assert.h>
#include <machine/pci.h>
#include <net/hton.h>
#include <net/gen/ether.h>
#include <net/gen/eth_io.h>

#define IOVEC_NR	16	/* iovecs tratados de cada vez */

/* ---- tipos que o tg3 espera ------------------------------------------- */
typedef unsigned char  u8;
typedef unsigned short u16;
typedef unsigned int   u32;
typedef unsigned long long u64;
typedef u32 physaddr_t;		/* enderecos fisicos do MINIX sao 32 bits */

#ifndef __unused
#define __unused __attribute__((__unused__))
#endif
#ifndef __packed
#define __packed __attribute__((__packed__))
#endif

/* barreiras de memoria (i386, unico processador) */
#define mb()      __asm__ __volatile__("" ::: "memory")
#define rmb()     mb()
#define wmb()     mb()
#define barrier() mb()

/* ordem dos bytes (o tg3 tem #if __BYTE_ORDER == __BIG_ENDIAN) */
#ifndef __BYTE_ORDER
#define __BIG_ENDIAN	4321
#define __LITTLE_ENDIAN	1234
#define __BYTE_ORDER	1234
#endif

/* esperas */
#define udelay(us) micro_delay((u32_t)(us))
#define mdelay(ms) micro_delay((u32_t)(ms) * 1000)

/* acesso a registos MMIO */
#define readl(a)     (*(volatile u32 *)(a))
#define writel(v, a) (*(volatile u32 *)(a) = (u32)(v))

/* ---- PCI ------------------------------------------------------------- */
/*
 * O MINIX identifica os dispositivos pelo `devind` do servidor PCI
 * (pci_first_dev/pci_next_dev) e le/escreve a configuracao por
 * pci_attr_r8/r16/r32 e pci_attr_w8/w16/w32.  O codigo tg3 fala em
 * `struct pci_device' com bus/dev/func -- aqui fica um mini descritor.
 */
struct bcm_pci {
	int devind;
	u16 vendor, device;
	u16 subsystem_vendor, subsystem_device;
	u8 func;
};

int bcm_r8(struct bcm_pci *p, int where, u8 *val);
int bcm_r16(struct bcm_pci *p, int where, u16 *val);
int bcm_r32(struct bcm_pci *p, int where, u32 *val);
int bcm_w8(struct bcm_pci *p, int where, u8 val);
int bcm_w16(struct bcm_pci *p, int where, u16 val);
int bcm_w32(struct bcm_pci *p, int where, u32 val);
int bcm_find_cap(struct bcm_pci *p, int cap);

/* ---- DMA ------------------------------------------------------------- */
/*
 * Todo o DMA sai de um unico bloco contiguo (alloc_contig) reservado em
 * bcm_init_buf(); o alocador e' um "bump allocator" com alinhamento.
 */
struct bcm_dma {
	char *virt;			/* base virtual do bloco */
	phys_bytes phys;		/* base fisica */
	size_t size, off;
};

struct dma_mapping {
	void *virt;
	phys_bytes phys;
};

void *bcm_dma_alloc(struct bcm_dma *d, struct dma_mapping *map, size_t size,
	unsigned align);

/* o tg3 pede o endereco fisico de uma zona ja' alocada */
#define dma(map, virt)	((physaddr_t)((map)->phys))

/* ---- ligacao (netdev) -------------------------------------------------- */
/*
 * O tg3 chama netdev_link_up/down/ok; no MINIX o estado do link vive no
 * nosso estado (struct bcm_softc), que aqui se chama `struct tg3_softc'.
 */
struct bcm_softc;

#define netdev_link_ok(dev)	((dev)->link_up)
#define netdev_link_up(dev)	do { (dev)->link_up = 1; } while (0)
#define netdev_link_down(dev)	do { (dev)->link_up = 0; } while (0)

/* ---- restos que o tg3 usa (linux-isms) --------------------------------- */
#define PCI_FUNC(x)		((x) & 7)

static inline u32 bcm_bswap32(u32 v)
{
	return ((v & 0xffU) << 24) | ((v & 0xff00U) << 8) |
	       ((v >> 8) & 0xff00U) | ((v >> 24) & 0xffU);
}

#define cpu_to_be32(v)		bcm_bswap32((u32) (v))
#define be32_to_cpu(v)		bcm_bswap32((u32) (v))
#define bswap_32(x)		bcm_bswap32((u32) (x))

static inline int is_valid_ether_addr(const u8 *addr)
{
	u32 sum = (u32) addr[0] | (u32) addr[1] | (u32) addr[2] |
		  (u32) addr[3] | (u32) addr[4] | (u32) addr[5];

	return !(addr[0] & 0x01) && sum != 0;
}

/* ---- registos de diagnostico ----------------------------------------- */
void bcm_num(const char *fmt, ...);	/* escreve no rasto em /var/run */

/* o tg3 tem muitos DBGP/DBGC: ficam inertes (o rasto e' o nosso) */
#define DBGP(...)	do { } while (0)
#define DBGC(...)	do { } while (0)
#define DBGC2(...)	do { } while (0)
#define DBGCP(...)	do { } while (0)

#define ARRAY_SIZE(a)	(sizeof(a) / sizeof((a)[0]))

/* ---- constantes que o tg3 usa e que vem de mii.h/pci_regs.h ---------- */
#ifndef PCI_COMMAND
#define PCI_COMMAND		0x04
#define PCI_COMMAND_IO		0x0001
#define PCI_COMMAND_MEMORY	0x0002
#define PCI_COMMAND_MASTER	0x0004
#define PCI_COMMAND_INVALIDATE	0x0010
#define PCI_COMMAND_PARITY	0x0040
#define PCI_COMMAND_SERR	0x0100
#endif
#ifndef PCI_CACHE_LINE_SIZE
#define PCI_CACHE_LINE_SIZE	0x0c
#define PCI_LATENCY_TIMER	0x0d
#endif
#ifndef PCI_PM_CTRL
#define PCI_PM_CTRL		0x04
#define  PCI_PM_CTRL_STATE_MASK	0x0003
#define  PCI_PM_CTRL_PME_STATUS	0x8000
#define  PCI_PM_CTRL_PME_ENABLE	0x0100
#endif
#ifndef PCI_CAP_ID_EXP
#define PCI_CAP_ID_EXP		0x10
#endif
#ifndef PCI_EXP_DEVCTL
#define PCI_EXP_DEVCTL		0x08
#define  PCI_EXP_DEVCTL_RELAX_EN 0x0010
#define  PCI_EXP_DEVCTL_NOSNOOP_EN 0x0800
#define  PCI_EXP_DEVCTL_PAYLOAD	0x00e0
#endif

/* as constantes MII/ethtool do tg3_phy.c estao em mii_shim.h (o tg3.h
 * define algumas; o mii_shim.h e' incluido depois do tg3.h) */

#endif /* _BCM5762_H */
