#!/bin/sh
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
cd "$T" || exit 1
timeout 120 python3 Patch-GiroTron-MemoryModule.py --extract downloads/girotron-15b-llama2-final-menu7-model.img /tmp/pkg29.mfs >/dev/null 2>&1
ls -l /tmp/pkg29.mfs
python3 List-GiroTron-RamRoot.py /tmp/pkg29.mfs girotron_pkgin usr/bin/pkgin 2>&1 | head -20
echo "PKGIN_BIN=$(strings /root/obj.i386/destdir.i386/usr/bin/girotron_pkgin | grep -c 'gestor de pacotes')"
sha256sum downloads/girotron-15b-llama2-final-menu7-model.img
