"""Contracts for the ordered MINIX SMP patch chain."""

import unittest
from pathlib import Path


PROJECT = Path(__file__).resolve().parents[2]
PATCH_SCRIPT = (
    PROJECT / "minix" / "patches" / "apply-girotron-minix-patches.sh"
)
BOOT_STAGES_PATCH = (
    PROJECT / "minix" / "patches" /
    "minix-3.3.0-smp-ap-boot-stages.patch"
)
INIT_SIPI_PATCH = (
    PROJECT / "minix" / "patches" /
    "minix-3.3.0-smp-init-sipi-protocol.patch"
)


class SmpPatchOrderTests(unittest.TestCase):
    def test_stack_sync_follows_startup_guard_patches(self):
        script = PATCH_SCRIPT.read_text(encoding="utf-8")
        patch_names = (
            "minix-3.3.0-smp-ap-startup-tsc-timeout.patch",
            "minix-3.3.0-smp-ap-startup-poll-bound.patch",
            "minix-3.3.0-smp-ap-startup-no-tsc.patch",
            "minix-3.3.0-smp-entry-stack-sync.patch",
            "minix-3.3.0-smp-ap-boot-stages.patch",
        )
        positions = [
            script.index("apply_patch_file " + name)
            for name in patch_names
        ]
        self.assertEqual(positions, sorted(positions))

    def test_smp_patch_phys_copy_contexts_match_pae_types(self):
        boot_patch = BOOT_STAGES_PATCH.read_text(encoding="utf-8")
        sipi_patch = INIT_SIPI_PATCH.read_text(encoding="utf-8")
        self.assertIn(
            "phys_copy((vir_bytes)&__ap_id, (vir_bytes)__ap_id_phys,",
            boot_patch,
        )
        self.assertIn(
            "phys_copy((vir_bytes)&biosresetvector, 0x467, sizeof(u32_t));",
            boot_patch,
        )
        self.assertIn(
            "phys_copy(0x467, (vir_bytes)vir2phys(&ptr), sizeof(u16_t));",
            sipi_patch,
        )
        self.assertIn(
            "phys_copy(0x469, (vir_bytes)vir2phys(&ptr), sizeof(u16_t));",
            sipi_patch,
        )
        self.assertNotIn("phys_copy((phys_bytes)", boot_patch)


if __name__ == "__main__":
    unittest.main()
