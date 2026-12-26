/* SPDX-License-Identifier: GPL-2.0-only*/
/*
 *
 * SPDX-FileCopyrightText: 2018 Unisoc (Shanghai) Technologies Co., Ltd
 *
 */

#ifndef __SPRD_HFIFO_AP_DRV_H
#define __SPRD_HFIFO_AP_DRV_H

#define HFIFO_AP_TX_FULL_WATERMARK (224)
#define HFIFO_AP_TX_EMPTY_WATERMARK (80)
#define HFIFO_AP_RX_FULL_WATERMARK (40)
#define HFIFO_AP_RX_EMPTY_WATERMARK (32)

#define HFIFO_AP_RX0_DMA_REQ (33)
#define HFIFO_AP_RX1_DMA_REQ (34)
#define HFIFO_AP_RX2_DMA_REQ (35)
#define HFIFO_AP_RX3_DMA_REQ (36)

#define HFIFO_AP_TX0_DMA_REQ (37)
#define HFIFO_AP_TX1_DMA_REQ (38)
#define HFIFO_AP_TX2_DMA_REQ (39)
#define HFIFO_AP_TX3_DMA_REQ (40)

#define HFIFO_AP01_PLY_FRAGMENT (80)
#define HFIFO_AR01_CAP_FRAGMENT (40)
#define HFIFO_AP23_PLY_FRAGMENT (80)
#define HFIFO_AR23_CAP_FRAGMENT (40)

#define HFIFO_TX_CHANNEL_COUNT 4
#define HFIFO_RX_CHANNEL_COUNT 4

void hfifo_ap_add_ref(void);
void hfifo_ap_dec_ref(void);
u32 hfifo_ap_get_ref(void);

enum hfifo_ap_id_t {
	HFIFO_AP01 = 0,
	HFIFO_AR01,
	HFIFO_AP23,
	HFIFO_AR23,
};

enum vbc_rx_chan_t {
	VBC_RX_CH0 = 0,
	VBC_RX_CH1,
	VBC_RX_CH2,
	VBC_RX_CH3,
};

enum vbc_tx_chan_t {
	VBC_TX_CH0 = 0,
	VBC_TX_CH1,
	VBC_TX_CH2,
	VBC_TX_CH3,
};

enum vbc_tx_chan_sr {
	VBC_48K = 0,
	VBC_96K,
	VBC_192K,
	VBC_TREAT_48K,
};

enum vbc_data_format {
	VBC_L16_H16 = 0,
	VBC_DAT_L16,
	VBC_DAT_H16,
	VBC_DAT_L24,
	VBC_DAT_H24,
	VBC_DAT_32,
	VBC_DAT_32_CH2,
};

u32 get_hfifo_ap_phy_base(void);
void *get_hfifo_ap_virt_base(void);
u32 get_hfifo_ap_mem_phy_base(void);
void *get_hfifo_ap_mem_virt_base(void);

u32 get_rx_phy_base(enum vbc_rx_chan_t channel);
u32 get_rx_mem_size(enum vbc_rx_chan_t channel);
void hfifo_ap_set_rx_data_format(enum vbc_rx_chan_t channel, enum vbc_data_format data_format);
void hfifo_ap_set_rx_fifo_depth(enum vbc_rx_chan_t channel, unsigned int mem_depth);
void hfifo_ap_set_rx_start_address(enum vbc_rx_chan_t channel, unsigned int start_address);
void hfifo_ap_set_rx_fifo_af_lvl(enum vbc_rx_chan_t channel, unsigned int af_lvl);
void hfifo_ap_set_rx_fifo_ae_lvl(enum vbc_rx_chan_t channel, unsigned int ae_lvl);
void hfifo_ap_set_rx_soft_reset(enum vbc_rx_chan_t channel, unsigned int enable);
void hfifo_ap_set_rx_channel_enable(enum vbc_rx_chan_t channel, unsigned int enable);
void hfifo_ap_set_rx_dma_enable(enum vbc_rx_chan_t channel, unsigned int enable);
int hfifo_ap_get_rx_dma_req(enum vbc_rx_chan_t channel);

u32 get_tx_phy_base(enum vbc_tx_chan_t channel);
u32 get_tx_mem_size(enum vbc_tx_chan_t channel);
void hfifo_ap_set_tx_sample_rate(enum vbc_tx_chan_t channel, enum vbc_tx_chan_sr sample_rate);
void hfifo_ap_set_tx_data_format(enum vbc_tx_chan_t channel, enum vbc_data_format data_format);
void hfifo_ap_set_tx_fifo_depth(enum vbc_tx_chan_t channel, unsigned int mem_depth);
void hfifo_ap_set_tx_start_address(enum vbc_tx_chan_t channel, unsigned int start_address);
void hfifo_ap_set_tx_fifo_af_lvl(enum vbc_tx_chan_t channel, unsigned int af_lvl);
void hfifo_ap_set_tx_fifo_ae_lvl(enum vbc_tx_chan_t channel, unsigned int ae_lvl);
void hfifo_ap_set_tx_soft_reset(enum vbc_tx_chan_t channel, unsigned int enable);
void hfifo_ap_set_tx_channel_enable(enum vbc_tx_chan_t channel, unsigned int enable);
void hfifo_ap_set_enable(unsigned int enable);
void hfifo_ap_set_soft_reset(unsigned int enable);
void hfifo_ap_set_tx_dma_enable(enum vbc_tx_chan_t channel, unsigned int enable);
int hfifo_ap_get_tx_dma_req(enum vbc_tx_chan_t channel);
void hfifo_ap_trigger_on(enum hfifo_ap_id_t id);
void hfifo_ap_trigger_off(enum hfifo_ap_id_t id);
void hfifo_ap_ref_clear(void);
void hfifo_ap_tx_write_data(enum hfifo_ap_id_t id);
void hfifo_ap_transfer_clear_ref(enum hfifo_ap_id_t id);
void hfifo_ap_transfer_clear_total_ref(void);

#endif
