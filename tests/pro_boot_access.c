/* SPDX-License-Identifier: GPL-2.0-only */
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <errno.h>
#include <sys/types.h>
struct agdsp_access {
	bool ready;
	bool auto_agcp_access;
	int spin_lock;
	int *agcp_ahb;
	unsigned int ap_access_ena_reg, ap_access_ena_mask;
};
static struct agdsp_access *g_agdsp_access;
static unsigned int value;
static int locked, updates, operations, fail;
#define spin_lock_irqsave(lock, flags) do { (void)(lock); flags = 0; assert(!locked); locked = 1; } while (0)
#define spin_unlock_irqrestore(lock, flags) do { (void)(lock); (void)(flags); assert(locked); locked = 0; } while (0)
static int regmap_read(int *map, unsigned int reg, unsigned int *out)
{
	assert(map && locked && reg == 0x321);
	if (fail == 1)
		return -EIO;
	*out = value;
	return 0;
}
static int regmap_update_bits(int *map, unsigned int reg, unsigned int mask, unsigned int bits)
{
	assert(map && locked && reg == 0x321 && mask == 0x40);
	updates++;
	if ((fail == 2 && updates == 1) || (fail == 4 && updates == 2))
		return -EIO;
	value = (value & ~mask) | (bits & mask);
	return 0;
}
static ssize_t operation(void *context)
{
	assert(context && (g_agdsp_access->auto_agcp_access || (locked && (value & 0x40))));
	operations++;
	return fail == 3 ? -EINVAL : 1;
}
#include "pro_boot_access.inc"
int main(void)
{
	int map;
	struct agdsp_access access = {.ready = true, .agcp_ahb = &map,
		.ap_access_ena_reg = 0x321, .ap_access_ena_mask = 0x40};
	g_agdsp_access = &access;
	for (fail = 0; fail <= 4; fail++) {
		for (int already_open = 0; already_open <= 1; already_open++) {
			unsigned int prior = 0x800 | (already_open ? 0x40 : 0);
			value = prior;
			updates = operations = 0;
			ssize_t ret = pro_agdsp_boot_access(operation, &map);
			assert(ret == (fail ? (fail == 3 ? -EINVAL : -EIO) : 1));
			assert(!locked);
			assert(operations == (fail == 1 || fail == 2 ? 0 : 1));
			if (fail != 4)
				assert(value == prior); /* Preserve existing ownership and other bits. */
		}
	}
	fail = 0;
	access.auto_agcp_access = true;
	updates = operations = 0;
	assert(pro_agdsp_boot_access(operation, &map) == 1);
	assert(!updates && operations == 1 && !locked);
	access.ready = false;
	assert(pro_agdsp_boot_access(operation, &map) == -ENODEV);
	g_agdsp_access = NULL;
	assert(pro_agdsp_boot_access(operation, &map) == -ENODEV);
	return 0;
}
