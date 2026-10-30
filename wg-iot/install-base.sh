#!/bin/sh
set -eu
test "$(uname -r)" = 6.12.74
test -f /tmp/ac6-wg-install/bundle.tar.gz
test ! -e /etc/ac6-wg/wg.conf
umask 077
mkdir -p /root/ac6-wg-backup /etc/ac6-wg
for f in network firewall dhcp system; do cp "/etc/config/$f" "/root/ac6-wg-backup/$f"; done
cp /tmp/ac6-wg-install/bundle.tar.gz /tmp/ac6-wg-install/wg.conf /tmp/ac6-wg-install/settings /tmp/ac6-wg-install/ca.der /etc/ac6-wg/
cp /tmp/ac6-wg-install/ac6-wg.init /etc/init.d/ac6-wg
chmod 700 /etc/init.d/ac6-wg
chmod 600 /etc/ac6-wg/*
uci set network.wg_iot=interface
uci set network.wg_iot.proto='static'
uci set network.wg_iot.device='wg_iot'
uci set network.wg_iot.ipaddr='10.8.0.21/32'
uci set network.wg_iot.ip4table='51821'
uci set network.iot_vpn_default=route
uci set network.iot_vpn_default.interface='wg_iot'
uci set network.iot_vpn_default.target='0.0.0.0/0'
uci set network.iot_vpn_default.table='51821'
uci set network.iot_vpn_local=route
uci set network.iot_vpn_local.interface='lan'
uci set network.iot_vpn_local.target='192.168.51.0/24'
uci set network.iot_vpn_local.table='51821'
uci set network.iot_vpn_source=rule
uci set network.iot_vpn_source.src='10.8.0.21/32'
uci set network.iot_vpn_source.lookup='51821'
uci set network.iot_vpn_source.priority='11010'
uci set firewall.wg_iot=zone
uci set firewall.wg_iot.name='wg_iot'
uci set firewall.wg_iot.network='wg_iot'
uci set firewall.wg_iot.input='ACCEPT'
uci set firewall.wg_iot.output='ACCEPT'
uci set firewall.wg_iot.forward='REJECT'
uci set firewall.wg_iot.masq='1'
uci set firewall.wg_iot.mtu_fix='1'
uci -q delete system.ntp.server || true
uci add_list system.ntp.server='216.239.35.0'
uci add_list system.ntp.server='216.239.35.4'
uci commit network
uci commit firewall
uci commit system
ubus call network reload
/etc/init.d/firewall reload
/etc/init.d/sysntpd restart
/etc/init.d/ac6-wg enable
/etc/init.d/ac6-wg start
echo BASE_INSTALLED_VERIFY_HANDSHAKE_BEFORE_IOT
