#!/bin/sh
# Handler do netifd para o wl da Broadcom (wifi-device type 'broadcom') no
# Tenda AC6.  O WPA2 e o eapd + nas de fabrica (/usr/lib/tenda), que leem a
# configuracao da nvram: aqui a libnvram.so de arquivo texto (/tmp/nvram.txt).
# O wl.ko e carregado antes, pelo /etc/init.d/wl-tenda.
#
# Reconfigurar um radio com o outro ativo trava o SoC (reset pelo watchdog,
# sem oops); derrubar os dois, configurar os dois e subir os dois nao.  Por
# isso o setup/teardown de cada radio so registra o que ele quer
# ($NVDIR/<if>.cfg) e agenda uma aplicacao unica (apply_all) para todos.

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
# podem ignorar SIGTERM: mata pelo caminho real do binario, espera ate 2 s
# e manda KILL
auth_stop() {
	local pids p n=0 dir
	dir=$(readlink -f $TENDA)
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

# /tmp/nvram.txt com as partes dos BSS com WPA2 ($NVDIR/*.nv) e eapd + nas
# (o eapd primeiro: ele repassa eventos e EAPOL da bridge ao nas)
auth_start() {
	local f ifs= br=br-lan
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
	[ -n "$ifs" ] || return 0
	(cd /tmp && LD_LIBRARY_PATH=$TENDA $TENDA/eapd >/dev/null 2>&1 &)
	sleep 1
	(cd /tmp && LD_LIBRARY_PATH=$TENDA $TENDA/nas >/dev/null 2>&1 &)
	sleep 2
}

# o netifd poe cada BSS na bridge com hairpin_mode e multicast_to_unicast
# ligados; com hairpin os eventos do driver nao chegam ao eapd e o nas nunca
# comeca o 4-way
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

# BSS extras de um radio (lista em $NVDIR/<if>.bss): o wl nao libera o
# bsscfg no down (a netdev fica), entao saem da bridge
bss_down() {
	local ifname=$1 n
	for n in $(cat "$NVDIR/$ifname.bss" 2>/dev/null); do
		wl -i "$ifname" bss -C "$n" down 2>/dev/null
		ip link set "$ifname.$n" down 2>/dev/null
		ip link set "$ifname.$n" nomaster 2>/dev/null
	done
	rm -f "$NVDIR/$ifname.bss"
}

# fase 1 de um radio, com TODOS os radios em down: parametros do radio e
# BSS extras criados, com MAC proprio (cur_etheraddr so com o radio em down)
# e cripto.  Lista os BSS prontos em $NVDIR/<if>.ok ("indice ifname")
radio_config() {
	local ifname=$1 W="wl -i $1" i n ifn mac t
	local country txpower channel htmode band NVIF ssid enc hidden
	. "$NVDIR/$ifname.cfg"
	: > "$NVDIR/$ifname.ok"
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
	i=0
	while [ $i -lt "$NVIF" ]; do
		eval "enc=\$ENC_$i hidden=\$HID_$i ssid=\$SSID_$i"
		if [ $i = 0 ]; then
			ifn=$ifname
		else
			n=$i; ifn=$ifname.$n
			# ssid -C cria o bsscfg e a netdev wlN.n (registrada num work)
			$W ssid -C "$n" "$ssid"
			t=0
			while [ ! -d "/sys/class/net/$ifn" ] && [ $t -lt 5 ]; do
				sleep 1; t=$((t + 1))
			done
			[ -d "/sys/class/net/$ifn" ] || { i=$((i + 1)); continue; }
			echo "$n" >> "$NVDIR/$ifname.bss"
			# o set_mac da casca grava o cur_etheraddr do bsscfg desta netdev
			mac=$(bss_mac "$(cat "/sys/class/net/$ifname/address")" "$n")
			ip link set "$ifn" address "$mac" || { i=$((i + 1)); continue; }
		fi
		bss_sec "$ifn" "$enc" "$hidden"
		echo "$i $ifn" >> "$NVDIR/$ifname.ok"
		i=$((i + 1))
	done
}

# fase 2 de um radio, ja no ar: SSIDs, BSS extras ligados, nvram do WPA2
radio_bss_up() {
	local ifname=$1 W="wl -i $1" i ifn ssid enc key br
	local country txpower channel htmode band NVIF
	. "$NVDIR/$ifname.cfg"
	while read -r i ifn; do
		eval "ssid=\$SSID_$i enc=\$ENC_$i key=\$KEY_$i br=\$BR_$i"
		if [ "$i" = 0 ]; then
			$W ssid "$ssid"
		else
			$W bss -C "$i" up
		fi
		ip link set "$ifn" up
		case "$enc" in psk2*) bss_nv "$ifn" "$ssid" "$key" "$br" ;; esac
		echo "$ifn" >> "$NVDIR/ports"
	done < "$NVDIR/$ifname.ok"
}

# aplica a configuracao de todos os radios de uma vez: para o WPA2,
# derruba todos, configura os que tem .cfg, sobe todos, sobe o WPA2
apply_all() {
	local d r ifn up=
	lock $NVDIR.cfg
	auth_stop
	rm -f $NVDIR/*.nv $NVDIR/*.ok $NVDIR/ports
	for d in /sys/class/net/wl[0-9]; do
		[ -d "$d" ] || continue
		r=${d##*/}
		bss_down "$r"
		wl -i "$r" down
	done
	for d in /sys/class/net/wl[0-9]; do
		r=${d##*/}
		[ -e "$NVDIR/$r.cfg" ] || continue
		radio_config "$r"
		up="$up $r"
	done
	# o 5 GHz (d11 do SoC) as vezes sobe surdo (beacon sai, RX = 0) no 1o up
	# depois do boot; um down/up destrava.  Sobe UM radio de cada vez, inteiro
	# (up/down/up + bss), e deixa assentar: subir os dois em rajada junto, com
	# o nas logo atras, disparava uma corrida no init de DMA do core d11 (o
	# RX-fill do bmac_init) que travava o SoC -- reset silencioso por watchdog
	# ~53 s depois do boot (sem oops; os detectores de softlockup nao pegam).
	for r in $up; do
		wl -i "$r" up
		wl -i "$r" down
		wl -i "$r" up
		radio_bss_up "$r"
		sleep 1
	done
	for ifn in $(cat $NVDIR/ports 2>/dev/null); do port_fix "$ifn"; done
	sleep 2			# radios assentados antes de o nas abrir o device
	auth_start
	lock -u $NVDIR.cfg
}

# o netifd chama setup/teardown de cada radio separado (e em paralelo):
# cada pedido renova a geracao e so o ultimo, 3 s depois, aplica
apply_later() {
	local gen
	mkdir -p $NVDIR
	gen=$(($(cat $NVDIR/gen 2>/dev/null || echo 0) + 1))
	echo $gen > $NVDIR/gen
	(sleep 3; [ "$(cat $NVDIR/gen)" = "$gen" ] && apply_all) >/dev/null 2>&1 </dev/null &
}

# cada wifi-iface "ap" do radio vira um BSS: o 1o na interface primaria
# (wlN), os demais em wlN.1, wlN.2... (MBSS, como no r7000-wl)
NVIF=0
setup_vif() {
	local ssid encryption key hidden
	json_select config
	json_get_vars ssid encryption key hidden
	json_select ..
	case "$encryption" in
	psk2*)	[ ${#key} -ge 8 ] || { wireless_setup_vif_failed INVALID_WPA_PSK; return; } ;;
	none|"")	;;
	*)	wireless_setup_vif_failed UNSUPPORTED_ENCRYPTION; return ;;
	esac
	eval "VIF_$NVIF=\$1 SSID_$NVIF=\$ssid ENC_$NVIF=\$encryption"
	eval "KEY_$NVIF=\$key HID_$NVIF=\${hidden:-0} BR_$NVIF=\$network_bridge"
	NVIF=$((NVIF + 1))
}

# valor entre aspas simples para o .cfg (lido com '.')
q() {
	printf "'%s'" "$(printf '%s' "$1" | sed "s/'/'\\\\''/g")"
}

drv_broadcom_setup() {
	local ifname country txpower channel htmode band i vif cfg

	json_select config
	json_get_vars ifname country txpower channel htmode band
	json_select ..
	[ -d "/sys/class/net/$ifname" ] || { wireless_setup_failed NO_IFACE; return; }

	for_each_interface "ap" setup_vif
	[ "$NVIF" -gt 0 ] || { wireless_setup_failed NO_INTERFACES; return; }
	[ "$NVIF" -le 4 ] || { wireless_setup_failed TOO_MANY_INTERFACES; return; }
	[ -z "$channel" ] || [ "$channel" = auto ] && channel=$([ "$band" = 5g ] && echo 36 || echo 6)

	mkdir -p $NVDIR
	cfg=$NVDIR/$ifname.cfg
	umask 077			# tem as senhas WPA
	{
		echo "country=$(q "$country") txpower=$(q "$txpower") channel=$(q "$channel")"
		echo "htmode=$(q "$htmode") band=$(q "$band") NVIF=$NVIF"
		i=0
		while [ $i -lt "$NVIF" ]; do
			eval "echo \"SSID_$i=\$(q \"\$SSID_$i\") ENC_$i=\$(q \"\$ENC_$i\")\""
			eval "echo \"KEY_$i=\$(q \"\$KEY_$i\") HID_$i=\$(q \"\$HID_$i\") BR_$i=\$(q \"\$BR_$i\")\""
			i=$((i + 1))
		done
	} > "$cfg"

	# as interfaces vao para o netifd ja (as extras, wlN.n, aparecem quando
	# o apply_all cria o BSS e o netifd as poe na bridge entao)
	i=0
	while [ $i -lt "$NVIF" ]; do
		eval "vif=\$VIF_$i"
		if [ $i = 0 ]; then
			wireless_add_vif "$vif" "$ifname"
		else
			wireless_add_vif "$vif" "$ifname.$i"
		fi
		i=$((i + 1))
	done
	wireless_set_up
	apply_later
}

drv_broadcom_teardown() {
	local ifname
	json_select config
	json_get_vars ifname
	json_select ..
	rm -f "$NVDIR/$ifname.cfg"
	ip link set "$ifname" down 2>/dev/null
	apply_later
}

add_driver broadcom
