#!/bin/sh
# Monta uma imagem de diagnostico do driver hdaudio no slot dec21140A,
# com a entrada de servico no system.conf GLOBAL (como o ahci) em vez do
# /etc/system.conf.d, para isolar a diferenca.
set -eu
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
OUT=${1:-/tmp/final24-hda-diag.img}

cd "$T" || exit 1

printf '# reservado (sem definicao de servico)\n' > /tmp/confd-empty

python3 Make-HdaTestRc.py ../minix/releasetools/girotron-15b-rc.local \
    /tmp/rc-hda4.local /service/dec21140A
python3 Add-HdaSystemConf.py /tmp/system.conf.ram /tmp/system.conf.hda4 \
    dec21140A

python3 Patch-GiroTron-RamRootFile.py --replace /tmp/15b-root.mfs \
    etc/system.conf /tmp/system.conf.hda4 /tmp/root-e1.mfs | tail -1
python3 Patch-GiroTron-RamRootFile.py --replace /tmp/root-e1.mfs \
    etc/system.conf.d/dec21140A /tmp/confd-empty /tmp/root-e2.mfs | tail -1
python3 Patch-GiroTron-RamRootFile.py --replace /tmp/root-e2.mfs \
    service/dec21140A /root/obj.i386/destdir.i386/service/hdaudio \
    /tmp/root-e3.mfs | tail -1
python3 Patch-GiroTron-RamRootFile.py --replace /tmp/root-e3.mfs \
    usr/etc/rc.local /tmp/rc-hda4.local /tmp/root-e4.mfs | tail -1

python3 Patch-GiroTron-MemoryModule.py --replace \
    downloads/girotron-15b-kbd-mouse-fix-BOOTok-soOHCI-semPAE.img \
    /tmp/root-e4.mfs /tmp/final24-hda.img | tail -1
python3 Set-GiroTron-Boot-Options.py /tmp/final24-hda.img "$OUT" \
    --entry 1 --options cttyline=1 | tail -1