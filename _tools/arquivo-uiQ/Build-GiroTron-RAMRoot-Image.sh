#!/bin/sh
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
MINIX_SRC=${MINIX_SRC:-/root/minix-src}
MINIX_OBJ=${MINIX_OBJ:-$MINIX_SRC/obj}
DESTDIR=${DESTDIR:-$MINIX_OBJ/destdir.girotron}
TOOLDIR=${TOOLDIR:-$MINIX_OBJ/tooldir.$(uname -s)-$(uname -r)-$(uname -m)}
NBMAKE_I386=${NBMAKE_I386:-$TOOLDIR/bin/nbmake-i386}
GIROTRON_RC_FILE=${GIROTRON_RC_FILE:-$SCRIPT_DIR/minix/releasetools/girotron_x86.rc}
GIROTRON_RELEASETOOLSDIR=${GIROTRON_RELEASETOOLSDIR:-$MINIX_SRC/releasetools/}
OUTPUT_DIR=$SCRIPT_DIR/_tools/downloads
OUTPUT_IMG=${1:-$OUTPUT_DIR/girotron-desktop-working-usb.img}
RAMROOT_SIZE=${RAMROOT_SIZE:-320}
GIROTRON_BOOTLOG_USB_PARTITION=${GIROTRON_BOOTLOG_USB_PARTITION:-0}
USB_IO_TEST_OUTPUT=${USB_IO_TEST_OUTPUT:-usb}

if [ "${USB_IO_TEST_DIRECT:-0}" != "0" ]; then
	echo "USB_IO_TEST_DIRECT is unsafe and no longer supported." >&2
	exit 1
fi
case "$USB_IO_TEST_OUTPUT" in
usb) ;;
iso)
	if [ "${USB_IO_TEST:-0}" != "1" ]; then
		echo "USB_IO_TEST_OUTPUT=iso requires USB_IO_TEST=1" >&2
		exit 1
	fi
	;;
*)
	echo "USB_IO_TEST_OUTPUT must be usb or iso" >&2
	exit 1
	;;
esac

if [ "$GIROTRON_BOOTLOG_USB_PARTITION" != "0" ] &&
   [ "$GIROTRON_BOOTLOG_USB_PARTITION" != "1" ]; then
	echo "GIROTRON_BOOTLOG_USB_PARTITION must be 0 or 1" >&2
	exit 1
fi
if [ "${USB_IO_TEST:-0}" = "1" ] &&
   [ "$GIROTRON_BOOTLOG_USB_PARTITION" = "1" ]; then
	echo "USB I/O test images cannot auto-write boot logs; use the signed test disk." >&2
	exit 1
fi

for tool in python3 mktemp cp rm sh bash sha256sum stat truncate; do
	if ! command -v "$tool" >/dev/null 2>&1; then
		echo "Required tool not found: $tool" >&2
		exit 1
	fi
done

if [ ! -x "$NBMAKE_I386" ] || [ ! -x "$TOOLDIR/bin/nbmkfs.mfs" ]; then
	echo "MINIX i386 build tools not found under $TOOLDIR" >&2
	exit 1
fi

if [ ! -f "$DESTDIR/boot/minix/.temp/mod06_memory" ] ||
   [ ! -f "$MINIX_SRC/girotron_x86.rc" ]; then
	echo "The GiroTron i386 distribution is incomplete in $DESTDIR" >&2
	exit 1
fi
for usb_path in \
	"$DESTDIR/service/usbd" \
	"$DESTDIR/service/usb_storage" \
	"$DESTDIR/etc/system.conf.d/usbd" \
	"$DESTDIR/etc/system.conf.d/usb_storage" \
	"$DESTDIR/usr/bin/devmand" \
	"$DESTDIR/usr/bin/mkfifo" \
	"$DESTDIR/etc/devmand/usb_storage.cfg" \
	"$DESTDIR/etc/devmand/scripts/block"; do
	if [ ! -s "$usb_path" ]; then
		echo "USB post-boot service is missing from the i386 distribution: $usb_path" >&2
		exit 1
	fi
done

if [ -e "$OUTPUT_IMG" ]; then
	echo "Refusing to overwrite existing output: $OUTPUT_IMG" >&2
	exit 1
fi

mkdir -p "$(dirname -- "$OUTPUT_IMG")"
TEMP_DIR=$(mktemp -d "$MINIX_OBJ/.girotron-ramroot.XXXXXX")
cleanup()
{
	if [ "$USB_IO_TEST_MARKER_CREATED" = "1" ]; then
		rm -f -- "$USB_IO_TEST_MARKER"
	fi
	if [ "${KEEP_BUILD:-0}" = "1" ]; then
		echo "Retained build directory: $TEMP_DIR" >&2
	else
		rm -rf -- "$TEMP_DIR"
	fi
}
trap cleanup EXIT
trap 'exit 1' HUP INT TERM

STAGE=$TEMP_DIR/destdir
ROOT_MFS=$TEMP_DIR/root.mfs
ROOT_MFS_COMPRESSED=$TEMP_DIR/root.mfs.z
RAMROOT_EXTRA_MTREE=$TEMP_DIR/ramroot-extra.mtree
RAM_OBJDIR=$TEMP_DIR/obj/minix/drivers/storage/memory
CUSTOM_NBMAKE=$TEMP_DIR/nbmake-i386-ramroot
BASE_DESTDIR=$DESTDIR
USB_IO_TEST_MARKER=$BASE_DESTDIR/etc/girotron-usb-io-test
USB_IO_TEST_MARKER_CREATED=0

if [ "${USB_IO_TEST:-0}" = "1" ] &&
   [ ! -e "$USB_IO_TEST_MARKER" ]; then
	: >"$USB_IO_TEST_MARKER"
	USB_IO_TEST_MARKER_CREATED=1
fi

GIROTRON_RC_FILE="$GIROTRON_RC_FILE" \
GIROTRON_RC_FILE_IS_OVERRIDE=1 \
	sh "$SCRIPT_DIR/minix/patches/apply-girotron-minix-patches.sh" "$MINIX_SRC"

echo "Building devmand with per-device USB matching and nonblocking dispatch"
cp -- "$SCRIPT_DIR/minix/commands/devmand/main.c" \
	"$MINIX_SRC/minix/commands/devmand/main.c"
(
	cd "$MINIX_SRC/minix/commands/devmand"
	ARCH=i386 OBJ="$MINIX_OBJ" CROSS_TOOLS="$TOOLDIR/bin" \
		DESTDIR="$DESTDIR" "$NBMAKE_I386" -B all install
)
if [ ! -s "$DESTDIR/usr/bin/devmand" ]; then
	echo "devmand rebuild did not install its binary" >&2
	exit 1
fi

(
	cd "$MINIX_SRC/minix/include/minix"
	ARCH=i386 OBJ="$MINIX_OBJ" CROSS_TOOLS="$TOOLDIR/bin" \
		DESTDIR="$DESTDIR" "$NBMAKE_I386" includes
)
(
	cd "$MINIX_SRC/minix/include/ddekit"
	ARCH=i386 OBJ="$MINIX_OBJ" CROSS_TOOLS="$TOOLDIR/bin" \
		DESTDIR="$DESTDIR" "$NBMAKE_I386" includes
)

python3 - "$DESTDIR" "$STAGE" <<'PY'
import os
import shutil
import sys
from pathlib import Path

source = Path(sys.argv[1])
stage = Path(sys.argv[2])
stage.mkdir(parents=True)

for current, directories, files in os.walk(source, followlinks=False):
    source_dir = Path(current)
    relative = source_dir.relative_to(source)
    stage_dir = stage / relative
    stage_dir.mkdir(parents=True, exist_ok=True)

    for name in list(directories):
        source_path = source_dir / name
        if source_path.is_symlink():
            os.symlink(os.readlink(source_path), stage_dir / name)
            directories.remove(name)

    for name in files:
        source_path = source_dir / name
        target_path = stage_dir / name
        if source_path.is_symlink():
            os.symlink(os.readlink(source_path), target_path)
        else:
            os.symlink(str(source_path), target_path)

for relative in ("etc/pwd.db", "etc/spwd.db"):
    path = stage / relative
    if path.is_symlink():
        target = path.resolve()
        path.unlink()
        shutil.copy2(target, path)
PY

python3 - "$STAGE/etc/rc" <<'PY'
import os
import re
import stat
import sys
from pathlib import Path

path = Path(sys.argv[1])
contents = path.read_text()
pattern = re.compile(
    r'(?m)^([ \t]*)umount /dev/imgrd > /dev/null \|\| '
    r'echo "Failed to unmount boot ramdisk"\n\1ramdisk 0 /dev/imgrd '
    r'\|\| echo "Failed to free boot ramdisk"$'
)
replacement = (
    r'\1if [ "`printroot -r`" != /dev/imgrd ]' "\n"
    r'\1then' "\n"
    r'\1\tumount /dev/imgrd > /dev/null || echo "Failed to unmount boot ramdisk"' "\n"
    r'\1\tramdisk 0 /dev/imgrd || echo "Failed to free boot ramdisk"' "\n"
    r'\1fi'
)
contents, count = pattern.subn(replacement, contents)
if count == 0 and 'if [ "`printroot -r`" != /dev/imgrd ]' in contents:
    print("Staged /etc/rc already preserves an imgrd root")
elif count != 1:
    raise SystemExit("Cannot safely patch staged /etc/rc for an imgrd root")

devmand_pattern = re.compile(
    r'(?m)^([ \t]*)devmand -d /etc/devmand -d /usr/pkg/etc/devmand &$'
)

def start_devmand(match):
    indent = match.group(1)
    lines = [
        "if [ ! -r /sys/events ]; then",
        "    if ! /bin/mount -a; then",
        "        echo \"devmand: mount -a failed before startup\" >&2",
        "    fi",
        "    if [ ! -r /sys/events ]; then",
        "        if ! /bin/mount -t devman -o rw,rslabel=devman none /sys; then",
        "            echo \"devmand: unable to mount devman before startup\" >&2",
        "        fi",
        "    fi",
        "    attempt=0",
        "    while [ \"$attempt\" -lt 10 ] && [ ! -r /sys/events ]; do",
        "        attempt=$((attempt + 1))",
        "        sleep 1",
        "    done",
        "fi",
        "if [ -r /sys/events ]; then",
    ]
    if os.environ.get("USB_IO_TEST") == "1":
        lines.append(
            "    if [ \"$(/bin/sysenv girotron_usb_experimental "
            "2>/dev/null)\" = \"yes\" ]; then"
        )
        lines.extend((
            "        if [ -f /etc/girotron-usb-io-test ]; then",
            "            /bin/sh /etc/girotron-devmand-run &",
            "        else",
            "            /bin/sh /etc/girotron-devmand-run &",
            "        fi",
        ))
        lines.extend((
            "    else",
            "        echo \"devmand: skipped; USB experimental boot entry not selected\" >&2",
            "    fi",
        ))
    elif os.environ.get("GIROTRON_DEVMAND_DIAGNOSTICS") == "1":
        lines.extend((
            "    if [ \"$(/bin/sysenv girotron_usb_experimental "
            "2>/dev/null)\" = \"yes\" ]; then",
            "        /bin/sh /etc/girotron-devmand-run &",
            "    else",
            "        echo \"devmand: skipped; USB experimental boot entry not selected\" >&2",
            "    fi",
        ))
    else:
        lines.extend((
            "    if [ \"$(/bin/sysenv girotron_usb_experimental "
            "2>/dev/null)\" = \"yes\" ]; then",
            "        /bin/sh /etc/girotron-devmand-run &",
            "    else",
            "        echo \"devmand: skipped; USB experimental boot entry not selected\" >&2",
            "    fi",
        ))
    lines.extend((
        "else",
        "    echo \"devmand: /sys/events unavailable; startup skipped\" >&2",
        "fi",
    ))
    return "\n".join(indent + line for line in lines)

contents, devmand_count = devmand_pattern.subn(start_devmand, contents)
if devmand_count != 1:
    raise SystemExit("Cannot safely guard devmand startup on /sys/events")

if count == 1 or devmand_count == 1:
    mode = stat.S_IMODE(path.stat().st_mode)
    if path.is_symlink():
        path.unlink()
    path.write_text(contents)
    os.chmod(path, mode)
if count == 1:
    print("Staged /etc/rc now preserves /dev/imgrd when it is the root")
if devmand_count == 1:
    print("Staged /etc/rc mounts /sys before starting devmand")
PY

if [ -n "${INIT_BINARY:-}" ]; then
	if [ ! -s "$INIT_BINARY" ]; then
		echo "Init binary override not found: $INIT_BINARY" >&2
		exit 1
	fi
	for relative in sbin/init boot/minix/.temp/mod11_init; do
		target=$STAGE/$relative
		if [ ! -e "$target" ] && [ ! -L "$target" ]; then
			echo "Init binary target not found in staging: $relative" >&2
			exit 1
		fi
		rm -f -- "$target"
		cp -- "$INIT_BINARY" "$target"
	done
	echo "Using rebuilt init for the root filesystem and boot module"
fi

if [ ! -f "$BASE_DESTDIR/usr/bin/MAKEDEV" ]; then
	echo "MINIX MAKEDEV script not found in $BASE_DESTDIR/usr/bin" >&2
	exit 1
fi
cp -p -- "$BASE_DESTDIR/usr/bin/MAKEDEV" "$STAGE/dev/MAKEDEV"
sh "$BASE_DESTDIR/usr/bin/MAKEDEV" -m -s >"$RAMROOT_EXTRA_MTREE"
printf '%s\n' \
	'./dev/MAKEDEV type=file uid=0 gid=0 mode=0555' \
	>>"$RAMROOT_EXTRA_MTREE"

if [ "${GIROTRON_RAWPROBE_TEST:-0}" = "1" ]; then
	RAWPROBE_CC=$TOOLDIR/bin/i586-elf32-minix-gcc
	if [ ! -x "$RAWPROBE_CC" ]; then
		echo "MINIX i386 compiler not found: $RAWPROBE_CC" >&2
		exit 1
	fi
	"$RAWPROBE_CC" -O2 -fno-builtin -std=gnu99 -Werror \
		-D_MINIX_SYSTEM=1 --sysroot="$STAGE" \
		-I"$SCRIPT_DIR/minix/include" \
		-I"$MINIX_SRC/minix/include" \
		-o "$STAGE/usr/bin/girotron_rawprobe" \
		"$SCRIPT_DIR/minix/commands/girotron_rawprobe.c" \
		"$SCRIPT_DIR/minix/servers/girotron/raw_device.c" \
		"$SCRIPT_DIR/minix/servers/girotron/girotron_hdc_region.c" \
		"$SCRIPT_DIR/minix/servers/girotron/girotron_hdc_raw.c"
	chmod 0555 "$STAGE/usr/bin/girotron_rawprobe"
	: >"$STAGE/etc/girotron-rawprobe-test"
	chmod 0444 "$STAGE/etc/girotron-rawprobe-test"
	if [ "${GIROTRON_RAWPROBE_C0D0_TEST:-0}" = "1" ]; then
		: >"$STAGE/etc/girotron-rawprobe-c0d0-test"
		chmod 0444 "$STAGE/etc/girotron-rawprobe-c0d0-test"
	fi
	RAWPROBE_RC_HOOK=$STAGE/usr/pkg/etc/rc.d/zz-girotron-rawprobe
	if [ -e "$RAWPROBE_RC_HOOK" ] || [ -L "$RAWPROBE_RC_HOOK" ]; then
		echo "Refusing to overwrite staged raw-probe hook: $RAWPROBE_RC_HOOK" >&2
		exit 1
	fi
	cp -- "$SCRIPT_DIR/minix/releasetools/girotron_rawprobe_rc.sh" \
		"$RAWPROBE_RC_HOOK"
	chmod 0555 "$RAWPROBE_RC_HOOK"
	printf '%s\n' \
		'./usr/bin/girotron_rawprobe type=file uid=0 gid=0 mode=0555' \
		'./etc/girotron-rawprobe-test type=file uid=0 gid=0 mode=0444' \
		'./proc type=dir uid=0 gid=0 mode=0555' \
		'./usr/pkg/etc/rc.d/zz-girotron-rawprobe type=file uid=0 gid=0 mode=0555' \
		>>"$RAMROOT_EXTRA_MTREE"
	if [ "${GIROTRON_RAWPROBE_C0D0_TEST:-0}" = "1" ]; then
		printf '%s\n' \
			'./etc/girotron-rawprobe-c0d0-test type=file uid=0 gid=0 mode=0444' \
			>>"$RAMROOT_EXTRA_MTREE"
	fi
	echo "Built test-only standalone raw probe"
else
	for relative in \
		etc/girotron-rawprobe-test \
		etc/girotron-rawprobe-c0d0-test \
		usr/bin/girotron_rawprobe \
		usr/pkg/etc/rc.d/zz-girotron-rawprobe; do
		if [ -e "$STAGE/$relative" ] || [ -L "$STAGE/$relative" ]; then
			echo "Product image contains test-only raw probe file: $relative" >&2
			exit 1
		fi
	done
fi

if [ "$GIROTRON_BOOTLOG_USB_PARTITION" = "1" ]; then
	BOOTLOG_CC=$TOOLDIR/bin/i586-elf32-minix-gcc
	if [ ! -x "$BOOTLOG_CC" ]; then
		echo "MINIX i386 compiler not found: $BOOTLOG_CC" >&2
		exit 1
	fi
	"$BOOTLOG_CC" -O2 -fno-builtin -std=gnu99 -Werror \
		-D_MINIX_SYSTEM=1 --sysroot="$STAGE" \
		-I"$MINIX_SRC/minix/include" \
		-o "$STAGE/usr/bin/girotron_bootlog" \
		"$SCRIPT_DIR/minix/commands/girotron_bootlog.c"
	chmod 0555 "$STAGE/usr/bin/girotron_bootlog"
	: >"$STAGE/etc/girotron-bootlog"
	chmod 0444 "$STAGE/etc/girotron-bootlog"
	printf '%s\n' \
		'./usr/bin/girotron_bootlog type=file uid=0 gid=0 mode=0555' \
		'./etc/girotron-bootlog type=file uid=0 gid=0 mode=0444' \
		>>"$RAMROOT_EXTRA_MTREE"
	echo "Built boot-log writer for the dedicated USB partition"
else
	for relative in etc/girotron-bootlog usr/bin/girotron_bootlog; do
		if [ -e "$STAGE/$relative" ] || [ -L "$STAGE/$relative" ]; then
			echo "Product image contains boot-log files without its partition: $relative" >&2
			exit 1
		fi
	done
fi

python3 - "$NBMAKE_I386" "$CUSTOM_NBMAKE" "$RAM_OBJDIR" <<'PY'
import shlex
import sys

source, target, objdir = sys.argv[1:]
with open(source, encoding="utf-8") as file:
    lines = file.readlines()
matches = [i for i, line in enumerate(lines) if line.startswith("MAKEOBJDIR=")]
if len(matches) != 1:
    raise SystemExit("Unexpected nbmake-i386 wrapper; refusing to alter it")
lines[matches[0]] = "MAKEOBJDIR=%s; export MAKEOBJDIR\n" % shlex.quote(objdir)
with open(target, "w", encoding="utf-8") as file:
    file.writelines(lines)
PY
chmod +x "$CUSTOM_NBMAKE"
mkdir -p "$RAM_OBJDIR"

USB_STORAGE_CONF=$MINIX_SRC/minix/drivers/usb/usb_storage/usb_storage.conf
if ! grep -Eq '(^|[[:space:]])mfs([[:space:];]|$)' "$USB_STORAGE_CONF"; then
	echo "USB storage IPC policy does not allow MFS: $USB_STORAGE_CONF" >&2
	exit 1
fi
rm -f -- "$STAGE/etc/system.conf.d/usb_storage"
cp -- "$USB_STORAGE_CONF" "$STAGE/etc/system.conf.d/usb_storage"

USB_HID_DEVMAND_CONF=$MINIX_SRC/minix/drivers/usb/usb_hid/usb_hid.cfg
if [ ! -s "$USB_HID_DEVMAND_CONF" ]; then
	echo "USB HID devmand configuration is missing: $USB_HID_DEVMAND_CONF" >&2
	exit 1
fi
mkdir -p "$DESTDIR/etc/devmand" "$STAGE/etc/devmand"
cp -- "$USB_HID_DEVMAND_CONF" "$DESTDIR/etc/devmand/usb_hid.cfg"
rm -f -- "$STAGE/etc/devmand/usb_hid.cfg"
cp -- "$USB_HID_DEVMAND_CONF" "$STAGE/etc/devmand/usb_hid.cfg"
chmod 0444 "$DESTDIR/etc/devmand/usb_hid.cfg" \
	"$STAGE/etc/devmand/usb_hid.cfg"
printf '%s\n' \
	'./etc/devmand/usb_hid.cfg type=file uid=0 gid=0 mode=0444' \
	>>"$RAMROOT_EXTRA_MTREE"

python3 - "$STAGE/etc/devmand/scripts/block" <<'PY'
import os
import re
import stat
import sys
from pathlib import Path

path = Path(sys.argv[1])
contents = path.read_text()
pattern = re.compile(
    r"(?m)^([ \t]*)mknod /dev/(\S+) b (\S+) ([0-9]+);$"
)

def create_node(match):
    indent, node, major, minor = match.groups()
    return (
        f"{indent}if [ ! -b /dev/{node} ]; then "
        f"/sbin/mknod /dev/{node} b {major} {minor} || exit 1; fi"
    )

contents, count = pattern.subn(create_node, contents)
if count != 21:
    raise SystemExit(
        "Unexpected devmand block-node script; refusing to alter it "
        f"(matched {count} mknod commands)"
    )

mode = stat.S_IMODE(path.stat().st_mode)
if path.is_symlink():
    path.unlink()
path.write_text(contents)
os.chmod(path, mode)
print("Staged devmand block script now creates USB nodes via /sbin/mknod")
PY

(
	cd "$MINIX_SRC/minix/drivers/video/fb"
	ARCH=i386 OBJ="$MINIX_OBJ" CROSS_TOOLS="$TOOLDIR/bin" \
		DESTDIR="$DESTDIR" "$NBMAKE_I386" all install
)
FB_DRIVER=$DESTDIR/service/fb
if [ ! -s "$FB_DRIVER" ]; then
	echo "Framebuffer driver build did not produce $FB_DRIVER" >&2
	exit 1
fi
rm -f -- "$STAGE/service/fb"
cp -- "$FB_DRIVER" "$STAGE/service/fb"

(
	cd "$MINIX_SRC/minix/drivers/hid/pckbd"
	ARCH=i386 OBJ="$MINIX_OBJ" CROSS_TOOLS="$TOOLDIR/bin" \
		DESTDIR="$DESTDIR" "$NBMAKE_I386" all install
)
(
	cd "$MINIX_SRC/minix/drivers/bus/pci"
	ARCH=i386 OBJ="$MINIX_OBJ" CROSS_TOOLS="$TOOLDIR/bin" \
		DESTDIR="$DESTDIR" "$NBMAKE_I386" -B all install
)
if [ ! -s "$DESTDIR/service/pci" ]; then
	echo "PCI service rebuild did not produce $DESTDIR/service/pci" >&2
	exit 1
fi
# Guarda contra definicoes duplicadas no rc do GiroTron. Nesta ronda uma linha
# `start_hdc_startup()` orfa (duas definicoes seguidas) passou o `sh -n` mas
# matou o worker do HDC com exit 239: a imagem arrancava para o desktop sem HDC
# nem AHCI e sem uma unica mensagem a dizer por que. Basta contar as definicoes.
# Nota: o rc que arranca e o GIROTRON_RC_FILE (o $STAGE/etc/rc e o rc do MINIX,
# instalado pela distribuicao), pelo que a verificacao e feita no ficheiro certo.
if [ ! -f "$GIROTRON_RC_FILE" ]; then
	echo "GiroTron rc file not found: $GIROTRON_RC_FILE" >&2
	exit 1
fi
for rc_function in start_hdc_startup start_ahci_service start_boot_service; do
	rc_definitions=$(grep -c "$rc_function()" "$GIROTRON_RC_FILE" || true)
	if [ "$rc_definitions" != "1" ]; then
		echo "GiroTron rc defines $rc_function $rc_definitions times (expected 1)" >&2
		exit 1
	fi
done

# O driver AHCI (SATA) passa a ser reconstruido aqui. A razao e concreta: a
# distribuicao pode trazer um binario antigo em $DESTDIR/service/ahci (foi o que
# aconteceu - o objecto era de 8 de Novembro) e o rc tenta arranca-lo no caminho
# HDC (at_wini -> ahci). Sem este passo a imagem embarca um driver que nao tem o
# interruptor ahci=0/no_ahci=1 nem a lista ahci0_devices, e o `rc` nao consegue
# desligar o AHCI nas maquinas sem SATA. Como o RAM-root e construido a partir
# de uma leitura da arvore inteira de $DESTDIR, basta reconstruir o binario para
# que a versao desta arvore seja a embarcada.
echo "Building the AHCI (SATA) storage driver"
(
	cd "$MINIX_SRC/minix/drivers/storage/ahci"
	ARCH=i386 OBJ="$MINIX_OBJ" CROSS_TOOLS="$TOOLDIR/bin" \
		DESTDIR="$DESTDIR" "$NBMAKE_I386" -B all install
)
AHCI_DRIVER=$DESTDIR/service/ahci
if [ ! -s "$AHCI_DRIVER" ]; then
	echo "AHCI driver build did not produce $AHCI_DRIVER" >&2
	exit 1
fi
if ! grep -aqF 'desligado por sysenv' "$AHCI_DRIVER"; then
	echo "AHCI driver in the RAM-root lacks the sysenv switch" >&2
	exit 1
fi


(
	cd "$MINIX_SRC/minix/servers/girotron"
	ARCH=i386 OBJ="$MINIX_OBJ" CROSS_TOOLS="$TOOLDIR/bin" \
		DESTDIR="$DESTDIR" "$NBMAKE_I386" all install
)

# Compila o comando girotron (desktop + ferramentas FAT/NTFS/console)
# O binário /usr/bin/girotron é invocado pelo rc via `exec /usr/bin/girotron --desktop`
echo "Building the girotron desktop command"
(
	cd "$MINIX_SRC/minix/commands/girotron"
	ARCH=i386 OBJ="$MINIX_OBJ" CROSS_TOOLS="$TOOLDIR/bin" \
		DESTDIR="$DESTDIR" "$NBMAKE_I386" -B all install
)
GIROTRON_CMD=$DESTDIR/usr/bin/girotron
if [ ! -s "$GIROTRON_CMD" ]; then
	echo "girotron command build did not produce $GIROTRON_CMD" >&2
	exit 1
fi
rm -f -- "$STAGE/usr/bin/girotron"
cp -- "$GIROTRON_CMD" "$STAGE/usr/bin/girotron"
(
	cd "$MINIX_SRC/minix/commands/girotron"
	ARCH=i386 OBJ="$MINIX_OBJ" CROSS_TOOLS="$TOOLDIR/bin" \
		DESTDIR="$DESTDIR" "$NBMAKE_I386" all install
)
(
	cd "$MINIX_SRC/minix/lib/libminixfs"
	if [ "${GIROTRON_IMGRD_EINVAL_FALLBACK:-0}" = "1" ]; then
		ARCH=i386 OBJ="$MINIX_OBJ" CROSS_TOOLS="$TOOLDIR/bin" \
			DESTDIR="$DESTDIR" "$NBMAKE_I386" -B \
			GIROTRON_IMGRD_EINVAL_FALLBACK=yes all install
	else
		ARCH=i386 OBJ="$MINIX_OBJ" CROSS_TOOLS="$TOOLDIR/bin" \
			DESTDIR="$DESTDIR" "$NBMAKE_I386" -B all install
	fi
)
MFS_OBJDIR=$(
	cd "$MINIX_SRC/minix/fs/mfs"
	ARCH=i386 OBJ="$MINIX_OBJ" CROSS_TOOLS="$TOOLDIR/bin" \
		"$NBMAKE_I386" -V .OBJDIR
)
(
	cd "$MINIX_SRC/minix/fs/mfs"
	ARCH=i386 OBJ="$MINIX_OBJ" CROSS_TOOLS="$TOOLDIR/bin" \
		DESTDIR="$DESTDIR" "$NBMAKE_I386" -B all
)
MFS_BINARY=$MFS_OBJDIR/mfs
if [ ! -s "$MFS_BINARY" ]; then
	echo "MFS build did not produce $MFS_BINARY" >&2
	exit 1
fi
(
	cd "$MINIX_SRC/minix/lib/libblockdriver"
	if [ "${USB_IO_TEST:-0}" = "1" ] &&
	   [ "${GIROTRON_IMGRD_DIAGNOSTICS:-0}" = "1" ]; then
		ARCH=i386 OBJ="$MINIX_OBJ" CROSS_TOOLS="$TOOLDIR/bin" \
			DESTDIR="$DESTDIR" "$NBMAKE_I386" -B \
			GIROTRON_IMGRD_DIAGNOSTICS=yes all install
	elif [ "${USB_IO_TEST:-0}" = "1" ]; then
		ARCH=i386 OBJ="$MINIX_OBJ" CROSS_TOOLS="$TOOLDIR/bin" \
			DESTDIR="$DESTDIR" "$NBMAKE_I386" -B all install
	elif [ "${GIROTRON_IMGRD_DIAGNOSTICS:-0}" = "1" ]; then
		ARCH=i386 OBJ="$MINIX_OBJ" CROSS_TOOLS="$TOOLDIR/bin" \
			DESTDIR="$DESTDIR" "$NBMAKE_I386" -B \
			GIROTRON_IMGRD_DIAGNOSTICS=yes all install
	else
		ARCH=i386 OBJ="$MINIX_OBJ" CROSS_TOOLS="$TOOLDIR/bin" \
			DESTDIR="$DESTDIR" "$NBMAKE_I386" all install
	fi
)
# 22/11/2026: a falha de energia deixou artefactos truncados na arvore (um
# usbd.o com 0 bytes, por exemplo). O bmake nao os refaz sozinho - o "-B" do
# bmake e o modo de compatibilidade, nao "sempre refazer" - e o resultado foi
# um usbd invalido que morria sem escrever um unico traco no tty00; no
# computador fisico isso aparece como falha do HDC ("IPC HDC"). Apagar os
# objetos e servicos truncados garante que este build os refaz mesmo.
echo "Discarding truncated USB build artifacts"
find "$MINIX_SRC/minix/drivers/usb" "$MINIX_SRC/minix/lib/libddekit" \
	\( -name '*.o' -o -name '*.a' \) -size 0c -delete 2>/dev/null || true
find "$MINIX_SRC/minix/drivers/usb" -size 0c \
	\( -name usbd -o -name usb_storage -o -name usb_hid \) -delete 2>/dev/null || true
rm -f "$DESTDIR/service/usbd" "$DESTDIR/service/usb_storage" \
	"$DESTDIR/service/usb_hid"

echo "Rebuilding the core DDEKit library with PCI support"
(
	cd "$MINIX_SRC/minix/lib/libddekit/build/ddekit"
	ARCH=i386 OBJ="$MINIX_OBJ" CROSS_TOOLS="$TOOLDIR/bin" \
		DESTDIR="$DESTDIR" "$NBMAKE_I386" -B all install
)
if [ ! -s "$DESTDIR/usr/lib/libddekit.a" ]; then
	echo "DDEKit core library rebuild did not produce $DESTDIR/usr/lib/libddekit.a" >&2
	exit 1
fi
echo "Rebuilding the USB server library with registration-result tracing"
(
	cd "$MINIX_SRC/minix/lib/libddekit/build/ddekit_usb_server"
	ARCH=i386 OBJ="$MINIX_OBJ" CROSS_TOOLS="$TOOLDIR/bin" \
			DESTDIR="$DESTDIR" "$NBMAKE_I386" -B all install
)
if [ ! -s "$DESTDIR/usr/lib/libddekit_usb_server.a" ]; then
	echo "USB server library rebuild did not produce $DESTDIR/usr/lib/libddekit_usb_server.a" >&2
	exit 1
fi
echo "Rebuilding the USB client library with queue-before-init ordering"
(
	cd "$MINIX_SRC/minix/lib/libddekit/build/ddekit_usb_client"
	ARCH=i386 OBJ="$MINIX_OBJ" CROSS_TOOLS="$TOOLDIR/bin" \
		DESTDIR="$DESTDIR" "$NBMAKE_I386" -B all install
)
if [ ! -s "$DESTDIR/usr/lib/libddekit_usb_client.a" ]; then
	echo "USB client library rebuild did not produce $DESTDIR/usr/lib/libddekit_usb_client.a" >&2
	exit 1
fi
(
	cd "$MINIX_SRC/minix/drivers/usb/usbd"
	ARCH=i386 OBJ="$MINIX_OBJ" CROSS_TOOLS="$TOOLDIR/bin" \
		DESTDIR="$DESTDIR" "$NBMAKE_I386" -B all install
)
if [ ! -s "$DESTDIR/service/usbd" ]; then
	echo "USB host service rebuild did not produce $DESTDIR/service/usbd" >&2
	exit 1
fi
(
	cd "$MINIX_SRC/minix/drivers/usb/usb_storage"
	ARCH=i386 OBJ="$MINIX_OBJ" CROSS_TOOLS="$TOOLDIR/bin" \
		DESTDIR="$DESTDIR" "$NBMAKE_I386" -B all install
)
if [ ! -s "$DESTDIR/service/usb_storage" ]; then
	echo "USB mass-storage rebuild did not produce $DESTDIR/service/usb_storage" >&2
	exit 1
fi
echo "Building the xHCI boot-HID input service"
(
	cd "$MINIX_SRC/minix/drivers/usb/usb_hid"
	ARCH=i386 OBJ="$MINIX_OBJ" CROSS_TOOLS="$TOOLDIR/bin" \
		DESTDIR="$DESTDIR" "$NBMAKE_I386" -B all install
)
USB_HID_BINARY=$DESTDIR/service/usb_hid
USB_HID_SYSTEM_CONF=$DESTDIR/etc/system.conf.d/usb_hid
if [ ! -s "$USB_HID_BINARY" ] || [ ! -s "$USB_HID_SYSTEM_CONF" ]; then
	echo "USB HID service build did not install its binary and system policy" >&2
	exit 1
fi
mkdir -p "$STAGE/service" "$STAGE/etc/system.conf.d"
rm -f -- "$STAGE/service/usb_hid" "$STAGE/etc/system.conf.d/usb_hid"
cp -- "$USB_HID_BINARY" "$STAGE/service/usb_hid"
cp -- "$USB_HID_SYSTEM_CONF" "$STAGE/etc/system.conf.d/usb_hid"
chmod 0555 "$STAGE/service/usb_hid"
chmod 0444 "$STAGE/etc/system.conf.d/usb_hid"
printf '%s\n' \
	'./service/usb_hid type=file uid=0 gid=0 mode=0555' \
	'./etc/system.conf.d/usb_hid type=file uid=0 gid=0 mode=0444' \
	>>"$RAMROOT_EXTRA_MTREE"
# Verificacao final: nenhum objeto truncado pode sobreviver a este build.
if find "$MINIX_SRC/minix/drivers/usb" -name '*.o' -size 0c | grep -q .; then
	echo "Truncated USB object survived the rebuild" >&2
	exit 1
fi
echo "Staged USB HID service; host startup remains behind the USB experimental entry"

# --- minixai: motor Mamba/SSM + daemon de rede binario ---------------------
# Dois binarios, ambos construidos com a mesma Makefile.inc do motor:
#   /service/ai_netd   daemon master/slave (TCP puro)
#   /usr/bin/minixai   prova numerica do motor no proprio MINIX
echo "Building the minixai engine tool and the ai_netd daemon"
(
	cd "$MINIX_SRC/minix/usr.bin/minixai"
	ARCH=i386 OBJ="$MINIX_OBJ" CROSS_TOOLS="$TOOLDIR/bin" \
		DESTDIR="$DESTDIR" "$NBMAKE_I386" -B all install
)
(
	cd "$MINIX_SRC/minix/servers/minixai"
	ARCH=i386 OBJ="$MINIX_OBJ" CROSS_TOOLS="$TOOLDIR/bin" \
		DESTDIR="$DESTDIR" "$NBMAKE_I386" -B all install
)
MINIXAI_BINARY=$DESTDIR/usr/bin/minixai
AI_NETD_BINARY=$DESTDIR/service/ai_netd
if [ ! -s "$MINIXAI_BINARY" ] || [ ! -s "$AI_NETD_BINARY" ]; then
	echo "minixai build did not produce both binaries" >&2
	exit 1
fi
mkdir -p "$STAGE/usr/bin"
# O STAGE pode ser uma copia por hardlink do DESTDIR (o ficheiro ja lá esta
# e e o mesmo inode); so se copia quando falta mesmo.
if [ ! -e "$STAGE/usr/bin/minixai" ]; then
	cp -- "$MINIXAI_BINARY" "$STAGE/usr/bin/minixai"
fi
if [ ! -e "$STAGE/service/ai_netd" ]; then
	cp -- "$AI_NETD_BINARY" "$STAGE/service/ai_netd"
fi
chmod 0555 "$STAGE/usr/bin/minixai" "$STAGE/service/ai_netd"
printf '%s\n' \
	'./usr/bin/minixai type=file uid=0 gid=0 mode=0555' \
	'./service/ai_netd type=file uid=0 gid=0 mode=0555' \
	>>"$RAMROOT_EXTRA_MTREE"
echo "Staged minixai (/usr/bin/minixai, /service/ai_netd)"

# --- Rede universal: servidor inet (lwIP) + drivers ethernet ---------------
# Sem rede nao ha ai_netd: o Master/Slave e as APIs de treino/inferencia falam
# TCP binario. Entram os quatro drivers que cobrem quase todo o hardware:
#   virtio_net  QEMU/KVM (o mais rapido em maquina virtual)
#   e1000       Intel (placas e o NIC por omissao do QEMU em modo emulacao)
#   rtl8169     Realtek gigabit (placas novas e muitos dongles USB3)
#   rtl8139     Realtek 10/100 (placas antigas e dongles USB2)
# O rc escolhe em tempo de arranque o primeiro que responder ao PCI e escreve
# /etc/inet.conf a condizer (ver start_net_services em girotron_x86.rc).
echo "Building the inet server and the ethernet drivers"
for net_driver in virtio_net e1000 rtl8169 rtl8139; do
	(
		cd "$MINIX_SRC/minix/drivers/net/$net_driver"
		ARCH=i386 OBJ="$MINIX_OBJ" CROSS_TOOLS="$TOOLDIR/bin" \
			DESTDIR="$DESTDIR" "$NBMAKE_I386" -B all install
	)
done
(
	cd "$MINIX_SRC/minix/net/lwip"
	ARCH=i386 OBJ="$MINIX_OBJ" CROSS_TOOLS="$TOOLDIR/bin" \
		DESTDIR="$DESTDIR" "$NBMAKE_I386" -B all install
)
(
	cd "$MINIX_SRC/minix/net/inet"
	ARCH=i386 OBJ="$MINIX_OBJ" CROSS_TOOLS="$TOOLDIR/bin" \
		DESTDIR="$DESTDIR" "$NBMAKE_I386" -B all install
)
mkdir -p "$STAGE/service" "$STAGE/etc/system.conf.d"
for net_service in inet lwip virtio_net e1000 rtl8169 rtl8139; do
	if [ ! -s "$DESTDIR/service/$net_service" ]; then
		echo "network build did not produce $DESTDIR/service/$net_service" >&2
		exit 1
	fi
	if [ ! -e "$STAGE/service/$net_service" ]; then
		cp -- "$DESTDIR/service/$net_service" "$STAGE/service/$net_service"
	fi
	chmod 0555 "$STAGE/service/$net_service"
	printf '%s\n' \
		"./service/$net_service type=file uid=0 gid=0 mode=0555" \
		>>"$RAMROOT_EXTRA_MTREE"
	if [ -s "$DESTDIR/etc/system.conf.d/$net_service" ] &&
			[ ! -e "$STAGE/etc/system.conf.d/$net_service" ]; then
		cp -f -- "$DESTDIR/etc/system.conf.d/$net_service" \
			"$STAGE/etc/system.conf.d/$net_service"
	fi
	if [ -s "$STAGE/etc/system.conf.d/$net_service" ]; then
		chmod 0444 "$STAGE/etc/system.conf.d/$net_service"
		printf '%s\n' \
			"./etc/system.conf.d/$net_service type=file uid=0 gid=0 mode=0444" \
			>>"$RAMROOT_EXTRA_MTREE"
	fi
done
echo "Staged inet + lwip + ethernet drivers (virtio_net, e1000, rtl8169, rtl8139)"
python3 - "$MINIX_SRC" "$STAGE/etc/girotron-net-pci" <<'PY'
import re
import sys
from pathlib import Path

source = Path(sys.argv[1])
lines = []
for driver in ("e1000", "virtio_net", "rtl8169", "rtl8139"):
    conf = source / "minix/drivers/net" / driver / (driver + ".conf")
    for vendor, device in re.findall(
            r"pci\s+device\s+([0-9a-fA-F]{4}):([0-9a-fA-F]{4})\s*;",
            conf.read_text()):
        lines.append(f"{vendor.lower()}:{device.lower()} {driver}\n")
Path(sys.argv[2]).write_text("".join(lines))
PY
chmod 0444 "$STAGE/etc/girotron-net-pci"
printf '%s\n' './etc/girotron-net-pci type=file uid=0 gid=0 mode=0444' \
	>>"$RAMROOT_EXTRA_MTREE"

# --- Arranque da rede DEPOIS do desktop ------------------------------------
# O rc nao pode subir a rede: em arranque o RS esta saturado pelos workers do
# USB/HDC e o `service up` do driver fica preso (provado no ui11). O script
# abaixo e corrido pelo desktop (net_bootstrap) no primeiro frame, quando o
# sistema ja esta calmo.
NETINIT_SRC=$SCRIPT_DIR/minix/releasetools/girotron-netinit.sh
if [ ! -f "$NETINIT_SRC" ]; then
	echo "net init script not found: $NETINIT_SRC" >&2
	exit 1
fi
mkdir -p "$STAGE/etc"
cp -f -- "$NETINIT_SRC" "$STAGE/etc/girotron-netinit"
chmod 0555 "$STAGE/etc/girotron-netinit"
printf '%s\n' \
	'./etc/girotron-netinit type=file uid=0 gid=0 mode=0555' \
	>>"$RAMROOT_EXTRA_MTREE"
echo "Staged /etc/girotron-netinit (rede arrancada pelo desktop)"
python3 - "$STAGE/usr/etc/rc" <<'PY'
import stat
import sys
from pathlib import Path

path = Path(sys.argv[1])
contents = path.read_text()
# The base /etc/rc delegates service startup to /usr/etc/rc.
for service in ("inet", "lwip"):
    anchor = "\tup " + service + " -script /etc/rs.inet -dev /dev/ip"
    if contents.count(anchor) != 1:
        raise SystemExit("Cannot safely defer automatic " + service)
    contents = contents.replace(anchor, "\t: # GiroTron manual " + service)
mode = stat.S_IMODE(path.stat().st_mode)
if path.is_symlink():
    path.unlink()
path.write_text(contents)
path.chmod(mode)
PY
if [ -L "$STAGE/etc/rc.net" ]; then
	rm "$STAGE/etc/rc.net"
fi
printf '%s\n' '# GiroTron: network daemons start only on manual activation.' \
	>"$STAGE/etc/rc.net"
chmod 0444 "$STAGE/etc/rc.net"
printf '%s\n' './etc/rc.net type=file uid=0 gid=0 mode=0444' \
	>>"$RAMROOT_EXTRA_MTREE"
cp -- "$SCRIPT_DIR/minix/releasetools/girotron-devmand-run.sh" \
	"$STAGE/etc/girotron-devmand-run"
chmod 0555 "$STAGE/etc/girotron-devmand-run"
printf '%s\n' './etc/girotron-devmand-run type=file uid=0 gid=0 mode=0555' \
	>>"$RAMROOT_EXTRA_MTREE"

# Interruptor da rede em PRODUCAO. O net_bootstrap do desktop so arranca a rede
# (driver -> inet/lwIP -> DHCP -> ai_netd e o `ping` do Eolita) quando este
# ficheiro existe. Sem ele a sonda diz "REDE DESLIGADA" e o modal de drivers
# mostra "INTERNET: desligada (falta /etc/girotron-net-enable)". Testado em
# hardware (ui26/ui27): o arranque NAO reinicia a maquina com o netinit a
# correr depois do primeiro frame -- o "CPU reset" do ui8/ui9/ui13 era do
# reinicio do inet DURANTE o arranque, nao deste caminho pos-desktop.
: >"$STAGE/etc/girotron-net-enable"
chmod 0444 "$STAGE/etc/girotron-net-enable"
printf '%s\n' \
	'./etc/girotron-net-enable type=file uid=0 gid=0 mode=0444' \
	>>"$RAMROOT_EXTRA_MTREE"
echo "Staged /etc/girotron-net-enable (rede ativa + ping no Eolita)"

# --- /etc/hosts -------------------------------------------------------------
# O `ping <nome>` do Eolita resolve por /etc/hosts: o MINIX nao traz um resolver
# por DNS no libc e a imagem nao tinha este ficheiro, por isso um NOME nunca
# resolvia (so IPs). O localhost fica sempre; as maquinas da rede entram como
# exemplo comentado, para o operador nao ter de inventar o formato.
if [ ! -f "$STAGE/etc/hosts" ]; then
	printf '%s\n' \
		'127.0.0.1       localhost' \
		'# GiroTron: uma linha por maquina, "<ip> <nome>". Exemplos:' \
		'# 192.168.1.1   router' \
		'# 10.0.2.2      gateway-qemu' \
		>"$STAGE/etc/hosts"
	chmod 0444 "$STAGE/etc/hosts"
	printf '%s\n' './etc/hosts type=file uid=0 gid=0 mode=0444' \
		>>"$RAMROOT_EXTRA_MTREE"
	echo "Staged /etc/hosts (ping por nome no Eolita)"
else
	echo "/etc/hosts ja vinha da base: mantido"
fi

	echo "Building the BIOS boot monitor with the larger read-ahead buffer"
cp -- "$SCRIPT_DIR/sys/arch/i386/stand/boot/boot2.c" \
	"$MINIX_SRC/sys/arch/i386/stand/boot/boot2.c"
for boot_source in vbe.c pcio.c; do
	cp -- "$SCRIPT_DIR/sys/arch/i386/stand/lib/$boot_source" \
		"$MINIX_SRC/sys/arch/i386/stand/lib/$boot_source"
done
(
	cd "$MINIX_SRC/sys/arch/i386/stand/boot/biosboot"
	CPPFLAGS="-DGIROTRON_KEY_SIM_MODE=${GIROTRON_KEY_SIM_MODE:-1}" \
		"$NBMAKE_I386" -B boot_monitor
)
BOOT_MONITOR_OBJDIR=$(
	cd "$MINIX_SRC/sys/arch/i386/stand/boot/biosboot"
	"$NBMAKE_I386" -V .OBJDIR
)
BOOT_MONITOR=$BOOT_MONITOR_OBJDIR/boot_monitor
if [ ! -s "$BOOT_MONITOR" ]; then
	echo "BIOS boot monitor build did not produce $BOOT_MONITOR" >&2
	exit 1
fi
STAGED_BOOT_MONITOR=$STAGE/usr/mdec/boot_monitor
rm -f -- "$STAGED_BOOT_MONITOR"
cp -- "$BOOT_MONITOR" "$STAGED_BOOT_MONITOR"

build_image()
{
	image=$1
	image_dir=$2
	(
		cd "$MINIX_SRC"
		ARCH=i386 \
		OBJ="$MINIX_OBJ" \
		CROSS_TOOLS="$TOOLDIR/bin" \
		CPPFLAGS="-DGIROTRON_KEY_SIM_MODE=${GIROTRON_KEY_SIM_MODE:-1}" \
		DESTDIR="$STAGE" \
		RELEASETOOLSDIR="$GIROTRON_RELEASETOOLSDIR" \
		CREATE_IMAGE_ONLY=1 \
		RC="$GIROTRON_RC_FILE" \
		RAMROOT=1 \
		RAMROOT_SIZE="$RAMROOT_SIZE" \
		RAMROOT_MFS="$ROOT_MFS" \
		RAMROOT_METALOG_DIR="$BASE_DESTDIR" \
		RAMROOT_EXTRA_MTREE="$RAMROOT_EXTRA_MTREE" \
		IMG="$image" \
		IMG_DIR="$image_dir" \
		bash "$MINIX_SRC/releasetools/x86_hdimage.sh" -i
	)
}

echo "Creating the unified MFS root for the memory service"
build_image "$TEMP_DIR/seed.iso" "$TEMP_DIR/seed-image"
ROOT_BYTES=$(stat -c %s "$ROOT_MFS")
EXPECTED_BYTES=$((RAMROOT_SIZE * 1024 * 1024))
if [ "$ROOT_BYTES" -lt "$EXPECTED_BYTES" ]; then
	echo "MFS root is smaller than the configured capacity: $ROOT_BYTES bytes" >&2
	exit 1
fi
echo "Embedded root image: $ROOT_BYTES bytes"

# Via A do arranque: GIROTRON_IMGRD_COMPRESSED=0 embebe o root.mfs tal e qual
# no servico memory, sem zlib. O arranque perde a fase `imgrd inflate` (os
# ~84 MB descomprimidos no HP, entre o mod06_memory e o primeiro frame do
# desktop -- a "tela escura" depois do loader por o modo VBE) e ganha ~84 MB
# de RAM ocupada. Sem valor definido mantem o comportamento antigo (zlib).
GIROTRON_IMGRD_COMPRESSED=${GIROTRON_IMGRD_COMPRESSED:-1}

if [ "$GIROTRON_IMGRD_COMPRESSED" = "1" ]; then
	echo "Compressing the embedded root image for faster BIOS USB reads"
	python3 - "$ROOT_MFS" "$ROOT_MFS_COMPRESSED" <<'PY'
import os
import struct
import sys
import zlib

source, target = sys.argv[1:]
size = os.path.getsize(source)
if size > 0xffffffff:
    raise SystemExit("Compressed RAM root exceeds the 32-bit image-size header")

compressor = zlib.compressobj(level=1)
with open(source, "rb") as input_file, open(target, "wb") as output_file:
    output_file.write(struct.pack("<I", size))
    while True:
        chunk = input_file.read(1024 * 1024)
        if not chunk:
            break
        output_file.write(compressor.compress(chunk))
    output_file.write(compressor.flush())

print("Compressed root image: %s bytes" % os.path.getsize(target))
PY
	IMGRD_IMAGE_FILE=$ROOT_MFS_COMPRESSED
	IMGRD_MAKE_FLAGS=IMGRD_COMPRESSED=yes
else
	echo "Embedding the uncompressed root image (no zlib inflate at boot)"
	IMGRD_IMAGE_FILE=$ROOT_MFS
	IMGRD_MAKE_FLAGS=
fi

echo "Building memory service with the unified root image"
(
	cd "$MINIX_SRC/minix/drivers/storage/memory"
	if [ "${GIROTRON_IMGRD_DIAGNOSTICS:-0}" = "1" ] ||
			[ "$GIROTRON_IMGRD_COMPRESSED" != "1" ]; then
		"$CUSTOM_NBMAKE" -B IMGRD_IMAGE="$IMGRD_IMAGE_FILE" \
			$IMGRD_MAKE_FLAGS all
	else
		"$CUSTOM_NBMAKE" IMGRD_IMAGE="$IMGRD_IMAGE_FILE" \
			$IMGRD_MAKE_FLAGS all
	fi
)
MEMORY_BINARY=$RAM_OBJDIR/memory
if [ ! -s "$MEMORY_BINARY" ]; then
	echo "Memory service build did not produce $MEMORY_BINARY" >&2
	exit 1
fi
if [ "${GIROTRON_IMGRD_DIAGNOSTICS:-0}" = "1" ] &&
   ! grep -aFq 'GIROTRON_IMGRD: vector safecopy error=' "$MEMORY_BINARY"; then
	echo "Diagnostic blockdriver strings are missing from the memory service" >&2
	exit 1
fi

MODULE=$STAGE/boot/minix/.temp/mod06_memory
rm -f -- "$MODULE"
cp -- "$MEMORY_BINARY" "$MODULE"
STRIP_TOOL=$TOOLDIR/bin/i586-elf32-minix-strip
if [ -x "$STRIP_TOOL" ]; then
	"$STRIP_TOOL" -s "$MODULE"
else
	echo "Cross strip tool not found: $STRIP_TOOL" >&2
	exit 1
fi

copy_module_override()
{
	binary=$1
	module_name=$2

	if [ -z "$binary" ]; then
		return
	fi
	if [ ! -s "$binary" ]; then
		echo "Boot module override not found: $binary" >&2
		exit 1
	fi
	module=$STAGE/boot/minix/.temp/$module_name
	rm -f -- "$module"
	cp -- "$binary" "$module"
	"$STRIP_TOOL" -s "$module"
	echo "Using rebuilt boot module: $module_name"
}

copy_module_override "${VFS_MODULE:-}" mod05_vfs
copy_module_override "${MFS_MODULE:-$MFS_BINARY}" mod08_mfs
copy_module_override "${KERNEL_BINARY:-}" kernel

if [ "${KEEP_BUILD:-0}" != "1" ]; then
	rm -f -- "$ROOT_MFS" "$ROOT_MFS_COMPRESSED"
fi
echo "Generating a temporary boot image and the final USB image"
build_image "$TEMP_DIR/final.iso" "$TEMP_DIR/final-image"
echo "Moving ISO root metadata before the large RAM-root module"
python3 - "$TEMP_DIR/final.iso" <<'PY'
import hashlib
import math
import os
import sys

image = sys.argv[1]
block_size = 2048
shift_blocks = 2
shift_bytes = shift_blocks * block_size

with open(image, "r+b", buffering=0) as iso:
    def read_at(lba, size):
        iso.seek(lba * block_size)
        data = bytearray(iso.read(size))
        if len(data) != size:
            raise SystemExit(f"Short ISO read at LBA {lba}")
        return data

    pvd = read_at(16, block_size)
    if pvd[0] != 1 or pvd[1:6] != b"CD001" or pvd[6] != 1:
        raise SystemExit("Invalid ISO primary volume descriptor")

    catalog_lba = int.from_bytes(read_at(17, block_size)[71:75], "little")
    catalog = read_at(catalog_lba, block_size)
    boot_lba = int.from_bytes(catalog[40:44], "little")
    boot_sectors = int.from_bytes(catalog[38:40], "little")
    root_lba = int.from_bytes(pvd[158:162], "little")
    root_size = int.from_bytes(pvd[166:170], "little")
    path_size = int.from_bytes(pvd[132:136], "little")
    volume_blocks = int.from_bytes(pvd[80:84], "little")
    root = read_at(root_lba, root_size)

    if int.from_bytes(pvd[84:88], "big") != volume_blocks:
        raise SystemExit("ISO volume-size fields disagree")
    if int.from_bytes(pvd[136:140], "big") != path_size:
        raise SystemExit("ISO path-table-size fields disagree")
    if boot_lba != 20 or boot_sectors != 4:
        raise SystemExit(f"Unexpected El Torito boot image at {boot_lba}")
    if root_size != block_size or path_size != block_size:
        raise SystemExit("Unexpected ISO root-directory or path-table size")
    if volume_blocks * block_size != os.fstat(iso.fileno()).st_size:
        raise SystemExit("Unexpected ISO data layout")

    new_root_lba = boot_lba + math.ceil(boot_sectors * 512 / block_size)
    if new_root_lba != 21 or any(read_at(new_root_lba, block_size)):
        raise SystemExit("LBA 21 is not free for the root directory")

    entries = {}
    position = 0
    while position < len(root):
        record_size = root[position]
        if record_size == 0:
            position = (position // block_size + 1) * block_size
            continue
        if record_size < 34 or position + record_size > len(root):
            raise SystemExit("Malformed ISO root-directory record")
        name_size = root[position + 32]
        name = bytes(root[position + 33:position + 33 + name_size])
        extent_l = int.from_bytes(root[position + 2:position + 6], "little")
        extent_m = int.from_bytes(root[position + 6:position + 10], "big")
        size_l = int.from_bytes(root[position + 10:position + 14], "little")
        size_m = int.from_bytes(root[position + 14:position + 18], "big")
        if extent_l != extent_m or size_l != size_m:
            raise SystemExit("ISO directory record fields disagree")
        if name not in (b"\0", b"\1"):
            entries[name] = (extent_l, size_l)
        position += record_size
    first_file_lba = min(extent for extent, _ in entries.values())
    if first_file_lba != 22:
        raise SystemExit(f"Unexpected first ISO file at LBA {first_file_lba}")
    if b"BOOT" not in entries or b"BOOT.CFG" not in entries:
        raise SystemExit("ISO boot files are missing from the root directory")

    little_lba = int.from_bytes(pvd[140:144], "little")
    big_lba = int.from_bytes(pvd[148:152], "big")
    if pvd[144:148] != b"\0" * 4 or pvd[152:156] != b"\0" * 4:
        raise SystemExit("Unexpected optional ISO path tables")
    path_tables = {
        "little": read_at(little_lba, block_size),
        "big": read_at(big_lba, block_size),
    }
    boot_extent, boot_size = entries[b"BOOT"]
    config_extent, config_size = entries[b"BOOT.CFG"]
    boot_file = read_at(boot_extent, boot_size)
    config_file = read_at(config_extent, config_size)

    def relocate_directory(data):
        position = 0
        while position < len(data):
            record_size = data[position]
            if record_size == 0:
                position = (position // block_size + 1) * block_size
                continue
            if record_size < 34 or position + record_size > len(data):
                raise SystemExit("Malformed ISO root-directory record")
            name_size = data[position + 32]
            name = bytes(data[position + 33:position + 33 + name_size])
            extent_l = int.from_bytes(data[position + 2:position + 6], "little")
            extent_m = int.from_bytes(data[position + 6:position + 10], "big")
            if extent_l != extent_m:
                raise SystemExit("ISO directory extent fields disagree")
            extent = new_root_lba if name in (b"\0", b"\1") else extent_l + shift_blocks
            data[position + 2:position + 6] = extent.to_bytes(4, "little")
            data[position + 6:position + 10] = extent.to_bytes(4, "big")
            position += record_size

    def relocate_path_table(data, byteorder):
        position = 0
        while position < len(data):
            name_size = data[position]
            if name_size == 0:
                break
            record_size = 8 + name_size + (name_size % 2)
            if position + record_size > len(data):
                raise SystemExit("Malformed ISO path-table record")
            name = bytes(data[position + 8:position + 8 + name_size])
            extent = int.from_bytes(data[position + 2:position + 6], byteorder)
            extent = new_root_lba if name == b"\0" else extent + shift_blocks
            data[position + 2:position + 6] = extent.to_bytes(4, byteorder)
            position += record_size
        if position == 0:
            raise SystemExit("Empty ISO path table")
        return position

    relocate_directory(root)
    little_size = relocate_path_table(path_tables["little"], "little")
    big_size = relocate_path_table(path_tables["big"], "big")
    if little_size != big_size:
        raise SystemExit("ISO path-table formats have different sizes")

    file_size = os.fstat(iso.fileno()).st_size
    data_start = first_file_lba * block_size
    os.ftruncate(iso.fileno(), file_size + shift_bytes)
    remaining = file_size - data_start
    chunk_size = 8 * 1024 * 1024
    while remaining:
        count = min(chunk_size, remaining)
        source = data_start + remaining - count
        iso.seek(source)
        chunk = iso.read(count)
        if len(chunk) != count:
            raise SystemExit("Short read while relocating ISO payload")
        iso.seek(source + shift_bytes)
        iso.write(chunk)
        remaining -= count

    pvd[80:84] = (volume_blocks + shift_blocks).to_bytes(4, "little")
    pvd[84:88] = (volume_blocks + shift_blocks).to_bytes(4, "big")
    pvd[132:136] = little_size.to_bytes(4, "little")
    pvd[136:140] = big_size.to_bytes(4, "big")
    pvd[140:144] = (new_root_lba + 1).to_bytes(4, "little")
    pvd[148:152] = (new_root_lba + 2).to_bytes(4, "big")
    pvd[158:162] = new_root_lba.to_bytes(4, "little")
    pvd[162:166] = new_root_lba.to_bytes(4, "big")

    iso.seek(new_root_lba * block_size)
    iso.write(root)
    iso.seek((new_root_lba + 1) * block_size)
    iso.write(path_tables["little"])
    iso.seek((new_root_lba + 2) * block_size)
    iso.write(path_tables["big"])
    iso.seek(16 * block_size)
    iso.write(pvd)

    iso.seek((boot_extent + shift_blocks) * block_size)
    if hashlib.sha256(iso.read(len(boot_file))).digest() != hashlib.sha256(boot_file).digest():
        raise SystemExit("BOOT contents changed during ISO relocation")
    iso.seek((config_extent + shift_blocks) * block_size)
    if hashlib.sha256(iso.read(len(config_file))).digest() != hashlib.sha256(config_file).digest():
        raise SystemExit("BOOT.CFG contents changed during ISO relocation")

print("ISO root directory: LBA 21; path tables: LBAs 22 and 23")
PY
if [ "$USB_IO_TEST_OUTPUT" = "iso" ]; then
	cp -- "$TEMP_DIR/final.iso" "$OUTPUT_IMG"
	echo "RAM-root USB phase-0 test ISO: $OUTPUT_IMG"
else
	GIROTRON_HDC_USB_PARTITION=1 \
	GIROTRON_BOOTLOG_USB_PARTITION="$GIROTRON_BOOTLOG_USB_PARTITION" \
	BOOTXX_CD9660=$DESTDIR/usr/mdec/bootxx_cd9660 \
	MINIX_SRC="$MINIX_SRC" \
	MINIX_OBJ="$MINIX_OBJ" \
	NBMAKE_I386="$NBMAKE_I386" \
	sh "$SCRIPT_DIR/Build-GiroTron-USB-Image.sh" \
		"$TEMP_DIR/final.iso" "$OUTPUT_IMG"

	echo "RAM-root desktop USB image: $OUTPUT_IMG"
	echo "USB image size: $(stat -c %s "$OUTPUT_IMG") bytes"
fi
sha256sum "$OUTPUT_IMG"
