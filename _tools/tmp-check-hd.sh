#!/bin/sh
# Verificacao do estado do driver hdaudio na imagem e no service (leitura).
S=/root/minix-src
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
D=/root/obj.i386/destdir.i386

echo "=== 1) regra de lookup do perfil de servico (service/parse.c) ==="
grep -n "system.conf" "$S/minix/commands/service/parse.c" | head -20

echo "=== 2) destdir: perfil do hdaudio ==="
ls -l "$D/etc/system.conf.d/" 2>&1 | head -20

echo "=== 3) imagens ==="
cd "$T/downloads" || exit 1
ls -l girotron-15b-eolita-noscan.img girotron-15b-llama2-final-menu7-model.img 2>&1

echo "=== 4) strings: hdaudio / system.conf.d em cada imagem ==="
for f in girotron-15b-eolita-noscan.img girotron-15b-llama2-final-menu7-model.img; do
    echo "--- $f"
    echo "hdaudio ocorrencias: $(strings -n 4 "$f" | grep -c hdaudio)"
    strings -n 4 "$f" | grep -n "system.conf.d" | head -5
    strings -n 4 "$f" | grep -n -e "^service hdaudio" -e "dec21140A" -e "usb_storage" | head -5
done

echo "=== 5) destino do build do hdaudio ==="
ls -l "$D/service/hdaudio" 2>&1
sha256sum "$D/service/hdaudio" 2>&1

echo "=== 6) hdaudio no obj (fontes vs objectos) ==="
ls -l /root/obj.i386/minix/drivers/audio/ 2>&1 | head -10
