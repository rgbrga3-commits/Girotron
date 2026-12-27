#!/bin/sh
# Segunda passagem: ordem correta que as context lines exigem.
#   ramroot-fsmod      -> cria ram_root_requested() + load_fsmod e a chamada
#                         com !ram_root_requested(args) (precisa do bloco VBE,
#                         que o vbe-handoff ja pos)
#   direct-imgrd-fsmod -> estende ram_root_requested() a rootdevname=imgrd
#   vbe-deferred       -> move o vbe_commit() para depois dos modulos
set -u
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/patches
cd /root/minix-src || exit 1
for p in \
    minix-3.3.0-girotron-ramroot-fsmod.patch \
    minix-3.3.0-girotron-direct-imgrd-fsmod.patch \
    minix-3.3.0-girotron-vbe-deferred.patch
do
    if git apply --ignore-whitespace --include=sys/arch/i386/stand/lib/exec.c \
            --check "$P/$p" 2>/dev/null; then
        if git apply --ignore-whitespace \
                --include=sys/arch/i386/stand/lib/exec.c "$P/$p"; then
            echo "OK      $p"
        else
            echo "ERRO    $p (aplicacao)"
        fi
    else
        echo "FALHOU  $p (contexto)"
        git apply --ignore-whitespace --include=sys/arch/i386/stand/lib/exec.c \
            --check -v "$P/$p" 2>&1 | head -6
    fi
done
echo "--- marcas ---"
echo "ram_root_requested  : $(grep -c ram_root_requested sys/arch/i386/stand/lib/exec.c)"
echo "rootdevname=imgrd   : $(grep -c 'rootdevname=imgrd' sys/arch/i386/stand/lib/exec.c)"
echo "load_fsmod          : $(grep -c load_fsmod sys/arch/i386/stand/lib/exec.c)"
echo "MINIX_FRAMEBUFFER   : $(grep -c MINIX_FRAMEBUFFER_INFO_MAGIC sys/arch/i386/stand/lib/exec.c)"