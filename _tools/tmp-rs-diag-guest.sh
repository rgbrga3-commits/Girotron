#!/bin/sh
# Diagnostico RS (corre DENTRO do guest, na shell MINIX).
# Saida para a serie (/dev/tty01 = COM1) e para o ecra.
exec >/dev/tty01 2>&1
echo "=== DIAG START ==="
echo "--- ferramentas ---"
command -v service mount ls cat grep ps sleep
echo "--- /proc /sys antes ---"
ls -ld /proc /sys
ls /proc
ls /sys
echo "--- ps antes ---"
ps -ax

echo "--- A) FORMA ACTUAL: mount procfs sem rslabel ---"
mount -t procfs none /proc
echo "exit=$?"
ls /proc
cat /proc/pci

echo "--- B) service up procfs, depois mount ---"
service -c up /service/procfs
echo "exit=$?"
mount -t procfs none /proc
echo "exit=$?"
ls /proc

echo "--- C) service up pci (republicar /proc/pci) ---"
service -c up /service/pci
echo "exit=$?"
sleep 2
ls -l /proc/pci
head -5 /proc/pci

echo "--- D) devman / /sys ---"
service -c up /service/devman
echo "exit=$?"
mount -t devman -o rw,rslabel=devman none /sys
echo "exit=$?"
ls -l /sys/events

echo "--- E) hdaudio (QEMU tem intel-hda) ---"
service -c up /service/hdaudio
echo "exit=$?"
ls -l /dev/audio /dev/mixer

echo "--- F) NIC e1000 (QEMU) ---"
service -c up /service/e1000
echo "exit=$?"
service -c up /service/rtl8169
echo "exit=$? (sem NIC rtl no QEMU: falha esperada)"

echo "--- ps depois ---"
ps -ax
echo "=== DIAG END ==="
sync
