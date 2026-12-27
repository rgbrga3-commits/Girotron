/*	$NetBSD: boot2.c,v 1.60 2013/08/30 16:42:17 jmcneill Exp $	*/

/*-
 * Copyright (c) 2008, 2009 The NetBSD Foundation, Inc.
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
 * Copyright (c) 2003
 *	David Laight.  All rights reserved
 * Copyright (c) 1996, 1997, 1999
 * 	Matthias Drochner.  All rights reserved.
 * Copyright (c) 1996, 1997
 * 	Perry E. Metzger.  All rights reserved.
 * Copyright (c) 1997
 *	Jason R. Thorpe.  All rights reserved
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 3. All advertising materials mentioning features or use of this software
 *    must display the following acknowledgements:
 *	This product includes software developed for the NetBSD Project
 *	by Matthias Drochner.
 *	This product includes software developed for the NetBSD Project
 *	by Perry E. Metzger.
 * 4. The names of the authors may not be used to endorse or promote products
 *    derived from this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
 * IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
 * OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
 * IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT
 * NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
 * DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
 * THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
 * THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

/* Based on stand/biosboot/main.c */

#include <sys/types.h>
#include <sys/reboot.h>
#include <sys/bootblock.h>

#include <lib/libsa/stand.h>
#include <lib/libsa/ufs.h>
#include <lib/libkern/libkern.h>

#include <libi386.h>
#include <bootmod.h>
#include <bootmenu.h>
#include <vbe.h>
#include "biosdisk_ll.h"
#include "devopen.h"

#ifdef SUPPORT_PS2
#include <biosmca.h>
#endif

extern struct x86_boot_params boot_params;

extern	const char bootprog_name[], bootprog_rev[], bootprog_kernrev[];

int errno;

int boot_biosdev;
daddr_t boot_biossector;

static const char * const names[][2] = {
	{ "netbsd", "netbsd.gz" },
	{ "onetbsd", "onetbsd.gz" },
	{ "netbsd.old", "netbsd.old.gz" },
};

#define NUMNAMES (sizeof(names)/sizeof(names[0]))
#define DEFFILENAME names[0][0]

#define MAXDEVNAME 16

static char *default_devname;
static int default_unit, default_partition;
static const char *default_filename;

char *sprint_bootsel(const char *);
void bootit(const char *, int, int);
void print_banner(void);
void boot2(int, uint64_t);

void	command_help(char *);
void	command_ls(char *);
void	command_quit(char *);
void	command_boot(char *);
void	command_dev(char *);
void	command_consdev(char *);
#ifndef SMALL
void	command_menu(char *);
#endif
void	command_modules(char *);
void	command_multiboot(char *);
void	command_nextboot(char *);
void	nextboot(void);
#ifdef __minix
void	command_load_mods(char *);
#endif

const struct bootblk_command commands[] = {
	{ "help",	command_help },
	{ "?",		command_help },
	{ "ls",		command_ls },
	{ "quit",	command_quit },
	{ "boot",	command_boot },
	{ "dev",	command_dev },
	{ "consdev",	command_consdev },
#ifndef SMALL
	{ "menu",	command_menu },
#endif
	{ "modules",	command_modules },
	{ "load",	module_add },
#ifdef __minix
	{ "load_mods",  command_load_mods },
#endif
	{ "multiboot",	command_multiboot },
	{ "nextboot",	command_nextboot },
	{ "vesa",	command_vesa },
	{ "splash",	splash_add },
	{ "rndseed",	rnd_add },
	{ "fs",		fs_add },
	{ "userconf",	userconf_add },
	{ NULL,		NULL },
};

/**
 * GiroTron: "Pular boot" - INT 0x18 (vetor de recuperacao da BIOS
 * Boot Specification). Faz o BIOS tentar o proximo dispositivo.
 */
void
command_nextboot(char *arg)
{
	printf("Pular boot: INT 0x18 (proximo dispositivo de arranque)...\n");
	nextboot();
	printf("INT 0x18 regressou (sem proximo dispositivo de boot).\n");
}

int
parsebootfile(const char *fname, char **fsname, char **devname,
	      int *unit, int *partition, const char **file)
{
	const char *col;

	*fsname = "ufs";
	*devname = default_devname;
	*unit = default_unit;
	*partition = default_partition;
	*file = default_filename;

	if (fname == NULL)
		return 0;

	if ((col = strchr(fname, ':')) != NULL) {	/* device given */
		static char savedevname[MAXDEVNAME+1];
		int devlen;
		int u = 0, p = 0;
		int i = 0;

		devlen = col - fname;
		if (devlen > MAXDEVNAME)
			return EINVAL;

#define isvalidname(c) ((c) >= 'a' && (c) <= 'z')
		if (!isvalidname(fname[i]))
			return EINVAL;
		do {
			savedevname[i] = fname[i];
			i++;
		} while (isvalidname(fname[i]));
		savedevname[i] = '\0';

#define isnum(c) ((c) >= '0' && (c) <= '9')
		if (i < devlen) {
			if (!isnum(fname[i]))
				return EUNIT;
			do {
				u *= 10;
				u += fname[i++] - '0';
			} while (isnum(fname[i]));
		}

#define isvalidpart(c) ((c) >= 'a' && (c) <= 'z')
		if (i < devlen) {
			if (!isvalidpart(fname[i]))
				return EPART;
			p = fname[i++] - 'a';
		}

		if (i != devlen)
			return ENXIO;

		*devname = savedevname;
		*unit = u;
		*partition = p;
		fname = col + 1;
	}

	if (*fname)
		*file = fname;

	return 0;
}

char *
sprint_bootsel(const char *filename)
{
	char *fsname, *devname;
	int unit, partition;
	const char *file;
	static char buf[80];

	if (parsebootfile(filename, &fsname, &devname, &unit,
			  &partition, &file) == 0) {
		sprintf(buf, "%s%d%c:%s", devname, unit, 'a' + partition, file);
		return buf;
	}
	return "(invalid)";
}

static void
clearit(void)
{

	if (bootconf.clear)
		clear_pc_screen();
}

void
bootit(const char *filename, int howto, int tell)
{

	if (tell) {
		printf("booting %s", sprint_bootsel(filename));
		if (howto)
			printf(" (howto 0x%x)", howto);
		printf("\n");
	}

	if (exec_netbsd(filename, 0, howto, boot_biosdev < 0x80, clearit) < 0)
		printf("boot: %s: %s\n", sprint_bootsel(filename),
		       strerror(errno));
	else
		printf("boot returned\n");
}

void
print_banner(void)
{

	clearit();
#ifndef SMALL
	int n;
	if (bootconf.banner[0]) {
		for (n = 0; bootconf.banner[n] && n < MAXBANNER; n++) 
			printf("%s\n", bootconf.banner[n]);
	} else {
#endif /* !SMALL */
#ifndef __minix
		printf("\n"
		       ">> %s, Revision %s (from NetBSD %s)\n"
		       ">> Memory: %d/%d k\n",
		       bootprog_name, bootprog_rev, bootprog_kernrev,
		       getbasemem(), getextmem());
#else
		printf("\n"
			"--- Welcome to MINIX 3. This is the boot monitor. ---\n"
			"Memory: %d/%d k\n",
			getbasemem(), getextmem());
#endif

#ifndef SMALL
	}
#endif /* !SMALL */
}

/*
 * REGISTO PERSISTENTE DO MODO DE VIDEO (2026-12-20, relato 4 do PC real)
 *
 * O painel do monitor do GiroTron grava "GTVESA01" + largura/altura/bpp no
 * LBA 1 do disco fixo (o ISO/BOOT.CFG do pendrive NAO e' gravavel: nao ha
 * driver de escrita USB). Aqui, antes do menu, le-se esse sector dos discos
 * 0x80..0x83 e, se o registo for valido, o modo passa a ser o do registo --
 * `vbe_override_set()` faz com que o `vesa ...` do BOOT.CFG deixe de decidir.
 *
 * O registo vive entre o MBR (LBA 0) e a 1a particao (normalmente LBA 2048):
 * o desktop so' o grava quando a 1a particao comeca em LBA >= 2.
 */
#define GIROTRON_VESA_MAGIC "GTVESA01"

static unsigned int
girotron_le32(const unsigned char *p)
{
	return (unsigned int)p[0] | ((unsigned int)p[1] << 8) |
	    ((unsigned int)p[2] << 16) | ((unsigned int)p[3] << 24);
}

static void
girotron_vesa_record(void)
{
	struct biosdisk_ll ll;
	unsigned char buf[512];
	unsigned int width, height, bpp, sum, i;
	char mode[24];
	int dev;

	for (dev = 0x80; dev <= 0x83; dev++) {
		memset(&ll, 0, sizeof(ll));
		ll.dev = dev;
		if (set_geometry(&ll, NULL) != 0)
			continue;
		if (ll.type != BIOSDISK_TYPE_HD)
			continue;
		if (readsects(&ll, 1, 1, (char *)buf, 0) != 0)
			continue;
		if (memcmp(buf, GIROTRON_VESA_MAGIC, 8) != 0)
			continue;
		width = girotron_le32(buf + 8);
		height = girotron_le32(buf + 12);
		bpp = girotron_le32(buf + 16);
		sum = 0;
		for (i = 0; i < 20; i++)
			sum += buf[i];
		if (girotron_le32(buf + 20) != sum)
			continue;
		if (width < 640 || width > 4096 || height < 480 ||
		    height > 4096 || (bpp != 16 && bpp != 32))
			continue;
		snprintf(mode, sizeof(mode), "%ux%ux%u", width, height, bpp);
		vbe_override_set(mode);
		return;
	}
}

/*
 * SENHA DE ARRANQUE (2026-12-21)
 *
 * O desktop grava `"GTPASS01"` + versao/kdf/iteracoes/salt/hash/CRC32 no LBA 2
 * do disco fixo. A confirmacao da senha e' feita AQUI, no monitor, e ANTES do
 * menu de opcoes de inicializacao: le-se APENAS o LBA 2 (int 13h, via
 * `readsects`) dos discos 0x80..0x83 e, se o registo for valido (magic +
 * versao + kdf + CRC32), pede-se a senha. A senha e' conferida com o mesmo KDF
 * do desktop (SHA-256 iterado com salt) e so' depois de aceite o menu aparece.
 *
 * O desktop ja' nao pede senha: a interface entra directamente. O registo tem
 * 512 B (o LBA 2); o cabecalho ocupa 64 B e a senha nao vai para o setor (so'
 * o hash), por isso o tamanho maximo da senha e' o que cabe no espaco restante
 * do LBA: GIROTRON_PASS_MAX = 512 - 64 = 448 caracteres. Acima disso o
 * comando `senha` (shell/console) recusa gravar e o prompt recusa a entrada.
 */
#define GIROTRON_PASS_MAGIC "GTPASS01"
#define GIROTRON_PASS_LBA 2
#define GIROTRON_PASS_SECTOR 512
#define GIROTRON_PASS_HEADER 64
#define GIROTRON_PASS_MAX (GIROTRON_PASS_SECTOR - GIROTRON_PASS_HEADER)
#define GIROTRON_PASS_SALT_LEN 16
#define GIROTRON_PASS_HASH_LEN 32
#define GIROTRON_PASS_TRIES 3

static unsigned int
girotron_crc32(const unsigned char *data, unsigned int length)
{
	unsigned int crc = 0xFFFFFFFFu;
	unsigned int i;
	int bit;

	for (i = 0; i < length; i++) {
		crc ^= data[i];
		for (bit = 0; bit < 8; bit++)
			crc = (crc & 1u) ? (crc >> 1) ^ 0xEDB88320u : (crc >> 1);
	}
	return crc ^ 0xFFFFFFFFu;
}

/*
 * SHA-256 + KDF da senha (o mesmo do desktop, `pass_kdf` em
 * girotron_desktop.c): SHA-256(salt || senha) e depois
 * SHA-256(hash || salt) repetido `iteracoes - 1` vezes.
 */
struct girotron_sha256 {
	uint32_t state[8];
	uint64_t bits;
	unsigned char block[64];
	size_t used;
};

static const uint32_t girotron_sha_k[64] = {
	0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u,
	0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
	0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u,
	0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
	0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu,
	0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
	0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u,
	0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
	0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u,
	0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
	0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u,
	0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
	0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u,
	0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
	0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u,
	0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u
};

static uint32_t
girotron_rotr(uint32_t value, unsigned int bits)
{
	return (value >> bits) | (value << (32u - bits));
}

static void
girotron_sha256_block(struct girotron_sha256 *ctx, const unsigned char *p)
{
	uint32_t w[64];
	uint32_t a, b, c, d, e, f, g, h;
	int i;

	for (i = 0; i < 16; i++)
		w[i] = ((uint32_t)p[i * 4] << 24) |
		    ((uint32_t)p[i * 4 + 1] << 16) |
		    ((uint32_t)p[i * 4 + 2] << 8) | (uint32_t)p[i * 4 + 3];
	for (i = 16; i < 64; i++) {
		uint32_t s0 = girotron_rotr(w[i - 15], 7) ^
		    girotron_rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
		uint32_t s1 = girotron_rotr(w[i - 2], 17) ^
		    girotron_rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);

		w[i] = w[i - 16] + s0 + w[i - 7] + s1;
	}
	a = ctx->state[0]; b = ctx->state[1]; c = ctx->state[2];
	d = ctx->state[3]; e = ctx->state[4]; f = ctx->state[5];
	g = ctx->state[6]; h = ctx->state[7];
	for (i = 0; i < 64; i++) {
		uint32_t s1 = girotron_rotr(e, 6) ^ girotron_rotr(e, 11) ^
		    girotron_rotr(e, 25);
		uint32_t ch = (e & f) ^ ((~e) & g);
		uint32_t t1 = h + s1 + ch + girotron_sha_k[i] + w[i];
		uint32_t s0 = girotron_rotr(a, 2) ^ girotron_rotr(a, 13) ^
		    girotron_rotr(a, 22);
		uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
		uint32_t t2 = s0 + maj;

		h = g; g = f; f = e; e = d + t1;
		d = c; c = b; b = a; a = t1 + t2;
	}
	ctx->state[0] += a; ctx->state[1] += b; ctx->state[2] += c;
	ctx->state[3] += d; ctx->state[4] += e; ctx->state[5] += f;
	ctx->state[6] += g; ctx->state[7] += h;
}

static void
girotron_sha256_init(struct girotron_sha256 *ctx)
{
	ctx->state[0] = 0x6a09e667u; ctx->state[1] = 0xbb67ae85u;
	ctx->state[2] = 0x3c6ef372u; ctx->state[3] = 0xa54ff53au;
	ctx->state[4] = 0x510e527fu; ctx->state[5] = 0x9b05688cu;
	ctx->state[6] = 0x1f83d9abu; ctx->state[7] = 0x5be0cd19u;
	ctx->bits = 0;
	ctx->used = 0;
}

static void
girotron_sha256_update(struct girotron_sha256 *ctx, const void *data,
    size_t length)
{
	const unsigned char *bytes = (const unsigned char *)data;

	ctx->bits += (uint64_t)length * 8u;
	while (length > 0) {
		size_t take = 64u - ctx->used;

		if (take > length)
			take = length;
		memcpy(ctx->block + ctx->used, bytes, take);
		ctx->used += take;
		bytes += take;
		length -= take;
		if (ctx->used == 64u) {
			girotron_sha256_block(ctx, ctx->block);
			ctx->used = 0;
		}
	}
}

static void
girotron_sha256_final(struct girotron_sha256 *ctx, unsigned char out[32])
{
	uint64_t bits = ctx->bits;
	size_t i;

	ctx->block[ctx->used++] = 0x80;
	if (ctx->used > 56u) {
		while (ctx->used < 64u)
			ctx->block[ctx->used++] = 0;
		girotron_sha256_block(ctx, ctx->block);
		ctx->used = 0;
	}
	while (ctx->used < 56u)
		ctx->block[ctx->used++] = 0;
	for (i = 0; i < 8; i++)
		ctx->block[56 + i] = (unsigned char)(bits >> (56 - i * 8));
	girotron_sha256_block(ctx, ctx->block);
	for (i = 0; i < 8; i++) {
		out[i * 4] = (unsigned char)(ctx->state[i] >> 24);
		out[i * 4 + 1] = (unsigned char)(ctx->state[i] >> 16);
		out[i * 4 + 2] = (unsigned char)(ctx->state[i] >> 8);
		out[i * 4 + 3] = (unsigned char)(ctx->state[i]);
	}
}

static void
girotron_pass_kdf(const char *password,
    const unsigned char salt[GIROTRON_PASS_SALT_LEN], unsigned int iterations,
    unsigned char out[GIROTRON_PASS_HASH_LEN])
{
	struct girotron_sha256 ctx;
	unsigned char buffer[GIROTRON_PASS_HASH_LEN];
	unsigned int i;

	girotron_sha256_init(&ctx);
	girotron_sha256_update(&ctx, salt, GIROTRON_PASS_SALT_LEN);
	girotron_sha256_update(&ctx, password, strlen(password));
	girotron_sha256_final(&ctx, out);
	for (i = 1; i < iterations; i++) {
		girotron_sha256_init(&ctx);
		girotron_sha256_update(&ctx, out, GIROTRON_PASS_HASH_LEN);
		girotron_sha256_update(&ctx, salt, GIROTRON_PASS_SALT_LEN);
		girotron_sha256_final(&ctx, buffer);
		memcpy(out, buffer, GIROTRON_PASS_HASH_LEN);
	}
}

/* Parametros do registo lido do LBA 2 (preenchidos por girotron_pass_record). */
static unsigned char girotron_pass_salt[GIROTRON_PASS_SALT_LEN];
static unsigned char girotron_pass_hash[GIROTRON_PASS_HASH_LEN];
static unsigned int girotron_pass_iterations;

/*
 * Le APENAS o LBA 2 (int 13h via `readsects`) dos discos 0x80..0x83.
 * Devolve 1 e guarda salt/hash/iteracoes se o registo for valido
 * (magic + versao + kdf + CRC32); 0 se nao houver senha definida.
 */
static int
girotron_pass_record(void)
{
	struct biosdisk_ll ll;
	unsigned char buf[GIROTRON_PASS_SECTOR];
	unsigned int iterations;
	int dev;

	for (dev = 0x80; dev <= 0x83; dev++) {
		memset(&ll, 0, sizeof(ll));
		ll.dev = dev;
		if (set_geometry(&ll, NULL) != 0)
			continue;
		if (ll.type != BIOSDISK_TYPE_HD)
			continue;
		if (readsects(&ll, GIROTRON_PASS_LBA, 1, (char *)buf, 0) != 0)
			continue;
		if (memcmp(buf, GIROTRON_PASS_MAGIC, 8) != 0)
			continue;
		if (buf[8] != 1 || buf[9] != 1)
			continue;
		if (girotron_le32(buf + 60) != girotron_crc32(buf, 60))
			continue;
		iterations = (unsigned int)buf[10] |
		    ((unsigned int)buf[11] << 8);
		if (iterations < 1)
			continue;
		girotron_pass_iterations = iterations;
		memcpy(girotron_pass_salt, buf + 12, GIROTRON_PASS_SALT_LEN);
		memcpy(girotron_pass_hash, buf + 28, GIROTRON_PASS_HASH_LEN);
		/* O printf do stand nao suporta largura ("%02x"): usa-se "%x". */
		printf("GiroTron: senha de arranque (disco 0x%x, LBA %d)\n",
		    dev, GIROTRON_PASS_LBA);
		return 1;
	}
	return 0;
}

/*
 * Le a senha do teclado sem a mostrar (ecoa `*`). Devolve o comprimento e
 * poe *too_long = 1 quando o utilizador escreve mais do que o LBA 2 admite
 * (GIROTRON_PASS_MAX = 512 - 64 = 448 caracteres) -- a linha continua a ser
 * consumida ate' ao ENTER para a mensagem de erro aparecer uma so' vez.
 */
static int
girotron_pass_read(char *out, unsigned int capacity, int *too_long)
{
	unsigned int length = 0;
	int c, ch;

	*too_long = 0;
	for (;;) {
		c = getchar_ex();
		ch = c & 0xff;
		if (ch == '\r' || ch == '\n') {
			printf("\n");
			out[length] = '\0';
			return (int)length;
		}
		if (ch == '\b' || ch == 0x7f) {
			if (length > 0) {
				length--;
				printf("\b \b");
			}
			continue;
		}
		if (ch == 0x15) {	/* Ctrl+U: limpa a linha */
			while (length > 0) {
				length--;
				printf("\b \b");
			}
			continue;
		}
		if (ch < 0x20 || ch >= 0x7f)
			continue;
		if (length + 1 >= capacity) {
			*too_long = 1;
			continue;
		}
		out[length++] = (char)ch;
		putchar('*');
	}
}

static int
girotron_pass_check(const char *password)
{
	unsigned char hash[GIROTRON_PASS_HASH_LEN];
	unsigned char diff = 0;
	unsigned int i;

	girotron_pass_kdf(password, girotron_pass_salt,
	    girotron_pass_iterations, hash);
	for (i = 0; i < GIROTRON_PASS_HASH_LEN; i++)
		diff |= (unsigned char)(hash[i] ^ girotron_pass_hash[i]);
	return diff == 0;
}

/*
 * Porta da senha: chamada em boot2() ANTES do menu de opcoes de
 * inicializacao (`doboottypemenu`). Sem registo no LBA 2 nao faz nada.
 */
static void
girotron_pass_gate(void)
{
	static char line[GIROTRON_PASS_MAX + 1];
	int attempt, length, too_long;

	if (!girotron_pass_record())
		return;
	for (attempt = 1; ; attempt++) {
		printf("Senha: ");
		length = girotron_pass_read(line, sizeof(line), &too_long);
		if (too_long) {
			printf("GiroTron: senha demasiado longa; o LBA %d admite "
			    "ate %d caracteres.\n", GIROTRON_PASS_LBA,
			    GIROTRON_PASS_MAX);
			attempt--;
			continue;
		}
		if (length == 0) {
			printf("GiroTron: digite a senha.\n");
			attempt--;
			continue;
		}
		if (girotron_pass_check(line)) {
			printf("GiroTron: senha aceite.\n");
			return;
		}
		printf("GiroTron: senha incorrecta (%d/%d).\n", attempt,
		    GIROTRON_PASS_TRIES);
		if (attempt >= GIROTRON_PASS_TRIES) {
			printf("GiroTron: arranque bloqueado (sem senha "
			    "valida). Reiniciando...\n");
			wait_sec(3);
			reboot();
		}
	}
}

/*
 * Called from the initial entry point boot_start in biosboot.S
 *
 * biosdev: BIOS drive number the system booted from
 * biossector: Sector number of the NetBSD partition
 */
void
boot2(int biosdev, uint64_t biossector)
{
	extern char twiddle_toggle;
	int currname;
	char c;

	twiddle_toggle = 1;	/* no twiddling until we're ready */

	initio(boot_params.bp_consdev);

#ifdef SUPPORT_PS2
	biosmca();
#endif
	gateA20();

	boot_modules_enabled = !(boot_params.bp_flags
				 & X86_BP_FLAGS_NOMODULES);
	if (boot_params.bp_flags & X86_BP_FLAGS_RESET_VIDEO)
		biosvideomode();

	vbe_init();

	/* need to remember these */
	boot_biosdev = biosdev;
	boot_biossector = biossector;

	/* try to set default device to what BIOS tells us */
	bios2dev(biosdev, biossector, &default_devname, &default_unit,
		 &default_partition);

	/* if the user types "boot" without filename */
	default_filename = DEFFILENAME;

#ifndef SMALL
	if (!(boot_params.bp_flags & X86_BP_FLAGS_NOBOOTCONF)) {
		parsebootconf(BOOTCONF);
		/*
		 * Registo persistente do modo de video no disco fixo (LBA 1):
		 * manda sobre o `vesa` do BOOT.CFG (ver vbe_override_set).
		 */
		girotron_vesa_record();
	} else {
		bootconf.timeout = boot_params.bp_timeout;
	}
	

	/*
	 * If console set in boot.cfg, switch to it.
	 * This will print the banner, so we don't need to explicitly do it
	 */
	if (bootconf.consdev)
		command_consdev(bootconf.consdev);
	else 
		print_banner();

	/*
	 * SENHA (2026-12-21): a confirmacao e' feita aqui, no monitor, e
	 * ANTES do menu de opcoes de inicializacao. Le-se apenas o LBA 2 do
	 * disco fixo (int 13h); sem registo valido o arranque segue normal.
	 */
	girotron_pass_gate();

	/* Display the menu, if applicable */
	twiddle_toggle = 0;
	if (bootconf.nummenu > 0) {
		/* Does not return */
		doboottypemenu();
	}

#else
	twiddle_toggle = 0;
	print_banner();
#endif

	printf("Press return to boot now, any other key for boot menu\n");
	for (currname = 0; currname < NUMNAMES; currname++) {
		printf("booting %s - starting in ",
		       sprint_bootsel(names[currname][0]));

#ifdef SMALL
		c = awaitkey(boot_params.bp_timeout, 1);
#else
		c = awaitkey((bootconf.timeout < 0) ? 0 : bootconf.timeout, 1);
#endif
		if ((c != '\r') && (c != '\n') && (c != '\0')) {
		    if ((boot_params.bp_flags & X86_BP_FLAGS_PASSWORD) == 0) {
			/* do NOT ask for password */
			bootmenu(); /* does not return */
		    } else {
			/* DO ask for password */
			if (check_password((char *)boot_params.bp_password)) {
			    /* password ok */
			    printf("type \"?\" or \"help\" for help.\n");
			    bootmenu(); /* does not return */
			} else {
			    /* bad password */
			    printf("Wrong password.\n");
			    currname = 0;
			    continue;
			}
		    }
		}

		/*
		 * try pairs of names[] entries, foo and foo.gz
		 */
		/* don't print "booting..." again */
		bootit(names[currname][0], 0, 0);
		/* since it failed, try compressed bootfile. */
		bootit(names[currname][1], 0, 1);
	}

	bootmenu();	/* does not return */
}

/* ARGSUSED */
void
command_help(char *arg)
{

	printf("commands are:\n"
	       "boot [xdNx:][filename] [-12acdqsvxz]\n"
	       "     (ex. \"hd0a:netbsd.old -s\"\n"
	       "ls [path]\n"
	       "dev xd[N[x]]:\n"
	       "consdev {pc|com[0123]|com[0123]kbd|auto}\n"
	       "vesa {modenum|on|off|enabled|disabled|list}\n"
#ifndef SMALL
	       "menu (reenters boot menu, if defined in boot.cfg)\n"
#endif
	       "modules {on|off|enabled|disabled}\n"
	       "load {path_to_module}\n"
#if defined(__minix)
	       "load_mods {path_to_modules}, pattern might be used\n"
#endif /* defined(__minix) */
	       "multiboot [xdNx:][filename] [<args>]\n"
	       "userconf {command}\n"
	       "rndseed {path_to_rndseed_file}\n"
	       "help|?\n"
	       "quit\n");
}

void
command_ls(char *arg)
{
	const char *save = default_filename;

	default_filename = "/";
#if !defined(__minix)
	ls(arg);
#else
	ls(arg, NULL);
#endif /* !defined(__minix) */
	default_filename = save;
}

#if defined(__minix)
void
command_load_mods(char *arg)
{
	const char *save = default_filename;

	default_filename = "/";
	ls(arg, module_add);
	default_filename = save;
}
#endif /* defined(__minix) */

/* ARGSUSED */
void
command_quit(char *arg)
{

	printf("Exiting...\n");
	delay(1000000);
	reboot();
	/* Note: we shouldn't get to this point! */
	panic("Could not reboot!");
}

void
command_boot(char *arg)
{
	char *filename;
	int howto, tell;

	if (!parseboot(arg, &filename, &howto))
		return;

	tell = ((howto & AB_VERBOSE) != 0);
	if (filename != NULL) {
		bootit(filename, howto, tell);
	} else {
		int i;

#ifndef SMALL
		bootdefault();
#endif
		for (i = 0; i < NUMNAMES; i++) {
			bootit(names[i][0], howto, tell);
			bootit(names[i][1], howto, tell);
		}
	}
}

void
command_dev(char *arg)
{
	static char savedevname[MAXDEVNAME + 1];
	char *fsname, *devname;
	const char *file; /* dummy */

	if (*arg == '\0') {
		biosdisk_probe();
		printf("default %s%d%c\n", default_devname, default_unit,
		       'a' + default_partition);
		return;
	}

	if (strchr(arg, ':') == NULL ||
	    parsebootfile(arg, &fsname, &devname, &default_unit,
			  &default_partition, &file)) {
		command_help(NULL);
		return;
	}

	/* put to own static storage */
	strncpy(savedevname, devname, MAXDEVNAME + 1);
	default_devname = savedevname;
}

static const struct cons_devs {
	const char	*name;
	u_int		tag;
} cons_devs[] = {
	{ "pc",		CONSDEV_PC },
	{ "com0",	CONSDEV_COM0 },
	{ "com1",	CONSDEV_COM1 },
	{ "com2",	CONSDEV_COM2 },
	{ "com3",	CONSDEV_COM3 },
	{ "com0kbd",	CONSDEV_COM0KBD },
	{ "com1kbd",	CONSDEV_COM1KBD },
	{ "com2kbd",	CONSDEV_COM2KBD },
	{ "com3kbd",	CONSDEV_COM3KBD },
	{ "auto",	CONSDEV_AUTO },
	{ NULL,		0 }
};

void
command_consdev(char *arg)
{
	const struct cons_devs *cdp;

	for (cdp = cons_devs; cdp->name; cdp++) {
		if (strcmp(arg, cdp->name) == 0) {
			initio(cdp->tag);
			print_banner();
			return;
		}
	}
	printf("invalid console device.\n");
}

#ifndef SMALL
/* ARGSUSED */
void
command_menu(char *arg)
{

	if (bootconf.nummenu > 0) {
		/* Does not return */
		doboottypemenu();
	} else {
		printf("No menu defined in boot.cfg\n");
	}
}
#endif /* !SMALL */

void
command_modules(char *arg)
{

	if (strcmp(arg, "enabled") == 0 ||
	    strcmp(arg, "on") == 0)
		boot_modules_enabled = true;
	else if (strcmp(arg, "disabled") == 0 ||
	    strcmp(arg, "off") == 0)
		boot_modules_enabled = false;
	else
		printf("invalid flag, must be 'enabled' or 'disabled'.\n");
}

void
command_multiboot(char *arg)
{
	char *filename;

	filename = arg;
	if (exec_multiboot(filename, gettrailer(arg)) < 0)
		printf("multiboot: %s: %s\n", sprint_bootsel(filename),
		       strerror(errno));
	else
		printf("boot returned\n");
}

