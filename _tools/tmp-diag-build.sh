#!/bin/sh
echo "===AGORA==="; date
echo "===LOG deliv30==="; ls -l /tmp/deliv30.log 2>&1; wc -l /tmp/deliv30.log 2>&1; head -n 30 /tmp/deliv30.log 2>&1
echo "===PROCS==="; ps -ef | grep -e deliverable -e nbmake -e sh | grep -v grep | head -20
echo "===IMAGEM==="; ls -l /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/downloads/girotron-15b-llama2-final-menu7-model.img
echo "===BINARIO==="; ls -l /root/obj.i386/destdir.i386/usr/bin/girotron 2>&1; sha256sum /root/obj.i386/destdir.i386/usr/bin/girotron 2>&1
echo "===STRINGS BIN==="; strings /root/obj.i386/destdir.i386/usr/bin/girotron 2>/dev/null | grep -c "Shell CMD"
echo "===DISCO==="; df -h / /root /tmp 2>&1 | head
