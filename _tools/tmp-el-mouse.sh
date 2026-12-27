#!/bin/sh
# Rato do ensaio interativo (HMP): move e clica, com captura opcional.
# Uso:
#   tmp-el-mouse.sh move <dx> <dy> <captura.ppm>
#   tmp-el-mouse.sh click
#   tmp-el-mouse.sh abs <x> <y> <captura.ppm>   (so' imprime onde ficou)
set -u
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
cd "$T" || exit 1
action=$1
case "$action" in
move)
    python3 tmp-hmp.py /tmp/el-mon.sock "mouse_move $2 $3" >/dev/null 2>&1
    sleep 3
    if [ -n "${4:-}" ]; then
        python3 tmp-scrdump.py /tmp/el-qmp.sock "$4" >/dev/null 2>&1
        python3 PpmToPng.py "$4" 2>&1 | tail -1
    fi
    ;;
click)
    python3 tmp-hmp.py /tmp/el-mon.sock "mouse_button 1" >/dev/null 2>&1
    sleep 1
    python3 tmp-hmp.py /tmp/el-mon.sock "mouse_button 0" >/dev/null 2>&1
    ;;
esac
exit 0