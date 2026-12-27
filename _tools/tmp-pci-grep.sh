#!/bin/sh
printf '8086:100e e1000\n10ec:8168 rtl8169\n' > /tmp/t.txt
printf '0.3.0 2/0/0 8086:100E Intel\n' > /tmp/l.txt
while read -r a b; do
    echo "[$a][$b]"
    if grep -qi "$a" /tmp/l.txt; then echo casa; else echo nao-casa; fi
done < /tmp/t.txt