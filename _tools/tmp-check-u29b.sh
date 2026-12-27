#!/bin/sh
B=/root/obj.i386/destdir.i386/usr/bin/girotron
ls -l "$B"
echo "STATUS=$(strings "$B" | grep -c 'GERENCIADOR DE STATUS')"
echo "PROCS=$(strings "$B" | grep -c 'GERENCIADOR DE PROCESSOS')"
echo "ASSOC=$(strings "$B" | grep -c 'ASSOCIACOES DE FICHEIROS')"
echo "GEXT=$(strings "$B" | grep -c 'GIROTRON.EXT')"
sha256sum /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/downloads/girotron-15b-llama2-final-menu7-model.img
