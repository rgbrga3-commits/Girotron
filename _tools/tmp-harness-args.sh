#!/bin/bash
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools || exit 1
grep -n -e "--ahci" -e "--usb" -e "--watch" -e "--dump" -e "def main" -e "mode" Capture-GiroTron-FatSources.py | head -60
echo "=== def main"
sed -n '/def main/,/^def /p' Capture-GiroTron-FatSources.py | head -80
