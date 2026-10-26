/*
 * wl_shim.h - simbolos que shim.c e osl_nvram.c exportam para o nucleo
 * binario e para o shared/ da Broadcom.
 */
#ifndef _WL_SHIM_H_
#define _WL_SHIM_H_

#include <linux/types.h>
#include <linux/gfp.h>
#include <linux/dma-direction.h>
#include <linux/compiler.h>

struct device;
struct net_device;

/* shim.c */
int wl_printk(const char *fmt, ...);
void wl_warn_slowpath_null(const char *file, int line);
void __iomem *wl_arm_ioremap(phys_addr_t phys, size_t size, unsigned int mtype);
extern void *wl_outer_cache[16];
void __memzero(void *p, size_t n);
int eknetlink_sendmsg(void);
extern void *kcih;
int emfc_init(void *a, void *b, void *c, void *d, void *e, void *f, void *g);
void emfc_exit(void *emfc);
int emfc_input(void *emfc, void *skb, void *ifp, unsigned char *iph,
	int rt_port);
void emfc_cfg_request_process(void *cfg);
void *igsc_init(void *a, void *b, void *c, void *d, void *e);
void igsc_exit(void *igsc);
int igsc_interface_rtport_del(void *igsc, void *ifp);
int igsc_sdb_interface_del(void *igsc, void *ifp);
extern struct device *wl_dma_dev;
extern u32 wl_pci_dma_offset;

/* osl_nvram.c */
char *nvram_get(const char *name);
int nvram_init(void *sih);
void nvram_exit(void *sih);
int nvram_match(const char *name, const char *match);
int nvram_getall(char *buf, int count);
void wl_nvram_free(void);

#endif /* _WL_SHIM_H_ */
