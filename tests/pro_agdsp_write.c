/* SPDX-License-Identifier: GPL-2.0-only */
#include <assert.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <errno.h>
#include <sys/types.h>
#include <pthread.h>
#define __iomem
#define AUDCP_BOOT_EACH_COPY_SIZE 4096
#define DIV_ROUND_UP(n, d) (((n) + (d) - 1) / (d))
#define memcpy_toio memcpy
#define mutex_lock pthread_mutex_lock
#define mutex_unlock pthread_mutex_unlock
struct device_attribute { int unused; };
struct audcp_boot_data {
	struct { unsigned int size; } lnode;
	int64_t ppos;
	void *base_addr_virt;
	unsigned int download_index;
	pthread_mutex_t load_lock;
};
struct device { struct audcp_boot_data *data; };
static void *dev_get_drvdata(struct device *d) { return d->data; }
#include "pro_agdsp_write.inc"
int main(void)
{
	unsigned char output[8193], input[8192];
	struct audcp_boot_data data = { .lnode.size = 8192, .base_addr_virt = output };
	struct device dev = { &data };
	memset(output, 0xcc, sizeof(output));
	for (size_t i = 0; i < sizeof(input); i++) input[i] = (unsigned char)(i * 7);
	pthread_mutex_init(&data.load_lock, NULL);
	/* Short writes must stay contiguous instead of advancing a page index. */
	assert(agdsp_store(&dev, NULL, (char *)input, 3) == 3);
	assert(agdsp_store(&dev, NULL, (char *)input + 3, 4096) == 4096);
	assert(agdsp_store(&dev, NULL, (char *)input + 4099, 4093) == 4093);
	assert(data.ppos == sizeof(input));
	assert(!memcmp(output, input, sizeof(input)));
	assert(output[8192] == 0xcc);
	assert(agdsp_store(&dev, NULL, "x", 1) == -EFBIG);
	assert(output[8192] == 0xcc);
	data.ppos = -1;
	assert(agdsp_store(&dev, NULL, "x", 1) == -EFBIG);
	data.ppos = 8193;
	assert(agdsp_store(&dev, NULL, "x", 1) == -EFBIG);
	/* Error exits must release the lock so retry does not deadlock. */
	assert(!pthread_mutex_trylock(&data.load_lock));
	pthread_mutex_unlock(&data.load_lock);
	dev.data = NULL;
	assert(agdsp_store(&dev, NULL, "x", 1) == -ENODEV);
	pthread_mutex_destroy(&data.load_lock);
	return 0;
}
