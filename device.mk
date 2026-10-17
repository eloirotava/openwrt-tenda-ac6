
define Device/tenda_ac6-v1
  DEVICE_VENDOR := Tenda
  DEVICE_MODEL := AC6
  DEVICE_VARIANT := v1
  DEVICE_PACKAGES := kmod-wl-tenda
  IMAGE_SIZE := 7744k
  IMAGES := trx
  IMAGE/trx := append-rootfs | trx-serial | check-size
endef
TARGET_DEVICES += tenda_ac6-v1
