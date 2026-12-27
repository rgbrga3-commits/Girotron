#!/bin/bash
# Sonda 4 (temporaria): ferramentas de teclado na imagem + rc usb/ps2 + qemu.
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
O=$P/_tools/tmp-probe4.txt
cd "$P/_tools" || exit 1
IMG=downloads/girotron-15b-llama2-final-menu7-model.img
{
  echo "== rc.local: usb_hid / ps2 / kbdmux =="
  grep -n "usb_hid\|ps2\|kbdmux\|mousemux\|hid" ../minix/releasetools/girotron-15b-rc.local | head -40
  echo "== rc.local: linhas do arranque (primeiras 40) =="
  sed -n '1,40p' ../minix/releasetools/girotron-15b-rc.local
  echo "== QEMU runner: ohci/ehci/usb =="
  grep -n -i "ohci\|ehci\|usb-kbd\|usb-mouse\|usbdevice" Run-GiroTron-Llama2-QEMU.sh Run-GiroTron-QEMU-Image.py 2>/dev/null | head -40
} > "$O" 2>&1
{
  echo "== /usr/bin /bin da imagem: nomes com key/hid/sim/helper =="
  python3 List-GiroTron-RamRoot.py /tmp/rtx.mfs 2>/dev/null | grep -i -e "key" -e "hid" -e "sim" -e "helper" | head -40
  echo "== total de entradas =="
  python3 List-GiroTron-RamRoot.py /tmp/rtx.mfs 2>/dev/null | wc -l
} >> "$O" 2>&1
echo ok