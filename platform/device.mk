# RAM-only bring-up; deliberately no flashable TRX/sysupgrade image.
define Device/tenda_ac6-v1
  DEVICE_VENDOR := Tenda
  DEVICE_MODEL := AC6
  DEVICE_VARIANT := v1 clean bring-up
  DEVICE_DTS := bcm53573-tenda-ac6-v1
  DEVICE_PACKAGES := -kmod-b43 -wpad-basic-mbedtls -kmod-gpio-button-hotplug -kmod-leds-gpio -osafeloader -oseama -otrx -nvram
  KERNEL_INITRAMFS_SUFFIX := .lzma
  KERNEL_INITRAMFS := kernel-bin | append-dtb | lzma-d16
  FILESYSTEMS :=
  IMAGES :=
endef
TARGET_DEVICES += tenda_ac6-v1
