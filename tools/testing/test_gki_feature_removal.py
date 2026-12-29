#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Check the current GKI tree independently of historical release records."""
from pathlib import Path
import unittest


COMMON = Path(__file__).resolve().parents[2] / "kernel_platform/common"


class GkiFeatureRemoval(unittest.TestCase):
    def test_driver_and_filesystem_sources_removed(self):
        for path in ("drivers/kernelsu", "KernelSU", "fs/susfs.c",
                     "include/linux/susfs.h", "include/linux/susfs_def.h"):
            with self.subTest(path=path):
                self.assertFalse((COMMON / path).exists() or (COMMON / path).is_symlink())

    def test_no_build_wiring(self):
        for path in ("arch/arm64/configs/gki_defconfig", "drivers/Kconfig",
                     "drivers/Makefile", "fs/Kconfig", "fs/Makefile"):
            with self.subTest(path=path):
                self.assertNotRegex((COMMON / path).read_text(),
                                    r"(?i)kernelsu|susfs|baseband[_ -]?guard|\bCONFIG_(?:KSU|BBG)(?:_|\b)")


if __name__ == "__main__":
    unittest.main()
