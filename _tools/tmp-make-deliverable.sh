#!/bin/sh
# Monta a imagem final entregavel:
#   base que arranca (eolita-noscan) -> camada llama2 (desktop+llm) ->
#   menu 1..7 -> modelo TinyChat15M.bin numa FAT32 dentro do .img.
set -eu
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
T=$P/_tools
BASE=$T/downloads/girotron-15b-eolita-noscan.img
if [ ! -f "$BASE" ]; then echo "falta a base: $BASE" >&2; exit 1; fi

echo "== 0) normalizar CR dos fontes editados =="
python3 "$T/tmp-strip-cr.py" "$P/minix/commands/girotron/girotron_desktop.c" >/dev/null 2>&1 || true
python3 "$T/tmp-strip-cr.py" "$P/minix/commands/girotron_llm/girotron_llm_main.c" >/dev/null 2>&1 || true
python3 "$T/tmp-strip-cr.py" "$P/minix/releasetools/girotron-netinit.sh" >/dev/null 2>&1 || true

echo "== 1) reconstruir o desktop, o girotron_llm e o monitor de boot =="
sh "$T/tmp-build-eolita.sh"
sh "$T/tmp-build-llama2.sh"
sh "$T/tmp-build-monitor.sh"

echo "== 2) camada llama2 sobre a base que arranca =="
sh "$T/Make-Llama2Image.sh" "$BASE" "$T/downloads/girotron-15b-llama2-final.img"

echo "== 3) menu 1..7 =="
cd "$T"
rm -f downloads/girotron-15b-llama2-final-menu7.img
python3 tmp-menu7-patch.py downloads/girotron-15b-llama2-final.img downloads/girotron-15b-llama2-final-menu7.img

echo "== 3b) monitor de boot com nextboot (modulo BOOT) =="
MON=/root/obj.i386/sys/arch/i386/stand/boot/biosboot/boot_monitor
rm -f downloads/girotron-15b-llama2-final-menu7-BOOT.img
python3 replace_girotron_ramroot.py \
    --module-file "BOOT=$MON" \
    --preserve-ramroot \
    --preserve-boot-config \
    downloads/girotron-15b-llama2-final-menu7.img \
    downloads/girotron-15b-llama2-final-menu7.img \
    downloads/girotron-15b-llama2-final-menu7-BOOT.img

echo "== 4) modelo na FAT dentro da imagem =="
sh "$T/Make-GiroTron-Llama2ModelFat.sh" "$T/downloads/girotron-15b-llama2-final-menu7-BOOT.img" "$T/downloads/girotron-15b-llama2-final-menu7-model.img"

echo "== FIM =="
