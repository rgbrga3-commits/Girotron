#!/bin/bash
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix || exit 1
echo "=== onde girotron_hdc_raw_device e definido (nao lido)"
grep -rn "girotron_hdc_raw_device" minix/ 2>/dev/null | grep -v "sysenv girotron_hdc_raw_device" | grep -v "hdc_device=" | head -40
echo "=== auto-usb0"
grep -rn "auto-usb0" minix/ 2>/dev/null | head -40
echo "=== girotron_hdc= assignments"
grep -rn "girotron_hdc=" minix/ 2>/dev/null | grep -v "sysenv" | head -40
echo "=== sysenv set (boot monitor / cfg)"
grep -rn "girotron_hdc" minix/releasetools/ 2>/dev/null | head -40
echo "=== ficheiros cfg/minixrc"
find minix/releasetools -name "*.cfg" -o -name "minixrc" 2>/dev/null | head