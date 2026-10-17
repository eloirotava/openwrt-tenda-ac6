// SPDX-License-Identifier: GPL-2.0
/*
 * shim.c - simbolos que o nucleo binario do wl (wl.ko de fabrica do Tenda
 * AC6, compilado contra o kernel 2.6.36.4brcmarm) chama direto e que nao
 * existem, ou mudaram, no 6.12.
 *
 * scripts/prep-core.sh renomeia no nucleo (objcopy --redefine-sym):
 *   printk             -> wl_printk
 *   warn_slowpath_null -> wl_warn_slowpath_null
 *   __arm_ioremap      -> wl_arm_ioremap
 *   outer_cache        -> wl_outer_cache
 */

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/printk.h>
#include <linux/io.h>
#include <linux/netdevice.h>
#include <linux/dma-mapping.h>
#include <linux/string.h>

#include "wl_shim.h"

/* o printk do 2.6.36 era funcao; no 6.12 e macro sobre _printk */
int wl_printk(const char *fmt, ...)
{
	va_list args;
	int r;

	va_start(args, fmt);
	r = vprintk(fmt, args);
	va_end(args);
	return r;
}

/* WARN_ON() do 2.6.36 (sem formato) */
void wl_warn_slowpath_null(const char *file, int line)
{
	pr_warn_ratelimited("wl: WARN_ON em %s:%d\n", file, line);
}

/* __arm_ioremap(phys, size, MT_DEVICE): no 6.12 so ioremap() e exportado */
void __iomem *wl_arm_ioremap(phys_addr_t phys, size_t size, unsigned int mtype)
{
	return ioremap(phys, size);
}

/*
 * outer_cache do 2.6.36: o nucleo testa os ponteiros (inv/clean/flush/sync
 * do L2 externo) antes de chamar.  O BCM53573 e Cortex-A7, sem L2 externo
 * (PL310), e o layout da struct mudou no 6.12: uma tabela vazia propria
 * garante que o nucleo nunca chame nada.
 */
void *wl_outer_cache[16];

/* ARM removeu __memzero (o nucleo 2.6.36 ainda chama) */
void __memzero(void *p, size_t n)
{
	memset(p, 0, n);
}

/* aviso de STA entrando/saindo por netlink, especifico do firmware Tenda */
int eknetlink_sendmsg(void)
{
	return 0;
}

/* handle do CTF (aceleracao NAT da Broadcom): NULL = CTF desligado */
void *kcih;

/* EMF / IGS (snooping multicast da Broadcom): desligados */
int emfc_init(void *a, void *b, void *c, void *d, void *e, void *f, void *g)
{
	return 0;
}

void emfc_exit(void *emfc)
{
}

int emfc_input(void *emfc, void *skb, void *ifp, unsigned char *iph, int rt_port)
{
	return 0;	/* EMF_NOP: segue o caminho normal */
}

void emfc_cfg_request_process(void *cfg)
{
}

void *igsc_init(void *a, void *b, void *c, void *d, void *e)
{
	return NULL;
}

void igsc_exit(void *igsc)
{
}

int igsc_interface_rtport_del(void *igsc, void *ifp)
{
	return 0;
}

int igsc_sdb_interface_del(void *igsc, void *ifp)
{
	return 0;
}

/*
 * osl_cache_flush/inv chamam dma_sync_*() com device NULL, o que no
 * 6.x quebra.  osl_compat.h redireciona essas chamadas para ca.
 */
struct device *wl_dma_dev;

void wl_dma_sync_for_device(struct device *dev, dma_addr_t addr, size_t size,
	enum dma_data_direction dir)
{
	dev = dev ?: wl_dma_dev;
	if (dev)
		dma_sync_single_for_device(dev, addr, size, dir);
}

void wl_dma_sync_for_cpu(struct device *dev, dma_addr_t addr, size_t size,
	enum dma_data_direction dir)
{
	dev = dev ?: wl_dma_dev;
	if (dev)
		dma_sync_single_for_cpu(dev, addr, size, dir);
}
