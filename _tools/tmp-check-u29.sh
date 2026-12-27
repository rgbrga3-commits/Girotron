#!/bin/sh
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
cd "$T" || exit 1
ls -l /tmp/u29.mfs 2>&1
echo "STATUS=$(strings -n 6 /tmp/u29.mfs | grep -c 'GERENCIADOR DE STATUS')"
echo "PROCS=$(strings -n 6 /tmp/u29.mfs | grep -c 'GERENCIADOR DE PROCESSOS')"
echo "ASSOC=$(strings -n 6 /tmp/u29.mfs | grep -c 'ASSOCIACOES DE FICHEIROS')"
echo "KIL=$(strings -n 6 /tmp/u29.mfs | grep -c 'KIL pedido')"
echo "GIROTRONEXT=$(strings -n 6 /tmp/u29.mfs | grep -c 'GIROTRON.EXT')"
sha256sum downloads/girotron-15b-llama2-final-menu7-model.img
