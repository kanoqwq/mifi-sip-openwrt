/* SPDX-License-Identifier: GPL-2.0-only */
#include <assert.h>
#include "pro_audio_power.h"

struct hardware {
	int starts, stops, fail_start, fail_stop;
};
static int start(void *ctx)
{
	struct hardware *hw = ctx;
	hw->starts++;
	return hw->fail_start ? -EIO : 0;
}
static int stop(void *ctx)
{
	struct hardware *hw = ctx;
	hw->stops++;
	return hw->fail_stop ? -EBUSY : 0;
}
int main(void)
{
	struct hardware hw = {0};
	struct pro_audio_power pd = { .on = start, .off = stop, .context = &hw };
	bool capture = false, playback = false;

	/* Capture and playback may overlap: closing either must not cut off the
	 * remaining direction. Repeated operations must not leak references. */
	for (int i = 0; i < 1000; i++) {
		assert(!pro_audio_power_get(&pd, &capture));
		assert(!pro_audio_power_get(&pd, &capture));
		assert(!pro_audio_power_get(&pd, &playback));
		assert(pd.active == 2);
		assert(!pro_audio_power_put(&pd, &capture));
		assert(!pro_audio_power_put(&pd, &capture));
		assert(pd.active == 1 && playback);
		assert(hw.stops == i);
		assert(!pro_audio_power_put(&pd, &playback));
		assert(pd.active == 0);
	}
	assert(hw.starts == 1000 && hw.stops == 1000);

	/* A failed wake must not turn a failed probe into a fake active stream. */
	hw.fail_start = 1;
	assert(pro_audio_power_get(&pd, &capture) == -EIO);
	assert(!capture && !pd.active);
	hw.fail_start = 0;
	assert(!pro_audio_power_get(&pd, &capture));

	/* A failed idle transition must retain ownership and support retry. */
	hw.fail_stop = 1;
	assert(pro_audio_power_put(&pd, &capture) == -EBUSY);
	assert(capture && pd.active == 1);
	hw.fail_stop = 0;
	assert(!pro_audio_power_put(&pd, &capture));
	assert(!capture && !pd.active);

	/* Reject corrupt accounting and overflow without touching hardware. */
	capture = true;
	assert(pro_audio_power_put(&pd, &capture) == -EINVAL);
	capture = false;
	pd.active = ~0U;
	assert(pro_audio_power_get(&pd, &capture) == -EOVERFLOW);
	assert(!capture);
	return 0;
}
