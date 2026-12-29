#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Check the OP15 profile in gki_defconfig and optionally Kleaf's .config."""
import os
from pathlib import Path
import unittest


COMMON = Path(__file__).resolve().parents[2] / "kernel_platform/common"
CONFIGS = [COMMON / "arch/arm64/configs/gki_defconfig"]
if "OP15_CONFIG" in os.environ:
    CONFIGS.append(Path(os.environ["OP15_CONFIG"]))


class OnePlus15Profile(unittest.TestCase):
    def test_config(self):
        for path in CONFIGS:
            with self.subTest(config=path):
                cfg = dict(line.split("=", 1) for line in path.read_text().splitlines()
                           if line.startswith("CONFIG_"))
                for option in (
                    "IKCONFIG_PROC", "MQ_IOSCHED_ADIOS", "MQ_IOSCHED_DEFAULT_ADIOS",
                    "NTSYNC", "OPLUS_SDP_900MA", "USBADB_GATE", "TMPFS_POSIX_ACL",
                    "SYSVIPC", "POSIX_MQUEUE", "MACVLAN", "TCP_CONG_BBR",
                    "NET_SCH_PIE", "NET_SCH_FQ_PIE", "NET_SCH_CAKE", "IP_SET",
                    "NETFILTER_XT_SET", "IP_NF_TARGET_TTL", "IP6_NF_TARGET_HL",
                    "IP6_NF_NAT", "RUST",
                ):
                    self.assertEqual(cfg["CONFIG_" + option], "y", option)
                self.assertEqual(cfg["CONFIG_IP_SET_MAX"], "65534")
                self.assertEqual(cfg["CONFIG_ANDROID_BINDER_IPC_RUST"], "m")
                for name in cfg:
                    self.assertNotRegex(name, r"^CONFIG_(KSU|KERNELSU|SUSFS|BBG|BASEBAND_GUARD|FAKE_CONFIG|FAKE_DISABLE)(_|$)")

    def test_vendor_module_names(self):
        for path in CONFIGS:
            with self.subTest(config=path):
                prefix = 'CONFIG_DEBLOAT_VENDOR_MODULES="'
                line, = (s for s in path.read_text().splitlines() if s.startswith(prefix))
                self.assertTrue(line.endswith('"'))
                modules = line[len(prefix):-1].split(",")
                self.assertEqual(len(modules), 33)
                self.assertEqual(len(set(modules)), len(modules))
                for name in modules:
                    self.assertRegex(name, r"^[a-z0-9_]+$")
                    self.assertNotIn(name, {"kernelsu", "kernelsu.ko", "coresight", "rust_binder",
                                            "msm_kgsl", "camera", "oplusboot", "rmnet_wlan",
                                            "rmnet_core", "msm_drm", "cnss2", "oplus_chg_v2",
                                            "reboot_mode", "rfkill", "bootloader_log"})
                self.assertIn("oplus_network_tuning", modules)
                self.assertIn("oplus_networks_tuning", modules)


if __name__ == "__main__":
    unittest.main()
