#!/bin/sh
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
F=$P/minix/commands/girotron/girotron_desktop.c
echo "=== enum app_kind / catalogo ==="
grep -n "enum app_kind\|APP_LLM\|APP_FILES\|APP_PLAYER\|app_catalog\|dock_letter\|letter.*APP" "$F" | head -80
echo
echo "=== Eolita: abrir ficheiro / enter ==="
grep -n "eolite_enter\|eolite_open\|open_selected\|desktop_open\|girotron_player\|execl\|system(\|fork()" "$F" | head -120
echo
echo "=== FAT API (headers) ==="
grep -rn "girotron_fat_write\|girotron_fat_read\|gfat_\|FAT.*write\|fat_write_file" "$P/minix/commands/girotron" "$P/minix/include/minix/girotron_fat.h" 2>/dev/null | head -80
ls "$P"/minix/commands/girotron/*fat* "$P"/minix/include/minix/*fat* 2>/dev/null
echo
echo "=== /proc formatos usados no projecto ==="
grep -rn "/proc/meminfo\|/proc/stat\|/proc/[0-9]\|ps -e\|sysctl\|getloadavg" "$P/minix/commands/girotron" "$P/minix/releasetools/girotron-netinit.sh" 2>/dev/null | head -60
echo
echo "=== shell/console existente no desktop ==="
grep -n "console\|launch_console\|girotron.*shell\|/bin/sh" "$F" | head -60
echo "=== FIM ==="
