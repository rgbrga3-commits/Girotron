#!/usr/bin/env python3
import argparse
import hashlib
import json
import math
import os
import re
import shutil
import struct
import sys
import tempfile
from pathlib import Path

BLOCK_SIZE = 2048
SECTOR_SIZE = 512
HDC_PARTITION_TYPE = 0xDA
HDC_PARTITION_SECTORS = 131072
HDC_PARTITION_ALIGNMENT = 2048
LOG_PARTITION_TYPE = 0xDB
LOG_PARTITION_SECTORS = 16384
LOG_PARTITION_ALIGNMENT = 2048
LOG_PARTITION_MAGIC = b"GTLGPRT1"
REFERENCE_PARTITION_SHORTFALL_SECTORS = 8
TARGET_NAME = b"MOD06_MEMORY"
BOOT_CONFIG_NAME = b"BOOT.CFG"
BUILD_ID_PREFIX = b"GIROTRON BUILD ID: "
BUILD_ID_PATTERN = re.compile(BUILD_ID_PREFIX + rb"([0-9]{8}-[0-9a-f]{8})")
OLD_HDC_MENU_LABEL = b"HDC cru em /dev/c0d0; USB desligado"
# Shorter than OLD_HDC_MENU_LABEL on purpose: the freed bytes pay for the
# girotron_usb_experimental option appended below, which is what makes the
# restored 15b base actually start the USB host (rc: "USB host desativado"
# otherwise). NEW must never be longer than OLD.
NEW_HDC_MENU_LABEL = b"HDC USB auto 0xDA"
OLD_HDC_DEVICE = b"girotron_hdc_raw_device=/dev/c0d0"
NEW_HDC_DEVICE = b"girotron_hdc_raw_device=auto-usb0"
USB_HOST_OPTION = b" girotron_usb_experimental=yes"
USB_HOST_ANCHOR = b"girotron_hdc_raw_device=auto-usb0"
USB_EXPERIMENTAL_OPTION = b"girotron_usb_experimental=yes"
USB_DEFAULT_ENTRY = b"default=2"

# One boot entry per host controller. usbd first tries the selected controller;
# when it is absent, it logs the mismatch and applies the safe auto policy so
# another available HCD (notably xHCI in QEMU) can still provide input. The
# entries repeat the product options and only add the selector, so the desktop
# and the raw HDC path stay identical.
CONTROLLER_MENU_TEMPLATE = (
    b":vesa 1024x768x32;multiboot /kernel rootdevname=imgrd console=console "
    b"girotron_hdc=yes girotron_hdc_raw_device=auto-usb0 "
    b"girotron_usb_experimental=yes girotron_usb_controller="
)
CONTROLLER_MENU_ENTRIES = (
    (b"menu=3 - USB forcado UHCI (HDC USB auto 0xDA)", b"uhci"),
    (b"menu=4 - USB forcado OHCI (HDC USB auto 0xDA)", b"ohci"),
    (b"menu=5 - USB forcado EHCI (HDC USB auto 0xDA)", b"ehci"),
    (b"menu=6 - USB forcado xHCI (HDC USB auto 0xDA)", b"xhci"),
)
# The reference boot config pads itself with these comment lines; they are the
# room the per-controller entries are paid from.
MENU_FILLER = b"# This space intentionally left blank - leave to appease bootloader!\n"


def add_controller_menu_entries(boot_config):
    """Add one boot entry per USB host controller, inside the ISO block."""
    missing = [
        label + CONTROLLER_MENU_TEMPLATE + name + b"\n"
        for label, name in CONTROLLER_MENU_ENTRIES
        if label not in boot_config
    ]
    if not missing:
        return boot_config
    anchor = boot_config.find(USB_HOST_ANCHOR)
    if anchor < 0:
        raise ValueError("USB-backed HDC entry is missing from the boot config")
    insert_at = boot_config.find(b"\n", anchor)
    if insert_at < 0:
        raise ValueError("USB-backed HDC menu entry is unterminated")
    insert_at += 1
    addition = b"".join(missing)
    while (len(boot_config) + len(addition) > BLOCK_SIZE and
           MENU_FILLER in boot_config):
        boot_config = boot_config.replace(MENU_FILLER, b"", 1)
    if len(boot_config) + len(addition) > BLOCK_SIZE:
        raise ValueError(
            "per-controller boot entries do not fit the boot config block")
    return boot_config[:insert_at] + addition + boot_config[insert_at:]


def read_at(stream, offset, length):
    stream.seek(offset)
    data = stream.read(length)
    if len(data) != length:
        raise ValueError(f"short read at byte offset {offset}")
    return data


def find_build_id(stream):
    chunk_size = 1024 * 1024
    overlap = len(BUILD_ID_PREFIX) + 17 - 1
    carry = b""
    offset = 0
    matches = {}

    stream.seek(0)
    while True:
        chunk = stream.read(chunk_size)
        if not chunk:
            break
        data = carry + chunk
        base_offset = offset - len(carry)
        for match in BUILD_ID_PATTERN.finditer(data):
            matches[base_offset + match.start()] = match.group(1)
        offset += len(chunk)
        carry = data[-overlap:]

    if len(matches) > 1:
        raise ValueError("image contains multiple GiroTron build IDs")
    if not matches:
        return None
    return next(iter(matches.items()))


def parse_record(data, offset):
    record_length = data[offset]
    if record_length == 0:
        return None
    if record_length < 34 or offset + record_length > len(data):
        raise ValueError("malformed ISO directory record")
    record = data[offset:offset + record_length]
    name_length = record[32]
    name_end = 33 + name_length
    if name_end > record_length:
        raise ValueError("ISO directory name exceeds its record")
    extent_little = int.from_bytes(record[2:6], "little")
    extent_big = int.from_bytes(record[6:10], "big")
    size_little = int.from_bytes(record[10:14], "little")
    size_big = int.from_bytes(record[14:18], "big")
    if extent_little != extent_big or size_little != size_big:
        raise ValueError("ISO directory extent or size fields disagree")
    return {
        "length": record_length,
        "extent": extent_little,
        "size": size_little,
        "flags": record[25],
        "name": record[33:name_end],
    }


def read_volume(stream):
    pvd = read_at(stream, 16 * BLOCK_SIZE, BLOCK_SIZE)
    if pvd[0] != 1 or pvd[1:6] != b"CD001" or pvd[6] != 1:
        raise ValueError("invalid ISO primary volume descriptor")
    blocks_little = int.from_bytes(pvd[80:84], "little")
    blocks_big = int.from_bytes(pvd[84:88], "big")
    block_size_little = int.from_bytes(pvd[128:130], "little")
    block_size_big = int.from_bytes(pvd[130:132], "big")
    if blocks_little != blocks_big or block_size_little != block_size_big:
        raise ValueError("ISO volume fields disagree")
    if block_size_little != BLOCK_SIZE or blocks_little < 17:
        raise ValueError("unsupported ISO block size or volume length")
    record = parse_record(pvd, 156)
    if record is None or not record["flags"] & 0x02:
        raise ValueError("ISO root directory record is invalid")
    volume_bytes = blocks_little * BLOCK_SIZE
    stream.seek(0, os.SEEK_END)
    if volume_bytes > stream.tell():
        raise ValueError("ISO volume extends past the image")
    return {
        "pvd": pvd,
        "blocks": blocks_little,
        "bytes": volume_bytes,
        "root": (record["extent"], record["size"]),
    }


def normalize_name(name):
    return name.split(b";", 1)[0].upper()


def set_partition_entry(mbr, index, partition_type, start_lba, sectors):
    offset = 446 + index * 16
    entry = bytearray(16)
    entry[1:4] = b"\xfe\xff\xff"
    entry[4] = partition_type
    entry[5:8] = b"\xfe\xff\xff"
    struct.pack_into("<II", entry, 8, start_lba, sectors)
    mbr[offset:offset + 16] = entry


def locate_module(stream, volume, target_name=TARGET_NAME):
    pending = [volume["root"]]
    visited = set()
    matches = []

    while pending:
        extent, size = pending.pop()
        if (extent, size) in visited:
            continue
        visited.add((extent, size))
        if extent * BLOCK_SIZE + size > volume["bytes"]:
            raise ValueError("ISO directory extends outside the volume")
        directory = read_at(stream, extent * BLOCK_SIZE, size)
        position = 0
        while position < len(directory):
            record = parse_record(directory, position)
            if record is None:
                position = (
                    (position // BLOCK_SIZE) + 1
                ) * BLOCK_SIZE
                continue
            name = record["name"]
            if name not in (b"\0", b"\1"):
                if record["flags"] & 0x02:
                    pending.append((record["extent"], record["size"]))
                elif normalize_name(name) == target_name:
                    if record["flags"] & 0x80:
                        raise ValueError(
                            f"multi-extent {target_name.decode()} files are unsupported")
                    matches.append({
                        "directory_extent": extent,
                        "directory_size": size,
                        "record_offset": position,
                        "extent": record["extent"],
                        "size": record["size"],
                        "name": target_name,
                    })
            position += record["length"]

    if len(matches) != 1:
        raise ValueError(
            f"expected one {target_name.decode()} file, found {len(matches)}")
    return matches[0]


def list_boot_modules(stream, volume):
    pending = [volume["root"]]
    visited = set()
    modules = {}

    while pending:
        extent, size = pending.pop()
        if (extent, size) in visited:
            continue
        visited.add((extent, size))
        directory = read_at(stream, extent * BLOCK_SIZE, size)
        position = 0
        while position < len(directory):
            record = parse_record(directory, position)
            if record is None:
                position = (position // BLOCK_SIZE + 1) * BLOCK_SIZE
                continue
            name = record["name"]
            if name not in (b"\0", b"\1"):
                if record["flags"] & 0x02:
                    pending.append((record["extent"], record["size"]))
                else:
                    module_name = normalize_name(name)
                    if (module_name == b"KERNEL" or module_name == b"BOOT" or
                            module_name.startswith(b"MOD")):
                        if module_name in modules:
                            raise ValueError(
                                f"duplicate boot module {module_name.decode()}")
                        modules[module_name] = {
                            "extent": record["extent"],
                            "size": record["size"],
                        }
            position += record["length"]
    return modules


def module_manifest(image, stage, features, integrated_sources):
    with image.open("rb") as stream:
        volume = read_volume(stream)
        modules = list_boot_modules(stream, volume)
        for module in modules.values():
            contents = read_at(
                stream, module["extent"] * BLOCK_SIZE, module["size"])
            module["sha256"] = hashlib.sha256(contents).hexdigest()
        boot_config = locate_boot_config(stream, volume)
        boot_config_contents = read_at(
            stream, boot_config["extent"] * BLOCK_SIZE, boot_config["size"])

    image_digest = hashlib.sha256()
    with image.open("rb") as stream:
        for chunk in iter(lambda: stream.read(8 * 1024 * 1024), b""):
            image_digest.update(chunk)
    return {
        "schema_version": 1,
        "stage": stage,
        "features": features,
        "image": str(image.resolve()),
        "image_sha256": image_digest.hexdigest(),
        "boot_config": {
            "size": len(boot_config_contents),
            "sha256": hashlib.sha256(boot_config_contents).hexdigest(),
        },
        "integrated_sources": {
            name.decode("ascii"): {
                "path": str(path.resolve()),
                "sha256": hashlib.sha256(path.read_bytes()).hexdigest(),
            }
            for name, path in integrated_sources.items()
        },
        "modules": {
            name.decode("ascii"): module
            for name, module in sorted(modules.items())
        },
    }


def boot_config_manifest(image):
    with image.open("rb") as stream:
        volume = read_volume(stream)
        boot_config = locate_boot_config(stream, volume)
        contents = read_at(
            stream, boot_config["extent"] * BLOCK_SIZE, boot_config["size"])
    return {
        "size": len(contents),
        "sha256": hashlib.sha256(contents).hexdigest(),
    }


def locate_boot_config(stream, volume):
    extent, size = volume["root"]
    directory = read_at(stream, extent * BLOCK_SIZE, size)
    position = 0
    matches = []

    while position < len(directory):
        record = parse_record(directory, position)
        if record is None:
            position = (position // BLOCK_SIZE + 1) * BLOCK_SIZE
            continue
        if normalize_name(record["name"]) == BOOT_CONFIG_NAME:
            if record["flags"] & (0x02 | 0x80):
                raise ValueError("boot config must be one regular ISO file")
            matches.append({
                "directory_extent": extent,
                "directory_size": size,
                "record_offset": position,
                "record_length": record["length"],
                "extent": record["extent"],
                "size": record["size"],
            })
        position += record["length"]

    if len(matches) != 1:
        raise ValueError(
            f"expected one {BOOT_CONFIG_NAME.decode()} file, found {len(matches)}"
        )
    return matches[0]


def next_extent_after_module(stream, volume, module):
    pending = [volume["root"]]
    visited = set()
    next_extent = volume["blocks"]

    while pending:
        extent, size = pending.pop()
        if (extent, size) in visited:
            continue
        visited.add((extent, size))
        directory = read_at(stream, extent * BLOCK_SIZE, size)
        position = 0
        while position < len(directory):
            record = parse_record(directory, position)
            if record is None:
                position = (
                    (position // BLOCK_SIZE) + 1
                ) * BLOCK_SIZE
                continue
            name = record["name"]
            if name not in (b"\0", b"\1"):
                if record["flags"] & 0x02:
                    pending.append((record["extent"], record["size"]))
                elif record["extent"] != module["extent"] and \
                        record["extent"] > module["extent"]:
                    next_extent = min(next_extent, record["extent"])
            position += record["length"]
    return next_extent


def replace_iso_file(disk, volume_blocks, module, next_extent, payload):
    if not payload:
        raise ValueError(f"{module['name'].decode()} file must be nonempty")

    in_place_capacity = (next_extent - module["extent"]) * BLOCK_SIZE
    if len(payload) <= in_place_capacity:
        new_extent = module["extent"]
    else:
        new_extent = volume_blocks
        volume_blocks += (len(payload) + BLOCK_SIZE - 1) // BLOCK_SIZE

    padded_size = (len(payload) + BLOCK_SIZE - 1) // BLOCK_SIZE * BLOCK_SIZE
    disk.seek(new_extent * BLOCK_SIZE)
    disk.write(payload)
    if padded_size > len(payload):
        disk.write(b"\0" * (padded_size - len(payload)))

    old_capacity = (module["size"] + BLOCK_SIZE - 1) // BLOCK_SIZE * BLOCK_SIZE
    if new_extent == module["extent"] and padded_size < old_capacity:
        disk.write(b"\0" * (old_capacity - padded_size))

    directory_offset = (
        module["directory_extent"] * BLOCK_SIZE + module["record_offset"])
    record_length = read_at(disk, directory_offset, 1)[0]
    if record_length < 34:
        raise ValueError(f"{module['name'].decode()} directory entry is malformed")
    record = bytearray(read_at(disk, directory_offset, record_length))
    if normalize_name(record[33:33 + record[32]]) != module["name"]:
        raise ValueError(f"{module['name'].decode()} directory entry changed")
    record[2:6] = new_extent.to_bytes(4, "little")
    record[6:10] = new_extent.to_bytes(4, "big")
    record[10:14] = len(payload).to_bytes(4, "little")
    record[14:18] = len(payload).to_bytes(4, "big")
    disk.seek(directory_offset)
    disk.write(record)
    return volume_blocks, new_extent


def copy_ramroot(reference, rebuilt, output, preserve_boot_config=False,
                 preserve_ramroot=False, replace_kernel=False,
                 replace_vm=False, replace_pm=False,
                 replace_boot_monitor=False, boot_config_source=None,
                 module_files=None):
    module_files = module_files or {}
    if preserve_ramroot and TARGET_NAME in module_files:
        raise ValueError(
            "--preserve-ramroot cannot be combined with a MOD06_MEMORY override")
    if module_files and not preserve_boot_config:
        raise ValueError(
            "direct module overrides require exact BOOT.CFG preservation")
    replace_kernel = replace_kernel or b"KERNEL" in module_files
    replace_vm = replace_vm or b"MOD09_VM" in module_files
    replace_pm = replace_pm or b"MOD03_PM" in module_files
    replace_rs = b"MOD02_RS" in module_files
    replace_boot_monitor = replace_boot_monitor or b"BOOT" in module_files
    if reference.resolve() == output.resolve() or rebuilt.resolve() == output.resolve():
        raise ValueError("output must differ from both input images")
    if output.exists():
        raise ValueError(f"refusing to overwrite existing output: {output}")

    with reference.open("rb") as reference_stream:
        reference_volume = read_volume(reference_stream)
        reference_module = locate_module(reference_stream, reference_volume)
        reference_next_extent = next_extent_after_module(
            reference_stream, reference_volume, reference_module
        )
        if replace_boot_monitor:
            reference_boot_monitor = locate_module(
                reference_stream, reference_volume, b"BOOT"
            )
            reference_boot_monitor_next_extent = next_extent_after_module(
                reference_stream, reference_volume, reference_boot_monitor
            )
        if replace_kernel:
            reference_kernel = locate_module(
                reference_stream, reference_volume, b"KERNEL"
            )
            reference_kernel_next_extent = next_extent_after_module(
                reference_stream, reference_volume, reference_kernel
            )
        if replace_vm:
            reference_vm = locate_module(
                reference_stream, reference_volume, b"MOD09_VM"
            )
            reference_vm_next_extent = next_extent_after_module(
                reference_stream, reference_volume, reference_vm
            )
        if replace_pm:
            reference_pm = locate_module(
                reference_stream, reference_volume, b"MOD03_PM"
            )
            reference_pm_next_extent = next_extent_after_module(
                reference_stream, reference_volume, reference_pm
            )
        if replace_rs:
            reference_rs = locate_module(
                reference_stream, reference_volume, b"MOD02_RS"
            )
            reference_rs_next_extent = next_extent_after_module(
                reference_stream, reference_volume, reference_rs
            )
        reference_extra_modules = {}
        reference_extra_next_extents = {}
        for module_name in module_files:
            if not isinstance(module_name, bytes):
                raise ValueError("module override names must be bytes")
            normalized_name = normalize_name(module_name)
            if normalized_name != module_name or not (
                    module_name == b"KERNEL" or module_name == b"BOOT" or
                    module_name.startswith(b"MOD")):
                raise ValueError(
                    f"invalid boot module override name: {module_name!r}")
            if module_name in (
                    TARGET_NAME, b"KERNEL", b"BOOT", b"MOD09_VM",
                    b"MOD03_PM", b"MOD02_RS"):
                continue
            reference_extra_modules[module_name] = locate_module(
                reference_stream, reference_volume, module_name)
            reference_extra_next_extents[module_name] = \
                next_extent_after_module(
                    reference_stream, reference_volume,
                    reference_extra_modules[module_name])
        reference_boot_config = locate_boot_config(
            reference_stream, reference_volume
        )
        reference_build_id = find_build_id(reference_stream)
        reference_mbr = read_at(reference_stream, 0, SECTOR_SIZE)
        reference_boot_config_data = read_at(
            reference_stream,
            reference_boot_config["extent"] * BLOCK_SIZE,
            reference_boot_config["size"],
        )
    expected_boot_config_data = reference_boot_config_data
    if boot_config_source is not None:
        if not preserve_boot_config:
            raise ValueError(
                "a boot config source requires --preserve-boot-config")
        with boot_config_source.open("rb") as config_stream:
            config_volume = read_volume(config_stream)
            source_boot_config = locate_boot_config(
                config_stream, config_volume
            )
            expected_boot_config_data = read_at(
                config_stream,
                source_boot_config["extent"] * BLOCK_SIZE,
                source_boot_config["size"],
            )
        if len(expected_boot_config_data) != reference_boot_config["size"]:
            raise ValueError(
                "source and reference BOOT.CFG sizes differ")
        if len(expected_boot_config_data) > BLOCK_SIZE:
            raise ValueError("source BOOT.CFG exceeds its reserved ISO block")
    with rebuilt.open("rb") as rebuilt_stream:
        rebuilt_volume = read_volume(rebuilt_stream)
        rebuilt_module = locate_module(rebuilt_stream, rebuilt_volume)
        if replace_kernel:
            rebuilt_kernel = locate_module(
                rebuilt_stream, rebuilt_volume, b"KERNEL"
            )
            new_kernel = read_at(
                rebuilt_stream,
                rebuilt_kernel["extent"] * BLOCK_SIZE,
                rebuilt_kernel["size"],
            )
        if replace_boot_monitor:
            rebuilt_boot_monitor = locate_module(
                rebuilt_stream, rebuilt_volume, b"BOOT"
            )
            new_boot_monitor = read_at(
                rebuilt_stream,
                rebuilt_boot_monitor["extent"] * BLOCK_SIZE,
                rebuilt_boot_monitor["size"],
            )
        if replace_vm:
            rebuilt_vm = locate_module(
                rebuilt_stream, rebuilt_volume, b"MOD09_VM"
            )
            new_vm = read_at(
                rebuilt_stream,
                rebuilt_vm["extent"] * BLOCK_SIZE,
                rebuilt_vm["size"],
            )
        if replace_pm:
            rebuilt_pm = locate_module(
                rebuilt_stream, rebuilt_volume, b"MOD03_PM"
            )
            new_pm = read_at(
                rebuilt_stream,
                rebuilt_pm["extent"] * BLOCK_SIZE,
                rebuilt_pm["size"],
            )
        rebuilt_boot_config = locate_boot_config(
            rebuilt_stream, rebuilt_volume
        )
        rebuilt_build_id = find_build_id(rebuilt_stream)
        if not preserve_ramroot:
            new_module = read_at(
                rebuilt_stream,
                rebuilt_module["extent"] * BLOCK_SIZE,
                rebuilt_module["size"],
            )

    new_extra_modules = {}
    for module_name, module_path in module_files.items():
        payload = module_path.read_bytes()
        if module_name == TARGET_NAME:
            new_module = payload
        elif module_name == b"KERNEL":
            new_kernel = payload
        elif module_name == b"BOOT":
            new_boot_monitor = payload
        elif module_name == b"MOD09_VM":
            new_vm = payload
        elif module_name == b"MOD03_PM":
            new_pm = payload
        elif module_name == b"MOD02_RS":
            new_rs = payload
        else:
            new_extra_modules[module_name] = payload

    if reference_boot_config["size"] > BLOCK_SIZE:
        raise ValueError("reference boot config exceeds its reserved ISO block")
    if not preserve_boot_config and (
            reference_build_id is None or rebuilt_build_id is None):
        raise ValueError("reference and rebuilt images must both contain a build ID")
    if reference_module["size"] == 0 or (
            not preserve_ramroot and not new_module):
        raise ValueError("RAM-root module must be nonempty")
    if replace_kernel and not new_kernel:
        raise ValueError("rebuilt kernel must be nonempty")
    if replace_boot_monitor and not new_boot_monitor:
        raise ValueError("rebuilt BIOS boot monitor must be nonempty")
    if replace_vm and not new_vm:
        raise ValueError("rebuilt VM boot module must be nonempty")
    if replace_pm and not new_pm:
        raise ValueError("rebuilt PM boot module must be nonempty")
    if replace_rs and not new_rs:
        raise ValueError("rebuilt RS boot module must be nonempty")
    for module_name, payload in new_extra_modules.items():
        if not payload:
            raise ValueError(f"{module_name.decode()} module must be nonempty")
    if reference_mbr[510:512] != b"\x55\xaa":
        raise ValueError("reference image has no valid MBR signature")

    partitions = []
    for index in range(4):
        offset = 446 + index * 16
        entry = reference_mbr[offset:offset + 16]
        part_type = entry[4]
        start, size = struct.unpack_from("<II", entry, 8)
        if part_type == 0:
            if start != 0 or size != 0:
                raise ValueError("empty reference MBR entry has nonzero geometry")
            continue
        if size == 0 or start + size > 0xFFFFFFFF:
            raise ValueError("reference MBR partition has invalid geometry")
        partitions.append((index, part_type, start, size))
    reference_iso_sectors = math.ceil(reference_volume["bytes"] / SECTOR_SIZE)
    iso_partitions = [
        partition for partition in partitions
        if partition[0] == 0 and partition[1] == 0x81 and partition[2] == 0
    ]
    if len(iso_partitions) != 1 or reference_iso_sectors - \
            iso_partitions[0][3] not in (
                0, REFERENCE_PARTITION_SHORTFALL_SECTORS):
        raise ValueError("reference MBR has unexpected MINIX ISO geometry")
    for index, part_type, _start, _size in partitions:
        expected_type = {1: HDC_PARTITION_TYPE, 2: LOG_PARTITION_TYPE}
        if index != 0 and expected_type.get(index) != part_type:
            raise ValueError("reference MBR has an unsupported partition layout")

    boot_config = bytearray(reference_boot_config_data)
    if not preserve_boot_config:
        usb_default_reference = (
            boot_config.count(USB_EXPERIMENTAL_OPTION) > 0 and
            boot_config.count(USB_DEFAULT_ENTRY) == 1
        )
        for old_value, new_value, description in (
            (OLD_HDC_MENU_LABEL, NEW_HDC_MENU_LABEL, "HDC menu label"),
            (OLD_HDC_DEVICE, NEW_HDC_DEVICE, "HDC USB device selector"),
        ):
            if len(new_value) > len(old_value):
                raise ValueError(f"{description} replacement would grow the "
                                 "boot config")
            occurrences = boot_config.count(old_value)
            if occurrences == 1:
                boot_config = bytearray(
                    boot_config.replace(old_value, new_value, 1))
                continue
            if occurrences == 0 and usb_default_reference:
                print(f"replace_girotron_ramroot: no {description} to rewrite; "
                      f"reference already boots "
                      f"{USB_EXPERIMENTAL_OPTION.decode()}")
                continue
            raise ValueError(
                f"expected one supported {description} in reference menu")

        # Enable USB for the boot entry that selects USB-backed HDC.
        if boot_config.count(USB_EXPERIMENTAL_OPTION) == 0:
            anchor = boot_config.count(USB_HOST_ANCHOR)
            if anchor != 1:
                raise ValueError(
                    "expected one USB-backed HDC entry in reference menu")
            line_end = boot_config.find(
                b"\n", boot_config.find(USB_HOST_ANCHOR))
            if line_end < 0:
                raise ValueError("USB-backed HDC menu entry is unterminated")
            boot_config = bytearray(
                boot_config[:line_end] + USB_HOST_OPTION +
                boot_config[line_end:])
            print("replace_girotron_ramroot: enabled "
                  f"{USB_HOST_OPTION.decode().strip()} on the default entry")

        boot_config = add_controller_menu_entries(boot_config)

        if len(boot_config) > BLOCK_SIZE:
            raise ValueError("boot config no longer fits its reserved ISO block")

        build_id_offset = reference_build_id[0] - \
            reference_boot_config["extent"] * BLOCK_SIZE + \
            len(BUILD_ID_PREFIX)
        rebuilt_build_id_offset = rebuilt_build_id[0] - \
            rebuilt_boot_config["extent"] * BLOCK_SIZE + \
            len(BUILD_ID_PREFIX)
        if (build_id_offset < 0 or
                build_id_offset + len(reference_build_id[1]) >
                len(boot_config) or
                boot_config[build_id_offset:
                    build_id_offset + len(reference_build_id[1])] !=
                reference_build_id[1]):
            raise ValueError("reference build ID is outside its boot config")
        with rebuilt.open("rb") as rebuilt_stream:
            rebuilt_boot_config_data = read_at(
                rebuilt_stream,
                rebuilt_boot_config["extent"] * BLOCK_SIZE,
                rebuilt_boot_config["size"],
            )
        if (rebuilt_build_id_offset < 0 or
                rebuilt_build_id_offset + len(rebuilt_build_id[1]) >
                len(rebuilt_boot_config_data) or
                rebuilt_boot_config_data[rebuilt_build_id_offset:
                    rebuilt_build_id_offset + len(rebuilt_build_id[1])] !=
                rebuilt_build_id[1]):
            raise ValueError("rebuilt build ID is outside its boot config")
        boot_config[build_id_offset:
            build_id_offset + len(reference_build_id[1])] = rebuilt_build_id[1]

    output.parent.mkdir(parents=True, exist_ok=True)
    fd, temporary_name = tempfile.mkstemp(
        prefix=output.name + ".", suffix=".tmp", dir=output.parent
    )
    os.close(fd)
    temporary = Path(temporary_name)
    try:
        shutil.copyfile(reference, temporary)
        with temporary.open("r+b", buffering=0) as disk:
            if preserve_ramroot:
                new_volume_blocks = reference_volume["blocks"]
                new_extent = reference_module["extent"]
                module_size = reference_module["size"]
                print("replace_girotron_ramroot: mod06_memory preserved")
            else:
                new_volume_blocks, new_extent = replace_iso_file(
                    disk, reference_volume["blocks"], reference_module,
                    reference_next_extent, new_module,
                )
                module_size = len(new_module)
            new_kernel_extent = None
            if replace_kernel:
                new_volume_blocks, new_kernel_extent = replace_iso_file(
                    disk, new_volume_blocks, reference_kernel,
                    reference_kernel_next_extent, new_kernel,
                )
            new_boot_monitor_extent = None
            if replace_boot_monitor:
                new_volume_blocks, new_boot_monitor_extent = replace_iso_file(
                    disk, new_volume_blocks, reference_boot_monitor,
                    reference_boot_monitor_next_extent, new_boot_monitor,
                )
            new_vm_extent = None
            if replace_vm:
                new_volume_blocks, new_vm_extent = replace_iso_file(
                    disk, new_volume_blocks, reference_vm,
                    reference_vm_next_extent, new_vm,
                )
            new_pm_extent = None
            if replace_pm:
                new_volume_blocks, new_pm_extent = replace_iso_file(
                    disk, new_volume_blocks, reference_pm,
                    reference_pm_next_extent, new_pm,
                )
            new_rs_extent = None
            if replace_rs:
                new_volume_blocks, new_rs_extent = replace_iso_file(
                    disk, new_volume_blocks, reference_rs,
                    reference_rs_next_extent, new_rs,
                )
            new_extra_module_extents = {}
            for module_name, payload in new_extra_modules.items():
                new_volume_blocks, new_extra_module_extents[module_name] = \
                    replace_iso_file(
                        disk, new_volume_blocks,
                        reference_extra_modules[module_name],
                        reference_extra_next_extents[module_name], payload,
                    )
            if not preserve_boot_config:
                if len(boot_config) != reference_boot_config["size"]:
                    # The boot config grew; its ISO record must advertise that.
                    config_directory_offset = (
                        reference_boot_config["directory_extent"] *
                        BLOCK_SIZE + reference_boot_config["record_offset"])
                    config_record = bytearray(read_at(
                        disk, config_directory_offset,
                        reference_boot_config["record_length"]))
                    config_record[10:14] = len(boot_config).to_bytes(4, "little")
                    config_record[14:18] = len(boot_config).to_bytes(4, "big")
                    disk.seek(config_directory_offset)
                    disk.write(config_record)
                    print(
                        "replace_girotron_ramroot: boot config record updated "
                        f"to {len(boot_config)} bytes")
                disk.seek(reference_boot_config["extent"] * BLOCK_SIZE)
                disk.write(boot_config)
            elif boot_config_source is not None:
                disk.seek(reference_boot_config["extent"] * BLOCK_SIZE)
                disk.write(expected_boot_config_data)

            pvd_offset = 16 * BLOCK_SIZE
            pvd = bytearray(read_at(disk, pvd_offset, BLOCK_SIZE))
            pvd[80:84] = new_volume_blocks.to_bytes(4, "little")
            pvd[84:88] = new_volume_blocks.to_bytes(4, "big")
            disk.seek(pvd_offset)
            disk.write(pvd)
            if new_kernel_extent is not None:
                print(
                    "replace_girotron_ramroot: kernel replaced at ISO LBA "
                    f"{new_kernel_extent} ({len(new_kernel)} bytes)")
            if new_boot_monitor_extent is not None:
                print(
                    "replace_girotron_ramroot: BIOS boot monitor replaced "
                    f"at ISO LBA {new_boot_monitor_extent} "
                    f"({len(new_boot_monitor)} bytes)")
            if new_vm_extent is not None:
                print(
                    "replace_girotron_ramroot: VM boot module replaced at "
                    f"ISO LBA {new_vm_extent} ({len(new_vm)} bytes)")
            if new_pm_extent is not None:
                print(
                    "replace_girotron_ramroot: PM boot module replaced at "
                    f"ISO LBA {new_pm_extent} ({len(new_pm)} bytes)")
            if new_rs_extent is not None:
                print(
                    "replace_girotron_ramroot: RS boot module replaced at "
                    f"ISO LBA {new_rs_extent} ({len(new_rs)} bytes)")
            for module_name, module_extent in new_extra_module_extents.items():
                print(
                    "replace_girotron_ramroot: module "
                    f"{module_name.decode()} replaced at ISO LBA "
                    f"{module_extent} "
                    f"({len(new_extra_modules[module_name])} bytes)")

            new_iso_sectors = new_volume_blocks * (BLOCK_SIZE // SECTOR_SIZE)
            hdc_start = (
                (new_iso_sectors + HDC_PARTITION_ALIGNMENT - 1)
                // HDC_PARTITION_ALIGNMENT
            ) * HDC_PARTITION_ALIGNMENT
            hdc_end = hdc_start + HDC_PARTITION_SECTORS
            log_start = (
                (hdc_end + LOG_PARTITION_ALIGNMENT - 1)
                // LOG_PARTITION_ALIGNMENT
            ) * LOG_PARTITION_ALIGNMENT
            log_end = log_start + LOG_PARTITION_SECTORS
            if log_end > 0xFFFFFFFF:
                raise ValueError("boot-log partition exceeds MBR LBA limits")

            mbr = bytearray(reference_mbr)
            boot_entry = 446
            struct.pack_into("<I", mbr, boot_entry + 12, new_iso_sectors)
            set_partition_entry(
                mbr, 1, HDC_PARTITION_TYPE, hdc_start,
                HDC_PARTITION_SECTORS
            )
            set_partition_entry(
                mbr, 2, LOG_PARTITION_TYPE, log_start,
                LOG_PARTITION_SECTORS
            )
            disk.seek(0)
            disk.write(mbr)

            disk.truncate(log_end * SECTOR_SIZE)
            marker = bytearray(SECTOR_SIZE)
            marker[:8] = LOG_PARTITION_MAGIC
            struct.pack_into("<II", marker, 8, 1, LOG_PARTITION_SECTORS)
            disk.seek(log_start * SECTOR_SIZE)
            disk.write(marker)

            if preserve_boot_config:
                preserved_boot_config = locate_boot_config(
                    disk, read_volume(disk)
                )
                preserved_config_data = read_at(
                    disk,
                    preserved_boot_config["extent"] * BLOCK_SIZE,
                    preserved_boot_config["size"],
                )
                if preserved_config_data != expected_boot_config_data:
                    raise ValueError(
                        "BOOT.CFG differs from the selected preserved source")
                if preserved_boot_config != reference_boot_config:
                    raise ValueError(
                        "BOOT.CFG ISO directory record changed in preserve-boot mode")
                print(
                    "replace_girotron_ramroot: BOOT.CFG preserved; "
                    "partition geometry updated")

            disk.flush()
            os.fsync(disk.fileno())
        os.replace(temporary, output)
    finally:
        if temporary.exists():
            temporary.unlink()

    return new_extent, module_size, hdc_start, log_start, log_end


def main():
    def parse_module_file(value):
        if "=" not in value:
            raise argparse.ArgumentTypeError(
                "module override must be NAME=PATH")
        name, path = value.split("=", 1)
        if not name or not path:
            raise argparse.ArgumentTypeError(
                "module override must be NAME=PATH")
        return name.upper().encode("ascii"), Path(path)

    parser = argparse.ArgumentParser(
        description="Replace mod06_memory in a 15b image."
    )
    parser.add_argument(
        "--preserve-boot-config", action="store_true",
        help="preserve BOOT.CFG exactly while updating ISO/partition geometry",
    )
    parser.add_argument(
        "--preserve-ramroot", action="store_true",
        help="preserve mod06_memory from the reference image",
    )
    parser.add_argument(
        "--replace-kernel", action="store_true",
        help="replace /kernel with the rebuilt image's kernel",
    )
    parser.add_argument(
        "--replace-boot-monitor", action="store_true",
        help="replace the BIOS boot monitor (BOOT) from the rebuilt image",
    )
    parser.add_argument(
        "--boot-config-source", type=Path,
        help="copy BOOT.CFG bytes from this image while preserving its ISO record",
    )
    parser.add_argument(
        "--replace-vm", action="store_true",
        help="replace mod09_vm with the rebuilt image's VM server",
    )
    parser.add_argument(
        "--replace-pm", action="store_true",
        help="replace mod03_pm with the rebuilt image's PM server",
    )
    parser.add_argument(
        "--module-file", action="append", type=parse_module_file, default=[],
        metavar="NAME=PATH",
        help="replace a boot module with a binary file (repeatable)",
    )
    parser.add_argument(
        "--source-file", action="append", type=parse_module_file, default=[],
        metavar="NAME=PATH",
        help="record a build source and its SHA-256 in the output manifest",
    )
    parser.add_argument("--stage", default="unspecified")
    parser.add_argument("--feature", action="append", default=[])
    parser.add_argument("--manifest", type=Path)
    parser.add_argument("reference", type=Path)
    parser.add_argument("rebuilt", type=Path, help="image containing the rebuilt RAM-root module")
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    module_files = dict(args.module_file)
    if len(module_files) != len(args.module_file):
        parser.error("--module-file names must be unique")
    source_files = dict(args.source_file)
    if len(source_files) != len(args.source_file):
        parser.error("--source-file names must be unique")
    if module_files.keys() & source_files.keys():
        parser.error("--module-file and --source-file names must not overlap")

    try:
        extent, module_size, hdc_start, log_start, log_end = copy_ramroot(
            args.reference, args.rebuilt, args.output,
            preserve_boot_config=args.preserve_boot_config,
            preserve_ramroot=args.preserve_ramroot,
            replace_kernel=args.replace_kernel,
            replace_boot_monitor=args.replace_boot_monitor,
            replace_vm=args.replace_vm,
            replace_pm=args.replace_pm,
            boot_config_source=args.boot_config_source,
            module_files=module_files,
        )
        base_manifest = module_manifest(
            args.reference, args.stage, args.feature, {})
        output_manifest = module_manifest(
            args.output, args.stage, args.feature,
            {**module_files, **source_files})
        base_modules = base_manifest["modules"]
        output_modules = output_manifest["modules"]
        output_manifest["base_image"] = {
            "path": base_manifest["image"],
            "sha256": base_manifest["image_sha256"],
        }
        output_manifest["changed_modules"] = sorted(
            name for name in set(base_modules) | set(output_modules)
            if (name not in base_modules or name not in output_modules or
                base_modules[name]["sha256"] != output_modules[name]["sha256"])
        )
        output_manifest["unchanged_modules"] = sorted(
            name for name in set(base_modules) & set(output_modules)
            if base_modules[name]["sha256"] == output_modules[name]["sha256"]
        )
        boot_config_source = args.boot_config_source or args.reference
        expected_boot_config = boot_config_manifest(boot_config_source)
        output_manifest["boot_config_matches_base"] = (
            base_manifest["boot_config"] == output_manifest["boot_config"])
        output_manifest["boot_config_source"] = {
            "image": str(boot_config_source.resolve()),
            **expected_boot_config,
        }
        output_manifest["boot_config_matches_source"] = (
            expected_boot_config == output_manifest["boot_config"])
        if not output_manifest["boot_config_matches_source"]:
            raise ValueError(
                "output BOOT.CFG differs from the selected source image")
        if args.manifest is not None:
            args.manifest.parent.mkdir(parents=True, exist_ok=True)
            args.manifest.write_text(
                json.dumps(output_manifest, indent=2) + "\n",
                encoding="utf-8",
            )
    except (OSError, ValueError, OverflowError) as error:
        print(f"replace_girotron_ramroot: {error}", file=sys.stderr)
        return 1
    digest = hashlib.sha256()
    with args.output.open("rb") as stream:
        for chunk in iter(lambda: stream.read(8 * 1024 * 1024), b""):
            digest.update(chunk)
    action = "Preserved" if args.preserve_ramroot else "Updated"
    print(f"{action} mod06_memory at ISO LBA {extent} ({module_size} bytes)")
    print(
        f"HDC partition LBAs {hdc_start}-"
        f"{hdc_start + HDC_PARTITION_SECTORS - 1}; "
        f"boot-log partition LBAs {log_start}-{log_end - 1}"
    )
    with args.output.open("rb") as stream:
        build_id = find_build_id(stream)
    if build_id is not None:
        print(f"Boot menu Build ID: {build_id[1].decode('ascii')}")
    print(f"Output: {args.output}")
    print(f"SHA-256: {digest.hexdigest()}")
    if args.manifest is not None:
        print(f"Manifest: {args.manifest}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
