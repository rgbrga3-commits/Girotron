#!/bin/sh
# Monta a imagem de diagnostico do driver hdaudio com o perfil de servico no
# /etc/system.conf.d/dec21140A (slot emprestado de uma placa DEC 21140A, que
# nao existe nestas maquinas, para nao tocar no USB nem nas NICs reais).
set -eu
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
cd "$T" || exit 1

python3 Make-HdaServiceConf.py dec21140A /tmp/dec21140A.conf
python3 Make-HdaTestRc.py ../minix/releasetools/girotron-15b-rc.local \
    /tmp/rc-hda.local /service/dec21140A

python3 Patch-GiroTron-RamRootFile.py --replace /tmp/15b-root.mfs \
    etc/system.conf.d/dec21140A /tmp/dec21140A.conf /tmp/root-f1.mfs | tail -1
python3 Patch-GiroTron-RamRootFile.py --replace /tmp/root-f1.mfs \
    service/dec21140A /root/obj.i386/destdir.i386/service/hdaudio \
    /tmp/root-f2.mfs | tail -1
python3 Patch-GiroTron-RamRootFile.py --replace /tmp/root-f2.mfs \
    usr/etc/rc.local /tmp/rc-hda.local /tmp/root-f3.mfs | tail -1

python3 Patch-GiroTron-MemoryModule.py --replace \
    downloads/girotron-15b-kbd-mouse-fix-BOOTok-soOHCI-semPAE.img \
    /tmp/root-f3.mfs /tmp/final25-hda.img | tail -1
python3 Set-GiroTron-Boot-Options.py /tmp/final25-hda.img \
    /tmp/final25-hda-diag.img --entry 1 --options cttyline=1 | tail -1