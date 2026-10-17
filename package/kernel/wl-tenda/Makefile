include $(TOPDIR)/rules.mk
include $(INCLUDE_DIR)/kernel.mk

PKG_NAME:=wl-tenda
PKG_VERSION:=9.10.178.27
PKG_RELEASE:=1

include $(INCLUDE_DIR)/package.mk

define KernelPackage/wl-tenda
  SUBMENU:=Wireless Drivers
  TITLE:=Broadcom wl 9.10 (BCM53573 + BCM43217) com o nucleo de fabrica do Tenda AC6
  DEPENDS:=@TARGET_bcm53xx
  FILES:=$(PKG_BUILD_DIR)/wl.ko
endef

define KernelPackage/wl-tenda/description
  Driver wl da Broadcom do Tenda AC6 v1: 5 GHz pelo core d11 do SoC (bcma)
  e 2.4 GHz pelo BCM43217 (PCIe).  A arvore Broadcom (src/brcm) e o nucleo
  (src/core/wl_core.o) sao preparados fora daqui por scripts/fetch-brcm.sh
  e scripts/prep-core.sh a partir do wl.ko de fabrica.  Carregado pelo
  /etc/init.d/wl-tenda (protecao contra boot-loop), nao no boot do kmod.
endef

define Build/Prepare
	mkdir -p $(PKG_BUILD_DIR)
	$(CP) ./src/* $(PKG_BUILD_DIR)/
	test -f $(PKG_BUILD_DIR)/core/wl_core.o || \
		{ echo "falta src/core/wl_core.o (rode scripts/prep-core.sh)"; false; }
endef

define Build/Compile
	$(KERNEL_MAKE) M=$(PKG_BUILD_DIR) modules
endef

$(eval $(call KernelPackage,wl-tenda))
