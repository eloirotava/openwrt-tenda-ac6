#!/usr/bin/env python3
"""Reject a build config that re-enables Wi-Fi or flash rootfs images."""
from pathlib import Path
import sys

s=Path(sys.argv[1]).read_text().splitlines()
enabled={line.split("=",1)[0]:line.split("=",1)[1] for line in s if line.startswith("CONFIG_")}
for name in ["CONFIG_TARGET_bcm53xx","CONFIG_TARGET_bcm53xx_generic",
             "CONFIG_TARGET_bcm53xx_generic_DEVICE_tenda_ac6-v1","CONFIG_TARGET_ROOTFS_INITRAMFS"]:
    if enabled.get(name)!="y":raise SystemExit("missing target option: "+name)
for name,value in enabled.items():
    if value not in ("y","m"):continue
    if name in {"CONFIG_TARGET_ROOTFS_SQUASHFS","CONFIG_TARGET_ROOTFS_EXT4FS",
                "CONFIG_PACKAGE_dnsmasq","CONFIG_PACKAGE_odhcpd-ipv6only","CONFIG_PACKAGE_mtd"}:
        raise SystemExit("unexpected package/image option: "+name)
    if name.startswith(("CONFIG_PACKAGE_kmod-b43","CONFIG_PACKAGE_kmod-brcm",
                        "CONFIG_PACKAGE_kmod-wl","CONFIG_PACKAGE_wpad",
                        "CONFIG_PACKAGE_wifi-scripts")):
        raise SystemExit("Wi-Fi package enabled: "+name)
print("PASS: AC6 RAM-only config, no Wi-Fi or DHCP server packages")
