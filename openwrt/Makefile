# Symlink this directory into an existing OpenWrt SDK package directory.
SIP_SOURCE_DIR:=$(abspath $(realpath $(dir $(lastword $(MAKEFILE_LIST))))/..)
include $(TOPDIR)/rules.mk

PKG_NAME:=e5-sip-gateway
PKG_VERSION:=0.4.0
PKG_RELEASE:=26
PKG_LICENSE:=GPL-3.0-only
PKG_LICENSE_FILES:=LICENSE
PKG_MAINTAINER:=minikano <kanoqwq@qq.com>
PKG_BUILD_DEPENDS:=golang/host
PKG_BUILD_PARALLEL:=1
GO_PKG:=github.com/kanoqwq/e5-sip-gateway
GO_PKG_BUILD_PKG:=$(GO_PKG)/cmd/e5-sip-gateway

include $(INCLUDE_DIR)/package.mk
include $(TOPDIR)/feeds/packages/lang/golang/golang-package.mk

# golang-package.mk supplies CGO_ENABLED=1 and external linking by default.
# This gateway, including its raw ALSA helpers, has no cgo dependencies.
GO_PKG_TARGET_VARS:=$(filter-out CGO_ENABLED=1,$(GO_PKG_TARGET_VARS)) CGO_ENABLED=0
GO_PKG_DEFAULT_LDFLAGS:=-linkmode internal

define Package/e5-sip-gateway
  SECTION:=net
  CATEGORY:=Network
  TITLE:=E5, Pro and MU300 cellular SIP gateway and LuCI panel
  URL:=https://github.com/kanoqwq/e5-sip-gateway
  # E5 uses its existing native voice service and its ALSA/DBus dependencies;
  # Pro uses plugin-owned DSP modules and direct ALSA, not that E5 service.
  DEPENDS:=@aarch64 +luci-base +rpcd +jsonfilter +python3-light
endef

define Build/Prepare
	$(INSTALL_DIR) $(PKG_BUILD_DIR)
	$(CP) $(SIP_SOURCE_DIR)/go.mod $(SIP_SOURCE_DIR)/go.sum $(SIP_SOURCE_DIR)/LICENSE $(PKG_BUILD_DIR)/
	$(CP) $(SIP_SOURCE_DIR)/vendor $(PKG_BUILD_DIR)/
	$(CP) $(SIP_SOURCE_DIR)/cmd $(SIP_SOURCE_DIR)/internal $(SIP_SOURCE_DIR)/tools $(SIP_SOURCE_DIR)/po $(PKG_BUILD_DIR)/
	$(CP) $(SIP_SOURCE_DIR)/openwrt/root $(PKG_BUILD_DIR)/root
	python3 $(PKG_BUILD_DIR)/tools/frontend_assets.py $(PKG_BUILD_DIR)/root
	find $(PKG_BUILD_DIR)/root -type d -name __pycache__ -prune -exec rm -rf {} \;
endef

define Build/Compile
	$(call GoPackage/Build/Compile)
	python3 $(PKG_BUILD_DIR)/tools/catalog.py $(PKG_BUILD_DIR)/e5-sip.zh-cn.lmo
	python3 $(PKG_BUILD_DIR)/tools/catalog.py $(PKG_BUILD_DIR)/e5-sip.en.lmo --language en
	python3 $(PKG_BUILD_DIR)/tools/catalog.py $(PKG_BUILD_DIR)/e5-sip.tr.lmo --language tr
	python3 $(PKG_BUILD_DIR)/tools/vendor-notices.py $(PKG_BUILD_DIR)/THIRD-PARTY-NOTICES
endef

define Package/e5-sip-gateway/conffiles
/etc/e5-sip/
endef

define Package/e5-sip-gateway/install
	$(INSTALL_DIR) $(1)
	$(CP) $(PKG_BUILD_DIR)/root/* $(1)/
	$(INSTALL_DIR) $(1)/usr/sbin $(1)/usr/lib/lua/luci/i18n $(1)/etc/e5-sip
	$(INSTALL_BIN) $(GO_PKG_BUILD_BIN_DIR)/e5-sip-gateway $(1)/usr/sbin/
	$(INSTALL_BIN) $(PKG_BUILD_DIR)/root/etc/init.d/e5-sip-gateway $(1)/etc/init.d/
	$(INSTALL_BIN) $(PKG_BUILD_DIR)/root/usr/libexec/rpcd/e5-sip $(1)/usr/libexec/rpcd/
	$(INSTALL_BIN) $(PKG_BUILD_DIR)/root/www/cgi-bin/e5-sip-provision $(1)/www/cgi-bin/
	$(INSTALL_BIN) $(PKG_BUILD_DIR)/root/www/cgi-bin/e5-sip-api $(1)/www/cgi-bin/
	$(INSTALL_DIR) $(1)/etc/uci-defaults
	$(INSTALL_BIN) $(PKG_BUILD_DIR)/root/etc/uci-defaults/95-e5-sip-i18n $(1)/etc/uci-defaults/
	$(INSTALL_DATA) $(PKG_BUILD_DIR)/e5-sip.zh-cn.lmo $(PKG_BUILD_DIR)/e5-sip.tr.lmo $(1)/usr/lib/lua/luci/i18n/
	$(INSTALL_DIR) $(1)/usr/share/e5-sip/licenses
	$(INSTALL_DATA) $(PKG_BUILD_DIR)/THIRD-PARTY-NOTICES $(1)/usr/share/e5-sip/licenses/THIRD-PARTY-NOTICES
	$(INSTALL_DATA) $(PKG_BUILD_DIR)/vendor/github.com/skip2/go-qrcode/LICENSE $(1)/usr/share/e5-sip/licenses/go-qrcode-LICENSE
	chmod 0700 $(1)/etc/e5-sip
	chmod 0755 $(1)/www/cgi-bin/e5-sip-notifications
endef

define Package/e5-sip-gateway/postinst
#!/bin/sh
[ -n "$${IPKG_INSTROOT}" ] && exit 0
/usr/sbin/e5-sip-gateway init || exit 1
/bin/sh /etc/uci-defaults/95-e5-sip-i18n || exit 1
/etc/init.d/e5-sip-gateway enable
/etc/init.d/rpcd reload
exit 0
endef

$(eval $(call BuildPackage,e5-sip-gateway))
