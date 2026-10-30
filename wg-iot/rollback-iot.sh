#!/bin/sh
set -eu
test -f /root/ac6-wg-backup/network
/etc/init.d/ac6-wg stop || true
/etc/init.d/ac6-wg disable
for f in network firewall dhcp system wireless; do if [ -f "/root/ac6-wg-backup/$f" ]; then cp "/root/ac6-wg-backup/$f" "/etc/config/$f"; fi; done
wifi reload
ubus call network reload
/etc/init.d/firewall reload
/etc/init.d/dnsmasq restart
/etc/init.d/odhcpd restart
echo PRE_VPN_NETWORK_RESTORED
