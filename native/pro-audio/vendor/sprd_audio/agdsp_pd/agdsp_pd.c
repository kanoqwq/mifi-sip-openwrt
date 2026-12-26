/*
 * Unisoc AGDSP power domain driver
 *
 * SPDX-FileCopyrightText: 2019 Unisoc (Shanghai) Technologies Co., Ltd
 * SPDX-License-Identifier: GPL-2.0-only
 *
 */

#include <linux/delay.h>
#include <linux/errno.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/mfd/syscon.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/platform_device.h>
#include <linux/pm_domain.h>
#include <linux/regmap.h>
#include <linux/slab.h>
#include <linux/types.h>
#include <linux/debugfs.h>
#include <linux/hwspinlock.h>
#include <linux/io.h>
#include <linux/kthread.h>
#include <linux/of_device.h>
#include <linux/sched.h>
#include <linux/sipc.h>
#include <linux/mailbox_client.h>
#include <linux/mailbox_controller.h>
#include <linux/pm_runtime.h>
#include "agdsp_pd.h"
#include "audio-misc.h"
#include "audio_mem.h"

#ifdef pr_fmt
#undef pr_fmt
#endif

#define pr_fmt(fmt) "[Audio:agdsp-pd]: " fmt

enum agdsp_power_state {
	AGDSP_POWERUP = 0,
	AGDSP_POWERDOWN_IN_PROGRESS,
	AGDSP_POWERDOWN,
};

enum adcp_state {
	DEEP_SLEEP_STATE,
	XTL_WAIT_STATE,
	XTL_BUF_WAIT_STATE,
	DEEP_SLEEP_XTLON_STATE,
	PLL_PWR_WAIT_STATE,
	WAKEUP_STATE,
	WAKEUP_LOCK_STATE,
};

enum adsp_state {
	PD_WAKEUP_STATE = 0,
	PD_POWER_ON_SEQ_STATE = 1,
	PD_POWER_ON_M_STATE = 2,
	PD_RST_ASSERT_STATE = 3,
	PD_ISO_OFF_STATE = 6,
	PD_SHUTDOWN_STATE = 7,
	PD_ACTIVE_STATE = 8,
	PD_STANDBY_STATE = 9,
	PD_ISO_ON_STATE = 10,
	PD_RST_DEASSERT_STATE = 11,
	PD_POWER_OFF_M_STATE = 13,
	PD_BISR_RST_STATE = 14,
	PD_BISR_PROC_STATE = 15,
	PD_POWER_ON_STATE = 18,
	PD_POWER_OFF_STATE = 29,
};

/* flag for CMD/DONE msg type */
#define SMSG_CMD_AGDSP_ACCESS_INIT		0x0001
#define SMSG_DONE_AGDSP_ACCESS_INIT		0x0002
#define HWSPINLOCK_TIMEOUT		(5000)
#define AGCP_READL(addr)      readl((void __iomem *) (addr))
#define AGCP_WRITEL(b, addr)  writel(b, (void __iomem *)(addr))
#define AGDSP_ACCESS_DEBUG 0
#define TRY_CNT_MAX 100000

#if AGDSP_ACCESS_DEBUG
#define pr_dbg(fmt, ...) pr_err(fmt, ##__VA_ARGS__)
#else
#define pr_dbg(fmt, ...) pr_debug(fmt, ##__VA_ARGS__)
#endif

struct agdsp_access_state {
	int32_t ap_enable_cnt;
	int32_t cp_enable_cnt;
};

struct agdsp_access {
	struct agdsp_access_state *state;
	u32 smem_phy_addr;
	u32 smem_size;
	u32 ddr_addr_offset;
	struct task_struct *thread;
	int ready;
	uint8_t dst;
	uint8_t channel;
	uint8_t mbx_core;
	struct regmap *agcp_ahb;
	struct regmap *pmu_apb;
	struct regmap *audcp_glb;
	struct regmap *audcp_clk_rf;
	struct regmap *audcp_dvfs_apb_rf;
	struct regmap *audcp_apb;
	u32 auto_agcp_access;
	u32 audcp_pmu_sleep_ctrl_reg;
	u32 audcp_pmu_sleep_ctrl_deepslp_mask;
	u32 audcp_pmu_slp_status_reg;
	u32 audcp_pmu_slp_status_mask;
	u32 audcp_pmu_pwr_status4_reg;
	u32 audcp_pmu_sys_slp_state_mask;
	u32 audcp_pmu_pwr_status3_reg;
	u32 audcp_pmu_slp_state_mask;
	u32 audcp_pmu_pwr_hifi_status_reg;
	u32 audcp_pmu_audio_sys_mask;
	u32 audcp_pmu_audio_dsp_mask;
	u32 ap_access_ena_reg;
	u32 ap_access_ena_mask;
	spinlock_t spin_lock;
	struct generic_pm_domain pd;
	phys_addr_t agdsp_access_en_phys;
	void __iomem *agdsp_access_en_addr;
};

/* mem layout for agdsp access */
struct agdsp_access_state_layout {
	int agdsp_access_enable;
	int agdsp_power_state;
};

static struct agdsp_access *g_agdsp_access;
static struct mbox_chan *g_agdsp_mboxchan;
static int msg_index;
static send_timestamp_to_dsp_t *send_timestamp_to_dsp_func;
static void *send_timestamp_to_dsp_data;

void agdsp_set_mboxchan(struct mbox_chan *mboxchan)
{
	g_agdsp_mboxchan = mboxchan;
}
EXPORT_SYMBOL(agdsp_set_mboxchan);

void agdsp_get_smem_addr(phys_addr_t *agdsp_access_en_phys)
{
	struct agdsp_access *dsp_ac = g_agdsp_access;

	if (dsp_ac && dsp_ac->agdsp_access_en_phys)
		*agdsp_access_en_phys = dsp_ac->agdsp_access_en_phys;
}
EXPORT_SYMBOL(agdsp_get_smem_addr);

void agdsp_register_send_timestamp_to_dsp(send_timestamp_to_dsp_t *func, void *data)
{
	if (!func)
		return;
	send_timestamp_to_dsp_func = func;
	send_timestamp_to_dsp_data = data;

	pr_info("%s ok\n", __func__);
}
EXPORT_SYMBOL(agdsp_register_send_timestamp_to_dsp);

static void send_timestamp_to_dsp(void)
{
	if (send_timestamp_to_dsp_func)
		send_timestamp_to_dsp_func(send_timestamp_to_dsp_data);
}

static int agdsp_can_access_lark(struct agdsp_access *dsp_ac)
{
	int ret = 0;
	int val = 0;

	ret = regmap_read(dsp_ac->pmu_apb,
		dsp_ac->audcp_pmu_pwr_hifi_status_reg, &val);
	if (ret != 0) {
		pr_err("%s, regmap_read audcp_pmu_pwr_hifi_status_reg error!\n",
		__func__);
		return 0;
	}
	if (((val & dsp_ac->audcp_pmu_audio_dsp_mask) >>
		(ffs(dsp_ac->audcp_pmu_audio_dsp_mask)-1))
				!= PD_WAKEUP_STATE)
		return 0;
	if (((val & dsp_ac->audcp_pmu_audio_sys_mask) >>
		(ffs(dsp_ac->audcp_pmu_audio_sys_mask)-1))
				!= PD_WAKEUP_STATE)
		return 0;

	/* all checks passed */
	return 1;
}

static int agdsp_can_access_whale(struct agdsp_access *dsp_ac)
{
	int ret = 0;
	int val = 0;

	if (!dsp_ac->auto_agcp_access) {
		ret = regmap_read(dsp_ac->agcp_ahb,
			dsp_ac->ap_access_ena_reg, &val);
		if (ret != 0) {
			pr_err("%s, regmap_read   AUDACCESS_APB_AGCP_CTRL error!\n",
			__func__);
			return 0;
		}
		if (!(dsp_ac->ap_access_ena_mask & val)) {
			pr_err("%s, AUDACCESS_APB_AGCP_ACCESS_EN not enable! value: %x\n",
				__func__, val);
			return 0;
		}
		pr_info("%s ap_access_ena_reg val = 0x%x\n", __func__, val);
	}

	ret = regmap_read(dsp_ac->pmu_apb,
		dsp_ac->audcp_pmu_sleep_ctrl_reg, &val);
	if (ret != 0) {
		pr_err("%s, regmap_read   AUDACCESS_APB_AGCP_CTRL error!\n",
		__func__);
		return 0;
	}
	if (val & dsp_ac->audcp_pmu_sleep_ctrl_deepslp_mask) {
		pr_err("%s, agdsp AUDACCESS_PMU_APB_AGCP_DEEP_SLEEP !value : %x\n",
		__func__, val);
		return 0;
	}
	pr_info("%s audcp_pmu_sleep_ctrl_reg val = 0x%x\n", __func__, val);

	ret = regmap_read(dsp_ac->pmu_apb,
		dsp_ac->audcp_pmu_slp_status_reg, &val);
	if (ret != 0) {
		pr_err("%s, regmap_read AUDACCESS_REG_SYS_SLP_STATUS!\n",
		       __func__);
		return 0;
	}
	if ((val & dsp_ac->audcp_pmu_slp_status_mask) >>
		((ffs(dsp_ac->audcp_pmu_slp_status_mask)-1)) !=
		WAKEUP_LOCK_STATE) {
		pr_err("%s, BIT_PMU_APB_AGCP_SYS_SLP_STATUS not enable! value: %x\n",
		__func__, val);
		return 0;
	}
	pr_info("%s audcp_pmu_slp_status_reg val = 0x%x\n", __func__, val);

	ret = regmap_read(dsp_ac->pmu_apb,
		dsp_ac->audcp_pmu_pwr_status4_reg, &val);
	if (ret != 0) {
		pr_err("%s, regmap_read AUDACCESS_REG_AGCP_DSP_STATE!\n",
		       __func__);
		return 0;
	}
	if (((val & dsp_ac->audcp_pmu_sys_slp_state_mask)
		>> (ffs(dsp_ac->audcp_pmu_sys_slp_state_mask)-1))
			!= PD_WAKEUP_STATE) {
		pr_err("%s, AUDACCESS_BIT_AGCP_DSP_STATE not enable! value: %x\n",
		__func__, val);
		return 0;
	}
	pr_info("%s audcp_pmu_pwr_status4_reg val = 0x%x\n", __func__, val);

	ret = regmap_read(dsp_ac->pmu_apb,
		dsp_ac->audcp_pmu_pwr_status3_reg, &val);
	if (ret != 0) {
		pr_err("%s, regmap_read   AUDACCESS_REG_AGCP_SYS_STATE!\n",
		       __func__);
		return 0;
	}
	if (((val & dsp_ac->audcp_pmu_slp_state_mask)
		>> (ffs(dsp_ac->audcp_pmu_slp_state_mask)-1))
			!= PD_WAKEUP_STATE) {
		pr_err("%s, AUDACCESS_BIT_AGCP_SYS_STATE not enable! value: %x\n",
		__func__, val);
		return 0;
	}
	pr_info("%s audcp_pmu_pwr_status3_reg val = 0x%x\n", __func__, val);

	/* all checks passed */
	return 1;
}

int agdsp_can_access(void)
{
	struct agdsp_access *dsp_ac = g_agdsp_access;

	if (IS_ENABLED(CONFIG_UNISOC_AUDIO_SOC_N5) || IS_ENABLED(CONFIG_UNISOC_AUDIO_SOC_L8))
		return agdsp_can_access_lark(dsp_ac);
	else
		return agdsp_can_access_whale(dsp_ac);
}
EXPORT_SYMBOL(agdsp_can_access);

static int sprd_agdsp_wait_pw_on(struct agdsp_access *dsp_ac)
{
	int cnt = 0;
	int val = 0;
	int ret = 0;

#if IS_ENABLED(CONFIG_UNISOC_AUDIO_SOC_N5) || IS_ENABLED(CONFIG_UNISOC_AUDIO_SOC_L8)
	do {
		cnt++;
		ret = regmap_read(dsp_ac->pmu_apb,
			dsp_ac->audcp_pmu_pwr_hifi_status_reg, &val);
		pr_dbg("%s, regmap_read val=0x%x!,mask:0x%x, ffs_mask:0x%x\n",
			__func__, val, dsp_ac->audcp_pmu_audio_dsp_mask,
			ffs(dsp_ac->audcp_pmu_audio_dsp_mask));
		if (ret != 0) {
			pr_err("%s, regmap_read error!\n", __func__);
			break;
		}
		/* 0: power up finished;7:power off */
		if (((val & dsp_ac->audcp_pmu_audio_dsp_mask) >>
			(ffs(dsp_ac->audcp_pmu_audio_dsp_mask)-1))
				== PD_WAKEUP_STATE)
			break;

		/*
		 * Do not need delay,
		 * normally we need read only one time
		 */
		udelay(5);
	} while (cnt < TRY_CNT_MAX);
	if (cnt == TRY_CNT_MAX) {
		pr_err("ERR: %s wait agdsp power up timeout!\n",
			__func__);
		return -EBUSY;
	}
#else
	do {
		cnt++;
		ret = regmap_read(dsp_ac->pmu_apb,
			dsp_ac->audcp_pmu_pwr_status4_reg, &val);
		pr_dbg("%s, regmap_read val=0x%x!,mask:%x, ffs_mask:%d\n",
			__func__, val,
			dsp_ac->audcp_pmu_sys_slp_state_mask,
			ffs(dsp_ac->audcp_pmu_sys_slp_state_mask));
		if (ret != 0) {
			pr_err("%s, regmap_read error!\n", __func__);
			break;
		}
		/* 0: power up finished;7:power off */
		if (((val & dsp_ac->audcp_pmu_sys_slp_state_mask) >>
			(ffs(dsp_ac->audcp_pmu_sys_slp_state_mask)-1))
				== PD_WAKEUP_STATE)
			break;

		/*
		 * Do not need delay,
		 * normally we need read only one time
		 */
		udelay(5);
	} while (cnt < TRY_CNT_MAX);
	if (cnt == TRY_CNT_MAX) {
		pr_err("ERR: %s wait agdsp power up timeout!\n",
			__func__);
		return -EBUSY;
	}
#endif

	pr_info("%s out: cnt = %d\n", __func__, cnt);
	return 0;
}

static int sprd_agdsp_pw_on(struct generic_pm_domain *domain)
{
	int ret = 0;
	int val = 0;
	int enable = 0;
	int cnt = 0;
	int agdsp_power_state;
	struct agdsp_access *dsp_ac = g_agdsp_access;
	static unsigned long long msg_val[MBOX_TX_QUEUE_LEN];

	pr_dbg("%s entry auto agcp access=%d\n", __func__, dsp_ac->auto_agcp_access);

	if (!dsp_ac) {
		pr_err("agdsp access not init, exit\n");
		return -EINVAL;
	}

	if (!dsp_ac->ready || !dsp_ac->state) {
		pr_err("agdsp access not ready, dsp_ac->ready=%d, dsp_ac->state=%p\n",
			dsp_ac->ready, dsp_ac->state);
		return -EPROBE_DEFER;
	}

	spin_lock(&dsp_ac->spin_lock);

	if (!dsp_ac->auto_agcp_access) {
		pr_dbg("sprd_agdsp_pw_on auto_agcp_access==0");
		ret = regmap_update_bits(dsp_ac->agcp_ahb,
			dsp_ac->ap_access_ena_reg,
			dsp_ac->ap_access_ena_mask,
			dsp_ac->ap_access_ena_mask);
		if (ret != 0) {
			pr_err("%s, regmap_update_bits AUDACCESS_APB_AGCP_CTRL error!\n",
			__func__);
			ret = -EINVAL;
			goto exit;
		}

		ret = regmap_read(dsp_ac->agcp_ahb,
			dsp_ac->ap_access_ena_reg, &val);
		if (ret != 0) {
			pr_err("%s, regmap_read AUDACCESS_APB_AGCP_CTRL error!\n",
				__func__);
			ret = -EINVAL;
			goto exit;
		}
		if (!(dsp_ac->ap_access_ena_mask & val)) {
			pr_err("%s, AUDACCESS_APB_AGCP_ACCESS_EN not enable! value: %x\n",
				__func__, val);
			ret = -EINVAL;
			goto exit;
		}
	}
	if (dsp_ac->state->ap_enable_cnt == 0) {
		/*
		 * send a mail to AGDSP to wake up it,
		 * 100 is an invalid command
		 */
#if IS_ENABLED(CONFIG_UNISOC_AUDIO_SOC_N5) || IS_ENABLED(CONFIG_UNISOC_AUDIO_SOC_L8)
		enable = 1;
		memcpy_toio(dsp_ac->agdsp_access_en_addr, &enable, sizeof(int));
		pr_info("%s, agdsp access enable in share mem = %d\n",
				__func__, AGCP_READL(dsp_ac->agdsp_access_en_addr));

		/* wait for AGDSP_POWERDOWN_IN_PROGRESS change into either powerup or powerdown */
		cnt = 0;
		do {
			cnt++;
			/* agdsp_power_state offset is 1 * sizeof(int) */
			/* ref to "struct agdsp_access_state" */
			agdsp_power_state = AGCP_READL(dsp_ac->agdsp_access_en_addr + sizeof(int));
			pr_info("%s, wait for agdsp change into either powerup or powerdown: agdsp_power_state = %d\n",
				__func__, agdsp_power_state);

			if (agdsp_power_state == AGDSP_POWERUP || agdsp_power_state == AGDSP_POWERDOWN)
				break;
			udelay(10);
		} while (cnt < TRY_CNT_MAX);
		if (cnt == TRY_CNT_MAX) {
			pr_err("ERR: %s wait for agdsp power up or power down timeout!!!\n", __func__);
			ret = -EBUSY;
			goto exit;
		}
#endif
		pr_dbg("sprd_agdsp_pw_on ap_enable_cnt==0");
		msg_val[msg_index] = 100;
		ret = mbox_send_message(g_agdsp_mboxchan, (void *)&msg_val[msg_index]);
		if (ret < 0) {
			pr_err("%s, mbox send message error! ret=%d\n", __func__, ret);
		}
		mbox_chan_txdone(g_agdsp_mboxchan, 0);
		msg_index++;
		if (msg_index >= MBOX_TX_QUEUE_LEN)
			msg_index = 0;
		udelay(20);

		ret = sprd_agdsp_wait_pw_on(dsp_ac);
		if (ret)
			goto exit;
	}

	AGCP_WRITEL(AGCP_READL(&dsp_ac->state->ap_enable_cnt) + 1,
		&dsp_ac->state->ap_enable_cnt);
	pr_dbg("%s out\n", __func__);

	/* send ap time to dsp */
	send_timestamp_to_dsp();

exit:
	spin_unlock(&dsp_ac->spin_lock);

	/* change register read from register */
	if (dsp_ac->audcp_glb)
		regcache_cache_only(dsp_ac->audcp_glb, false);
	if (dsp_ac->audcp_clk_rf)
		regcache_cache_only(dsp_ac->audcp_clk_rf, false);
	if (dsp_ac->audcp_dvfs_apb_rf)
		regcache_cache_only(dsp_ac->audcp_dvfs_apb_rf, false);
	if (dsp_ac->audcp_apb)
		regcache_cache_only(dsp_ac->audcp_apb, false);
	udelay(200);

	pr_info("%s, ap_enable_cnt=%d, cp_enable_cnt=%d\n",
		__func__, dsp_ac->state->ap_enable_cnt,
		dsp_ac->state->cp_enable_cnt);

	return ret;
}

static int sprd_agdsp_pw_off(struct generic_pm_domain *domain)
{
	int ret = 0;
	int enable;
	struct agdsp_access *dsp_ac = g_agdsp_access;
	static unsigned long long msg_val[MBOX_TX_QUEUE_LEN];

	msg_val[msg_index] = 200;

	pr_dbg("%s entry\n", __func__);
	if (!dsp_ac)
		return -EINVAL;

	if (!dsp_ac->ready || !dsp_ac->state)
		return -EINVAL;

	/* change register read from cache */
	if (dsp_ac->audcp_glb)
		regcache_cache_only(dsp_ac->audcp_glb, true);
	if (dsp_ac->audcp_clk_rf)
		regcache_cache_only(dsp_ac->audcp_clk_rf, true);
	if (dsp_ac->audcp_dvfs_apb_rf)
		regcache_cache_only(dsp_ac->audcp_dvfs_apb_rf, true);
	if (dsp_ac->audcp_apb)
		regcache_cache_only(dsp_ac->audcp_apb, true);
	udelay(200);

	spin_lock(&dsp_ac->spin_lock);

	if (AGCP_READL(&dsp_ac->state->ap_enable_cnt) > 0) {
		AGCP_WRITEL(AGCP_READL(&dsp_ac->state->ap_enable_cnt) - 1,
			&dsp_ac->state->ap_enable_cnt);
	}
	if (!dsp_ac->auto_agcp_access) {
		if ((AGCP_READL(&dsp_ac->state->ap_enable_cnt) == 0)) {
			ret = regmap_update_bits(dsp_ac->agcp_ahb,
				dsp_ac->ap_access_ena_reg,
				dsp_ac->ap_access_ena_mask, 0);
			pr_dbg("%s,update register AUDACCESS_APB_AGCP_CTRL, ret=%d\n",
				__func__, ret);
#if IS_ENABLED(CONFIG_UNISOC_AUDIO_SOC_N5) || IS_ENABLED(CONFIG_UNISOC_AUDIO_SOC_L8)
			/* set agdsp access enable to 0 */
			enable = 0;
			memcpy_toio(dsp_ac->agdsp_access_en_addr, &enable, sizeof(int));
			pr_info("%s, agdsp access enable in share mem = %d\n",
				__func__, AGCP_READL(dsp_ac->agdsp_access_en_addr));

			ret = mbox_send_message(g_agdsp_mboxchan, (void *)&msg_val[msg_index]);
			if (ret < 0)
				pr_err("%s, mbox send message error! ret=%d\n", __func__, ret);
			mbox_chan_txdone(g_agdsp_mboxchan, 0);
			msg_index++;
			if (msg_index >= MBOX_TX_QUEUE_LEN)
				msg_index = 0;
#endif
		}
	}

	spin_unlock(&dsp_ac->spin_lock);

	pr_info("%s,dsp_ac->state->ap_enable_cnt=%d,dsp_ac->state->cp_enable_cnt=%d.\n",
		__func__, dsp_ac->state->ap_enable_cnt,
		dsp_ac->state->cp_enable_cnt);

	return 0;
}

static int agdsp_pd_init(struct device_node *node, struct agdsp_access *dsp_ac,
		struct regmap *agcp_ahb, u32 auto_agcp_access)
{
	int ret = 0;
	unsigned int smem_size = 0;
	int enable;

	dsp_ac->state = kzalloc(sizeof(struct agdsp_access_state), GFP_KERNEL);
	if (!dsp_ac->state) {
		ret = -ENOMEM;
		goto error;
	}

	dsp_ac->state->ap_enable_cnt = 0;
	dsp_ac->state->cp_enable_cnt = 0;

	spin_lock_init(&dsp_ac->spin_lock);

	if (dsp_ac->auto_agcp_access == 0) {
		pr_dbg("agdsp access init, ready.\n");
		if (!dsp_ac->auto_agcp_access) {
			regmap_update_bits(dsp_ac->agcp_ahb,
				dsp_ac->ap_access_ena_reg,
				dsp_ac->ap_access_ena_mask, 0);
		}
	}

	dsp_ac->ready = true;

	dsp_ac->pd.name = kstrdup(node->name, GFP_KERNEL);
	dsp_ac->pd.power_off = sprd_agdsp_pw_off;
	dsp_ac->pd.power_on = sprd_agdsp_pw_on;
	dsp_ac->pd.flags |= GENPD_FLAG_IRQ_SAFE | GENPD_FLAG_ACTIVE_WAKEUP;
	ret = pm_genpd_init(&dsp_ac->pd, NULL, true);
	pr_info("%s, pm_genpd_init ret = %d\n", __func__, ret);
	ret = of_genpd_add_provider_simple(node, &dsp_ac->pd);
	pr_info("%s, of_genpd_add_provider_simple ret = %d\n", __func__, ret);

#if IS_ENABLED(CONFIG_UNISOC_AUDIO_SOC_N5) || IS_ENABLED(CONFIG_UNISOC_AUDIO_SOC_L8)
	/* agdsp access enable share mem alloc */
	dsp_ac->agdsp_access_en_phys = audio_mem_alloc(IRAM_SHM_AGDSP_ACCESS_ENABLE, &smem_size);
	if (dsp_ac->agdsp_access_en_phys && smem_size)
		dsp_ac->agdsp_access_en_addr = audio_mem_vmap(dsp_ac->agdsp_access_en_phys, smem_size, 0);

	if (!dsp_ac->agdsp_access_en_phys || IS_ERR(dsp_ac->agdsp_access_en_addr) || !smem_size) {
		pr_err("%s, agdsp_access_en mem alloc failed!\n", __func__);
		return -ENOMEM;
	}
	pr_info("%s, agdsp_access_en share mem size = %d, phys = 0x%x, addr = %p\n", __func__,
		smem_size, (unsigned int)dsp_ac->agdsp_access_en_phys, dsp_ac->agdsp_access_en_addr);

	/* make sure default value is 0 */
	enable = 0;
	memcpy_toio(dsp_ac->agdsp_access_en_addr, &enable, sizeof(int));
	memcpy_toio(dsp_ac->agdsp_access_en_addr + sizeof(int), &enable, sizeof(int));
	pr_info("%s, agdsp access enable in share mem = %d, agdsp power state in share mem = %d\n",
		__func__, AGCP_READL(dsp_ac->agdsp_access_en_addr), AGCP_READL(dsp_ac->agdsp_access_en_addr + sizeof(int)));
#endif

	return 0;
error:
	if (!dsp_ac->smem_phy_addr && dsp_ac->state) {
		kfree(dsp_ac->state);
		dsp_ac->state = NULL;
	}

	kfree(dsp_ac);
	pr_err("agdsp_access init failed, exit.ret:%d\n", ret);

	return ret;
}

static int agdsp_pd_parse_syscon(struct device_node *node, struct agdsp_access *dsp_ac)
{
	struct regmap *agcp_ahb;
	struct regmap *pmu_apb;
	struct regmap *regmap;

	/* must provide agcp_ahb & pmu_apb */
	agcp_ahb = syscon_regmap_lookup_by_phandle(node,
		"sprd,syscon-agcp-ahb");
	pmu_apb = syscon_regmap_lookup_by_phandle(node,
		"sprd,syscon-pmu-apb");
	if (IS_ERR(agcp_ahb) || IS_ERR(pmu_apb)) {
		pr_err("%s, ERROR: agcp-ahb or pmu_apb not exist!\n", __func__);
		return -EINVAL;
	}
	dsp_ac->agcp_ahb = agcp_ahb;
	dsp_ac->pmu_apb = pmu_apb;

	regmap = syscon_regmap_lookup_by_phandle(
		node, "sprd,syscon-agcp-glb");
	if (IS_ERR(regmap)) {
		pr_err("%s: Get the audcp glb syscon failed!\n", __func__);
		dsp_ac->audcp_glb = NULL;
	} else {
		dsp_ac->audcp_glb = regmap;
	}

	regmap = syscon_regmap_lookup_by_phandle(
		node, "sprd,syscon-clk-rf");
	if (IS_ERR(regmap)) {
		pr_err("%s: Get the audcp clk rf syscon failed!\n", __func__);
		dsp_ac->audcp_clk_rf = NULL;
	} else {
		dsp_ac->audcp_clk_rf = regmap;
	}

	regmap = syscon_regmap_lookup_by_phandle(
		node, "sprd,syscon-dvfs-apb");
	if (IS_ERR(regmap)) {
		pr_err("%s: Get the audcp dvfs apb rf syscon failed!\n", __func__);
		dsp_ac->audcp_dvfs_apb_rf = NULL;
	} else {
		dsp_ac->audcp_dvfs_apb_rf = regmap;
	}

	regmap = syscon_regmap_lookup_by_phandle(
		node, "sprd,syscon-agcp-apb");
	if (IS_ERR(regmap)) {
		pr_info("%s: Get the audcp apb syscon failed!\n", __func__);
		dsp_ac->audcp_apb = NULL;
	} else {
		dsp_ac->audcp_apb = regmap;
	}

	return 0;
}

static int agdsp_pd_parse_reg(struct device_node *node, struct agdsp_access *dsp_ac)
{
	struct regmap *regmap;
	unsigned int args[3] = {0};

	/* must provide ap_access_ena */
	regmap = syscon_regmap_lookup_by_phandle_args(node, "ap_access_ena",
		2, args);
	if (IS_ERR(regmap)) {
		pr_err("%s: ERROR: parse ap_access_ena fail!\n", __func__);
		return -EINVAL;
	}
	dsp_ac->ap_access_ena_reg = args[0];
	dsp_ac->ap_access_ena_mask = args[1];
	pr_info("%s: ap_access_ena: reg:0x%x, mask:0x%x\n",
		__func__, args[0], args[1]);

	regmap = syscon_regmap_lookup_by_phandle_args(node, "audcp_pmu_sleep_ctrl",
		2, args);
	if (IS_ERR(regmap)) {
		pr_info("%s: parse audcp_pmu_sleep_ctrl fail\n", __func__);
	} else {
		dsp_ac->audcp_pmu_sleep_ctrl_reg = args[0];
		dsp_ac->audcp_pmu_sleep_ctrl_deepslp_mask = args[1];
		pr_info("%s: audcp_pmu_sleep_ctrl: reg:0x%x, mask:0x%x\n",
			__func__, args[0], args[1]);
	}

	regmap = syscon_regmap_lookup_by_phandle_args(node, "audcp_pmu_slp_status",
		2, args);
	if (IS_ERR(regmap)) {
		pr_info("%s: parse audcp_pmu_slp_status fail\n", __func__);
	} else {
		dsp_ac->audcp_pmu_slp_status_reg = args[0];
		dsp_ac->audcp_pmu_slp_status_mask = args[1];
		pr_info("%s: audcp_pmu_slp_status: reg:0x%x, mask:0x%x\n",
			__func__, args[0], args[1]);
	}

	regmap = syscon_regmap_lookup_by_phandle_args(node, "audcp_pmu_pwr_status4",
		2, args);
	if (IS_ERR(regmap)) {
		pr_info("%s: parse audcp_pmu_pwr_status4 fail\n", __func__);
	} else {
		dsp_ac->audcp_pmu_pwr_status4_reg = args[0];
		dsp_ac->audcp_pmu_sys_slp_state_mask = args[1];
		pr_info("%s: audcp_pmu_pwr_status4: reg:0x%x, mask:0x%x\n",
			__func__, args[0], args[1]);
	}

	regmap = syscon_regmap_lookup_by_phandle_args(node, "audcp_pmu_pwr_status3",
		2, args);
	if (IS_ERR(regmap)) {
		pr_info("%s: parse audcp_pmu_pwr_status3 fail\n", __func__);
	} else {
		dsp_ac->audcp_pmu_pwr_status3_reg = args[0];
		dsp_ac->audcp_pmu_slp_state_mask = args[1];
		pr_info("%s: audcp_pmu_pwr_status3: reg:0x%x, mask:0x%x\n",
			__func__, args[0], args[1]);
	}

#if IS_ENABLED(CONFIG_UNISOC_AUDIO_SOC_N5) || IS_ENABLED(CONFIG_UNISOC_AUDIO_SOC_L8)
	regmap = syscon_regmap_lookup_by_phandle_args(node, "audcp_pmu_pwr_status",
		3, args);
	if (IS_ERR(regmap)) {
		pr_info("%s: parse audcp_pmu_pwr_status fail\n", __func__);
	} else {
		dsp_ac->audcp_pmu_pwr_hifi_status_reg = args[0];
		dsp_ac->audcp_pmu_audio_sys_mask = args[1];
		dsp_ac->audcp_pmu_audio_dsp_mask = args[2];
		pr_info("%s: audcp_pmu_pwr_status: reg:0x%x, audio_sys_mask:0x%x, audio_dsp_mask:0x%x\n",
			__func__, args[0], args[1], args[2]);
	}
#endif

	return 0;
}

static int agdsp_pd_probe(struct platform_device *pdev)
{
	struct device_node *node = pdev->dev.of_node;
	u32 mbx_core = 0;
	u32 dst = 0, channel = 0;
	int ret = 0;
	u32 offset;
	u32 auto_agcp_access;

	g_agdsp_access = kzalloc(sizeof(struct agdsp_access), GFP_KERNEL);
	if (g_agdsp_access == NULL)
		return -ENOMEM;

	msg_index = 0;

	if (IS_ENABLED(CONFIG_PM_GENERIC_DOMAINS_OF)) {
		pr_info("%s: CONFIG_PM_GENERIC_DOMAINS_OF is enabled\n", __func__);
        } else {
		pr_err("%s: Error: CONFIG_PM_GENERIC_DOMAINS_OF NOT enabled!!\n", __func__);
        }
	if (IS_ENABLED(CONFIG_PM_GENERIC_DOMAINS)) {
		pr_info("%s: CONFIG_PM_GENERIC_DOMAINS is enabled\n", __func__);
        } else {
		pr_err("%s: Error: CONFIG_PM_GENERIC_DOMAINS NOT enabled!!\n", __func__);
        }

	if (of_property_read_bool(node, "sprd,ddr-addr-offset")) {
		if (of_property_read_u32
		    (node, "sprd,ddr-addr-offset", &offset)) {
			pr_err("%s, parse 'sprd,ddr-addr-offset' failed!\n",
			       __func__);
			return -EINVAL;
		}
	} else {
		offset = 0;
	}
	pr_dbg("%s ddr addr offset: %#x\n", __func__, offset);

	ret = of_property_read_u32(node, "sprd,auto_agcp_access",
		&auto_agcp_access);
	if (ret)
		auto_agcp_access = 0;
	pr_info("%s auto agcp access = %d\n", __func__, auto_agcp_access);

	g_agdsp_access->mbx_core = mbx_core;
	g_agdsp_access->dst = dst;
	g_agdsp_access->channel = channel;
	g_agdsp_access->ddr_addr_offset = offset;
	g_agdsp_access->auto_agcp_access = auto_agcp_access;

	ret = agdsp_pd_parse_syscon(node, g_agdsp_access);
	if (ret)
		return ret;

	ret = agdsp_pd_parse_reg(node, g_agdsp_access);
	if (ret)
		return ret;

	ret = agdsp_pd_init(node, g_agdsp_access, g_agdsp_access->agcp_ahb, auto_agcp_access);
	if (ret)
		return ret;

	return 0;
}

static const struct of_device_id agdsp_pd_of_match[] = {
	{ .compatible = "sprd,agdsp-pd" },
	{ },
};

struct platform_driver agdsp_pd_driver = {
	.probe = agdsp_pd_probe,
	.driver = {
		.name   = "sprd-agdsp-pd",
		.of_match_table = agdsp_pd_of_match,
	},
};

MODULE_AUTHOR("Kevin Bi <kevin.bi@unisoc.com>");
MODULE_DESCRIPTION("UNISOC AGDSP power domain driver");
MODULE_LICENSE("GPL v2");
