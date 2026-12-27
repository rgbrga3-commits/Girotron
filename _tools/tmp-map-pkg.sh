#!/bin/sh
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
echo "=== projecto: pkg referencias ==="
grep -rn "pkgin\|pkg_add\|pkg_delete\|pkg_info\|pkgsrc\|/usr/pkg" "$P/minix/commands/girotron" "$P/minix/releasetools" 2>/dev/null | head -120
echo
echo "=== imagem: pkgin e arvore /usr/pkg ==="
cd "$P/_tools" || exit 1
timeout 100 python3 Patch-GiroTron-MemoryModule.py --extract downloads/girotron-15b-llama2-final-menu7-model.img /tmp/pkg-root.mfs >/dev/null 2>&1 || echo "extract falhou"
ls -l /tmp/pkg-root.mfs 2>&1
python3 List-GiroTron-RamRoot.py /tmp/pkg-root.mfs pkgin pkg_add pkg_create usr/pkg bin/pkg 2>&1 | head -80
echo
echo "=== arvore MINIX: pkgin/pkgsrc ==="
find /root/minix-src -maxdepth 3 -iname "*pkgin*" -o -iname "*pkgsrc*" 2>/dev/null | head -30
ls -d /root/minix-src/usr/pkg* /root/minix-src/usr/pkgsrc 2>/dev/null
echo "=== FIM PKG MAP ==="
