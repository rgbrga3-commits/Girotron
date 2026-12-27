#!/bin/sh
# Reconstroi TUDO a partir da base provada eolita-noscan:
#   0 strip CR -> 1 desktop+llm+monitor -> 2 camada llama2 -> 3 menu -> 3b BOOT -> 4 FAT modelo
# (mesma ordem obrigatoria de tmp-make-deliverable.sh, mas sem depender de estado antigo)
set -eu
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
T=$P/_tools
BASE=$T/downloads/girotron-15b-eolita-noscan.img
[ -f "$BASE" ] || { echo "falta a base: $BASE" >&2; exit 1; }

echo "== 0) normalizar CR dos fontes editados =="
python3 "$T/tmp-strip-cr.py" "$P/minix/commands/girotron/girotron_desktop.c" >/dev/null
python3 "$T/tmp-strip-cr.py" "$P/minix/commands/girotron_llm/girotron_llm_main.c" >/dev/null 2>&1 || true
python3 "$T/tmp-strip-cr.py" "$P/minix/releasetools/girotron-netinit.sh" >/dev/null 2>&1 || true
python3 "$T/tmp-strip-cr.py" "$T/tmp-menu7-patch.py" >/dev/null

echo "== 1) reconstruir desktop, llm e monitor =="
sh "$T/tmp-build-eolita.sh"
sh "$T/tmp-build-llama2.sh"
sh "$T/tmp-build-monitor.sh"

echo "== 2) camada llama2 sobre a base =="
sh "$T/Make-Llama2Image.sh" "$BASE" "$T/downloads/girotron-15b-llama2-final.img"

echo "== 3) menu 1..7 (texto restaurado: opcao B revertida) =="
cd "$T"
rm -f downloads/girotron-15b-llama2-final-menu7.img
python3 tmp-menu7-patch.py downloads/girotron-15b-llama2-final.img downloads/girotron-15b-llama2-final-menu7.img

echo "== 3b) monitor BOOT (97916, nextboot) =="
MON=/root/obj.i386/sys/arch/i386/stand/boot/biosboot/boot_monitor
rm -f downloads/girotron-15b-llama2-final-menu7-BOOT.img
python3 replace_girotron_ramroot.py \
    --module-file "BOOT=$MON" \
    --preserve-ramroot \
    --preserve-boot-config \
    downloads/girotron-15b-llama2-final-menu7.img \
    downloads/girotron-15b-llama2-final-menu7.img \
    downloads/girotron-15b-llama2-final-menu7-BOOT.img

echo "== 4) modelo na FAT =="
sh "$T/Make-GiroTron-Llama2ModelFat.sh" \
    "$T/downloads/girotron-15b-llama2-final-menu7-BOOT.img" \
    "$T/downloads/girotron-15b-llama2-final-menu7-model.img"

echo "== 5) verificacao rapida =="
python3 tmp-bootcfg.py downloads/girotron-15b-llama2-final-menu7-model.img
python3 tmp-bootstr.py downloads/girotron-15b-llama2-final-menu7-model.img
sha256sum downloads/girotron-15b-llama2-final-menu7-model.img
echo "== FIM =="
