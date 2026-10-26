// SPDX-License-Identifier: GPL-2.0
/*
 * wl_linux.c - camada de SO para o nucleo binario do wl Broadcom
 * 9.10.178.27 (wl.ko de fabrica do Tenda AC6) no Linux 6.12 (OpenWrt
 * bcm53xx), sem patch no kernel.
 *
 * Mesma estrutura da casca do R7000 (wl 7.14); o contrato com o nucleo
 * foi conferido contra a camada de SO antiga que vem dentro do proprio
 * wl.ko (wl_abi.h).  O nucleo so ve wl_info/wl_if como ponteiros opacos.
 */

#include <linux/delay.h>
#include <linux/ctype.h>
#include <linux/string.h>
#include <linux/module.h>
#include <linux/pci.h>
#include <linux/bcma/bcma.h>
#include <linux/netdevice.h>
#include <linux/etherdevice.h>
#include <linux/ethtool.h>
#include <linux/interrupt.h>
#include <linux/timer.h>
#include <linux/workqueue.h>
#include <linux/spinlock.h>
#include <linux/uaccess.h>
#include <linux/slab.h>

#include <typedefs.h>
#include <bcmdefs.h>
#include <osl.h>
#include <bcmutils.h>
#include <bcmdevs.h>
#include <wlioctl.h>

#include "wl_abi.h"
#include "wl_shim.h"

#define WL_DRV_NAME	"wl"
#define WL_VERSION_STR	"9.10.178.27 (r584393)"
#define WL_IOCTL_MAXLEN	8192
#define WL_IO_REGSIZE	0x4000

struct wl_timer {
	struct timer_list	timer;
	struct wl_info		*wl;
	void			(*fn)(void *arg);
	void			*arg;
	uint			ms;
	bool			periodic;
	bool			set;
	struct wl_timer		*next;
	const char		*name;
};

struct wl_if {
	struct wl_info		*wl;
	struct wlc_if		*wlcif;
	struct net_device	*dev;
	struct wl_if		*next;
	uint			unit;
	bool			registered;
	bool			dead;		/* wl_del_if: o nucleo ja largou */
	bool			work_active;	/* reg_work agendado/rodando (WL_LOCK) */
	struct work_struct	reg_work;
	char			name[IFNAMSIZ];
};

struct wl_info {
	wlc_pub_t		*pub;
	struct wlc_info		*wlc;
	osl_t			*osh;
	struct device		*hwdev;		/* pci_dev ou core bcma */
	struct net_device	*dev;		/* interface primaria */
	struct wl_if		*iflist;
	struct wl_timer		*timers;
	spinlock_t		lock;
	spinlock_t		isr_lock;
	struct mutex		perimeter;
	void __iomem		*regsva;
	void			*objr;		/* registro de objetos do nucleo */
	struct wl_info		**wl_list;	/* OBJR_WL_LIST */
	uint			unit;
	int			irq;
	bool			irq_ok;

	struct tasklet_struct	dpc_tasklet;
	struct sk_buff_head	rx_queue;
	bool			resched;
	int			dpc_info;	/* wlc_dpc_info (processed) */
};

static uint wl_units;

u32 wl_pci_dma_offset;

static int bus_mode;
module_param(bus_mode, int, 0444);
MODULE_PARM_DESC(bus_mode, "0=ambos, 1=so SI_BUS (5 GHz), 2=so PCI_BUS (2.4 GHz)");

static int unit_base = -1;
module_param(unit_base, int, 0444);
MODULE_PARM_DESC(unit_base, "indice wlN inicial (-1=0, 0=wl0, 1=wl1)");

static int pcie_shadow;
module_param(pcie_shadow, int, 0644);
MODULE_PARM_DESC(pcie_shadow, "janela PCIe DMA: 0=64M@0x0, 1=IMAP1->0x80000000, 2=IMAP1+IARR1+offset 0x80000000, 3=intocado");

static int rx_defer = 1;
module_param(rx_defer, int, 0644);
MODULE_PARM_DESC(rx_defer, "entrega skb ao netif_rx fora do WL_LOCK (padrao 1)");

/*
 * O nucleo binario acessa o pacote por offset fixo (ABI do kernel 2.6.36
 * Broadcom): ele e o codigo Broadcom trabalham com a imitacao struct wl_pkt
 * (wl_pkt.h, offsets conferidos la); o sk_buff do kernel fica intacto.
 */

static inline void WL_LOCK(struct wl_info *wl)
{
	spin_lock_bh(&wl->lock);
}

static inline void WL_UNLOCK(struct wl_info *wl)
{
	struct sk_buff_head q;
	wl_native_skb *skb;

	__skb_queue_head_init(&q);
	skb_queue_splice_init(&wl->rx_queue, &q);
	spin_unlock_bh(&wl->lock);
	while ((skb = __skb_dequeue(&q)) != NULL)
		netif_rx(skb);
}

static struct wl_info *wl_dump_wl;	/* DIAG phydump: unidade SI_BUS */

struct wl_netpriv {
	struct wl_if	*wlif;
};

static inline struct wl_if *dev_wlif(struct net_device *dev)
{
	return ((struct wl_netpriv *)netdev_priv(dev))->wlif;
}

/* ---------------- callbacks exigidos pelo nucleo ---------------- */

void wl_init(struct wl_info *wl)
{
	wl_reset(wl);
	wlc_init(wl->wlc);
}

uint wl_reset(struct wl_info *wl)
{
	wlc_reset(wl->wlc);
	wl->resched = false;
	return 0;
}

void wl_intrson(struct wl_info *wl)
{
	unsigned long flags;

	spin_lock_irqsave(&wl->isr_lock, flags);
	wlc_intrson(wl->wlc);
	spin_unlock_irqrestore(&wl->isr_lock, flags);
}

uint32 wl_intrsoff(struct wl_info *wl)
{
	unsigned long flags;
	uint32 status;

	spin_lock_irqsave(&wl->isr_lock, flags);
	status = wlc_intrsoff(wl->wlc);
	spin_unlock_irqrestore(&wl->isr_lock, flags);
	return status;
}

void wl_intrsrestore(struct wl_info *wl, uint32 macintmask)
{
	unsigned long flags;

	spin_lock_irqsave(&wl->isr_lock, flags);
	wlc_intrsrestore(wl->wlc, macintmask);
	spin_unlock_irqrestore(&wl->isr_lock, flags);
}

int wl_up(struct wl_info *wl)
{
	struct wl_if *wlif;
	int err;

	if (WLPUB_UP(wl->pub))
		return 0;

	/* o DMA do 43217 so fica liberado com o radio no ar (ver wl_down) */
	if (dev_is_pci(wl->hwdev))
		pci_set_master(to_pci_dev(wl->hwdev));
	err = wlc_up(wl->wlc);
	if (err)
		return err;

	for (wlif = wl->iflist; wlif; wlif = wlif->next)
		if (wlif->registered)
			netif_tx_wake_all_queues(wlif->dev);
	return 0;
}

void wl_down(struct wl_info *wl)
{
	struct wl_if *wlif;

	for (wlif = wl->iflist; wlif; wlif = wlif->next)
		if (wlif->registered)
			netif_tx_stop_all_queues(wlif->dev);

	/*
	 * Chamado com WL_LOCK (BH desligado): tasklet_kill() nao pode ser
	 * usado aqui.  O DPC que vier depois ve pub->up == 0 e sai; quem
	 * desliga de vez (wl_close/remove) mata o tasklet fora do lock.
	 */
	wlc_down(wl->wlc);
	/*
	 * O 43217 (PCIe) seguia fazendo DMA depois do wlc_down, em buffers ja
	 * devolvidos ao kernel: corrompia a memoria e o SoC travava sem oops
	 * (5 GHz no ar com o 2.4 em down: reset em 4 a 21 min; com o bus
	 * master do 43217 desligado, estavel).  Sem bus master, nada de DMA.
	 */
	if (dev_is_pci(wl->hwdev))
		pci_clear_master(to_pci_dev(wl->hwdev));
}

void wl_event(struct wl_info *wl, char *ifname, wlc_event_t *e)
{
	/* TODO: repassar eventos (assoc, mic error...) ao userspace */
}

void wl_event_sync(struct wl_info *wl, char *ifname, wlc_event_t *e)
{
}

void wl_dump_ver(struct wl_info *wl, struct bcmstrbuf *b)
{
	bcm_bprintf(b, "wl%d: wl-tenda version %s\n", WLPUB_UNIT(wl->pub),
		WL_VERSION_STR);
}

void wl_txflowcontrol(struct wl_info *wl, struct wl_if *wlif, bool state,
	int prio)
{
	struct net_device *dev = wlif ? wlif->dev : wl->dev;

	if (wlif && !wlif->registered)
		return;
	if (state)
		netif_tx_stop_all_queues(dev);
	else
		netif_tx_wake_all_queues(dev);
}

bool wl_alloc_dma_resources(struct wl_info *wl, uint dmaddrwidth)
{
	/* igual ao original: nada a fazer, a mascara e acertada no probe */
	return TRUE;
}

int wl_osl_pcie_rc(struct wl_info *wl, uint op, int param)
{
	/* TODO: operacoes no root complex (PERST etc.) usadas por WARs */
	pr_debug("wl%d: wl_osl_pcie_rc(op=%u, param=%d) ignorado\n",
		wl->unit, op, param);
	return 0;
}

void wl_monitor(struct wl_info *wl, wl_rxsts_t *rxsts, void *p)
{
	PKTFREE(wl->osh, p, FALSE);
}

void wl_set_monitor(struct wl_info *wl, int val)
{
}

void *wl_get_ifctx(struct wl_info *wl, int ctx_id, struct wl_if *wlif)
{
	if (ctx_id != IFCTX_NETDEV)
		return NULL;
	return wlif ? wlif->dev : wl->dev;
}

char *wl_ifname(struct wl_info *wl, struct wl_if *wlif)
{
	if (wlif)
		return wlif->name;
	return wl->dev->name;
}

void *wl_netdev_get(struct wl_info *wl)
{
	return wl->dev;
}

void wl_update_if(struct wl_info *wl, struct wlc_if *wlcif, struct wl_if *wlif,
	void *arg)
{
	if (wlif)
		wlif->wlcif = wlcif;
}

/* ---------------- pacotes (ganchos do 9.10) ---------------- */

uint wl_set_pktlen(osl_t *osh, void *p, uint len)
{
	struct wl_pkt *wp = p;

	WARN_ON_ONCE(wp->data_len);
	wp->len = len;
	wp->tail = wp->data + len;
	return len;
}

void *wl_get_pktbuffer(osl_t *osh, uint len)
{
	return PKTGET(osh, len, FALSE);
}

uint wl_buf_to_pktcopy(osl_t *osh, void *p, uchar *buf, int len, uint offset)
{
	struct wl_pkt *wp = p;

	if (wp->len < offset + len)
		return 0;
	memcpy(wp->data + offset, buf, len);
	return len;
}

/* ---------------- timers ---------------- */

static void wl_timer_cb(struct timer_list *t)
{
	struct wl_timer *wt = from_timer(wt, t, timer);
	struct wl_info *wl = wt->wl;

	WL_LOCK(wl);
	if (wt->set) {
		if (wt->periodic)
			mod_timer(&wt->timer, jiffies + msecs_to_jiffies(wt->ms));
		else
			wt->set = false;
		wt->fn(wt->arg);
	}
	WL_UNLOCK(wl);
}

struct wl_timer *wl_init_timer(struct wl_info *wl, void (*fn)(void *arg),
	void *arg, const char *name)
{
	struct wl_timer *wt;

	wt = kzalloc(sizeof(*wt), GFP_ATOMIC);
	if (!wt)
		return NULL;

	timer_setup(&wt->timer, wl_timer_cb, 0);
	wt->wl = wl;
	wt->fn = fn;
	wt->arg = arg;
	wt->name = name;
	wt->next = wl->timers;
	wl->timers = wt;
	return wt;
}

void wl_add_timer(struct wl_info *wl, struct wl_timer *wt, uint ms, int periodic)
{
	wt->ms = ms;
	wt->periodic = periodic;
	wt->set = true;
	mod_timer(&wt->timer, jiffies + msecs_to_jiffies(ms));
}

bool wl_del_timer(struct wl_info *wl, struct wl_timer *wt)
{
	if (wt->set) {
		wt->set = false;
		/* chamado com WL_LOCK: nao pode esperar o callback */
		if (!timer_delete(&wt->timer))
			return FALSE;
	}
	return TRUE;
}

void wl_free_timer(struct wl_info *wl, struct wl_timer *wt)
{
	struct wl_timer **pp;

	for (pp = &wl->timers; *pp; pp = &(*pp)->next) {
		if (*pp == wt) {
			*pp = wt->next;
			break;
		}
	}
	timer_delete_sync(&wt->timer);
	kfree(wt);
}

/* ---------------- rx / tx ---------------- */

/*
 * Com PKTC o nucleo entrega cadeias (numpkt > 1) ligadas por PKTCLINK
 * no pktc_cb: cada elo e desligado e entregue a pilha separadamente.
 */
void wl_sendup(struct wl_info *wl, struct wl_if *wlif, void *p, int numpkt)
{
	struct net_device *dev = wlif ? wlif->dev : wl->dev;
	wl_native_skb *skb;
	void *next;

	for (; p; p = next) {
		next = PKTCLINK(p);
		PKTSETCLINK(p, NULL);

		if (wlif && (!wlif->registered || wlif->dead)) {
			PKTFREE(wl->osh, p, FALSE);
			continue;
		}

		skb = wlp_to_native(PKTTONATIVE(wl->osh, p));
		if (!skb)
			continue;
		skb->dev = dev;
		skb->protocol = eth_type_trans(skb, dev);
		dev->stats.rx_packets++;
		dev->stats.rx_bytes += skb->len;
		if (rx_defer)
			__skb_queue_tail(&wl->rx_queue, skb);
		else
			netif_rx(skb);
	}
}

static netdev_tx_t wl_start_xmit(wl_native_skb *skb, struct net_device *dev)
{
	struct wl_if *wlif = dev_wlif(dev);
	struct wl_info *wl = wlif->wl;
	unsigned int len = skb->len;
	struct wl_pkt *wp;
	void *pkt;

	/* imitacao do pacote; em falha o skb ja foi liberado */
	wp = wlp_from_native(skb);
	if (!wp) {
		dev->stats.tx_dropped++;
		return NETDEV_TX_OK;
	}

	WL_LOCK(wl);
	if (wlif->dead) {
		WL_UNLOCK(wl);
		wlp_free(wp);
		dev->stats.tx_dropped++;
		return NETDEV_TX_OK;
	}
	pkt = PKTFRMNATIVE(wl->osh, wp);
	if (!pkt) {
		WL_UNLOCK(wl);
		wlp_free(wp);
		dev->stats.tx_dropped++;
		return NETDEV_TX_OK;
	}
	if (!PKTPRIO(pkt))
		pktsetprio(pkt, FALSE);
	*(uint32 *)((struct wl_pkt *)pkt)->cb |= WLPKTTAG_FLAG_FROM_STACK;
	dev->stats.tx_packets++;
	dev->stats.tx_bytes += len;
	/* o nucleo e dono do pacote a partir daqui, enviado ou nao */
	wlc_sendpkt(wl->wlc, pkt, wlif->wlcif);
	WL_UNLOCK(wl);
	return NETDEV_TX_OK;
}

/* ---------------- isr / dpc ---------------- */

static irqreturn_t wl_isr(int irq, void *dev_id)
{
	struct wl_info *wl = dev_id;
	bool ours, wantdpc = FALSE;

	spin_lock(&wl->isr_lock);
	ours = wlc_isr(wl->wlc, &wantdpc);
	if (ours && wantdpc)
		tasklet_schedule(&wl->dpc_tasklet);
	spin_unlock(&wl->isr_lock);

	return IRQ_RETVAL(ours);
}

static void wl_dpc(struct tasklet_struct *t)
{
	struct wl_info *wl = from_tasklet(wl, t, dpc_tasklet);
	unsigned long flags;

	WL_LOCK(wl);
	if (!WLPUB_UP(wl->pub))
		goto done;

	if (wl->resched) {
		spin_lock_irqsave(&wl->isr_lock, flags);
		wlc_intrsupd(wl->wlc);
		spin_unlock_irqrestore(&wl->isr_lock, flags);
	}

	wl->dpc_info = 0;
	wl->resched = wlc_dpc(wl->wlc, TRUE, &wl->dpc_info);

	if (!WLPUB_UP(wl->pub))
		goto done;

	if (wl->resched) {
		tasklet_schedule(&wl->dpc_tasklet);
	} else {
		spin_lock_irqsave(&wl->isr_lock, flags);
		wlc_intrson(wl->wlc);
		spin_unlock_irqrestore(&wl->isr_lock, flags);
	}
done:
	WL_UNLOCK(wl);
}

/* ---------------- net_device ---------------- */

static int wl_open(struct net_device *dev)
{
	struct wl_info *wl = dev_wlif(dev)->wl;
	int err;

	WL_LOCK(wl);
	err = wl_up(wl);
	if (!err)
		wlc_set(wl->wlc, WLC_SET_PROMISC_ABI, !!(dev->flags & IFF_PROMISC));
	WL_UNLOCK(wl);

	return err ? -ENODEV : 0;
}

static int wl_close(struct net_device *dev)
{
	struct wl_if *wlif = dev_wlif(dev);
	struct wl_info *wl = wlif->wl;

	/* so a interface primaria derruba o radio */
	if (dev != wl->dev)
		return 0;

	WL_LOCK(wl);
	wl_down(wl);
	WL_UNLOCK(wl);
	tasklet_kill(&wl->dpc_tasklet);
	return 0;
}

static int wl_set_mac_address(struct net_device *dev, void *addr)
{
	struct wl_if *wlif = dev_wlif(dev);
	struct wl_info *wl = wlif->wl;
	struct sockaddr *sa = addr;
	int err;

	if (!is_valid_ether_addr(sa->sa_data))
		return -EADDRNOTAVAIL;

	WL_LOCK(wl);
	err = wlc_iovar_op(wl->wlc, "cur_etheraddr", NULL, 0, sa->sa_data,
		ETH_ALEN, TRUE, wlif->wlcif);
	WL_UNLOCK(wl);
	if (err)
		return -EINVAL;

	eth_hw_addr_set(dev, sa->sa_data);
	return 0;
}

static void wl_set_rx_mode(struct net_device *dev)
{
	struct wl_if *wlif = dev_wlif(dev);
	struct wl_info *wl = wlif->wl;

	/* TODO: mcast_list; por ora aceita todo multicast */
	WL_LOCK(wl);
	if (WLPUB_UP(wl->pub)) {
		wlc_iovar_setint(wl->wlc, "allmulti", 1);
		wlc_set(wl->wlc, WLC_SET_PROMISC_ABI, !!(dev->flags & IFF_PROMISC));
	}
	WL_UNLOCK(wl);
}

/*
 * SIOCDEVPRIVATE: interface do utilitario `wl` (wl_ioctl_t), como no
 * wl_ioctl() original: buffer de pelo menos WLC_IOCTL_MAXLEN (o nucleo
 * pode escrever alem de len), erro BCME_* guardado em pub->bcmerror e
 * convertido por osl_error().
 */
static int wl_siocdevprivate(struct net_device *dev, struct ifreq *ifr,
	void __user *data, int cmd)
{
	struct wl_if *wlif = dev_wlif(dev);
	struct wl_info *wl = wlif->wl;
	wl_ioctl_t ioc;
	void *buf = NULL;
	size_t alloc = 0;
	int bcmerr;

	if (cmd != SIOCDEVPRIVATE)
		return -EOPNOTSUPP;
	if (!capable(CAP_NET_ADMIN))
		return -EPERM;
	if (copy_from_user(&ioc, data, sizeof(ioc)))
		return -EFAULT;

	if (ioc.buf) {
		alloc = max_t(size_t, ioc.len, WLC_IOCTL_MAXLEN_ABI);
		buf = kzalloc(alloc, GFP_KERNEL);
		if (!buf)
			return -ENOMEM;
		if (copy_from_user(buf, (void __user *)ioc.buf, ioc.len)) {
			kfree(buf);
			return -EFAULT;
		}
	}

	mutex_lock(&wl->perimeter);
	WL_LOCK(wl);
	bcmerr = wlc_ioctl(wl->wlc, ioc.cmd, buf, ioc.len, wlif->wlcif);
	WL_UNLOCK(wl);
	mutex_unlock(&wl->perimeter);

	if (buf) {
		if (copy_to_user((void __user *)ioc.buf, buf, ioc.len) && !bcmerr)
			bcmerr = BCME_BADADDR;
		kfree(buf);
	}

	if (bcmerr)
		WLPUB_BCMERROR(wl->pub) = bcmerr;
	return osl_error(bcmerr);
}

static const struct net_device_ops wl_netdev_ops = {
	.ndo_open		= wl_open,
	.ndo_stop		= wl_close,
	.ndo_start_xmit		= wl_start_xmit,
	.ndo_set_mac_address	= wl_set_mac_address,
	.ndo_set_rx_mode	= wl_set_rx_mode,
	.ndo_siocdevprivate	= wl_siocdevprivate,
};

/* o utilitario `wl` reconhece a interface pelo driver "wl" no ethtool */
static void wl_get_drvinfo(struct net_device *dev, struct ethtool_drvinfo *info)
{
	strscpy(info->driver, WL_DRV_NAME, sizeof(info->driver));
	strscpy(info->version, WL_VERSION_STR, sizeof(info->version));
}

static const struct ethtool_ops wl_ethtool_ops = {
	.get_drvinfo	= wl_get_drvinfo,
};

static struct wl_if *wl_alloc_if(struct wl_info *wl, struct wlc_if *wlcif,
	uint unit, const char *fmt)
{
	struct net_device *dev;
	struct wl_if *wlif;

	dev = alloc_etherdev(sizeof(struct wl_netpriv));
	if (!dev)
		return NULL;

	wlif = kzalloc(sizeof(*wlif), GFP_ATOMIC);
	if (!wlif) {
		free_netdev(dev);
		return NULL;
	}

	wlif->wl = wl;
	wlif->wlcif = wlcif;
	wlif->dev = dev;
	wlif->unit = unit;
	((struct wl_netpriv *)netdev_priv(dev))->wlif = wlif;

	dev->netdev_ops = &wl_netdev_ops;
	dev->ethtool_ops = &wl_ethtool_ops;
	SET_NETDEV_DEV(dev, wl->hwdev);
	eth_hw_addr_set(dev, WLPUB_CUR_ETHERADDR(wl->pub));
	snprintf(dev->name, IFNAMSIZ, fmt, wl->unit, unit);
	strscpy(wlif->name, dev->name, sizeof(wlif->name));

	wlif->next = wl->iflist;
	wl->iflist = wlif;
	return wlif;
}

static void wl_unlink_if(struct wl_info *wl, struct wl_if *wlif)
{
	struct wl_if **pp;

	for (pp = &wl->iflist; *pp; pp = &(*pp)->next) {
		if (*pp == wlif) {
			*pp = wlif->next;
			return;
		}
	}
}

/*
 * interfaces virtuais (BSS extra, WDS): registro e remocao fora do WL_LOCK
 * (register/unregister dormem), num work so por interface: o wl_del_if so
 * agenda se o work nao estiver ativo, e o work confere o "dead" de novo
 * antes de terminar (como no r7000-wl)
 */
static void wl_reg_work(struct work_struct *work)
{
	struct wl_if *wlif = container_of(work, struct wl_if, reg_work);
	struct wl_info *wl = wlif->wl;
	bool dead;

	WL_LOCK(wl);
	dead = wlif->dead;
	WL_UNLOCK(wl);

	if (!dead && !wlif->registered) {
		if (register_netdev(wlif->dev) == 0)
			wlif->registered = true;
		else
			pr_err("%s: register_netdev falhou\n", wlif->name);
		WL_LOCK(wl);
		dead = wlif->dead;
		if (!dead)
			wlif->work_active = false;
		WL_UNLOCK(wl);
	}
	if (!dead)
		return;

	/* ja fora da iflist: ninguem mais referencia a interface */
	if (wlif->registered)
		unregister_netdev(wlif->dev);
	free_netdev(wlif->dev);
	kfree(wlif);
}

/* chamado com WL_LOCK */

struct wl_if *wl_add_if(struct wl_info *wl, struct wlc_if *wlcif, uint unit,
	struct ether_addr *remote)
{
	struct wl_if *wlif;

	wlif = wl_alloc_if(wl, wlcif, unit, remote ? "wds%d.%d" : "wl%d.%d");
	if (!wlif)
		return NULL;
	INIT_WORK(&wlif->reg_work, wl_reg_work);
	wlif->work_active = true;
	schedule_work(&wlif->reg_work);
	return wlif;
}

/*
 * chamado com WL_LOCK (bss down, fim do WDS): o xmit passa a descartar e a
 * netdev sai no work
 */
void wl_del_if(struct wl_info *wl, struct wl_if *wlif)
{
	wl_unlink_if(wl, wlif);
	wlif->dead = true;
	wlif->wlcif = NULL;
	if (!wlif->work_active) {
		wlif->work_active = true;
		schedule_work(&wlif->reg_work);
	}
}

/* ---------------- probe / remove ---------------- */

static void wl_linux_watchdog(void *ctx)
{
}

static void wl_free(struct wl_info *wl)
{
	struct wl_if *wlif;

	if (wl->irq_ok)
		free_irq(wl->irq, wl);
	tasklet_kill(&wl->dpc_tasklet);
	__skb_queue_purge(&wl->rx_queue);

	while ((wlif = wl->iflist)) {
		wl->iflist = wlif->next;
		if (wlif->registered)
			unregister_netdev(wlif->dev);
		free_netdev(wlif->dev);
		kfree(wlif);
	}

	if (wl->wlc) {
		wlc_module_unregister(wl->pub, "linux", wl);
		wlc_detach(wl->wlc);
	}
	while (wl->timers)
		wl_free_timer(wl, wl->timers);
	/* como o wl_free original: solta a lista de wl_info e o registro */
	if (wl->objr) {
		if (wl->wl_list && obj_registry_unref(wl->objr, OBJR_WL_LIST) == 0) {
			obj_registry_set(wl->objr, OBJR_WL_LIST, NULL);
			MFREE(wl->osh, wl->wl_list, OBJR_WL_LIST_SIZE);
		}
		if (obj_registry_unref(wl->objr, OBJR_SELF) == 0) {
			obj_registry_set(wl->objr, OBJR_SELF, NULL);
			obj_registry_free(wl->objr, wl->osh);
		}
	}
	/* no core bcma os registradores sao do barramento */
	if (wl->regsva && dev_is_pci(wl->hwdev))
		iounmap(wl->regsva);
	if (wl->osh)
		osl_detach(wl->osh);
	kfree(wl);
}

/*
 * filtro do wl_pci_probe original do 9.10 (nao usa wlc_chipmatch): o
 * BCM43217 do Tenda aparece como 14e4:a8db, id de chip e nao 0x43a9
 */
static bool wl_devmatch(u16 vendor, u16 device)
{
	if (vendor != PCI_VENDOR_ID_BROADCOM)
		return false;
	return (device & 0xff00) == 0x4300 || (device & 0xff00) == 0x4700 ||
		device == 0x0576 || (device >= 0xa7f8 && device < 0xa7f8 + 1000);
}

/*
 * parte comum aos dois barramentos: o radio 2.4 e PCIe (PCI_BUS), o 5 GHz
 * e o core d11 do SoC (SI_BUS).  oslpdev vai para o osl_attach: o pci_dev
 * no PCI_BUS (config space), o device de DMA no SI_BUS; dmadev faz DMA
 */
static struct wl_info *wl_attach_hw(struct device *hwdev, void *oslpdev,
	struct device *dmadev, u16 vendor, u16 device, uint bustype,
	void *btparam, void __iomem *regs, int irq, int *retp)
{
	struct wl_info *wl;
	struct wl_if *wlif;
	uint err = 0;
	int ret;

	wl = kzalloc(sizeof(*wl), GFP_KERNEL);
	if (!wl) {
		if (dev_is_pci(hwdev))
			iounmap(regs);
		*retp = -ENOMEM;
		return NULL;
	}

	wl->hwdev = hwdev;
	wl->unit = wl_units;
	wl->irq = irq;
	wl->regsva = regs;
	spin_lock_init(&wl->lock);
	spin_lock_init(&wl->isr_lock);
	mutex_init(&wl->perimeter);
	skb_queue_head_init(&wl->rx_queue);
	tasklet_setup(&wl->dpc_tasklet, wl_dpc);

	ret = -ENOMEM;
	wl->osh = osl_attach(oslpdev, bustype, TRUE, NULL);
	if (!wl->osh)
		goto err_free;

	/*
	 * registro de objetos (WL_OBJ_REGISTRY), como o wl_attach original:
	 * cada radio tem o seu; a lista OBJR_WL_LIST guarda os wl_info
	 * que dividem o mesmo chip (RSDB: dois d11 no SoC)
	 */
	wl->objr = obj_registry_alloc(wl->osh, OBJR_ENTRIES);
	if (!wl->objr)
		goto err_free;
	obj_registry_set(wl->objr, OBJR_SELF, wl->objr);
	obj_registry_ref(wl->objr, OBJR_SELF);
	wl->wl_list = obj_registry_get(wl->objr, OBJR_WL_LIST);
	if (!wl->wl_list) {
		wl->wl_list = MALLOCZ(wl->osh, OBJR_WL_LIST_SIZE);
		if (!wl->wl_list)
			goto err_free;
		obj_registry_set(wl->objr, OBJR_WL_LIST, wl->wl_list);
	}
	obj_registry_ref(wl->objr, OBJR_WL_LIST);
	wl->wl_list[0] = wl;

	if (!wl_dma_dev || bustype == SI_BUS)
		wl_dma_dev = dmadev;

	wl->wlc = wlc_attach(wl, vendor, device, wl->unit, FALSE, wl->osh,
		(void __force *)regs, bustype, btparam, wl->objr, &err);
	if (!wl->wlc) {
		dev_err(hwdev, "wl%d: wlc_attach falhou (err %u)\n",
			wl->unit, err);
		ret = -ENODEV;
		goto err_free;
	}
	wl->pub = wlc_pub(wl->wlc);

	/*
	 * PKTC (cadeias de pacotes no RX) da panic no nucleo com a imitacao
	 * do sk_buff (wlc_rxframe_chainable, wlc_amsdu_pktc_deagg_hw); sem
	 * PKTC o RX de A-MSDU emperra sob carga.  Os dois desligados.
	 */
	wlc_iovar_setint(wl->wlc, "pktc", 0);
	wlc_iovar_setint(wl->wlc, "amsdu", 0);

	wlif = wl_alloc_if(wl, wlc_wlcif_get_by_index(wl->wlc, 0), 0, "wl%d");
	if (!wlif)
		goto err_free;
	/* wl_alloc_if usou "wl%d" com unit do radio */
	wl->dev = wlif->dev;

	wlc_module_register(wl->pub, NULL, "linux", wl, NULL,
		wl_linux_watchdog, NULL, NULL);

	ret = request_irq(wl->irq, wl_isr, IRQF_SHARED, wlif->name, wl);
	if (ret) {
		dev_err(hwdev, "wl%d: request_irq(%d) falhou\n",
			wl->unit, wl->irq);
		goto err_free;
	}
	wl->irq_ok = true;

	ret = register_netdev(wl->dev);
	if (ret)
		goto err_free;
	wlif->registered = true;

	/*
	 * osl_cache_flush/inv do 9.10 sincronizam o cache sem device (endereco
	 * fisico): vale o device do SoC (bcma, mapeamento direto).  Com o do
	 * PCIe, que tem deslocamento proprio, o cache dos buffers do 5 GHz era
	 * limpo/invalidado no endereco errado e o SoC travava (so com os dois
	 * radios anexados)
	 */
	if (!wl_dma_dev || bustype == SI_BUS)
		wl_dma_dev = dmadev;
	if (bustype == SI_BUS)
		wl_dump_wl = wl;
	wl_units++;

	netdev_info(wl->dev, "Broadcom BCM%04x 802.11 Wireless Controller %s\n",
		device, WL_VERSION_STR);
	return wl;

err_free:
	wl_free(wl);
	*retp = ret;
	return NULL;
}

/*
 * Configura as janelas do controlador PCIe (0x18002000) do BCM53573.
 * No OpenWrt o IARR1 vem do CFE em 0x00000080 (128 MB, maior que os 64 MB de RAM).
 * pcie_shadow=0: IARR1=0x40 (64 MB em 0x0), IMAP1=0x1 (AXI 0x0)
 * pcie_shadow=1: IARR1=0x40 (64 MB em 0x0), IMAP1=0x80000001 (AXI shadow 0x80000000)
 * pcie_shadow=2: IARR1=0x80000040, IMAP1=0x80000001, wl_pci_dma_offset=0x80000000 (igual a fabrica)
 */
static void wl_pcie_win_setup(struct pci_dev *pdev)
{
	void __iomem *pcie;
	void __iomem *gci;
	u32 imap1, iarr1;

	if (pcie_shadow == 3)
		return;

	pcie = ioremap(0x18002000, 0x1000);
	if (!pcie)
		return;

	if (pcie_shadow == 2) {
		wl_pci_dma_offset = 0x80000000;
		imap1 = 0x80000001;
		iarr1 = 0x80000040;
	} else if (pcie_shadow == 1) {
		wl_pci_dma_offset = 0;
		imap1 = 0x80000001;
		iarr1 = 0x00000040;
	} else {
		wl_pci_dma_offset = 0;
		imap1 = 0x00000001;
		iarr1 = 0x00000040;
	}

	writel(imap1, pcie + 0xc80);
	writel(iarr1, pcie + 0xd08);
	if (pcie_shadow >= 1) {
		gci = ioremap(0x18010000, 0x1000);
		if (gci) {
			writel(11, gci + 0x0c40);
			writel(0x001fffff, gci + 0x0e00);
			iounmap(gci);
		}
	}
	dev_info(&pdev->dev, "PCIe win: shadow=%d IMAP1=0x%08x IARR1=0x%08x dma_off=0x%08x\n",
		pcie_shadow, readl(pcie + 0xc80), readl(pcie + 0xd08), wl_pci_dma_offset);
	iounmap(pcie);
}

static int wl_pci_probe(struct pci_dev *pdev, const struct pci_device_id *id)
{
	struct wl_info *wl;
	void __iomem *regs;
	u32 val;
	int ret;

	if (!wl_devmatch(pdev->vendor, pdev->device))
		return -ENODEV;

	ret = pci_enable_device(pdev);
	if (ret)
		return ret;
	pci_set_master(pdev);

	/* desliga o retry timeout (0x41), como o original */
	pci_read_config_dword(pdev, 0x40, &val);
	if (val & 0x0000ff00)
		pci_write_config_dword(pdev, 0x40, val & 0xffff00ff);

	ret = dma_set_mask_and_coherent(&pdev->dev, DMA_BIT_MASK(32));
	if (ret)
		goto err_disable;
	wl_pcie_win_setup(pdev);

	dev_info(&pdev->dev, "wl%u: dominio PCI %d, slot %u\n", wl_units,
		pci_domain_nr(pdev->bus), PCI_SLOT(pdev->devfn));

	ret = -ENOMEM;
	regs = ioremap(pci_resource_start(pdev, 0), WL_IO_REGSIZE);
	if (!regs)
		goto err_disable;

	wl = wl_attach_hw(&pdev->dev, pdev, &pdev->dev, pdev->vendor,
		pdev->device, PCI_BUS, pdev, regs, pdev->irq, &ret);
	if (!wl)
		goto err_disable;	/* wl_free ja soltou regs */

	pci_set_drvdata(pdev, wl);
	/* o radio comeca em down: sem DMA ate o primeiro wl_up */
	pci_clear_master(pdev);
	return 0;

err_disable:
	pci_disable_device(pdev);
	return ret;
}

static void wl_pci_remove(struct pci_dev *pdev)
{
	struct wl_info *wl = pci_get_drvdata(pdev);

	if (!wl)
		return;

	WL_LOCK(wl);
	if (WLPUB_UP(wl->pub))
		wl_down(wl);
	WL_UNLOCK(wl);

	wl_free(wl);
	pci_set_drvdata(pdev, NULL);
	pci_disable_device(pdev);
}

/* qualquer rede Broadcom: quem decide e o wlc_chipmatch() do nucleo */
static const struct pci_device_id wl_id_table[] = {
	{ PCI_DEVICE_CLASS(PCI_CLASS_NETWORK_OTHER << 8, 0xffff00),
	  .vendor = PCI_VENDOR_ID_BROADCOM, .device = PCI_ANY_ID },
	{ }
};
MODULE_DEVICE_TABLE(pci, wl_id_table);

static struct pci_driver wl_pci_driver = {
	.name		= WL_DRV_NAME,
	.id_table	= wl_id_table,
	.probe		= wl_pci_probe,
	.remove		= wl_pci_remove,
};

/*
 * radio 5 GHz: core d11 (0x812) do BCM53573.  No kernel de fabrica ele
 * aparecia como PCI falso (hndpci) e o si_doattach trocava para SI_BUS ao
 * ler 0xffffffff do config space; aqui ja entramos com SI_BUS.  A unidade 1
 * do d11 e o 2o MAC do mesmo radio, controlado pelo nucleo via si_*
 */
static int wl_bcma_probe(struct bcma_device *core)
{
	struct wl_info *wl;
	int ret;

	/*
	 * so o d11 do proprio SoC: o 43217 PCIe tambem vira bcma (bcma1, via
	 * bcma-pci-bridge), mas esse e PCI_BUS e vai pelo wl_pci_probe
	 */
	if (core->bus->hosttype != BCMA_HOSTTYPE_SOC || core->core_unit != 0)
		return -ENODEV;

	ret = dma_set_mask_and_coherent(core->dma_dev, DMA_BIT_MASK(32));
	if (ret)
		return ret;

	dev_info(&core->dev, "wl%u: core d11 rev %u, irq %u\n", wl_units,
		core->id.rev, core->irq);

	wl = wl_attach_hw(&core->dev, core->dma_dev, core->dma_dev,
		PCI_VENDOR_ID_BROADCOM, BCM53573_D11AC5G_ID, SI_BUS, NULL,
		core->io_addr, core->irq, &ret);
	if (!wl)
		return ret;

	bcma_set_drvdata(core, wl);
	return 0;
}

static void wl_bcma_remove(struct bcma_device *core)
{
	struct wl_info *wl = bcma_get_drvdata(core);

	if (!wl)
		return;

	WL_LOCK(wl);
	if (WLPUB_UP(wl->pub))
		wl_down(wl);
	WL_UNLOCK(wl);

	wl_free(wl);
	bcma_set_drvdata(core, NULL);
}

static const struct bcma_device_id wl_bcma_tbl[] = {
	BCMA_CORE(BCMA_MANUF_BCM, BCMA_CORE_80211, BCMA_ANY_REV, BCMA_ANY_CLASS),
	{ }
};
MODULE_DEVICE_TABLE(bcma, wl_bcma_tbl);

static struct bcma_driver wl_bcma_driver = {
	.name		= WL_DRV_NAME,
	.id_table	= wl_bcma_tbl,
	.probe		= wl_bcma_probe,
	.remove		= wl_bcma_remove,
};

/*
 * DIAG: leitura do PHY AC rev 24 / radio 20693 do 5 GHz para comparar com o
 * b43 (patch 960, mesmo formato). Ler endereco de PHY que nao existe da
 * external abort neste core, entao a lista vem do usuario, uma linha por vez:
 *   "P <hex>..." PHY, "R <hex>..." radio, "T <id> <off> <n>" tabela 16 bits
 * em /sys/module/wl/parameters/phydump. Com o WL_LOCK, MCTL_AWAKE e o MAC
 * suspenso (como phy_utils_phyreg_enter + wlc_bmac_suspend_mac_and_wait);
 * imprime cada valor logo depois de ler (pr_warn, vai para a serial).
 */
static u16 wld_phy(void __iomem *r, u16 a)
{
	writew(a, r + 0x3fc);
	(void)readw(r + 0x3fc);
	return readw(r + 0x3fe);
}

static u16 wld_rad(void __iomem *r, u16 a)
{
	writew(a, r + 0x3d8);
	(void)readw(r + 0x3d8);
	return readw(r + 0x3da);
}

static int wl_phydump_set(const char *val, const struct kernel_param *kp)
{
	struct wl_info *wl = wl_dump_wl;
	void __iomem *r;
	char kind = *val, *end;
	const char *p = val + 1;
	unsigned long a, id, off, n;
	u32 macctl;
	unsigned int j;

	if (!wl || !wl->regsva)
		return -ENODEV;
	r = wl->regsva;
	WL_LOCK(wl);
	macctl = readl(r + 0x120);
	writel(macctl | 0x04000000, r + 0x120);
	(void)readl(r + 0x120);
	mdelay(5);
	writel((macctl | 0x04000000) & ~1u, r + 0x120);
	for (j = 0; j < 10000 && !(readl(r + 0x128) & 1); j++)
		udelay(1);
	if (kind == 'T') {
		id = simple_strtoul(skip_spaces(p), &end, 16);
		off = simple_strtoul(skip_spaces(end), &end, 16);
		n = simple_strtoul(skip_spaces(end), &end, 16);
		writew(0x0d, r + 0x3fc);
		writew(id, r + 0x3fe);
		writew(0x0e, r + 0x3fc);
		writew(off, r + 0x3fe);
		for (a = 0; a < n; a++)
			pr_warn("PD T%lu %03lx %04x\n", id, off + a, wld_phy(r, 0x0f));
	} else if (kind == 'P' || kind == 'R') {
		for (;;) {
			while (*p == ' ')
				p++;
			if (!isxdigit(*p))
				break;
			a = simple_strtoul(p, &end, 16);
			p = end;
			pr_warn("PD %c %03lx %04x\n", kind, a,
				kind == 'P' ? wld_phy(r, a) : wld_rad(r, a));
		}
	}
	writel(1, r + 0x128);		/* ack MI_MACSSPNDD */
	writel(macctl, r + 0x120);
	WL_UNLOCK(wl);
	return 0;
}

static const struct kernel_param_ops wl_phydump_ops = {
	.set = wl_phydump_set,
};
module_param_cb(phydump, &wl_phydump_ops, NULL, 0200);

static int __init wl_module_init(void)
{
	int err;

	if (unit_base >= 0)
		wl_units = (uint)unit_base;
	wl_pci_driver.name = THIS_MODULE->name;
	wl_bcma_driver.name = THIS_MODULE->name;

	err = wlp_init();
	if (err)
		return err;

	if (bus_mode == 0 || bus_mode == 2) {
		err = pci_register_driver(&wl_pci_driver);
		if (err)
			goto err_wlp;
	}
	if (bus_mode == 0 || bus_mode == 1) {
		err = bcma_driver_register(&wl_bcma_driver);
		if (err)
			goto err_pci;
	}
	return 0;

err_pci:
	if (bus_mode == 0 || bus_mode == 2)
		pci_unregister_driver(&wl_pci_driver);
err_wlp:
	wlp_exit();
	return err;
}

static void __exit wl_module_exit(void)
{
	if (bus_mode == 0 || bus_mode == 1)
		bcma_driver_unregister(&wl_bcma_driver);
	if (bus_mode == 0 || bus_mode == 2)
		pci_unregister_driver(&wl_pci_driver);
	wl_nvram_free();
	wlp_exit();
}

module_init(wl_module_init);
module_exit(wl_module_exit);

MODULE_DESCRIPTION("Broadcom wl (nucleo 9.10 do Tenda AC6) para OpenWrt");
/* GPL por decisao do usuario (2026-10-17): uso pessoal no lab, sem distribuir */
MODULE_LICENSE("GPL");
