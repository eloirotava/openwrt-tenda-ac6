#!/bin/sh
# Handler do netifd para o wl da Broadcom (wifi-device type 'broadcom') no
# Tenda AC6: configura o radio a partir do /etc/config/wireless e entrega a
# interface ao netifd (que a poe na bridge da rede).  O WPA2 e o eapd + nas
# de fabrica (/usr/lib/tenda), que leem a configuracao da nvram: aqui a
# libnvram.so de arquivo texto (/tmp/nvram.txt).  Um so eapd/nas atende
# todos os radios; cada radio deixa a sua parte em $NVDIR e o par e refeito.
# O wl.ko e carregado antes, pelo /etc/init.d/wl-tenda.

. /lib/netifd/netifd-wireless.sh

init_wireless_driver "$@"

NVDIR=/var/run/wl-tenda
TENDA=/usr/lib/tenda

drv_broadcom_init_device_config() {
	config_add_string ifname country
	config_add_int txpower
}

drv_broadcom_init_iface_config() {
	config_add_boolean hidden
}

drv_broadcom_init_vlan_config() {
	return
}

drv_broadcom_init_station_config() {
	return
}

drv_broadcom_cleanup() {
	return
}

# o netifd 25.12 nao mata os processos do handler e os daemons de fabrica
# podem ignorar SIGTERM (no R7000 o nas antigo e o novo disputavam o 4-way):
# mata pelo caminho do binario, espera ate 2 s e manda KILL
auth_stop() {
	local pids p n=0 dir
	dir=$(readlink -f $TENDA)		# o exe aponta para o caminho real
	for p in /proc/[0-9]*; do
		case "$(readlink $p/exe 2>/dev/null)" in
		$dir/eapd|$dir/nas) pids="$pids ${p#/proc/}" ;;
		esac
	done
	[ -n "$pids" ] || return 0
	kill $pids 2>/dev/null
	# o sleep do busybox nao aceita fracao: ate 2 s em passos de 1 s
	while [ $n -lt 2 ] && kill -0 $pids 2>/dev/null; do
		sleep 1; n=$((n + 1))
	done
	kill -9 $pids 2>/dev/null
	return 0
}

# refaz /tmp/nvram.txt com as partes dos radios com WPA e reinicia eapd + nas
# (o eapd primeiro: ele repassa eventos e EAPOL da bridge ao nas)
auth_restart() {
	local f ifs= br=br-lan
	lock $NVDIR.lock
	auth_stop
	for f in $NVDIR/*.nv; do
		[ -e "$f" ] || continue
		ifs="$ifs $(basename "$f" .nv)"
		br=$(sed -n 's/^#bridge=//p' "$f")
	done
	umask 077
	{
		echo "lan_ifname=${br:-br-lan}"
		echo "lan_ifnames=${ifs# }"
		cat $NVDIR/*.nv 2>/dev/null | grep -v '^#'
	} > /tmp/nvram.txt
	chmod 600 /tmp/nvram.txt		# tem as senhas WPA
	if [ -n "$ifs" ]; then
		(cd /tmp && LD_LIBRARY_PATH=$TENDA $TENDA/eapd >/dev/null 2>&1 &)
		sleep 1
		(cd /tmp && LD_LIBRARY_PATH=$TENDA $TENDA/nas >/dev/null 2>&1 &)
		# o nas se desacopla: so solta o lock quando ele ja existe, senao o
		# auth_stop do outro radio nao o ve e ficam dois nas no 4-way
		sleep 2
	fi
	lock -u $NVDIR.lock
}

port_fix() {
	local p=/sys/class/net/$1/brport n=0
	while [ $n -lt 15 ] && [ ! -d $p ]; do
		sleep 1; n=$((n + 1))
	done
	[ -d $p ] || return 0
	echo 0 > $p/hairpin_mode
	echo 0 > $p/multicast_to_unicast
}

# canal + htmode do UCI -> chanspec do wl
chanspec() {
	local ch=$1 ht=$2 band=$3
	case "$ht" in
	*80)	echo "$ch/80" ;;
	*40*)
		if [ "$band" = 2g ]; then
			[ "$ch" -le 7 ] && echo "${ch}l" || echo "${ch}u"
		else
			[ $(( (ch / 4) % 2 )) = 1 ] && echo "${ch}l" || echo "${ch}u"
		fi ;;
	*)	echo "$ch" ;;
	esac
}

VIF=; BRIDGE=
setup_vif() {
	[ -z "$VIF" ] || { wireless_setup_vif_failed ONLY_ONE_AP_PER_RADIO; return; }
	VIF=$1
	BRIDGE=$network_bridge
	json_select config
	json_get_vars ssid encryption key hidden
	json_select ..
}

drv_broadcom_setup() {
	local ifname country txpower channel htmode band W nv
	local ssid encryption key hidden

	json_select config
	json_get_vars ifname country txpower channel htmode band
	json_select ..
	W="wl -i $ifname"
	[ -d "/sys/class/net/$ifname" ] || { wireless_setup_failed NO_IFACE; return; }

	for_each_interface "ap" setup_vif
	[ -n "$VIF" ] || { wireless_setup_failed NO_INTERFACES; return; }
	[ -z "$channel" ] || [ "$channel" = auto ] && channel=$([ "$band" = 5g ] && echo 36 || echo 6)

	mkdir -p $NVDIR
	nv=$NVDIR/$ifname.nv
	# o netifd configura os radios em paralelo; ioctls simultaneos nas duas
	# instancias do wl (nucleo com estado compartilhado) travavam o SoC
	# (reset pelo watchdog, sem oops): um radio por vez
	lock $NVDIR.cfg
	$W down
	# pktc e amsdu ja saem desligados do attach (panic/RX emperrado na casca)
	$W ap 1
	$W infra 1
	$W auth 0
	[ -n "$country" ] && $W country "${country%%/*}" >/dev/null 2>&1
	# a tabela de regulamentacao do wl de fabrica recusa larguras conforme o
	# pais (BR: ate 40 MHz no 5 GHz): cai para 40 e depois 20 MHz
	$W chanspec "$(chanspec "$channel" "$htmode" "$band")" 2>/dev/null ||
	$W chanspec "$(chanspec "$channel" HT40 "$band")" 2>/dev/null ||
	$W chanspec "$channel" ||
	logger -t broadcom.sh "$ifname: canal $channel recusado pelo driver"
	[ -n "$txpower" ] && $W txpwr1 -o -d "$txpower"
	$W closed "${hidden:-0}"
	case "$encryption" in
	psk2*)
		[ ${#key} -ge 8 ] || { lock -u $NVDIR.cfg; wireless_setup_vif_failed INVALID_WPA_PSK; return; }
		$W wsec 4; $W wpa_auth 128; $W eap 1 ;;
	none|"")
		$W wsec 0; $W wpa_auth 0; $W eap 0 ;;
	*)	lock -u $NVDIR.cfg; wireless_setup_vif_failed UNSUPPORTED_ENCRYPTION; return ;;
	esac
	$W up
	# o 5 GHz (d11 do SoC) as vezes sobe surdo (beacon sai, RX = 0) no 1o up
	# depois do boot; um down/up destrava
	$W down
	$W up
	$W ssid "$ssid"
	lock -u $NVDIR.cfg
	ip link set "$ifname" up
	wireless_add_vif "$VIF" "$ifname"

	if [ "$encryption" != none ] && [ -n "$encryption" ]; then
		cat > "$nv" <<-EOT
		#bridge=${BRIDGE:-br-lan}
		${ifname}_ifname=$ifname
		${ifname}_unit=${ifname#wl}
		${ifname}_hwaddr=$(cat /sys/class/net/$ifname/address)
		${ifname}_mode=ap
		${ifname}_infra=1
		${ifname}_radio=1
		${ifname}_bss_enabled=1
		${ifname}_ssid=$ssid
		${ifname}_akm=psk2
		${ifname}_crypto=aes
		${ifname}_wpa_psk=$key
		${ifname}_auth=0
		${ifname}_auth_mode=none
		${ifname}_wep=disabled
		${ifname}_preauth=0
		${ifname}_wpa_gtk_rekey=3600
		${ifname}_net_reauth=36000
		${ifname}_wps_mode=disabled
		EOT
		chmod 600 "$nv"
	else
		rm -f "$nv"
	fi
	wireless_set_up
	# o netifd poe o wl na bridge depois do setup, com hairpin_mode e
	# multicast_to_unicast ligados; com hairpin os eventos do driver nao
	# chegam ao eapd e o nas nunca comeca o 4-way.  Espera a porta, desliga
	# os dois e so entao (re)inicia eapd + nas
	(port_fix "$ifname"; auth_restart) >/dev/null 2>&1 </dev/null &
}

drv_broadcom_teardown() {
	local ifname
	json_select config
	json_get_vars ifname
	json_select ..
	rm -f "$NVDIR/$ifname.nv"
	auth_restart
	[ -d "/sys/class/net/$ifname" ] || return 0
	mkdir -p $NVDIR
	lock $NVDIR.cfg
	wl -i "$ifname" down
	lock -u $NVDIR.cfg
	ip link set "$ifname" down
}

add_driver broadcom
