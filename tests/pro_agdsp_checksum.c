/* SPDX-License-Identifier: GPL-2.0-only */
#include <assert.h>
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <sys/types.h>
#include <pthread.h>
typedef uint8_t u8;
typedef uint32_t u32;
#define __iomem
#define GFP_KERNEL 0
#define AUDCP_BOOT_EACH_COPY_SIZE 4096
#define mutex_lock pthread_mutex_lock
#define mutex_unlock pthread_mutex_unlock
#define sysfs_emit sprintf
#define min_t(type, a, b) ((type)(a) < (type)(b) ? (type)(a) : (type)(b))
static int fail_alloc, barriers, reads;
static void *kmalloc(size_t n, int flags) { (void)flags; return fail_alloc ? NULL : malloc(n); }
static void kfree(void *p) { free(p); }
static void wmb(void) { barriers++; }
static void memcpy_fromio(void *to, const void *from, size_t size)
{
	assert(barriers > 0 && size <= 4096);
	reads++;
	memcpy(to, from, size);
}
static u32 crc32_le(u32 crc, const u8 *data, size_t size)
{
	for (size_t i = 0; i < size; i++) {
		crc ^= data[i];
		for (int bit = 0; bit < 8; bit++)
			crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320U : 0);
	}
	return crc;
}
struct device_attribute { int unused; };
struct audcp_boot_data {
	struct { unsigned int size; } lnode;
	int64_t ppos;
	void *base_addr_virt;
	pthread_mutex_t load_lock;
};
struct device { struct audcp_boot_data *data; };
static void *dev_get_drvdata(struct device *dev) { return dev->data; }
#include "pro_agdsp_checksum.inc"
int main(void)
{
	char output[32];
	u8 input[8193];
	struct audcp_boot_data data = {.lnode.size = 9, .ppos = 9, .base_addr_virt = input};
	struct device dev = {&data};
	pthread_mutex_init(&data.load_lock, NULL);
	memcpy(input, "123456789", 9);
	assert(checksum_show(&dev, NULL, output) == 9);
	assert(!strcmp(output, "cbf43926\n"));
	memset(input, 0xa5, sizeof(input));
	data.lnode.size = data.ppos = sizeof(input);
	reads = 0;
	u32 expected = crc32_le(~0U, input, sizeof(input)) ^ ~0U;
	assert(checksum_show(&dev, NULL, output) == 9 && reads == 3);
	char reference[32];
	sprintf(reference, "%08x\n", expected);
	assert(!strcmp(output, reference));
	/* Partial upload and allocation errors cannot return a fake checksum. */
	data.ppos--;
	reads = 0;
	assert(checksum_show(&dev, NULL, output) == -ENODATA && !reads);
	assert(!pthread_mutex_trylock(&data.load_lock));
	pthread_mutex_unlock(&data.load_lock);
	fail_alloc = 1;
	assert(checksum_show(&dev, NULL, output) == -ENOMEM);
	dev.data = NULL;
	assert(checksum_show(&dev, NULL, output) == -ENODEV);
	pthread_mutex_destroy(&data.load_lock);
	return 0;
}
