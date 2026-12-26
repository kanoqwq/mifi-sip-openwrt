/* SPDX-License-Identifier: GPL-2.0-only */
#include <assert.h>
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <string.h>
#include <errno.h>
typedef uint32_t u32;
typedef uint64_t phys_addr_t;
#define AMSG_CH_MISC_CTRL 21
#define MISC_CMD_AGDSP_ACCESS_ADDR 0
#define MISC_CMD_AGDSP_EXCEPTION_INFO 3
#define IRAM_SHM_AGDSP_EXCEPTION_INFO 23
struct device { const char *of_node; void *pm_domain; };
struct snd_soc_component { struct device *dev; };
struct snd_soc_card { struct device *dev; struct snd_soc_component *components[3]; int count; };
#define for_each_card_components(card, component) \
	for (int i = 0; i < (card)->count && ((component) = (card)->components[i]); i++)
static bool of_device_is_compatible(const char *node, const char *wanted)
{ return node && !strcmp(node, wanted); }
static int fail, active, channels, sent, puts, closes, requests;
static bool no_access;
static void (*cleanup)(void *);
static int pm_runtime_resume_and_get(struct device *dev)
{
	assert(dev && !active);
	requests++;
	if (fail == 1)
		return -EIO;
	active++;
	return 1; /* Positive PM success must not be treated as failure. */
}
static void pm_runtime_mark_last_busy(struct device *dev) { assert(dev && active); }
static int pm_runtime_put_sync(struct device *dev)
{
	assert(dev && active == 1);
	active--;
	puts++;
	return fail == 6 ? -EIO : 1;
}
static int aud_ipc_ch_open(int channel)
{
	assert(channel == 21 && active);
	if (fail == 2)
		return -ENOMEM;
	channels++;
	return 0;
}
static int aud_ipc_ch_close(int channel)
{
	assert(channel == 21 && channels == 1);
	channels--;
	closes++;
	return 0;
}
static void agdsp_get_smem_addr(phys_addr_t *addr)
{
	/* Like the stock helper, missing state leaves the caller's value alone. */
	if (!no_access)
		*addr = 0x123400;
}
static phys_addr_t audio_mem_alloc(int type, int *size)
{
	assert(type == 23 && active);
	*size = 2048;
	return 0x125000;
}
static int aud_send_cmd_no_param(int channel, int command, phys_addr_t addr,
				int size, int a, int b, int timeout)
{
	assert(active && channels == 1 && channel == 21);
	assert(a == 0 && b == 0 && timeout == 2000);
	sent++;
	assert(command == (sent == 1 ? 0 : 3));
	assert(addr == (sent == 1 ? 0x123400 : 0x125000));
	assert(size == (sent == 1 ? 0 : 2048));
	return ((fail == 3 && sent == 1) || (fail == 4 && sent == 2)) ? -EIO : 0;
}
static int devm_add_action_or_reset(struct device *dev, void (*action)(void *), void *context)
{
	assert(dev && !cleanup && !context);
	if (fail == 5) {
		action(context);
		return -ENOMEM;
	}
	cleanup = action;
	return 0;
}
#include "pro_card_bootstrap.inc"
int main(void)
{
	struct device be = {"unisoc,lark-be-dai", (void *)1}, dummy = {NULL, NULL};
	struct snd_soc_component cbe = {&be}, cdummy = {&dummy};
	struct snd_soc_card card = {.dev = &dummy, .components = {&cdummy, &cbe}, .count = 2};
	for (fail = 0; fail <= 6; fail++) {
		active = channels = sent = puts = closes = requests = 0;
		cleanup = NULL;
		int ret = pro_card_bootstrap(&card);
		assert((ret != 0) == (fail != 0));
		assert(requests == 1 && !active);
		assert(puts == (fail == 1 ? 0 : 1));
		if (cleanup) { cleanup(NULL); cleanup = NULL; }
		assert(!channels);
		assert(closes == (fail <= 2 && fail != 0 ? 0 : 1));
		assert(sent == (fail == 1 || fail == 2 ? 0 : fail == 3 ? 1 : 2));
	}
	fail = 0;
	no_access = true;
	sent = puts = closes = requests = 0;
	assert(pro_card_bootstrap(&card) == -ENODATA && !active && !channels && !sent);
	assert(puts == 1 && closes == 1 && !cleanup);
	requests = 0;
	card.count = 1;
	assert(pro_card_bootstrap(&card) == -ENODEV && !requests);
	card.count = 2;
	be.pm_domain = NULL;
	assert(pro_card_bootstrap(&card) == -ENODEV && !requests);
	return 0;
}
