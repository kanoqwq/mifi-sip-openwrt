/* SPDX-License-Identifier: GPL-2.0-only */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define __init
#define __exit
#define module_init(x)
#define module_exit(x)
#define MODULE_DESCRIPTION(x)
#define MODULE_LICENSE(x)
#define pr_err(...) ((void)0)
struct platform_driver { int stage; };
struct platform_driver hfifo_ap_driver = {1}, audio_module_kctrl_driver = {2};
static int failed, active[7], next, removed[7], count;
static int acquire(int stage)
{
	assert(next++ == stage);
	if (stage == failed)
		return -stage;
	assert(!active[stage]);
	active[stage] = 1;
	return 0;
}
static void release(int stage)
{
	assert(active[stage]);
	active[stage] = 0;
	removed[count++] = stage;
}
static int platform_driver_register(struct platform_driver *p) { return acquire(p->stage); }
static void platform_driver_unregister(struct platform_driver *p) { release(p->stage); }
int sprd_audio_codec_init(void) { return acquire(3); }
int sprd_audio_platform_init(void) { return acquire(4); }
int sprd_audio_dai_init(void) { return acquire(5); }
int sprd_audio_card_init(void) { return acquire(6); }
void sprd_audio_codec_exit(void) { release(3); }
void sprd_audio_platform_exit(void) { release(4); }
void sprd_audio_dai_exit(void) { release(5); }
void sprd_audio_card_exit(void) { release(6); }
#include "pro_audio_stack_entry_test.inc"
int main(void)
{
	for (failed = 0; failed <= 6; failed++) {
		next = 1;
		count = 0;
		assert(pro_audio_stack_init() == -failed);
		if (!failed)
			pro_audio_stack_exit();
		int acquired = failed ? failed - 1 : 6;
		assert(count == acquired);
		for (int i = 0; i < acquired; i++)
			assert(removed[i] == acquired - i);
		for (int i = 1; i <= 6; i++)
			assert(!active[i]);
	}
	return 0;
}
