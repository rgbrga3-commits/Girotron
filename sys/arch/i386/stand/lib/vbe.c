/* $NetBSD: vbe.c,v 1.8 2013/05/31 15:11:07 tsutsui Exp $ */

/*-
 * Copyright (c) 2009 Jared D. McNeill <jmcneill@invisible.ca>
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE NETBSD FOUNDATION, INC. AND CONTRIBUTORS
 * ``AS IS'' AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED
 * TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL THE FOUNDATION OR CONTRIBUTORS
 * BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

/*
 * VESA BIOS Extensions routines
 */

#include <lib/libsa/stand.h>
#include <lib/libkern/libkern.h>
#include <machine/bootinfo.h>
#include "libi386.h"
#include "vbe.h"

extern const uint8_t rasops_cmap[];
static uint8_t *vbe_edid = NULL;
static int vbe_edid_valid = 0;

static struct _vbestate {
	int		available;
	int		modenum;
	uint16_t	version;
} vbestate;

struct vbe_resolution {
	int width;
	int height;
};

static const struct vbe_resolution vbe_safe_resolutions[] = {
	{ 1024, 768 },
	{ 800, 600 },
	{ 640, 480 }
};

static int
vbe_mode_is_supported(struct modeinfoblock *mi)
{
	if ((mi->ModeAttributes & 0x01) == 0)
		return 0;	/* mode not supported by hardware */
	if ((mi->ModeAttributes & 0x08) == 0)
		return 0;	/* linear fb not available */
	if ((mi->ModeAttributes & 0x10) == 0)
		return 0;	/* text mode */
	if (mi->NumberOfPlanes != 1)
		return 0;	/* planar mode not supported */
	if (mi->MemoryModel != 0x04 /* Packed pixel */ &&
	    mi->MemoryModel != 0x06 /* Direct Color */)
		return 0;	/* unsupported pixel format */
	return 1;
}

static bool
vbe_check(void)
{
	if (!vbestate.available) {
		printf("VBE not available\n");
		return false;
	}
	return true;
}

void
vbe_init(void)
{
	struct vbeinfoblock vbe;

	memset(&vbe, 0, sizeof(vbe));
	memcpy(vbe.VbeSignature, "VBE2", 4);
	if (biosvbe_info(&vbe) != 0x004f)
		return;
	if (memcmp(vbe.VbeSignature, "VESA", 4) != 0)
		return;

	vbestate.available = 1;
	vbestate.modenum = 0;
	vbestate.version = vbe.VbeVersion;
}

int
vbe_available(void)
{
	return vbestate.available;
}

int
vbe_set_palette(const uint8_t *cmap, int slot)
{
	struct paletteentry pe;
	int ret;

	if (!vbe_check())
		return 1;

	pe.Blue = cmap[2] >> 2;
	pe.Green = cmap[1] >> 2;
	pe.Red = cmap[0] >> 2;
	pe.Alignment = 0;

	ret = biosvbe_palette_data(0x0600, slot, &pe);

	return ret == 0x004f ? 0 : 1;
}

int
vbe_set_mode(int modenum)
{
	struct modeinfoblock mi;
	struct btinfo_framebuffer fb;
	uint32_t stride, rnum, rpos, gnum, gpos, bnum, bpos;
	uint32_t bytes_per_pixel;
	int ret, i;

	if (!vbe_check())
		return 1;

	memset(&mi, 0, sizeof(mi));
	ret = biosvbe_get_mode_info(modenum, &mi);
	if (ret != 0x004f) {
		printf("mode 0x%x invalid\n", modenum);
		return 1;
	}

	if (!vbe_mode_is_supported(&mi)) {
		printf("mode 0x%x not supported\n", modenum);
		return 1;
	}

	stride = mi.BytesPerScanLine;
	rnum = mi.RedMaskSize;
	rpos = mi.RedFieldPosition;
	gnum = mi.GreenMaskSize;
	gpos = mi.GreenFieldPosition;
	bnum = mi.BlueMaskSize;
	bpos = mi.BlueFieldPosition;
	if (vbestate.version >= 0x0300 && mi.LinBytesPerScanLine != 0) {
		stride = mi.LinBytesPerScanLine;
		if (mi.LinRedMaskSize != 0 && mi.LinGreenMaskSize != 0 &&
		    mi.LinBlueMaskSize != 0) {
			rnum = mi.LinRedMaskSize;
			rpos = mi.LinRedFieldPosition;
			gnum = mi.LinGreenMaskSize;
			gpos = mi.LinGreenFieldPosition;
			bnum = mi.LinBlueMaskSize;
			bpos = mi.LinBlueFieldPosition;
		}
	}

	if (mi.PhysBasePtr == 0 || mi.XResolution == 0 ||
	    mi.YResolution == 0 ||
	    (mi.BitsPerPixel != 16 && mi.BitsPerPixel != 32)) {
		printf("mode 0x%x has unsupported linear framebuffer metadata\n",
		    modenum);
		return 1;
	}
	bytes_per_pixel = mi.BitsPerPixel / 8;
	if (stride < (uint32_t)mi.XResolution * bytes_per_pixel ||
	    stride > 1024 * 1024) {
		printf("mode 0x%x has invalid linear framebuffer stride %u\n",
		    modenum, stride);
		return 1;
	}
	if ((mi.BitsPerPixel == 16 &&
	    (rnum != 5 || rpos != 11 || gnum != 6 || gpos != 5 ||
	    bnum != 5 || bpos != 0)) ||
	    (mi.BitsPerPixel == 32 &&
	    (rnum != 8 || rpos != 16 || gnum != 8 || gpos != 8 ||
	    bnum != 8 || bpos != 0))) {
		printf("mode 0x%x has unsupported linear RGB masks\n", modenum);
		return 1;
	}

	ret = biosvbe_set_mode(modenum);
	if (ret != 0x004f) {
		printf("mode 0x%x could not be set\n", modenum);
		return 1;
	}

	/* Setup palette for packed pixel mode */
	if (mi.MemoryModel == 0x04)
		for (i = 0; i < 256; i++)
			vbe_set_palette(&rasops_cmap[i * 3], i);

	memset(&fb, 0, sizeof(fb));
	fb.physaddr = mi.PhysBasePtr;
	fb.width = mi.XResolution;
	fb.height = mi.YResolution;
	fb.stride = stride;
	fb.depth = mi.BitsPerPixel;
	fb.rnum = rnum;
	fb.rpos = rpos;
	fb.gnum = gnum;
	fb.gpos = gpos;
	fb.bnum = bnum;
	fb.bpos = bpos;
	fb.vbemode = modenum;

	framebuffer_configure(&fb);
	printf("VBE linear framebuffer: mode 0x%x %ux%ux%u phys 0x%x "
	    "stride %u RGB %u:%u/%u:%u/%u:%u\n", modenum, fb.width,
	    fb.height, fb.depth, (uint32_t)fb.physaddr, fb.stride,
	    fb.rnum, fb.rpos, fb.gnum, fb.gpos, fb.bnum, fb.bpos);

	return 0;
}

static void *
vbe_farptr(uint32_t farptr)
{
	return VBEPHYPTR((((farptr & 0xffff0000) >> 12) + (farptr & 0xffff)));
}

static int
vbe_parse_mode_str(char *str, int *x, int *y, int *depth)
{
	char *p;

	p = str;
	*x = strtoul(p, NULL, 0);
	if (*x == 0)
		return 0;
	p = strchr(p, 'x');
	if (!p)
		return 0;
	++p;
	*y = strtoul(p, NULL, 0);
	if (*y == 0)
		return 0;
	p = strchr(p, 'x');
	if (!p)
		*depth = 32;
	else {
		++p;
		*depth = strtoul(p, NULL, 0);
		if (*depth == 0)
			return 0;
	}

	return 1;
}

static int
vbe_find_mode_xyd(int x, int y, int depth)
{
	struct vbeinfoblock vbe;
	struct modeinfoblock mi;
	uint32_t farptr;
	uint16_t mode;
	int safety = 0;

	memset(&vbe, 0, sizeof(vbe));
	memcpy(vbe.VbeSignature, "VBE2", 4);
	if (biosvbe_info(&vbe) != 0x004f)
		return 0;
	if (memcmp(vbe.VbeSignature, "VESA", 4) != 0)
		return 0;
	farptr = vbe.VideoModePtr;
	if (farptr == 0)
		return 0;

	while ((mode = *(uint16_t *)vbe_farptr(farptr)) != 0xffff) {
		safety++;
		farptr += 2;
		if (safety == 100)
			return 0;
		if (biosvbe_get_mode_info(mode, &mi) != 0x004f)
			continue;
		/* we only care about linear modes here */
		if (vbe_mode_is_supported(&mi) == 0)
			continue;
		if (mi.BitsPerPixel != 16 && mi.BitsPerPixel != 32)
			continue;
		safety = 0;
		if (mi.XResolution == x &&
		    mi.YResolution == y &&
		    mi.BitsPerPixel == depth)
			return mode;
	}

	return 0;
}

static int
vbe_find_color_mode_xyd(int x, int y)
{
	int modenum;

	modenum = vbe_find_mode_xyd(x, y, 32);
	if (modenum == 0)
		modenum = vbe_find_mode_xyd(x, y, 16);

	return modenum;
}

static int
vbe_find_safe_mode(void)
{
	unsigned int i;
	int modenum;

	for (i = 0; i < __arraycount(vbe_safe_resolutions); i++) {
		modenum = vbe_find_color_mode_xyd(
		    vbe_safe_resolutions[i].width,
		    vbe_safe_resolutions[i].height);
		if (modenum != 0)
			return modenum;
	}

	return 0;
}

static int
vbe_try_safe_fallbacks(int requested_mode)
{
	unsigned int i;
	int depth, modenum;

	for (i = 0; i < __arraycount(vbe_safe_resolutions); i++) {
		for (depth = 32; depth >= 16; depth -= 16) {
			modenum = vbe_find_mode_xyd(
			    vbe_safe_resolutions[i].width,
			    vbe_safe_resolutions[i].height, depth);
			if (modenum == 0 || modenum == requested_mode)
				continue;

			printf("VBE: trying fallback mode 0x%x (%dx%dx%d)\n",
			    modenum, vbe_safe_resolutions[i].width,
			    vbe_safe_resolutions[i].height, depth);
			if (vbe_set_mode(modenum) == 0) {
				vbestate.modenum = modenum;
				printf("VBE: fallback mode 0x%x selected\n",
				    modenum);
				return 0;
			}
		}
	}

	return 1;
}

int
vbe_commit(void)
{
	int requested_mode = vbestate.modenum;

	if (requested_mode <= 0)
		return 1;
	if (vbe_set_mode(requested_mode) == 0)
		return 0;

	printf("WARNING: failed to set requested VBE mode 0x%x; "
	    "trying safe linear modes\n", requested_mode);
	if (vbe_try_safe_fallbacks(requested_mode) == 0)
		return 0;

	vbestate.modenum = 0;
	printf("WARNING: no safe VBE mode could be set; "
	    "continuing with the current display mode\n");
	return 1;
}

static int
vbe_find_mode(char *str)
{
	int x, y, depth;

	if (!vbe_parse_mode_str(str, &x, &y, &depth))
		return 0;

	return vbe_find_mode_xyd(x, y, depth);
}

static void
vbe_dump_mode(int modenum, struct modeinfoblock *mi)
{
	printf("0x%x=%dx%dx%d", modenum,
	    mi->XResolution, mi->YResolution, mi->BitsPerPixel);
}

static int
vbe_get_edid(int *pwidth, int *pheight)
{
	const uint8_t magic[] = EDID_MAGIC;
	int ddc_caps, ret;

	ddc_caps = biosvbe_ddc_caps();
	if (ddc_caps == 0) {
		return 1;
	}

	if (vbe_edid == NULL) {
		vbe_edid = alloc(128);
	}
	if (vbe_edid_valid == 0) {
		ret = biosvbe_ddc_read_edid(0, vbe_edid);
		if (ret != 0x004f)
			return 1;
		if (memcmp(vbe_edid, magic, sizeof(magic)) != 0)
			return 1;
		vbe_edid_valid = 1;
	}

	*pwidth = vbe_edid[EDID_DESC_BLOCK + 2] |
	    (((int)vbe_edid[EDID_DESC_BLOCK + 4] & 0xf0) << 4);
	*pheight = vbe_edid[EDID_DESC_BLOCK + 5] |
	    (((int)vbe_edid[EDID_DESC_BLOCK + 7] & 0xf0) << 4);

	return 0;
}

void
vbe_modelist(void)
{
	struct vbeinfoblock vbe;
	struct modeinfoblock mi;
	uint32_t farptr;
	uint16_t mode;
	int nmodes = 0, safety = 0;
	int ddc_caps, edid_width, edid_height;

	if (!vbe_check())
		return;

	ddc_caps = biosvbe_ddc_caps();
	if (ddc_caps & 3) {
		printf("DDC");
		if (ddc_caps & 1)
			printf(" [DDC1]");
		if (ddc_caps & 2)
			printf(" [DDC2]");

		if (vbe_get_edid(&edid_width, &edid_height) != 0)
			printf(": no EDID information\n");
		else
			printf(": EDID %dx%d\n", edid_width, edid_height);
	}

	printf("Modes: ");
	memset(&vbe, 0, sizeof(vbe));
	memcpy(vbe.VbeSignature, "VBE2", 4);
	if (biosvbe_info(&vbe) != 0x004f)
		goto done;
	if (memcmp(vbe.VbeSignature, "VESA", 4) != 0)
		goto done;
	farptr = vbe.VideoModePtr;
	if (farptr == 0)
		goto done;

	while ((mode = *(uint16_t *)vbe_farptr(farptr)) != 0xffff) {
		safety++;
		farptr += 2;
		if (safety == 100) {
			printf("[?] ");
			break;
		}
		if (biosvbe_get_mode_info(mode, &mi) != 0x004f)
			continue;
		/* we only care about linear modes here */
		if (vbe_mode_is_supported(&mi) == 0)
			continue;
		safety = 0;
		if (nmodes % 4 == 0)
			printf("\n");
		else
			printf("  ");
		vbe_dump_mode(mode, &mi);
		nmodes++;
	}

done:
	if (nmodes == 0)
		printf("none found");
	printf("\n");
}

/*
 * REGISTO PERSISTENTE DO MODO DE VIDEO (2026-12-20)
 *
 * `girotron_vesa_record()` (boot2.c) le o registo "GTVESA01" do LBA 1 do
 * disco fixo e chama esta funcao com "WxHxBB". A partir daqui o `vesa ...`
 * do BOOT.CFG (opcao 1 = "vesa on", opcoes 2..5 = "vesa 1024x768x32") deixa
 * de decidir: o modo do registo e' o escolhido pelo utilizador no painel do
 * monitor. Se o firmware nao tiver esse modo, o registo e' ignorado e fica o
 * `vesa` do BOOT.CFG (que tem fallbacks em vbe_commit()).
 */
static int vbe_override_active;
static int vbe_override_mode;

void
vbe_override_set(const char *mode)
{
	int modenum;

	if (mode == NULL || *mode == '\0')
		return;
	modenum = vbe_find_mode((char *)mode);
	if (modenum == 0) {
		printf("GiroTron: registo de video %s nao existe no firmware; "
		    "fica o vesa do BOOT.CFG\n", mode);
		return;
	}
	vbe_override_active = 1;
	vbe_override_mode = modenum;
	printf("GiroTron: registo de video do disco: %s (modo 0x%x)\n", mode,
	    modenum);
}

void
command_vesa(char *cmd)
{
	char arg[20];
	int modenum, edid_width, edid_height;

	if (!vbe_check())
		return;

	if (vbe_override_active) {
		vbestate.modenum = vbe_override_mode;
		return;
	}

	strlcpy(arg, cmd, sizeof(arg));

	if (strcmp(arg, "list") == 0) {
		vbe_modelist();
		return;
	}

	if (strcmp(arg, "disabled") == 0 || strcmp(arg, "off") == 0) {
		vbestate.modenum = 0;
		return;
	}

	if (strcmp(arg, "enabled") == 0 || strcmp(arg, "on") == 0) {
		if (vbe_get_edid(&edid_width, &edid_height) == 0) {
			modenum = vbe_find_color_mode_xyd(edid_width, edid_height);
			if (modenum == 0) {
				printf("EDID mode %dx%d has no supported 32/16-bit "
				    "linear framebuffer; trying safe modes\n",
				    edid_width, edid_height);
				modenum = vbe_find_safe_mode();
			}
		} else {
			printf("EDID unavailable; trying safe linear modes\n");
			modenum = vbe_find_safe_mode();
		}
		if (modenum == 0) {
			printf("no supported 32/16-bit VBE linear mode; "
			    "keeping VGA text mode\n");
			vbestate.modenum = 0;
			return;
		}
		printf("VBE: requested linear mode 0x%x\n", modenum);
	} else if (strncmp(arg, "0x", 2) == 0) {
		modenum = strtoul(arg, NULL, 0);
	} else if (strchr(arg, 'x') != NULL) {
		modenum = vbe_find_mode(arg);
		if (modenum == 0) {
			printf("mode %s not supported by firmware\n", arg);
			return;
		}
	} else {
		modenum = 0;
	}

	if (modenum >= 0x100) {
		vbestate.modenum = modenum;
		return;
	}

	printf("invalid flag, must be 'on', 'off', 'list', "
	    "a display mode, or a VBE mode number\n");
}
