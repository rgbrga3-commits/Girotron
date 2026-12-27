#!/bin/sh
#
# Build the 15b-lineage image with the four USB host controllers.
#
# 15b is the only product lineage. Its boot menu is
#   menu=1 - GiroTron (VBE; HDC USB auto 0xDA)
#   menu=2 - Shell MINIX (login; sem HDC/USB)
# and the image keeps the 0xDA (raw HDC) and 0xDB (log) partitions of the
# reference. The RAM-root builder is only ever a donor whose RAM-root module is
# merged into the reference: the image it produces by itself has the other menu
# ("VBE reduzido 800x600", "USB experimental") and must not be shipped.
#
# Usage:
#   wsl -d GiroTronUbuntu2204 --exec sh \
#       /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/Build-GiroTron-15b-UsbDrivers-Image.sh \
#       [output-image] [reference-15b-image]
#
# The canonical HID-proof image is the only permitted reference. Its SHA-256 is
# checked before source synchronization; the final-image builder checks it again.
#
# The SYS_AI wrapper also uses this same pinned image and BOOT.CFG. Older R46,
# v13, restoration, and donor images are historical and are not build inputs.
#
set -eu

PROJECT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
OUTPUT_IMAGE=${1:-_tools/downloads/girotron-15b-usb-drivers-20261122.img}
REFERENCE_IMAGE=${2:-_tools/downloads/girotron-15b-hid-proof-ohci-interrupt-idle-v1.img}
EXPECTED_REFERENCE_SHA256=5f1fe42df4e053a5caa4a178fb15feba0a7e71cce537de5f303fe9b815afc1c9

MINIX_SRC=${MINIX_SRC:-/root/minix-src}
MINIX_OBJ=${MINIX_OBJ:-/root/obj.i386}
DESTDIR=${DESTDIR:-$MINIX_OBJ/destdir.i386}
export MINIX_SRC MINIX_OBJ DESTDIR

cd "$PROJECT_DIR"

if [ ! -f "$REFERENCE_IMAGE" ]; then
	echo "15b reference image not found: $REFERENCE_IMAGE" >&2
	exit 1
fi
ACTUAL_REFERENCE_SHA256=$(sha256sum "$REFERENCE_IMAGE" | cut -d ' ' -f 1)
if [ "$ACTUAL_REFERENCE_SHA256" != "$EXPECTED_REFERENCE_SHA256" ]; then
	echo "Refusing a non-canonical 15b reference image: $REFERENCE_IMAGE" >&2
	echo "Expected SHA-256: $EXPECTED_REFERENCE_SHA256" >&2
	echo "Actual SHA-256:   $ACTUAL_REFERENCE_SHA256" >&2
	exit 1
fi
if [ -e "$OUTPUT_IMAGE" ]; then
	echo "Refusing to overwrite existing output: $OUTPUT_IMAGE" >&2
	exit 1
fi

# apply-girotron-minix-patches.sh syncs base/i386/Makefile, base/i386/usbd_i386.c
# and hcd/xhci/xhci.c by name (refusing when the MINIX tree already differs) and
# copies the rest of the directory with "cp -Rn", which never replaces an
# existing file. The USB sources are therefore copied here, so an edit in this
# project always reaches the build.
sync_minix_file()
{
	source_file=$PROJECT_DIR/$1
	target_file=$MINIX_SRC/$1

	mkdir -p "$(dirname "$target_file")"
	if cmp -s "$source_file" "$target_file"; then
		return 0
	fi
	cp -- "$source_file" "$target_file"
	echo "Synced into the MINIX tree: $1"
}

sync_minix_file minix/drivers/usb/usbd/usbd.conf
sync_minix_file minix/drivers/usb/usb_hid/usb_hid.c
sync_minix_file minix/drivers/usb/usb_hid/usb_hid.cfg
sync_minix_file minix/drivers/usb/usb_hid/usb_hid.conf
sync_minix_file minix/drivers/usb/usb_hid/Makefile
sync_minix_file minix/drivers/usb/usbd/base/i386/Makefile
sync_minix_file minix/drivers/usb/usbd/base/i386/usbd_i386.c
sync_minix_file minix/drivers/usb/usbd/hcd/xhci/xhci.c
sync_minix_file minix/drivers/usb/usbd/hcd/uhci/uhci.c
# The HCD core carries the control-transfer diagnostics that showed where the
# enumeration stops, so it is synced together with the HCDs.
sync_minix_file minix/drivers/usb/usbd/hcd/hcd.c
sync_minix_file minix/drivers/usb/usbd/hcd/hcd_schedule.c
sync_minix_file minix/drivers/usb/usbd/hcd/hcd_ddekit.c
sync_minix_file minix/drivers/usb/usbd/include/usbd/hcd_schedule.h
sync_minix_file minix/drivers/usb/usbd/hcd/ehci/ehci.c
sync_minix_file minix/drivers/usb/usbd/hcd/ohci/ohci.c
# O usbd passa a escrever as mensagens do HCD em /var/run/girotron-hdc.log, que
# o painel do desktop mostra no ecra: sem porta serie e a unica forma de ver o
# motivo da falha do controlador USB em hardware real.
sync_minix_file minix/drivers/usb/usbd/base/usbd.c
sync_minix_file minix/drivers/usb/usbd/include/usbd/usbd_common.h

# A biblioteca DDEKit tambem e nossa: o servidor de URBs (contadores e rasto
# sem bloquear no tty00), o cliente (contador escrito ANTES do envio, que diz se
# o driver chega a submeter), o semaforo com timeout real e a dispatcher com os
# contadores em memoria. Sem estas linhas uma reconstrucao voltava a usar as
# copias antigas do /root/minix-src (o copy_missing_tree nunca substitui o que
# ja existe) e as correcoes desapareciam da imagem sem aviso.
sync_minix_file minix/lib/libddekit/src/usb_server.c
sync_minix_file minix/lib/libddekit/src/usb_client.c
sync_minix_file minix/lib/libddekit/src/semaphore.c
sync_minix_file minix/lib/libddekit/src/dde.c

# O Makefile do comando girotron passou a incluir girotron_fat.c (biblioteca
# FAT12/16/32 usada pelo explorador Eolite). O copy_missing_tree nao substitui
# ficheiros que ja existem na arvore MINIX, pelo que o Makefile e sincronizado
# aqui para que a biblioteca seja mesmo compilada e ligada.
sync_minix_file minix/commands/girotron/Makefile
sync_minix_file minix/commands/girotron/girotron.c
sync_minix_file minix/commands/girotron/girotron_ipc_client.c
sync_minix_file minix/commands/girotron/girotron_fat.h
sync_minix_file minix/commands/girotron/girotron_fat.c
# A Eolita passou a escolher o tipo de volume na montagem (FAT ou NTFS) e a
# listar/ler NTFS com girotron_ntfs.c, que o Makefile acima compila e liga.
sync_minix_file minix/commands/girotron/girotron_ntfs.h
sync_minix_file minix/commands/girotron/girotron_ntfs.c
sync_minix_file minix/commands/girotron/girotron_desktop.c
# Rede e pacotes (2026-12-02): cliente HTTP, gzip/DEFLATE, tar e o gestor de
# pacotes embutido. Sem estas linhas o copy_missing_tree copiava os ficheiros
# novos (nao existem na arvore) mas o Makefile sincronizado tambem os tem de
# encontrar -- e uma segunda reconstrucao tem de substituir o que ja existe.
sync_minix_file minix/commands/girotron/girotron_http.h
sync_minix_file minix/commands/girotron/girotron_http.c
sync_minix_file minix/commands/girotron/girotron_inflate.h
sync_minix_file minix/commands/girotron/girotron_inflate.c
sync_minix_file minix/commands/girotron/girotron_tar.h
sync_minix_file minix/commands/girotron/girotron_tar.c
sync_minix_file minix/commands/girotron/girotron_pkg.h
sync_minix_file minix/commands/girotron/girotron_pkg.c

# GiroTron: framebuffer TRANSPARENTE. O fb.c do projeto (sem o logo de
# arranque/reinicio, ver girotron_fb_transparent) e forcado na arvore MINIX
# para que o logo do driver de video deixe de cobrir os logs de carregamento.
# Substitui o patch hide-fb-bootlogo (retirado de apply-...-patches.sh), que
# so removia a chamada ao logo de arranque e nunca chegava a aplicar.
sync_minix_file minix/drivers/video/fb/fb.c

# O driver AHCI ganhou um interruptor geral por sysenv ("ahci=0" ou
# "no_ahci=1") e a lista de unidades passou a aceitar "ahci0_devices" /
# "ahci_devices" alem de "ahci0_map". O ficheiro e sincronizado aqui porque a
# arvore MINIX ja o tem e o copy_missing_tree nao substitui o que existe.
sync_minix_file minix/drivers/storage/ahci/ahci.c

# --- Subsistema minixai (motor Mamba/SSM + daemon de rede binario) ---------
# O cabecalho comum define o protocolo de fio e a ABI das arenas; os dois
# consumidores (ai_netd e minixai) compilam o motor a partir de
# lib/libminixai/Makefile.inc.
sync_minix_file minix/include/minix/minixai.h

sync_minix_file minix/lib/libminixai/Makefile.inc
sync_minix_file minix/lib/libminixai/mamba.h
sync_minix_file minix/lib/libminixai/kernels.inc
sync_minix_file minix/lib/libminixai/kernels_impl.h
sync_minix_file minix/lib/libminixai/kernels_scalar.c
sync_minix_file minix/lib/libminixai/kernels_avx.c
sync_minix_file minix/lib/libminixai/dispatch.c
sync_minix_file minix/lib/libminixai/kernel_test.h
sync_minix_file minix/lib/libminixai/kernel_test.c
sync_minix_file minix/lib/libminixai/model.c

sync_minix_file minix/servers/minixai/Makefile
sync_minix_file minix/servers/minixai/main.c
sync_minix_file minix/servers/minixai_kernel_test/Makefile
sync_minix_file minix/servers/minixai_kernel_test/main.c

sync_minix_file minix/usr.bin/minixai/Makefile
sync_minix_file minix/usr.bin/minixai/minixai.c
sync_minix_file minix/usr.bin/minixai/minixai_exit.c

echo "GiroTron 15b image with the USB host drivers"
echo "  reference=$REFERENCE_IMAGE"
echo "  output=$OUTPUT_IMAGE"

GIROTRON_REFERENCE_IMAGE=$REFERENCE_IMAGE \
	sh "$PROJECT_DIR/Build-GiroTron-15b-Final-Image.sh" "$OUTPUT_IMAGE"

# Never keep an image that left the 15b menu: its first entry starts with this
# text, and the other lineage ("VBE reduzido 800x600") does not.
if ! dd if="$OUTPUT_IMAGE" bs=1M count=1 2>/dev/null | tr -d '\000' |
	grep -aq 'menu=1 - GiroTron (VBE'; then
	echo "Refusing to keep an image without the 15b boot menu" >&2
	exit 1
fi
echo "15b boot menu confirmed"

sha256sum "$OUTPUT_IMAGE"
