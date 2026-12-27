#!/bin/sh
# Levantamento (5a parte): verbos do codec usados pelo driver HDA e o mapa do
# Eolita (fontes/unidades, listagem FAT/NTFS e teclado das listas).
D=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/drivers/audio/hdaudio
E=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c

echo "=== verbos no hdaudio.h ==="
grep -nE '0x[0-9a-fA-F]{3}|VERB|verb' "$D/hdaudio.h" | head -40
echo "=== uso dos verbos no hdaudio.c ==="
grep -nE 'hda_verb|verb\(|0x200|0x706|0x707|0x70[0-9]|AMP|EAPD|PIN_WIDGET|CONNECT_SEL|STREAM_FORMAT' "$D/hdaudio.c" | head -40