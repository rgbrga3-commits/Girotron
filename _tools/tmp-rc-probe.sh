#!/bin/sh
# Sonda das linhas do rc que tocam devman/sysfs e procfs. (wrapper .sh: o
# PowerShell come os $ e as quotes quando se passa tudo em -lc)
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/releasetools || exit 1
for f in girotron-15b-rc.local girotron_x86.rc; do
    echo "=== $f ==="
    grep -n -e 'devman' -e 'sysfs' -e 'procfs' -e '/proc' -e '/sys' "$f" | head -40
done
echo "=== fstab da imagem (proc/sys) ==="
grep -rn -e 'proc' -e 'devman' -e 'sys' /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/etc/ 2>/dev/null | head -20
