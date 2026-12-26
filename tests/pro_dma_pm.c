/* SPDX-License-Identifier: GPL-2.0-only */
#include <assert.h>
#include <stddef.h>
#include <stdbool.h>
#define __maybe_unused
#define dev_err(dev, fmt) ((void)(dev))
struct sprd_dma_dev { int *pro_irqs; unsigned int pro_nirqs; struct { void *dev; } dma_dev; };
struct device { struct sprd_dma_dev *data; };
static int sequence[8], used, wake_error;
static void *dev_get_drvdata(struct device *d) { return d->data; }
static void disable_irq(int irq) { assert(irq==1 || irq==2); sequence[used++]=1; }
static void sprd_dma_disable(struct sprd_dma_dev *d) { (void)d; sequence[used++]=2; }
static int sprd_dma_enable(struct sprd_dma_dev *d) { (void)d; sequence[used++]=3; return wake_error; }
static void enable_irq(int irq) { assert(irq==1 || irq==2); sequence[used++]=4; }
#include "irqs.inc"
#include "runtime.inc"
int main(void)
{
    int irqs[]={1,2};
    struct sprd_dma_dev dma={.pro_irqs=irqs,.pro_nirqs=2};
    struct device dev={.data=&dma};
    assert(!sprd_dma_runtime_suspend(&dev));
    assert(used==3 && sequence[0]==1 && sequence[1]==1 && sequence[2]==2);
    wake_error=-5;
    assert(sprd_dma_runtime_resume(&dev)==-5);
    assert(used==4 && sequence[3]==3);
    wake_error=0;
    assert(!sprd_dma_runtime_resume(&dev));
    assert(used==7 && sequence[4]==3 && sequence[5]==4 && sequence[6]==4);
    used=0;dma.pro_nirqs=0;
    assert(!sprd_dma_runtime_suspend(&dev));
    assert(!sprd_dma_runtime_resume(&dev));
    assert(used==2 && sequence[0]==2 && sequence[1]==3);
    return 0;
}
