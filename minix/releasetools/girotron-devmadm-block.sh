#!/bin/sh
# /etc/devmand/scripts/block -- cria os nos de bloco de um disco (ATA/AHCI/USB)
# quando o devmand publica o dispositivo. Chamado pelo upscript/downscript das
# configuracoes /etc/devmand/*.cfg (ex.: usb_storage.cfg, devprefix=usb_disk).
#
# Uso (como o devmand chama):
#     block up   <nome> <major>     ex.: block up c0d0 8
#     block down <nome> <major>
#     block clean <nome> <major>
#
# CORRECAO 2026-12-09 (imagem 15b, HP EliteDesk 705 G1)
# ------------------------------------------------------
# A RAM-root desta imagem traz /dev/c0d0p0, /dev/c0d0p1, ... PRE-CRIADOS como
# PASTAS VAZIAS (sobra do build da arvore de /dev). O `mknod` do script
# original falhava nesses caminhos com EEXIST ("File exists"), o `|| exit 1`
# abortava o upscript e as particoes nunca ficavam acessiveis: no Eolita o "HD"
# aparecia como pasta e a montagem FAT/NTFS falhava sempre -- era esta a causa
# de "o Eolita nao monta as particoes do HD".
#
# Agora, antes de cada mknod, uma pasta vazia com o nome do no e removida
# (rmdir). Um no que ja seja dispositivo de bloco e deixado como esta.
#
# CORRECAO 2026-12-12 (imagem 15b, PRIORIDADE: teclado e rato)
# ------------------------------------------------------------
# Este script e' executado PELO DEVMAND (upscript/downscript de
# /etc/devmand/*.cfg) e cada rmdir/mknod/rm aqui e' um pedido ao servidor que
# esta' a correr o script. Com os 21 nomes antigos (p0..p3 + os 16 pNsM) o
# devman ficava sem responder a /dev enquanto criava os nos, e nesse intervalo
# nenhum programa podia abrir nada em /dev -- nem o desktop abrir
# /dev/kbdmux e /dev/mousemux. Resultado medido no QEMU (USB-ERROS-E-RESOLUCOES
# .md §39): teclado e rato mortos e relogio da barra parado com um pendrive
# ligado, tanto com o desktop antigo como com o novo.
#
# Ficam SO os cinco nos que servem para alguma coisa num disco de PC: o disco
# inteiro e as particoes primarias p0..p3. As subparticoes pNsM (16 nos por
# disco) nao tem volume nenhum num disco de PC (o Eolita ignora-as de proposito)
# e cada uma custava um mknod no servidor.

DEVSUFFIXES="p0 p1 p2 p3"

mkblk()
{
    node=$1
    major=$2
    minor=$3
    if [ -d "$node" ]; then
        # Pasta vazia deixada pelo build do ramroot: sai da frente do mknod.
        rmdir "$node" 2>/dev/null || true
    fi
    if [ ! -b "$node" ]; then
        /sbin/mknod "$node" b "$major" "$minor" || return 1
    fi
    return 0
}

suffix_minor()
{
    case "$1" in
    p0)   echo 1 ;;
    p1)   echo 2 ;;
    p2)   echo 3 ;;
    p3)   echo 4 ;;
    *)    echo "" ;;
    esac
}

if [ "$1" = up ];
then
    mkblk "/dev/$2" "$3" 0 || exit 1
    for SUF in $DEVSUFFIXES; do
        MINOR=$(suffix_minor "$SUF")
        [ -n "$MINOR" ] || continue
        mkblk "/dev/$2$SUF" "$3" "$MINOR" || exit 1
    done
    echo "block: nos de bloco de /dev/$2 criados (major $3)"
elif [ "$1" = down ];
then
    rm -f "/dev/$2"
    for SUF in $DEVSUFFIXES; do
        rm -f "/dev/$2$SUF"
    done
elif [ "$1" = clean ];
then
    rm -f "/dev/$2"*
fi
