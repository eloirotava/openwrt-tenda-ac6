// SPDX-License-Identifier: GPL-2.0
/*
 * oldstubs.c - simbolos do kernel 2.6.36 que so a camada de SO antiga do
 * wl.ko de fabrica referencia.  Essas funcoes antigas ficam no objeto, mas
 * ninguem as chama: o nucleo chama as wl_* fracas, que perdem para as de
 * wl_linux.c.  scripts/prep-core.sh renomeia esses simbolos para wlold_*
 * e aqui eles existem so para o modulo carregar; se alguma for chamada,
 * e porque uma entrada da camada antiga ficou viva: avisa e nao faz nada.
 */
#include <linux/module.h>
#include <linux/kernel.h>

static void wlold_called(const char *name)
{
	WARN(1, "wl: camada de SO antiga chamou %s\n", name);
}

#define WLOLD(name) \
	unsigned long wlold_##name(void); \
	unsigned long wlold_##name(void) \
	{ \
		wlold_called(#name); \
		return 0; \
	}

WLOLD(alloc_netdev_mq)
WLOLD(__copy_from_user)
WLOLD(__copy_to_user)
WLOLD(create_proc_entry)
WLOLD(del_timer)
WLOLD(dev_get_drvdata)
WLOLD(dev_set_drvdata)
WLOLD(dpsta_recv)
WLOLD(dpsta_register)
WLOLD(flush_scheduled_work)
WLOLD(__iounmap)
WLOLD(local_bh_disable)
WLOLD(local_bh_enable)
WLOLD(msecs_to_jiffies)
WLOLD(osl_ctfpool_add)
WLOLD(osl_ctfpool_cleanup)
WLOLD(osl_ctfpool_init)
WLOLD(osl_ctfpool_replenish)
WLOLD(preempt_schedule)
WLOLD(schedule_delayed_work)
WLOLD(schedule_work)
WLOLD(skb_put)
WLOLD(dev_alloc_skb)

/* variavel global do 2.6.36 (lida so no wl_attach antigo) */
unsigned long wlold_num_physpages;
