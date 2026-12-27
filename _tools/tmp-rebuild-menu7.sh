#!/bin/sh
# Reconstrucao SO da camada do menu (opcao B aprovada pelo operador):
#   intermédia boa (llama2-final) -> menu 1..7 -> monitor BOOT -> FAT do modelo
# NAO recompila desktop/llm/input/usbd: esses binarios ja sao identicos aos da
# base provada eolita-noscan. Ordem obrigatoria: menu -> monitor -> FAT modelo.
set -eu
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
T=$P/_tools
MID=$T/downloads/girotron-15b-llama2-final.img
MON=/root/obj.i386/sys/arch/i386/stand/boot/biosboot/boot_monitor
[ -f "$MID" ] || { echo "falta a imagem intermedia: $MID" >&2; exit 1; }
[ -f "$MON" ] || { echo "falta o monitor BOOT: $MON" >&2; exit 1; }

echo "== 0) normalizar CR dos fontes editados =="
python3 "$T/tmp-strip-cr.py" "$T/tmp-menu7-patch.py" >/dev/null || true

echo "== guardar copia da imagem quebrada anterior (f7902b30...) =="
if [ -f "$T/downloads/girotron-15b-llama2-final-menu7-model.img" ]; then
  cp "$T/downloads/girotron-15b-llama2-final-menu7-model.img" \
     "$T/downloads/girotron-15b-llama2-final-menu7-model.QUEBRADA-f7902b30.img"
fi

echo "== 3) menu 1..7 (parametros USB da base provada) =="
cd "$T"
rm -f downloads/girotron-15b-llama2-final-menu7.img
python3 tmp-menu7-patch.py "$MID" downloads/girotron-15b-llama2-final-menu7.img

echo "== 3b) monitor de boot com nextboot (modulo BOOT=97916) =="
rm -f downloads/girotron-15b-llama2-final-menu7-BOOT.img
python3 replace_girotron_ramroot.py \
    --module-file "BOOT=$MON" \
    --preserve-ramroot \
    --preserve-boot-config \
    downloads/girotron-15b-llama2-final-menu7.img \
    downloads/girotron-15b-llama2-final-menu7.img \
    downloads/girotron-15b-llama2-final-menu7-BOOT.img

echo "== 4) modelo na FAT dentro da imagem =="
sh "$T/Make-GiroTron-Llama2ModelFat.sh" \
    "$T/downloads/girotron-15b-llama2-final-menu7-BOOT.img" \
    "$T/downloads/girotron-15b-llama2-final-menu7-model.img"

echo "== FIM =="
