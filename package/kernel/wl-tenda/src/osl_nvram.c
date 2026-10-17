// SPDX-License-Identifier: GPL-2.0
/*
 * osl_nvram.c - nvram_get() para o shared/ da Broadcom em cima do
 * bcm47xx_nvram do OpenWrt (particao "nvram" do CFE).
 *
 * As variaveis de calibracao dos radios PCIe ficam em "pci/<dominio>/<bus>/"
 * ou, no formato compacto, em "<n>:" com devpath<n>=pci/<dominio>/<bus>/.
 * No kernel de fabrica (2.6.36 Broadcom) os cores do SoC eram o dominio 0
 * e o PCIe o 1; no 6.12 o PCIe e o dominio 0.  pcidom_offset corrige isso
 * nos nomes pci/N/... e, ao contrario, no valor de devpath<n>.
 */

#include <linux/module.h>
#include <linux/slab.h>
#include <linux/spinlock.h>
#include <linux/bcm47xx_nvram.h>

#include "wl_shim.h"

static int pcidom_offset = 1;
module_param(pcidom_offset, int, 0444);
MODULE_PARM_DESC(pcidom_offset, "soma ao dominio PCI em chaves pci/N/... (padrao 1)");

#define NVRAM_VAL_MAX	256
#define NVRAM_VAL_MAX_DP	64

struct nv_entry {
	struct nv_entry	*next;
	char		*name;
	char		*value;
};

static struct nv_entry *nv_cache;
static DEFINE_SPINLOCK(nv_lock);

static const char *nv_remap(const char *name, char *buf, size_t len)
{
	unsigned int dom;
	int n;

	if (!pcidom_offset || strncmp(name, "pci/", 4))
		return name;
	if (sscanf(name + 4, "%u%n", &dom, &n) != 1 || name[4 + n] != '/')
		return name;
	snprintf(buf, len, "pci/%u%s", dom + pcidom_offset, name + 4 + n);
	return buf;
}

/* "devpath<n>" (formato compacto das chaves "<n>:") */
static bool nv_is_devpath(const char *name)
{
	unsigned int n;
	int k;

	return sscanf(name, "devpath%u%n", &n, &k) == 1 && !name[k];
}

/* valor "pci/<dom>/..." com o dominio do kernel de fabrica -> o do 6.12 */
static void nv_unmap_value(char *val, size_t len)
{
	char tmp[NVRAM_VAL_MAX_DP];
	unsigned int dom;
	int k;

	if (!pcidom_offset || strncmp(val, "pci/", 4) ||
	    sscanf(val + 4, "%u%n", &dom, &k) != 1 || val[4 + k] != '/' ||
	    dom < pcidom_offset)
		return;
	snprintf(tmp, sizeof(tmp), "pci/%u%s", dom - pcidom_offset, val + 4 + k);
	strscpy(val, tmp, len);
}

/* o shared/ espera ponteiros validos ate o fim: guardamos em cache */
char *nvram_get(const char *name)
{
	char key[96], *val;
	const char *real;
	struct nv_entry *e;
	unsigned long flags;

	if (!name)
		return NULL;

	spin_lock_irqsave(&nv_lock, flags);
	for (e = nv_cache; e; e = e->next) {
		if (!strcmp(e->name, name)) {
			spin_unlock_irqrestore(&nv_lock, flags);
			return e->value;
		}
	}
	spin_unlock_irqrestore(&nv_lock, flags);

	val = kmalloc(NVRAM_VAL_MAX, GFP_ATOMIC);
	if (!val)
		return NULL;

	real = nv_remap(name, key, sizeof(key));
	if (bcm47xx_nvram_getenv(real, val, NVRAM_VAL_MAX) < 0) {
		kfree(val);
		return NULL;
	}
	if (nv_is_devpath(name))
		nv_unmap_value(val, NVRAM_VAL_MAX);

	e = kmalloc(sizeof(*e), GFP_ATOMIC);
	if (!e || !(e->name = kstrdup(name, GFP_ATOMIC))) {
		kfree(e);
		kfree(val);
		return NULL;
	}
	e->value = val;

	spin_lock_irqsave(&nv_lock, flags);
	e->next = nv_cache;
	nv_cache = e;
	spin_unlock_irqrestore(&nv_lock, flags);
	return val;
}

int nvram_init(void *sih)
{
	return 0;
}

void nvram_exit(void *sih)
{
}

int nvram_match(const char *name, const char *match)
{
	const char *val = nvram_get(name);

	return val && match && !strcmp(val, match);
}

/*
 * Todas as variaveis "nome=valor\0...\0\0".  O initvars_flash() do
 * bcmsrom.c filtra por "pci/<dominio>/<bus>/" ou pelo "<n>:" do devpath<n>
 * que casa com ele: aplica o pcidom_offset ao contrario nos dois.
 */
int nvram_getall(char *buf, int count)
{
	size_t len = 0, off = 0, n;
	const char *p, *end;
	char key[96];
	char *nv;

	nv = bcm47xx_nvram_get_contents(&len);
	if (!nv)
		return -ENODEV;

	end = nv + len;
	for (p = nv; p < end && *p; p += strlen(p) + 1) {
		const char *src = p;
		unsigned int dom;
		int k;

		if (pcidom_offset && !strncmp(p, "pci/", 4) &&
		    sscanf(p + 4, "%u%n", &dom, &k) == 1 && p[4 + k] == '/' &&
		    dom >= pcidom_offset) {
			snprintf(key, sizeof(key), "pci/%u", dom - pcidom_offset);
			n = strlen(key);
			if (off + n + strlen(p + 4 + k) + 2 > count)
				break;
			memcpy(buf + off, key, n);
			off += n;
			src = p + 4 + k;
		}
		if (!strncmp(p, "devpath", 7)) {
			const char *eq = strchr(p, '=');
			char name[24], val[NVRAM_VAL_MAX_DP];

			if (eq && eq - p < sizeof(name)) {
				memcpy(name, p, eq - p);
				name[eq - p] = '\0';
				if (nv_is_devpath(name)) {
					strscpy(val, eq + 1, sizeof(val));
					nv_unmap_value(val, sizeof(val));
					snprintf(key, sizeof(key), "%s=%s", name, val);
					src = key;
				}
			}
		}
		n = strlen(src) + 1;
		if (off + n + 1 > count)
			break;
		memcpy(buf + off, src, n);
		off += n;
	}
	buf[off] = '\0';
	bcm47xx_nvram_release_contents(nv);
	return 0;
}

void wl_nvram_free(void)
{
	struct nv_entry *e;

	while ((e = nv_cache)) {
		nv_cache = e->next;
		kfree(e->name);
		kfree(e->value);
		kfree(e);
	}
}
