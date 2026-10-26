#!/usr/bin/env python3
"""Apply this project's new board support to the pinned pristine OpenWrt."""
import argparse
from pathlib import Path
import shutil
import subprocess

ROOT=Path(__file__).resolve().parents[1]
PIN="d266501ad6188cce279a487b1ce61f4f327cd496"

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("tree",type=Path)
    a=p.parse_args()
    tree=a.tree.resolve()
    head=subprocess.check_output(["git","-C",str(tree),"rev-parse","HEAD"],text=True).strip()
    if head!=PIN: p.error("OpenWrt commit differs from the pinned base")
    # Refuse a dirty tracked source tree; generated .config/build dirs are ignored.
    dirty=subprocess.check_output(["git","-C",str(tree),"status","--porcelain","--untracked-files=no"],text=True)
    if dirty: p.error("tracked OpenWrt source has changes; use a pristine checkout")
    image=tree/"target/linux/bcm53xx/image/Makefile"
    old=image.read_text()
    anchor="$(eval $(call BuildImage))"
    if old.count(anchor)!=1: p.error("unexpected image Makefile")
    new=old.replace(anchor,(ROOT/"platform/device.mk").read_text()+"\n"+anchor)
    target=tree/"target/linux/bcm53xx/files/arch/arm/boot/dts/broadcom"
    if (target/"bcm53573-tenda-ac6-v1.dts").exists():p.error("board file already exists")
    patch_src=ROOT/"platform/patches/100-ac6-new-dtb.patch"
    if not patch_src.is_file():p.error("missing new DTB registration patch")
    target.mkdir(parents=True,exist_ok=True)
    shutil.copyfile(ROOT/"platform/bcm53573-tenda-ac6-v1.dts",target/"bcm53573-tenda-ac6-v1.dts")
    shutil.copyfile(patch_src,tree/"target/linux/bcm53xx/patches-6.12/100-ac6-new-dtb.patch")
    image.write_text(new)
    shutil.copytree(ROOT/"platform/files",tree/"files",dirs_exist_ok=True)
    (tree/"files/usr/sbin/ac6-platform-report").chmod(0o755)
    shutil.copyfile(ROOT/"platform/config.seed",tree/".config")
    print("Applied fresh AC6 board support. Run make defconfig, then inspect .config.")

if __name__=="__main__": main()
