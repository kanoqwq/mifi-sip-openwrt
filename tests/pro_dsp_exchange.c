/* SPDX-License-Identifier: GPL-2.0-only */
#include <assert.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <sys/types.h>
#include "pro_audio_power.h"
typedef uint32_t u32;
typedef int32_t s32;
typedef uint64_t phys_addr_t;
#define AMSG_CH_MISC_CTRL 21
#define MISC_CMD_AGDSP_ACCESS_ADDR 0
#define MISC_CMD_AGDSP_EXCEPTION_INFO 1
#define IRAM_SHM_AGDSP_EXCEPTION_INFO 22
struct aud_smsg { u32 parameter3; };
static int locked, on_count, off_count, operations, fail_wake, fail_sleep;
struct agdsp_access { bool ready, pro_exchange_powered; struct { int lock; struct pro_audio_power power; } pd; };
static struct agdsp_access *g_agdsp_access;
#define spin_lock_irqsave(lock, flags) do { (void)(lock); flags=0; assert(!locked); locked=1; } while(0)
#define spin_unlock_irqrestore(lock, flags) do { (void)(lock); (void)(flags); assert(locked); locked=0; } while(0)
static int on(void *ctx) { (void)ctx; assert(locked); on_count++; return fail_wake ? -EIO : 0; }
static int off(void *ctx) { (void)ctx; assert(locked); off_count++; return fail_sleep ? -EBUSY : 0; }
#include "pro_agdsp_power.inc"
static int failure, opens, closes, sent;
static int aud_ipc_ch_open(int ch) { assert(ch==21); opens++; return failure==1 ? -EIO : 0; }
static int aud_ipc_ch_close(int ch) { assert(ch==21); closes++; return failure==7 ? -EIO : 0; }
static void agdsp_get_smem_addr(phys_addr_t *p) { *p=failure==2 ? 0 : 0x65009ff0; }
static phys_addr_t audio_mem_get_of_type(int type, int *size) { assert(type==22); *size=2048; return failure==5 ? (1ULL<<32) : 0x86684e10; }
static int aud_send_cmd_no_param_result(int ch,int cmd,u32 p,u32 size,u32 x,u32 y,int timeout,struct aud_smsg *reply)
{
    assert(!locked && g_agdsp_access->pd.power.active);
    assert(ch==21 && timeout==2000 && !x && !y);
    if (cmd==0) assert(p==0x65009ff0 && size==0);
    else assert(cmd==1 && p==0x86684e10 && size==2048);
    sent++;reply->parameter3=failure==4 ? -1 : 0;
    return (failure==3 || (failure==6 && cmd==1)) ? -ETIMEDOUT : 0;
}
struct audcp_boot_data { unsigned int ppos; struct { unsigned int size; } lnode; bool pro_boot_snapshot, pro_boot_touched; ssize_t pro_boot_result; int load_lock; };
struct device { struct audcp_boot_data *data; };
struct device_attribute { int unused; };
static struct audcp_boot_data *dev_get_drvdata(struct device *dev) { return dev->data; }
static bool sysfs_streq(const char *a,const char *b) { return !strcmp(a,b); }
static void mutex_lock(int *p) { assert(!*p); *p=1; }
static void mutex_unlock(int *p) { assert(*p); *p=0; }
#include "pro_dsp_exchange.inc"
static int op(void *ctx) { (void)ctx; assert(!locked); operations++; return -EIO; }
int main(void)
{
    struct agdsp_access access={.ready=true,.pd={.power={.on=on,.off=off}}};
    struct audcp_boot_data boot={.ppos=4096,.lnode.size=4096,.pro_boot_snapshot=true,.pro_boot_result=1};
    struct device dev={.data=&boot};
    g_agdsp_access=&access;
    for (failure=0;failure<=7;failure++) {
        opens=closes=sent=0;
        ssize_t result=exchange_store(&dev,NULL,"1",1);
        assert(failure ? result<0 : result==1);
        assert(opens==1 && closes==(failure==1 ? 0 : 1));
        assert(!access.pd.power.active && !access.pro_exchange_powered && !locked && !boot.load_lock);
    }
    int prior=opens;
    assert(exchange_store(&dev,NULL,"0",1)==-EINVAL && opens==prior);
    boot.pro_boot_snapshot=false;
    assert(exchange_store(&dev,NULL,"1",1)==-ENODATA && opens==prior);
    assert(exchange_store(&dev,NULL,"restart",7)==-EINVAL && opens==prior);
    assert(attach_store(&dev,NULL,"1",1)==-EBUSY && opens==prior);
    boot.ppos=0;boot.pro_boot_touched=true;
    assert(attach_store(&dev,NULL,"1",1)==-EBUSY && opens==prior);
    boot.pro_boot_touched=false;
    assert(attach_store(&dev,NULL,"restart",7)==-EINVAL && opens==prior);
    for (failure=0;failure<=7;failure++) {
        opens=closes=sent=0;
        ssize_t result=attach_store(&dev,NULL,"1",1);
        assert(failure ? result<0 : result==1);
        assert(opens==1 && closes==(failure==1 ? 0 : 1));
        assert(!access.pd.power.active && !access.pro_exchange_powered && !locked && !boot.load_lock);
        assert(!boot.ppos && !boot.pro_boot_touched && !boot.pro_boot_snapshot);
    }
    fail_wake=1;operations=0;
    assert(pro_agdsp_with_power(op,NULL)==-EIO && !operations && !access.pd.power.active);
    fail_wake=0;fail_sleep=1;
    assert(pro_agdsp_with_power(op,NULL)==-EIO && access.pro_exchange_powered && access.pd.power.active==1);
    int prior_on=on_count;
    fail_sleep=0;
    assert(pro_agdsp_with_power(op,NULL)==-EIO && !access.pro_exchange_powered && !access.pd.power.active);
    assert(prior_on==on_count && !locked);
    return 0;
}
