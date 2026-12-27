import importlib.util
import sys
import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest import mock

SCRIPT = Path(__file__).resolve().parents[1] / "Run-GiroTron-QEMU-Image.py"
SPEC = importlib.util.spec_from_file_location("run_qemu_image", SCRIPT)
RUNNER = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(RUNNER)


def make_config(controller=RUNNER.QEMU_DEFAULT_USB_CONTROLLER, **overrides):
    """Minimal config accepted by build_qemu_args, as main() builds it."""
    config = {
        "qemu": RUNNER.DEFAULT_QEMU,
        "title": "unit test",
        "image": r"C:\img\girotron.img",
        "data_image": "",
        "serial_log": r"C:\out\run.serial.log",
        "memory_mib": 1024,
        "cpus": 1,
        "cpu_model": None,
        "machine_model": RUNNER.QEMU_DEFAULT_MACHINE,
        "rtc_base": "localtime",
        "vga_model": RUNNER.QEMU_DEFAULT_VGA,
        "accel": "tcg,thread=multi",
        "usb_storage": "",
        "usb_writable": False,
        "usb_hid": "none",
        "usb_controller": controller,
        "vnc": None,
        "display": "none",
        "qmp_port": 12345,
    }
    config.update(overrides)
    return config


def device_values(args):
    """Return every -device value, in command order."""
    devices = []
    for index, value in enumerate(args):
        if value == "-device":
            devices.append(args[index + 1])
    return devices


class GiroTronQemuControllerTests(unittest.TestCase):
    def test_screenshot_names_follow_image_and_increment_on_repeats(self):
        with tempfile.TemporaryDirectory() as directory:
            image = Path(directory) / "girotron-pae-v52.img"
            args = SimpleNamespace(
                image=image,
                prefix=Path(directory) / "run",
                debugcon=False,
                qemu_trace=False,
                qmp_diagnostic_interval=0,
            )
            first = RUNNER.prepare_outputs(args)["screenshot"]
            self.assertEqual(first.name, "girotron-pae-v52.ppm")

            first.with_suffix(".png").write_bytes(b"first capture")
            second = RUNNER.prepare_outputs(args)["screenshot"]
            self.assertEqual(second.name, "girotron-pae-v52-02.ppm")

            (second.parent / (second.stem + ".step01.ppm")).write_bytes(
                b"step capture")
            third = RUNNER.prepare_outputs(args)["screenshot"]
            self.assertEqual(third.name, "girotron-pae-v52-03.ppm")

    def test_screendump_does_not_reuse_an_old_frame(self):
        class QmpWithoutFramebuffer:
            def execute(self, *_args, **_kwargs):
                return {"return": ""}

        with tempfile.TemporaryDirectory() as directory:
            screenshot = Path(directory) / "screen.ppm"
            screenshot.write_bytes(b"stale frame")

            with self.assertRaises(FileNotFoundError):
                RUNNER.capture_framebuffer_ppm(
                    QmpWithoutFramebuffer(), screenshot)

    def test_ppm_visibility_detection_accepts_girotron_desktop_colors(self):
        palette = [
            (30, 80, 220), (40, 100, 230), (50, 120, 240),
        ] + [(200 + index, 200 + index, 200 + index)
             for index in range(15)]
        pixels = bytearray()
        for index in range(160 * 100):
            pixels.extend(palette[index % len(palette)])
        ppm = b"P6\n160 100\n255\n" + bytes(pixels)

        metrics = RUNNER.ppm_visibility_metrics(ppm)

        self.assertTrue(RUNNER.ppm_is_girotron_desktop(ppm))
        self.assertEqual(metrics["distinct_colors"], 18)
        self.assertGreaterEqual(metrics["blue_ratio"], 0.10)
        self.assertGreaterEqual(metrics["light_ratio"], 0.60)

    def test_ppm_visibility_detection_rejects_black_and_invalid_frames(self):
        black_ppm = b"P6\n160 100\n255\n" + bytes(160 * 100 * 3)

        self.assertFalse(RUNNER.ppm_is_girotron_desktop(black_ppm))
        self.assertIsNone(RUNNER.ppm_visibility_metrics(b"not a PPM"))

    def test_auto_boot_hcd_flag_selects_the_matching_menu_row(self):
        with mock.patch.object(sys, "argv", [
                str(SCRIPT), "--image", r"C:\img\girotron.img",
                "--prefix", r"C:\out\test", "--usb-controller", "xhci",
                "--auto-select-boot-hcd"]):
            args = RUNNER.parse_arguments()

        self.assertEqual(RUNNER.resolve_boot_menu_keys(args), "6,enter")

    def test_post_input_observation_duration_is_configurable(self):
        with mock.patch.object(sys, "argv", [
                str(SCRIPT), "--image", r"C:\img\girotron.img",
                "--prefix", r"C:\out\test",
                "--post-input-seconds", "30"]):
            args = RUNNER.parse_arguments()

        self.assertEqual(args.post_input_seconds, 30)

    def test_input_can_be_tested_after_visible_desktop_clock_stalls(self):
        self.assertTrue(RUNNER.can_inject_input_after_boot(
            visible_screen_started=100.0,
            qemu_stop_detected=False,
            qemu_process_exited_early=False,
            qmp_status_error="",
        ))

    def test_input_is_suppressed_without_desktop_or_after_qemu_failure(self):
        base = {
            "visible_screen_started": 100.0,
            "qemu_stop_detected": False,
            "qemu_process_exited_early": False,
            "qmp_status_error": "",
        }
        for update in (
                {"visible_screen_started": None},
                {"qemu_stop_detected": True},
                {"qemu_process_exited_early": True},
                {"qmp_status_error": "QMP disconnected"}):
            with self.subTest(update=update):
                self.assertFalse(RUNNER.can_inject_input_after_boot(
                    **{**base, **update}))

    def test_vnc_client_negotiates_rfb_38(self):
        class FakeSocket:
            def __init__(self, incoming):
                self.incoming = bytearray(incoming)
                self.sent = []

            def settimeout(self, _timeout):
                pass

            def recv(self, size):
                data = self.incoming[:size]
                del self.incoming[:size]
                return bytes(data)

            def sendall(self, data):
                self.sent.append(data)

            def close(self):
                pass

        server_init = (
            b"\x03\x20\x02\x58" + bytes(16) + b"\x00\x00\x00\x04QEMU"
        )
        fake_socket = FakeSocket(
            b"RFB 003.008\n" + b"\x01\x01" +
            b"\x00\x00\x00\x00" + server_init
        )

        with mock.patch.object(RUNNER.socket, "create_connection",
                               return_value=fake_socket):
            client = RUNNER.VncClient("127.0.0.1", 5912)

        self.assertEqual((client.width, client.height), (800, 600))
        self.assertEqual(
            fake_socket.sent,
            [b"RFB 003.008\n", b"\x01", b"\x01"])
        client.close()

    def test_vnc_tcp_port_maps_to_qemu_display_number(self):
        args = RUNNER.build_qemu_args(
            make_config(vnc=5912, display="sdl"))
        self.assertEqual(args[args.index("-display") + 1], "sdl")
        self.assertEqual(args[args.index("-vnc") + 1], "127.0.0.1:12")

    def test_vnc_rejects_ports_outside_qemu_display_range(self):
        with self.assertRaisesRegex(ValueError, "5900 and 5999"):
            RUNNER.build_qemu_args(make_config(vnc=6000))

    def test_vnc_client_sends_keyboard_and_pointer_events(self):
        client = RUNNER.VncClient.__new__(RUNNER.VncClient)
        client.sock = mock.Mock()
        client.width = 800
        client.height = 600

        with mock.patch.object(RUNNER.time, "sleep") as sleep:
            self.assertEqual(client.input_rounds(1, delay=0), 1)

        self.assertEqual(
            [call.args[0] for call in client.sock.sendall.call_args_list],
            [
                b"\x04\x01\x00\x00\x00\x00\x00a",
                b"\x04\x00\x00\x00\x00\x00\x00a",
                b"\x05\x00\x00\x64\x00\x64",
                b"\x05\x01\x00\x64\x00\x64",
                b"\x05\x00\x00\x64\x00\x64",
            ])
        self.assertEqual(
            sleep.call_args_list,
            [mock.call(0.1), mock.call(0.1), mock.call(0)])

    def test_input_service_wait_keeps_qmp_active(self):
        now = [0.0]
        qmp = mock.Mock()
        qmp.execute.return_value = {
            "return": {"running": True, "status": "running"}
        }

        def sleep(seconds):
            now[0] += seconds

        with mock.patch.object(RUNNER.time, "time",
                               side_effect=lambda: now[0]), \
                mock.patch.object(RUNNER.time, "sleep", side_effect=sleep):
            RUNNER.wait_for_input_services(qmp, 2.5)

        self.assertEqual(qmp.execute.call_count, 2)
        qmp.execute.assert_called_with("query-status")

    def test_input_service_wait_fails_if_qemu_stops(self):
        qmp = mock.Mock()
        qmp.execute.return_value = {
            "return": {"running": False, "status": "shutdown"}
        }

        with self.assertRaisesRegex(RUNNER.QmpError, "QEMU stopped"):
            RUNNER.wait_for_input_services(qmp, 1)

    def test_explicit_qmp_console_ids_bypass_usb_topology_guard(self):
        args = mock.Mock(input_rounds=1, input_device="kbd-console:mouse-console")
        config = {"ps2": False}
        self.assertFalse(RUNNER.should_check_usb_input_topology(args, config))

        args.input_device = None
        self.assertTrue(RUNNER.should_check_usb_input_topology(args, config))

    def test_qmp_input_rounds_target_explicit_console_ids(self):
        qmp = mock.Mock()
        qmp.execute.return_value = {"return": {}}

        with mock.patch.object(RUNNER.time, "sleep"):
            sent = RUNNER.input_rounds(
                qmp, 1, delay=0, key_device="kbd-console",
                mouse_device="mouse-console")

        self.assertEqual(sent, 1)
        self.assertEqual(qmp.execute.call_count, 5)
        self.assertEqual(
            [call.kwargs["device"] for call in qmp.execute.call_args_list],
            ["kbd-console", "kbd-console", "mouse-console",
             "mouse-console", "mouse-console"])
        key_down = qmp.execute.call_args_list[0].kwargs["events"][0]
        key_up = qmp.execute.call_args_list[1].kwargs["events"][0]
        mouse_down = qmp.execute.call_args_list[3].kwargs["events"][0]
        mouse_up = qmp.execute.call_args_list[4].kwargs["events"][0]
        self.assertTrue(key_down["data"]["down"])
        self.assertFalse(key_up["data"]["down"])
        self.assertTrue(mouse_down["data"]["down"])
        self.assertFalse(mouse_up["data"]["down"])

    def test_keyboard_only_qmp_input_does_not_target_default_mouse(self):
        qmp = mock.Mock()
        qmp.execute.return_value = {"return": {}}

        with mock.patch.object(RUNNER.time, "sleep"):
            sent = RUNNER.input_rounds(
                qmp, 1, delay=0, key_device="kbd-console")

        self.assertEqual(sent, 1)
        self.assertEqual(qmp.execute.call_count, 2)
        self.assertTrue(all(call.kwargs["device"] == "kbd-console"
                            for call in qmp.execute.call_args_list))

    def test_boot_menu_keys_wait_then_send_the_requested_sequence(self):
        with mock.patch.object(RUNNER.time, "sleep") as sleep, \
                mock.patch.object(RUNNER, "send_keys",
                                  return_value=["6", "enter"]) as send:
            sent = RUNNER.send_boot_menu_keys(
                object(), "6,enter", startup_delay=2.0, key_delay=0.8)

        self.assertEqual(sent, ["6", "enter"])
        sleep.assert_called_once_with(2.0)
        send.assert_called_once_with(
            mock.ANY, "6,enter", delay=0.8)

    def test_auto_boot_menu_selection_matches_controller_keys(self):
        args = mock.Mock(boot_sendkeys=None, auto_select_boot_hcd=True)
        for controller, key in (
                ("uhci", 3), ("ohci", 4), ("ehci", 5), ("xhci", 6)):
            args.usb_controller = controller
            self.assertEqual(
                RUNNER.resolve_boot_menu_keys(args),
                "{},enter".format(key))

    def test_explicit_boot_menu_keys_override_auto_selection(self):
        args = mock.Mock(
            boot_sendkeys="1,enter",
            auto_select_boot_hcd=True,
            usb_controller="xhci",
        )
        self.assertEqual(RUNNER.resolve_boot_menu_keys(args), "1,enter")

    def test_boot_menu_keys_are_not_injected_without_selection_request(self):
        args = mock.Mock(
            boot_sendkeys=None,
            auto_select_boot_hcd=False,
            usb_controller="xhci",
        )
        self.assertIsNone(RUNNER.resolve_boot_menu_keys(args))

    def test_boot_menu_key_failure_is_not_reported_as_success(self):
        with mock.patch.object(RUNNER.time, "sleep"), \
                mock.patch.object(RUNNER, "send_keys",
                                  return_value=["6"]):
            with self.assertRaisesRegex(RUNNER.QmpError, "sent 1 of 2"):
                RUNNER.send_boot_menu_keys(
                    object(), "6,enter", startup_delay=0, key_delay=0)

    def test_boot_menu_rejects_negative_startup_delay(self):
        with self.assertRaisesRegex(ValueError, "non-negative"):
            RUNNER.send_boot_menu_keys(
                object(), "6,enter", startup_delay=-1, key_delay=0)

    def test_girotron_first_frame_marker_counts_as_desktop_ready(self):
        serial_text = "GiroTron: first framebuffer frame; starting input\n"
        self.assertTrue(RUNNER.desktop_is_ready(serial_text))

    def test_vbe_handoff_before_first_frame_allows_early_input_probe(self):
        serial_text = "GiroTron: VBE em accao\nGiroTron: launching desktop\n"
        self.assertTrue(
            RUNNER.vbe_handoff_waiting_for_first_frame(serial_text))
        serial_text += (
            "SYS_AI_KERNEL_TEST: starting after first framebuffer frame\n"
        )
        self.assertFalse(
            RUNNER.vbe_handoff_waiting_for_first_frame(serial_text))

    def test_memory_above_4gib_is_forwarded_to_qemu(self):
        args = RUNNER.build_qemu_args(make_config(memory_mib=6144))
        self.assertEqual(args[args.index("-m") + 1], "6144M")

    def test_default_controller_is_ohci(self):
        with mock.patch.object(
                sys, "argv",
                ["runner", "--image", r"C:\img\girotron.img",
                 "--prefix", r"C:\out\test"]):
            parsed = RUNNER.parse_arguments()
        self.assertEqual(parsed.usb_controller, "ohci")
        config = make_config(controller=parsed.usb_controller)
        devices = device_values(RUNNER.build_qemu_args(config))
        self.assertIn("pci-ohci,id=ohci", devices)

    def test_ps2_controller_status_matches_qemu_machine_setting(self):
        for enabled, expected in (
                (True, "q35,i8042=on"), (False, "q35,i8042=off")):
            config = make_config(ps2=enabled, machine_model="q35")
            args = RUNNER.build_qemu_args(config)
            self.assertEqual(args[args.index("-machine") + 1], expected)
            self.assertEqual(RUNNER.ps2_controller_enabled(config), enabled)

    def test_hp_target_profile_uses_amd_smp_q35_and_ati_vga(self):
        config = make_config(
            cpus=RUNNER.QEMU_DEFAULT_CPUS,
            cpu_model=RUNNER.QEMU_DEFAULT_CPU_MODEL,
            machine_model=RUNNER.QEMU_DEFAULT_MACHINE,
            title=RUNNER.QEMU_TARGET_LABEL,
            vga_model=RUNNER.QEMU_DEFAULT_VGA,
        )
        args = RUNNER.build_qemu_args(config)

        self.assertEqual(args[args.index("-smp") + 1], "4")
        self.assertEqual(args[args.index("-cpu") + 1], "Opteron_G5")
        self.assertEqual(args[args.index("-machine") + 1], "q35,i8042=off")
        self.assertEqual(args[args.index("-vga") + 1], "none")
        self.assertIn("ati-vga", device_values(args))
        self.assertEqual(args[args.index("-name") + 1],
                         RUNNER.QEMU_TARGET_LABEL)

    def test_guest_rtc_uses_host_local_time_by_default(self):
        args = RUNNER.build_qemu_args(make_config())
        self.assertEqual(args[args.index("-rtc") + 1], "base=localtime")

    def test_guest_rtc_can_use_utc(self):
        args = RUNNER.build_qemu_args(make_config(rtc_base="utc"))
        self.assertEqual(args[args.index("-rtc") + 1], "base=utc")

    def test_rtc_base_defaults_to_localtime(self):
        with mock.patch.object(sys, "argv", [
                str(SCRIPT), "--image", r"C:\img\girotron.img",
                "--prefix", r"C:\out\test"]):
            args = RUNNER.parse_arguments()

        self.assertEqual(args.rtc_base, "localtime")

    def test_standard_vga_remains_selectable(self):
        args = RUNNER.build_qemu_args(make_config(vga_model="std"))
        self.assertEqual(args[args.index("-vga") + 1], "std")
        self.assertNotIn("ati-vga", device_values(args))

    def test_uhci_controller_uses_its_own_bus(self):
        config = make_config("uhci", usb_storage=r"C:\img\stick.img",
                             usb_hid="kbd")
        devices = device_values(RUNNER.build_qemu_args(config))
        self.assertIn("piix3-usb-uhci,id=uhci", devices)
        self.assertIn("usb-storage,drive=stick,bus=uhci.0,port=1,id=usbstick",
                      devices)
        self.assertIn("usb-kbd,bus=uhci.0,port=2,id=usbkbd", devices)
        self.assertFalse([device for device in devices
                          if "bus=xhci.0" in device])

    def test_ehci_controller_uses_its_own_bus(self):
        config = make_config("ehci", usb_storage=r"C:\img\stick.img")
        devices = device_values(RUNNER.build_qemu_args(config))
        self.assertIn("usb-ehci,id=ehci", devices)
        self.assertIn("usb-storage,drive=stick,bus=ehci.0,port=1,id=usbstick",
                      devices)

    def test_ohci_controller_uses_its_own_bus(self):
        config = make_config("ohci", usb_storage=r"C:\img\stick.img",
                             usb_hid="both")
        devices = device_values(RUNNER.build_qemu_args(config))
        self.assertIn("pci-ohci,id=ohci", devices)
        self.assertIn("usb-storage,drive=stick,bus=ohci.0,port=1,id=usbstick",
                      devices)
        self.assertIn("usb-kbd,bus=ohci.0,port=2,id=usbkbd", devices)
        self.assertIn("usb-mouse,bus=ohci.0,port=3,id=usbmouse", devices)

    def test_devices_take_successive_ports(self):
        config = make_config("xhci", usb_storage=r"C:\img\stick.img",
                             usb_hid="both")
        devices = device_values(RUNNER.build_qemu_args(config))
        self.assertIn("usb-storage,drive=stick,bus=xhci.0,port=1,id=usbstick",
                      devices)
        self.assertIn("usb-kbd,bus=xhci.0,port=2,id=usbkbd", devices)
        self.assertIn("usb-mouse,bus=xhci.0,port=3,id=usbmouse", devices)

    def test_pendrive_snapshot_keeps_the_file_intact(self):
        config = make_config("uhci", usb_storage=r"C:\img\stick.img")
        args = RUNNER.build_qemu_args(config)
        drive = args[args.index("-drive") + 1]
        self.assertIn("snapshot=on", drive)

    def test_qmp_port_is_used_by_the_monitor(self):
        # Pinning the QMP port keeps a run reproducible; the auto port the OS
        # hands out has been as low as 2, which is a reason to pass a fixed one.
        config = make_config(qmp_port=45771)
        args = RUNNER.build_qemu_args(config)
        self.assertIn("tcp:127.0.0.1:45771,server=on,wait=off", args)

    def test_cpu_model_is_optional_and_explicit_when_requested(self):
        args = RUNNER.build_qemu_args(make_config())
        self.assertNotIn("-cpu", args)

        args = RUNNER.build_qemu_args(make_config(cpu_model="max"))
        self.assertEqual(args[args.index("-cpu") + 1], "max")

    def test_qmp_port_is_independent_of_usb_device_numbering(self):
        # Regression: the USB port counter used to overwrite the QMP port, so
        # QEMU listened on the number of attached devices (1, 2, 3...) and the
        # run died with a refused QMP connection unless the OS happened to hand
        # out that very port.
        for hid in ("none", "kbd", "both"):
            config = make_config(qmp_port=45771,
                                 usb_storage=r"C:\img\stick.img", usb_hid=hid)
            args = RUNNER.build_qemu_args(config)
            self.assertIn("tcp:127.0.0.1:45771,server=on,wait=off", args,
                          "QMP port followed the USB counter (usb_hid={})"
                          .format(hid))

    def test_uhci_rejects_more_devices_than_ports(self):
        # The UHCI pair exposes two ports, so a pendrive plus keyboard plus
        # mouse cannot be attached and the runner must say so instead of
        # letting QEMU fail with a cryptic port error.
        config = make_config("uhci", usb_storage=r"C:\img\stick.img",
                             usb_hid="both")
        with self.assertRaises(ValueError) as raised:
            RUNNER.build_qemu_args(config)
        self.assertIn("uhci", str(raised.exception))
        self.assertIn("2", str(raised.exception))


if __name__ == "__main__":
    unittest.main()
