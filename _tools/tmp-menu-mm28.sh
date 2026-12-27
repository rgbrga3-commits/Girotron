#!/bin/sh
set -eu
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
rm -f downloads/girotron-15b-final-20261128-mm28.img
python3 Patch-Girotron-Menu.py \
	downloads/girotron-15b-final-20261128-mm28-rawroot.img \
	downloads/girotron-15b-final-20261128-mm28.img 1
python3 Dump-GiroTron-BootConfig.py \
	downloads/girotron-15b-final-20261128-mm28.img \
	| grep -E 'timeout=|default='
sha256sum downloads/girotron-15b-final-20261128-mm28.img
ls -l downloads/girotron-15b-final-20261128-mm28.img
echo MENU_MM28_DONE