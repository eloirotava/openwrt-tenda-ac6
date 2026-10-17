#!/bin/sh
# Transforma o wl.ko de fabrica do Tenda AC6 (Broadcom 9.10.178.27, kernel
# 2.6.36.4brcmarm) num objeto relocavel wl_core.o para a casca do 6.12
# (package/kernel/wl-tenda), sem patch no kernel:
#  - tira as secoes de modulo do 2.6.36 (modinfo, __param) e tira o
#    this_module antigo do caminho (o codigo antigo ainda o referencia);
#  - enfraquece as funcoes da camada de SO antiga (wl_linux) que a casca
#    redefine: as chamadas do nucleo passam a ir para as novas;
#  - renomeia init_module/cleanup_module (a casca tem os seus);
#  - renomeia os simbolos do kernel que o nucleo chama direto e que no 6.12
#    sumiram ou mudaram (ver src/shim.c) e as funcoes de pacote (wlp_*,
#    que operam na imitacao struct wl_pkt: src/wl_pkt.h).
# Uso: prep-core.sh <wl.ko de fabrica> <saida wl_core.o>
set -e
in=$1; out=$2
[ -f "$in" ] && [ -n "$out" ] || { echo "uso: $0 <wl.ko> <wl_core.o>" >&2; exit 1; }
: "${CROSS_COMPILE:=arm-linux-gnueabi-}"

# camada de SO do 9.10 que o nucleo chama (wl_export.h) e que a casca
# reimplementa em src/wl_linux.c
weak='wl_init wl_reset wl_intrson wl_intrsoff wl_intrsrestore wl_up wl_down
wl_event wl_event_sync wl_dump_ver wl_txflowcontrol wl_alloc_dma_resources
wl_get_ifctx wl_ifname wl_init_timer wl_add_timer wl_del_timer wl_free_timer
wl_sendup wl_add_if wl_del_if wl_update_if wl_monitor wl_set_monitor
wl_osl_pcie_rc wl_netdev_get wl_set_pktlen wl_get_pktbuffer wl_buf_to_pktcopy
wl_isr wl_rx_poll wl_ioctl wl_free wl_pci_probe'

# simbolos do kernel 2.6.36 que so o wl_linux antigo (codigo morto depois
# do weaken acima) referencia: viram wlold_* e src/oldstubs.c os satisfaz
old='alloc_netdev_mq __copy_from_user __copy_to_user create_proc_entry del_timer
dev_get_drvdata dev_set_drvdata dpsta_recv dpsta_register flush_scheduled_work
__iounmap local_bh_disable local_bh_enable msecs_to_jiffies num_physpages
osl_ctfpool_add osl_ctfpool_cleanup osl_ctfpool_init osl_ctfpool_replenish
preempt_schedule schedule_delayed_work schedule_work skb_put dev_alloc_skb'

args=""
for s in $weak; do args="$args --weaken-symbol=$s"; done
for s in $old; do args="$args --redefine-sym $s=wlold_$s"; done

"${CROSS_COMPILE}objcopy" \
	--rename-section .gnu.linkonce.this_module=.data.wlold_this_module \
	--redefine-sym __this_module=wlold_this_module \
	--remove-section=.modinfo \
	--remove-section=__param --remove-section=.rel__param \
	--remove-section=.note.gnu.build-id \
	--remove-section=.comment \
	$args \
	--redefine-sym init_module=wlold_init_module \
	--redefine-sym cleanup_module=wlold_cleanup_module \
	--redefine-sym skb_push=wlp_push \
	--redefine-sym skb_pull=wlp_pull \
	--redefine-sym printk=wl_printk \
	--redefine-sym warn_slowpath_null=wl_warn_slowpath_null \
	--redefine-sym __arm_ioremap=wl_arm_ioremap \
	--redefine-sym outer_cache=wl_outer_cache \
	"$in" "$out"

"${CROSS_COMPILE}nm" -u "$out" | awk '{print $2}' | sort > "$out.undef"
echo "$(wc -l < "$out.undef") simbolos indefinidos (lista em $out.undef)"
