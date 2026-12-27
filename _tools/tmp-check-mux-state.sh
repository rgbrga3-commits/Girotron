#!/bin/sh
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
T=$P/_tools
echo "=== mux.* existente? ==="
ls -l "$P"/mux.* "$P"/*mux* 2>&1 | head -20
echo
echo "=== menu patch (opcao 1 actual) ==="
grep -n "girotron_usb_controller" "$T/tmp-menu7-patch.py"
echo
echo "=== imagem actual: sha + BOOT.CFG opcao1/3 ==="
sha256sum "$T/downloads/girotron-15b-llama2-final-menu7-model.img"
python3 "$T/tmp-bootcfg.py" "$T/downloads/girotron-15b-llama2-final-menu7-model.img" 2>&1 | sed -n '1,4p'
echo
echo "=== MAKEDEV no ramroot da imagem actual ==="
cd "$T" || exit 1
python3 Patch-GiroTron-MemoryModule.py --extract downloads/girotron-15b-llama2-final-menu7-model.img /tmp/mux-root.mfs >/dev/null 2>&1 || echo "extract falhou"
ls -l /tmp/mux-root.mfs 2>&1
python3 tmp-dumpfile.py /tmp/mux-root.mfs dev/MAKEDEV /tmp/mux-makedev 2>&1
echo "--- MAKEDEV: inicio + casos audio/kbd/mouse ---"
sed -n '1,60p' /tmp/mux-makedev 2>/dev/null
grep -n "audio\|mixer\|kbdmux\|mousemux\|usb_mouse\|usb_keyboard" /tmp/mux-makedev 2>/dev/null | head -40
echo
echo "=== input_event: tipo do campo value ==="
grep -n "struct input_event" -A 12 /root/minix-src/minix/include/minix/input.h 2>/dev/null || grep -rn "struct input_event" -A 12 "$P/minix/include/minix/input.h" 2>/dev/null | head -30
echo "=== FIM ==="
