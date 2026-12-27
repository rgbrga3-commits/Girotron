#!/bin/sh
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
echo "=== DESKTOP: abertura/leitura de input ==="
grep -n -e open_input_devices -e start_input_reader -e kbdmux -e mousemux -e /dev/kbd -e input_reader -e handle_key -e handle_mouse "$P/minix/commands/girotron/girotron_desktop.c" | head -80
echo "=== DESKTOP: O_NONBLOCK/select/read nos fds de input ==="
grep -n -e O_NONBLOCK -e "select(" -e "ppoll" "$P/minix/commands/girotron/girotron_desktop.c" | head -40
echo "=== RC.LOCAL: launch_desktop e arranque de input/usb ==="
grep -n -e "launch_desktop()" -e "start_boot_service input" -e "start_boot_service pckbd" -e "service/input" -e "girotron_usb_controller" -e "usb_request=start" -e "/service/usbd" -e "service up /service/usbd" "$P/minix/releasetools/girotron-15b-rc.local" | head -60
