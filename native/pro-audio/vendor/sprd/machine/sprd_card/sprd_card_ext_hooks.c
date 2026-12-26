// SPDX-License-Identifier: GPL-2.0-only
/*
 * Unisoc audio sound card ext hooks driver
 *
 * Copyright (C) 2024 Unisoc, Inc.
 */

#include "sprd-asoc-debug.h"
#define pr_fmt(fmt) pr_sprd_fmt("BOARD")""fmt

#include <linux/device.h>
#include <linux/gpio.h>
#include <linux/of.h>
#include <linux/module.h>
#include <linux/of_gpio.h>
#include <linux/platform_device.h>
#include <linux/spinlock.h>

#include "sprd-asoc-card-utils.h"
#include "sprd-asoc-common.h"
#include "sprd_card.h"

#define GENERAL_SPK_MODE 10
#define EN_LEVEL 1

#define STATE_VIRT_ON		-1
#define STATE_OFF		0
#define STATE_REAL_ON		1

struct sprd_asoc_ext_hook_map {
	const char *name;
	sprd_asoc_hook_func_t hook;
	int en_level;
};

enum {
	/* ext_ctrl_type */
	CELL_CTRL_TYPE,
	/* pa type select */
	CELL_HOOK,
	/* select mode */
	CELL_MODE,
	/* share gpio with */
	CELL_SHARE_GPIO,
	CELL_NUMBER,
};

struct sprd_asoc_hook_spk_priv {
	int gpio[BOARD_FUNC_MAX];
	int mode[BOARD_FUNC_MAX];
	bool gpio_requested[BOARD_FUNC_MAX];
	int state[BOARD_FUNC_MAX];
	int rcv_shared_multi_spk;
	spinlock_t lock;
};

static struct sprd_asoc_hook_spk_priv hook_spk_priv;

static void hook_gpio_pulse_control(unsigned int gpio, unsigned int mode)
{
	int i = 1;
	spinlock_t *lock = &hook_spk_priv.lock;
	unsigned long flags;

	spin_lock_irqsave(lock, flags);
	for (i = 1; i < mode; i++) {
		gpio_set_value(gpio, EN_LEVEL);
		udelay(2);
		gpio_set_value(gpio, !EN_LEVEL);
		udelay(2);
	}

	gpio_set_value(gpio, EN_LEVEL);
	spin_unlock_irqrestore(lock, flags);
}

static int hook_gpio_general_spk(int ctrl_type, int on, void *data)
{
	int gpio, mode;

	gpio = hook_spk_priv.gpio[ctrl_type];
	if (gpio < 0) {
		pr_err("%s: gpio is invalid!\n", __func__);
		return -EINVAL;
	}
	mode = hook_spk_priv.mode[ctrl_type];
	if (mode > GENERAL_SPK_MODE)
		mode = 0;
	pr_info("%s: ctrl_type: %d, gpio: %d, mode: %d, on: %d\n",
		 __func__, ctrl_type, gpio, mode, on);

	/* Off */
	if (!on) {
		hook_spk_priv.state[ctrl_type] = STATE_OFF;
		gpio_set_value(gpio, !EN_LEVEL);
		/* delay here in void turn off and turn on the pa too quickly */
		usleep_range(1000, 2000);
		return HOOK_OK;
	}

	/* On */
	hook_spk_priv.state[ctrl_type] = STATE_REAL_ON;
	hook_gpio_pulse_control(gpio, mode);

	/*
	 * When the first time open speaker path and play a very short sound,
	 * the sound can't be heard. So add a delay here to make sure the AMP
	 * is ready.
	 */
	msleep(22);

	return HOOK_OK;
}

static int hook_rcv_through_spk(int ctrl_type, int on, void *data)
{
	int spk1_mode = 0;

	/*
	 * rcv_shared_multi_spk = 0:
	 *    BOARD_FUNC_EAR output from BOARD_FUNC_SPK
	 *
	 * rcv_shared_multi_spk = 1:
	 *    BOARD_FUNC_EAR output both from BOARD_FUNC_SPK and BOARD_FUNC_SPK1
	 *    SPK1 is taken over by SPK and EAR, "speaker1 function" is invalid
	 *
	 *    the mode of SPK1 is the value config in dts when it used as SPK
	 *    the mode of SPK1 is over written by the value of EAR when it used as EAR
	 */

	/* speaker1 function is invalid if rcv_shared_multi_spk = 1 */
	if (hook_spk_priv.rcv_shared_multi_spk && ctrl_type == BOARD_FUNC_SPK1)
		return HOOK_OK;

	switch (ctrl_type) {
	case BOARD_FUNC_SPK:
		/* if ear already turned on when spk on, turn off ear and set to virtual on state */
		if (on && hook_spk_priv.state[BOARD_FUNC_EAR] == STATE_REAL_ON) {
			hook_gpio_general_spk(BOARD_FUNC_EAR, 0, data);
			if (hook_spk_priv.rcv_shared_multi_spk)
				hook_gpio_general_spk(BOARD_FUNC_SPK1, 0, data);
			hook_spk_priv.state[BOARD_FUNC_EAR] = STATE_VIRT_ON;
		}

		/* turn on spk or turn off spk */
		hook_gpio_general_spk(BOARD_FUNC_SPK, on, data);
		if (hook_spk_priv.rcv_shared_multi_spk)
			hook_gpio_general_spk(BOARD_FUNC_SPK1, on, data);

		/* if ear has turned to virtual on when spk off, restore ear to on */
		if (!on && hook_spk_priv.state[BOARD_FUNC_EAR] == STATE_VIRT_ON) {
			hook_gpio_general_spk(BOARD_FUNC_EAR, 1, data);
			if (hook_spk_priv.rcv_shared_multi_spk) {
				/* over write spk1 mode */
				spk1_mode = hook_spk_priv.mode[BOARD_FUNC_SPK1];
				hook_spk_priv.mode[BOARD_FUNC_SPK1] =
						hook_spk_priv.mode[BOARD_FUNC_EAR];
				hook_gpio_general_spk(BOARD_FUNC_SPK1, 1, data);
				/* restore spk1 mode */
				hook_spk_priv.mode[BOARD_FUNC_SPK1] = spk1_mode;
			}
		}
		break;
	case BOARD_FUNC_EAR:
		/* if spk already turn on, just set ear state */
		/* if spk no turned on, turn on / off ear normally */
		if (hook_spk_priv.state[BOARD_FUNC_SPK] == STATE_REAL_ON) {
			hook_spk_priv.state[BOARD_FUNC_EAR] = on ? STATE_VIRT_ON : STATE_OFF;
		} else {
			hook_gpio_general_spk(BOARD_FUNC_EAR, on, data);
			if (hook_spk_priv.rcv_shared_multi_spk) {
				/* over write spk1 mode */
				spk1_mode = hook_spk_priv.mode[BOARD_FUNC_SPK1];
				hook_spk_priv.mode[BOARD_FUNC_SPK1] =
						hook_spk_priv.mode[BOARD_FUNC_EAR];
				hook_gpio_general_spk(BOARD_FUNC_SPK1, on, data);
				/* restore spk1 mode */
				hook_spk_priv.mode[BOARD_FUNC_SPK1] = spk1_mode;
			}
		}
		break;
	default:
		hook_gpio_general_spk(ctrl_type, on, data);
		break;
	}

	pr_info("%s: ctrl_type = %d, on = %d, spk & spk1 & ear state = %d, %d, %d\n",
		__func__, ctrl_type, on, hook_spk_priv.state[BOARD_FUNC_SPK],
		hook_spk_priv.state[BOARD_FUNC_SPK1], hook_spk_priv.state[BOARD_FUNC_EAR]);

	return HOOK_OK;
}

static struct sprd_asoc_ext_hook_map ext_hook_arr[] = {
	{"general_speaker", hook_gpio_general_spk, EN_LEVEL},
	{"rcv_through_speaker", hook_rcv_through_spk, EN_LEVEL},
};

int sprd_asoc_card_parse_gpio_hook(struct device *dev)
{
	struct device_node *np = dev->of_node;
	const char *prop_pa_info = "sprd,spk-ext-pa-info";
	const char *prop_pa_gpio = "sprd,spk-ext-pa-gpio";
	unsigned long gpio_flag;
	unsigned int ext_ctrl_type, share_gpio, hook_sel, mode;
	int spk_cnt, elem_cnt, i, num, ret;
	u32 *buf;

	elem_cnt = of_property_count_u32_elems(np, prop_pa_info);
	if (elem_cnt <= 0) {
		dev_info(dev, "%s: Count '%s' failed!(%d)\n",
			__func__, prop_pa_info, elem_cnt);
		return -EINVAL;
	}

	if (elem_cnt % CELL_NUMBER) {
		dev_err(dev, "%s: Spk pa info is not a multiple of %d.\n",
			__func__, CELL_NUMBER);
		return -EINVAL;
	}

	spk_cnt = elem_cnt / CELL_NUMBER;
	if (spk_cnt > BOARD_FUNC_MAX) {
		dev_warn(dev, "%s: Speaker count %d is greater than %d!\n",
			__func__, spk_cnt, BOARD_FUNC_MAX);
		spk_cnt = BOARD_FUNC_MAX;
	}

	spin_lock_init(&hook_spk_priv.lock);

	buf = devm_kmalloc(dev, elem_cnt * sizeof(u32), GFP_KERNEL);
	if (!buf)
		return -ENOMEM;

	ret = of_property_read_u32_array(np, prop_pa_info, buf, elem_cnt);
	if (ret < 0)
		dev_err(dev, "%s: Read property '%s' failed!\n", __func__, prop_pa_info);

	for (i = 0; i < spk_cnt; i++) {
		num = i * CELL_NUMBER;

		/* Get the ctrl type */
		ext_ctrl_type = buf[CELL_CTRL_TYPE + num];
		if (ext_ctrl_type >= BOARD_FUNC_MAX) {
			dev_err(dev, "%s: Ext ctrl type %d is invalid!\n",
				__func__, ext_ctrl_type);
			return -EINVAL;
		}

		/* Get the selection of hook function */
		hook_sel = buf[CELL_HOOK + num];
		if (hook_sel >= ARRAY_SIZE(ext_hook_arr)) {
			dev_err(dev, "%s: Hook selection %d is invalid!\n",
				__func__, hook_sel);
			return -EINVAL;
		}
		sprd_asoc_ext_hook_register(ext_ctrl_type,
			ext_hook_arr[hook_sel].hook, NULL);

		/* Get the hook mode  */
		mode = buf[CELL_MODE + num];
		hook_spk_priv.mode[ext_ctrl_type] = mode;

		/* Process the shared gpio */
		share_gpio = buf[CELL_SHARE_GPIO + num];
		if (share_gpio > 0) {
			if (share_gpio > spk_cnt) {
				dev_err(dev, "%s: share_gpio %d is bigger than spk_cnt!\n",
					__func__, share_gpio);
				sprd_asoc_ext_hook_unregister(ext_ctrl_type,
						ext_hook_arr[hook_sel].hook);
				return -EINVAL;
			}
			hook_spk_priv.gpio[ext_ctrl_type] =
				hook_spk_priv.gpio[share_gpio - 1];
			continue;
		}

		ret = of_get_named_gpio(np, prop_pa_gpio, i);
		if (ret < 0) {
			dev_err(dev, "%s: Get gpio failed:%d!\n", __func__, ret);
			sprd_asoc_ext_hook_unregister(ext_ctrl_type,
					ext_hook_arr[hook_sel].hook);
			return ret;
		}
		hook_spk_priv.gpio[ext_ctrl_type] = ret;

		pr_info("%s: ext_ctrl_type = %d, hook_sel = %d, mode = %d, gpio = %d\n",
			__func__, ext_ctrl_type, hook_sel, mode, ret);

		gpio_flag = GPIOF_DIR_OUT;
		gpio_flag |= ext_hook_arr[hook_sel].en_level ?
			GPIOF_INIT_HIGH : GPIOF_INIT_LOW;
		ret = gpio_request_one(hook_spk_priv.gpio[ext_ctrl_type],
				       gpio_flag, NULL);
		dev_info(dev, "%s: Gpio[%d] request ret = %d\n", __func__, ext_ctrl_type, ret);
		if (ret == 0) {
			hook_spk_priv.gpio_requested[ext_ctrl_type] = true;
		} else if (ret < 0) {
			dev_err(dev, "%s: Gpio request[%d] failed:%d!\n",
				__func__, ext_ctrl_type, ret);
			hook_spk_priv.gpio_requested[ext_ctrl_type] = false;
			sprd_asoc_ext_hook_unregister(ext_ctrl_type,
					ext_hook_arr[hook_sel].hook);
			return ret;
		}

		/* parse rcv_shared_multi_spk */
		hook_spk_priv.rcv_shared_multi_spk =
			of_property_read_bool(np, "sprd,rcv_shared_multi_spk");
		dev_info(dev, "%s: rcv_shared_multi_spk = %d\n",
			__func__, hook_spk_priv.rcv_shared_multi_spk);
	}

	return 0;
}
EXPORT_SYMBOL(sprd_asoc_card_parse_gpio_hook);

int sprd_asoc_card_ext_hook_free_gpio(struct device *dev)
{
	struct device_node *np = dev->of_node;
	const char *prop_pa_info = "sprd,spk-ext-pa-info";
	int spk_cnt, elem_cnt, i, num;
	unsigned int ext_ctrl_type;
	int ret = 0;
	u32 *buf;

	elem_cnt = of_property_count_u32_elems(np, prop_pa_info);
	if (elem_cnt <= 0) {
		dev_info(dev, "%s: Count '%s' failed!(%d)\n",
			__func__, prop_pa_info, elem_cnt);
		return -EINVAL;
	}

	if (elem_cnt % CELL_NUMBER) {
		dev_err(dev, "%s: Spk pa info is not a multiple of %d.\n",
			__func__, CELL_NUMBER);
		return -EINVAL;
	}

	spk_cnt = elem_cnt / CELL_NUMBER;
	if (spk_cnt > BOARD_FUNC_MAX) {
		dev_warn(dev, "%s: Speaker count %d is greater than %d!\n",
			__func__, spk_cnt, BOARD_FUNC_MAX);
		spk_cnt = BOARD_FUNC_MAX;
	}

	buf = devm_kmalloc(dev, elem_cnt * sizeof(u32), GFP_KERNEL);
	if (!buf)
		return -ENOMEM;

	ret = of_property_read_u32_array(np, prop_pa_info, buf, elem_cnt);
	if (ret < 0)
		dev_err(dev, "%s: Read property '%s' failed!\n", __func__, prop_pa_info);

	for (i = 0; i < spk_cnt; i++) {
		num = i * CELL_NUMBER;

		/* Get the ctrl type */
		ext_ctrl_type = buf[CELL_CTRL_TYPE + num];
		if (ext_ctrl_type >= BOARD_FUNC_MAX) {
			dev_err(dev, "%s: Ext ctrl type %d is invalid!\n",
				__func__, ext_ctrl_type);
			return -EINVAL;
		}

		pr_info("%s: spk cnt = %d, ext_ctrl_type = %d\n", __func__, spk_cnt, ext_ctrl_type);

		if (hook_spk_priv.gpio_requested[ext_ctrl_type]) {
			gpio_free(hook_spk_priv.gpio[ext_ctrl_type]);
			hook_spk_priv.gpio_requested[ext_ctrl_type] = false;
			pr_info("%s: gpio_freed\n", __func__);
		}
	}

	return 0;
}
EXPORT_SYMBOL(sprd_asoc_card_ext_hook_free_gpio);

MODULE_ALIAS("platform:asoc-sprd-card");
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("ASoC SPRD sound card ext hooks");
MODULE_AUTHOR("Peng Lee <peng.lee@spreadtrum.com>");
