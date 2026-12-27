#!/bin/sh
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix || exit 1
echo "===BUILD-DEVMAND==="
grep -rn -i "devmand" Build-GiroTron-RAMRoot-Image.sh _tools/Build-GiroTron-15b-UsbDrivers-Image.sh 2>/dev/null | head -40
echo "===SRC-LIST==="
ls /root/minix-src/minix/servers/devman 2>/dev/null
echo "===MAIN-GREP==="
grep -rn "fprintf\|printf\|verbose\|int main" /root/minix-src/minix/servers/devman/*.c 2>/dev/null | head -60
echo "===CFG==="
grep -rn "config\|/etc\|opendir\|configdir\|-d" /root/minix-src/minix/servers/devman/devmand.c 2>/dev/null | head -30
echo "===SYSCONF-D-DEVMAND==="
find . -path ./_tools/test-results -prune -o -name "system.conf.d" -print 2>/dev/null | head
find . -path ./_tools/test-results -prune -o -name "*.conf" -path "*devman*" -print 2>/dev/null | head