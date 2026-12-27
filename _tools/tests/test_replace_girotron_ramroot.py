import importlib.util
import struct
import tempfile
import unittest
from pathlib import Path

SCRIPT = Path(__file__).resolve().parents[1] / "replace_girotron_ramroot.py"
SPEC = importlib.util.spec_from_file_location("replace_girotron_ramroot", SCRIPT)
ISO = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(ISO)


def directory_record(name, extent, size, is_directory=False):
    record_length = 33 + len(name)
    if len(name) % 2 == 0:
        record_length += 1
    record = bytearray(record_length)
    record[0] = record_length
    struct.pack_into("<I", record, 2, extent)
    struct.pack_into(">I", record, 6, extent)
    struct.pack_into("<I", record, 10, size)
    struct.pack_into(">I", record, 14, size)
    record[25] = 0x02 if is_directory else 0
    struct.pack_into("<H", record, 28, 1)
    record[32] = len(name)
    record[33:33 + len(name)] = name
    return record


def make_image(path, module, volume_blocks=32, mbr_shortfall=0,
               build_id="20261115-11111111", boot_config_padding=0,
               boot_config_extent=20, data_partitions=False,
               kernel=b"old kernel", kernel_extent=18,
               pm=b"old pm", pm_extent=19,
               vm=b"old vm", vm_extent=17,
               vfs=None, vfs_extent=25,
               tty=None, tty_extent=23,
               boot_monitor=None, boot_monitor_extent=24,
               boot_config_data=None):
    module_extent = 22
    boot_config = boot_config_data
    if boot_config is None:
        boot_config = (
            f"banner=GIROTRON BUILD ID: {build_id}\n"
            "menu=1 - GiroTron (VBE; HDC cru em /dev/c0d0; USB desligado):"
            "vesa 1024x768x32;multiboot /kernel girotron_hdc=yes "
            "girotron_hdc_raw_device=/dev/c0d0\n"
        ).encode("ascii") + b" " * boot_config_padding
    image_blocks = max(
        volume_blocks,
        module_extent + (len(module) + ISO.BLOCK_SIZE - 1) // ISO.BLOCK_SIZE,
        kernel_extent + (len(kernel) + ISO.BLOCK_SIZE - 1) // ISO.BLOCK_SIZE,
        pm_extent + (len(pm) + ISO.BLOCK_SIZE - 1) // ISO.BLOCK_SIZE,
        vm_extent + (len(vm) + ISO.BLOCK_SIZE - 1) // ISO.BLOCK_SIZE,
    )
    if vfs is not None:
        image_blocks = max(
            image_blocks,
            vfs_extent + (len(vfs) + ISO.BLOCK_SIZE - 1) // ISO.BLOCK_SIZE,
        )
    if tty is not None:
        image_blocks = max(
            image_blocks,
            tty_extent + (len(tty) + ISO.BLOCK_SIZE - 1) // ISO.BLOCK_SIZE,
        )
    if boot_monitor is not None:
        image_blocks = max(
            image_blocks,
            boot_monitor_extent +
            (len(boot_monitor) + ISO.BLOCK_SIZE - 1) // ISO.BLOCK_SIZE,
        )
    image = bytearray(image_blocks * ISO.BLOCK_SIZE)
    mbr = memoryview(image)[:ISO.SECTOR_SIZE]
    mbr[446 + 4] = 0x81
    struct.pack_into(
        "<II",
        mbr,
        446 + 8,
        0,
        volume_blocks * (ISO.BLOCK_SIZE // ISO.SECTOR_SIZE) - mbr_shortfall,
    )
    if data_partitions:
        hdc_start = 2048
        log_start = hdc_start + ISO.HDC_PARTITION_SECTORS
        for index, part_type, start, size in (
            (1, ISO.HDC_PARTITION_TYPE, hdc_start,
             ISO.HDC_PARTITION_SECTORS),
            (2, ISO.LOG_PARTITION_TYPE, log_start,
             ISO.LOG_PARTITION_SECTORS),
        ):
            entry = 446 + index * 16
            mbr[entry + 4] = part_type
            struct.pack_into("<II", mbr, entry + 8, start, size)
    mbr[510:512] = b"\x55\xaa"

    pvd_offset = 16 * ISO.BLOCK_SIZE
    pvd = memoryview(image)[pvd_offset:pvd_offset + ISO.BLOCK_SIZE]
    pvd[0] = 1
    pvd[1:6] = b"CD001"
    pvd[6] = 1
    struct.pack_into("<I", pvd, 80, volume_blocks)
    struct.pack_into(">I", pvd, 84, volume_blocks)
    struct.pack_into("<H", pvd, 128, ISO.BLOCK_SIZE)
    struct.pack_into(">H", pvd, 130, ISO.BLOCK_SIZE)
    root = directory_record(b"\0", 21, ISO.BLOCK_SIZE, True)
    pvd[156:156 + len(root)] = root

    directory = bytearray(ISO.BLOCK_SIZE)
    self_entry = directory_record(b"\0", 21, ISO.BLOCK_SIZE, True)
    parent_entry = directory_record(b"\1", 21, ISO.BLOCK_SIZE, True)
    module_entry = directory_record(b"MOD06_MEMORY;1", module_extent, len(module))
    kernel_entry = directory_record(b"KERNEL;1", kernel_extent, len(kernel))
    pm_entry = directory_record(b"MOD03_PM;1", pm_extent, len(pm))
    vm_entry = directory_record(b"MOD09_VM;1", vm_extent, len(vm))
    vfs_entry = (
        directory_record(b"MOD05_VFS;1", vfs_extent, len(vfs))
        if vfs is not None else None
    )
    tty_entry = (
        directory_record(b"MOD07_TTY;1", tty_extent, len(tty))
        if tty is not None else None
    )
    boot_monitor_entry = (
        directory_record(b"BOOT;1", boot_monitor_extent, len(boot_monitor))
        if boot_monitor is not None else None
    )
    position = 0
    boot_config_entry = directory_record(
        b"BOOT.CFG;1", boot_config_extent, len(boot_config)
    )
    entries = [
        self_entry, parent_entry, module_entry, boot_config_entry,
        kernel_entry, pm_entry, vm_entry,
    ]
    if vfs_entry is not None:
        entries.append(vfs_entry)
    if tty_entry is not None:
        entries.append(tty_entry)
    if boot_monitor_entry is not None:
        entries.append(boot_monitor_entry)
    for entry in entries:
        directory[position:position + len(entry)] = entry
        position += len(entry)
    directory_offset = 21 * ISO.BLOCK_SIZE
    image[directory_offset:directory_offset + ISO.BLOCK_SIZE] = directory
    boot_config_offset = boot_config_extent * ISO.BLOCK_SIZE
    image[boot_config_offset:boot_config_offset + len(boot_config)] = boot_config
    module_offset = module_extent * ISO.BLOCK_SIZE
    image[module_offset:module_offset + len(module)] = module
    kernel_offset = kernel_extent * ISO.BLOCK_SIZE
    image[kernel_offset:kernel_offset + len(kernel)] = kernel
    pm_offset = pm_extent * ISO.BLOCK_SIZE
    image[pm_offset:pm_offset + len(pm)] = pm
    vm_offset = vm_extent * ISO.BLOCK_SIZE
    image[vm_offset:vm_offset + len(vm)] = vm
    if vfs is not None:
        vfs_offset = vfs_extent * ISO.BLOCK_SIZE
        image[vfs_offset:vfs_offset + len(vfs)] = vfs
    if tty is not None:
        tty_offset = tty_extent * ISO.BLOCK_SIZE
        image[tty_offset:tty_offset + len(tty)] = tty
    if boot_monitor is not None:
        boot_monitor_offset = boot_monitor_extent * ISO.BLOCK_SIZE
        image[boot_monitor_offset:boot_monitor_offset + len(boot_monitor)] = \
            boot_monitor
    path.write_bytes(image)


class ReplaceGiroTronRamrootTests(unittest.TestCase):
    def test_direct_kernel_override_changes_only_kernel_module(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            reference = root / "reference.img"
            output = root / "final.img"
            kernel_file = root / "kernel"
            make_image(reference, b"unchanged root")
            kernel_file.write_bytes(b"isolated SMP kernel")

            ISO.copy_ramroot(
                reference, reference, output,
                preserve_boot_config=True,
                module_files={b"KERNEL": kernel_file},
            )

            base = ISO.module_manifest(reference, "SMP", ["smp"], {})
            final = ISO.module_manifest(
                output, "SMP", ["smp"], {b"KERNEL": kernel_file})
            changed = {
                name for name in base["modules"]
                if base["modules"][name]["sha256"] !=
                final["modules"][name]["sha256"]
            }
            self.assertEqual(changed, {"KERNEL"})
            self.assertEqual(base["boot_config"], final["boot_config"])

    def test_direct_module_override_requires_boot_config_preservation(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            reference = root / "reference.img"
            output = root / "final.img"
            kernel_file = root / "kernel"
            make_image(reference, b"unchanged root")
            kernel_file.write_bytes(b"isolated SMP kernel")

            with self.assertRaisesRegex(ValueError, "BOOT.CFG preservation"):
                ISO.copy_ramroot(
                    reference, reference, output,
                    module_files={b"KERNEL": kernel_file},
                )

            self.assertFalse(output.exists())

    def test_direct_tty_override_changes_only_tty_module(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            reference = root / "reference.img"
            output = root / "final.img"
            tty_file = root / "tty"
            make_image(reference, b"unchanged root", tty=b"original TTY")
            tty_file.write_bytes(b"PAE-compatible TTY")

            ISO.copy_ramroot(
                reference, reference, output,
                preserve_boot_config=True,
                module_files={b"MOD07_TTY": tty_file},
            )

            base = ISO.module_manifest(reference, "PAE", ["pae"], {})
            final = ISO.module_manifest(
                output, "PAE", ["pae"], {b"MOD07_TTY": tty_file})
            changed = {
                name for name in base["modules"]
                if base["modules"][name]["sha256"] !=
                final["modules"][name]["sha256"]
            }
            self.assertEqual(changed, {"MOD07_TTY"})
            self.assertEqual(base["boot_config"], final["boot_config"])

    def test_direct_pm_override_changes_only_pm_module(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            reference = root / "reference.img"
            output = root / "final.img"
            pm_file = root / "pm"
            make_image(reference, b"unchanged root", pm=b"original PM")
            pm_file.write_bytes(b"PAE-compatible PM")

            ISO.copy_ramroot(
                reference, reference, output,
                preserve_boot_config=True,
                module_files={b"MOD03_PM": pm_file},
            )

            base = ISO.module_manifest(reference, "PAE", ["pae"], {})
            final = ISO.module_manifest(
                output, "PAE", ["pae"], {b"MOD03_PM": pm_file})
            changed = {
                name for name in base["modules"]
                if base["modules"][name]["sha256"] !=
                final["modules"][name]["sha256"]
            }
            self.assertEqual(changed, {"MOD03_PM"})
            self.assertEqual(base["boot_config"], final["boot_config"])

    def test_direct_vfs_override_changes_only_vfs_module(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            reference = root / "reference.img"
            output = root / "final.img"
            vfs_file = root / "vfs"
            make_image(
                reference, b"unchanged root", vfs=b"original VFS")
            vfs_file.write_bytes(b"PAE-compatible VFS")

            ISO.copy_ramroot(
                reference, reference, output,
                preserve_boot_config=True,
                module_files={b"MOD05_VFS": vfs_file},
            )

            base = ISO.module_manifest(reference, "PAE", ["pae"], {})
            final = ISO.module_manifest(
                output, "PAE", ["pae"], {b"MOD05_VFS": vfs_file})
            changed = {
                name for name in base["modules"]
                if base["modules"][name]["sha256"] !=
                final["modules"][name]["sha256"]
            }
            self.assertEqual(changed, {"MOD05_VFS"})
            self.assertEqual(base["boot_config"], final["boot_config"])

    def test_preserves_reference_modules_when_replacing_only_kernel(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            reference = root / "reference.img"
            rebuilt = root / "rebuilt.img"
            output = root / "final.img"
            make_image(
                reference, b"uiW ramroot", boot_monitor=b"uiW boot monitor",
                kernel=b"uiW kernel", vm=b"uiW VM", pm=b"uiW PM",
            )
            make_image(
                rebuilt, b"rebuilt ramroot", boot_monitor=b"new boot monitor",
                kernel=b"SMP kernel", vm=b"new VM", pm=b"new PM",
            )

            ISO.copy_ramroot(
                reference, rebuilt, output, preserve_boot_config=True,
                preserve_ramroot=True, replace_kernel=True,
            )

            with output.open("rb") as stream:
                volume = ISO.read_volume(stream)
                expected_modules = {
                    b"MOD06_MEMORY": b"uiW ramroot",
                    b"KERNEL": b"SMP kernel",
                    b"BOOT": b"uiW boot monitor",
                    b"MOD09_VM": b"uiW VM",
                    b"MOD03_PM": b"uiW PM",
                }
                for name, expected in expected_modules.items():
                    module = ISO.locate_module(stream, volume, name)
                    payload = ISO.read_at(
                        stream, module["extent"] * ISO.BLOCK_SIZE,
                        module["size"],
                    )
                    self.assertEqual(payload, expected, name.decode())

    def test_ramroot_override_conflicts_with_preserve_ramroot(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            reference = root / "reference.img"
            output = root / "final.img"
            ramroot_file = root / "ramroot"
            make_image(reference, b"uiW ramroot")
            ramroot_file.write_bytes(b"new ramroot")

            with self.assertRaisesRegex(ValueError, "cannot be combined"):
                ISO.copy_ramroot(
                    reference, reference, output,
                    preserve_ramroot=True,
                    module_files={b"MOD06_MEMORY": ramroot_file},
                )

            self.assertFalse(output.exists())

    def test_replaces_bios_boot_monitor_from_rebuilt_image(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            reference = root / "reference.img"
            rebuilt = root / "rebuilt.img"
            output = root / "final.img"
            make_image(
                reference, b"old root", boot_monitor=b"old VBE",
                boot_config_data=b"source=old\n",
            )
            make_image(
                rebuilt, b"new root", boot_monitor=b"new VBE LFB",
                boot_config_data=b"source=uiW\n",
            )
            original_reference = reference.read_bytes()
            with reference.open("rb") as stream:
                reference_volume = ISO.read_volume(stream)
                reference_config = ISO.locate_boot_config(
                    stream, reference_volume
                )
                original_config_data = ISO.read_at(
                    stream, reference_config["extent"] * ISO.BLOCK_SIZE,
                    reference_config["size"],
                )

            ISO.copy_ramroot(
                reference, rebuilt, output, preserve_boot_config=True,
                replace_boot_monitor=True,
                boot_config_source=rebuilt,
            )

            with output.open("rb") as stream:
                volume = ISO.read_volume(stream)
                boot_monitor = ISO.locate_module(stream, volume, b"BOOT")
                payload = ISO.read_at(
                    stream, boot_monitor["extent"] * ISO.BLOCK_SIZE,
                    boot_monitor["size"],
                )
                boot_config = ISO.locate_boot_config(stream, volume)
                config_data = ISO.read_at(
                    stream, boot_config["extent"] * ISO.BLOCK_SIZE,
                    boot_config["size"],
                )
            self.assertEqual(payload, b"new VBE LFB")
            self.assertEqual(config_data, b"source=uiW\n")
            self.assertEqual(len(config_data), len(original_config_data))
            self.assertEqual(reference.read_bytes(), original_reference)

    def test_replaces_module_and_adds_hdc_and_log_partitions(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            reference = root / "reference.img"
            rebuilt = root / "rebuilt.img"
            output = root / "final.img"
            original_module = b"old root"
            new_module = b"new root with boot logger"
            make_image(reference, original_module)
            make_image(rebuilt, new_module)
            original_bytes = reference.read_bytes()

            extent, size, hdc_start, log_start, log_end = ISO.copy_ramroot(
                reference, rebuilt, output
            )

            with output.open("rb") as stream:
                volume = ISO.read_volume(stream)
                module = ISO.locate_module(stream, volume)
                self.assertEqual(
                    ISO.read_at(stream, module["extent"] * ISO.BLOCK_SIZE, size),
                    new_module,
                )
                mbr = ISO.read_at(stream, 0, ISO.SECTOR_SIZE)
            self.assertEqual(extent, 22)
            self.assertEqual(volume["blocks"], 32)
            self.assertEqual(mbr[510:512], b"\x55\xaa")
            self.assertEqual(
                struct.unpack_from("<II", mbr, 454),
                (0, 32 * (ISO.BLOCK_SIZE // ISO.SECTOR_SIZE)),
            )
            self.assertEqual(
                mbr[446 + 16 + 4], ISO.HDC_PARTITION_TYPE
            )
            self.assertEqual(
                struct.unpack_from("<II", mbr, 446 + 16 + 8),
                (hdc_start, ISO.HDC_PARTITION_SECTORS),
            )
            self.assertGreaterEqual(
                hdc_start, volume["blocks"] * (ISO.BLOCK_SIZE // ISO.SECTOR_SIZE)
            )
            self.assertEqual(hdc_start % ISO.HDC_PARTITION_ALIGNMENT, 0)
            self.assertEqual(
                mbr[446 + 2 * 16 + 4], ISO.LOG_PARTITION_TYPE
            )
            self.assertEqual(
                struct.unpack_from("<II", mbr, 446 + 2 * 16 + 8),
                (log_start, ISO.LOG_PARTITION_SECTORS),
            )
            self.assertEqual(log_end - log_start, ISO.LOG_PARTITION_SECTORS)
            self.assertGreaterEqual(log_start, hdc_start + ISO.HDC_PARTITION_SECTORS)
            self.assertEqual(reference.read_bytes(), original_bytes)
            with output.open("rb") as stream:
                volume = ISO.read_volume(stream)
                kernel = ISO.locate_module(stream, volume, b"KERNEL")
                self.assertEqual(
                    ISO.read_at(stream, kernel["extent"] * ISO.BLOCK_SIZE,
                                kernel["size"]),
                    b"old kernel",
                )

    def test_appends_module_when_it_does_not_fit_before_next_extent(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            reference = root / "reference.img"
            rebuilt = root / "rebuilt.img"
            output = root / "final.img"
            make_image(reference, b"old root", volume_blocks=24)
            make_image(rebuilt, b"R" * (4 * ISO.BLOCK_SIZE), volume_blocks=32)

            extent, size, _, _, _ = ISO.copy_ramroot(
                reference, rebuilt, output
            )

            with output.open("rb") as stream:
                volume = ISO.read_volume(stream)
                module = ISO.locate_module(stream, volume)
                payload = ISO.read_at(
                    stream, module["extent"] * ISO.BLOCK_SIZE, size
                )
            self.assertEqual(extent, 24)
            self.assertEqual(module["extent"], 24)
            self.assertEqual(volume["blocks"], 28)
            self.assertEqual(payload, b"R" * (4 * ISO.BLOCK_SIZE))

    def test_repairs_the_known_eight_sector_shortfall_in_the_15b_mbr(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            reference = root / "reference.img"
            rebuilt = root / "rebuilt.img"
            output = root / "final.img"
            make_image(reference, b"old root", mbr_shortfall=8)
            make_image(rebuilt, b"new root")

            ISO.copy_ramroot(reference, rebuilt, output)

            with output.open("rb") as stream:
                mbr = ISO.read_at(stream, 0, ISO.SECTOR_SIZE)
            self.assertEqual(
                struct.unpack_from("<II", mbr, 454),
                (0, 32 * (ISO.BLOCK_SIZE // ISO.SECTOR_SIZE)),
            )
            self.assertEqual(
                struct.unpack_from("<II", reference.read_bytes(), 454),
                (0, 32 * (ISO.BLOCK_SIZE // ISO.SECTOR_SIZE) - 8),
            )

    def test_updates_the_reference_menu_with_the_rebuilt_build_id(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            reference = root / "reference.img"
            rebuilt = root / "rebuilt.img"
            output = root / "final.img"
            make_image(reference, b"old root")
            make_image(
                rebuilt, b"new root", build_id="20261117-22222222",
                boot_config_padding=2000, boot_config_extent=24,
            )

            ISO.copy_ramroot(reference, rebuilt, output)

            with output.open("rb") as stream:
                build_id = ISO.find_build_id(stream)
                boot_config = ISO.locate_boot_config(
                    stream, ISO.read_volume(stream)
                )
                boot_menu = ISO.read_at(
                    stream,
                    boot_config["extent"] * ISO.BLOCK_SIZE,
                    boot_config["size"],
                )
            self.assertEqual(build_id[1], b"20261117-22222222")
            self.assertIn(ISO.NEW_HDC_MENU_LABEL, boot_menu)
            self.assertIn(ISO.NEW_HDC_DEVICE, boot_menu)
            self.assertNotIn(ISO.OLD_HDC_DEVICE, boot_menu)

    def test_preserves_boot_config_while_updating_partition_geometry(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            reference = root / "reference.img"
            rebuilt = root / "rebuilt.img"
            output = root / "final.img"
            make_image(reference, b"old root", data_partitions=True)
            make_image(
                rebuilt, b"R" * (12 * ISO.BLOCK_SIZE),
                build_id="20261117-22222222",
            )
            with reference.open("rb") as stream:
                original_volume = ISO.read_volume(stream)
                original_config_record = ISO.locate_boot_config(
                    stream, original_volume
                )
                original_boot_config = ISO.read_at(
                    stream,
                    original_config_record["extent"] * ISO.BLOCK_SIZE,
                    original_config_record["size"],
                )

            extent, size, hdc_start, log_start, log_end = ISO.copy_ramroot(
                reference, rebuilt, output, preserve_boot_config=True
            )

            with output.open("rb") as stream:
                volume = ISO.read_volume(stream)
                config_record = ISO.locate_boot_config(stream, volume)
                boot_config = ISO.read_at(
                    stream, config_record["extent"] * ISO.BLOCK_SIZE,
                    config_record["size"],
                )
                module = ISO.locate_module(stream, volume)
                mbr = ISO.read_at(stream, 0, ISO.SECTOR_SIZE)
                output_build_id = ISO.find_build_id(stream)
            self.assertEqual(boot_config, original_boot_config)
            self.assertEqual(config_record, original_config_record)
            self.assertEqual(volume["blocks"], 44)
            self.assertEqual(extent, 32)
            self.assertEqual(module["extent"], extent)
            self.assertEqual(size, 12 * ISO.BLOCK_SIZE)
            self.assertEqual(
                struct.unpack_from("<II", mbr, 454),
                (0, volume["blocks"] * (ISO.BLOCK_SIZE // ISO.SECTOR_SIZE)),
            )
            self.assertEqual(
                struct.unpack_from("<II", mbr, 446 + 16 + 8),
                (hdc_start, ISO.HDC_PARTITION_SECTORS),
            )
            self.assertEqual(
                struct.unpack_from("<II", mbr, 446 + 2 * 16 + 8),
                (log_start, ISO.LOG_PARTITION_SECTORS),
            )
            self.assertEqual(log_end - log_start, ISO.LOG_PARTITION_SECTORS)
            self.assertEqual(
                output_build_id[1], b"20261115-11111111"
            )

    def test_copies_boot_config_from_selected_source_image(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            reference = root / "reference.img"
            rebuilt = root / "rebuilt.img"
            config_source = root / "config-source.img"
            output = root / "final.img"
            reference_config = b"BOOT.CFG from reference\n"
            reference_config += b" " * (2044 - len(reference_config))
            source_config = b"BOOT.CFG from selected image\n"
            source_config += b" " * (2044 - len(source_config))
            make_image(
                reference, b"uiW ramroot",
                boot_config_data=reference_config,
            )
            make_image(rebuilt, b"rebuilt ramroot")
            make_image(
                config_source, b"source ramroot",
                boot_config_data=source_config,
            )

            ISO.copy_ramroot(
                reference, rebuilt, output, preserve_boot_config=True,
                preserve_ramroot=True, boot_config_source=config_source,
            )

            self.assertEqual(
                ISO.boot_config_manifest(output),
                ISO.boot_config_manifest(config_source),
            )
            self.assertNotEqual(
                ISO.boot_config_manifest(reference),
                ISO.boot_config_manifest(output),
            )

    def test_replaces_and_relocates_kernel_when_requested(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            reference = root / "reference.img"
            rebuilt = root / "rebuilt.img"
            output = root / "final.img"
            make_image(
                reference, b"old root", volume_blocks=52,
                kernel_extent=50, data_partitions=True,
            )
            new_kernel = b"K" * (5 * ISO.BLOCK_SIZE)
            make_image(
                rebuilt, b"new root", volume_blocks=56,
                kernel=new_kernel, kernel_extent=50,
                boot_config_extent=40,
            )

            ISO.copy_ramroot(
                reference, rebuilt, output, preserve_boot_config=True,
                replace_kernel=True,
            )

            with output.open("rb") as stream:
                volume = ISO.read_volume(stream)
                kernel = ISO.locate_module(stream, volume, b"KERNEL")
                contents = ISO.read_at(
                    stream, kernel["extent"] * ISO.BLOCK_SIZE,
                    kernel["size"],
                )
                mbr = ISO.read_at(stream, 0, ISO.SECTOR_SIZE)
            self.assertEqual(kernel["extent"], 52)
            self.assertEqual(contents, new_kernel)
            self.assertEqual(volume["blocks"], 57)
            self.assertEqual(
                struct.unpack_from("<II", mbr, 454),
                (0, 57 * (ISO.BLOCK_SIZE // ISO.SECTOR_SIZE)),
            )

    def test_replaces_pm_boot_module_when_requested(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            reference = root / "reference.img"
            rebuilt = root / "rebuilt.img"
            output = root / "final.img"
            make_image(reference, b"old root", pm=b"old PM")
            make_image(rebuilt, b"new root", pm=b"rebuilt PM with trace")

            ISO.copy_ramroot(
                reference, rebuilt, output, preserve_boot_config=True,
                replace_pm=True,
            )

            with output.open("rb") as stream:
                volume = ISO.read_volume(stream)
                pm = ISO.locate_module(stream, volume, b"MOD03_PM")
                contents = ISO.read_at(
                    stream, pm["extent"] * ISO.BLOCK_SIZE, pm["size"]
                )
            self.assertEqual(contents, b"rebuilt PM with trace")
            with reference.open("rb") as stream:
                volume = ISO.read_volume(stream)
                pm = ISO.locate_module(stream, volume, b"MOD03_PM")
                original = ISO.read_at(
                    stream, pm["extent"] * ISO.BLOCK_SIZE, pm["size"]
                )
            self.assertEqual(original, b"old PM")

    def test_replaces_and_relocates_vm_boot_module_when_requested(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            reference = root / "reference.img"
            rebuilt = root / "rebuilt.img"
            output = root / "final.img"
            make_image(reference, b"old root", data_partitions=True)
            new_vm = b"V" * (2 * ISO.BLOCK_SIZE)
            make_image(rebuilt, b"new root", vm=new_vm)

            ISO.copy_ramroot(
                reference, rebuilt, output, preserve_boot_config=True,
                replace_vm=True,
            )

            with output.open("rb") as stream:
                volume = ISO.read_volume(stream)
                vm = ISO.locate_module(stream, volume, b"MOD09_VM")
                contents = ISO.read_at(
                    stream, vm["extent"] * ISO.BLOCK_SIZE, vm["size"]
                )
                mbr = ISO.read_at(stream, 0, ISO.SECTOR_SIZE)
            self.assertEqual(vm["extent"], 32)
            self.assertEqual(contents, new_vm)
            self.assertEqual(volume["blocks"], 34)
            self.assertEqual(
                struct.unpack_from("<II", mbr, 454),
                (0, 34 * (ISO.BLOCK_SIZE // ISO.SECTOR_SIZE)),
            )
            with reference.open("rb") as stream:
                volume = ISO.read_volume(stream)
                original_vm = ISO.locate_module(stream, volume, b"MOD09_VM")
                self.assertEqual(
                    ISO.read_at(
                        stream,
                        original_vm["extent"] * ISO.BLOCK_SIZE,
                        original_vm["size"],
                    ),
                    b"old vm",
                )

    def test_refuses_an_unrecognized_reference_hdc_menu(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            reference = root / "reference.img"
            rebuilt = root / "rebuilt.img"
            output = root / "final.img"
            make_image(reference, b"old root")
            make_image(rebuilt, b"new root")

            with reference.open("r+b") as stream:
                volume = ISO.read_volume(stream)
                config = ISO.locate_boot_config(stream, volume)
                offset = config["extent"] * ISO.BLOCK_SIZE
                contents = ISO.read_at(stream, offset, config["size"])
                contents = contents.replace(
                    ISO.OLD_HDC_DEVICE,
                    b"girotron_hdc_raw_device=/dev/c0d1",
                )
                stream.seek(offset)
                stream.write(contents)

            with self.assertRaisesRegex(
                    ValueError, "supported HDC USB device selector"):
                ISO.copy_ramroot(reference, rebuilt, output)
            self.assertFalse(output.exists())


if __name__ == "__main__":
    unittest.main()
