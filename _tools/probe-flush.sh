#!/bin/sh
# Sonda: como o Eolita/FAT/NTFS escrevem e onde falta o flush para o dispositivo.
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix || exit 1
D=minix/commands/girotron

echo "=== chamadas de sincronizacao no Eolita ==="
grep -n "fsync\|gfat_sync\|sync()" $D/girotron_desktop.c

echo "=== gfat_sync (o que faz) ==="
grep -n -A 20 "^gfat_sync" $D/girotron_fat.c | head -35

echo "=== como a FAT grava setores ==="
grep -n -B 3 -A 12 "static int.*gfat_write_sector\|gfat_device_write\|pwrite" $D/girotron_fat.c | head -50

echo "=== F5 no desktop (todas) ==="
grep -n "INPUT_KEY_F5" $D/girotron_desktop.c
grep -n -B 6 -A 10 "event->code == INPUT_KEY_F5" $D/girotron_desktop.c | head -60

echo "=== a sonda: como verifica /dev ==="
grep -n "pckbd\|hdc_boot\|usb_disk\|sonda_device\|nos de /dev" $D/girotron_desktop.c | head -40