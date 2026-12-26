// SPDX-License-Identifier: GPL-2.0-only
/*
 *
 * SPDX-FileCopyrightText: 2018 Unisoc (Shanghai) Technologies Co., Ltd
 *
 */

#include "sprd-asoc-debug.h"
#define pr_fmt(fmt) pr_sprd_fmt(" HFIFO-AP ") ""fmt

#include <linux/clk.h>
#include <linux/device.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/of.h>
#include <linux/of_address.h>
#include <linux/platform_device.h>
#include <linux/string.h>
#include <linux/sysfs.h>
#include <linux/regmap.h>
#include <linux/mfd/syscon.h>
#include "audio-misc.h"

#include "sprd-asoc-common.h"
#if IS_ENABLED(CONFIG_UNISOC_AUDIO_SOC_N5)
#include "hfifo_ap_ctl_r1p0.h"
#elif IS_ENABLED(CONFIG_UNISOC_AUDIO_SOC_L8)
#include "hfifo_ap_ctl_r1p1.h"
#else
#include "hfifo_ap_ctl_r1p0.h"
#endif
#include "hfifo_ap.h"

/* AUD CP CLB registers doesn't defined by global header file. So
 * define them here.
 */
#define REG_AUD_HFIFO_AP_MODULE_EB0_STS	0x00
#define BIT_HFIFO_AP_EN BIT(14)

static void *hfifo_ap_virt_base;
static u32 hfifo_ap_phy_base;
static void *hfifo_ap_mem_virt_base;
static u32 hfifo_ap_mem_phy_base;
static u32 tx_phy_base[HFIFO_TX_CHANNEL_COUNT];
static u32 tx_mem_size[HFIFO_TX_CHANNEL_COUNT];
static u32 rx_phy_base[HFIFO_RX_CHANNEL_COUNT];
static u32 rx_mem_size[HFIFO_RX_CHANNEL_COUNT];
static void *tx_virt_addr[HFIFO_TX_CHANNEL_COUNT];

static u32 hfifo_ap_ref;
static u32 hfifo_ap01_ref, hfifo_ar01_ref;
static u32 hfifo_ap23_ref, hfifo_ar23_ref;

static struct regmap *agcp_ahb_gpr;

static DEFINE_SPINLOCK(hfifp_ap_reg_lock);
static DEFINE_SPINLOCK(hfifp_ap_ref_lock);

u32 get_hfifo_ap_phy_base(void)
{
	return hfifo_ap_phy_base;
}

void *get_hfifo_ap_virt_base(void)
{
	return hfifo_ap_virt_base;
}
EXPORT_SYMBOL(get_hfifo_ap_virt_base);

u32 get_hfifo_ap_mem_phy_base(void)
{
	return hfifo_ap_mem_phy_base;
}
EXPORT_SYMBOL(get_hfifo_ap_mem_phy_base);

void *get_hfifo_ap_mem_virt_base(void)
{
	return hfifo_ap_mem_virt_base;
}

u32 get_tx_phy_base(enum vbc_tx_chan_t channel)
{
	return tx_phy_base[channel];
}
EXPORT_SYMBOL(get_tx_phy_base);

u32 get_tx_mem_size(enum vbc_tx_chan_t channel)
{
	return tx_mem_size[channel];
}
EXPORT_SYMBOL(get_tx_mem_size);

u32 get_rx_phy_base(enum vbc_rx_chan_t channel)
{
	return rx_phy_base[channel];
}
EXPORT_SYMBOL(get_rx_phy_base);

u32 get_rx_mem_size(enum vbc_rx_chan_t channel)
{
	return rx_mem_size[channel];
}
EXPORT_SYMBOL(get_rx_mem_size);

static bool check_aud_hfifo_ap_clock(void)
{
	u32 val;
	int ret;

	if (agcp_ahb_gpr) {
		ret = regmap_read(agcp_ahb_gpr, REG_AUD_HFIFO_AP_MODULE_EB0_STS, &val);
		if (!ret)
			return (val & BIT_HFIFO_AP_EN) ? true : false;
	}

	return true;
}

static int hfifo_ap_reg_update(u32 reg, u32 val, u32 mask)
{
	u32 new_v, old_v, updated;

	if (!check_aud_hfifo_ap_clock()) {
		pr_err("%s agcp hfifo ap clock not available\n", __func__);
		return 0;
	}

	spin_lock(&hfifp_ap_reg_lock);
	old_v = readl_relaxed((void *__iomem)(reg + get_hfifo_ap_virt_base()));
	new_v = (old_v & ~mask) | (val & mask);
	writel_relaxed(new_v, (void *__iomem)(reg + get_hfifo_ap_virt_base()));
	updated = readl_relaxed((void *__iomem)(reg + get_hfifo_ap_virt_base()));
	spin_unlock(&hfifp_ap_reg_lock);
	pr_info("[0x%04x] U:[0x%08x] R:[0x%08x]\n",
		reg & 0xFFFFFFFF, new_v, updated);

	return old_v != new_v;
}

u32 hfifo_ap_reg_read(u32 reg)
{
	u32 ret;

	if (!check_aud_hfifo_ap_clock()) {
		pr_err("%s agcp hfifo ap clock not available\n", __func__);
		return 0;
	}

	spin_lock(&hfifp_ap_reg_lock);
	ret = readl_relaxed((void *__iomem)(reg + get_hfifo_ap_virt_base()));
	spin_unlock(&hfifp_ap_reg_lock);

	return ret;
}

int hfifo_ap_reg_write(u32 reg, u32 val)
{
	u32 updated_v;

	if (!check_aud_hfifo_ap_clock()) {
		pr_err("%s agcp hfifo ap clock not available\n", __func__);
		return 0;
	}

	spin_lock(&hfifp_ap_reg_lock);
	writel_relaxed(val, (void *__iomem)(reg + get_hfifo_ap_virt_base()));
	updated_v = readl_relaxed((void *__iomem)(reg +
		get_hfifo_ap_virt_base()));
	spin_unlock(&hfifp_ap_reg_lock);
	pr_info("HFIFO-AP:[0x%04x] W:[0x%08x] R:[0x%08x]\n",
		reg & 0xFFFFFFFF, val, updated_v);

	return 0;
}

void hfifo_ap_add_ref(void)
{
	spin_lock(&hfifp_ap_ref_lock);
	hfifo_ap_ref++;
	spin_unlock(&hfifp_ap_ref_lock);
}
EXPORT_SYMBOL(hfifo_ap_add_ref);

void hfifo_ap_dec_ref(void)
{
	spin_lock(&hfifp_ap_ref_lock);
	hfifo_ap_ref--;
	spin_unlock(&hfifp_ap_ref_lock);
}
EXPORT_SYMBOL(hfifo_ap_dec_ref);

u32 hfifo_ap_get_ref(void)
{
	u32 ref_count;

	spin_lock(&hfifp_ap_ref_lock);
	ref_count = hfifo_ap_ref;
	spin_unlock(&hfifp_ap_ref_lock);

	return ref_count;
}
EXPORT_SYMBOL(hfifo_ap_get_ref);

void hfifo_ap_transfer_add_ref(enum hfifo_ap_id_t id)
{
	spin_lock(&hfifp_ap_ref_lock);
	switch (id) {
	case HFIFO_AP01:
		hfifo_ap01_ref++;
		break;
	case HFIFO_AR01:
		hfifo_ar01_ref++;
		break;
	case HFIFO_AP23:
		hfifo_ap23_ref++;
		break;
	case HFIFO_AR23:
		hfifo_ar23_ref++;
		break;
	default:
		break;
	}
	spin_unlock(&hfifp_ap_ref_lock);
}

void hfifo_ap_transfer_dec_ref(enum hfifo_ap_id_t id)
{
	spin_lock(&hfifp_ap_ref_lock);
	switch (id) {
	case HFIFO_AP01:
		if (hfifo_ap01_ref > 0)
			hfifo_ap01_ref--;
		break;
	case HFIFO_AR01:
		if (hfifo_ar01_ref > 0)
			hfifo_ar01_ref--;
		break;
	case HFIFO_AP23:
		if (hfifo_ap23_ref > 0)
			hfifo_ap23_ref--;
		break;
	case HFIFO_AR23:
		if (hfifo_ar23_ref > 0)
			hfifo_ar23_ref--;
		break;
	default:
		break;
	}
	spin_unlock(&hfifp_ap_ref_lock);
}

u32 hfifo_ap_transfer_get_ref(enum hfifo_ap_id_t id)
{
	u32 val = 0;

	spin_lock(&hfifp_ap_ref_lock);
	switch (id) {
	case HFIFO_AP01:
		val = hfifo_ap01_ref;
		break;
	case HFIFO_AR01:
		val = hfifo_ar01_ref;
		break;
	case HFIFO_AP23:
		val = hfifo_ap23_ref;
		break;
	case HFIFO_AR23:
		val = hfifo_ar23_ref;
		break;
	default:
		break;
	}
	spin_unlock(&hfifp_ap_ref_lock);

	return val;
}

void hfifo_ap_transfer_clear_ref(enum hfifo_ap_id_t id)
{
	u32 ref1 = 0, ref2 = 0, ref3 = 0, ref4 = 0;
	u32 total_ref = 0;

	spin_lock(&hfifp_ap_ref_lock);
	total_ref = hfifo_ap_ref;
	switch (id) {
	case HFIFO_AP01:
		ref1 = hfifo_ap01_ref;
		hfifo_ap01_ref = 0;
		break;
	case HFIFO_AR01:
		ref2 = hfifo_ar01_ref;
		hfifo_ar01_ref = 0;
		break;
	case HFIFO_AP23:
		ref3 = hfifo_ap23_ref;
		hfifo_ap23_ref = 0;
		break;
	case HFIFO_AR23:
		ref4 = hfifo_ar23_ref;
		hfifo_ar23_ref = 0;
		break;
	default:
		break;
	}
	spin_unlock(&hfifp_ap_ref_lock);
	pr_info("HFIFO-AP: Clear single ap01_ref = %d, ar01_ref = %d\n", ref1, ref2);
	pr_info("HFIFO-AP: Clear single ap23_ref = %d, ar23_ref = %d\n", ref3, ref4);
	pr_info("HFIFO-AP: Clear single total_ref = %d\n", total_ref);
}
EXPORT_SYMBOL(hfifo_ap_transfer_clear_ref);

void hfifo_ap_transfer_clear_total_ref(void)
{
	u32 total_ref = 0;
	u32 ref1 = 0, ref2 = 0, ref3 = 0, ref4 = 0;

	spin_lock(&hfifp_ap_ref_lock);
	ref1 = hfifo_ap01_ref;
	ref2 = hfifo_ar01_ref;
	ref3 = hfifo_ap23_ref;
	ref4 = hfifo_ar23_ref;
	total_ref = ref1 + ref2 + ref3 + ref4;

	if (total_ref == 0)
		hfifo_ap_ref = 0;
	spin_unlock(&hfifp_ap_ref_lock);
	pr_info("HFIFO-AP: Clear total ap01_ref = %d, ar01_ref = %d\n", ref1, ref2);
	pr_info("HFIFO-AP: Clear total ap23_ref = %d, ar23_ref = %d\n", ref3, ref4);
	pr_info("HFIFO-AP: Clear total hfifo_ap_ref = %d\n", total_ref);
}
EXPORT_SYMBOL(hfifo_ap_transfer_clear_total_ref);

void hfifo_ap_set_tx_sample_rate(enum vbc_tx_chan_t channel, enum vbc_tx_chan_sr sample_rate)
{
	unsigned int reg = 0;

	switch (channel) {
	case VBC_TX_CH0:
		reg = HFIFO_AP_RF_VBC_TX_CH0_CFG0;

		hfifo_ap_reg_update(reg,
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH0_CFG0_VBC_TX_CH0_SR(sample_rate),
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH0_CFG0_VBC_TX_CH0_SR(0x3));
		break;
	case VBC_TX_CH1:
		reg = HFIFO_AP_RF_VBC_TX_CH1_CFG0;

		hfifo_ap_reg_update(reg,
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH1_CFG0_VBC_TX_CH1_SR(sample_rate),
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH1_CFG0_VBC_TX_CH1_SR(0x3));
		break;
	case VBC_TX_CH2:
		reg = HFIFO_AP_RF_VBC_TX_CH2_CFG0;

		hfifo_ap_reg_update(reg,
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH2_CFG0_VBC_TX_CH2_SR(sample_rate),
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH2_CFG0_VBC_TX_CH2_SR(0x3));
		break;
	case VBC_TX_CH3:
		reg = HFIFO_AP_RF_VBC_TX_CH3_CFG0;

		hfifo_ap_reg_update(reg,
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH3_CFG0_VBC_TX_CH3_SR(sample_rate),
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH3_CFG0_VBC_TX_CH3_SR(0x3));
		break;
	default:
		return;
	}
}
EXPORT_SYMBOL(hfifo_ap_set_tx_sample_rate);

void hfifo_ap_set_tx_data_format(enum vbc_tx_chan_t channel, enum vbc_data_format data_format)
{
	unsigned int reg = 0;

	switch (channel) {
	case VBC_TX_CH0:
		reg = HFIFO_AP_RF_VBC_TX_CH0_CFG0;

		hfifo_ap_reg_update(reg,
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH0_CFG0_VBC_TX_CH0_DATA_FORMAT(data_format),
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH0_CFG0_VBC_TX_CH0_DATA_FORMAT(0x7));
		break;
	case VBC_TX_CH1:
		reg = HFIFO_AP_RF_VBC_TX_CH1_CFG0;

		hfifo_ap_reg_update(reg,
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH1_CFG0_VBC_TX_CH1_DATA_FORMAT(data_format),
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH1_CFG0_VBC_TX_CH1_DATA_FORMAT(0x7));
		break;
	case VBC_TX_CH2:
		reg = HFIFO_AP_RF_VBC_TX_CH2_CFG0;

		hfifo_ap_reg_update(reg,
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH2_CFG0_VBC_TX_CH2_DATA_FORMAT(data_format),
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH2_CFG0_VBC_TX_CH2_DATA_FORMAT(0x7));
		break;
	case VBC_TX_CH3:
		reg = HFIFO_AP_RF_VBC_TX_CH3_CFG0;

		hfifo_ap_reg_update(reg,
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH3_CFG0_VBC_TX_CH3_DATA_FORMAT(data_format),
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH3_CFG0_VBC_TX_CH3_DATA_FORMAT(0x7));
		break;
	default:
		return;
	}
}
EXPORT_SYMBOL(hfifo_ap_set_tx_data_format);

void hfifo_ap_set_rx_data_format(enum vbc_rx_chan_t channel, enum vbc_data_format data_format)
{
	unsigned int reg = 0;

	switch (channel) {
	case VBC_RX_CH0:
		reg = HFIFO_AP_RF_VBC_RX_CH0_CFG0;

		hfifo_ap_reg_update(reg,
			BIT_LARK_HFIFO_AP_RF_VBC_RX_CH0_CFG0_VBC_RX_CH0_DATA_FORMAT(data_format),
			BIT_LARK_HFIFO_AP_RF_VBC_RX_CH0_CFG0_VBC_RX_CH0_DATA_FORMAT(0x7));
		break;
	case VBC_RX_CH1:
		reg = HFIFO_AP_RF_VBC_RX_CH1_CFG0;

		hfifo_ap_reg_update(reg,
			BIT_LARK_HFIFO_AP_RF_VBC_RX_CH1_CFG0_VBC_RX_CH1_DATA_FORMAT(data_format),
			BIT_LARK_HFIFO_AP_RF_VBC_RX_CH1_CFG0_VBC_RX_CH1_DATA_FORMAT(0x7));
		break;
	case VBC_RX_CH2:
		reg = HFIFO_AP_RF_VBC_RX_CH2_CFG0;

		hfifo_ap_reg_update(reg,
			BIT_LARK_HFIFO_AP_RF_VBC_RX_CH2_CFG0_VBC_RX_CH2_DATA_FORMAT(data_format),
			BIT_LARK_HFIFO_AP_RF_VBC_RX_CH2_CFG0_VBC_RX_CH2_DATA_FORMAT(0x7));
		break;
	case VBC_RX_CH3:
		reg = HFIFO_AP_RF_VBC_RX_CH3_CFG0;

		hfifo_ap_reg_update(reg,
			BIT_LARK_HFIFO_AP_RF_VBC_RX_CH3_CFG0_VBC_RX_CH3_DATA_FORMAT(data_format),
			BIT_LARK_HFIFO_AP_RF_VBC_RX_CH3_CFG0_VBC_RX_CH3_DATA_FORMAT(0x7));
		break;
	default:
		return;
	}
}
EXPORT_SYMBOL(hfifo_ap_set_rx_data_format);

static unsigned int to_fifo_depth(unsigned int mem_depth)
{
	int fifo_depth = 0;

#if IS_ENABLED(CONFIG_UNISOC_AUDIO_SOC_L8)
	return mem_depth / 64;
#endif

	while (mem_depth != 0) {
		fifo_depth++;
		mem_depth = mem_depth >> 1;
	}

	return fifo_depth == 0 ? 0 : fifo_depth - 1;
}

void hfifo_ap_set_tx_fifo_depth(enum vbc_tx_chan_t channel, unsigned int mem_depth)
{
	unsigned int reg = 0;
	unsigned int fifo_depth = 0;

	switch (channel) {
	case VBC_TX_CH0:
		reg = HFIFO_AP_RF_VBC_TX_CH0_CFG0;
		fifo_depth = to_fifo_depth(mem_depth / 4);

		hfifo_ap_reg_update(reg,
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH0_CFG0_VBC_TX_CH0_FIFO_DEPTH(fifo_depth),
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH0_CFG0_VBC_TX_CH0_FIFO_DEPTH(0x3F));
		break;
	case VBC_TX_CH1:
		reg = HFIFO_AP_RF_VBC_TX_CH1_CFG0;
		fifo_depth = to_fifo_depth(mem_depth / 4);

		hfifo_ap_reg_update(reg,
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH1_CFG0_VBC_TX_CH1_FIFO_DEPTH(fifo_depth),
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH1_CFG0_VBC_TX_CH1_FIFO_DEPTH(0x3F));
		break;
	case VBC_TX_CH2:
		reg = HFIFO_AP_RF_VBC_TX_CH2_CFG0;
		fifo_depth = to_fifo_depth(mem_depth / 4);

		hfifo_ap_reg_update(reg,
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH2_CFG0_VBC_TX_CH2_FIFO_DEPTH(fifo_depth),
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH2_CFG0_VBC_TX_CH2_FIFO_DEPTH(0x3F));
		break;
	case VBC_TX_CH3:
		reg = HFIFO_AP_RF_VBC_TX_CH3_CFG0;
		fifo_depth = to_fifo_depth(mem_depth / 4);

		hfifo_ap_reg_update(reg,
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH3_CFG0_VBC_TX_CH3_FIFO_DEPTH(fifo_depth),
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH3_CFG0_VBC_TX_CH3_FIFO_DEPTH(0x3F));
		break;
	default:
		return;
	}
}
EXPORT_SYMBOL(hfifo_ap_set_tx_fifo_depth);

void hfifo_ap_set_rx_fifo_depth(enum vbc_rx_chan_t channel, unsigned int mem_depth)
{
	unsigned int reg = 0;
	unsigned int fifo_depth = 0;

	switch (channel) {
	case VBC_RX_CH0:
		reg = HFIFO_AP_RF_VBC_RX_CH0_CFG0;
		fifo_depth = to_fifo_depth(mem_depth / 4);

		hfifo_ap_reg_update(reg,
			BIT_LARK_HFIFO_AP_RF_VBC_RX_CH0_CFG0_VBC_RX_CH0_FIFO_DEPTH(fifo_depth),
			BIT_LARK_HFIFO_AP_RF_VBC_RX_CH0_CFG0_VBC_RX_CH0_FIFO_DEPTH(0x3F));
		break;
	case VBC_RX_CH1:
		reg = HFIFO_AP_RF_VBC_RX_CH1_CFG0;
		fifo_depth = to_fifo_depth(mem_depth / 4);

		hfifo_ap_reg_update(reg,
			BIT_LARK_HFIFO_AP_RF_VBC_RX_CH1_CFG0_VBC_RX_CH1_FIFO_DEPTH(fifo_depth),
			BIT_LARK_HFIFO_AP_RF_VBC_RX_CH1_CFG0_VBC_RX_CH1_FIFO_DEPTH(0x3F));
		break;
	case VBC_RX_CH2:
		reg = HFIFO_AP_RF_VBC_RX_CH2_CFG0;
		fifo_depth = to_fifo_depth(mem_depth / 4);

		hfifo_ap_reg_update(reg,
			BIT_LARK_HFIFO_AP_RF_VBC_RX_CH2_CFG0_VBC_RX_CH2_FIFO_DEPTH(fifo_depth),
			BIT_LARK_HFIFO_AP_RF_VBC_RX_CH2_CFG0_VBC_RX_CH2_FIFO_DEPTH(0x3F));
		break;
	case VBC_RX_CH3:
		reg = HFIFO_AP_RF_VBC_RX_CH3_CFG0;
		fifo_depth = to_fifo_depth(mem_depth / 4);

		hfifo_ap_reg_update(reg,
			BIT_LARK_HFIFO_AP_RF_VBC_RX_CH3_CFG0_VBC_RX_CH3_FIFO_DEPTH(fifo_depth),
			BIT_LARK_HFIFO_AP_RF_VBC_RX_CH3_CFG0_VBC_RX_CH3_FIFO_DEPTH(0x3F));
		break;
	default:
		return;
	}
}
EXPORT_SYMBOL(hfifo_ap_set_rx_fifo_depth);

void hfifo_ap_set_tx_start_address(enum vbc_tx_chan_t channel, unsigned int start_address)
{
	unsigned int reg = 0;

	switch (channel) {
	case VBC_TX_CH0:
		reg = HFIFO_AP_RF_VBC_TX_CH0_CFG0;

		hfifo_ap_reg_update(reg,
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH0_CFG0_VBC_TX_CH0_SA(start_address),
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH0_CFG0_VBC_TX_CH0_SA(0x1FFF));
		break;
	case VBC_TX_CH1:
		reg = HFIFO_AP_RF_VBC_TX_CH1_CFG0;

		hfifo_ap_reg_update(reg,
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH1_CFG0_VBC_TX_CH1_SA(start_address),
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH1_CFG0_VBC_TX_CH1_SA(0x1FFF));
		break;
	case VBC_TX_CH2:
		reg = HFIFO_AP_RF_VBC_TX_CH2_CFG0;

		hfifo_ap_reg_update(reg,
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH2_CFG0_VBC_TX_CH2_SA(start_address),
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH2_CFG0_VBC_TX_CH2_SA(0x1FFF));
		break;
	case VBC_TX_CH3:
		reg = HFIFO_AP_RF_VBC_TX_CH3_CFG0;

		hfifo_ap_reg_update(reg,
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH3_CFG0_VBC_TX_CH3_SA(start_address),
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH3_CFG0_VBC_TX_CH3_SA(0x1FFF));
		break;
	default:
		return;
	}
}
EXPORT_SYMBOL(hfifo_ap_set_tx_start_address);

void hfifo_ap_set_rx_start_address(enum vbc_rx_chan_t channel, unsigned int start_address)
{
	unsigned int reg = 0;

	switch (channel) {
	case VBC_RX_CH0:
		reg = HFIFO_AP_RF_VBC_RX_CH0_CFG0;

		hfifo_ap_reg_update(reg,
			BIT_LARK_HFIFO_AP_RF_VBC_RX_CH0_CFG0_VBC_RX_CH0_SA(start_address),
			BIT_LARK_HFIFO_AP_RF_VBC_RX_CH0_CFG0_VBC_RX_CH0_SA(0x1FFF));
		break;
	case VBC_RX_CH1:
		reg = HFIFO_AP_RF_VBC_RX_CH1_CFG0;

		hfifo_ap_reg_update(reg,
			BIT_LARK_HFIFO_AP_RF_VBC_RX_CH1_CFG0_VBC_RX_CH1_SA(start_address),
			BIT_LARK_HFIFO_AP_RF_VBC_RX_CH1_CFG0_VBC_RX_CH1_SA(0x1FFF));
		break;
	case VBC_RX_CH2:
		reg = HFIFO_AP_RF_VBC_RX_CH2_CFG0;

		hfifo_ap_reg_update(reg,
			BIT_LARK_HFIFO_AP_RF_VBC_RX_CH2_CFG0_VBC_RX_CH2_SA(start_address),
			BIT_LARK_HFIFO_AP_RF_VBC_RX_CH2_CFG0_VBC_RX_CH2_SA(0x1FFF));
		break;
	case VBC_RX_CH3:
		reg = HFIFO_AP_RF_VBC_RX_CH3_CFG0;

		hfifo_ap_reg_update(reg,
			BIT_LARK_HFIFO_AP_RF_VBC_RX_CH3_CFG0_VBC_RX_CH3_SA(start_address),
			BIT_LARK_HFIFO_AP_RF_VBC_RX_CH3_CFG0_VBC_RX_CH3_SA(0x1FFF));
		break;
	default:
		return;
	}
}
EXPORT_SYMBOL(hfifo_ap_set_rx_start_address);

void hfifo_ap_set_tx_fifo_af_lvl(enum vbc_tx_chan_t channel, unsigned int af_lvl)
{
	unsigned int reg = 0;

	switch (channel) {
	case VBC_TX_CH0:
		reg = HFIFO_AP_RF_VBC_TX_CH0_CFG1;

		hfifo_ap_reg_update(reg,
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH0_CFG1_VBC_TX_CH0_FIFO_AF_LVL(af_lvl),
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH0_CFG1_VBC_TX_CH0_FIFO_AF_LVL(0x7FF));
		break;
	case VBC_TX_CH1:
		reg = HFIFO_AP_RF_VBC_TX_CH1_CFG1;

		hfifo_ap_reg_update(reg,
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH1_CFG1_VBC_TX_CH1_FIFO_AF_LVL(af_lvl),
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH1_CFG1_VBC_TX_CH1_FIFO_AF_LVL(0x7FF));
		break;
	case VBC_TX_CH2:
		reg = HFIFO_AP_RF_VBC_TX_CH2_CFG2;

		hfifo_ap_reg_update(reg,
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH2_CFG1_VBC_TX_CH2_FIFO_AF_LVL(af_lvl),
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH2_CFG1_VBC_TX_CH2_FIFO_AF_LVL(0x7FF));
		break;
	case VBC_TX_CH3:
		reg = HFIFO_AP_RF_VBC_TX_CH3_CFG2;

		hfifo_ap_reg_update(reg,
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH3_CFG1_VBC_TX_CH3_FIFO_AF_LVL(af_lvl),
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH3_CFG1_VBC_TX_CH3_FIFO_AF_LVL(0x7FF));
		break;
	default:
		return;
	}
}
EXPORT_SYMBOL(hfifo_ap_set_tx_fifo_af_lvl);

void hfifo_ap_set_rx_fifo_af_lvl(enum vbc_rx_chan_t channel, unsigned int af_lvl)
{
	unsigned int reg = 0;

	switch (channel) {
	case VBC_RX_CH0:
		reg = HFIFO_AP_RF_VBC_RX_CH0_CFG1;

		hfifo_ap_reg_update(reg,
			BIT_LARK_HFIFO_AP_RF_VBC_RX_CH0_CFG1_VBC_RX_CH0_FIFO_AF_LVL(af_lvl),
			BIT_LARK_HFIFO_AP_RF_VBC_RX_CH0_CFG1_VBC_RX_CH0_FIFO_AF_LVL(0x7FF));
		break;
	case VBC_RX_CH1:
		reg = HFIFO_AP_RF_VBC_RX_CH1_CFG1;

		hfifo_ap_reg_update(reg,
			BIT_LARK_HFIFO_AP_RF_VBC_RX_CH1_CFG1_VBC_RX_CH1_FIFO_AF_LVL(af_lvl),
			BIT_LARK_HFIFO_AP_RF_VBC_RX_CH1_CFG1_VBC_RX_CH1_FIFO_AF_LVL(0x7FF));
		break;
	case VBC_RX_CH2:
		reg = HFIFO_AP_RF_VBC_RX_CH2_CFG1;

		hfifo_ap_reg_update(reg,
			BIT_LARK_HFIFO_AP_RF_VBC_RX_CH2_CFG1_VBC_RX_CH2_FIFO_AF_LVL(af_lvl),
			BIT_LARK_HFIFO_AP_RF_VBC_RX_CH2_CFG1_VBC_RX_CH2_FIFO_AF_LVL(0x7FF));
		break;
	case VBC_RX_CH3:
		reg = HFIFO_AP_RF_VBC_RX_CH3_CFG1;

		hfifo_ap_reg_update(reg,
			BIT_LARK_HFIFO_AP_RF_VBC_RX_CH3_CFG1_VBC_RX_CH3_FIFO_AF_LVL(af_lvl),
			BIT_LARK_HFIFO_AP_RF_VBC_RX_CH3_CFG1_VBC_RX_CH3_FIFO_AF_LVL(0x7FF));
		break;
	default:
		return;
	}
}
EXPORT_SYMBOL(hfifo_ap_set_rx_fifo_af_lvl);

void hfifo_ap_set_tx_fifo_ae_lvl(enum vbc_tx_chan_t channel, unsigned int ae_lvl)
{
	unsigned int reg = 0;

	switch (channel) {
	case VBC_TX_CH0:
		reg = HFIFO_AP_RF_VBC_TX_CH0_CFG1;

		hfifo_ap_reg_update(reg,
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH0_CFG1_VBC_TX_CH0_FIFO_AE_LVL(ae_lvl),
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH0_CFG1_VBC_TX_CH0_FIFO_AE_LVL(0x7FF));
		break;
	case VBC_TX_CH1:
		reg = HFIFO_AP_RF_VBC_TX_CH1_CFG1;

		hfifo_ap_reg_update(reg,
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH1_CFG1_VBC_TX_CH1_FIFO_AE_LVL(ae_lvl),
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH1_CFG1_VBC_TX_CH1_FIFO_AE_LVL(0x7FF));
		break;
	case VBC_TX_CH2:
		reg = HFIFO_AP_RF_VBC_TX_CH2_CFG1;

		hfifo_ap_reg_update(reg,
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH2_CFG1_VBC_TX_CH2_FIFO_AE_LVL(ae_lvl),
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH2_CFG1_VBC_TX_CH2_FIFO_AE_LVL(0x7FF));
		break;
	case VBC_TX_CH3:
		reg = HFIFO_AP_RF_VBC_TX_CH3_CFG1;

		hfifo_ap_reg_update(reg,
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH3_CFG1_VBC_TX_CH3_FIFO_AE_LVL(ae_lvl),
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH3_CFG1_VBC_TX_CH3_FIFO_AE_LVL(0x7FF));
		break;
	default:
		return;
	}
}
EXPORT_SYMBOL(hfifo_ap_set_tx_fifo_ae_lvl);

void hfifo_ap_set_rx_fifo_ae_lvl(enum vbc_rx_chan_t channel, unsigned int ae_lvl)
{
	unsigned int reg = 0;

	switch (channel) {
	case VBC_RX_CH0:
		reg = HFIFO_AP_RF_VBC_RX_CH0_CFG1;

		hfifo_ap_reg_update(reg,
			BIT_LARK_HFIFO_AP_RF_VBC_RX_CH0_CFG1_VBC_RX_CH0_FIFO_AE_LVL(ae_lvl),
			BIT_LARK_HFIFO_AP_RF_VBC_RX_CH0_CFG1_VBC_RX_CH0_FIFO_AE_LVL(0x7FF));
		break;
	case VBC_RX_CH1:
		reg = HFIFO_AP_RF_VBC_RX_CH1_CFG1;

		hfifo_ap_reg_update(reg,
			BIT_LARK_HFIFO_AP_RF_VBC_RX_CH1_CFG1_VBC_RX_CH1_FIFO_AE_LVL(ae_lvl),
			BIT_LARK_HFIFO_AP_RF_VBC_RX_CH1_CFG1_VBC_RX_CH1_FIFO_AE_LVL(0x7FF));
		break;
	case VBC_RX_CH2:
		reg = HFIFO_AP_RF_VBC_RX_CH2_CFG1;

		hfifo_ap_reg_update(reg,
			BIT_LARK_HFIFO_AP_RF_VBC_RX_CH2_CFG1_VBC_RX_CH2_FIFO_AE_LVL(ae_lvl),
			BIT_LARK_HFIFO_AP_RF_VBC_RX_CH2_CFG1_VBC_RX_CH2_FIFO_AE_LVL(0x7FF));
		break;
	case VBC_RX_CH3:
		reg = HFIFO_AP_RF_VBC_RX_CH3_CFG1;

		hfifo_ap_reg_update(reg,
			BIT_LARK_HFIFO_AP_RF_VBC_RX_CH3_CFG1_VBC_RX_CH3_FIFO_AE_LVL(ae_lvl),
			BIT_LARK_HFIFO_AP_RF_VBC_RX_CH3_CFG1_VBC_RX_CH3_FIFO_AE_LVL(0x7FF));
		break;
	default:
		return;
	}
}
EXPORT_SYMBOL(hfifo_ap_set_rx_fifo_ae_lvl);

void hfifo_ap_set_tx_soft_reset(enum vbc_tx_chan_t channel, unsigned int enable)
{
	unsigned int reg = 0;
	unsigned int en = 0;

	if (!!enable)
		en = 1 << 4;

	switch (channel) {
	case VBC_TX_CH0:
		reg = HFIFO_AP_RF_VBC_TX_CH0_CFG2;

		hfifo_ap_reg_update(reg, en,
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH0_CFG2_VBC_TX_CH0_SOFT_RST);
		break;
	case VBC_TX_CH1:
		reg = HFIFO_AP_RF_VBC_TX_CH1_CFG2;

		hfifo_ap_reg_update(reg, en,
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH1_CFG2_VBC_TX_CH1_SOFT_RST);
		break;
	case VBC_TX_CH2:
		reg = HFIFO_AP_RF_VBC_TX_CH2_CFG2;

		hfifo_ap_reg_update(reg, en,
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH2_CFG2_VBC_TX_CH2_SOFT_RST);
		break;
	case VBC_TX_CH3:
		reg = HFIFO_AP_RF_VBC_TX_CH3_CFG2;

		hfifo_ap_reg_update(reg, en,
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH3_CFG2_VBC_TX_CH3_SOFT_RST);
		break;
	default:
		break;
	}
}
EXPORT_SYMBOL(hfifo_ap_set_tx_soft_reset);

void hfifo_ap_set_rx_soft_reset(enum vbc_rx_chan_t channel, unsigned int enable)
{
	unsigned int reg = 0;
	unsigned int en = 0;

	if (!!enable)
		en = 1 << 4;

	switch (channel) {
	case VBC_RX_CH0:
		reg = HFIFO_AP_RF_VBC_RX_CH0_CFG2;

		hfifo_ap_reg_update(reg, en,
			BIT_LARK_HFIFO_AP_RF_VBC_RX_CH0_CFG2_VBC_RX_CH0_SOFT_RST);
		break;
	case VBC_RX_CH1:
		reg = HFIFO_AP_RF_VBC_RX_CH1_CFG2;

		hfifo_ap_reg_update(reg, en,
			BIT_LARK_HFIFO_AP_RF_VBC_RX_CH1_CFG2_VBC_RX_CH1_SOFT_RST);
		break;
	case VBC_RX_CH2:
		reg = HFIFO_AP_RF_VBC_RX_CH2_CFG2;

		hfifo_ap_reg_update(reg, en,
			BIT_LARK_HFIFO_AP_RF_VBC_RX_CH2_CFG2_VBC_RX_CH2_SOFT_RST);
		break;
	case VBC_RX_CH3:
		reg = HFIFO_AP_RF_VBC_RX_CH3_CFG2;

		hfifo_ap_reg_update(reg, en,
			BIT_LARK_HFIFO_AP_RF_VBC_RX_CH3_CFG2_VBC_RX_CH3_SOFT_RST);
		break;
	default:
		break;
	}
}
EXPORT_SYMBOL(hfifo_ap_set_rx_soft_reset);

void hfifo_ap_set_tx_channel_enable(enum vbc_tx_chan_t channel, unsigned int enable)
{
	unsigned int reg = 0;
	unsigned int en = 0;

	if (!!enable)
		en = 1 << 0;

	switch (channel) {
	case VBC_TX_CH0:
		reg = HFIFO_AP_RF_VBC_TX_CH0_CFG2;

		hfifo_ap_reg_update(reg, en,
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH0_CFG2_VBC_TX_CH0_EN);
		break;
	case VBC_TX_CH1:
		reg = HFIFO_AP_RF_VBC_TX_CH1_CFG2;

		hfifo_ap_reg_update(reg, en,
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH1_CFG2_VBC_TX_CH1_EN);
		break;
	case VBC_TX_CH2:
		reg = HFIFO_AP_RF_VBC_TX_CH2_CFG2;

		hfifo_ap_reg_update(reg, en,
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH2_CFG2_VBC_TX_CH2_EN);
		break;
	case VBC_TX_CH3:
		reg = HFIFO_AP_RF_VBC_TX_CH3_CFG2;

		hfifo_ap_reg_update(reg, en,
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH3_CFG2_VBC_TX_CH3_EN);
		break;
	default:
		return;
	}
}
EXPORT_SYMBOL(hfifo_ap_set_tx_channel_enable);

void hfifo_ap_set_rx_channel_enable(enum vbc_rx_chan_t channel, unsigned int enable)
{
	unsigned int reg = 0;
	unsigned int en = 0;

	if (!!enable)
		en = 1 << 0;

	switch (channel) {
	case VBC_RX_CH0:
		reg = HFIFO_AP_RF_VBC_RX_CH0_CFG2;

		hfifo_ap_reg_update(reg, en,
			BIT_LARK_HFIFO_AP_RF_VBC_RX_CH0_CFG2_VBC_RX_CH0_EN);
		break;
	case VBC_RX_CH1:
		reg = HFIFO_AP_RF_VBC_RX_CH1_CFG2;

		hfifo_ap_reg_update(reg, en,
			BIT_LARK_HFIFO_AP_RF_VBC_RX_CH1_CFG2_VBC_RX_CH1_EN);
		break;
	case VBC_RX_CH2:
		reg = HFIFO_AP_RF_VBC_RX_CH2_CFG2;

		hfifo_ap_reg_update(reg, en,
			BIT_LARK_HFIFO_AP_RF_VBC_RX_CH2_CFG2_VBC_RX_CH2_EN);
		break;
	case VBC_RX_CH3:
		reg = HFIFO_AP_RF_VBC_RX_CH3_CFG2;

		hfifo_ap_reg_update(reg, en,
			BIT_LARK_HFIFO_AP_RF_VBC_RX_CH3_CFG2_VBC_RX_CH3_EN);
		break;
	default:
		return;
	}
}
EXPORT_SYMBOL(hfifo_ap_set_rx_channel_enable);

void hfifo_ap_set_enable(unsigned int enable)
{
	unsigned int reg = 0;
	unsigned int en = 0;

	if (!!enable)
		en = 1 << 0;

	reg = HFIFO_AP_RF_HFIFO_AP_EN;

	hfifo_ap_reg_update(reg, en,
		BIT_LARK_HFIFO_AP_RF_HFIFO_AP_EN_HFIFO_AP_EN);
}
EXPORT_SYMBOL(hfifo_ap_set_enable);

void hfifo_ap_set_soft_reset(unsigned int enable)
{
	unsigned int reg = 0;
	unsigned int en = 0;

	if (!!enable)
		en = 1 << 4;

	reg = HFIFO_AP_RF_HFIFO_AP_EN;

	hfifo_ap_reg_update(reg, en,
		BIT_LARK_HFIFO_AP_RF_HFIFO_AP_EN_HFIFO_AP_SOFT_RST);
}
EXPORT_SYMBOL(hfifo_ap_set_soft_reset);

void hfifo_ap_set_tx_dma_enable(enum vbc_tx_chan_t channel, unsigned int enable)
{
	unsigned int reg = 0;
	u32 en = 0;

	if (!!enable)
		en = 1 << 9;

	switch (channel) {
	case VBC_TX_CH0:
		reg = HFIFO_AP_RF_VBC_TX_CH0_CFG2;

		hfifo_ap_reg_update(reg, en,
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH0_CFG2_VBC_TX_CH0_DMA_EN);
		break;
	case VBC_TX_CH1:
		reg = HFIFO_AP_RF_VBC_TX_CH1_CFG2;

		hfifo_ap_reg_update(reg, en,
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH1_CFG2_VBC_TX_CH1_DMA_EN);
		break;
	case VBC_TX_CH2:
		reg = HFIFO_AP_RF_VBC_TX_CH2_CFG2;

		hfifo_ap_reg_update(reg, en,
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH2_CFG2_VBC_TX_CH2_DMA_EN);
		break;
	case VBC_TX_CH3:
		reg = HFIFO_AP_RF_VBC_TX_CH3_CFG2;

		hfifo_ap_reg_update(reg, en,
			BIT_LARK_HFIFO_AP_RF_VBC_TX_CH3_CFG2_VBC_TX_CH3_DMA_EN);
		break;
	default:
		return;
	}
}
EXPORT_SYMBOL(hfifo_ap_set_tx_dma_enable);

void hfifo_ap_set_rx_dma_enable(enum vbc_rx_chan_t channel, unsigned int enable)
{
	unsigned int reg = 0;
	u32 en = 0;

	if (!!enable)
		en = 1 << 9;

	switch (channel) {
	case VBC_RX_CH0:
		reg = HFIFO_AP_RF_VBC_RX_CH0_CFG2;

		hfifo_ap_reg_update(reg, en,
			BIT_LARK_HFIFO_AP_RF_VBC_RX_CH0_CFG2_VBC_RX_CH0_DMA_EN);
		break;
	case VBC_RX_CH1:
		reg = HFIFO_AP_RF_VBC_RX_CH1_CFG2;

		hfifo_ap_reg_update(reg, en,
			BIT_LARK_HFIFO_AP_RF_VBC_RX_CH1_CFG2_VBC_RX_CH1_DMA_EN);
		break;
	case VBC_RX_CH2:
		reg = HFIFO_AP_RF_VBC_RX_CH2_CFG2;

		hfifo_ap_reg_update(reg, en,
			BIT_LARK_HFIFO_AP_RF_VBC_RX_CH2_CFG2_VBC_RX_CH2_DMA_EN);
		break;
	case VBC_RX_CH3:
		reg = HFIFO_AP_RF_VBC_RX_CH3_CFG2;

		hfifo_ap_reg_update(reg, en,
			BIT_LARK_HFIFO_AP_RF_VBC_RX_CH3_CFG2_VBC_RX_CH3_DMA_EN);
		break;
	default:
		return;
	}
}
EXPORT_SYMBOL(hfifo_ap_set_rx_dma_enable);

int hfifo_ap_get_tx_dma_req(enum vbc_tx_chan_t channel)
{
	int uid = -1;

	switch (channel) {
	case VBC_TX_CH0:
		uid = HFIFO_AP_TX0_DMA_REQ + 1;
		break;
	case VBC_TX_CH1:
		uid = HFIFO_AP_TX1_DMA_REQ + 1;
		break;
	case VBC_TX_CH2:
		uid = HFIFO_AP_TX2_DMA_REQ + 1;
		break;
	case VBC_TX_CH3:
		uid = HFIFO_AP_TX3_DMA_REQ + 1;
		break;
	default:
		uid = -1;
		break;
	}

	return uid;
}
EXPORT_SYMBOL(hfifo_ap_get_tx_dma_req);

int hfifo_ap_get_rx_dma_req(enum vbc_rx_chan_t channel)
{
	int uid = -1;

	switch (channel) {
	case VBC_RX_CH0:
		uid = HFIFO_AP_RX0_DMA_REQ + 1;
		break;
	case VBC_RX_CH1:
		uid = HFIFO_AP_RX1_DMA_REQ + 1;
		break;
	case VBC_RX_CH2:
		uid = HFIFO_AP_RX2_DMA_REQ + 1;
		break;
	case VBC_RX_CH3:
		uid = HFIFO_AP_RX3_DMA_REQ + 1;
		break;
	default:
		uid = -1;
		break;
	}

	return uid;
}
EXPORT_SYMBOL(hfifo_ap_get_rx_dma_req);

void hfifo_ap_trigger_on(enum hfifo_ap_id_t id)
{
	switch (id) {
	case HFIFO_AP01:
		if (hfifo_ap_transfer_get_ref(HFIFO_AP01) == 0) {
			hfifo_ap_set_tx_soft_reset(VBC_TX_CH0, 0);
			hfifo_ap_set_tx_soft_reset(VBC_TX_CH1, 0);

			hfifo_ap_set_tx_channel_enable(VBC_TX_CH0, 1);
			hfifo_ap_set_tx_channel_enable(VBC_TX_CH1, 1);

			hfifo_ap_set_tx_dma_enable(VBC_TX_CH0, 1);
			hfifo_ap_set_tx_dma_enable(VBC_TX_CH1, 1);
		}
		hfifo_ap_transfer_add_ref(HFIFO_AP01);
		break;
	case HFIFO_AP23:
		if (hfifo_ap_transfer_get_ref(HFIFO_AP23) == 0) {
			hfifo_ap_set_tx_soft_reset(VBC_TX_CH2, 0);
			hfifo_ap_set_tx_soft_reset(VBC_TX_CH3, 0);

			hfifo_ap_set_tx_channel_enable(VBC_TX_CH2, 1);
			hfifo_ap_set_tx_channel_enable(VBC_TX_CH3, 1);

			hfifo_ap_set_tx_dma_enable(VBC_TX_CH2, 1);
			hfifo_ap_set_tx_dma_enable(VBC_TX_CH3, 1);
		}
		hfifo_ap_transfer_add_ref(HFIFO_AP23);
		break;
	case HFIFO_AR01:
		if (hfifo_ap_transfer_get_ref(HFIFO_AR01) == 0) {
			hfifo_ap_set_rx_soft_reset(VBC_RX_CH0, 0);
			hfifo_ap_set_rx_soft_reset(VBC_RX_CH1, 0);

			hfifo_ap_set_rx_channel_enable(VBC_RX_CH0, 1);
			hfifo_ap_set_rx_channel_enable(VBC_RX_CH1, 1);

			hfifo_ap_set_rx_dma_enable(VBC_RX_CH0, 1);
			hfifo_ap_set_rx_dma_enable(VBC_RX_CH1, 1);
		}
		hfifo_ap_transfer_add_ref(HFIFO_AR01);
		break;
	case HFIFO_AR23:
		if (hfifo_ap_transfer_get_ref(HFIFO_AR23) == 0) {
			hfifo_ap_set_rx_soft_reset(VBC_RX_CH2, 0);
			hfifo_ap_set_rx_soft_reset(VBC_RX_CH3, 0);

			hfifo_ap_set_rx_channel_enable(VBC_RX_CH2, 1);
			hfifo_ap_set_rx_channel_enable(VBC_RX_CH3, 1);

			hfifo_ap_set_rx_dma_enable(VBC_RX_CH2, 1);
			hfifo_ap_set_rx_dma_enable(VBC_RX_CH3, 1);
		}
		hfifo_ap_transfer_add_ref(HFIFO_AR23);
		break;
	default:
		break;
	}
}
EXPORT_SYMBOL(hfifo_ap_trigger_on);

void hfifo_ap_trigger_off(enum hfifo_ap_id_t id)
{
	switch (id) {
	case HFIFO_AP01:
		hfifo_ap_transfer_dec_ref(HFIFO_AP01);
		if (hfifo_ap_transfer_get_ref(HFIFO_AP01) == 0) {
			hfifo_ap_set_tx_dma_enable(VBC_TX_CH0, 0);
			hfifo_ap_set_tx_dma_enable(VBC_TX_CH1, 0);

			hfifo_ap_set_tx_soft_reset(VBC_TX_CH0, 1);
			hfifo_ap_set_tx_soft_reset(VBC_TX_CH1, 1);

			hfifo_ap_set_tx_channel_enable(VBC_TX_CH0, 0);
			hfifo_ap_set_tx_channel_enable(VBC_TX_CH1, 0);
		}
		break;
	case HFIFO_AP23:
		hfifo_ap_transfer_dec_ref(HFIFO_AP23);
		if (hfifo_ap_transfer_get_ref(HFIFO_AP23) == 0) {
			hfifo_ap_set_tx_dma_enable(VBC_TX_CH2, 0);
			hfifo_ap_set_tx_dma_enable(VBC_TX_CH3, 0);

			hfifo_ap_set_tx_soft_reset(VBC_TX_CH2, 1);
			hfifo_ap_set_tx_soft_reset(VBC_TX_CH3, 1);

			hfifo_ap_set_tx_channel_enable(VBC_TX_CH2, 0);
			hfifo_ap_set_tx_channel_enable(VBC_TX_CH3, 0);
		}
		break;
	case HFIFO_AR01:
		hfifo_ap_transfer_dec_ref(HFIFO_AR01);
		if (hfifo_ap_transfer_get_ref(HFIFO_AR01) == 0) {
			hfifo_ap_set_rx_dma_enable(VBC_RX_CH0, 0);
			hfifo_ap_set_rx_dma_enable(VBC_RX_CH1, 0);

			hfifo_ap_set_rx_soft_reset(VBC_RX_CH0, 1);
			hfifo_ap_set_rx_soft_reset(VBC_RX_CH1, 1);

			hfifo_ap_set_rx_channel_enable(VBC_RX_CH0, 0);
			hfifo_ap_set_rx_channel_enable(VBC_RX_CH1, 0);
		}
		break;
	case HFIFO_AR23:
		hfifo_ap_transfer_dec_ref(HFIFO_AR23);
		if (hfifo_ap_transfer_get_ref(HFIFO_AR23) == 0) {
			hfifo_ap_set_rx_dma_enable(VBC_RX_CH2, 0);
			hfifo_ap_set_rx_dma_enable(VBC_RX_CH3, 0);

			hfifo_ap_set_rx_soft_reset(VBC_RX_CH2, 1);
			hfifo_ap_set_rx_soft_reset(VBC_RX_CH3, 1);

			hfifo_ap_set_rx_channel_enable(VBC_RX_CH2, 0);
			hfifo_ap_set_rx_channel_enable(VBC_RX_CH3, 0);
		}
		break;
	default:
		break;
	}
}
EXPORT_SYMBOL(hfifo_ap_trigger_off);

void hfifo_ap_tx_write_data(enum hfifo_ap_id_t id)
{
	u32 i = 0;
	void *tx_fifo_addr0 = NULL;
	void *tx_fifo_addr1 = NULL;

	switch (id) {
	case HFIFO_AP01:
		tx_fifo_addr0 = tx_virt_addr[VBC_TX_CH0];
		tx_fifo_addr1 = tx_virt_addr[VBC_TX_CH1];

		hfifo_ap_set_tx_soft_reset(VBC_TX_CH0, 0);
		hfifo_ap_set_tx_soft_reset(VBC_TX_CH1, 0);

		hfifo_ap_set_tx_channel_enable(VBC_TX_CH0, 1);
		hfifo_ap_set_tx_channel_enable(VBC_TX_CH1, 1);
		break;
	case HFIFO_AP23:
		tx_fifo_addr0 = tx_virt_addr[VBC_TX_CH2];
		tx_fifo_addr1 = tx_virt_addr[VBC_TX_CH3];

		hfifo_ap_set_tx_soft_reset(VBC_TX_CH2, 0);
		hfifo_ap_set_tx_soft_reset(VBC_TX_CH3, 0);

		hfifo_ap_set_tx_channel_enable(VBC_TX_CH2, 1);
		hfifo_ap_set_tx_channel_enable(VBC_TX_CH3, 1);
		break;
	default:
		break;
	}

	hfifo_ap_set_soft_reset(0);
	hfifo_ap_set_enable(1);

	for (i = 0; i < 20; i++) {
		writel_relaxed(0, tx_fifo_addr0);
		writel_relaxed(0, tx_fifo_addr1);
	}
}
EXPORT_SYMBOL(hfifo_ap_tx_write_data);

static void hfifo_ap_get_tx_virt_addr(void)
{
	tx_virt_addr[VBC_TX_CH0] = ioremap(get_hfifo_ap_mem_phy_base()
								+ get_tx_phy_base(VBC_TX_CH0), 4);
	tx_virt_addr[VBC_TX_CH1] = ioremap(get_hfifo_ap_mem_phy_base()
								+ get_tx_phy_base(VBC_TX_CH1), 4);
	tx_virt_addr[VBC_TX_CH2] = ioremap(get_hfifo_ap_mem_phy_base()
								+ get_tx_phy_base(VBC_TX_CH2), 4);
	tx_virt_addr[VBC_TX_CH3] = ioremap(get_hfifo_ap_mem_phy_base()
								+ get_tx_phy_base(VBC_TX_CH3), 4);
}

static int hfifo_ap23_setup(struct platform_device *pdev, u32 mem_size)
{
	struct resource *tx2_res, *tx3_res;
	struct resource *rx2_res, *rx3_res;

	tx2_res = platform_get_resource_byname(pdev, IORESOURCE_MEM, "sprd,tx2-addr");
	if (IS_ERR_VALUE(tx2_res)) {
		pr_err("ERR: Must give me the HFIFO-AP tx2_res address!\n");
		return -EINVAL;
	}

	tx_phy_base[VBC_TX_CH2] = tx2_res->start;
	tx_mem_size[VBC_TX_CH2] = tx2_res->end - tx2_res->start + 1;
	if (tx2_res->end > mem_size) {
		pr_err("ERR: tx2 memory range %llx exceeds the total memory %x!\n",
			tx2_res->end, mem_size);
		return -EINVAL;
	}

	tx3_res = platform_get_resource_byname(pdev, IORESOURCE_MEM, "sprd,tx3-addr");
	if (IS_ERR_VALUE(tx3_res)) {
		pr_err("ERR: Must give me the HFIFO-AP tx3_res address!\n");
		return -EINVAL;
	}

	tx_phy_base[VBC_TX_CH3] = tx3_res->start;
	tx_mem_size[VBC_TX_CH3] = tx3_res->end - tx3_res->start + 1;
	if (tx3_res->end > mem_size) {
		pr_err("ERR: tx3 memory range %llx exceeds the total memory %x!\n",
			tx3_res->end, mem_size);
		return -EINVAL;
	}

	rx2_res = platform_get_resource_byname(pdev, IORESOURCE_MEM, "sprd,rx2-addr");
	if (IS_ERR_VALUE(rx2_res)) {
		pr_err("ERR: Must give me the HFIFO-AP rx2_res address!\n");
		return -EINVAL;
	}

	rx_phy_base[VBC_RX_CH2] = rx2_res->start;
	rx_mem_size[VBC_RX_CH2] = rx2_res->end - rx2_res->start + 1;
	if (rx2_res->end > mem_size) {
		pr_err("ERR: rx2 memory range %llx exceeds the total memory %x!\n",
			rx2_res->end, mem_size);
		return -EINVAL;
	}

	rx3_res = platform_get_resource_byname(pdev, IORESOURCE_MEM, "sprd,rx3-addr");
	if (IS_ERR_VALUE(rx3_res)) {
		pr_err("ERR: Must give me the HFIFO-AP rx3_res address!\n");
		return -EINVAL;
	}

	rx_phy_base[VBC_RX_CH3] = rx3_res->start;
	rx_mem_size[VBC_RX_CH3] = rx3_res->end - rx3_res->start + 1;
	if (rx3_res->end > mem_size) {
		pr_err("ERR: rx3 memory range %llx exceeds the total memory %x!\n",
			rx3_res->end, mem_size);
		return -EINVAL;
	}

	return 0;
}

void hfifo_ap_ref_clear(void)
{
	hfifo_ap_ref = 0;
	hfifo_ap01_ref = 0;
	hfifo_ar01_ref = 0;
	hfifo_ap23_ref = 0;
	hfifo_ar23_ref = 0;
}

static int hfifo_ap_probe(struct platform_device *pdev)
{
	struct resource *reg_res, *mem_res;
	struct resource *tx0_res, *tx1_res;
	struct resource *rx0_res, *rx1_res;
	struct device_node *np;
	u32 mem_size;

	if (!pdev) {
		pr_err("ERR: %s, pdev is NULL!\n", __func__);
		return -ENODEV;
	}
	np = pdev->dev.of_node;

	agcp_ahb_gpr = syscon_regmap_lookup_by_phandle(np, "sprd,syscon-agcp-ahb");
	if (IS_ERR(agcp_ahb_gpr)) {
		pr_warn("ERR: [%s] Get the agcp ahb syscon failed!\n",
			__func__);
		agcp_ahb_gpr = NULL;
	}

	reg_res = platform_get_resource_byname(pdev, IORESOURCE_MEM, "sprd,reg-addr");
	if (IS_ERR_VALUE(reg_res)) {
		pr_err("ERR: Must give me the HFIFO-AP reg address!\n");
		return -EINVAL;
	}

	hfifo_ap_phy_base = reg_res->start;
	hfifo_ap_virt_base = devm_ioremap_resource(&pdev->dev, reg_res);
	if (IS_ERR_VALUE(hfifo_ap_virt_base)) {
		pr_err("ERR: cannot create iomap reg address for HFIFO-AP!\n");
		return -EINVAL;
	}
	pr_info("reg_res->start is %llx, reg_res->end is %llx", reg_res->start, reg_res->end);

	mem_res = platform_get_resource_byname(pdev, IORESOURCE_MEM, "sprd,mem-addr");
	if (IS_ERR_VALUE(mem_res)) {
		pr_err("ERR: Must give me the HFIFO-AP mem address!\n");
		return -EINVAL;
	}

	hfifo_ap_mem_phy_base = mem_res->start;
	hfifo_ap_mem_virt_base = devm_ioremap_resource(&pdev->dev, mem_res);
	if (IS_ERR_VALUE(hfifo_ap_mem_virt_base)) {
		pr_err("ERR: cannot create iomap mem address for HFIFO-AP!\n");
		return -EINVAL;
	}
	mem_size = mem_res->end - mem_res->start;
	pr_info("mem_res->start is %llx, mem_res->end is %llx", mem_res->start, mem_res->end);

	tx0_res = platform_get_resource_byname(pdev, IORESOURCE_MEM, "sprd,tx0-addr");
	if (IS_ERR_VALUE(tx0_res)) {
		pr_err("ERR: Must give me the HFIFO-AP tx0_res address!\n");
		return -EINVAL;
	}

	tx_phy_base[VBC_TX_CH0] = tx0_res->start;
	tx_mem_size[VBC_TX_CH0] = tx0_res->end - tx0_res->start + 1;
	if (tx0_res->end > mem_size) {
		pr_err("ERR: tx0 memory range %llx exceeds the total memory %x!\n",
			tx0_res->end, mem_size);
		return -EINVAL;
	}

	tx1_res = platform_get_resource_byname(pdev, IORESOURCE_MEM, "sprd,tx1-addr");
	if (IS_ERR_VALUE(tx1_res)) {
		pr_err("ERR: Must give me the HFIFO-AP tx1_res address!\n");
		return -EINVAL;
	}

	tx_phy_base[VBC_TX_CH1] = tx1_res->start;
	tx_mem_size[VBC_TX_CH1] = tx1_res->end - tx1_res->start + 1;
	if (tx1_res->end > mem_size) {
		pr_err("ERR: tx1 memory range %llx exceeds the total memory %x!\n",
			tx1_res->end, mem_size);
		return -EINVAL;
	}

	rx0_res = platform_get_resource_byname(pdev, IORESOURCE_MEM, "sprd,rx0-addr");
	if (IS_ERR_VALUE(rx0_res)) {
		pr_err("ERR: Must give me the HFIFO-AP rx0_res address!\n");
		return -EINVAL;
	}

	rx_phy_base[VBC_RX_CH0] = rx0_res->start;
	rx_mem_size[VBC_RX_CH0] = rx0_res->end - rx0_res->start + 1;
	if (rx0_res->end > mem_size) {
		pr_err("ERR: rx0 memory range %llx exceeds the total memory %x!\n",
			rx0_res->end, mem_size);
		return -EINVAL;
	}

	rx1_res = platform_get_resource_byname(pdev, IORESOURCE_MEM, "sprd,rx1-addr");
	if (IS_ERR_VALUE(rx1_res)) {
		pr_err("ERR: Must give me the HFIFO-AP rx1_res address!\n");
		return -EINVAL;
	}

	rx_phy_base[VBC_RX_CH1] = rx1_res->start;
	rx_mem_size[VBC_RX_CH1] = rx1_res->end - rx1_res->start + 1;
	if (rx1_res->end > mem_size) {
		pr_err("ERR: rx1 memory range %llx exceeds the total memory %x!\n",
			rx1_res->end, mem_size);
		return -EINVAL;
	}

	if (hfifo_ap23_setup(pdev, mem_size) < 0)
		return -EINVAL;

	hfifo_ap_ref_clear();
	hfifo_ap_get_tx_virt_addr();

	return 0;
}

static const struct of_device_id hfifo_ap_of_match[] = {
	{.compatible = "unisoc,hfifo-ap", },
	{ }
};

struct platform_driver hfifo_ap_driver = {
	.driver = {
		.name = "hfifp_ap",
		.owner = THIS_MODULE,
		.of_match_table = hfifo_ap_of_match,
	},
	.probe = hfifo_ap_probe,
};

MODULE_DESCRIPTION("hfifo ap driver v1");
MODULE_LICENSE("GPL");
