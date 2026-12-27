#!/bin/bash
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix || exit 1
echo "=== DIFF AHCI pristine vs atual (resumo)"
diff -u /root/minix-pristine/minix/drivers/storage/ahci/ahci.c minix/drivers/storage/ahci/ahci.c > /tmp/ahci-diff.txt 2>&1
wc -l /tmp/ahci-diff.txt
grep -c "^+" /tmp/ahci-diff.txt; grep -c "^-" /tmp/ahci-diff.txt
echo "=== HUNKS"
grep -n "^@@" /tmp/ahci-diff.txt
echo "=== FIX: pristine vs minix-src build tree"
diff -q /root/minix-pristine/minix/drivers/storage/ahci/ahci.c /root/minix-src/minix/drivers/storage/ahci/ahci.c && echo IGUAIS || echo DIFERENTES
diff -q /root/minix-src/minix/drivers/storage/ahci/ahci.c minix/drivers/storage/ahci/ahci.c && echo SRC-IGUAL-AO-PROJETO || echo SRC-DIFERE-DO-PROJETO
echo "=== HARNESS: como liga o disco"
grep -n "index=\|if=ide\|ich9\|drive" _tools/Capture-GiroTron-FatSources.py | head -40
echo "=== DISCO PS1PS2: particoes e FS"
python3 - <<'PY'
import struct
d=open('/tmp/girotron-hd-ps1ps2.img','rb')
d.seek(446)
for i in range(4):
    e=d.read(16)
    if len(e)<16: break
    typ=e[4]; lba=struct.unpack('<I',e[8:12])[0]; sec=struct.unpack('<I',e[12:16])[0]
    print(i, hex(typ), lba, sec)
    if typ and lba:
        d.seek(lba*512); bs=d.read(90)
        print('   boot:', bs[3:11], bs[54:62] if len(bs)>62 else b'', bs[82:90] if len(bs)>90 else b'')
PY
echo "=== FAT harness contents (mtools)"
which mdir mcopy >/dev/null 2>&1 && { mdir -i _tools/test-results/fat32-harness.img ::; echo ---; mdir -i _tools/test-results/fat16-harness.img ::; } || echo sem-mtools
