echo "=== MBR (primeiros 64 bytes) e assinatura ==="
for f in girotron-15b-usb-controllers-20261127-ee.img girotron-15b-usb-controllers-20261127-ff.img; do
	p=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/downloads/$f
	echo "--- $f"
	od -An -tx1 -N16 "$p"
	echo -n "boot signature (0x1FE): "
	od -An -tx1 -j510 -N2 "$p"
	echo -n "ISO PVD magic @0x8001: "
	dd if="$p" bs=1 skip=32769 count=5 2>/dev/null
	echo
	echo -n "md5 of first 1 MiB: "
	dd if="$p" bs=1M count=1 2>/dev/null | md5sum
done