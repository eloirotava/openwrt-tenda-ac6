#!/bin/sh
# Wi-Fi unico Lab513 sai so pelo WG (rede iot 192.168.52.0/24).
# Portas LAN (192.168.51.0/24) continuam saindo pela WAN.
set -eu
now=$(date +%s)
latest=$(/tmp/ac6-wg/bin/wg show wg_iot latest-handshakes | awk '{print $2}')
test -n "$latest" && test "$latest" -gt 0 && test "$((now-latest))" -lt 180
ping -c 3 -W 3 -I 10.8.0.21 10.8.0.1
iface=$(uci show wireless | sed -n "s/^wireless\.\([^.]*\)\.ssid='Lab513'$/\1/p" | head -1)
test -n "$iface"
cp /etc/config/wireless /root/ac6-wg-backup/wireless
uci set network.iot=interface
# o broadcom.sh (wl + eapd/nas) trabalha com bridge: sem uma, o wl0 fica na br-lan
uci set network.br_iot=device
uci set network.br_iot.name='br-iot'
uci set network.br_iot.type='bridge'
uci set network.br_iot.bridge_empty='1'
uci set network.iot.device='br-iot'
uci set network.iot.proto='static'
uci set network.iot.ipaddr='192.168.52.1/24'
uci set network.iot_net_local=rule
uci set network.iot_net_local.dest='192.168.52.0/24'
uci set network.iot_net_local.lookup='main'
uci set network.iot_net_local.priority='10900'
uci set network.iot_net_vpn=rule
uci set network.iot_net_vpn.in='iot'
uci set network.iot_net_vpn.src='192.168.52.0/24'
uci set network.iot_net_vpn.lookup='51821'
uci set network.iot_net_vpn.priority='11000'
uci set network.iot_net_route=route
uci set network.iot_net_route.interface='iot'
uci set network.iot_net_route.target='192.168.52.0/24'
uci set network.iot_net_route.table='51821'
uci set "wireless.$iface.network=iot"
# compatibilidade IoT (Tuya/cameras): 20 MHz, WPA2-AES puro, sem PMF,
# sem derrubar cliente de sinal fraco/economia de energia
radio=$(uci get wireless.$iface.device)
uci set "wireless.$radio.htmode=HT20"
uci set "wireless.$iface.encryption=psk2+ccmp"
uci set "wireless.$iface.ieee80211w=0"
uci set "wireless.$iface.disassoc_low_ack=0"
uci set dhcp.iot=dhcp
uci set dhcp.iot.interface='iot'
uci set dhcp.iot.start='100'
uci set dhcp.iot.limit='150'
uci set dhcp.iot.leasetime='12h'
# DNS publico; o trafego dele ja vai pelo tunel
uci -q delete dhcp.iot.dhcp_option || true
uci add_list dhcp.iot.dhcp_option='6,1.1.1.1,9.9.9.9'
uci set firewall.iot=zone
uci set firewall.iot.name='iot'
uci set firewall.iot.network='iot'
uci set firewall.iot.input='REJECT'
uci set firewall.iot.output='ACCEPT'
uci set firewall.iot.forward='REJECT'
uci set firewall.iot_dhcp=rule
uci set firewall.iot_dhcp.name='iot-dhcp'
uci set firewall.iot_dhcp.src='iot'
uci set firewall.iot_dhcp.proto='udp'
uci set firewall.iot_dhcp.dest_port='67'
uci set firewall.iot_dhcp.target='ACCEPT'
# unico caminho: iot -> wg_iot (sem iot -> wan: se o tunel cair, nao vaza)
uci set firewall.iot_to_wg=forwarding
uci set firewall.iot_to_wg.src='iot'
uci set firewall.iot_to_wg.dest='wg_iot'
uci commit network
uci commit firewall
uci commit dhcp
uci commit wireless
ubus call network reload
/etc/init.d/firewall reload
/etc/init.d/dnsmasq restart
wifi down; sleep 3; wifi up
echo WIFI_IOT_VIA_WG_ENABLED
