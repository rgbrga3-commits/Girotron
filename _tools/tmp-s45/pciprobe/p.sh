drv=
while read -r pci_id pci_driver; do
    [ -n "$pci_id" ] || continue
    [ -n "$pci_driver" ] || continue
    if grep -qi "$pci_id" pci.log 2>/dev/null; then
        drv=$pci_driver
        break
    fi
done <./net-pci
echo "$drv"
