include $(TOPDIR)/rules.mk

PKG_NAME:=wlctl
PKG_RELEASE:=1
PKG_LICENSE:=GPL-2.0

include $(INCLUDE_DIR)/package.mk

define Package/wlctl
  SECTION:=net
  CATEGORY:=Network
  TITLE:=Subconjunto do utilitario wl (Broadcom) para o handler do netifd
  DEPENDS:=+kmod-wl-tenda
endef

define Package/wlctl/description
  "wl -i <if> <comando>" com so os comandos do /lib/netifd/wireless/broadcom.sh
  (up/down, ap, ssid, chanspec, wsec/wpa_auth...), direto nos ioctls do wl.
  Substitui o wl de fabrica (750 KB) na flash de 8 MB do Tenda AC6.
endef

define Build/Prepare
	mkdir -p $(PKG_BUILD_DIR)
	$(CP) ./src/* $(PKG_BUILD_DIR)/
endef

define Build/Compile
	$(TARGET_CC) $(TARGET_CFLAGS) $(TARGET_LDFLAGS) -Wall \
		-o $(PKG_BUILD_DIR)/wl $(PKG_BUILD_DIR)/wlctl.c
endef

define Package/wlctl/install
	$(INSTALL_DIR) $(1)/usr/sbin
	$(INSTALL_BIN) $(PKG_BUILD_DIR)/wl $(1)/usr/sbin/wl
endef

$(eval $(call BuildPackage,wlctl))
