#!/bin/sh
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
echo "=== RC: funcoes vitais de entrada/USB ==="
grep -n -e "start_boot_service()" -e "start_keyboard_services()" -e "girotron_input_report()" -e "launch_desktop()" -e "publish_desktop_ready" -e "girotron.desktop.ready" -e "girotron_boot_usb_probe" -e "service -c -n up /service/usbd" -e "usb_request=start" -e "write_component_status usb" "$P/minix/releasetools/girotron-15b-rc.local" | head -60
echo "=== DESKTOP: ready + leitor ==="
grep -n -e "publish_desktop_ready" -e "girotron.desktop.ready" -e "input_reader_reopen_devices" -e "start_input_reader" -e "try_reopen_input_devices" -e "open_input_devices" "$P/minix/commands/girotron/girotron_desktop.c" | head -60
echo "=== tamanhos no disco (fontes) ==="
ls -l "$P/minix/releasetools/girotron-15b-rc.local" "$P/minix/commands/girotron/girotron_desktop.c"
sha256sum "$P/minix/releasetools/girotron-15b-rc.local"
