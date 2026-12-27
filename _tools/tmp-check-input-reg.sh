#!/bin/sh
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
T=$P/_tools
F=$P/minix/commands/girotron/girotron_desktop.c
echo "=== FONTES: marcadores de input no desktop.c ==="
grep -n "input_reader_reopen_devices\|input_reader_loop\|start_input_reader\|open_input_devices\|try_reopen_input_devices\|process_mouse_events\|cursor_x +=\|cursor_y -=" "$F" | head -60
echo
echo "=== FONTES: netinit pci down/up ==="
grep -n "service down pci\|service refresh pci\|service -c up /service/pci\|republicar" "$P/minix/releasetools/girotron-netinit.sh"
echo
echo "=== IMAGENS em downloads ==="
ls -l "$T/downloads"/*.img 2>/dev/null
echo
echo "=== BOOT.CFG: actual vs base eolita-noscan ==="
echo "--- ACTUAL ---"
python3 "$T/tmp-bootcfg.py" "$T/downloads/girotron-15b-llama2-final-menu7-model.img" 2>&1
echo "--- BASE eolita-noscan ---"
python3 "$T/tmp-bootcfg.py" "$T/downloads/girotron-15b-eolita-noscan.img" 2>&1
echo
echo "=== MODULOS: actual vs base ==="
python3 "$T/tmp-modsha.py" "$T/downloads/girotron-15b-eolita-noscan.img" "$T/downloads/girotron-15b-llama2-final-menu7-model.img" 2>&1
echo "=== FIM ==="
