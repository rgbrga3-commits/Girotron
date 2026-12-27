#!/bin/sh
# Verificacao final da imagem entregavel (linhagem 15b semPAE) -- sem alterar nada.
#
# Confirma:
#   1. o sha256 da imagem entregavel (falha se nao for o esperado);
#   2. o sha256 da base (tem de continuar intocada);
#   3. os binarios EM BUTIDOS na imagem (Eolita/rc.local/block/ahci);
#   4. os scripts embutidos iguais as fontes do projeto (block e rc.local);
#   5. LF nos scripts que o MINIX executa (block e rc.local);
#   6. limpa temporarios e processos de QEMU.
#
# Uso: sh _tools/tmp-final.sh
set -eu

P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
T=$P/_tools
IMG=$T/downloads/girotron-15b-eolita-noscan.img
BASE=$T/downloads/girotron-15b-ahci-amd.img
WANT_IMG=02c13e9d534c9f014def7b37897a213718382892b8c3294f87f1a63b6b7c017c
WANT_BASE=76f40b679e0073a990839c12eb269e914f00cce46bfc79d1e1b3a0568b1cc02a

echo "=== limpeza (QEMU + temporarios)"
pkill -9 -f '[q]emu-system-i386' 2>/dev/null || true
sleep 1
rm -f /tmp/*-ram.bin /tmp/fin-* /tmp/noscan-* /tmp/hd3key-*.ppm /tmp/*-shot.ppm 2>/dev/null || true

echo "=== [1] imagem entregavel"
[ -f "$IMG" ] || { echo "falta $IMG" >&2; exit 1; }
GOT_IMG=$(sha256sum "$IMG" | cut -d ' ' -f 1)
echo "$GOT_IMG  $IMG"
[ "$GOT_IMG" = "$WANT_IMG" ] || { echo "sha256 != esperado ($WANT_IMG)" >&2; exit 1; }
ls -l "$IMG"

echo "=== [2] base (tem de continuar intocada)"
GOT_BASE=$(sha256sum "$BASE" | cut -d ' ' -f 1)
echo "$GOT_BASE  $BASE"
[ "$GOT_BASE" = "$WANT_BASE" ] || { echo "a base mudou! esperado $WANT_BASE" >&2; exit 1; }

echo "=== [3] binarios embutidos na imagem"
cd "$T" || exit 1
python3 Patch-GiroTron-MemoryModule.py --extract "$IMG" /tmp/fin-root.mfs >/dev/null
python3 Patch-GiroTron-RamRootFile.py --dump /tmp/fin-root.mfs usr/bin/girotron              /tmp/fin-eolita.bin >/dev/null
python3 Patch-GiroTron-RamRootFile.py --dump /tmp/fin-root.mfs etc/devmand/scripts/block     /tmp/fin-block.sh   >/dev/null
python3 Patch-GiroTron-RamRootFile.py --dump /tmp/fin-root.mfs usr/etc/rc.local              /tmp/fin-rc.sh      >/dev/null
python3 Patch-GiroTron-RamRootFile.py --dump /tmp/fin-root.mfs service/ahci                  /tmp/fin-ahci.bin   >/dev/null
sha256sum /tmp/fin-eolita.bin /tmp/fin-block.sh /tmp/fin-rc.sh /tmp/fin-ahci.bin

echo "=== [3b] scripts embutidos vs. fontes do projeto"
BLOCK_SRC=$P/minix/releasetools/girotron-devmadm-block.sh
RC_SRC=$P/minix/releasetools/girotron-15b-rc.local
sha256sum "$BLOCK_SRC" "$RC_SRC"
cmp -s /tmp/fin-block.sh "$BLOCK_SRC" || { echo "block embutido != fonte" >&2; exit 1; }
cmp -s /tmp/fin-rc.sh    "$RC_SRC"    || { echo "rc.local embutido != fonte" >&2; exit 1; }
echo "block e rc.local embutidos == fontes (OK)"

echo "=== [4] LF nos scripts que o MINIX executa"
if grep -q "$(printf '\r')" "$BLOCK_SRC"; then
    echo "block tem CRLF" >&2
    exit 1
fi
if grep -q "$(printf '\r')" "$RC_SRC"; then
    echo "rc.local tem CRLF" >&2
    exit 1
fi
echo "block e rc.local em LF (OK)"

echo "=== [5] contratos da imagem"
grep -n "girotron_boot_usb_probe=" /tmp/fin-rc.sh | head -3
grep -n "^DEVSUFFIXES=" /tmp/fin-block.sh

echo "=== qemu vivo"
pgrep -c qemu-system-i386 2>/dev/null || echo 0
echo "VERIFICACAO_FINAL_OK"