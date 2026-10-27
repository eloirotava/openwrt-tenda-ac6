/*
 * osl_compat.h - APIs do kernel 2.6.36 usadas pelo shared/ da Broadcom e
 * removidas ate o 6.12.  Incluido em todos os fontes (-include).
 */
#ifndef _OSL_COMPAT_H_
#define _OSL_COMPAT_H_

#include <linux/version.h>
#include <linux/pci.h>
#include <linux/dma-mapping.h>
#include <linux/mm.h>
#include <linux/vmalloc.h>
#include <linux/preempt.h>
#include <linux/irqflags.h>
#include <linux/io.h>

/*
 * dma_map_single() do 6.x recusa enderecos vmalloc (dev_WARN_ONCE
 * "rejecting DMA map of vmalloc memory" e devolve DMA_MAPPING_ERROR).  O
 * osl_dma_map() do linux_osl.c (proprietario) chama dma_map_single() direto
 * para buffers de RX que as vezes vivem em area vmalloc (visto na serial em
 * wlc_bmac_init -> _dma_rxfill -> osl_dma_map), deixando o buffer fora do
 * anel.  Como este cabecalho entra em todos os fontes (-include no Kbuild),
 * interceptamos dma_map_single(): para vmalloc que cabe numa pagina, mapeia
 * pela pagina; o caso linear normal (kmalloc/skb) segue no caminho padrao.
 */
static inline dma_addr_t osl_compat_map_single(struct device *dev, void *ptr,
	size_t size, enum dma_data_direction dir)
{
	if (is_vmalloc_addr(ptr)) {
		unsigned long off = offset_in_page(ptr);

		if (off + size <= PAGE_SIZE)
			return dma_map_page(dev, vmalloc_to_page(ptr), off,
				size, dir);
	}
	return dma_map_single_attrs(dev, ptr, size, dir, 0);
}
#undef dma_map_single
#define dma_map_single(d, p, s, r) \
	osl_compat_map_single((d), (p), (size_t)(s), (enum dma_data_direction)(r))

/* API DMA pci_* (removida no 5.18) */
#ifndef PCI_DMA_TODEVICE
#define PCI_DMA_BIDIRECTIONAL	DMA_BIDIRECTIONAL
#define PCI_DMA_TODEVICE	DMA_TO_DEVICE
#define PCI_DMA_FROMDEVICE	DMA_FROM_DEVICE
#define PCI_DMA_NONE		DMA_NONE

/*
 * recebem o device de DMA (osl_dmadev): no PCI e &pdev->dev, no core d11
 * do SoC (SI_BUS) e o dma_dev do bcma.  Usa GFP_KERNEL no probe (process
 * context) para nao esgotar o atomic coherent pool de 256 KiB no 2o radio.
 */
static inline void *pci_alloc_consistent(struct device *dev, size_t size,
	dma_addr_t *handle)
{
	gfp_t gfp = (in_atomic() || irqs_disabled()) ? GFP_ATOMIC : GFP_KERNEL;

	return dma_alloc_coherent(dev, size, handle, gfp | __GFP_ZERO);
}

static inline void pci_free_consistent(struct device *dev, size_t size,
	void *va, dma_addr_t handle)
{
	dma_free_coherent(dev, size, va, handle);
}

static inline dma_addr_t pci_map_single(struct device *dev, void *ptr,
	size_t size, int dir)
{
	return dma_map_single(dev, ptr, size, (enum dma_data_direction)dir);
}

static inline void pci_unmap_single(struct device *dev, dma_addr_t addr,
	size_t size, int dir)
{
	dma_unmap_single(dev, addr, size, (enum dma_data_direction)dir);
}

static inline int pci_map_sg(struct device *dev, struct scatterlist *sg,
	int nents, int dir)
{
	return dma_map_sg(dev, sg, nents, (enum dma_data_direction)dir);
}

static inline void pci_unmap_sg(struct device *dev, struct scatterlist *sg,
	int nents, int dir)
{
	dma_unmap_sg(dev, sg, nents, (enum dma_data_direction)dir);
}
#endif

#ifndef ioremap_nocache
#define ioremap_nocache(pa, sz)	ioremap((pa), (sz))
#endif

/*
 * Janela ACP (DMA coerente) do Cortex-A9 do BCM4708: o A7 do BCM53573 nao
 * tem, e a Asus desliga a WAR para o 47189 do mesmo jeito (BCA_HNDROUTER).
 */
#define ACP_WAR_ENAB()	0
#define ACP_WIN_LIMIT	0

/* virt_to_dma() saiu do ARM; e so usado com device NULL (ver shim.c) */
#ifndef virt_to_dma
#define virt_to_dma(dev, va)	((dma_addr_t)virt_to_phys(va))
#endif

struct device;
extern void wl_dma_sync_for_device(struct device *dev, dma_addr_t addr,
	size_t size, enum dma_data_direction dir);
extern void wl_dma_sync_for_cpu(struct device *dev, dma_addr_t addr,
	size_t size, enum dma_data_direction dir);
#ifndef WL_SHIM_NO_DMA_REDIRECT
#define dma_sync_single_for_device(d, a, s, dir) \
	wl_dma_sync_for_device((struct device *)(d), a, s, dir)
#define dma_sync_single_for_cpu(d, a, s, dir) \
	wl_dma_sync_for_cpu((struct device *)(d), a, s, dir)
#endif

/* pacote imitado para o nucleo binario (sem patch de sk_buff no kernel) */
extern u32 wl_pci_dma_offset;
#include "wl_pkt.h"

#endif /* _OSL_COMPAT_H_ */
