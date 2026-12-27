#!/bin/bash
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix || exit 1
echo "=== ahci.c chaves"
grep -n -E 'setup_prdt|vumap|vp_size|vp_addr|sys_vumap|micro_delay|port_hardreset|port_intr|port_timeout|ahci_trace' minix/drivers/storage/ahci/ahci.c
echo "=== rc.local chaves"
grep -n -E 'ahci|at_wini|probe_disk|start_ahci_service|HDC|hdc' minix/releasetools/girotron-15b-rc.local
