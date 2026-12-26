/* SPDX-License-Identifier: GPL-2.0-only */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
typedef uint32_t u32;
typedef int irqreturn_t;
#define IRQ_HANDLED 1
#define SPRD_DMA_GLB_INT_MSK_STS 0
#define __ffs(v) __builtin_ctz(v)
enum sprd_dma_req_mode { REQUEST };
enum sprd_dma_int_type { COMPLETE };
struct virt_dma_desc { int callbacks; };
struct sprd_dma_desc { struct virt_dma_desc vd; };
struct sprd_dma_chn {
    struct { int lock; } vc;
    struct sprd_dma_desc *cur_desc;
    struct { unsigned long phy_addr; } linklist;
    int clears, starts;
};
struct sprd_dma_dev { void *glb_base; struct sprd_dma_chn channels[3]; };
static u32 readl(void *p) { return *(u32 *)p; }
static void spin_lock(int *v) { assert(!*v); *v=1; }
static void spin_unlock(int *v) { assert(*v); *v=0; }
static enum sprd_dma_int_type sprd_dma_get_int_type(struct sprd_dma_chn *c) { return COMPLETE; }
static enum sprd_dma_req_mode sprd_dma_get_req_type(struct sprd_dma_chn *c) { return REQUEST; }
static void sprd_dma_clear_int(struct sprd_dma_chn *c) { c->clears++; }
static void vchan_cyclic_callback(struct virt_dma_desc *d) { d->callbacks++; }
static void vchan_cookie_complete(struct virt_dma_desc *d) { d->callbacks++; }
static bool sprd_dma_check_trans_done(enum sprd_dma_int_type i, enum sprd_dma_req_mode r) { return true; }
static void sprd_dma_start(struct sprd_dma_chn *c) { c->starts++; }
#include "handler.inc"
int main(void)
{
    u32 pending=7;
    struct sprd_dma_desc cyclic={0}, normal={0};
    struct sprd_dma_dev dev={.glb_base=&pending};
    dev.channels[1].cur_desc=&cyclic;
    dev.channels[1].linklist.phy_addr=1;
    dev.channels[2].cur_desc=&normal;
    assert(dma_irq_handle(0,&dev)==IRQ_HANDLED);
    /* Channel zero has no descriptor: acknowledge it, then service both others. */
    if (dev.channels[0].clears!=1) return 1;
    assert(dev.channels[1].clears==1 && cyclic.vd.callbacks==1);
    assert(dev.channels[1].cur_desc==&cyclic);
    assert(dev.channels[2].clears==1 && normal.vd.callbacks==1);
    assert(!dev.channels[2].cur_desc && dev.channels[2].starts==1);
    for (int i=0;i<3;i++) assert(!dev.channels[i].vc.lock);
    pending=0;
    assert(dma_irq_handle(0,&dev)==IRQ_HANDLED);
    assert(cyclic.vd.callbacks==1 && normal.vd.callbacks==1);
    return 0;
}
