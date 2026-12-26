/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef PRO_SUPPLY_REFS_H
#define PRO_SUPPLY_REFS_H
#ifdef __KERNEL__
#include <linux/errno.h>
#else
#include <errno.h>
#endif

/* Consumer ownership, not regulator_is_enabled()'s shared hardware state.
 * The caller holds its mutex. Each successful regulator operation has a
 * matching reference; a failed transition leaves ownership unchanged. */
struct pro_supply_refs { unsigned int count; };

static inline int pro_supply_enable(struct pro_supply_refs *refs,
				    int (*enable)(void *), void *context)
{
	int ret;
	if (refs->count == ~0U)
		return -EOVERFLOW;
	ret = enable(context);
	if (!ret)
		refs->count++;
	return ret;
}

static inline int pro_supply_disable(struct pro_supply_refs *refs,
				     int (*disable)(void *), void *context)
{
	int ret;
	if (!refs->count)
		return -EINVAL;
	ret = disable(context);
	if (!ret)
		refs->count--;
	return ret;
}
#endif
