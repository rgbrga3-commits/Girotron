/*
 * bcm5762.c -- GT-S59 (2026-12-26): driver Ethernet Broadcom BCM5762.
 *
 * No HP EliteDesk 705 G1 a placa de rede e' uma Broadcom BCM5762
 * (14e4:1687, sub 103c:2215, BUS 3.0.0) -- sonda de 26-12 14:32:
 *
 *     dev 27 3.0.0 14e4:1687 sub 103c:2215 cls 02/00/00
 *     rtl8169: probe: visivel devind=27 14e4:1687
 *     rtl8169: probe: sem placa Realtek suportada (ver visiveis)
 *
 * O MINIX nao tem driver Broadcom (rtl8139, rtl8169, e1000, virtio_net,
 * atl2, fxp, dp8390, dec21140A, orinoco e lance: mais nada).  Este driver
 * e' novo: o nucleo (registos, reset, PHY, aneis) e' o tg3 do iPXE
 * (tg3.h/tg3_hw.c/tg3_phy.c, GPL2, derivado do tg3 da Linux/Broadcom),
 * com o que o tg3 da Linux 6.6 faz de diferente para o ASIC 5762:
 *
 *   - o ASIC le-se em TG3PCI_GEN2_PRODID_ASICREV (nao no PRODID normal);
 *   - 57765_PLUS (como o 57765/57766/5717) e CPMU_PRESENT;
 *   - PHY ID 0x85803780 (TG3_PHY_ID_BCM5762) na lista dos conhecidos;
 *   - dma_rwctrl = DMA_RWCTRL_DIS_CACHE_ALIGNMENT (57765_PLUS).
 *
 * A ligacao ao inet e' a do rtl8169 deste MINIX (libnetdriver:
 * DL_CONF/DL_WRITEV_S/DL_READV_S/DL_GETSTAT_S, com os mesmos estados
 * REF_* e o mesmo 'suspend' do leitor), e o rasto vai para
 * /var/run/girotron-bcm5762.log (como o rtl8169, ver S44 sec. 22).
 */
#include "bcm5762.h"
#include "tg3.h"
#include "bcm5762_softc.h"
#include "mii_shim.h"

#define BCM_TRACE_PATH	"/var/run/girotron-bcm5762.log"
#define BCM_TRACE_ALT	"/tmp/girotron-bcm5762.log"
#define BCM_NAME	"bcm5762"

#define BCM_DISABLED	0
#define BCM_ENABLED	1

#define BCF_PACK_SENT	0x001
#define BCF_PACK_RECV	0x002
#define BCF_SEND_AVAIL	0x004
#define BCF_READING	0x010
#define BCF_EMPTY	0x000
#define BCF_PROMISC	0x040
#define BCF_MULTI	0x080
#define BCF_BROAD	0x100
#define BCF_ENABLED	0x200

/*===========================================================================*
 *				rasto					     *
 *===========================================================================*/
void bcm_num(const char *fmt, ...)
{
	char buf[192];
	int n, m, fd;
	va_list ap;

	n = snprintf(buf, sizeof(buf), "bcm5762: ");
	if (n < 0 || n >= (int) sizeof(buf)) {
		printf("bcm5762: (snprintf falhou)\n");
		return;
	}
	va_start(ap, fmt);
	m = vsnprintf(buf + n, sizeof(buf) - (size_t) n, fmt, ap);
	va_end(ap);
	if (m < 0) {
		printf("bcm5762: (vsnprintf falhou)\n");
		return;
	}
	n += m;
	if (n > (int) sizeof(buf) - 2)
		n = (int) sizeof(buf) - 2;
	buf[n++] = '\n';
	/* GT-S59: o '\n' escreve-se por cima do NUL que o vsnprintf deixou e a
	 * linha ficava SEM terminacao -- no ensaio qwin-s59f o printf("%s", buf)
	 * deitou fora lixo da pilha ("Høÿïù8...bcm5762: init: buffers prontos").
	 * O write() para o ficheiro usava o comprimento `n`, por isso o rtl8169
	 * (que so' escreve no ficheiro) nunca precisou deste NUL. */
	buf[n] = '\0';
	/* GT-S59: no ensaio qwin-s59d/qwin-s59e (QEMU) o rasto em /var/run
	 * NAO apareceu (o open falhou), mas o printf chegou ao
	 * /var/log/messages.  Agora cada marco vai SEMPRE tambem para o
	 * printf (e' o /var/log/messages que a sonda le, via
	 * /var/run/girotron-net.log) e o ficheiro em /var/run e' tentado a
	 * seguir; se falhar, tenta /tmp.  O errno fica no proprio rasto. */
	printf("%s", buf);
	fd = open(BCM_TRACE_PATH, O_WRONLY | O_CREAT | O_APPEND, 0644);
	if (fd < 0) {
		static int avisou = 0;

		fd = open(BCM_TRACE_ALT, O_WRONLY | O_CREAT | O_APPEND, 0644);
		if (!avisou) {
			avisou = 1;
			printf("bcm5762: rasto: open %s falhou (errno=%d uid=%d);"
				" alternativa %s fd=%d\n", BCM_TRACE_PATH, errno,
				(int) getuid(), BCM_TRACE_ALT, fd);
		}
		if (fd < 0)
			return;
	}
	(void) write(fd, buf, (size_t) n);
	close(fd);
}

/*===========================================================================*
 *			configuracao PCI (shim)				     *
 *===========================================================================*/
int bcm_r8(struct bcm_pci *p, int where, u8 *val)
{
	*val = (u8) pci_attr_r8(p->devind, where);
	return 0;
}

int bcm_r16(struct bcm_pci *p, int where, u16 *val)
{
	*val = (u16) pci_attr_r16(p->devind, where);
	return 0;
}

int bcm_r32(struct bcm_pci *p, int where, u32 *val)
{
	*val = (u32) pci_attr_r32(p->devind, where);
	return 0;
}

int bcm_w8(struct bcm_pci *p, int where, u8 val)
{
	pci_attr_w8(p->devind, where, val);
	return 0;
}

int bcm_w16(struct bcm_pci *p, int where, u16 val)
{
	pci_attr_w16(p->devind, where, val);
	return 0;
}

int bcm_w32(struct bcm_pci *p, int where, u32 val)
{
	pci_attr_w32(p->devind, where, val);
	return 0;
}

/* percorre a lista de capacidades do PCI (o tg3 quer a PCIe e a PM) */
int bcm_find_cap(struct bcm_pci *p, int cap)
{
	u8 tt, id, nxt;
	int i;

	bcm_r8(p, 0x34, &tt);
	if (tt < 0x40)
		return 0;
	for (i = 0; i < 48; i++) {
		bcm_r8(p, (int) tt, &id);
		if ((int) id == cap)
			return (int) tt;
		bcm_r8(p, (int) tt + 1, &nxt);
		if (nxt < 0x40 || nxt == tt)
			break;
		tt = nxt;
	}
	return 0;
}

/*===========================================================================*
 *				DMA contiguo				     *
 *===========================================================================*/
void *bcm_dma_alloc(struct bcm_dma *d, struct dma_mapping *map, size_t size,
	unsigned align)
{
	size_t off;

	if (align < 4)
		align = 4;
	off = (d->off + align - 1) & ~((size_t) align - 1);
	if (off + size > d->size)
		return NULL;
	map->virt = d->virt + off;
	map->phys = d->phys + (phys_bytes) off;
	d->off = off + size;
	return map->virt;
}
