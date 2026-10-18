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

# cada wifi-iface "ap" do radio vira um BSS: o 1o na interface primaria
# (wlN), os demais em wlN.1, wlN.2... (MBSS, como no r7000-wl)
NVIF=0
setup_vif() {
	local ssid encryption key hidden
	json_select config
	json_get_vars ssid encryption key hidden
	json_select ..
	eval "VIF_$NVIF=\$1 SSID_$NVIF=\$ssid ENC_$NVIF=\$encryption"
	eval "KEY_$NVIF=\$key HID_$NVIF=\${hidden:-0} BR_$NVIF=\$network_bridge"
	NVIF=$((NVIF + 1))
}

# MAC do BSS n: primaria com o bit de administracao local e +n no fim
bss_mac() {
	local n=$2 IFS=:
	set -- $1
	printf '%02x:%s:%s:%s:%s:%02x\n' $(( 0x$1 | 2 )) $2 $3 $4 $5 $(( (0x$6 + n) & 255 ))
}

# cripto de um BSS (na interface dele)
bss_sec() {
	local W="wl -i $1"
	$W closed "$3"
	case "$2" in
	psk2*)	$W wsec 4; $W wpa_auth 128; $W eap 1 ;;
	*)	$W wsec 0; $W wpa_auth 0; $W eap 0 ;;
	esac
}

# parte da nvram do eapd/nas de um BSS com WPA2 (prefixo wlN_ ou wlN.n_)
bss_nv() {
	local ifn=$1 ssid=$2 key=$3 br=$4
	umask 077
	cat > "$NVDIR/$ifn.nv" <<-EOT
	#bridge=${br:-br-lan}
	${ifn}_ifname=$ifn
	${ifn}_unit=${ifn#wl}
	${ifn}_hwaddr=$(cat /sys/class/net/$ifn/address)
	${ifn}_mode=ap
	${ifn}_infra=1
	${ifn}_radio=1
	${ifn}_bss_enabled=1
	${ifn}_ssid=$ssid
	${ifn}_akm=psk2
	${ifn}_crypto=aes
	${ifn}_wpa_psk=$key
	${ifn}_auth=0
	${ifn}_auth_mode=none
	${ifn}_wep=disabled
	${ifn}_preauth=0
	${ifn}_wpa_gtk_rekey=3600
	${ifn}_net_reauth=36000
	${ifn}_wps_mode=disabled
	EOT
}

# BSS extras que o setup anterior deixou (lista em $NVDIR/<if>.bss): o wl
# nao libera o bsscfg no down (a netdev fica), entao sai da bridge
bss_down() {
	local ifname=$1 n
	for n in $(cat "$NVDIR/$ifname.bss" 2>/dev/null); do
		rm -f "$NVDIR/$ifname.$n.nv"
		wl -i "$ifname" bss -C "$n" down 2>/dev/null
		ip link set "$ifname.$n" down 2>/dev/null
		ip link set "$ifname.$n" nomaster 2>/dev/null
	done
	rm -f "$NVDIR/$ifname.bss"
}

drv_broadcom_setup() {
	local ifname country txpower channel htmode band W i n vif ifn ok
	local ssid enc key hidden br mac t ifs=

	json_select config
	json_get_vars ifname country txpower channel htmode band
	json_select ..
	W="wl -i $ifname"
	[ -d "/sys/class/net/$ifname" ] || { wireless_setup_failed NO_IFACE; return; }

	for_each_interface "ap" setup_vif
	[ "$NVIF" -gt 0 ] || { wireless_setup_failed NO_INTERFACES; return; }
	[ "$NVIF" -le 4 ] || { wireless_setup_failed TOO_MANY_INTERFACES; return; }
	[ -z "$channel" ] || [ "$channel" = auto ] && channel=$([ "$band" = 5g ] && echo 36 || echo 6)

	mkdir -p $NVDIR
	# o netifd configura os radios em paralelo; ioctls simultaneos nas duas
	# instancias do wl travavam o SoC: um radio por vez
	lock $NVDIR.cfg
	bss_down "$ifname"
	rm -f "$NVDIR/$ifname.nv"
	$W down
	# pktc e amsdu ja saem desligados do attach (panic/RX emperrado na casca)
	$W ap 1
	$W infra 1
	$W auth 0
	$W mbss $([ "$NVIF" -gt 1 ] && echo 1 || echo 0)
	[ -n "$country" ] && $W country "${country%%/*}" >/dev/null 2>&1
	# a tabela de regulamentacao do wl de fabrica recusa larguras conforme o
	# pais (BR: ate 40 MHz no 5 GHz): cai para 40 e depois 20 MHz
	$W chanspec "$(chanspec "$channel" "$htmode" "$band")" 2>/dev/null ||
	$W chanspec "$(chanspec "$channel" HT40 "$band")" 2>/dev/null ||
	$W chanspec "$channel" ||
	logger -t broadcom.sh "$ifname: canal $channel recusado pelo driver"
	[ -n "$txpower" ] && $W txpwr1 -o -d "$txpower"

	# fase 1, radio em down: BSS extras criados e com MAC proprio (o wl so
	# aceita cur_etheraddr com o radio inteiro em down; sem isso o BSS herda
	# o BSSID da primaria).  OK_<i>=1 marca os que seguem para a fase 2
	i=0
	while [ $i -lt "$NVIF" ]; do
		eval "ssid=\$SSID_$i enc=\$ENC_$i key=\$KEY_$i hidden=\$HID_$i"
		case "$enc" in
		psk2*)	[ ${#key} -ge 8 ] || { wireless_setup_vif_failed INVALID_WPA_PSK; i=$((i + 1)); continue; } ;;
		none|"")	;;
		*)	wireless_setup_vif_failed UNSUPPORTED_ENCRYPTION; i=$((i + 1)); continue ;;
		esac
		if [ $i = 0 ]; then
			bss_sec "$ifname" "$enc" "$hidden"
		else
			n=$i; ifn=$ifname.$n
			# ssid -C cria o bsscfg e a netdev wlN.n (registrada num work)
			$W ssid -C "$n" "$ssid"
			t=0
			while [ ! -d "/sys/class/net/$ifn" ] && [ $t -lt 5 ]; do
				sleep 1; t=$((t + 1))
			done
			[ -d "/sys/class/net/$ifn" ] || { wireless_setup_vif_failed NO_BSS_IFACE; i=$((i + 1)); continue; }
			echo "$n" >> "$NVDIR/$ifname.bss"
			# o set_mac da casca grava o cur_etheraddr do bsscfg desta netdev
			mac=$(bss_mac "$(cat "/sys/class/net/$ifname/address")" "$n")
			ip link set "$ifn" address "$mac" ||
				{ wireless_setup_vif_failed BSS_MAC; i=$((i + 1)); continue; }
			bss_sec "$ifn" "$enc" "$hidden"
		fi
		eval "OK_$i=1"
		i=$((i + 1))
	done

	# fase 2: radio no ar.  O 5 GHz (d11 do SoC) as vezes sobe surdo (beacon
	# sai, RX = 0) no 1o up depois do boot; um down/up destrava
	$W up
	$W down
	$W up
	i=0
	while [ $i -lt "$NVIF" ]; do
		eval "ok=\$OK_$i vif=\$VIF_$i ssid=\$SSID_$i enc=\$ENC_$i key=\$KEY_$i br=\$BR_$i"
		[ "$ok" = 1 ] || { i=$((i + 1)); continue; }
		if [ $i = 0 ]; then
			ifn=$ifname
			$W ssid "$ssid"
		else
			ifn=$ifname.$i
			$W bss -C "$i" up
		fi
		ip link set "$ifn" up
		wireless_add_vif "$vif" "$ifn"
		case "$enc" in psk2*) bss_nv "$ifn" "$ssid" "$key" "$br" ;; esac
		ifs="$ifs $ifn"
		i=$((i + 1))
	done
	lock -u $NVDIR.cfg
	wireless_set_up
	# o netifd poe cada BSS na bridge depois do setup, com hairpin_mode e
	# multicast_to_unicast ligados; com hairpin os eventos do driver nao
	# chegam ao eapd e o nas nunca comeca o 4-way.  Espera as portas,
	# desliga os dois e so entao (re)inicia eapd + nas
	(for ifn in $ifs; do port_fix "$ifn"; done; auth_restart) >/dev/null 2>&1 </dev/null &
}

drv_broadcom_teardown() {
	local ifname
	json_select config
	json_get_vars ifname
	json_select ..
	mkdir -p $NVDIR
	lock $NVDIR.cfg
	rm -f "$NVDIR/$ifname.nv"
	bss_down "$ifname"
	[ -d "/sys/class/net/$ifname" ] && wl -i "$ifname" down
	lock -u $NVDIR.cfg
	ip link set "$ifname" down 2>/dev/null
	auth_restart
}

add_driver broadcom
