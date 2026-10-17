/*
 * wl_pkt.h - pacote "imitado" para o nucleo binario do wl, sem patch no
 * kernel.
 *
 * O nucleo binario (wlc_*, 9.10.178.27 do Tenda AC6) acessa o pacote por
 * offsets fixos do sk_buff do kernel 2.6.36.4brcmarm.  Em vez de mexer no
 * sk_buff do kernel, o nucleo e o codigo Broadcom compilado aqui
 * (shared/, wl_linux.c) trabalham com uma struct wl_pkt que tem esses
 * campos nesses offsets e aponta para o mesmo buffer de um sk_buff real
 * (sem copiar dados).  A conversao para o sk_buff real acontece so nas
 * bordas (wl_pkt.c): TX vindo da pilha, RX subindo a pilha e liberacao.
 *
 * Neste header:
 *  - sempre: a struct wl_pkt e os prototipos de wl_pkt.c;
 *  - fora de wl_pkt.c (WL_PKT_NATIVE nao definido): "struct sk_buff" vira
 *    "struct wl_pkt" e as funcoes de pacote do kernel usadas pelo codigo
 *    Broadcom viram as wlp_* que operam na imitacao.  Por isso todos os
 *    headers de kernel que esse codigo usa sao incluidos ANTES do #define.
 */
#ifndef _WL_PKT_H_
#define _WL_PKT_H_

#include <linux/types.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/moduleparam.h>
#include <linux/init.h>
#include <linux/errno.h>
#include <linux/string.h>
#include <linux/slab.h>
#include <linux/vmalloc.h>
#include <linux/mm.h>
#include <linux/highmem.h>
#include <linux/delay.h>
#include <linux/sched.h>
#include <linux/kthread.h>
#include <linux/timer.h>
#include <linux/workqueue.h>
#include <linux/wait.h>
#include <linux/spinlock.h>
#include <linux/semaphore.h>
#include <linux/interrupt.h>
#include <linux/random.h>
#include <linux/fs.h>
#include <linux/uaccess.h>
#include <linux/io.h>
#include <linux/pci.h>
#include <linux/dma-mapping.h>
#include <linux/skbuff.h>
#include <linux/netdevice.h>
#include <linux/etherdevice.h>
#include <linux/ethtool.h>
#include <linux/ieee80211.h>
#include <linux/if_ether.h>
#include <linux/ip.h>
#include <linux/ipv6.h>
#include <linux/tcp.h>
#include <linux/udp.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/version.h>
#include <asm/cacheflush.h>
#include <asm/cache.h>
#include <asm/memory.h>
#include <net/sock.h>

/* o sk_buff do kernel, para o codigo de fronteira */
typedef struct sk_buff wl_native_skb;

/*
 * Layout que o nucleo binario espera: sk_buff do 2.6.36.4brcmarm do Tenda
 * AC6 (PKTC, HNDCTF, CTFPOOL, CONFIG_XFRM; sem CTF_PPPOE/CTFMAP/BCMFA),
 * medido no desassembly do wl.ko 9.10.178.27.  Os campos marcados [n]
 * sao lidos/escritos pelo nucleo por offset; os demais so pelo codigo
 * Broadcom compilado aqui, que usa os nomes.
 */
struct wl_pkt {
	struct wl_pkt		*next;		/* 0x00 [n] */
	struct wl_pkt		*prev;		/* 0x04 [n] */
	unsigned char		pktc_cb[8];	/* 0x08 [n] */
	ktime_t			tstamp;		/* 0x10 */
	void			*sk;		/* 0x18 */
	struct net_device	*dev;		/* 0x1c */
	char			cb[48] __aligned(8); /* 0x20 [n] */
	unsigned long		_skb_refdst;	/* 0x50 */
	void			*sp;		/* 0x54 */
	void			*ctfpool;	/* 0x58 [n] */
	__u32			pktc_flags;	/* 0x5c [n] */
	void			*ctf_ipc_txif;	/* 0x60 */
	unsigned int		len;		/* 0x64 [n] */
	unsigned int		data_len;	/* 0x68 [n] */
	__u16			mac_len;	/* 0x6c */
	__u16			hdr_len;	/* 0x6e */
	__wsum			csum;		/* 0x70 */
	__u32			priority;	/* 0x74 [n] */
	__u8			flags1;		/* 0x78: local_df, cloned, ip_summed:2... */
	__u8			flags2;		/* 0x79: pkt_type:3, fclone:2... */
	__be16			protocol;	/* 0x7a */
	void			(*destructor)(struct wl_pkt *); /* 0x7c */
	int			skb_iif;	/* 0x80 */
	__u32			rxhash;		/* 0x84 */
	__u32			mark;		/* 0x88 */
	__u16			vlan_tci;	/* 0x8c */
	unsigned char		*transport_header; /* 0x90 */
	unsigned char		*network_header; /* 0x94 */
	unsigned char		*mac_header;	/* 0x98 */
	unsigned char		*tail;		/* 0x9c [n] */
	unsigned char		*end;		/* 0xa0 [n] */
	unsigned char		*head;		/* 0xa4 [n] */
	unsigned char		*data;		/* 0xa8 [n] */
	unsigned int		truesize;	/* 0xac */
	refcount_t		users;		/* 0xb0 */
	__u32			pad_b4[9];	/* 0xb4..0xd7: resto do sk_buff 2.6.36 */
	/* 0xd8..: nao existem no 2.6.36; estado da imitacao */
	wl_native_skb		*native;	/* 0xd8: o sk_buff real */
	__u32			magic;		/* 0xdc */
};

#define WL_PKT_MAGIC	0x77706b74	/* "wpkt" */

/* ip_summed:2 nos bits 2-3 de flags1 (CHECKSUM_* do 2.6.36 = do 6.12) */
#define WLP_IP_SUMMED_SHIFT	2

#define WL_PKT_AT(f, off) \
	static_assert(offsetof(struct wl_pkt, f) == (off), \
		"wl_pkt." #f " fora do offset do nucleo wl")
WL_PKT_AT(next, 0x00);
WL_PKT_AT(prev, 0x04);
WL_PKT_AT(pktc_cb, 0x08);
WL_PKT_AT(dev, 0x1c);
WL_PKT_AT(cb, 0x20);
WL_PKT_AT(ctfpool, 0x58);
WL_PKT_AT(pktc_flags, 0x5c);
WL_PKT_AT(len, 0x64);
WL_PKT_AT(data_len, 0x68);
WL_PKT_AT(priority, 0x74);
WL_PKT_AT(flags1, 0x78);
WL_PKT_AT(protocol, 0x7a);
WL_PKT_AT(mark, 0x88);
WL_PKT_AT(tail, 0x9c);
WL_PKT_AT(end, 0xa0);
WL_PKT_AT(head, 0xa4);
WL_PKT_AT(data, 0xa8);
WL_PKT_AT(users, 0xb0);
WL_PKT_AT(native, 0xd8);

/* fronteira (wl_pkt.c) */
struct wl_pkt *wlp_from_native(wl_native_skb *skb);
wl_native_skb *wlp_to_native(struct wl_pkt *p);
struct wl_pkt *wlp_dev_alloc(unsigned int len);
void wlp_free(struct wl_pkt *p);
struct wl_pkt *wlp_copy(struct wl_pkt *p);
struct wl_pkt *wlp_realloc_headroom(struct wl_pkt *p, unsigned int headroom);
int wlp_pad(struct wl_pkt *p, int pad);
int wlp_init(void);
void wlp_exit(void);

/* operacoes so na imitacao (tambem chamadas pelo nucleo: prep-core.sh) */
void *wlp_push(struct wl_pkt *p, unsigned int n);
void *wlp_pull(struct wl_pkt *p, unsigned int n);

static inline void wlp_trim(struct wl_pkt *p, unsigned int len)
{
	p->len = len;
	p->tail = p->data + len;
}

static inline void *wlp_put(struct wl_pkt *p, unsigned int n)
{
	unsigned char *t = p->tail;

	p->tail += n;
	p->len += n;
	return t;
}

static inline void wlp_reserve(struct wl_pkt *p, int n)
{
	p->data += n;
	p->tail += n;
}

static inline int wlp_tailroom(const struct wl_pkt *p)
{
	return p->data_len ? 0 : p->end - p->tail;
}

#ifndef WL_PKT_NATIVE
/*
 * Codigo Broadcom (shared/, wl_linux.c): o pacote e a imitacao.  Os
 * headers de kernel acima ja foram processados com o sk_buff real.
 */
#define sk_buff				wl_pkt
#undef skb_push
#undef skb_pull
#undef __skb_trim
#undef skb_trim
#undef skb_put
#undef skb_reserve
#undef skb_tailroom
#undef skb_headroom
#undef skb_pad
#undef skb_realloc_headroom
#undef dev_alloc_skb
#undef __dev_alloc_skb
#undef dev_kfree_skb
#undef dev_kfree_skb_any
#undef kfree_skb
#undef __kfree_skb
#undef skb_clone
#undef pskb_copy
#undef skb_copy
#undef skb_orphan
#undef skb_is_nonlinear
#undef skb_shinfo
#define skb_shinfo(s)			((struct skb_shared_info *)NULL)
#define skb_push(s, n)			wlp_push((s), (n))
#define skb_pull(s, n)			wlp_pull((s), (n))
#define __skb_trim(s, l)		wlp_trim((s), (l))
#define skb_trim(s, l)			wlp_trim((s), (l))
#define skb_put(s, n)			wlp_put((s), (n))
#define skb_reserve(s, n)		wlp_reserve((s), (n))
#define skb_tailroom(s)			wlp_tailroom(s)
#define skb_headroom(s)			((unsigned int)((s)->data - (s)->head))
#define skb_pad(s, n)			wlp_pad((s), (n))
#define skb_realloc_headroom(s, n)	wlp_realloc_headroom((s), (n))
#define dev_alloc_skb(l)		wlp_dev_alloc(l)
#define __dev_alloc_skb(l, g)		wlp_dev_alloc(l)
#define dev_kfree_skb(s)		wlp_free(s)
#define dev_kfree_skb_any(s)		wlp_free(s)
#define kfree_skb(s)			wlp_free(s)
#define __kfree_skb(s)			wlp_free(s)
#define skb_clone(s, g)			wlp_copy(s)
#define pskb_copy(s, g)			wlp_copy(s)
#define skb_copy(s, g)			wlp_copy(s)
#define skb_orphan(s)			do { (s)->destructor = NULL; } while (0)
#define skb_is_nonlinear(s)		((s)->data_len != 0)
#endif /* !WL_PKT_NATIVE */

#endif /* _WL_PKT_H_ */
