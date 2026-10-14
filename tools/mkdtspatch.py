"""Gera o patch de kernel que adiciona o DTS do AC6 (dts/ -> patches/kernel/)."""
import os

r = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..") + "/"
dts = open(r + "dts/bcm47189-tenda-ac6-v1.dts").read().splitlines()
out = """From: Developer <dev@localhost>
Subject: [PATCH] ARM: dts: BCM53573: Add Tenda AC6 v1

BCM47189 with 64 MB RAM, 8 MB SPI flash, BCM53125 switch and a BCM43217
2.4 GHz radio on PCIe.  Based on the Tenda AC9 DT.

Signed-off-by: Developer <dev@localhost>
---

--- a/arch/arm/boot/dts/broadcom/Makefile
+++ b/arch/arm/boot/dts/broadcom/Makefile
@@ -96,6 +96,7 @@
 dtb-$(CONFIG_ARCH_BCM_53573) += \\
 	bcm47189-luxul-xap-1440.dtb \\
 	bcm47189-luxul-xap-810.dtb \\
+	bcm47189-tenda-ac6-v1.dtb \\
 	bcm47189-tenda-ac9.dtb \\
 	bcm947189acdbmr.dtb
 dtb-$(CONFIG_ARCH_BCM_CYGNUS) += \\
"""
out += "--- /dev/null\n+++ b/arch/arm/boot/dts/broadcom/bcm47189-tenda-ac6-v1.dts\n"
out += "@@ -0,0 +1,%d @@\n" % len(dts)
out += "".join("+" + l + "\n" for l in dts)
os.makedirs(r + "patches/kernel", exist_ok=True)
open(r + "patches/kernel/311-ARM-dts-BCM53573-Add-Tenda-AC6-v1.patch", "w").write(out)
