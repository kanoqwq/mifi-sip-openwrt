/* SPDX-License-Identifier: GPL-2.0-only */
#include <assert.h>
#include "pro_supply_refs.h"
struct supply { int enables, disables, fail; };
static int enable(void *context)
{
	struct supply *s = context;
	s->enables++;
	return s->fail ? -EIO : 0;
}
static int disable(void *context)
{
	struct supply *s = context;
	s->disables++;
	return s->fail ? -EIO : 0;
}
int main(void)
{
	struct supply s = {0};
	struct pro_supply_refs refs = {0};
	/* Failed module initialization must not disable a merely acquired rail. */
	assert(pro_supply_disable(&refs, disable, &s) == -EINVAL);
	assert(!s.disables);
	s.fail = 1;
	assert(pro_supply_enable(&refs, enable, &s) == -EIO);
	assert(!refs.count);
	s.fail = 0;
	for (int i = 0; i < 1000; i++) {
		assert(!pro_supply_enable(&refs, enable, &s));
		assert(!pro_supply_enable(&refs, enable, &s));
		assert(refs.count == 2);
		assert(!pro_supply_disable(&refs, disable, &s));
		assert(refs.count == 1);
		assert(!pro_supply_disable(&refs, disable, &s));
		assert(!refs.count);
	}
	assert(!pro_supply_enable(&refs, enable, &s));
	s.fail = 1;
	assert(pro_supply_disable(&refs, disable, &s) == -EIO);
	assert(refs.count == 1);
	s.fail = 0;
	assert(!pro_supply_disable(&refs, disable, &s));
	assert(!refs.count);
	refs.count = ~0U;
	int before = s.enables;
	assert(pro_supply_enable(&refs, enable, &s) == -EOVERFLOW);
	assert(s.enables == before && refs.count == ~0U);
	return 0;
}
