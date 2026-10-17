/*
 * wl_abi.h - contrato entre a camada de SO (wl_linux.c) e o nucleo
 * binario do wl Broadcom 9.10.178.27 (r584393) do Tenda AC6.
 *
 * Os headers internos (wlc_pub.h, wl_export.h) dessa versao nao sao
 * publicos.  Prototipos conferidos contra o desassembly da camada de SO
 * antiga que vem no proprio wl.ko de fabrica; offsets do wlc_pub_t
 * medidos no mesmo desassembly.
 */
#ifndef _WL_ABI_H_
#define _WL_ABI_H_

#include <typedefs.h>
#include <osl.h>

struct wl_info;
struct wl_if;
struct wlc_info;
struct wlc_if;
struct wl_timer;
struct bcmstrbuf;

typedef struct wlc_pub wlc_pub_t;	/* opaco: acesso so pelos macros abaixo */
typedef struct wlc_event wlc_event_t;	/* opaco */
typedef struct wl_rxsts wl_rxsts_t;	/* opaco */

/* wlc_pub_t (ARM32) */
#define WLPUB_CUR_ETHERADDR(pub)	((uint8 *)(pub) + 0x08)
#define WLPUB_UNIT(pub)			(*(uint *)((uint8 *)(pub) + 0x10))
#define WLPUB_UP(pub)			(*(volatile bool *)((uint8 *)(pub) + 0x1c))
/* ultimo erro BCME_*: o utilitario wl le pela iovar "bcmerror" */
#define WLPUB_BCMERROR(pub)		(*(int *)((uint8 *)(pub) + 0x80))
/* pub->sih (si_t *) */
#define WLPUB_SIH(pub)			(*(void **)((uint8 *)(pub) + 0xf8))

/*
 * flag que o wl_start antigo liga no pkttag (cb[0..3]) de todo pacote
 * que vem da pilha, depois do PKTFRMNATIVE
 */
#define WLPKTTAG_FLAG_FROM_STACK	0x100

/* registro de objetos (WL_OBJ_REGISTRY): chaves usadas pelo wl_attach */
#define OBJR_ENTRIES		33
#define OBJR_SELF		0
#define OBJR_WL_LIST		32	/* lista de wl_info, terminada em NULL */
#define OBJR_WL_LIST_SIZE	8

#define WLC_IOCTL_MAXLEN_ABI		8192

/* bustype (bcmdevs.h) */
#ifndef PCI_BUS
#define PCI_BUS		1
#endif

/* ioctls WLC_* usados aqui (wlioctl.h) */
#define WLC_SET_PROMISC_ABI	10

/* wl_get_ifctx() */
#define IFCTX_NETDEV		3

/* ---- camada de SO -> nucleo ---- */
extern void *obj_registry_alloc(osl_t *osh, int entries);
extern void obj_registry_free(void *objr, osl_t *osh);
extern int obj_registry_set(void *objr, int key, void *value);
extern void *obj_registry_get(void *objr, int key);
extern int obj_registry_ref(void *objr, int key);
extern int obj_registry_unref(void *objr, int key);
extern void *wlc_attach(void *wl, uint16 vendor, uint16 device, uint unit,
	bool piomode, osl_t *osh, void *regsva, uint bustype, void *btparam,
	void *objr, uint *perr);
extern uint wlc_detach(struct wlc_info *wlc);
extern wlc_pub_t *wlc_pub(void *wlc);
extern bool wlc_chipmatch(uint16 vendor, uint16 device);
extern int wlc_up(struct wlc_info *wlc);
extern uint wlc_down(struct wlc_info *wlc);
extern void wlc_init(struct wlc_info *wlc);
extern void wlc_reset(struct wlc_info *wlc);
extern bool wlc_isr(struct wlc_info *wlc, bool *wantdpc);
extern bool wlc_dpc(struct wlc_info *wlc, bool bounded, void *dpc);
extern void wlc_intrson(struct wlc_info *wlc);
extern uint32 wlc_intrsoff(struct wlc_info *wlc);
extern void wlc_intrsrestore(struct wlc_info *wlc, uint32 macintmask);
extern bool wlc_intrsupd(struct wlc_info *wlc);
extern bool wlc_sendpkt(struct wlc_info *wlc, void *sdu, struct wlc_if *wlcif);
extern int wlc_ioctl(struct wlc_info *wlc, int cmd, void *arg, int len,
	struct wlc_if *wlcif);
extern int wlc_get(struct wlc_info *wlc, int cmd, int *arg);
extern int wlc_set(struct wlc_info *wlc, int cmd, int arg);
extern int wlc_iovar_op(struct wlc_info *wlc, const char *name, void *params,
	int p_len, void *arg, int len, bool set, struct wlc_if *wlcif);
extern int wlc_iovar_getint(struct wlc_info *wlc, const char *name, int *arg);
extern int wlc_iovar_setint(struct wlc_info *wlc, const char *name, int arg);
extern struct wlc_if *wlc_wlcif_get_by_index(struct wlc_info *wlc, uint idx);
typedef void (*wl_watchdog_fn_t)(void *handle);
extern int wlc_module_register(wlc_pub_t *pub, const void *iovars,
	const char *name, void *hdl, void *iovar_fn,
	wl_watchdog_fn_t watchdog_fn, void *up_fn, void *down_fn);
extern int wlc_module_unregister(wlc_pub_t *pub, const char *name, void *hdl);

/* ---- nucleo -> camada de SO (implementadas em wl_linux.c) ---- */
extern void wl_init(struct wl_info *wl);
extern uint wl_reset(struct wl_info *wl);
extern void wl_intrson(struct wl_info *wl);
extern uint32 wl_intrsoff(struct wl_info *wl);
extern void wl_intrsrestore(struct wl_info *wl, uint32 macintmask);
extern int wl_up(struct wl_info *wl);
extern void wl_down(struct wl_info *wl);
extern void wl_event(struct wl_info *wl, char *ifname, wlc_event_t *e);
extern void wl_event_sync(struct wl_info *wl, char *ifname, wlc_event_t *e);
extern void wl_dump_ver(struct wl_info *wl, struct bcmstrbuf *b);
extern void wl_txflowcontrol(struct wl_info *wl, struct wl_if *wlif, bool state,
	int prio);
extern bool wl_alloc_dma_resources(struct wl_info *wl, uint dmaddrwidth);
extern struct wl_timer *wl_init_timer(struct wl_info *wl, void (*fn)(void *arg),
	void *arg, const char *name);
extern void wl_free_timer(struct wl_info *wl, struct wl_timer *timer);
extern void wl_add_timer(struct wl_info *wl, struct wl_timer *timer, uint ms,
	int periodic);
extern bool wl_del_timer(struct wl_info *wl, struct wl_timer *timer);
extern void wl_sendup(struct wl_info *wl, struct wl_if *wlif, void *p, int numpkt);
extern char *wl_ifname(struct wl_info *wl, struct wl_if *wlif);
extern struct wl_if *wl_add_if(struct wl_info *wl, struct wlc_if *wlcif,
	uint unit, struct ether_addr *remote);
extern void wl_del_if(struct wl_info *wl, struct wl_if *wlif);
extern void *wl_get_ifctx(struct wl_info *wl, int ctx_id, struct wl_if *wlif);
extern void wl_monitor(struct wl_info *wl, wl_rxsts_t *rxsts, void *p);
extern void wl_set_monitor(struct wl_info *wl, int val);
extern int wl_osl_pcie_rc(struct wl_info *wl, uint op, int param);
/* novas no 9.10 */
extern void *wl_netdev_get(struct wl_info *wl);
extern void wl_update_if(struct wl_info *wl, struct wlc_if *wlcif,
	struct wl_if *wlif, void *arg);
extern uint wl_set_pktlen(osl_t *osh, void *p, uint len);
extern void *wl_get_pktbuffer(osl_t *osh, uint len);
extern uint wl_buf_to_pktcopy(osl_t *osh, void *p, uchar *buf, int len,
	uint offset);

#endif /* _WL_ABI_H_ */
