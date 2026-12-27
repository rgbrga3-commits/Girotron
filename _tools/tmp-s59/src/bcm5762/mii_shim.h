
/*
 * mii_shim.h -- GT-S59
 *
 * O tg3_phy.c (do iPXE) usa as constantes de <mii.h> e <ethtool.h> do
 * Linux.  Aqui estao as que ele usa (valores do mii.h da Linux 6.6).
 * Incluir depois de "tg3.h" (o tg3.h define algumas, com #ifndef).
 */
#ifndef _BCM5762_MII_SHIM_H
#define _BCM5762_MII_SHIM_H

/* registos MII */
#define MII_BMCR		0x00
#define MII_BMSR		0x01
#define MII_PHYSID1		0x02
#define MII_PHYSID2		0x03
#define MII_ADVERTISE		0x04
#define MII_LPA			0x05
#define MII_EXPANSION		0x06
#define MII_CTRL1000		0x09
#define MII_STAT1000		0x0a
#define MII_ESTATUS		0x0f
#define MII_PHYADDR		0x19

/* MII_BMCR */
#define BMCR_RESET		0x8000
#define BMCR_LOOPBACK		0x4000
#define BMCR_SPEED100		0x2000
#define BMCR_ANENABLE		0x1000
#define BMCR_PDOWN		0x0800
#define BMCR_ISOLATE		0x0400
#define BMCR_ANRESTART		0x0200
#define BMCR_FULLDPLX		0x0100
#define BMCR_SPEED1000		0x0040

/* MII_BMSR */
#define BMSR_LSTATUS		0x0004
#define BMSR_ANEGCAPABLE	0x0008
#define BMSR_ANEGCOMPLETE	0x0020
#define BMSR_ESTATEN		0x0100
#define BMSR_10HALF		0x0800
#define BMSR_10FULL		0x1000
#define BMSR_100HALF		0x2000
#define BMSR_100FULL		0x4000
#define BMSR_100BASE4		0x8000

/* MII_ADVERTISE */
#define ADVERTISE_CSMA		0x0001
#define ADVERTISE_10HALF	0x0020
#define ADVERTISE_10FULL	0x0040
#define ADVERTISE_100HALF	0x0080
#define ADVERTISE_100FULL	0x0100
#define ADVERTISE_100BASE4	0x0200
#define ADVERTISE_PAUSE_CAP	0x0400
#define ADVERTISE_PAUSE_ASYM	0x0800
#define ADVERTISE_1000XHALF	0x0040
#define ADVERTISE_1000XFULL	0x0020
#define ADVERTISE_1000XPAUSE	0x0080
#define ADVERTISE_1000XPSE_ASYM	0x0100
#define ADVERTISE_1000HALF	0x0100
#define ADVERTISE_1000FULL	0x0200
#define ADVERTISE_SLCT		0x001f

/* MII_LPA */
#define LPA_10HALF		0x0020
#define LPA_10FULL		0x0040
#define LPA_100HALF		0x0080
#define LPA_100FULL		0x0100
#define LPA_1000XFULL		0x0020
#define LPA_1000XHALF		0x0040
#define LPA_1000XPAUSE		0x0080
#define LPA_1000XPAUSE_ASYM	0x0100
#define LPA_PAUSE_CAP		0x0400
#define LPA_PAUSE_ASYM		0x0800
#define LPA_1000HALF		0x0400
#define LPA_1000FULL		0x0800
#define LPA_1000LOCALRXOK	0x2000
#define LPA_1000REMRXOK		0x1000

/* MII_ESTATUS */
#define ESTATUS_1000_XFULL	0x8000
#define ESTATUS_1000_XHALF	0x4000
#define ESTATUS_1000_TFULL	0x2000
#define ESTATUS_1000_THALF	0x1000

/* ethtool.h */
#define SPEED_10		10
#define SPEED_100		100
#define SPEED_1000		1000
#define SPEED_INVALID		0xffff
#define DUPLEX_HALF		0x00
#define DUPLEX_FULL		0x01
#define DUPLEX_INVALID		0xff
#define AUTONEG_DISABLE		0x00
#define AUTONEG_ENABLE		0x01
#define AUTONEG_INVALID		0xff
/* ADVERTISED_TP/FIBRE: o tg3_phy.c define-os (linhas 861-862) */

/* tg3.h (estavam no meio do struct tg3, na parte nao copiada) */
#define TG3_PHY_ID_REV_MASK	0x0000000f
#define TG3_PHY_REV_BCM5401_B0	0x1
#define SERDES_AN_TIMEOUT_5704S		2
#define SERDES_PARALLEL_DET_TIMEOUT	1
#define SERDES_AN_TIMEOUT_5714S		1

static inline u8 mii_resolve_flowctrl_fdx(u16 lcladv, u16 rmtadv)
{
	u8 cap = 0;

	if (lcladv & rmtadv & ADVERTISE_PAUSE_CAP) {
		cap = FLOW_CTRL_TX | FLOW_CTRL_RX;
	} else if (lcladv & rmtadv & ADVERTISE_PAUSE_ASYM) {
		if (lcladv & ADVERTISE_PAUSE_CAP)
			cap = FLOW_CTRL_RX;
		else if (rmtadv & ADVERTISE_PAUSE_CAP)
			cap = FLOW_CTRL_TX;
	}
	return cap;
}

static inline u32 mii_adv_to_ethtool_adv_x(u32 adv)
{
	u32 result = 0;

	if (adv & ADVERTISE_1000XHALF)
		result |= ADVERTISED_1000baseT_Half;
	if (adv & ADVERTISE_1000XFULL)
		result |= ADVERTISED_1000baseT_Full;
	if (adv & ADVERTISE_1000XPAUSE)
		result |= ADVERTISED_Pause;
	if (adv & ADVERTISE_1000XPSE_ASYM)
		result |= ADVERTISED_Asym_Pause;
	return result;
}

static inline u32 ethtool_adv_to_mii_adv_x(u32 ethadv)
{
	u32 result = 0;

	if (ethadv & ADVERTISED_1000baseT_Half)
		result |= ADVERTISE_1000XHALF;
	if (ethadv & ADVERTISED_1000baseT_Full)
		result |= ADVERTISE_1000XFULL;
	if (ethadv & ADVERTISED_Pause)
		result |= ADVERTISE_1000XPAUSE;
	if (ethadv & ADVERTISED_Asym_Pause)
		result |= ADVERTISE_1000XPSE_ASYM;
	return result;
}

#endif /* _BCM5762_MII_SHIM_H */
