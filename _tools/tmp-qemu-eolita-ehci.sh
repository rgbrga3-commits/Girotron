#!/bin/sh
# Ensaio 2026-12-19 (S20c): EHCI ligado no perfil HP -- EXPERIENCIA QUE FALHOU.
# Resultado (ver §8.19 do inventario): o usbd so' faz
#   USBD-TRACE: EHCI: setup device/endpoint 0/0
#   EHCI: control request 6 type 0x80 length 18
# e para; com o usb-kbd/usb-mouse na bus do EHCI o serial diz
#   usb_hid ainda sem log (nenhum driver HID lancado)
#   rato USB nos: nenhum; mousemux=presente
# e o cursor nao sai de (512,388) mesmo com rato/teclas por QMP. NAO usar como
# perfil de ensaio: o perfil HP fica SO' OHCI (tmp-qemu-eolita-s20.sh).
#
# O menu de arranque ja' usa girotron_usb_controller=ehci+ohci por omissao; aqui
# poe-se o controlador EHCI do ICH9 no QEMU com teclado e rato na BUS do EHCI e
# o OHCI ao lado. Prova de entrada: mover o rato por QMP e ver o cursor mudar
# de sitio na captura. Se o rato/teclado cair, volta-se ao perfil OHCI.
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
IMG=${1:-$T/downloads/girotron-15b-llama2-final-menu7-model.img}
cd "$T" || exit 1
pkill -f GiroTronEolitaEHCI >/dev/null 2>&1
sleep 2
rm -f /tmp/el-qmp.sock /tmp/el-mon.sock /tmp/el.ser

setsid nohup qemu-system-i386 -name GiroTronEolitaEHCI -machine q35 -m 1024M -smp 4 \
  -vga none -device ati-vga \
  -cpu "Opteron_G5,-avx,-fma,-f16c,-xop,-tbm,-fma4,-misalignsse,-3dnowprefetch,-nrip-save" \
  -drive file="$IMG",format=raw,if=ide,index=0,snapshot=on \
  -boot order=c,menu=off -accel tcg \
  -device ich9-usb-ehci1,id=ehci1 \
  -device ich9-usb-uhci1,masterbus=ehci1.0,firstport=0 \
  -device ich9-usb-uhci2,masterbus=ehci1.0,firstport=2 \
  -device ich9-usb-uhci3,masterbus=ehci1.0,firstport=4 \
  -device usb-kbd,bus=ehci1.0 -device usb-mouse,bus=ehci1.0 \
  -device pci-ohci,id=ohci \
  -display none -serial file:/tmp/el.ser \
  -qmp tcp:127.0.0.1:5557,server=on,wait=off \
  -qmp unix:/tmp/el-qmp.sock,server=on,wait=off \
  -monitor unix:/tmp/el-mon.sock,server=on,wait=off \
  -no-shutdown >/dev/null 2>/tmp/el.err < /dev/null &

sleep 150
echo "== interface $(date +%H:%M:%S) =="
python3 tmp-scrdump.py /tmp/el-qmp.sock test-results/s20c-1.ppm >/dev/null 2>&1
echo "== rato +200 +100 =="
python3 tmp-qmp-mouse.py 5557 200 100 0 >/dev/null 2>&1
sleep 3
python3 tmp-scrdump.py /tmp/el-qmp.sock test-results/s20c-2.ppm >/dev/null 2>&1
echo "== teclas =="
STEP_SLEEP=2.0 python3 tmp-qmp-keys.py 5557 test-results/s20c-k tab,right,right,ret >/dev/null 2>&1
sleep 25
python3 tmp-scrdump.py /tmp/el-qmp.sock test-results/s20c-3.ppm >/dev/null 2>&1
echo "== serial (fim) =="
tail -n 12 /tmp/el.ser 2>/dev/null
pkill -f GiroTronEolitaEHCI
echo ehci-pronto