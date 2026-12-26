/* SPDX-License-Identifier: GPL-2.0-only*/
/*
 * SPDX-FileCopyrightText: 2015 Spreadtrum Communications (Shanghai) Co., Ltd
 * SPDX-FileCopyrightText: 2016 Unisoc (Shanghai) Technologies Co., Ltd
 *
 */

#ifndef _MCDT_LARK_CTL_REG_R1P0_H
#define _MCDT_LARK_CTL_REG_R1P0_H
#include <linux/bitops.h>

enum {
	MCDT_FIFO_5 = 5,
	MCDT_FIFO_6,
	MCDT_FIFO_7,
	MCDT_FIFO_8,
	MCDT_FIFO_9,
	MCDT_FIFO_10,
	MCDT_FIFO_11
};

enum MCDT_FIFO_INT {
	MCDT_ADC_FIFO_AE_INT = 0,
	MCDT_ADC_FIFO_AF_INT,
	MCDT_ADC_FIFO_FULL_INT,
	MCDT_ADC_FIFO_EMPTY_INT,
	MCDT_ADC_FIFO_OVFL_INT,
	MCDT_ADC_FIFO_UNDER_OVFL_INT,

	MCDT_DAC_FIFO_AE_INT,
	MCDT_DAC_FIFO_AF_INT,
	MCDT_DAC_FIFO_FULL_INT,
	MCDT_DAC_FIFO_EMPTY_INT,
	MCDT_DAC_FIFO_OVFL_INT,
	MCDT_DAC_FIFO_UNDER_OVFL_INT
};

enum MCDT_FIFO_STS {
	MCDT_ADC_FIFO_REAL_FULL = 0,
	MCDT_ADC_FIFO_REAL_EMPTY,
	MCDT_ADC_FIFO_AF,
	MCDT_ADC_FIFO_AE,
	// MCDT_ADC_FIFO_WRITE_OVFL_CNT,
	// MCDT_ADC_FIFO_READ_UNDER_OVFL_CNT,

	MCDT_DAC_FIFO_REAL_FULL,
	MCDT_DAC_FIFO_REAL_EMPTY,
	MCDT_DAC_FIFO_AF,
	MCDT_DAC_FIFO_AE,
    // MCDT_DAC_FIFO_WRITE_OVFL_CNT,
    // MCDT_DAC_FIFO_READ_UNDER_OVFL_CNT,
};

enum MCDT_DAC_DMA_ACK {
	MCDT_CP_CH0_TX_WT = 0,
	MCDT_CP_CH1_TX_WT,
	MCDT_CP_CH2_TX_WT,
	MCDT_AP_CH0_TX_WT,
	MCDT_AP_CH1_TX_WT
};

enum MCDT_ADC_DMA_ACK {
	MCDT_CP_CH0_RX_RD = 0,
	MCDT_CP_CH1_RX_RD,
	MCDT_CP_CH2_RX_RD,
	MCDT_AP_CH0_RX_RD,
	MCDT_AP_CH1_RX_RD
};

/* mcdt dam request uid. note you may add one
 * when use it,depending on your dma interface
 */
#define MCDT_AP_DAC_CH0_WR_REQ 29
#define MCDT_AP_DAC_CH1_WR_REQ 30
#define MCDT_AP_ADC_CH0_RD_REQ 31
#define MCDT_AP_ADC_CH1_RD_REQ 32

// ap write/read memory addr
#define MEM_MCDT_AP_WRITE_FIFO_BASE     (0x56608000)
#define MEM_MCDT_AP_READ_FIFO_BASE      (0x56608000 + 0x2800)


/* mcdt config reg base address*/
#define REG_LARK_MCDT_RF_MCDT_GLB0            (0x0000)
#define REG_LARK_MCDT_RF_MCDT_GLB1            (0x0004)
#define REG_LARK_MCDT_RF_MCDT_GLB2            (0x0008)
#define REG_LARK_MCDT_RF_MCDT_GLB3            (0x000C)
#define REG_LARK_MCDT_RF_MCDT_DAC7_CFG0       (0x0010)
#define REG_LARK_MCDT_RF_MCDT_DAC7_CFG1       (0x0014)
#define REG_LARK_MCDT_RF_MCDT_DAC7_CFG2       (0x0018)
#define REG_LARK_MCDT_RF_MCDT_DAC7_CFG3       (0x001C)
#define REG_LARK_MCDT_RF_MCDT_DAC6_CFG0       (0x0020)
#define REG_LARK_MCDT_RF_MCDT_DAC6_CFG1       (0x0024)
#define REG_LARK_MCDT_RF_MCDT_DAC6_CFG2       (0x0028)
#define REG_LARK_MCDT_RF_MCDT_DAC6_CFG3       (0x002C)
#define REG_LARK_MCDT_RF_MCDT_DAC5_CFG0       (0x0030)
#define REG_LARK_MCDT_RF_MCDT_DAC5_CFG1       (0x0034)
#define REG_LARK_MCDT_RF_MCDT_DAC5_CFG2       (0x0038)
#define REG_LARK_MCDT_RF_MCDT_DAC5_CFG3       (0x003C)
#define REG_LARK_MCDT_RF_MCDT_DAC4_CFG0       (0x0040)
#define REG_LARK_MCDT_RF_MCDT_DAC4_CFG1       (0x0044)
#define REG_LARK_MCDT_RF_MCDT_DAC4_CFG2       (0x0048)
#define REG_LARK_MCDT_RF_MCDT_DAC4_CFG3       (0x004C)
#define REG_LARK_MCDT_RF_MCDT_DAC3_CFG0       (0x0050)
#define REG_LARK_MCDT_RF_MCDT_DAC3_CFG1       (0x0054)
#define REG_LARK_MCDT_RF_MCDT_DAC3_CFG2       (0x0058)
#define REG_LARK_MCDT_RF_MCDT_DAC3_CFG3       (0x005C)
#define REG_LARK_MCDT_RF_MCDT_DAC2_CFG0       (0x0060)
#define REG_LARK_MCDT_RF_MCDT_DAC2_CFG1       (0x0064)
#define REG_LARK_MCDT_RF_MCDT_DAC2_CFG2       (0x0068)
#define REG_LARK_MCDT_RF_MCDT_DAC2_CFG3       (0x006C)
#define REG_LARK_MCDT_RF_MCDT_DAC1_CFG0       (0x0070)
#define REG_LARK_MCDT_RF_MCDT_DAC1_CFG1       (0x0074)
#define REG_LARK_MCDT_RF_MCDT_DAC1_CFG2       (0x0078)
#define REG_LARK_MCDT_RF_MCDT_DAC1_CFG3       (0x007C)
#define REG_LARK_MCDT_RF_MCDT_DAC0_CFG0       (0x0080)
#define REG_LARK_MCDT_RF_MCDT_DAC0_CFG1       (0x0084)
#define REG_LARK_MCDT_RF_MCDT_DAC0_CFG2       (0x0088)
#define REG_LARK_MCDT_RF_MCDT_DAC0_CFG3       (0x008C)
#define REG_LARK_MCDT_RF_MCDT_ADC7_CFG0       (0x0090)
#define REG_LARK_MCDT_RF_MCDT_ADC7_CFG1       (0x0094)
#define REG_LARK_MCDT_RF_MCDT_ADC7_CFG2       (0x0098)
#define REG_LARK_MCDT_RF_MCDT_ADC7_CFG3       (0x009C)
#define REG_LARK_MCDT_RF_MCDT_ADC6_CFG0       (0x00A0)
#define REG_LARK_MCDT_RF_MCDT_ADC6_CFG1       (0x00A4)
#define REG_LARK_MCDT_RF_MCDT_ADC6_CFG2       (0x00A8)
#define REG_LARK_MCDT_RF_MCDT_ADC6_CFG3       (0x00AC)
#define REG_LARK_MCDT_RF_MCDT_ADC5_CFG0       (0x00B0)
#define REG_LARK_MCDT_RF_MCDT_ADC5_CFG1       (0x00B4)
#define REG_LARK_MCDT_RF_MCDT_ADC5_CFG2       (0x00B8)
#define REG_LARK_MCDT_RF_MCDT_ADC5_CFG3       (0x00BC)
#define REG_LARK_MCDT_RF_MCDT_ADC4_CFG0       (0x00C0)
#define REG_LARK_MCDT_RF_MCDT_ADC4_CFG1       (0x00C4)
#define REG_LARK_MCDT_RF_MCDT_ADC4_CFG2       (0x00C8)
#define REG_LARK_MCDT_RF_MCDT_ADC4_CFG3       (0x00CC)
#define REG_LARK_MCDT_RF_MCDT_ADC3_CFG0       (0x00D0)
#define REG_LARK_MCDT_RF_MCDT_ADC3_CFG1       (0x00D4)
#define REG_LARK_MCDT_RF_MCDT_ADC3_CFG2       (0x00D8)
#define REG_LARK_MCDT_RF_MCDT_ADC3_CFG3       (0x00DC)
#define REG_LARK_MCDT_RF_MCDT_ADC2_CFG0       (0x00E0)
#define REG_LARK_MCDT_RF_MCDT_ADC2_CFG1       (0x00E4)
#define REG_LARK_MCDT_RF_MCDT_ADC2_CFG2       (0x00E8)
#define REG_LARK_MCDT_RF_MCDT_ADC2_CFG3       (0x00EC)
#define REG_LARK_MCDT_RF_MCDT_ADC1_CFG0       (0x00F0)
#define REG_LARK_MCDT_RF_MCDT_ADC1_CFG1       (0x00F4)
#define REG_LARK_MCDT_RF_MCDT_ADC1_CFG2       (0x00F8)
#define REG_LARK_MCDT_RF_MCDT_ADC1_CFG3       (0x00FC)
#define REG_LARK_MCDT_RF_MCDT_ADC0_CFG0       (0x0100)
#define REG_LARK_MCDT_RF_MCDT_ADC0_CFG1       (0x0104)
#define REG_LARK_MCDT_RF_MCDT_ADC0_CFG2       (0x0108)
#define REG_LARK_MCDT_RF_MCDT_ADC0_CFG3       (0x010C)
#define REG_LARK_MCDT_RF_MCDT_DAC_AE_CFG0     (0x0110)
#define REG_LARK_MCDT_RF_MCDT_ADC_AF_CFG0     (0x0114)
#define REG_LARK_MCDT_RF_MCDT_DAC_DMA_CFG0    (0x0118)
#define REG_LARK_MCDT_RF_MCDT_DAC_DMA_CFG1    (0x011C)
#define REG_LARK_MCDT_RF_MCDT_ADC_DMA_CFG0    (0x0120)
#define REG_LARK_MCDT_RF_MCDT_ADC_DMA_CFG1    (0x0124)
#define REG_LARK_MCDT_RF_MCDT_DMA_RESERVED0   (0x0128)
#define REG_LARK_MCDT_RF_MCDT_DMA_RESERVED1   (0x012C)
#define REG_LARK_MCDT_RF_MCDT_ERR_MASK_MODE   (0x0130)
#define REG_LARK_MCDT_RF_MCDT_MTX_PRI_SEL     (0x0134)
#define REG_LARK_MCDT_RF_MCDT_MTX_RESERVED0   (0x0138)
#define REG_LARK_MCDT_RF_MCDT_MTX_RESERVED1   (0x013C)
#define REG_LARK_MCDT_RF_MCDT_SRC0_CFG0       (0x0140)
#define REG_LARK_MCDT_RF_MCDT_SRC0_CFG1       (0x0144)
#define REG_LARK_MCDT_RF_MCDT_SRC0_CFG2       (0x0148)
#define REG_LARK_MCDT_RF_MCDT_SRC0_RESERVED0  (0x014C)
#define REG_LARK_MCDT_RF_MCDT_SRC1_CFG0       (0x0150)
#define REG_LARK_MCDT_RF_MCDT_SRC1_CFG1       (0x0154)
#define REG_LARK_MCDT_RF_MCDT_SRC1_CFG2       (0x0158)
#define REG_LARK_MCDT_RF_MCDT_SRC1_RESERVED0  (0x015C)
#define REG_LARK_MCDT_RF_MCDT_CKG_CFG0        (0x0160)
#define REG_LARK_MCDT_RF_MCDT_CKG_RESERVED0   (0x0164)
#define REG_LARK_MCDT_RF_MCDT_CKG_RESERVED1   (0x0168)
#define REG_LARK_MCDT_RF_MCDT_CKG_RESERVED2   (0x016C)
#define REG_LARK_MCDT_RF_MCDT_DAC7_RO0        (0x0170)
#define REG_LARK_MCDT_RF_MCDT_DAC7_RO1        (0x0174)
#define REG_LARK_MCDT_RF_MCDT_DAC7_RO2        (0x0178)
#define REG_LARK_MCDT_RF_MCDT_DAC7_RESERVED0  (0x017C)
#define REG_LARK_MCDT_RF_MCDT_DAC6_RO0        (0x0180)
#define REG_LARK_MCDT_RF_MCDT_DAC6_RO1        (0x0184)
#define REG_LARK_MCDT_RF_MCDT_DAC6_RO2        (0x0188)
#define REG_LARK_MCDT_RF_MCDT_DAC6_RESERVED0  (0x018C)
#define REG_LARK_MCDT_RF_MCDT_DAC5_RO0        (0x0190)
#define REG_LARK_MCDT_RF_MCDT_DAC5_RO1        (0x0194)
#define REG_LARK_MCDT_RF_MCDT_DAC5_RO2        (0x0198)
#define REG_LARK_MCDT_RF_MCDT_DAC5_RESERVED0  (0x019C)
#define REG_LARK_MCDT_RF_MCDT_DAC4_RO0        (0x01A0)
#define REG_LARK_MCDT_RF_MCDT_DAC4_RO1        (0x01A4)
#define REG_LARK_MCDT_RF_MCDT_DAC4_RO2        (0x01A8)
#define REG_LARK_MCDT_RF_MCDT_DAC4_RESERVED0  (0x01AC)
#define REG_LARK_MCDT_RF_MCDT_DAC3_RO0        (0x01B0)
#define REG_LARK_MCDT_RF_MCDT_DAC3_RO1        (0x01B4)
#define REG_LARK_MCDT_RF_MCDT_DAC3_RO2        (0x01B8)
#define REG_LARK_MCDT_RF_MCDT_DAC3_RESERVED0  (0x01BC)
#define REG_LARK_MCDT_RF_MCDT_DAC2_RO0        (0x01C0)
#define REG_LARK_MCDT_RF_MCDT_DAC2_RO1        (0x01C4)
#define REG_LARK_MCDT_RF_MCDT_DAC2_RO2        (0x01C8)
#define REG_LARK_MCDT_RF_MCDT_DAC2_RESERVED0  (0x01CC)
#define REG_LARK_MCDT_RF_MCDT_DAC1_RO0        (0x01D0)
#define REG_LARK_MCDT_RF_MCDT_DAC1_RO1        (0x01D4)
#define REG_LARK_MCDT_RF_MCDT_DAC1_RO2        (0x01D8)
#define REG_LARK_MCDT_RF_MCDT_DAC1_RESERVED0  (0x01DC)
#define REG_LARK_MCDT_RF_MCDT_DAC0_RO0        (0x01E0)
#define REG_LARK_MCDT_RF_MCDT_DAC0_RO1        (0x01E4)
#define REG_LARK_MCDT_RF_MCDT_DAC0_RO2        (0x01E8)
#define REG_LARK_MCDT_RF_MCDT_DAC0_RESERVED0  (0x01EC)
#define REG_LARK_MCDT_RF_MCDT_ADC7_RO0        (0x01F0)
#define REG_LARK_MCDT_RF_MCDT_ADC7_RO1        (0x01F4)
#define REG_LARK_MCDT_RF_MCDT_ADC7_RO2        (0x01F8)
#define REG_LARK_MCDT_RF_MCDT_ADC7_RESERVED0  (0x01FC)
#define REG_LARK_MCDT_RF_MCDT_ADC6_RO0        (0x0200)
#define REG_LARK_MCDT_RF_MCDT_ADC6_RO1        (0x0204)
#define REG_LARK_MCDT_RF_MCDT_ADC6_RO2        (0x0208)
#define REG_LARK_MCDT_RF_MCDT_ADC6_RESERVED0  (0x020C)
#define REG_LARK_MCDT_RF_MCDT_ADC5_RO0        (0x0210)
#define REG_LARK_MCDT_RF_MCDT_ADC5_RO1        (0x0214)
#define REG_LARK_MCDT_RF_MCDT_ADC5_RO2        (0x0218)
#define REG_LARK_MCDT_RF_MCDT_ADC5_RESERVED0  (0x021C)
#define REG_LARK_MCDT_RF_MCDT_ADC4_RO0        (0x0220)
#define REG_LARK_MCDT_RF_MCDT_ADC4_RO1        (0x0224)
#define REG_LARK_MCDT_RF_MCDT_ADC4_RO2        (0x0228)
#define REG_LARK_MCDT_RF_MCDT_ADC4_RESERVED0  (0x022C)
#define REG_LARK_MCDT_RF_MCDT_ADC3_RO0        (0x0230)
#define REG_LARK_MCDT_RF_MCDT_ADC3_RO1        (0x0234)
#define REG_LARK_MCDT_RF_MCDT_ADC3_RO2        (0x0238)
#define REG_LARK_MCDT_RF_MCDT_ADC3_RESERVED0  (0x023C)
#define REG_LARK_MCDT_RF_MCDT_ADC2_RO0        (0x0240)
#define REG_LARK_MCDT_RF_MCDT_ADC2_RO1        (0x0244)
#define REG_LARK_MCDT_RF_MCDT_ADC2_RO2        (0x0248)
#define REG_LARK_MCDT_RF_MCDT_ADC2_RESERVED0  (0x024C)
#define REG_LARK_MCDT_RF_MCDT_ADC1_RO0        (0x0250)
#define REG_LARK_MCDT_RF_MCDT_ADC1_RO1        (0x0254)
#define REG_LARK_MCDT_RF_MCDT_ADC1_RO2        (0x0258)
#define REG_LARK_MCDT_RF_MCDT_ADC1_RESERVED0  (0x025C)
#define REG_LARK_MCDT_RF_MCDT_ADC0_RO0        (0x0260)
#define REG_LARK_MCDT_RF_MCDT_ADC0_RO1        (0x0264)
#define REG_LARK_MCDT_RF_MCDT_ADC0_RO2        (0x0268)
#define REG_LARK_MCDT_RF_MCDT_SRC_STS         (0x026C)


/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_GLB0
 * Register Offset	: 0x0000
 * Description		:
 */

#define BIT_LARK_MCDT_RF_INT_AUTO_CLR                                      BIT(4)
#define BIT_LARK_MCDT_RF_CFG_RAM_FIFO_MODE_EN                              BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_GLB1
 * Register Offset	: 0x0004
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_MCDT_SOFT_RST                                 BIT(8)
#define BIT_LARK_MCDT_RF_CFG_MCDT_RSV_EN                                   BIT(4)
#define BIT_LARK_MCDT_RF_CFG_MCDT_EN                                       BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_GLB2
 * Register Offset	: 0x0008
 * Description		:
 */

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_GLB3
 * Register Offset	: 0x000C
 * Description		:
 */

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC7_CFG0
 * Register Offset	: 0x0010
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_DAC7_FIFO_UNDERFLOW_INT_CLR                   BIT(28)
#define BIT_LARK_MCDT_RF_CFG_DAC7_FIFO_OVERFLOW_INT_CLR                    BIT(24)
#define BIT_LARK_MCDT_RF_CFG_DAC7_FIFO_FULL_INT_CLR                        BIT(20)
#define BIT_LARK_MCDT_RF_CFG_DAC7_FIFO_EMPTY_INT_CLR                       BIT(16)
#define BIT_LARK_MCDT_RF_CFG_DAC7_FIFO_AF_INT_CLR                          BIT(12)
#define BIT_LARK_MCDT_RF_CFG_DAC7_FIFO_AE_INT_CLR                          BIT(8)
#define BIT_LARK_MCDT_RF_DAC7_OVFL_CNT_CLR                                 BIT(4)
#define BIT_LARK_MCDT_RF_DAC7_END_OVFL_CNT_CLR                             BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC7_CFG1
 * Register Offset	: 0x0014
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_DAC7_FIFO_CLR                                 BIT(24)
#define BIT_LARK_MCDT_RF_CFG_RF1_DAC7_AF_INT_EN                            BIT(20)
#define BIT_LARK_MCDT_RF_CFG_DAC7_FIFO_DEPTH(x)                            (((x) & 0xF) << 16)
#define BIT_LARK_MCDT_RF_CFG_DAC7_FIFO_SA(x)                               (((x) & 0x7FFF))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC7_CFG2
 * Register Offset	: 0x0018
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_DAC7_FIFO_AF_LVL(x)                           (((x) & 0x7FF) << 16)
#define BIT_LARK_MCDT_RF_CFG_DAC7_FIFO_AE_LVL(x)                           (((x) & 0x7FF))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC7_CFG3
 * Register Offset	: 0x001C
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_RF0_MCDT_DAC_DMA_CH7_ACK_SEL(x)               (((x) & 0x7) << 16)
#define BIT_LARK_MCDT_RF_CFG_RF1_DAC7_DMA_EN                               BIT(13)
#define BIT_LARK_MCDT_RF_CFG_RF0_DAC7_DMA_EN                               BIT(12)
#define BIT_LARK_MCDT_RF_CFG_DAC7_FIFO_UNDERFLOW_INT_EN                    BIT(11)
#define BIT_LARK_MCDT_RF_CFG_DAC7_FIFO_OVERFLOW_INT_EN                     BIT(10)
#define BIT_LARK_MCDT_RF_CFG_DAC7_FIFO_FULL_INT_EN                         BIT(9)
#define BIT_LARK_MCDT_RF_CFG_DAC7_FIFO_EMPTY_INT_EN                        BIT(8)
#define BIT_LARK_MCDT_RF_CFG_DAC7_CHANNEL_EN                               BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC6_CFG0
 * Register Offset	: 0x0020
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_DAC6_FIFO_UNDERFLOW_INT_CLR                   BIT(28)
#define BIT_LARK_MCDT_RF_CFG_DAC6_FIFO_OVERFLOW_INT_CLR                    BIT(24)
#define BIT_LARK_MCDT_RF_CFG_DAC6_FIFO_FULL_INT_CLR                        BIT(20)
#define BIT_LARK_MCDT_RF_CFG_DAC6_FIFO_EMPTY_INT_CLR                       BIT(16)
#define BIT_LARK_MCDT_RF_CFG_DAC6_FIFO_AF_INT_CLR                          BIT(12)
#define BIT_LARK_MCDT_RF_CFG_DAC6_FIFO_AE_INT_CLR                          BIT(8)
#define BIT_LARK_MCDT_RF_DAC6_OVFL_CNT_CLR                                 BIT(4)
#define BIT_LARK_MCDT_RF_DAC6_END_OVFL_CNT_CLR                             BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC6_CFG1
 * Register Offset	: 0x0024
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_DAC6_FIFO_CLR                                 BIT(24)
#define BIT_LARK_MCDT_RF_CFG_RF1_DAC6_AF_INT_EN                            BIT(20)
#define BIT_LARK_MCDT_RF_CFG_DAC6_FIFO_DEPTH(x)                            (((x) & 0xF) << 16)
#define BIT_LARK_MCDT_RF_CFG_DAC6_FIFO_SA(x)                               (((x) & 0x7FFF))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC6_CFG2
 * Register Offset	: 0x0028
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_DAC6_FIFO_AF_LVL(x)                           (((x) & 0x7FF) << 16)
#define BIT_LARK_MCDT_RF_CFG_DAC6_FIFO_AE_LVL(x)                           (((x) & 0x7FF))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC6_CFG3
 * Register Offset	: 0x002C
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_RF0_MCDT_DAC_DMA_CH6_ACK_SEL(x)               (((x) & 0x7) << 16)
#define BIT_LARK_MCDT_RF_CFG_RF1_DAC6_DMA_EN                               BIT(13)
#define BIT_LARK_MCDT_RF_CFG_RF0_DAC6_DMA_EN                               BIT(12)
#define BIT_LARK_MCDT_RF_CFG_DAC6_FIFO_UNDERFLOW_INT_EN                    BIT(11)
#define BIT_LARK_MCDT_RF_CFG_DAC6_FIFO_OVERFLOW_INT_EN                     BIT(10)
#define BIT_LARK_MCDT_RF_CFG_DAC6_FIFO_FULL_INT_EN                         BIT(9)
#define BIT_LARK_MCDT_RF_CFG_DAC6_FIFO_EMPTY_INT_EN                        BIT(8)
#define BIT_LARK_MCDT_RF_CFG_DAC6_CHANNEL_EN                               BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC5_CFG0
 * Register Offset	: 0x0030
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_DAC5_FIFO_UNDERFLOW_INT_CLR                   BIT(28)
#define BIT_LARK_MCDT_RF_CFG_DAC5_FIFO_OVERFLOW_INT_CLR                    BIT(24)
#define BIT_LARK_MCDT_RF_CFG_DAC5_FIFO_FULL_INT_CLR                        BIT(20)
#define BIT_LARK_MCDT_RF_CFG_DAC5_FIFO_EMPTY_INT_CLR                       BIT(16)
#define BIT_LARK_MCDT_RF_CFG_DAC5_FIFO_AF_INT_CLR                          BIT(12)
#define BIT_LARK_MCDT_RF_CFG_DAC5_FIFO_AE_INT_CLR                          BIT(8)
#define BIT_LARK_MCDT_RF_DAC5_OVFL_CNT_CLR                                 BIT(4)
#define BIT_LARK_MCDT_RF_DAC5_END_OVFL_CNT_CLR                             BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC5_CFG1
 * Register Offset	: 0x0034
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_DAC5_FIFO_CLR                                 BIT(24)
#define BIT_LARK_MCDT_RF_CFG_RF1_DAC5_AF_INT_EN                            BIT(20)
#define BIT_LARK_MCDT_RF_CFG_DAC5_FIFO_DEPTH(x)                            (((x) & 0xF) << 16)
#define BIT_LARK_MCDT_RF_CFG_DAC5_FIFO_SA(x)                               (((x) & 0x7FFF))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC5_CFG2
 * Register Offset	: 0x0038
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_DAC5_FIFO_AF_LVL(x)                           (((x) & 0x7FF) << 16)
#define BIT_LARK_MCDT_RF_CFG_DAC5_FIFO_AE_LVL(x)                           (((x) & 0x7FF))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC5_CFG3
 * Register Offset	: 0x003C
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_RF0_MCDT_DAC_DMA_CH5_ACK_SEL(x)               (((x) & 0x7) << 16)
#define BIT_LARK_MCDT_RF_CFG_RF1_DAC5_DMA_EN                               BIT(13)
#define BIT_LARK_MCDT_RF_CFG_RF0_DAC5_DMA_EN                               BIT(12)
#define BIT_LARK_MCDT_RF_CFG_DAC5_FIFO_UNDERFLOW_INT_EN                    BIT(11)
#define BIT_LARK_MCDT_RF_CFG_DAC5_FIFO_OVERFLOW_INT_EN                     BIT(10)
#define BIT_LARK_MCDT_RF_CFG_DAC5_FIFO_FULL_INT_EN                         BIT(9)
#define BIT_LARK_MCDT_RF_CFG_DAC5_FIFO_EMPTY_INT_EN                        BIT(8)
#define BIT_LARK_MCDT_RF_CFG_DAC5_CHANNEL_EN                               BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC4_CFG0
 * Register Offset	: 0x0040
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_DAC4_FIFO_UNDERFLOW_INT_CLR                   BIT(28)
#define BIT_LARK_MCDT_RF_CFG_DAC4_FIFO_OVERFLOW_INT_CLR                    BIT(24)
#define BIT_LARK_MCDT_RF_CFG_DAC4_FIFO_FULL_INT_CLR                        BIT(20)
#define BIT_LARK_MCDT_RF_CFG_DAC4_FIFO_EMPTY_INT_CLR                       BIT(16)
#define BIT_LARK_MCDT_RF_CFG_DAC4_FIFO_AF_INT_CLR                          BIT(12)
#define BIT_LARK_MCDT_RF_CFG_DAC4_FIFO_AE_INT_CLR                          BIT(8)
#define BIT_LARK_MCDT_RF_DAC4_OVFL_CNT_CLR                                 BIT(4)
#define BIT_LARK_MCDT_RF_DAC4_END_OVFL_CNT_CLR                             BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC4_CFG1
 * Register Offset	: 0x0044
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_DAC4_FIFO_CLR                                 BIT(24)
#define BIT_LARK_MCDT_RF_CFG_RF1_DAC4_AF_INT_EN                            BIT(20)
#define BIT_LARK_MCDT_RF_CFG_DAC4_FIFO_DEPTH(x)                            (((x) & 0xF) << 16)
#define BIT_LARK_MCDT_RF_CFG_DAC4_FIFO_SA(x)                               (((x) & 0x7FFF))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC4_CFG2
 * Register Offset	: 0x0048
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_DAC4_FIFO_AF_LVL(x)                           (((x) & 0x7FF) << 16)
#define BIT_LARK_MCDT_RF_CFG_DAC4_FIFO_AE_LVL(x)                           (((x) & 0x7FF))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC4_CFG3
 * Register Offset	: 0x004C
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_RF0_MCDT_DAC_DMA_CH4_ACK_SEL(x)               (((x) & 0x7) << 16)
#define BIT_LARK_MCDT_RF_CFG_RF1_DAC4_DMA_EN                               BIT(13)
#define BIT_LARK_MCDT_RF_CFG_RF0_DAC4_DMA_EN                               BIT(12)
#define BIT_LARK_MCDT_RF_CFG_DAC4_FIFO_UNDERFLOW_INT_EN                    BIT(11)
#define BIT_LARK_MCDT_RF_CFG_DAC4_FIFO_OVERFLOW_INT_EN                     BIT(10)
#define BIT_LARK_MCDT_RF_CFG_DAC4_FIFO_FULL_INT_EN                         BIT(9)
#define BIT_LARK_MCDT_RF_CFG_DAC4_FIFO_EMPTY_INT_EN                        BIT(8)
#define BIT_LARK_MCDT_RF_CFG_DAC4_CHANNEL_EN                               BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC3_CFG0
 * Register Offset	: 0x0050
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_DAC3_FIFO_UNDERFLOW_INT_CLR                   BIT(28)
#define BIT_LARK_MCDT_RF_CFG_DAC3_FIFO_OVERFLOW_INT_CLR                    BIT(24)
#define BIT_LARK_MCDT_RF_CFG_DAC3_FIFO_FULL_INT_CLR                        BIT(20)
#define BIT_LARK_MCDT_RF_CFG_DAC3_FIFO_EMPTY_INT_CLR                       BIT(16)
#define BIT_LARK_MCDT_RF_CFG_DAC3_FIFO_AF_INT_CLR                          BIT(12)
#define BIT_LARK_MCDT_RF_CFG_DAC3_FIFO_AE_INT_CLR                          BIT(8)
#define BIT_LARK_MCDT_RF_DAC3_OVFL_CNT_CLR                                 BIT(4)
#define BIT_LARK_MCDT_RF_DAC3_END_OVFL_CNT_CLR                             BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC3_CFG1
 * Register Offset	: 0x0054
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_DAC3_FIFO_CLR                                 BIT(24)
#define BIT_LARK_MCDT_RF_CFG_RF1_DAC3_AF_INT_EN                            BIT(20)
#define BIT_LARK_MCDT_RF_CFG_DAC3_FIFO_DEPTH(x)                            (((x) & 0xF) << 16)
#define BIT_LARK_MCDT_RF_CFG_DAC3_FIFO_SA(x)                               (((x) & 0x7FFF))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC3_CFG2
 * Register Offset	: 0x0058
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_DAC3_FIFO_AF_LVL(x)                           (((x) & 0x7FF) << 16)
#define BIT_LARK_MCDT_RF_CFG_DAC3_FIFO_AE_LVL(x)                           (((x) & 0x7FF))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC3_CFG3
 * Register Offset	: 0x005C
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_RF0_MCDT_DAC_DMA_CH3_ACK_SEL(x)               (((x) & 0x7) << 16)
#define BIT_LARK_MCDT_RF_CFG_RF1_DAC3_DMA_EN                               BIT(13)
#define BIT_LARK_MCDT_RF_CFG_RF0_DAC3_DMA_EN                               BIT(12)
#define BIT_LARK_MCDT_RF_CFG_DAC3_FIFO_UNDERFLOW_INT_EN                    BIT(11)
#define BIT_LARK_MCDT_RF_CFG_DAC3_FIFO_OVERFLOW_INT_EN                     BIT(10)
#define BIT_LARK_MCDT_RF_CFG_DAC3_FIFO_FULL_INT_EN                         BIT(9)
#define BIT_LARK_MCDT_RF_CFG_DAC3_FIFO_EMPTY_INT_EN                        BIT(8)
#define BIT_LARK_MCDT_RF_CFG_DAC3_CHANNEL_EN                               BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC2_CFG0
 * Register Offset	: 0x0060
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_DAC2_FIFO_UNDERFLOW_INT_CLR                   BIT(28)
#define BIT_LARK_MCDT_RF_CFG_DAC2_FIFO_OVERFLOW_INT_CLR                    BIT(24)
#define BIT_LARK_MCDT_RF_CFG_DAC2_FIFO_FULL_INT_CLR                        BIT(20)
#define BIT_LARK_MCDT_RF_CFG_DAC2_FIFO_EMPTY_INT_CLR                       BIT(16)
#define BIT_LARK_MCDT_RF_CFG_DAC2_FIFO_AF_INT_CLR                          BIT(12)
#define BIT_LARK_MCDT_RF_CFG_DAC2_FIFO_AE_INT_CLR                          BIT(8)
#define BIT_LARK_MCDT_RF_DAC2_OVFL_CNT_CLR                                 BIT(4)
#define BIT_LARK_MCDT_RF_DAC2_END_OVFL_CNT_CLR                             BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC2_CFG1
 * Register Offset	: 0x0064
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_DAC2_FIFO_CLR                                 BIT(24)
#define BIT_LARK_MCDT_RF_CFG_RF1_DAC2_AF_INT_EN                            BIT(20)
#define BIT_LARK_MCDT_RF_CFG_DAC2_FIFO_DEPTH(x)                            (((x) & 0xF) << 16)
#define BIT_LARK_MCDT_RF_CFG_DAC2_FIFO_SA(x)                               (((x) & 0x7FFF))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC2_CFG2
 * Register Offset	: 0x0068
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_DAC2_FIFO_AF_LVL(x)                           (((x) & 0x7FF) << 16)
#define BIT_LARK_MCDT_RF_CFG_DAC2_FIFO_AE_LVL(x)                           (((x) & 0x7FF))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC2_CFG3
 * Register Offset	: 0x006C
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_RF0_MCDT_DAC_DMA_CH2_ACK_SEL(x)               (((x) & 0x7) << 16)
#define BIT_LARK_MCDT_RF_CFG_RF1_DAC2_DMA_EN                               BIT(13)
#define BIT_LARK_MCDT_RF_CFG_RF0_DAC2_DMA_EN                               BIT(12)
#define BIT_LARK_MCDT_RF_CFG_DAC2_FIFO_UNDERFLOW_INT_EN                    BIT(11)
#define BIT_LARK_MCDT_RF_CFG_DAC2_FIFO_OVERFLOW_INT_EN                     BIT(10)
#define BIT_LARK_MCDT_RF_CFG_DAC2_FIFO_FULL_INT_EN                         BIT(9)
#define BIT_LARK_MCDT_RF_CFG_DAC2_FIFO_EMPTY_INT_EN                        BIT(8)
#define BIT_LARK_MCDT_RF_CFG_DAC2_CHANNEL_EN                               BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC1_CFG0
 * Register Offset	: 0x0070
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_DAC1_FIFO_UNDERFLOW_INT_CLR                   BIT(28)
#define BIT_LARK_MCDT_RF_CFG_DAC1_FIFO_OVERFLOW_INT_CLR                    BIT(24)
#define BIT_LARK_MCDT_RF_CFG_DAC1_FIFO_FULL_INT_CLR                        BIT(20)
#define BIT_LARK_MCDT_RF_CFG_DAC1_FIFO_EMPTY_INT_CLR                       BIT(16)
#define BIT_LARK_MCDT_RF_CFG_DAC1_FIFO_AF_INT_CLR                          BIT(12)
#define BIT_LARK_MCDT_RF_CFG_DAC1_FIFO_AE_INT_CLR                          BIT(8)
#define BIT_LARK_MCDT_RF_DAC1_OVFL_CNT_CLR                                 BIT(4)
#define BIT_LARK_MCDT_RF_DAC1_END_OVFL_CNT_CLR                             BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC1_CFG1
 * Register Offset	: 0x0074
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_DAC1_FIFO_CLR                                 BIT(24)
#define BIT_LARK_MCDT_RF_CFG_RF1_DAC1_AF_INT_EN                            BIT(20)
#define BIT_LARK_MCDT_RF_CFG_DAC1_FIFO_DEPTH(x)                            (((x) & 0xF) << 16)
#define BIT_LARK_MCDT_RF_CFG_DAC1_FIFO_SA(x)                               (((x) & 0x7FFF))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC1_CFG2
 * Register Offset	: 0x0078
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_DAC1_FIFO_AF_LVL(x)                           (((x) & 0x7FF) << 16)
#define BIT_LARK_MCDT_RF_CFG_DAC1_FIFO_AE_LVL(x)                           (((x) & 0x7FF))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC1_CFG3
 * Register Offset	: 0x007C
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_RF0_MCDT_DAC_DMA_CH1_ACK_SEL(x)               (((x) & 0x7) << 16)
#define BIT_LARK_MCDT_RF_CFG_RF1_DAC1_DMA_EN                               BIT(13)
#define BIT_LARK_MCDT_RF_CFG_RF0_DAC1_DMA_EN                               BIT(12)
#define BIT_LARK_MCDT_RF_CFG_DAC1_FIFO_UNDERFLOW_INT_EN                    BIT(11)
#define BIT_LARK_MCDT_RF_CFG_DAC1_FIFO_OVERFLOW_INT_EN                     BIT(10)
#define BIT_LARK_MCDT_RF_CFG_DAC1_FIFO_FULL_INT_EN                         BIT(9)
#define BIT_LARK_MCDT_RF_CFG_DAC1_FIFO_EMPTY_INT_EN                        BIT(8)
#define BIT_LARK_MCDT_RF_CFG_DAC1_CHANNEL_EN                               BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC0_CFG0
 * Register Offset	: 0x0080
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_DAC0_FIFO_UNDERFLOW_INT_CLR                   BIT(28)
#define BIT_LARK_MCDT_RF_CFG_DAC0_FIFO_OVERFLOW_INT_CLR                    BIT(24)
#define BIT_LARK_MCDT_RF_CFG_DAC0_FIFO_FULL_INT_CLR                        BIT(20)
#define BIT_LARK_MCDT_RF_CFG_DAC0_FIFO_EMPTY_INT_CLR                       BIT(16)
#define BIT_LARK_MCDT_RF_CFG_DAC0_FIFO_AF_INT_CLR                          BIT(12)
#define BIT_LARK_MCDT_RF_CFG_DAC0_FIFO_AE_INT_CLR                          BIT(8)
#define BIT_LARK_MCDT_RF_DAC0_OVFL_CNT_CLR                                 BIT(4)
#define BIT_LARK_MCDT_RF_DAC0_END_OVFL_CNT_CLR                             BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC0_CFG1
 * Register Offset	: 0x0084
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_DAC0_FIFO_CLR                                 BIT(24)
#define BIT_LARK_MCDT_RF_CFG_RF1_DAC0_AF_INT_EN                            BIT(20)
#define BIT_LARK_MCDT_RF_CFG_DAC0_FIFO_DEPTH(x)                            (((x) & 0xF) << 16)
#define BIT_LARK_MCDT_RF_CFG_DAC0_FIFO_SA(x)                               (((x) & 0x7FFF))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC0_CFG2
 * Register Offset	: 0x0088
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_DAC0_FIFO_AF_LVL(x)                           (((x) & 0x7FF) << 16)
#define BIT_LARK_MCDT_RF_CFG_DAC0_FIFO_AE_LVL(x)                           (((x) & 0x7FF))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC0_CFG3
 * Register Offset	: 0x008C
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_RF0_MCDT_DAC_DMA_CH0_ACK_SEL(x)               (((x) & 0x7) << 16)
#define BIT_LARK_MCDT_RF_CFG_RF1_DAC0_DMA_EN                               BIT(13)
#define BIT_LARK_MCDT_RF_CFG_RF0_DAC0_DMA_EN                               BIT(12)
#define BIT_LARK_MCDT_RF_CFG_DAC0_FIFO_UNDERFLOW_INT_EN                    BIT(11)
#define BIT_LARK_MCDT_RF_CFG_DAC0_FIFO_OVERFLOW_INT_EN                     BIT(10)
#define BIT_LARK_MCDT_RF_CFG_DAC0_FIFO_FULL_INT_EN                         BIT(9)
#define BIT_LARK_MCDT_RF_CFG_DAC0_FIFO_EMPTY_INT_EN                        BIT(8)
#define BIT_LARK_MCDT_RF_CFG_DAC0_CHANNEL_EN                               BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC7_CFG0
 * Register Offset	: 0x0090
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_ADC7_FIFO_UNDERFLOW_INT_CLR                   BIT(28)
#define BIT_LARK_MCDT_RF_CFG_ADC7_FIFO_OVERFLOW_INT_CLR                    BIT(24)
#define BIT_LARK_MCDT_RF_CFG_ADC7_FIFO_FULL_INT_CLR                        BIT(20)
#define BIT_LARK_MCDT_RF_CFG_ADC7_FIFO_EMPTY_INT_CLR                       BIT(16)
#define BIT_LARK_MCDT_RF_CFG_ADC7_FIFO_AF_INT_CLR                          BIT(12)
#define BIT_LARK_MCDT_RF_CFG_ADC7_FIFO_AE_INT_CLR                          BIT(8)
#define BIT_LARK_MCDT_RF_ADC7_OVFL_CNT_CLR                                 BIT(4)
#define BIT_LARK_MCDT_RF_ADC7_END_OVFL_CNT_CLR                             BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC7_CFG1
 * Register Offset	: 0x0094
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_ADC7_FIFO_CLR                                 BIT(24)
#define BIT_LARK_MCDT_RF_CFG_RF1_ADC7_AE_INT_EN                            BIT(20)
#define BIT_LARK_MCDT_RF_CFG_ADC7_FIFO_DEPTH(x)                            (((x) & 0xF) << 16)
#define BIT_LARK_MCDT_RF_CFG_ADC7_FIFO_SA(x)                               (((x) & 0x7FFF))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC7_CFG2
 * Register Offset	: 0x0098
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_ADC7_FIFO_AF_LVL(x)                           (((x) & 0x7FF) << 16)
#define BIT_LARK_MCDT_RF_CFG_ADC7_FIFO_AE_LVL(x)                           (((x) & 0x7FF))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC7_CFG3
 * Register Offset	: 0x009C
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_RF0_MCDT_ADC_DMA_CH7_ACK_SEL(x)               (((x) & 0x7) << 16)
#define BIT_LARK_MCDT_RF_CFG_RF1_ADC7_DMA_EN                               BIT(13)
#define BIT_LARK_MCDT_RF_CFG_RF0_ADC7_DMA_EN                               BIT(12)
#define BIT_LARK_MCDT_RF_CFG_ADC7_FIFO_UNDERFLOW_INT_EN                    BIT(11)
#define BIT_LARK_MCDT_RF_CFG_ADC7_FIFO_OVERFLOW_INT_EN                     BIT(10)
#define BIT_LARK_MCDT_RF_CFG_ADC7_FIFO_FULL_INT_EN                         BIT(9)
#define BIT_LARK_MCDT_RF_CFG_ADC7_FIFO_EMPTY_INT_EN                        BIT(8)
#define BIT_LARK_MCDT_RF_CFG_ADC7_CHANNEL_EN                               BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC6_CFG0
 * Register Offset	: 0x00A0
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_ADC6_FIFO_UNDERFLOW_INT_CLR                   BIT(28)
#define BIT_LARK_MCDT_RF_CFG_ADC6_FIFO_OVERFLOW_INT_CLR                    BIT(24)
#define BIT_LARK_MCDT_RF_CFG_ADC6_FIFO_FULL_INT_CLR                        BIT(20)
#define BIT_LARK_MCDT_RF_CFG_ADC6_FIFO_EMPTY_INT_CLR                       BIT(16)
#define BIT_LARK_MCDT_RF_CFG_ADC6_FIFO_AF_INT_CLR                          BIT(12)
#define BIT_LARK_MCDT_RF_CFG_ADC6_FIFO_AE_INT_CLR                          BIT(8)
#define BIT_LARK_MCDT_RF_ADC6_OVFL_CNT_CLR                                 BIT(4)
#define BIT_LARK_MCDT_RF_ADC6_END_OVFL_CNT_CLR                             BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC6_CFG1
 * Register Offset	: 0x00A4
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_ADC6_FIFO_CLR                                 BIT(24)
#define BIT_LARK_MCDT_RF_CFG_RF1_ADC6_AE_INT_EN                            BIT(20)
#define BIT_LARK_MCDT_RF_CFG_ADC6_FIFO_DEPTH(x)                            (((x) & 0xF) << 16)
#define BIT_LARK_MCDT_RF_CFG_ADC6_FIFO_SA(x)                               (((x) & 0x7FFF))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC6_CFG2
 * Register Offset	: 0x00A8
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_ADC6_FIFO_AF_LVL(x)                           (((x) & 0x7FF) << 16)
#define BIT_LARK_MCDT_RF_CFG_ADC6_FIFO_AE_LVL(x)                           (((x) & 0x7FF))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC6_CFG3
 * Register Offset	: 0x00AC
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_RF0_MCDT_ADC_DMA_CH6_ACK_SEL(x)               (((x) & 0x7) << 16)
#define BIT_LARK_MCDT_RF_CFG_RF1_ADC6_DMA_EN                               BIT(13)
#define BIT_LARK_MCDT_RF_CFG_RF0_ADC6_DMA_EN                               BIT(12)
#define BIT_LARK_MCDT_RF_CFG_ADC6_FIFO_UNDERFLOW_INT_EN                    BIT(11)
#define BIT_LARK_MCDT_RF_CFG_ADC6_FIFO_OVERFLOW_INT_EN                     BIT(10)
#define BIT_LARK_MCDT_RF_CFG_ADC6_FIFO_FULL_INT_EN                         BIT(9)
#define BIT_LARK_MCDT_RF_CFG_ADC6_FIFO_EMPTY_INT_EN                        BIT(8)
#define BIT_LARK_MCDT_RF_CFG_ADC6_CHANNEL_EN                               BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC5_CFG0
 * Register Offset	: 0x00B0
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_ADC5_FIFO_UNDERFLOW_INT_CLR                   BIT(28)
#define BIT_LARK_MCDT_RF_CFG_ADC5_FIFO_OVERFLOW_INT_CLR                    BIT(24)
#define BIT_LARK_MCDT_RF_CFG_ADC5_FIFO_FULL_INT_CLR                        BIT(20)
#define BIT_LARK_MCDT_RF_CFG_ADC5_FIFO_EMPTY_INT_CLR                       BIT(16)
#define BIT_LARK_MCDT_RF_CFG_ADC5_FIFO_AF_INT_CLR                          BIT(12)
#define BIT_LARK_MCDT_RF_CFG_ADC5_FIFO_AE_INT_CLR                          BIT(8)
#define BIT_LARK_MCDT_RF_ADC5_OVFL_CNT_CLR                                 BIT(4)
#define BIT_LARK_MCDT_RF_ADC5_END_OVFL_CNT_CLR                             BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC5_CFG1
 * Register Offset	: 0x00B4
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_ADC5_FIFO_CLR                                 BIT(24)
#define BIT_LARK_MCDT_RF_CFG_RF1_ADC5_AE_INT_EN                            BIT(20)
#define BIT_LARK_MCDT_RF_CFG_ADC5_FIFO_DEPTH(x)                            (((x) & 0xF) << 16)
#define BIT_LARK_MCDT_RF_CFG_ADC5_FIFO_SA(x)                               (((x) & 0x7FFF))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC5_CFG2
 * Register Offset	: 0x00B8
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_ADC5_FIFO_AF_LVL(x)                           (((x) & 0x7FF) << 16)
#define BIT_LARK_MCDT_RF_CFG_ADC5_FIFO_AE_LVL(x)                           (((x) & 0x7FF))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC5_CFG3
 * Register Offset	: 0x00BC
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_RF0_MCDT_ADC_DMA_CH5_ACK_SEL(x)               (((x) & 0x7) << 16)
#define BIT_LARK_MCDT_RF_CFG_RF1_ADC5_DMA_EN                               BIT(13)
#define BIT_LARK_MCDT_RF_CFG_RF0_ADC5_DMA_EN                               BIT(12)
#define BIT_LARK_MCDT_RF_CFG_ADC5_FIFO_UNDERFLOW_INT_EN                    BIT(11)
#define BIT_LARK_MCDT_RF_CFG_ADC5_FIFO_OVERFLOW_INT_EN                     BIT(10)
#define BIT_LARK_MCDT_RF_CFG_ADC5_FIFO_FULL_INT_EN                         BIT(9)
#define BIT_LARK_MCDT_RF_CFG_ADC5_FIFO_EMPTY_INT_EN                        BIT(8)
#define BIT_LARK_MCDT_RF_CFG_ADC5_CHANNEL_EN                               BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC4_CFG0
 * Register Offset	: 0x00C0
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_ADC4_FIFO_UNDERFLOW_INT_CLR                   BIT(28)
#define BIT_LARK_MCDT_RF_CFG_ADC4_FIFO_OVERFLOW_INT_CLR                    BIT(24)
#define BIT_LARK_MCDT_RF_CFG_ADC4_FIFO_FULL_INT_CLR                        BIT(20)
#define BIT_LARK_MCDT_RF_CFG_ADC4_FIFO_EMPTY_INT_CLR                       BIT(16)
#define BIT_LARK_MCDT_RF_CFG_ADC4_FIFO_AF_INT_CLR                          BIT(12)
#define BIT_LARK_MCDT_RF_CFG_ADC4_FIFO_AE_INT_CLR                          BIT(8)
#define BIT_LARK_MCDT_RF_ADC4_OVFL_CNT_CLR                                 BIT(4)
#define BIT_LARK_MCDT_RF_ADC4_END_OVFL_CNT_CLR                             BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC4_CFG1
 * Register Offset	: 0x00C4
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_ADC4_FIFO_CLR                                 BIT(24)
#define BIT_LARK_MCDT_RF_CFG_RF1_ADC4_AE_INT_EN                            BIT(20)
#define BIT_LARK_MCDT_RF_CFG_ADC4_FIFO_DEPTH(x)                            (((x) & 0xF) << 16)
#define BIT_LARK_MCDT_RF_CFG_ADC4_FIFO_SA(x)                               (((x) & 0x7FFF))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC4_CFG2
 * Register Offset	: 0x00C8
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_ADC4_FIFO_AF_LVL(x)                           (((x) & 0x7FF) << 16)
#define BIT_LARK_MCDT_RF_CFG_ADC4_FIFO_AE_LVL(x)                           (((x) & 0x7FF))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC4_CFG3
 * Register Offset	: 0x00CC
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_RF0_MCDT_ADC_DMA_CH4_ACK_SEL(x)               (((x) & 0x7) << 16)
#define BIT_LARK_MCDT_RF_CFG_RF1_ADC4_DMA_EN                               BIT(13)
#define BIT_LARK_MCDT_RF_CFG_RF0_ADC4_DMA_EN                               BIT(12)
#define BIT_LARK_MCDT_RF_CFG_ADC4_FIFO_UNDERFLOW_INT_EN                    BIT(11)
#define BIT_LARK_MCDT_RF_CFG_ADC4_FIFO_OVERFLOW_INT_EN                     BIT(10)
#define BIT_LARK_MCDT_RF_CFG_ADC4_FIFO_FULL_INT_EN                         BIT(9)
#define BIT_LARK_MCDT_RF_CFG_ADC4_FIFO_EMPTY_INT_EN                        BIT(8)
#define BIT_LARK_MCDT_RF_CFG_ADC4_CHANNEL_EN                               BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC3_CFG0
 * Register Offset	: 0x00D0
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_ADC3_FIFO_UNDERFLOW_INT_CLR                   BIT(28)
#define BIT_LARK_MCDT_RF_CFG_ADC3_FIFO_OVERFLOW_INT_CLR                    BIT(24)
#define BIT_LARK_MCDT_RF_CFG_ADC3_FIFO_FULL_INT_CLR                        BIT(20)
#define BIT_LARK_MCDT_RF_CFG_ADC3_FIFO_EMPTY_INT_CLR                       BIT(16)
#define BIT_LARK_MCDT_RF_CFG_ADC3_FIFO_AF_INT_CLR                          BIT(12)
#define BIT_LARK_MCDT_RF_CFG_ADC3_FIFO_AE_INT_CLR                          BIT(8)
#define BIT_LARK_MCDT_RF_ADC3_OVFL_CNT_CLR                                 BIT(4)
#define BIT_LARK_MCDT_RF_ADC3_END_OVFL_CNT_CLR                             BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC3_CFG1
 * Register Offset	: 0x00D4
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_ADC3_FIFO_CLR                                 BIT(24)
#define BIT_LARK_MCDT_RF_CFG_RF1_ADC3_AE_INT_EN                            BIT(20)
#define BIT_LARK_MCDT_RF_CFG_ADC3_FIFO_DEPTH(x)                            (((x) & 0xF) << 16)
#define BIT_LARK_MCDT_RF_CFG_ADC3_FIFO_SA(x)                               (((x) & 0x7FFF))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC3_CFG2
 * Register Offset	: 0x00D8
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_ADC3_FIFO_AF_LVL(x)                           (((x) & 0x7FF) << 16)
#define BIT_LARK_MCDT_RF_CFG_ADC3_FIFO_AE_LVL(x)                           (((x) & 0x7FF))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC3_CFG3
 * Register Offset	: 0x00DC
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_RF0_MCDT_ADC_DMA_CH3_ACK_SEL(x)               (((x) & 0x7) << 16)
#define BIT_LARK_MCDT_RF_CFG_RF1_ADC3_DMA_EN                               BIT(13)
#define BIT_LARK_MCDT_RF_CFG_RF0_ADC3_DMA_EN                               BIT(12)
#define BIT_LARK_MCDT_RF_CFG_ADC3_FIFO_UNDERFLOW_INT_EN                    BIT(11)
#define BIT_LARK_MCDT_RF_CFG_ADC3_FIFO_OVERFLOW_INT_EN                     BIT(10)
#define BIT_LARK_MCDT_RF_CFG_ADC3_FIFO_FULL_INT_EN                         BIT(9)
#define BIT_LARK_MCDT_RF_CFG_ADC3_FIFO_EMPTY_INT_EN                        BIT(8)
#define BIT_LARK_MCDT_RF_CFG_ADC3_CHANNEL_EN                               BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC2_CFG0
 * Register Offset	: 0x00E0
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_ADC2_FIFO_UNDERFLOW_INT_CLR                   BIT(28)
#define BIT_LARK_MCDT_RF_CFG_ADC2_FIFO_OVERFLOW_INT_CLR                    BIT(24)
#define BIT_LARK_MCDT_RF_CFG_ADC2_FIFO_FULL_INT_CLR                        BIT(20)
#define BIT_LARK_MCDT_RF_CFG_ADC2_FIFO_EMPTY_INT_CLR                       BIT(16)
#define BIT_LARK_MCDT_RF_CFG_ADC2_FIFO_AF_INT_CLR                          BIT(12)
#define BIT_LARK_MCDT_RF_CFG_ADC2_FIFO_AE_INT_CLR                          BIT(8)
#define BIT_LARK_MCDT_RF_ADC2_OVFL_CNT_CLR                                 BIT(4)
#define BIT_LARK_MCDT_RF_ADC2_END_OVFL_CNT_CLR                             BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC2_CFG1
 * Register Offset	: 0x00E4
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_ADC2_FIFO_CLR                                 BIT(24)
#define BIT_LARK_MCDT_RF_CFG_RF1_ADC2_AE_INT_EN                            BIT(20)
#define BIT_LARK_MCDT_RF_CFG_ADC2_FIFO_DEPTH(x)                            (((x) & 0xF) << 16)
#define BIT_LARK_MCDT_RF_CFG_ADC2_FIFO_SA(x)                               (((x) & 0x7FFF))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC2_CFG2
 * Register Offset	: 0x00E8
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_ADC2_FIFO_AF_LVL(x)                           (((x) & 0x7FF) << 16)
#define BIT_LARK_MCDT_RF_CFG_ADC2_FIFO_AE_LVL(x)                           (((x) & 0x7FF))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC2_CFG3
 * Register Offset	: 0x00EC
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_RF0_MCDT_ADC_DMA_CH2_ACK_SEL(x)               (((x) & 0x7) << 16)
#define BIT_LARK_MCDT_RF_CFG_RF1_ADC2_DMA_EN                               BIT(13)
#define BIT_LARK_MCDT_RF_CFG_RF0_ADC2_DMA_EN                               BIT(12)
#define BIT_LARK_MCDT_RF_CFG_ADC2_FIFO_UNDERFLOW_INT_EN                    BIT(11)
#define BIT_LARK_MCDT_RF_CFG_ADC2_FIFO_OVERFLOW_INT_EN                     BIT(10)
#define BIT_LARK_MCDT_RF_CFG_ADC2_FIFO_FULL_INT_EN                         BIT(9)
#define BIT_LARK_MCDT_RF_CFG_ADC2_FIFO_EMPTY_INT_EN                        BIT(8)
#define BIT_LARK_MCDT_RF_CFG_ADC2_CHANNEL_EN                               BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC1_CFG0
 * Register Offset	: 0x00F0
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_ADC1_FIFO_UNDERFLOW_INT_CLR                   BIT(28)
#define BIT_LARK_MCDT_RF_CFG_ADC1_FIFO_OVERFLOW_INT_CLR                    BIT(24)
#define BIT_LARK_MCDT_RF_CFG_ADC1_FIFO_FULL_INT_CLR                        BIT(20)
#define BIT_LARK_MCDT_RF_CFG_ADC1_FIFO_EMPTY_INT_CLR                       BIT(16)
#define BIT_LARK_MCDT_RF_CFG_ADC1_FIFO_AF_INT_CLR                          BIT(12)
#define BIT_LARK_MCDT_RF_CFG_ADC1_FIFO_AE_INT_CLR                          BIT(8)
#define BIT_LARK_MCDT_RF_ADC1_OVFL_CNT_CLR                                 BIT(4)
#define BIT_LARK_MCDT_RF_ADC1_END_OVFL_CNT_CLR                             BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC1_CFG1
 * Register Offset	: 0x00F4
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_ADC1_FIFO_CLR                                 BIT(24)
#define BIT_LARK_MCDT_RF_CFG_RF1_ADC1_AE_INT_EN                            BIT(20)
#define BIT_LARK_MCDT_RF_CFG_ADC1_FIFO_DEPTH(x)                            (((x) & 0xF) << 16)
#define BIT_LARK_MCDT_RF_CFG_ADC1_FIFO_SA(x)                               (((x) & 0x7FFF))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC1_CFG2
 * Register Offset	: 0x00F8
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_ADC1_FIFO_AF_LVL(x)                           (((x) & 0x7FF) << 16)
#define BIT_LARK_MCDT_RF_CFG_ADC1_FIFO_AE_LVL(x)                           (((x) & 0x7FF))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC1_CFG3
 * Register Offset	: 0x00FC
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_RF0_MCDT_ADC_DMA_CH1_ACK_SEL(x)               (((x) & 0x7) << 16)
#define BIT_LARK_MCDT_RF_CFG_RF1_ADC1_DMA_EN                               BIT(13)
#define BIT_LARK_MCDT_RF_CFG_RF0_ADC1_DMA_EN                               BIT(12)
#define BIT_LARK_MCDT_RF_CFG_ADC1_FIFO_UNDERFLOW_INT_EN                    BIT(11)
#define BIT_LARK_MCDT_RF_CFG_ADC1_FIFO_OVERFLOW_INT_EN                     BIT(10)
#define BIT_LARK_MCDT_RF_CFG_ADC1_FIFO_FULL_INT_EN                         BIT(9)
#define BIT_LARK_MCDT_RF_CFG_ADC1_FIFO_EMPTY_INT_EN                        BIT(8)
#define BIT_LARK_MCDT_RF_CFG_ADC1_CHANNEL_EN                               BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC0_CFG0
 * Register Offset	: 0x0100
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_ADC0_FIFO_UNDERFLOW_INT_CLR                   BIT(28)
#define BIT_LARK_MCDT_RF_CFG_ADC0_FIFO_OVERFLOW_INT_CLR                    BIT(24)
#define BIT_LARK_MCDT_RF_CFG_ADC0_FIFO_FULL_INT_CLR                        BIT(20)
#define BIT_LARK_MCDT_RF_CFG_ADC0_FIFO_EMPTY_INT_CLR                       BIT(16)
#define BIT_LARK_MCDT_RF_CFG_ADC0_FIFO_AF_INT_CLR                          BIT(12)
#define BIT_LARK_MCDT_RF_CFG_ADC0_FIFO_AE_INT_CLR                          BIT(8)
#define BIT_LARK_MCDT_RF_ADC0_OVFL_CNT_CLR                                 BIT(4)
#define BIT_LARK_MCDT_RF_ADC0_END_OVFL_CNT_CLR                             BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC0_CFG1
 * Register Offset	: 0x0104
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_ADC0_FIFO_CLR                                 BIT(24)
#define BIT_LARK_MCDT_RF_CFG_RF1_ADC0_AE_INT_EN                            BIT(20)
#define BIT_LARK_MCDT_RF_CFG_ADC0_FIFO_DEPTH(x)                            (((x) & 0xF) << 16)
#define BIT_LARK_MCDT_RF_CFG_ADC0_FIFO_SA(x)                               (((x) & 0x7FFF))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC0_CFG2
 * Register Offset	: 0x0108
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_ADC0_FIFO_AF_LVL(x)                           (((x) & 0x7FF) << 16)
#define BIT_LARK_MCDT_RF_CFG_ADC0_FIFO_AE_LVL(x)                           (((x) & 0x7FF))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC0_CFG3
 * Register Offset	: 0x010C
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_RF0_MCDT_ADC_DMA_CH0_ACK_SEL(x)               (((x) & 0x7) << 16)
#define BIT_LARK_MCDT_RF_CFG_RF1_ADC0_DMA_EN                               BIT(13)
#define BIT_LARK_MCDT_RF_CFG_RF0_ADC0_DMA_EN                               BIT(12)
#define BIT_LARK_MCDT_RF_CFG_ADC0_FIFO_UNDERFLOW_INT_EN                    BIT(11)
#define BIT_LARK_MCDT_RF_CFG_ADC0_FIFO_OVERFLOW_INT_EN                     BIT(10)
#define BIT_LARK_MCDT_RF_CFG_ADC0_FIFO_FULL_INT_EN                         BIT(9)
#define BIT_LARK_MCDT_RF_CFG_ADC0_FIFO_EMPTY_INT_EN                        BIT(8)
#define BIT_LARK_MCDT_RF_CFG_ADC0_CHANNEL_EN                               BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC_AE_CFG0
 * Register Offset	: 0x0110
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_RF0_DAC_PHYCP_AE_INT_EN(x)                    (((x) & 0xFF) << 24)
#define BIT_LARK_MCDT_RF_CFG_RF0_DAC_PSCP1_AE_INT_EN(x)                    (((x) & 0xFF) << 16)
#define BIT_LARK_MCDT_RF_CFG_RF0_DAC_PSCP0_AE_INT_EN(x)                    (((x) & 0xFF) << 8)
#define BIT_LARK_MCDT_RF_CFG_RF0_DAC_AP_AE_INT_EN(x)                       (((x) & 0xFF))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC_AF_CFG0
 * Register Offset	: 0x0114
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_RF0_ADC_PHYCP_AF_INT_EN(x)                    (((x) & 0xFF) << 24)
#define BIT_LARK_MCDT_RF_CFG_RF0_ADC_PSCP1_AF_INT_EN(x)                    (((x) & 0xFF) << 16)
#define BIT_LARK_MCDT_RF_CFG_RF0_ADC_PSCP0_AF_INT_EN(x)                    (((x) & 0xFF) << 8)
#define BIT_LARK_MCDT_RF_CFG_RF0_ADC_AP_AF_INT_EN(x)                       (((x) & 0xFF))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC_DMA_CFG0
 * Register Offset	: 0x0118
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_RF0_DAC_DMA_REQ_AP_CHN1_SEL(x)                (((x) & 0x7) << 16)
#define BIT_LARK_MCDT_RF_CFG_RF0_DAC_DMA_REQ_AP_CHN0_SEL(x)                (((x) & 0x7) << 12)
#define BIT_LARK_MCDT_RF_CFG_RF0_DAC_DMA_REQ_CP_CHN2_SEL(x)                (((x) & 0x7) << 8)
#define BIT_LARK_MCDT_RF_CFG_RF0_DAC_DMA_REQ_CP_CHN1_SEL(x)                (((x) & 0x7) << 4)
#define BIT_LARK_MCDT_RF_CFG_RF0_DAC_DMA_REQ_CP_CHN0_SEL(x)                (((x) & 0x7))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC_DMA_CFG1
 * Register Offset	: 0x011C
 * Description		:
 */


/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC_DMA_CFG0
 * Register Offset	: 0x0120
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_RF0_ADC_DMA_REQ_AP_CHN1_SEL(x)                (((x) & 0x7) << 16)
#define BIT_LARK_MCDT_RF_CFG_RF0_ADC_DMA_REQ_AP_CHN0_SEL(x)                (((x) & 0x7) << 12)
#define BIT_LARK_MCDT_RF_CFG_RF0_ADC_DMA_REQ_CP_CHN2_SEL(x)                (((x) & 0x7) << 8)
#define BIT_LARK_MCDT_RF_CFG_RF0_ADC_DMA_REQ_CP_CHN1_SEL(x)                (((x) & 0x7) << 4)
#define BIT_LARK_MCDT_RF_CFG_RF0_ADC_DMA_REQ_CP_CHN0_SEL(x)                (((x) & 0x7))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC_DMA_CFG1
 * Register Offset	: 0x0124
 * Description		:
 */


/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DMA_RESERVED0
 * Register Offset	: 0x0128
 * Description		:
 */


/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DMA_RESERVED1
 * Register Offset	: 0x012C
 * Description		:
 */


/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ERR_MASK_MODE
 * Register Offset	: 0x0130
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_DAC7_ADC7_ERR_INT_EN                          BIT(28)
#define BIT_LARK_MCDT_RF_CFG_DAC6_ADC6_ERR_INT_EN                          BIT(24)
#define BIT_LARK_MCDT_RF_CFG_DAC5_ADC5_ERR_INT_EN                          BIT(20)
#define BIT_LARK_MCDT_RF_CFG_DAC4_ADC4_ERR_INT_EN                          BIT(16)
#define BIT_LARK_MCDT_RF_CFG_DAC3_ADC3_ERR_INT_EN                          BIT(12)
#define BIT_LARK_MCDT_RF_CFG_DAC2_ADC2_ERR_INT_EN                          BIT(8)
#define BIT_LARK_MCDT_RF_CFG_DAC1_ADC1_ERR_INT_EN                          BIT(4)
#define BIT_LARK_MCDT_RF_CFG_DAC0_ADC0_ERR_INT_EN                          BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_MTX_PRI_SEL
 * Register Offset	: 0x0134
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_PRI_M3TOS0_ADJ_EN                             BIT(31)
#define BIT_LARK_MCDT_RF_CFG_PRI_M3TOS0_RND_THR(x)                         (((x) & 0xF) << 27)
#define BIT_LARK_MCDT_RF_CFG_PRI_M3TOS0_RND_EN                             BIT(26)
#define BIT_LARK_MCDT_RF_CFG_PRI_M3TOS0_SEL(x)                             (((x) & 0x3) << 24)
#define BIT_LARK_MCDT_RF_CFG_PRI_M2TOS0_ADJ_EN                             BIT(23)
#define BIT_LARK_MCDT_RF_CFG_PRI_M2TOS0_RND_THR(x)                         (((x) & 0xF) << 19)
#define BIT_LARK_MCDT_RF_CFG_PRI_M2TOS0_RND_EN                             BIT(18)
#define BIT_LARK_MCDT_RF_CFG_PRI_M2TOS0_SEL(x)                             (((x) & 0x3) << 16)
#define BIT_LARK_MCDT_RF_CFG_PRI_M1TOS0_ADJ_EN                             BIT(15)
#define BIT_LARK_MCDT_RF_CFG_PRI_M1TOS0_RND_THR(x)                         (((x) & 0xF) << 11)
#define BIT_LARK_MCDT_RF_CFG_PRI_M1TOS0_RND_EN                             BIT(10)
#define BIT_LARK_MCDT_RF_CFG_PRI_M1TOS0_SEL(x)                             (((x) & 0x3) << 8)
#define BIT_LARK_MCDT_RF_CFG_PRI_M0TOS0_ADJ_EN                             BIT(7)
#define BIT_LARK_MCDT_RF_CFG_PRI_M0TOS0_RND_THR(x)                         (((x) & 0xF) << 3)
#define BIT_LARK_MCDT_RF_CFG_PRI_M0TOS0_RND_EN                             BIT(2)
#define BIT_LARK_MCDT_RF_CFG_PRI_M0TOS0_SEL(x)                             (((x) & 0x3))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_MTX_RESERVED0
 * Register Offset	: 0x0138
 * Description		:
 */


/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_MTX_RESERVED1
 * Register Offset	: 0x013C
 * Description		:
 */


/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_SRC0_CFG0
 * Register Offset	: 0x0140
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_SRC0_AHBM_RD_ADDR(x)                          (((x) & 0xFFFFFFFF))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_SRC0_CFG1
 * Register Offset	: 0x0144
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_SRC0_AHBM_WR_ADDR(x)                          (((x) & 0xFFFFFFFF))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_SRC0_CFG2
 * Register Offset	: 0x0148
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_SRC0_DONE_INT_CLR                             BIT(16)
#define BIT_LARK_MCDT_RF_CFG_SRC0_DATA_IN_FORMAT(x)                        (((x) & 0x3) << 12)
#define BIT_LARK_MCDT_RF_CFG_SRC0_TO48K_SEL(x)                             (((x) & 0x7) << 8)
#define BIT_LARK_MCDT_RF_CFG_SRC0_TO48K_SOFT_RST                           BIT(4)
#define BIT_LARK_MCDT_RF_CFG_SRC0_TO48K_EN                                 BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_SRC0_RESERVED0
 * Register Offset	: 0x014C
 * Description		:
 */


/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_SRC1_CFG0
 * Register Offset	: 0x0150
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_SRC1_AHBM_RD_ADDR(x)                          (((x) & 0xFFFFFFFF))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_SRC1_CFG1
 * Register Offset	: 0x0154
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_SRC1_AHBM_WR_ADDR(x)                          (((x) & 0xFFFFFFFF))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_SRC1_CFG2
 * Register Offset	: 0x0158
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_SRC1_DONE_INT_CLR                             BIT(16)
#define BIT_LARK_MCDT_RF_CFG_SRC1_DATA_IN_FORMAT(x)                        (((x) & 0x3) << 12)
#define BIT_LARK_MCDT_RF_CFG_SRC1_TO48K_SEL(x)                             (((x) & 0x7) << 8)
#define BIT_LARK_MCDT_RF_CFG_SRC1_TO48K_SOFT_RST                           BIT(4)
#define BIT_LARK_MCDT_RF_CFG_SRC1_TO48K_EN                                 BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_SRC1_RESERVED0
 * Register Offset	: 0x015C
 * Description		:
 */


/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_CKG_CFG0
 * Register Offset	: 0x0160
 * Description		:
 */

#define BIT_LARK_MCDT_RF_CFG_MCDT_ALWAYS_ACTIVE                            BIT(16)
#define BIT_LARK_MCDT_RF_CFG_SRC_CKG_CFG(x)                                (((x) & 0x7) << 4)
#define BIT_LARK_MCDT_RF_CFG_MCDT_CKG_CFG(x)                               (((x) & 0x7))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_CKG_RESERVED0
 * Register Offset	: 0x0164
 * Description		:
 */


/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_CKG_RESERVED1
 * Register Offset	: 0x0168
 * Description		:
 */


/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_CKG_RESERVED2
 * Register Offset	: 0x016C
 * Description		:
 */


/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC7_RO0
 * Register Offset	: 0x0170
 * Description		:
 */

#define BIT_LARK_MCDT_RF_RPT_DAC7_FIFO_WADDR(x)                            (((x) & 0xFFF) << 16)
#define BIT_LARK_MCDT_RF_RPT_DAC7_FIFO_RADDR(x)                            (((x) & 0xFFF))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC7_RO1
 * Register Offset	: 0x0174
 * Description		:
 */

#define BIT_LARK_MCDT_RF_RPT_DAC7_END_OVFL_CNT(x)                          (((x) & 0xFF) << 24)
#define BIT_LARK_MCDT_RF_RPT_DAC7_OVFL_CNT(x)                              (((x) & 0xFF) << 16)
#define BIT_LARK_MCDT_RF_RPT_DAC7_FIFO_MEM_FULL                            BIT(3)
#define BIT_LARK_MCDT_RF_RPT_DAC7_FIFO_MEM_EMPTY                           BIT(2)
#define BIT_LARK_MCDT_RF_RPT_DAC7_FIFO_MEM_AF                              BIT(1)
#define BIT_LARK_MCDT_RF_RPT_DAC7_FIFO_MEM_AE                              BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC7_RO2
 * Register Offset	: 0x0178
 * Description		:
 */

#define BIT_LARK_MCDT_RF_RPT_BUS_DAC7_FIFO_EMPTY_OVFL_INT_RAW              BIT(11)
#define BIT_LARK_MCDT_RF_RPT_BUS_DAC7_FIFO_OVERFLOW_INT_RAW                BIT(10)
#define BIT_LARK_MCDT_RF_RPT_BUS_DAC7_FIFO_FULL_INT_RAW                    BIT(9)
#define BIT_LARK_MCDT_RF_RPT_BUS_DAC7_FIFO_EMPTY_INT_RAW                   BIT(8)
#define BIT_LARK_MCDT_RF_RPT_BUS_DAC7_FIFO_EMPTY_OVFL_INT_MSK              BIT(7)
#define BIT_LARK_MCDT_RF_RPT_BUS_DAC7_FIFO_OVERFLOW_INT_MSK                BIT(6)
#define BIT_LARK_MCDT_RF_RPT_BUS_DAC7_FIFO_FULL_INT_MSK                    BIT(5)
#define BIT_LARK_MCDT_RF_RPT_BUS_DAC7_FIFO_EMPTY_INT_MSK                   BIT(4)
#define BIT_LARK_MCDT_RF_RPT_DAC7_FIFO_AF_INT_RAW                          BIT(1)
#define BIT_LARK_MCDT_RF_RPT_DAC7_FIFO_AE_INT_RAW                          BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC7_RESERVED0
 * Register Offset	: 0x017C
 * Description		:
 */


/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC6_RO0
 * Register Offset	: 0x0180
 * Description		:
 */

#define BIT_LARK_MCDT_RF_RPT_DAC6_FIFO_WADDR(x)                            (((x) & 0xFFF) << 16)
#define BIT_LARK_MCDT_RF_RPT_DAC6_FIFO_RADDR(x)                            (((x) & 0xFFF))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC6_RO1
 * Register Offset	: 0x0184
 * Description		:
 */

#define BIT_LARK_MCDT_RF_RPT_DAC6_END_OVFL_CNT(x)                          (((x) & 0xFF) << 24)
#define BIT_LARK_MCDT_RF_RPT_DAC6_OVFL_CNT(x)                              (((x) & 0xFF) << 16)
#define BIT_LARK_MCDT_RF_RPT_DAC6_FIFO_MEM_FULL                            BIT(3)
#define BIT_LARK_MCDT_RF_RPT_DAC6_FIFO_MEM_EMPTY                           BIT(2)
#define BIT_LARK_MCDT_RF_RPT_DAC6_FIFO_MEM_AF                              BIT(1)
#define BIT_LARK_MCDT_RF_RPT_DAC6_FIFO_MEM_AE                              BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC6_RO2
 * Register Offset	: 0x0188
 * Description		:
 */

#define BIT_LARK_MCDT_RF_RPT_BUS_DAC6_FIFO_EMPTY_OVFL_INT_RAW              BIT(11)
#define BIT_LARK_MCDT_RF_RPT_BUS_DAC6_FIFO_OVERFLOW_INT_RAW                BIT(10)
#define BIT_LARK_MCDT_RF_RPT_BUS_DAC6_FIFO_FULL_INT_RAW                    BIT(9)
#define BIT_LARK_MCDT_RF_RPT_BUS_DAC6_FIFO_EMPTY_INT_RAW                   BIT(8)
#define BIT_LARK_MCDT_RF_RPT_BUS_DAC6_FIFO_EMPTY_OVFL_INT_MSK              BIT(7)
#define BIT_LARK_MCDT_RF_RPT_BUS_DAC6_FIFO_OVERFLOW_INT_MSK                BIT(6)
#define BIT_LARK_MCDT_RF_RPT_BUS_DAC6_FIFO_FULL_INT_MSK                    BIT(5)
#define BIT_LARK_MCDT_RF_RPT_BUS_DAC6_FIFO_EMPTY_INT_MSK                   BIT(4)
#define BIT_LARK_MCDT_RF_RPT_DAC6_FIFO_AF_INT_RAW                          BIT(1)
#define BIT_LARK_MCDT_RF_RPT_DAC6_FIFO_AE_INT_RAW                          BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC6_RESERVED0
 * Register Offset	: 0x018C
 * Description		:
 */


/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC5_RO0
 * Register Offset	: 0x0190
 * Description		:
 */

#define BIT_LARK_MCDT_RF_RPT_DAC5_FIFO_WADDR(x)                            (((x) & 0xFFF) << 16)
#define BIT_LARK_MCDT_RF_RPT_DAC5_FIFO_RADDR(x)                            (((x) & 0xFFF))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC5_RO1
 * Register Offset	: 0x0194
 * Description		:
 */

#define BIT_LARK_MCDT_RF_RPT_DAC5_END_OVFL_CNT(x)                          (((x) & 0xFF) << 24)
#define BIT_LARK_MCDT_RF_RPT_DAC5_OVFL_CNT(x)                              (((x) & 0xFF) << 16)
#define BIT_LARK_MCDT_RF_RPT_DAC5_FIFO_MEM_FULL                            BIT(3)
#define BIT_LARK_MCDT_RF_RPT_DAC5_FIFO_MEM_EMPTY                           BIT(2)
#define BIT_LARK_MCDT_RF_RPT_DAC5_FIFO_MEM_AF                              BIT(1)
#define BIT_LARK_MCDT_RF_RPT_DAC5_FIFO_MEM_AE                              BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC5_RO2
 * Register Offset	: 0x0198
 * Description		:
 */

#define BIT_LARK_MCDT_RF_RPT_BUS_DAC5_FIFO_EMPTY_OVFL_INT_RAW              BIT(11)
#define BIT_LARK_MCDT_RF_RPT_BUS_DAC5_FIFO_OVERFLOW_INT_RAW                BIT(10)
#define BIT_LARK_MCDT_RF_RPT_BUS_DAC5_FIFO_FULL_INT_RAW                    BIT(9)
#define BIT_LARK_MCDT_RF_RPT_BUS_DAC5_FIFO_EMPTY_INT_RAW                   BIT(8)
#define BIT_LARK_MCDT_RF_RPT_BUS_DAC5_FIFO_EMPTY_OVFL_INT_MSK              BIT(7)
#define BIT_LARK_MCDT_RF_RPT_BUS_DAC5_FIFO_OVERFLOW_INT_MSK                BIT(6)
#define BIT_LARK_MCDT_RF_RPT_BUS_DAC5_FIFO_FULL_INT_MSK                    BIT(5)
#define BIT_LARK_MCDT_RF_RPT_BUS_DAC5_FIFO_EMPTY_INT_MSK                   BIT(4)
#define BIT_LARK_MCDT_RF_RPT_DAC5_FIFO_AF_INT_RAW                          BIT(1)
#define BIT_LARK_MCDT_RF_RPT_DAC5_FIFO_AE_INT_RAW                          BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC5_RESERVED0
 * Register Offset	: 0x019C
 * Description		:
 */


/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC4_RO0
 * Register Offset	: 0x01A0
 * Description		:
 */

#define BIT_LARK_MCDT_RF_RPT_DAC4_FIFO_WADDR(x)                            (((x) & 0xFFF) << 16)
#define BIT_LARK_MCDT_RF_RPT_DAC4_FIFO_RADDR(x)                            (((x) & 0xFFF))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC4_RO1
 * Register Offset	: 0x01A4
 * Description		:
 */

#define BIT_LARK_MCDT_RF_RPT_DAC4_END_OVFL_CNT(x)                          (((x) & 0xFF) << 24)
#define BIT_LARK_MCDT_RF_RPT_DAC4_OVFL_CNT(x)                              (((x) & 0xFF) << 16)
#define BIT_LARK_MCDT_RF_RPT_DAC4_FIFO_MEM_FULL                            BIT(3)
#define BIT_LARK_MCDT_RF_RPT_DAC4_FIFO_MEM_EMPTY                           BIT(2)
#define BIT_LARK_MCDT_RF_RPT_DAC4_FIFO_MEM_AF                              BIT(1)
#define BIT_LARK_MCDT_RF_RPT_DAC4_FIFO_MEM_AE                              BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC4_RO2
 * Register Offset	: 0x01A8
 * Description		:
 */

#define BIT_LARK_MCDT_RF_RPT_BUS_DAC4_FIFO_EMPTY_OVFL_INT_RAW              BIT(11)
#define BIT_LARK_MCDT_RF_RPT_BUS_DAC4_FIFO_OVERFLOW_INT_RAW                BIT(10)
#define BIT_LARK_MCDT_RF_RPT_BUS_DAC4_FIFO_FULL_INT_RAW                    BIT(9)
#define BIT_LARK_MCDT_RF_RPT_BUS_DAC4_FIFO_EMPTY_INT_RAW                   BIT(8)
#define BIT_LARK_MCDT_RF_RPT_BUS_DAC4_FIFO_EMPTY_OVFL_INT_MSK              BIT(7)
#define BIT_LARK_MCDT_RF_RPT_BUS_DAC4_FIFO_OVERFLOW_INT_MSK                BIT(6)
#define BIT_LARK_MCDT_RF_RPT_BUS_DAC4_FIFO_FULL_INT_MSK                    BIT(5)
#define BIT_LARK_MCDT_RF_RPT_BUS_DAC4_FIFO_EMPTY_INT_MSK                   BIT(4)
#define BIT_LARK_MCDT_RF_RPT_DAC4_FIFO_AF_INT_RAW                          BIT(1)
#define BIT_LARK_MCDT_RF_RPT_DAC4_FIFO_AE_INT_RAW                          BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC4_RESERVED0
 * Register Offset	: 0x01AC
 * Description		:
 */


/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC3_RO0
 * Register Offset	: 0x01B0
 * Description		:
 */

#define BIT_LARK_MCDT_RF_RPT_DAC3_FIFO_WADDR(x)                            (((x) & 0xFFF) << 16)
#define BIT_LARK_MCDT_RF_RPT_DAC3_FIFO_RADDR(x)                            (((x) & 0xFFF))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC3_RO1
 * Register Offset	: 0x01B4
 * Description		:
 */

#define BIT_LARK_MCDT_RF_RPT_DAC3_END_OVFL_CNT(x)                          (((x) & 0xFF) << 24)
#define BIT_LARK_MCDT_RF_RPT_DAC3_OVFL_CNT(x)                              (((x) & 0xFF) << 16)
#define BIT_LARK_MCDT_RF_RPT_DAC3_FIFO_MEM_FULL                            BIT(3)
#define BIT_LARK_MCDT_RF_RPT_DAC3_FIFO_MEM_EMPTY                           BIT(2)
#define BIT_LARK_MCDT_RF_RPT_DAC3_FIFO_MEM_AF                              BIT(1)
#define BIT_LARK_MCDT_RF_RPT_DAC3_FIFO_MEM_AE                              BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC3_RO2
 * Register Offset	: 0x01B8
 * Description		:
 */

#define BIT_LARK_MCDT_RF_RPT_BUS_DAC3_FIFO_EMPTY_OVFL_INT_RAW              BIT(11)
#define BIT_LARK_MCDT_RF_RPT_BUS_DAC3_FIFO_OVERFLOW_INT_RAW                BIT(10)
#define BIT_LARK_MCDT_RF_RPT_BUS_DAC3_FIFO_FULL_INT_RAW                    BIT(9)
#define BIT_LARK_MCDT_RF_RPT_BUS_DAC3_FIFO_EMPTY_INT_RAW                   BIT(8)
#define BIT_LARK_MCDT_RF_RPT_BUS_DAC3_FIFO_EMPTY_OVFL_INT_MSK              BIT(7)
#define BIT_LARK_MCDT_RF_RPT_BUS_DAC3_FIFO_OVERFLOW_INT_MSK                BIT(6)
#define BIT_LARK_MCDT_RF_RPT_BUS_DAC3_FIFO_FULL_INT_MSK                    BIT(5)
#define BIT_LARK_MCDT_RF_RPT_BUS_DAC3_FIFO_EMPTY_INT_MSK                   BIT(4)
#define BIT_LARK_MCDT_RF_RPT_DAC3_FIFO_AF_INT_RAW                          BIT(1)
#define BIT_LARK_MCDT_RF_RPT_DAC3_FIFO_AE_INT_RAW                          BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC3_RESERVED0
 * Register Offset	: 0x01BC
 * Description		:
 */


/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC2_RO0
 * Register Offset	: 0x01C0
 * Description		:
 */

#define BIT_LARK_MCDT_RF_RPT_DAC2_FIFO_WADDR(x)                            (((x) & 0xFFF) << 16)
#define BIT_LARK_MCDT_RF_RPT_DAC2_FIFO_RADDR(x)                            (((x) & 0xFFF))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC2_RO1
 * Register Offset	: 0x01C4
 * Description		:
 */

#define BIT_LARK_MCDT_RF_RPT_DAC2_END_OVFL_CNT(x)                          (((x) & 0xFF) << 24)
#define BIT_LARK_MCDT_RF_RPT_DAC2_OVFL_CNT(x)                              (((x) & 0xFF) << 16)
#define BIT_LARK_MCDT_RF_RPT_DAC2_FIFO_MEM_FULL                            BIT(3)
#define BIT_LARK_MCDT_RF_RPT_DAC2_FIFO_MEM_EMPTY                           BIT(2)
#define BIT_LARK_MCDT_RF_RPT_DAC2_FIFO_MEM_AF                              BIT(1)
#define BIT_LARK_MCDT_RF_RPT_DAC2_FIFO_MEM_AE                              BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC2_RO2
 * Register Offset	: 0x01C8
 * Description		:
 */

#define BIT_LARK_MCDT_RF_RPT_BUS_DAC2_FIFO_EMPTY_OVFL_INT_RAW              BIT(11)
#define BIT_LARK_MCDT_RF_RPT_BUS_DAC2_FIFO_OVERFLOW_INT_RAW                BIT(10)
#define BIT_LARK_MCDT_RF_RPT_BUS_DAC2_FIFO_FULL_INT_RAW                    BIT(9)
#define BIT_LARK_MCDT_RF_RPT_BUS_DAC2_FIFO_EMPTY_INT_RAW                   BIT(8)
#define BIT_LARK_MCDT_RF_RPT_BUS_DAC2_FIFO_EMPTY_OVFL_INT_MSK              BIT(7)
#define BIT_LARK_MCDT_RF_RPT_BUS_DAC2_FIFO_OVERFLOW_INT_MSK                BIT(6)
#define BIT_LARK_MCDT_RF_RPT_BUS_DAC2_FIFO_FULL_INT_MSK                    BIT(5)
#define BIT_LARK_MCDT_RF_RPT_BUS_DAC2_FIFO_EMPTY_INT_MSK                   BIT(4)
#define BIT_LARK_MCDT_RF_RPT_DAC2_FIFO_AF_INT_RAW                          BIT(1)
#define BIT_LARK_MCDT_RF_RPT_DAC2_FIFO_AE_INT_RAW                          BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC2_RESERVED0
 * Register Offset	: 0x01CC
 * Description		:
 */


/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC1_RO0
 * Register Offset	: 0x01D0
 * Description		:
 */

#define BIT_LARK_MCDT_RF_RPT_DAC1_FIFO_WADDR(x)                            (((x) & 0xFFF) << 16)
#define BIT_LARK_MCDT_RF_RPT_DAC1_FIFO_RADDR(x)                            (((x) & 0xFFF))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC1_RO1
 * Register Offset	: 0x01D4
 * Description		:
 */

#define BIT_LARK_MCDT_RF_RPT_DAC1_END_OVFL_CNT(x)                          (((x) & 0xFF) << 24)
#define BIT_LARK_MCDT_RF_RPT_DAC1_OVFL_CNT(x)                              (((x) & 0xFF) << 16)
#define BIT_LARK_MCDT_RF_RPT_DAC1_FIFO_MEM_FULL                            BIT(3)
#define BIT_LARK_MCDT_RF_RPT_DAC1_FIFO_MEM_EMPTY                           BIT(2)
#define BIT_LARK_MCDT_RF_RPT_DAC1_FIFO_MEM_AF                              BIT(1)
#define BIT_LARK_MCDT_RF_RPT_DAC1_FIFO_MEM_AE                              BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC1_RO2
 * Register Offset	: 0x01D8
 * Description		:
 */

#define BIT_LARK_MCDT_RF_RPT_BUS_DAC1_FIFO_EMPTY_OVFL_INT_RAW              BIT(11)
#define BIT_LARK_MCDT_RF_RPT_BUS_DAC1_FIFO_OVERFLOW_INT_RAW                BIT(10)
#define BIT_LARK_MCDT_RF_RPT_BUS_DAC1_FIFO_FULL_INT_RAW                    BIT(9)
#define BIT_LARK_MCDT_RF_RPT_BUS_DAC1_FIFO_EMPTY_INT_RAW                   BIT(8)
#define BIT_LARK_MCDT_RF_RPT_BUS_DAC1_FIFO_EMPTY_OVFL_INT_MSK              BIT(7)
#define BIT_LARK_MCDT_RF_RPT_BUS_DAC1_FIFO_OVERFLOW_INT_MSK                BIT(6)
#define BIT_LARK_MCDT_RF_RPT_BUS_DAC1_FIFO_FULL_INT_MSK                    BIT(5)
#define BIT_LARK_MCDT_RF_RPT_BUS_DAC1_FIFO_EMPTY_INT_MSK                   BIT(4)
#define BIT_LARK_MCDT_RF_RPT_DAC1_FIFO_AF_INT_RAW                          BIT(1)
#define BIT_LARK_MCDT_RF_RPT_DAC1_FIFO_AE_INT_RAW                          BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC1_RESERVED0
 * Register Offset	: 0x01DC
 * Description		:
 */


/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC0_RO0
 * Register Offset	: 0x01E0
 * Description		:
 */

#define BIT_LARK_MCDT_RF_RPT_DAC0_FIFO_WADDR(x)                            (((x) & 0xFFF) << 16)
#define BIT_LARK_MCDT_RF_RPT_DAC0_FIFO_RADDR(x)                            (((x) & 0xFFF))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC0_RO1
 * Register Offset	: 0x01E4
 * Description		:
 */

#define BIT_LARK_MCDT_RF_RPT_DAC0_END_OVFL_CNT(x)                          (((x) & 0xFF) << 24)
#define BIT_LARK_MCDT_RF_RPT_DAC0_OVFL_CNT(x)                              (((x) & 0xFF) << 16)
#define BIT_LARK_MCDT_RF_RPT_DAC0_FIFO_MEM_FULL                            BIT(3)
#define BIT_LARK_MCDT_RF_RPT_DAC0_FIFO_MEM_EMPTY                           BIT(2)
#define BIT_LARK_MCDT_RF_RPT_DAC0_FIFO_MEM_AF                              BIT(1)
#define BIT_LARK_MCDT_RF_RPT_DAC0_FIFO_MEM_AE                              BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC0_RO2
 * Register Offset	: 0x01E8
 * Description		:
 */

#define BIT_LARK_MCDT_RF_RPT_BUS_DAC0_FIFO_EMPTY_OVFL_INT_RAW              BIT(11)
#define BIT_LARK_MCDT_RF_RPT_BUS_DAC0_FIFO_OVERFLOW_INT_RAW                BIT(10)
#define BIT_LARK_MCDT_RF_RPT_BUS_DAC0_FIFO_FULL_INT_RAW                    BIT(9)
#define BIT_LARK_MCDT_RF_RPT_BUS_DAC0_FIFO_EMPTY_INT_RAW                   BIT(8)
#define BIT_LARK_MCDT_RF_RPT_BUS_DAC0_FIFO_EMPTY_OVFL_INT_MSK              BIT(7)
#define BIT_LARK_MCDT_RF_RPT_BUS_DAC0_FIFO_OVERFLOW_INT_MSK                BIT(6)
#define BIT_LARK_MCDT_RF_RPT_BUS_DAC0_FIFO_FULL_INT_MSK                    BIT(5)
#define BIT_LARK_MCDT_RF_RPT_BUS_DAC0_FIFO_EMPTY_INT_MSK                   BIT(4)
#define BIT_LARK_MCDT_RF_RPT_DAC0_FIFO_AF_INT_RAW                          BIT(1)
#define BIT_LARK_MCDT_RF_RPT_DAC0_FIFO_AE_INT_RAW                          BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_DAC0_RESERVED0
 * Register Offset	: 0x01EC
 * Description		:
 */


/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC7_RO0
 * Register Offset	: 0x01F0
 * Description		:
 */

#define BIT_LARK_MCDT_RF_RPT_ADC7_FIFO_WADDR(x)                            (((x) & 0xFFF) << 16)
#define BIT_LARK_MCDT_RF_RPT_ADC7_FIFO_RADDR(x)                            (((x) & 0xFFF))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC7_RO1
 * Register Offset	: 0x01F4
 * Description		:
 */

#define BIT_LARK_MCDT_RF_RPT_ADC7_END_OVFL_CNT(x)                          (((x) & 0xFF) << 24)
#define BIT_LARK_MCDT_RF_RPT_ADC7_OVFL_CNT(x)                              (((x) & 0xFF) << 16)
#define BIT_LARK_MCDT_RF_RPT_ADC7_FIFO_MEM_FULL                            BIT(3)
#define BIT_LARK_MCDT_RF_RPT_ADC7_FIFO_MEM_EMPTY                           BIT(2)
#define BIT_LARK_MCDT_RF_RPT_ADC7_FIFO_MEM_AF                              BIT(1)
#define BIT_LARK_MCDT_RF_RPT_ADC7_FIFO_MEM_AE                              BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC7_RO2
 * Register Offset	: 0x01F8
 * Description		:
 */

#define BIT_LARK_MCDT_RF_RPT_BUS_ADC7_FIFO_EMPTY_OVFL_INT_RAW              BIT(11)
#define BIT_LARK_MCDT_RF_RPT_BUS_ADC7_FIFO_OVERFLOW_INT_RAW                BIT(10)
#define BIT_LARK_MCDT_RF_RPT_BUS_ADC7_FIFO_FULL_INT_RAW                    BIT(9)
#define BIT_LARK_MCDT_RF_RPT_BUS_ADC7_FIFO_EMPTY_INT_RAW                   BIT(8)
#define BIT_LARK_MCDT_RF_RPT_BUS_ADC7_FIFO_EMPTY_OVFL_INT_MSK              BIT(7)
#define BIT_LARK_MCDT_RF_RPT_BUS_ADC7_FIFO_OVERFLOW_INT_MSK                BIT(6)
#define BIT_LARK_MCDT_RF_RPT_BUS_ADC7_FIFO_FULL_INT_MSK                    BIT(5)
#define BIT_LARK_MCDT_RF_RPT_BUS_ADC7_FIFO_EMPTY_INT_MSK                   BIT(4)
#define BIT_LARK_MCDT_RF_RPT_ADC7_FIFO_AF_INT_RAW                          BIT(1)
#define BIT_LARK_MCDT_RF_RPT_ADC7_FIFO_AE_INT_RAW                          BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC7_RESERVED0
 * Register Offset	: 0x01FC
 * Description		:
 */


/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC6_RO0
 * Register Offset	: 0x0200
 * Description		:
 */

#define BIT_LARK_MCDT_RF_RPT_ADC6_FIFO_WADDR(x)                            (((x) & 0xFFF) << 16)
#define BIT_LARK_MCDT_RF_RPT_ADC6_FIFO_RADDR(x)                            (((x) & 0xFFF))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC6_RO1
 * Register Offset	: 0x0204
 * Description		:
 */

#define BIT_LARK_MCDT_RF_RPT_ADC6_END_OVFL_CNT(x)                          (((x) & 0xFF) << 24)
#define BIT_LARK_MCDT_RF_RPT_ADC6_OVFL_CNT(x)                              (((x) & 0xFF) << 16)
#define BIT_LARK_MCDT_RF_RPT_ADC6_FIFO_MEM_FULL                            BIT(3)
#define BIT_LARK_MCDT_RF_RPT_ADC6_FIFO_MEM_EMPTY                           BIT(2)
#define BIT_LARK_MCDT_RF_RPT_ADC6_FIFO_MEM_AF                              BIT(1)
#define BIT_LARK_MCDT_RF_RPT_ADC6_FIFO_MEM_AE                              BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC6_RO2
 * Register Offset	: 0x0208
 * Description		:
 */

#define BIT_LARK_MCDT_RF_RPT_BUS_ADC6_FIFO_EMPTY_OVFL_INT_RAW              BIT(11)
#define BIT_LARK_MCDT_RF_RPT_BUS_ADC6_FIFO_OVERFLOW_INT_RAW                BIT(10)
#define BIT_LARK_MCDT_RF_RPT_BUS_ADC6_FIFO_FULL_INT_RAW                    BIT(9)
#define BIT_LARK_MCDT_RF_RPT_BUS_ADC6_FIFO_EMPTY_INT_RAW                   BIT(8)
#define BIT_LARK_MCDT_RF_RPT_BUS_ADC6_FIFO_EMPTY_OVFL_INT_MSK              BIT(7)
#define BIT_LARK_MCDT_RF_RPT_BUS_ADC6_FIFO_OVERFLOW_INT_MSK                BIT(6)
#define BIT_LARK_MCDT_RF_RPT_BUS_ADC6_FIFO_FULL_INT_MSK                    BIT(5)
#define BIT_LARK_MCDT_RF_RPT_BUS_ADC6_FIFO_EMPTY_INT_MSK                   BIT(4)
#define BIT_LARK_MCDT_RF_RPT_ADC6_FIFO_AF_INT_RAW                          BIT(1)
#define BIT_LARK_MCDT_RF_RPT_ADC6_FIFO_AE_INT_RAW                          BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC6_RESERVED0
 * Register Offset	: 0x020C
 * Description		:
 */


/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC5_RO0
 * Register Offset	: 0x0210
 * Description		:
 */

#define BIT_LARK_MCDT_RF_RPT_ADC5_FIFO_WADDR(x)                            (((x) & 0xFFF) << 16)
#define BIT_LARK_MCDT_RF_RPT_ADC5_FIFO_RADDR(x)                            (((x) & 0xFFF))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC5_RO1
 * Register Offset	: 0x0214
 * Description		:
 */

#define BIT_LARK_MCDT_RF_RPT_ADC5_END_OVFL_CNT(x)                          (((x) & 0xFF) << 24)
#define BIT_LARK_MCDT_RF_RPT_ADC5_OVFL_CNT(x)                              (((x) & 0xFF) << 16)
#define BIT_LARK_MCDT_RF_RPT_ADC5_FIFO_MEM_FULL                            BIT(3)
#define BIT_LARK_MCDT_RF_RPT_ADC5_FIFO_MEM_EMPTY                           BIT(2)
#define BIT_LARK_MCDT_RF_RPT_ADC5_FIFO_MEM_AF                              BIT(1)
#define BIT_LARK_MCDT_RF_RPT_ADC5_FIFO_MEM_AE                              BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC5_RO2
 * Register Offset	: 0x0218
 * Description		:
 */

#define BIT_LARK_MCDT_RF_RPT_BUS_ADC5_FIFO_EMPTY_OVFL_INT_RAW              BIT(11)
#define BIT_LARK_MCDT_RF_RPT_BUS_ADC5_FIFO_OVERFLOW_INT_RAW                BIT(10)
#define BIT_LARK_MCDT_RF_RPT_BUS_ADC5_FIFO_FULL_INT_RAW                    BIT(9)
#define BIT_LARK_MCDT_RF_RPT_BUS_ADC5_FIFO_EMPTY_INT_RAW                   BIT(8)
#define BIT_LARK_MCDT_RF_RPT_BUS_ADC5_FIFO_EMPTY_OVFL_INT_MSK              BIT(7)
#define BIT_LARK_MCDT_RF_RPT_BUS_ADC5_FIFO_OVERFLOW_INT_MSK                BIT(6)
#define BIT_LARK_MCDT_RF_RPT_BUS_ADC5_FIFO_FULL_INT_MSK                    BIT(5)
#define BIT_LARK_MCDT_RF_RPT_BUS_ADC5_FIFO_EMPTY_INT_MSK                   BIT(4)
#define BIT_LARK_MCDT_RF_RPT_ADC5_FIFO_AF_INT_RAW                          BIT(1)
#define BIT_LARK_MCDT_RF_RPT_ADC5_FIFO_AE_INT_RAW                          BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC5_RESERVED0
 * Register Offset	: 0x021C
 * Description		:
 */


/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC4_RO0
 * Register Offset	: 0x0220
 * Description		:
 */

#define BIT_LARK_MCDT_RF_RPT_ADC4_FIFO_WADDR(x)                            (((x) & 0xFFF) << 16)
#define BIT_LARK_MCDT_RF_RPT_ADC4_FIFO_RADDR(x)                            (((x) & 0xFFF))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC4_RO1
 * Register Offset	: 0x0224
 * Description		:
 */

#define BIT_LARK_MCDT_RF_RPT_ADC4_END_OVFL_CNT(x)                          (((x) & 0xFF) << 24)
#define BIT_LARK_MCDT_RF_RPT_ADC4_OVFL_CNT(x)                              (((x) & 0xFF) << 16)
#define BIT_LARK_MCDT_RF_RPT_ADC4_FIFO_MEM_FULL                            BIT(3)
#define BIT_LARK_MCDT_RF_RPT_ADC4_FIFO_MEM_EMPTY                           BIT(2)
#define BIT_LARK_MCDT_RF_RPT_ADC4_FIFO_MEM_AF                              BIT(1)
#define BIT_LARK_MCDT_RF_RPT_ADC4_FIFO_MEM_AE                              BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC4_RO2
 * Register Offset	: 0x0228
 * Description		:
 */

#define BIT_LARK_MCDT_RF_RPT_BUS_ADC4_FIFO_EMPTY_OVFL_INT_RAW              BIT(11)
#define BIT_LARK_MCDT_RF_RPT_BUS_ADC4_FIFO_OVERFLOW_INT_RAW                BIT(10)
#define BIT_LARK_MCDT_RF_RPT_BUS_ADC4_FIFO_FULL_INT_RAW                    BIT(9)
#define BIT_LARK_MCDT_RF_RPT_BUS_ADC4_FIFO_EMPTY_INT_RAW                   BIT(8)
#define BIT_LARK_MCDT_RF_RPT_BUS_ADC4_FIFO_EMPTY_OVFL_INT_MSK              BIT(7)
#define BIT_LARK_MCDT_RF_RPT_BUS_ADC4_FIFO_OVERFLOW_INT_MSK                BIT(6)
#define BIT_LARK_MCDT_RF_RPT_BUS_ADC4_FIFO_FULL_INT_MSK                    BIT(5)
#define BIT_LARK_MCDT_RF_RPT_BUS_ADC4_FIFO_EMPTY_INT_MSK                   BIT(4)
#define BIT_LARK_MCDT_RF_RPT_ADC4_FIFO_AF_INT_RAW                          BIT(1)
#define BIT_LARK_MCDT_RF_RPT_ADC4_FIFO_AE_INT_RAW                          BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC4_RESERVED0
 * Register Offset	: 0x022C
 * Description		:
 */


/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC3_RO0
 * Register Offset	: 0x0230
 * Description		:
 */

#define BIT_LARK_MCDT_RF_RPT_ADC3_FIFO_WADDR(x)                            (((x) & 0xFFF) << 16)
#define BIT_LARK_MCDT_RF_RPT_ADC3_FIFO_RADDR(x)                            (((x) & 0xFFF))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC3_RO1
 * Register Offset	: 0x0234
 * Description		:
 */

#define BIT_LARK_MCDT_RF_RPT_ADC3_END_OVFL_CNT(x)                          (((x) & 0xFF) << 24)
#define BIT_LARK_MCDT_RF_RPT_ADC3_OVFL_CNT(x)                              (((x) & 0xFF) << 16)
#define BIT_LARK_MCDT_RF_RPT_ADC3_FIFO_MEM_FULL                            BIT(3)
#define BIT_LARK_MCDT_RF_RPT_ADC3_FIFO_MEM_EMPTY                           BIT(2)
#define BIT_LARK_MCDT_RF_RPT_ADC3_FIFO_MEM_AF                              BIT(1)
#define BIT_LARK_MCDT_RF_RPT_ADC3_FIFO_MEM_AE                              BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC3_RO2
 * Register Offset	: 0x0238
 * Description		:
 */

#define BIT_LARK_MCDT_RF_RPT_BUS_ADC3_FIFO_EMPTY_OVFL_INT_RAW              BIT(11)
#define BIT_LARK_MCDT_RF_RPT_BUS_ADC3_FIFO_OVERFLOW_INT_RAW                BIT(10)
#define BIT_LARK_MCDT_RF_RPT_BUS_ADC3_FIFO_FULL_INT_RAW                    BIT(9)
#define BIT_LARK_MCDT_RF_RPT_BUS_ADC3_FIFO_EMPTY_INT_RAW                   BIT(8)
#define BIT_LARK_MCDT_RF_RPT_BUS_ADC3_FIFO_EMPTY_OVFL_INT_MSK              BIT(7)
#define BIT_LARK_MCDT_RF_RPT_BUS_ADC3_FIFO_OVERFLOW_INT_MSK                BIT(6)
#define BIT_LARK_MCDT_RF_RPT_BUS_ADC3_FIFO_FULL_INT_MSK                    BIT(5)
#define BIT_LARK_MCDT_RF_RPT_BUS_ADC3_FIFO_EMPTY_INT_MSK                   BIT(4)
#define BIT_LARK_MCDT_RF_RPT_ADC3_FIFO_AF_INT_RAW                          BIT(1)
#define BIT_LARK_MCDT_RF_RPT_ADC3_FIFO_AE_INT_RAW                          BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC3_RESERVED0
 * Register Offset	: 0x023C
 * Description		:
 */


/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC2_RO0
 * Register Offset	: 0x0240
 * Description		:
 */

#define BIT_LARK_MCDT_RF_RPT_ADC2_FIFO_WADDR(x)                            (((x) & 0xFFF) << 16)
#define BIT_LARK_MCDT_RF_RPT_ADC2_FIFO_RADDR(x)                            (((x) & 0xFFF))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC2_RO1
 * Register Offset	: 0x0244
 * Description		:
 */

#define BIT_LARK_MCDT_RF_RPT_ADC2_END_OVFL_CNT(x)                          (((x) & 0xFF) << 24)
#define BIT_LARK_MCDT_RF_RPT_ADC2_OVFL_CNT(x)                              (((x) & 0xFF) << 16)
#define BIT_LARK_MCDT_RF_RPT_ADC2_FIFO_MEM_FULL                            BIT(3)
#define BIT_LARK_MCDT_RF_RPT_ADC2_FIFO_MEM_EMPTY                           BIT(2)
#define BIT_LARK_MCDT_RF_RPT_ADC2_FIFO_MEM_AF                              BIT(1)
#define BIT_LARK_MCDT_RF_RPT_ADC2_FIFO_MEM_AE                              BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC2_RO2
 * Register Offset	: 0x0248
 * Description		:
 */

#define BIT_LARK_MCDT_RF_RPT_BUS_ADC2_FIFO_EMPTY_OVFL_INT_RAW              BIT(11)
#define BIT_LARK_MCDT_RF_RPT_BUS_ADC2_FIFO_OVERFLOW_INT_RAW                BIT(10)
#define BIT_LARK_MCDT_RF_RPT_BUS_ADC2_FIFO_FULL_INT_RAW                    BIT(9)
#define BIT_LARK_MCDT_RF_RPT_BUS_ADC2_FIFO_EMPTY_INT_RAW                   BIT(8)
#define BIT_LARK_MCDT_RF_RPT_BUS_ADC2_FIFO_EMPTY_OVFL_INT_MSK              BIT(7)
#define BIT_LARK_MCDT_RF_RPT_BUS_ADC2_FIFO_OVERFLOW_INT_MSK                BIT(6)
#define BIT_LARK_MCDT_RF_RPT_BUS_ADC2_FIFO_FULL_INT_MSK                    BIT(5)
#define BIT_LARK_MCDT_RF_RPT_BUS_ADC2_FIFO_EMPTY_INT_MSK                   BIT(4)
#define BIT_LARK_MCDT_RF_RPT_ADC2_FIFO_AF_INT_RAW                          BIT(1)
#define BIT_LARK_MCDT_RF_RPT_ADC2_FIFO_AE_INT_RAW                          BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC2_RESERVED0
 * Register Offset	: 0x024C
 * Description		:
 */


/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC1_RO0
 * Register Offset	: 0x0250
 * Description		:
 */

#define BIT_LARK_MCDT_RF_RPT_ADC1_FIFO_WADDR(x)                            (((x) & 0xFFF) << 16)
#define BIT_LARK_MCDT_RF_RPT_ADC1_FIFO_RADDR(x)                            (((x) & 0xFFF))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC1_RO1
 * Register Offset	: 0x0254
 * Description		:
 */

#define BIT_LARK_MCDT_RF_RPT_ADC1_END_OVFL_CNT(x)                          (((x) & 0xFF) << 24)
#define BIT_LARK_MCDT_RF_RPT_ADC1_OVFL_CNT(x)                              (((x) & 0xFF) << 16)
#define BIT_LARK_MCDT_RF_RPT_ADC1_FIFO_MEM_FULL                            BIT(3)
#define BIT_LARK_MCDT_RF_RPT_ADC1_FIFO_MEM_EMPTY                           BIT(2)
#define BIT_LARK_MCDT_RF_RPT_ADC1_FIFO_MEM_AF                              BIT(1)
#define BIT_LARK_MCDT_RF_RPT_ADC1_FIFO_MEM_AE                              BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC1_RO2
 * Register Offset	: 0x0258
 * Description		:
 */

#define BIT_LARK_MCDT_RF_RPT_BUS_ADC1_FIFO_EMPTY_OVFL_INT_RAW              BIT(11)
#define BIT_LARK_MCDT_RF_RPT_BUS_ADC1_FIFO_OVERFLOW_INT_RAW                BIT(10)
#define BIT_LARK_MCDT_RF_RPT_BUS_ADC1_FIFO_FULL_INT_RAW                    BIT(9)
#define BIT_LARK_MCDT_RF_RPT_BUS_ADC1_FIFO_EMPTY_INT_RAW                   BIT(8)
#define BIT_LARK_MCDT_RF_RPT_BUS_ADC1_FIFO_EMPTY_OVFL_INT_MSK              BIT(7)
#define BIT_LARK_MCDT_RF_RPT_BUS_ADC1_FIFO_OVERFLOW_INT_MSK                BIT(6)
#define BIT_LARK_MCDT_RF_RPT_BUS_ADC1_FIFO_FULL_INT_MSK                    BIT(5)
#define BIT_LARK_MCDT_RF_RPT_BUS_ADC1_FIFO_EMPTY_INT_MSK                   BIT(4)
#define BIT_LARK_MCDT_RF_RPT_ADC1_FIFO_AF_INT_RAW                          BIT(1)
#define BIT_LARK_MCDT_RF_RPT_ADC1_FIFO_AE_INT_RAW                          BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC1_RESERVED0
 * Register Offset	: 0x025C
 * Description		:
 */


/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC0_RO0
 * Register Offset	: 0x0260
 * Description		:
 */

#define BIT_LARK_MCDT_RF_RPT_ADC0_FIFO_WADDR(x)                            (((x) & 0xFFF) << 16)
#define BIT_LARK_MCDT_RF_RPT_ADC0_FIFO_RADDR(x)                            (((x) & 0xFFF))

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC0_RO1
 * Register Offset	: 0x0264
 * Description		:
 */

#define BIT_LARK_MCDT_RF_RPT_ADC0_END_OVFL_CNT(x)                          (((x) & 0xFF) << 24)
#define BIT_LARK_MCDT_RF_RPT_ADC0_OVFL_CNT(x)                              (((x) & 0xFF) << 16)
#define BIT_LARK_MCDT_RF_RPT_ADC0_FIFO_MEM_FULL                            BIT(3)
#define BIT_LARK_MCDT_RF_RPT_ADC0_FIFO_MEM_EMPTY                           BIT(2)
#define BIT_LARK_MCDT_RF_RPT_ADC0_FIFO_MEM_AF                              BIT(1)
#define BIT_LARK_MCDT_RF_RPT_ADC0_FIFO_MEM_AE                              BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_ADC0_RO2
 * Register Offset	: 0x0268
 * Description		:
 */

#define BIT_LARK_MCDT_RF_RPT_BUS_ADC0_FIFO_EMPTY_OVFL_INT_RAW              BIT(11)
#define BIT_LARK_MCDT_RF_RPT_BUS_ADC0_FIFO_OVERFLOW_INT_RAW                BIT(10)
#define BIT_LARK_MCDT_RF_RPT_BUS_ADC0_FIFO_FULL_INT_RAW                    BIT(9)
#define BIT_LARK_MCDT_RF_RPT_BUS_ADC0_FIFO_EMPTY_INT_RAW                   BIT(8)
#define BIT_LARK_MCDT_RF_RPT_BUS_ADC0_FIFO_EMPTY_OVFL_INT_MSK              BIT(7)
#define BIT_LARK_MCDT_RF_RPT_BUS_ADC0_FIFO_OVERFLOW_INT_MSK                BIT(6)
#define BIT_LARK_MCDT_RF_RPT_BUS_ADC0_FIFO_FULL_INT_MSK                    BIT(5)
#define BIT_LARK_MCDT_RF_RPT_BUS_ADC0_FIFO_EMPTY_INT_MSK                   BIT(4)
#define BIT_LARK_MCDT_RF_RPT_ADC0_FIFO_AF_INT_RAW                          BIT(1)
#define BIT_LARK_MCDT_RF_RPT_ADC0_FIFO_AE_INT_RAW                          BIT(0)

/*
 * Register Name	: REG_LARK_MCDT_RF_MCDT_SRC_STS
 * Register Offset	: 0x026C
 * Description		:
 */

#define BIT_LARK_MCDT_RF_RPT_MCDT_ACTIVE                                   BIT(8)
#define BIT_LARK_MCDT_RF_RPT_SRC1_SRC2AHBM_CALC_BUSY                       BIT(6)
#define BIT_LARK_MCDT_RF_RPT_SRC1_SRC2AHBM_CALC_DONE                       BIT(5)
#define BIT_LARK_MCDT_RF_RPT_SRC1_DATA_CALC_STOP                           BIT(4)
#define BIT_LARK_MCDT_RF_RPT_SRC0_SRC2AHBM_CALC_BUSY                       BIT(2)
#define BIT_LARK_MCDT_RF_RPT_SRC0_SRC2AHBM_CALC_DONE                       BIT(1)
#define BIT_LARK_MCDT_RF_RPT_SRC0_DATA_CALC_STOP                           BIT(0)


#endif // _MCDT_LARK_CTL_REG_R1P0_H
