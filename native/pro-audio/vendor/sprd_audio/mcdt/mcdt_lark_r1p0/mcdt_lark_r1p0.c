// SPDX-License-Identifier: GPL-2.0-only
/*
 * SPDX-FileCopyrightText: 2015 Spreadtrum Communications (Shanghai) Co., Ltd
 * SPDX-FileCopyrightText: 2016 Unisoc (Shanghai) Technologies Co., Ltd
 *
 */

#define pr_fmt(fmt) "[MCDT] "fmt

#include <linux/debugfs.h>
#include <linux/of.h>
#include <linux/mfd/syscon.h>
#include <linux/regmap.h>
#include "mcdt_hw.h"
#include "mcdt_lark_r1p0.h"
#include "audio-misc.h"

#define MCDT_REG_SIZE			(0x160 + 0x10)
#define MCDT_DMA_AP_ADC_CHANNEL		2
#define MCDT_DMA_AP_DAC_CHANNEL		2

/* AGCP AHB registers doesn't defined by global header file. So
 * define them here.
 */
#define REG_AGCP_GLB_RF_MODULE_EB_STS	0x00
#define BIT_MCDT_EN		BIT(5)
#define BIT_MCDT_CP_EN	BIT(13)
#define BIT_MCDT_AP_EN	BIT(15)

static void __iomem *membase;
static unsigned long memphys;
static unsigned long mem_dma_phys;
static unsigned int mcdt_reg_size;

static struct channel_status g_dac_channel[dac_channel_max];
static struct channel_status g_adc_channel[adc_channel_max];
static struct irq_desc_mcdt gadc_irq_desc[adc_channel_max];
static struct irq_desc_mcdt gdac_irq_desc[dac_channel_max];
static int mcdt_adc_dma_channel[MCDT_DMA_AP_ADC_CHANNEL];
static int mcdt_dac_dma_channel[MCDT_DMA_AP_DAC_CHANNEL];
static struct mutex mcdt_mutex;

static struct regmap *agcp_ahb_gpr;

static DEFINE_SPINLOCK(mcdt_lock);

static bool check_agcp_mcdt_clock(void)
{
	u32 val;
	int ret;

	if (agcp_ahb_gpr) {
		ret = regmap_read(agcp_ahb_gpr, REG_AGCP_GLB_RF_MODULE_EB_STS,
				  &val);
		if (!ret)
			return (val & (BIT_MCDT_EN | BIT_MCDT_AP_EN | BIT_MCDT_CP_EN))
					? true : false;
	}
	return true;
}

static inline int mcdt_reg_read(void __iomem *reg)
{
	if (!check_agcp_mcdt_clock()) {
		pr_err("%s agcp mcdt clock not available\n", __func__);
		return 0;
	}
	return readl_relaxed(reg);
}

static inline void mcdt_reg_raw_write(void __iomem *reg, int val)
{
	if (!check_agcp_mcdt_clock()) {
		pr_err("%s agcp mcdt clock not available\n", __func__);
		return;
	}

	writel_relaxed(val, reg);
}

/*
 * offset:	reg offset
 * val:		bit value
 * mask:	bit mask
 *
 */
static int mcdt_reg_update(unsigned int offset, int val, int mask)
{
	void __iomem *reg;
	int new, old;

	if (!check_agcp_mcdt_clock()) {
		pr_err("%s agcp mcdt clock not available\n", __func__);
		return 0;
	}

	reg = membase + offset;
	spin_lock(&mcdt_lock);
	old = mcdt_reg_read(reg);
	new = (old & ~mask) | (val & mask); // only modify mask's value
	mcdt_reg_raw_write(reg, new);
	spin_unlock(&mcdt_lock);

	return old != new;
}

static void mcdt_da_set_watermark(enum MCDT_CHAN_NUM chan_num,
	unsigned int full, unsigned int empty)
{
	unsigned int reg = REG_LARK_MCDT_RF_MCDT_DAC7_CFG2 + ((MCDT_CHAN7 - chan_num) << 4);

	if (!check_agcp_mcdt_clock()) {
		pr_err("%s agcp mcdt clock not available\n", __func__);
		return;
	}

	mcdt_reg_update(reg,
			BIT_LARK_MCDT_RF_CFG_DAC7_FIFO_AE_LVL(empty),
			BIT_LARK_MCDT_RF_CFG_DAC7_FIFO_AE_LVL(0x1FF));
}

static void mcdt_ad_set_watermark(enum MCDT_CHAN_NUM chan_num,
	unsigned int full, unsigned int empty)
{
	unsigned int reg = REG_LARK_MCDT_RF_MCDT_ADC7_CFG2 + ((MCDT_CHAN7 - chan_num) << 4);

	if (!check_agcp_mcdt_clock()) {
		pr_err("%s agcp mcdt clock not available\n", __func__);
		return;
	}

	mcdt_reg_update(reg,
			BIT_LARK_MCDT_RF_CFG_ADC7_FIFO_AF_LVL(full),
			BIT_LARK_MCDT_RF_CFG_ADC7_FIFO_AF_LVL(0x1FF));
}

static void mcdt_da_dma_enable(enum MCDT_CHAN_NUM chan_num, unsigned int en)
{
	unsigned int reg = REG_LARK_MCDT_RF_MCDT_DAC7_CFG3 + ((MCDT_CHAN7 - chan_num) << 4);

	if (!check_agcp_mcdt_clock()) {
		pr_err("%s agcp mcdt clock not available\n", __func__);
		return;
	}

	mcdt_reg_update(reg, en ? BIT_LARK_MCDT_RF_CFG_RF0_DAC7_DMA_EN : 0,
		BIT_LARK_MCDT_RF_CFG_RF0_DAC7_DMA_EN);
}

static void mcdt_ad_dma_enable(enum MCDT_CHAN_NUM chan_num, unsigned int en)
{
	unsigned int reg = REG_LARK_MCDT_RF_MCDT_ADC7_CFG3 + ((MCDT_CHAN7 - chan_num) << 4);

	if (!check_agcp_mcdt_clock()) {
		pr_err("%s agcp mcdt clock not available\n", __func__);
		return;
	}

	mcdt_reg_update(reg, en ? BIT_LARK_MCDT_RF_CFG_RF0_ADC7_DMA_EN : 0,
		BIT_LARK_MCDT_RF_CFG_RF0_ADC7_DMA_EN);
}

static int mcdt_chan_fifo_int_enable_shift(enum MCDT_CHAN_NUM chan_num,
				enum MCDT_FIFO_INT int_type, unsigned int reg)
{
	unsigned int shift = 0;

	switch (int_type) {
	//case MCDT_ADC_FIFO_AE_INT:	//dsp adc ae
	//case MCDT_DAC_FIFO_AF_INT:	//dsp dac af
	case MCDT_ADC_FIFO_AF_INT:
		mcdt_reg_update(reg, BIT_LARK_MCDT_RF_CFG_RF0_ADC_AP_AF_INT_EN(1 << chan_num),
					1 << chan_num);
		return -1;
	case MCDT_DAC_FIFO_AE_INT:
		mcdt_reg_update(reg, BIT_LARK_MCDT_RF_CFG_RF0_DAC_AP_AE_INT_EN(1 << chan_num),
					1 << chan_num);
		return -1;
	case MCDT_ADC_FIFO_EMPTY_INT:
	case MCDT_DAC_FIFO_EMPTY_INT:
		shift = 8;
		break;
	case MCDT_ADC_FIFO_FULL_INT:
	case MCDT_DAC_FIFO_FULL_INT:
		shift = 9;
		break;
	case MCDT_ADC_FIFO_OVFL_INT:
	case MCDT_DAC_FIFO_OVFL_INT:
		shift = 10;
		break;
	default:
		break;
	}

	return shift;
}

static void mcdt_chan_fifo_int_enable(enum MCDT_CHAN_NUM chan_num,
				 enum MCDT_FIFO_INT int_type, unsigned int en)
{
	unsigned int reg = 0;
	unsigned int shift = 0;

	if (!check_agcp_mcdt_clock()) {
		pr_err("%s agcp mcdt clock not available\n", __func__);
		return;
	}

	if (int_type >= MCDT_ADC_FIFO_AE_INT && int_type <= MCDT_ADC_FIFO_UNDER_OVFL_INT) {
		if (int_type == MCDT_ADC_FIFO_AE_INT)
			reg = REG_LARK_MCDT_RF_MCDT_ADC7_CFG1 + ((MCDT_CHAN7 - chan_num) << 4);
		else if (int_type == MCDT_ADC_FIFO_AF_INT)
			reg = REG_LARK_MCDT_RF_MCDT_ADC_AF_CFG0;
		else
			reg = REG_LARK_MCDT_RF_MCDT_ADC7_CFG3 + ((MCDT_CHAN7 - chan_num) << 4);
	} else if (int_type >= MCDT_DAC_FIFO_AE_INT && int_type <= MCDT_DAC_FIFO_UNDER_OVFL_INT) {
		if (int_type == MCDT_DAC_FIFO_AF_INT)
			reg = REG_LARK_MCDT_RF_MCDT_DAC7_CFG1 + ((MCDT_CHAN7 - chan_num) << 4);
		else if (int_type == MCDT_DAC_FIFO_AE_INT)
			reg = REG_LARK_MCDT_RF_MCDT_DAC_AE_CFG0;
		else
			reg = REG_LARK_MCDT_RF_MCDT_DAC7_CFG3 + ((MCDT_CHAN7 - chan_num) << 4);
	}

	shift = mcdt_chan_fifo_int_enable_shift(chan_num, int_type, reg);
	if (shift == -1)
		return;

	mcdt_reg_update(reg, en ? (1 << shift) : 0, 1 << shift);
}

static int mcdt_chan_fifo_int_clr_shift(enum MCDT_FIFO_INT int_type)
{
	unsigned int shift = 0;

	switch (int_type) {
	case MCDT_ADC_FIFO_AE_INT:
	case MCDT_DAC_FIFO_AE_INT:
		shift = 8;
		break;
	case MCDT_ADC_FIFO_AF_INT:
	case MCDT_DAC_FIFO_AF_INT:
		shift = 12;
		break;
	// below is err_buf int
	case MCDT_ADC_FIFO_EMPTY_INT:
	case MCDT_DAC_FIFO_EMPTY_INT:
		shift = 16;
		break;
	case MCDT_ADC_FIFO_FULL_INT:
	case MCDT_DAC_FIFO_FULL_INT:
		shift = 20;
		break;
	case MCDT_ADC_FIFO_OVFL_INT:
	case MCDT_DAC_FIFO_OVFL_INT:
		shift = 24;
		break;
	case MCDT_ADC_FIFO_UNDER_OVFL_INT:
	case MCDT_DAC_FIFO_UNDER_OVFL_INT:
		shift = 28;
		break;
	default:
		break;
	}

	return shift;
}

static void mcdt_chan_fifo_int_clr(enum MCDT_CHAN_NUM chan_num,
			      enum MCDT_FIFO_INT int_type)
{
	unsigned int reg = 0;
	unsigned int shift = 0;

	if (!check_agcp_mcdt_clock()) {
		pr_err("%s agcp mcdt clock not available\n", __func__);
		return;
	}

	if (int_type >= MCDT_ADC_FIFO_AE_INT && int_type <= MCDT_ADC_FIFO_UNDER_OVFL_INT)
		reg = REG_LARK_MCDT_RF_MCDT_ADC7_CFG0 + ((MCDT_CHAN7 - chan_num) << 4);
	else if (int_type >= MCDT_DAC_FIFO_AE_INT && int_type <= MCDT_DAC_FIFO_UNDER_OVFL_INT)
		reg = REG_LARK_MCDT_RF_MCDT_DAC7_CFG0 + ((MCDT_CHAN7 - chan_num) << 4);

	shift = mcdt_chan_fifo_int_clr_shift(int_type);

	mcdt_reg_update(reg, 1 << shift, 1 << shift);	//set 1
	mcdt_reg_update(reg, 0, 1 << shift);			//set 0
}

static void mcdt_da_int_en(enum MCDT_CHAN_NUM chan_num, unsigned int en)
{
	mcdt_chan_fifo_int_enable(chan_num, MCDT_DAC_FIFO_AE_INT, en);
}

static void mcdt_ad_int_en(enum MCDT_CHAN_NUM chan_num, unsigned int en)
{
	mcdt_chan_fifo_int_enable(chan_num, MCDT_ADC_FIFO_AF_INT, en);
}

static void mcdt_clr_da_int(enum MCDT_CHAN_NUM chan_num)
{
	mcdt_chan_fifo_int_clr(chan_num, MCDT_DAC_FIFO_AE_INT);
}

static void mcdt_clr_ad_int(enum MCDT_CHAN_NUM chan_num)
{
	mcdt_chan_fifo_int_clr(chan_num, MCDT_ADC_FIFO_AF_INT);
}

static int mcdt_is_chan_fifo_sts(unsigned int chan_num,
	enum MCDT_FIFO_STS fifo_sts)
{
	void __iomem *reg = membase;
	unsigned int shift = 0;

	if (!check_agcp_mcdt_clock()) {
		pr_err("%s agcp mcdt clock not available\n", __func__);
		return 0;
	}
	if (fifo_sts >= MCDT_ADC_FIFO_REAL_FULL && fifo_sts <= MCDT_ADC_FIFO_AE)
		reg += REG_LARK_MCDT_RF_MCDT_ADC7_RO1 + ((7 - chan_num) << 4);
	else if (fifo_sts >= MCDT_DAC_FIFO_REAL_FULL && fifo_sts <= MCDT_DAC_FIFO_AE)
		reg += REG_LARK_MCDT_RF_MCDT_DAC7_RO1 + ((7 - chan_num) << 4);

	switch (fifo_sts) {
	case MCDT_ADC_FIFO_REAL_FULL:
	case MCDT_DAC_FIFO_REAL_FULL:
		shift = 3;
		break;
	case MCDT_ADC_FIFO_REAL_EMPTY:
	case MCDT_DAC_FIFO_REAL_EMPTY:
		shift = 2;
		break;
	case MCDT_ADC_FIFO_AF:
	case MCDT_DAC_FIFO_AF:
		shift = 1;
		break;
	case MCDT_ADC_FIFO_AE:
	case MCDT_DAC_FIFO_AE:
		shift = 0;
		break;
	// case MCDT_ADC_FIFO_WRITE_OVFL_CNT:
	// case MCDT_DAC_FIFO_WRITE_OVFL_CNT:
	// case MCDT_ADC_FIFO_READ_UNDER_OVFL_CNT:
	// case MCDT_DAC_FIFO_READ_UNDER_OVFL_CNT:
	default:
		break;
	}

	return !!(mcdt_reg_read(reg) & (1 << shift));
}

// adc af /dac ae int enable ?
static void mcdt_int_to_ap_enable(enum MCDT_CHAN_NUM chan_num, unsigned int en)
{
	mcdt_chan_fifo_int_enable(chan_num, MCDT_DAC_FIFO_AE_INT, en);
	mcdt_chan_fifo_int_enable(chan_num, MCDT_ADC_FIFO_AF_INT, en);
}

/*
 * default dac dma chan: 4, 5
 *
 */
// chan4
static void mcdt_ap_dac_dma_ch0_sel(unsigned int chan_num)
{
	unsigned int reg = REG_LARK_MCDT_RF_MCDT_DAC_DMA_CFG0;

	if (!check_agcp_mcdt_clock()) {
		pr_err("%s agcp mcdt clock not available\n", __func__);
		return;
	}

	mcdt_reg_update(reg, BIT_LARK_MCDT_RF_CFG_RF0_DAC_DMA_REQ_AP_CHN0_SEL(chan_num),
			BIT_LARK_MCDT_RF_CFG_RF0_DAC_DMA_REQ_AP_CHN0_SEL(0x7));
}

// chan5
static void mcdt_ap_dac_dma_ch1_sel(unsigned int chan_num)
{
	unsigned int reg = REG_LARK_MCDT_RF_MCDT_DAC_DMA_CFG0;

	if (!check_agcp_mcdt_clock()) {
		pr_err("%s agcp mcdt clock not available\n", __func__);
		return;
	}
	mcdt_reg_update(reg, BIT_LARK_MCDT_RF_CFG_RF0_DAC_DMA_REQ_AP_CHN1_SEL(chan_num),
			BIT_LARK_MCDT_RF_CFG_RF0_DAC_DMA_REQ_AP_CHN1_SEL(0x7));
}

#if 0
static void mcdt_cp_dac_dma_ch3_sel(unsigned int chan_num)
{
	if (!check_agcp_mcdt_clock()) {
		pr_err("%s agcp mcdt clock not available\n", __func__);
		return;
	}
	mcdt_reg_update(MCDT_DMA_REQ_CFG1, BIT_MCDT_DAC_DMA_CH10_SEL0(chan_num),
		BIT_MCDT_DAC_DMA_CH10_SEL0(0xf));
}
#endif

static void mcdt_ap_adc_dma_ch0_sel(unsigned int chan_num)
{
	unsigned int reg = REG_LARK_MCDT_RF_MCDT_ADC_DMA_CFG0;

	if (!check_agcp_mcdt_clock()) {
		pr_err("%s agcp mcdt clock not available\n", __func__);
		return;
	}
	mcdt_reg_update(reg, BIT_LARK_MCDT_RF_CFG_RF0_ADC_DMA_REQ_AP_CHN0_SEL(chan_num),
			BIT_LARK_MCDT_RF_CFG_RF0_ADC_DMA_REQ_AP_CHN0_SEL(0x7));
}

static void mcdt_ap_adc_dma_ch1_sel(unsigned int chan_num)
{
	unsigned int reg = REG_LARK_MCDT_RF_MCDT_ADC_DMA_CFG0;

	if (!check_agcp_mcdt_clock()) {
		pr_err("%s agcp mcdt clock not available\n", __func__);
		return;
	}
	mcdt_reg_update(reg, BIT_LARK_MCDT_RF_CFG_RF0_ADC_DMA_REQ_AP_CHN1_SEL(chan_num),
			BIT_LARK_MCDT_RF_CFG_RF0_ADC_DMA_REQ_AP_CHN1_SEL(0x7));
}

#if 0
static void mcdt_cp_adc_dma_ch3_sel(unsigned int chan_num)
{
	if (!check_agcp_mcdt_clock()) {
		pr_err("%s agcp mcdt clock not available\n", __func__);
		return;
	}
	mcdt_reg_update(MCDT_DMA_REQ_CFG2, BIT_MCDT_ADC_DMA_CH8_SEL0(chan_num),
		BIT_MCDT_ADC_DMA_CH8_SEL0(0xf));
}
#endif

// when change one channel ack, must change other.
// now, use default ack --- channel
static void mcdt_dac_dma_chan_ack_sel(unsigned int chan_num,
				 enum MCDT_DAC_DMA_ACK ack_num)
{
	unsigned int reg = REG_LARK_MCDT_RF_MCDT_DAC7_CFG3 + ((MCDT_CHAN7 - chan_num) << 4);

	if (!check_agcp_mcdt_clock()) {
		pr_err("%s agcp mcdt clock not available\n", __func__);
		return;
	}

	mcdt_reg_update(reg, BIT_LARK_MCDT_RF_CFG_RF0_MCDT_DAC_DMA_CH7_ACK_SEL(ack_num),
		BIT_LARK_MCDT_RF_CFG_RF0_MCDT_DAC_DMA_CH7_ACK_SEL(0x7));
}

static void mcdt_adc_dma_chan_ack_sel(unsigned int chan_num,
				 enum MCDT_ADC_DMA_ACK ack_num)
{
	unsigned int reg = REG_LARK_MCDT_RF_MCDT_ADC7_CFG3 + ((MCDT_CHAN7 - chan_num) << 4);

	if (!check_agcp_mcdt_clock()) {
		pr_err("%s agcp mcdt clock not available\n", __func__);
		return;
	}

	mcdt_reg_update(reg, BIT_LARK_MCDT_RF_CFG_RF0_MCDT_ADC_DMA_CH7_ACK_SEL(ack_num),
		BIT_LARK_MCDT_RF_CFG_RF0_MCDT_ADC_DMA_CH7_ACK_SEL(0x7));
}

void mcdt_lark_da_fifo_clr_r1(unsigned int chan_num)
{
	unsigned int reg = REG_LARK_MCDT_RF_MCDT_DAC7_CFG1 + ((MCDT_CHAN7 - chan_num) << 4);

	if (!check_agcp_mcdt_clock()) {
		pr_err("%s agcp mcdt clock not available\n", __func__);
		return;
	}

	mcdt_reg_update(reg, BIT_LARK_MCDT_RF_CFG_DAC7_FIFO_CLR,
		BIT_LARK_MCDT_RF_CFG_DAC7_FIFO_CLR);
	mcdt_reg_update(reg, 0, BIT_LARK_MCDT_RF_CFG_DAC7_FIFO_CLR);
}
EXPORT_SYMBOL(mcdt_lark_da_fifo_clr_r1);

void mcdt_lark_ad_fifo_clr_r1(unsigned int chan_num)
{
	unsigned int reg = REG_LARK_MCDT_RF_MCDT_ADC7_CFG1 + ((MCDT_CHAN7 - chan_num) << 4);

	if (!check_agcp_mcdt_clock()) {
		pr_err("%s agcp mcdt clock not available\n", __func__);
		return;
	}

	mcdt_reg_update(reg, BIT_LARK_MCDT_RF_CFG_ADC7_FIFO_CLR,
		BIT_LARK_MCDT_RF_CFG_ADC7_FIFO_CLR);
	mcdt_reg_update(reg, 0, BIT_LARK_MCDT_RF_CFG_ADC7_FIFO_CLR);
}
EXPORT_SYMBOL(mcdt_lark_ad_fifo_clr_r1);

static unsigned int mcdt_is_da_fifo_real_full(enum MCDT_CHAN_NUM chan_num)
{
	return mcdt_is_chan_fifo_sts(chan_num, MCDT_DAC_FIFO_REAL_FULL);
}

static unsigned int mcdt_is_ad_fifo_real_empty(enum MCDT_CHAN_NUM chan_num)
{
	return mcdt_is_chan_fifo_sts(chan_num, MCDT_ADC_FIFO_REAL_EMPTY);
}

static unsigned int mcdt_wait_dac_tx_fifo_valid(enum MCDT_CHAN_NUM chan_num)
{
	while (mcdt_is_da_fifo_real_full(chan_num))
		usleep_range(10, 15);

	return 0;
}

static unsigned int mcdt_wait_adc_rx_fifo_valid(enum MCDT_CHAN_NUM chan_num)
{
	while (mcdt_is_ad_fifo_real_empty(chan_num))
		usleep_range(10, 15);

	return 0;
}

static unsigned int mcdt_dac_phy_write(enum MCDT_CHAN_NUM chan_num,
	unsigned int val, unsigned int *err_code)
{
	unsigned int ret = 0;
	void __iomem *reg = membase;

	if (!check_agcp_mcdt_clock()) {
		pr_err("%s agcp mcdt clock not available\n", __func__);
		return 0;
	}

	*err_code = 0;
	if (chan_num >= 0 && chan_num <= 4)
		reg += MEM_MCDT_AP_WRITE_FIFO_BASE + chan_num * 0x200;
	if (chan_num >= 5 && chan_num <= 7)
		reg += MEM_MCDT_AP_WRITE_FIFO_BASE + 0x1000 + (chan_num - 5) * 0x800;

	if (mcdt_is_da_fifo_real_full(chan_num))
		*err_code = -1;
	else
		mcdt_reg_raw_write(reg, val);

	return ret;
}

static unsigned int mcdt_adc_phy_read(enum MCDT_CHAN_NUM chan_num,
		unsigned int *err_code)
{
	unsigned int read = 0;
	unsigned int ret = 0;
	void __iomem *reg = membase;

	if (!check_agcp_mcdt_clock()) {
		pr_err("%s agcp mcdt clock not available\n", __func__);
		return 0;
	}

	*err_code = 0;
	if (chan_num >= 0 && chan_num <= 4)
		reg += MEM_MCDT_AP_READ_FIFO_BASE + chan_num * 0x200;
	if (chan_num >= 5 && chan_num <= 7)
		reg += MEM_MCDT_AP_READ_FIFO_BASE + 0x1000 + (chan_num - 5) * 0x800;

	if (mcdt_is_ad_fifo_real_empty(chan_num))
		*err_code = -1;
	else
		read = mcdt_reg_read(reg);

	return ret;
}

static unsigned int mcdt_dac_int_init(enum MCDT_CHAN_NUM id)
{
	mcdt_da_int_en(id, 1);
	// ?
	if (g_adc_channel[id].int_enabled == 0)
		mcdt_int_to_ap_enable(id, 1);

	return 0;
}

static unsigned int mcdt_adc_int_init(enum MCDT_CHAN_NUM id)
{
	mcdt_ad_int_en(id, 1);
	// ?
	if (g_dac_channel[id].int_enabled == 0)
		mcdt_int_to_ap_enable(id, 1);

	return 0;
}

static int mcdt_send_data_use_dma(unsigned int channel,
				   enum MCDT_AP_DMA_CHAN dma_chan)
{
	int uid = -1;

	mcdt_da_dma_enable(channel, 1);
	switch (dma_chan) {
	case MCDT_AP_DMA_CH0:
		mcdt_ap_dac_dma_ch0_sel(channel);
		mcdt_dac_dma_chan_ack_sel(channel, MCDT_AP_CH0_TX_WT);
		uid = MCDT_AP_DAC_CH0_WR_REQ + 1;
		break;
	case MCDT_AP_DMA_CH1:
		mcdt_ap_dac_dma_ch1_sel(channel);
		mcdt_dac_dma_chan_ack_sel(channel, MCDT_AP_CH1_TX_WT);
		uid = MCDT_AP_DAC_CH1_WR_REQ + 1;
		break;
	default:
		uid = -1;
		break;
	}

	return uid;
}

void mcdt_lark_usb_send_data_to_dsp_r1(unsigned int channel, unsigned int emptymark)
{
/*
 * mcdt_da_fifo_clr_r2(channel);
 * mcdt_da_set_watermark(channel, 0, emptymark);
 * mcdt_da_dma_enable(channel, 1);
 * mcdt_cp_dac_dma_ch3_sel(channel);
 * mcdt_dac_dma_chan_ack_sel(channel, MCDT_DAC_CP_ACK_USB);
 */
}
EXPORT_SYMBOL(mcdt_lark_usb_send_data_to_dsp_r1);

void mcdt_lark_usb_send_disable_r1(unsigned int channel)
{
	mcdt_da_dma_enable(channel, 0);
	mcdt_lark_da_fifo_clr_r1(channel);
}
EXPORT_SYMBOL(mcdt_lark_usb_send_disable_r1);

/*
 *return : dma request uid,err return -1.
 */
static int mcdt_rev_data_use_dma(unsigned int channel,
				  enum MCDT_AP_DMA_CHAN dma_chan)
{
	int uid = -1;

	mcdt_ad_dma_enable(channel, 1);
	switch (dma_chan) {
	case MCDT_AP_DMA_CH0:
		mcdt_ap_adc_dma_ch0_sel(channel);
		mcdt_adc_dma_chan_ack_sel(channel, MCDT_AP_CH0_RX_RD);
		uid = MCDT_AP_ADC_CH0_RD_REQ + 1;
		break;
	case MCDT_AP_DMA_CH1:
		mcdt_ap_adc_dma_ch1_sel(channel);
		mcdt_adc_dma_chan_ack_sel(channel, MCDT_AP_CH1_RX_RD);
		uid = MCDT_AP_ADC_CH1_RD_REQ + 1;
		break;
	default:
		uid = -1;
		break;
	}

	return uid;
}

void mcdt_lark_usb_rev_data_from_dsp_r1(unsigned int channel, unsigned int fullmark)
{
/*
 * mcdt_ad_fifo_clr_r2(channel);
 * mcdt_ad_set_watermark(channel, fullmark, 0);
 * mcdt_ad_dma_enable(channel, 1);
 * mcdt_cp_adc_dma_ch3_sel(channel);
 * mcdt_adc_dma_chan_ack_sel(channel, MCDT_ADC_CP_ACK_USB);
 */
}
EXPORT_SYMBOL(mcdt_lark_usb_rev_data_from_dsp_r1);

void mcdt_lark_usb_rev_disable_r1(unsigned int channel)
{
	mcdt_ad_dma_enable(channel, 0);
	mcdt_lark_ad_fifo_clr_r1(channel);
}
EXPORT_SYMBOL(mcdt_lark_usb_rev_disable_r1);


static unsigned int mcdt_sent_to_mcdt(unsigned int channel,
				      unsigned int *tx_buf)
{
	unsigned int err_code = 0;

	if (!tx_buf)
		return -1;

	mcdt_wait_dac_tx_fifo_valid(channel);
	mcdt_dac_phy_write(channel, *tx_buf, &err_code);

	return err_code;
}

int mcdt_lark_write_r1(unsigned int channel, char *tx_buf, unsigned int size)
{
	unsigned int i = 0;
	unsigned int size_dword = size / 4;
	unsigned int *temp_buf = (unsigned int *)tx_buf;

	while (i < size_dword) {
		if (mcdt_sent_to_mcdt(channel, temp_buf + i))
			return -1;
		i++;
	}

	return 0;
}

static unsigned int mcdt_recv_from_mcdt(unsigned int channel,
					unsigned int *rx_buf)
{
	unsigned int err_code = 0;

	if (!rx_buf)
		return -1;

	mcdt_wait_adc_rx_fifo_valid(channel);
	*rx_buf = mcdt_adc_phy_read(channel, &err_code);

	return err_code;
}

int mcdt_lark_read_r1(unsigned int channel, char *rx_buf, unsigned int size)
{
	unsigned int i = 0;
	unsigned int size_dword = size / 4;
	unsigned int *temp_buf = (unsigned int *)rx_buf;

	while (i < size_dword) {
		if (mcdt_recv_from_mcdt(channel, temp_buf + i))
			return -1;
		i++;
	}

	return 0;
}

// adc/dac base address ?
unsigned long mcdt_lark_adc_phy_addr_r1(unsigned int channel)
{
	unsigned int reg;

	if (channel >= 0 && channel <= 4)
		reg = MEM_MCDT_AP_READ_FIFO_BASE + channel * 0x200;
	if (channel >= 5 && channel <= 7)
		reg = MEM_MCDT_AP_READ_FIFO_BASE + 0x1000 + (channel - 5) * 0x800;
	return reg;
}
EXPORT_SYMBOL(mcdt_lark_adc_phy_addr_r1);

unsigned long mcdt_lark_dac_phy_addr_r1(unsigned int channel)
{
	unsigned int reg;

	if (channel >= 0 && channel <= 4)
		reg = MEM_MCDT_AP_WRITE_FIFO_BASE + channel * 0x200;
	if (channel >= 5 && channel <= 7)
		reg = MEM_MCDT_AP_WRITE_FIFO_BASE + 0x1000 + (channel - 5) * 0x800;
	return reg;
}
EXPORT_SYMBOL(mcdt_lark_dac_phy_addr_r1);

unsigned long mcdt_lark_adc_dma_phy_addr_r1(unsigned int channel)
{
	unsigned int reg;

	if (channel >= 0 && channel <= 4)
		reg = MEM_MCDT_AP_READ_FIFO_BASE + channel * 0x200;
	if (channel >= 5 && channel <= 7)
		reg = MEM_MCDT_AP_READ_FIFO_BASE + 0x1000 + (channel - 5) * 0x800;
	return reg;
}
EXPORT_SYMBOL(mcdt_lark_adc_dma_phy_addr_r1);

unsigned long mcdt_lark_dac_dma_phy_addr_r1(unsigned int channel)
{
	unsigned int reg;

	if (channel >= 0 && channel <= 4)
		reg = MEM_MCDT_AP_WRITE_FIFO_BASE + channel * 0x200;
	if (channel >= 5 && channel <= 7)
		reg = MEM_MCDT_AP_WRITE_FIFO_BASE + 0x1000 + (channel - 5) * 0x800;
	return reg;
}
EXPORT_SYMBOL(mcdt_lark_dac_dma_phy_addr_r1);



unsigned int mcdt_lark_is_adc_full_r1(unsigned int channel)
{
	return mcdt_is_chan_fifo_sts(channel, MCDT_ADC_FIFO_REAL_FULL);
}

unsigned int mcdt_lark_is_adc_empty_r1(unsigned int channel)
{
	return mcdt_is_chan_fifo_sts(channel, MCDT_ADC_FIFO_REAL_EMPTY);
}

unsigned int mcdt_lark_is_dac_full_r1(unsigned int channel)
{
	return mcdt_is_chan_fifo_sts(channel, MCDT_DAC_FIFO_REAL_FULL);
}

unsigned int mcdt_lark_is_dac_empty_r1(unsigned int channel)
{
	return mcdt_is_chan_fifo_sts(channel, MCDT_DAC_FIFO_REAL_EMPTY);
}

unsigned int mcdt_da_depth_get(unsigned int id)
{
	void __iomem *reg = REG_LARK_MCDT_RF_MCDT_DAC7_CFG1 + ((MCDT_CHAN7 - id) << 4) + membase;
	unsigned int value = (mcdt_reg_read(reg) >> 16) & 0xf;
	unsigned int depth = 0;

	switch (value) {
	case MCDT_FIFO_5:
		depth = 32;
		break;
	case MCDT_FIFO_6:
		depth = 64;
		break;
	case MCDT_FIFO_7:
		depth = 128;
		break;
	case MCDT_FIFO_8:
		depth = 256;
		break;
	case MCDT_FIFO_9:
		depth = 512;
		break;
	case MCDT_FIFO_10:
		depth = 1024;
		break;
	case MCDT_FIFO_11:
		depth = 2048;
		break;
	default:
		break;
	}
	return depth;
}

unsigned int mcdt_ad_depth_get(unsigned int id)
{
	void __iomem *reg = REG_LARK_MCDT_RF_MCDT_ADC7_CFG1 + ((MCDT_CHAN7 - id) << 4) + membase;
	unsigned int value = (mcdt_reg_read(reg) >> 16) & 0xf;
	unsigned int depth = 0;

	switch (value) {
	case MCDT_FIFO_5:
		depth = 32;
		break;
	case MCDT_FIFO_6:
		depth = 64;
		break;
	case MCDT_FIFO_7:
		depth = 128;
		break;
	case MCDT_FIFO_8:
		depth = 256;
		break;
	case MCDT_FIFO_9:
		depth = 512;
		break;
	case MCDT_FIFO_10:
		depth = 1024;
		break;
	case MCDT_FIFO_11:
		depth = 2048;
		break;
	default:
		break;
	}
	return depth;
}

unsigned int mcdt_lark_dac_buffer_size_avail_r1(unsigned int channel)
{
	void __iomem *reg = REG_LARK_MCDT_RF_MCDT_DAC7_RO0 +
				((MCDT_CHAN7 - channel) << 4) + membase;
	unsigned int r_addr = mcdt_reg_read(reg) & 0xFFF;
	unsigned int w_addr = (mcdt_reg_read(reg) >> 16) & 0xFFF;
	unsigned int depth = mcdt_da_depth_get(channel);

	if (w_addr > r_addr)
		return 4 * (depth - w_addr + r_addr);
	else
		return 4 * depth; // ...
}

unsigned int mcdt_lark_adc_data_size_avail_r1(unsigned int channel)
{
	void __iomem *reg = REG_LARK_MCDT_RF_MCDT_ADC7_RO0 +
				((MCDT_CHAN7 - channel) << 4) + membase;
	unsigned int r_addr = mcdt_reg_read(reg) & 0xFFF;
	unsigned int w_addr = (mcdt_reg_read(reg) >> 16) & 0xFFF;
	unsigned int depth = mcdt_ad_depth_get(channel);

	return (w_addr > r_addr ? (4 * depth) :
		(4 * (depth - r_addr + w_addr)));
}

int mcdt_lark_dac_int_enable_r1(unsigned int channel,
			void (*callback)(void*, unsigned int),
			void *data, unsigned int emptymark)
{
	unsigned int depth = mcdt_da_depth_get(channel);

	if (g_dac_channel[channel].int_enabled == 1 ||
	    g_dac_channel[channel].dma_enabled == 1)
		return -1;

	mcdt_lark_da_fifo_clr_r1(channel);
	mcdt_da_set_watermark(channel, depth - 2, emptymark); // why dac full wtmk set (depth - 2) ?

	if (callback != NULL) {
		gdac_irq_desc[channel].irq_handler = callback;
		gdac_irq_desc[channel].data = data;
		mcdt_dac_int_init(channel);
	}
	g_dac_channel[channel].int_enabled = 1;

	return 0;
}

int mcdt_lark_adc_int_enable_r1(unsigned int channel,
			void (*callback)(void*, unsigned int),
			void *data, unsigned int fullmark)
{
	unsigned int depth = mcdt_ad_depth_get(channel);

	if (g_adc_channel[channel].int_enabled == 1 ||
	    g_adc_channel[channel].dma_enabled == 1)
		return -1;

	mcdt_lark_ad_fifo_clr_r1(channel);
	mcdt_ad_set_watermark(channel, fullmark, depth - 2); // why adc empty wtmk set (depth -2) ?

	if (callback != NULL) {
		gadc_irq_desc[channel].irq_handler = callback;
		gadc_irq_desc[channel].data = data;
		mcdt_adc_int_init(channel);
	}

	g_adc_channel[channel].int_enabled = 1;

	return 0;
}

static int mcdt_dma_channel_get(unsigned int channel)
{
	int dma_channel;

	switch (channel) {
	case MCDT_CHAN4:
		dma_channel = MCDT_AP_DMA_CH0;
		break;
	case MCDT_CHAN5:
		dma_channel = MCDT_AP_DMA_CH1;
		break;
	default:
		dma_channel = -EINVAL;
		pr_err("adc no dma id for :%d", channel);
		break;
	}
	return dma_channel;
}

/* return: uid, error if < 0 */
int mcdt_lark_dac_dma_enable_r1(unsigned int channel, unsigned int emptymark)
{
	int uid = -1;
	int dma_channel;
	int depth = mcdt_da_depth_get(channel);

	if (g_dac_channel[channel].int_enabled == 1 ||
	    g_dac_channel[channel].dma_enabled == 1)
		return -1;

	dma_channel = mcdt_dma_channel_get(channel);
	if (dma_channel < 0 ||
		dma_channel >= MCDT_DMA_AP_DAC_CHANNEL) {
		pr_err("dma_channel error:%d", dma_channel);
		return -EINVAL;
	}
	mutex_lock(&mcdt_mutex);
	if (mcdt_dac_dma_channel[dma_channel]) {
		pr_err("dma_channel is already used:%d", dma_channel);
		mutex_unlock(&mcdt_mutex);
		return -EBUSY;
	}
	mcdt_dac_dma_channel[dma_channel] = 1;
	mutex_unlock(&mcdt_mutex);

	mcdt_lark_da_fifo_clr_r1(channel);
	mcdt_da_set_watermark(channel, depth - 2 /* anything */, emptymark);
	uid = mcdt_send_data_use_dma(channel, dma_channel);
	if (uid > 0) {
		pr_info("%s %d mcdt_dma_ap_channel=%d\n",
			__func__, __LINE__, dma_channel);
		g_dac_channel[channel].dma_enabled = 1;
		g_dac_channel[channel].dma_channel = dma_channel;
	}

	return uid;
}
EXPORT_SYMBOL(mcdt_lark_dac_dma_enable_r1);

/*
 *return: uid, error if < 0
 */
int mcdt_lark_adc_dma_enable_r1(unsigned int channel, unsigned int fullmark)
{
	int uid = -1;
	int dma_channel;
	int depth = mcdt_ad_depth_get(channel);

	if (g_adc_channel[channel].int_enabled == 1 ||
	    g_adc_channel[channel].dma_enabled == 1)
		return -1;
	dma_channel = mcdt_dma_channel_get(channel);
	if (dma_channel < 0 ||
		dma_channel >= MCDT_DMA_AP_ADC_CHANNEL) {
		pr_err("adc dma_channel error:%d", dma_channel);
		return -EINVAL;
	}
	mutex_lock(&mcdt_mutex);
	if (mcdt_adc_dma_channel[dma_channel]) {
		pr_err("adc dma_channel is already used:%d", dma_channel);
		mutex_unlock(&mcdt_mutex);
		return -EBUSY;
	}
	mcdt_adc_dma_channel[dma_channel] = 1;
	mutex_unlock(&mcdt_mutex);

	mcdt_lark_ad_fifo_clr_r1(channel);
	mcdt_ad_set_watermark(channel, fullmark, depth - 2);
	uid = mcdt_rev_data_use_dma(channel, dma_channel);
	if (uid > 0) {
		pr_info("%s %d mcdt_dma_ap_channel=%d\n",
			__func__, __LINE__, dma_channel);
		g_adc_channel[channel].dma_enabled = 1;
		g_adc_channel[channel].dma_channel = dma_channel;
	}

	return uid;
}
EXPORT_SYMBOL(mcdt_lark_adc_dma_enable_r1);

void mcdt_lark_dac_dma_disable_r1(unsigned int channel)
{
	if (!g_dac_channel[channel].dma_enabled)
		return;

	mcdt_da_dma_enable(channel, 0);
	mcdt_lark_da_fifo_clr_r1(channel);
	mutex_lock(&mcdt_mutex);
	mcdt_dac_dma_channel[g_dac_channel[channel].dma_channel] = 0;
	mutex_unlock(&mcdt_mutex);
	g_dac_channel[channel].dma_enabled = 0;
	g_dac_channel[channel].dma_channel = 0;
}
EXPORT_SYMBOL(mcdt_lark_dac_dma_disable_r1);

void mcdt_lark_adc_dma_disable_r1(unsigned int channel)
{
	if (!g_adc_channel[channel].dma_enabled)
		return;

	mcdt_ad_dma_enable(channel, 0);
	mcdt_lark_ad_fifo_clr_r1(channel);
	mutex_lock(&mcdt_mutex);
	mcdt_adc_dma_channel[g_adc_channel[channel].dma_channel] = 0;
	mutex_unlock(&mcdt_mutex);
	g_adc_channel[channel].dma_enabled = 0;
	g_adc_channel[channel].dma_channel = 0;
}
EXPORT_SYMBOL(mcdt_lark_adc_dma_disable_r1);

int mcdt_lark_dac_disable_r1(unsigned int channel)
{
	if (g_dac_channel[channel].int_enabled) {
		if (gdac_irq_desc[channel].irq_handler) {
			mcdt_da_int_en(channel, 0);
			mcdt_clr_da_int(channel);
			gdac_irq_desc[channel].irq_handler = NULL;
			gdac_irq_desc[channel].data = NULL;
			if (g_adc_channel[channel].int_enabled == 0)
				mcdt_int_to_ap_enable(channel, 0);
		}
		g_dac_channel[channel].int_enabled = 0;
	}

	if (g_dac_channel[channel].dma_enabled) {
		mcdt_da_dma_enable(channel, 0);
		mutex_lock(&mcdt_mutex);
		mcdt_dac_dma_channel[g_dac_channel[channel].dma_channel] = 0;
		mutex_unlock(&mcdt_mutex);
		g_dac_channel[channel].dma_enabled = 0;
	}
	mcdt_lark_da_fifo_clr_r1(channel);

	return 0;
}

int mcdt_lark_adc_disable_r1(unsigned int channel)
{
	if (g_adc_channel[channel].int_enabled) {
		if (gadc_irq_desc[channel].irq_handler) {
			mcdt_ad_int_en(channel, 0);
			mcdt_clr_ad_int(channel);
			gadc_irq_desc[channel].irq_handler = NULL;
			gadc_irq_desc[channel].data = NULL;
			if (g_dac_channel[channel].int_enabled == 0)
				mcdt_int_to_ap_enable(channel, 0);
		}
		g_adc_channel[channel].int_enabled = 0;
	}

	if (g_adc_channel[channel].dma_enabled) {
		mcdt_ad_dma_enable(channel, 0);
		mutex_lock(&mcdt_mutex);
		mcdt_adc_dma_channel[g_adc_channel[channel].dma_channel] = 0;
		mutex_unlock(&mcdt_mutex);
		g_adc_channel[channel].dma_enabled = 0;
	}
	mcdt_lark_da_fifo_clr_r1(channel);

	return 0;
}

static int mcdt_probe(struct platform_device *pdev)
{
	int ret = -1;
	struct resource *res;
	struct device_node *node = pdev->dev.of_node;
	u32 val = 0;

	if (!node) {
		pr_err("ERR: %s, node is NULL!\n", __func__);
		return -ENODEV;
	}

	res = platform_get_resource(pdev, IORESOURCE_MEM, 0);
	if (!res) {
		pr_err("mcdt reg parse error!\n");
		return -EINVAL;
	}

	ret = of_property_read_u32(node, "sprd,ap-addr-offset", &val);
	if (ret) {
		pr_err("ERR: %s :no property of 'reg'\n", __func__);
		return -EINVAL;
	}

	agcp_ahb_gpr = syscon_regmap_lookup_by_phandle(node,
						       "sprd,syscon-agcp-ahb");
	if (IS_ERR(agcp_ahb_gpr)) {
		pr_warn("ERR: [%s] Get the agcp ahb syscon failed!\n",
			__func__);
		agcp_ahb_gpr = NULL;
	}

	memphys = res->start;
	mem_dma_phys = memphys - val; // when config dma, adc/dac base address, this is error now
	mcdt_reg_size = (unsigned int)(res->end - res->start) + 1;

	membase = devm_ioremap_resource(&pdev->dev, res);
	pr_info("%s, membase = %p, memphys = 0x%lx\n", __func__, membase, memphys);
	if (IS_ERR_VALUE(membase)) {
		pr_err("ERR:mcdt reg address ioremap_nocache error!\n");
		return -ENOMEM;
	}

	pr_info("%s ok\n", __func__);
	mutex_init(&mcdt_mutex);
	return 0;
}

static const struct of_device_id mcdt_of_match[] = {
	{.compatible = "unisoc,mcdt-lark-r1p0", },
	{ }
};

struct platform_driver mcdt_lark_r1p0_driver = {
	.driver = {
		.name = "mcdt_sprd",
		.owner = THIS_MODULE,
		.of_match_table = mcdt_of_match,
	},
	.probe = mcdt_probe,
};

MODULE_DESCRIPTION("mcdt lark driver v1");
MODULE_LICENSE("GPL");
