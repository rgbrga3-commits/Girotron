import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[2]


class GirotronVbeBootOrderTests(unittest.TestCase):
    def test_input_services_start_only_after_first_frame(self):
        rc = (ROOT / "minix/releasetools/girotron_x86.rc").read_text()
        start = rc.index("launch_desktop()\n    {")
        end = rc.index("# --- minixai:", start)
        launch = rc[start:end]

        self.assertEqual(launch.count("start_keyboard_services"), 1)
        self.assertLess(
            launch.index('[ ! -f /var/run/girotron.desktop.ready ]'),
            launch.index("start_keyboard_services"),
        )
        self.assertIn(
            'boot_status "GiroTron: first framebuffer frame; starting input"',
            launch,
        )
        self.assertIn("launch_vga_ui_fallback", launch)

    def test_graphical_start_failure_falls_back_to_reduced_vga_ui(self):
        rc = (ROOT / "minix/releasetools/girotron_x86.rc").read_text()
        fallback_start = rc.index("launch_vga_ui_fallback()")
        fallback_end = rc.index("launch_desktop()", fallback_start)
        fallback = rc[fallback_start:fallback_end]

        self.assertIn("start_keyboard_services", fallback)
        self.assertIn("/usr/bin/girotron --vga-ui", fallback)
        launch_start = rc.index("launch_desktop()\n    {")
        launch_end = rc.index("\n    }\n    dump_devmand_log", launch_start)
        launch = rc[launch_start:launch_end]
        self.assertIn("GiroTron: framebuffer service failed", launch)
        self.assertIn("GiroTron: desktop grafico terminou com erro",
                      launch)

    def test_vbe_loading_screen_contains_no_boot_log_panel(self):
        desktop = (
            ROOT / "minix/commands/girotron/girotron_desktop.c"
        ).read_text(encoding="latin-1")

        self.assertNotIn("desktop_boot_panel", desktop)
        self.assertNotIn("desktop_panel_log", desktop)
        self.assertIn(
            "fill_rect(0, 0, (int)screen_width, (int)screen_height,\n"
            "        rgb(219, 234, 254));",
            desktop,
        )

    def test_vbe_tries_safe_linear_modes_after_edid_and_set_mode_failure(self):
        boot_vbe = (
            ROOT / "sys/arch/i386/stand/lib/vbe.c"
        ).read_text(encoding="latin-1")
        resolutions = boot_vbe.index("static const struct vbe_resolution")
        self.assertLess(boot_vbe.index("{ 1024, 768 }", resolutions),
                        boot_vbe.index("{ 800, 600 }", resolutions))
        self.assertLess(boot_vbe.index("{ 800, 600 }", resolutions),
                        boot_vbe.index("{ 640, 480 }", resolutions))
        self.assertIn("modenum = vbe_find_safe_mode();", boot_vbe)
        self.assertIn("vbe_try_safe_fallbacks(requested_mode)", boot_vbe)
        self.assertIn("for (depth = 32; depth >= 16; depth -= 16)",
                      boot_vbe)


if __name__ == "__main__":
    unittest.main()
