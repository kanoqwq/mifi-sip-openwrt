/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (C) 2015 Spreadtrum Communications Inc.
 *
 * This file is dual-licensed: you can use it either under the terms
 * of the GPL or the X11 license, at your option. Note that this dual
 * licensing only applies to this file, and not this project as a
 * whole.
 *
 */


#ifndef _AUD_TOPA_RF_REG_H
#define _AUD_TOPA_RF_REG_H

#define CTL_BASE_AUD_TOPA_RF  (CTL_BASE_AUD_CFGA_RF - 0x1000 + 0x100)

//3_in_1
#define AUD_CFGA_AUD_IFA_CFG0                    (CTL_BASE_AUD_TOPA_RF + 0x0000)
#define AUD_CFGA_AUD_IFA_CFG1                    (CTL_BASE_AUD_TOPA_RF + 0x0004)
#define AUD_CFGA_AUD_IFA_CFG2                    (CTL_BASE_AUD_TOPA_RF + 0x0008)
#define AUD_CFGA_AUD_IFA_CFG3                    (CTL_BASE_AUD_TOPA_RF + 0x000C)
#define AUD_CFGA_AUD_DAC_CFG0                    (CTL_BASE_AUD_TOPA_RF + 0x0010)
#define AUD_CFGA_AUD_DAC_CFG1                    (CTL_BASE_AUD_TOPA_RF + 0x0014)
#define AUD_CFGA_AUD_DAC_CFG2                    (CTL_BASE_AUD_TOPA_RF + 0x0018)
#define AUD_CFGA_AUD_DAC_CFG3                    (CTL_BASE_AUD_TOPA_RF + 0x001C)
#define AUD_CFGA_AUD_ET0                         (CTL_BASE_AUD_TOPA_RF + 0x0020)
#define AUD_CFGA_AUD_ET1                         (CTL_BASE_AUD_TOPA_RF + 0x0024)
#define AUD_CFGA_AUD_ET2                         (CTL_BASE_AUD_TOPA_RF + 0x0028)
#define AUD_CFGA_AUD_ET3                         (CTL_BASE_AUD_TOPA_RF + 0x002C)
#define AUD_CFGA_AUD_ADC_CFG0                    (CTL_BASE_AUD_TOPA_RF + 0x0030)
#define AUD_CFGA_AUD_ADC_CFG1                    (CTL_BASE_AUD_TOPA_RF + 0x0034)
#define AUD_CFGA_AUD_ADC_CFG2                    (CTL_BASE_AUD_TOPA_RF + 0x0038)
#define AUD_CFGA_AUD_ADC_CFG3                    (CTL_BASE_AUD_TOPA_RF + 0x003C)
#define AUD_CFGA_AUD_VTS_CFG0                    (CTL_BASE_AUD_TOPA_RF + 0x0040)
#define AUD_CFGA_AUD_VTS_CFG1                    (CTL_BASE_AUD_TOPA_RF + 0x0044)
#define AUD_CFGA_AUD_VTS_CFG2                    (CTL_BASE_AUD_TOPA_RF + 0x0048)
#define AUD_CFGA_AUD_VTS_CFG3                    (CTL_BASE_AUD_TOPA_RF + 0x004C)
#define AUD_CFGA_AUD_DBG_CFG0                    (CTL_BASE_AUD_TOPA_RF + 0x0050)
#define AUD_CFGA_AUD_DBG_CFG1                    (CTL_BASE_AUD_TOPA_RF + 0x0054)
#define AUD_CFGA_AUD_DBG_CFG2                    (CTL_BASE_AUD_TOPA_RF + 0x0058)
#define AUD_CFGA_AUD_DBG_CFG3                    (CTL_BASE_AUD_TOPA_RF + 0x005C)
#define AUD_CFGA_AUD_STS0                        (CTL_BASE_AUD_TOPA_RF + 0x0060)
#define AUD_CFGA_AUD_STS1                        (CTL_BASE_AUD_TOPA_RF + 0x0064)
#define AUD_CFGA_AUD_STS2                        (CTL_BASE_AUD_TOPA_RF + 0x0068)
#define AUD_CFGA_AUD_STS3                        (CTL_BASE_AUD_TOPA_RF + 0x006C)

/*---------------------------------------------------------------------------
 * Register Name  :AUD_CFGA_AUD_IFA_CFG0
 * Register Offset:0x0000
 * Description    :
 */

#define BIT_RG_CLK_AUD_SOFT_RST                       BIT(4)
#define BIT_RG_IFA_EN                                 BIT(0)

/*---------------------------------------------------------------------------
 * Register Name  :AUD_CFGA_AUD_IFA_CFG1
 * Register Offset:0x0004
 * Description    :
 */

/*---------------------------------------------------------------------------
 * Register Name  :AUD_CFGA_AUD_IFA_CFG2
 * Register Offset:0x0008
 * Description    :
 */

/*---------------------------------------------------------------------------
 * Register Name  :AUD_CFGA_AUD_IFA_CFG3
 * Register Offset:0x000C
 * Description    :
 */

/*---------------------------------------------------------------------------
 * Register Name  :AUD_CFGA_AUD_DAC_CFG0
 * Register Offset:0x0010
 * Description    :
 */

#define BIT_RG_CLK_DAC_SOFT_RST                      BIT(12)
#define BIT_RG_DAC_HPR_EN                            BIT(8)
#define BIT_RG_DAC_HPL_EN                            BIT(4)
#define BIT_RG_DAC_SPK_EN                            BIT(0)

#define BIT_RG_DAC_HPR_EN_S                          8
#define BIT_RG_DAC_HPL_EN_S                          4
#define BIT_RG_DAC_SPK_EN_S                          0

/*---------------------------------------------------------------------------
 * Register Name  :AUD_CFGA_AUD_DAC_CFG1
 * Register Offset:0x0014
 * Description    :
 */

#define BIT_RG_AUD_DAC_MODE(X)                       (((X) & 0x3) << 12)
#define BIT_RG_AUD_DA2_PATH_DATA_SEL                 BIT(8)
#define BIT_RG_AUD_DA1_PATH_DATA_SEL                 BIT(4)
#define BIT_RG_AUD_DA0_PATH_DATA_SEL                 BIT(0)

/*---------------------------------------------------------------------------
 * Register Name  :AUD_CFGA_AUD_DAC_CFG2
 * Register Offset:0x0018
 * Description    :
 */

#define BIT_RG_AUD_DASR_SEL(X)                       (((X) & 0x3) << 8)
#define BIT_RG_AUD_DASL_SEL(X)                       (((X) & 0x3) << 4)
#define BIT_RG_AUD_DAHP_LR_SEL(X)                    ((X) & 0x3)

/*---------------------------------------------------------------------------
 * Register Name  :AUD_CFGA_AUD_DAC_CFG3
 * Register Offset:0x001C
 * Description    :
 */

#define BIT_RG_DNS_DLY_SEL(X)                        (((X) & 0x3) << 8)
#define BIT_RG_DAC2_DEM_BYPASS                       BIT(4)
#define BIT_RG_DAC01_DEM_BYPASS                      BIT(0)

/*---------------------------------------------------------------------------
 * Register Name  :AUD_CFGA_AUD_ET0
 * Register Offset:0x0020
 * Description    :
 */

#define BIT_RG_AUD_CP_V_AUTO                         BIT(14)
#define BIT_RG_AUD_CP_VIN_S                          BIT(12)
#define BIT_RG_AUD_ET_MAX_SEL(X)                     (((X) & 0x7) << 8)
#define BIT_RG_AUD_DALR_ET_EN                        BIT(4)
#define BIT_RG_AUD_DAS_ET_EN                         BIT(0)

/*---------------------------------------------------------------------------
 * Register Name  :AUD_CFGA_AUD_ET1
 * Register Offset:0x0024
 * Description    :
 */

#define BIT_RG_AUD_DALR_DC(X)                        (((X) & 0x7F) << 8)
#define BIT_RG_AUD_DAS_DC(X)                         ((X) & 0x7F)

/*---------------------------------------------------------------------------
 * Register Name  :AUD_CFGA_AUD_ET2
 * Register Offset:0x0028
 * Description    :
 */

#define BIT_RG_AUD_ET_HOLD_MS(X)                     ((X) & 0xFFFF)

/*---------------------------------------------------------------------------
 * Register Name  :AUD_CFGA_AUD_ET3
 * Register Offset:0x002C
 * Description    :
 */

#define BIT_RG_AUD_ET_MAX_SET(X)                     (((X) & 0x7F) << 8)
#define BIT_RG_AUD_ET_VTRIG(X)                       ((X) & 0x7F)

/*---------------------------------------------------------------------------
 * Register Name  :AUD_CFGA_AUD_ADC_CFG0
 * Register Offset:0x0030
 * Description    :
 */

#define BIT_RG_CLK_ADC_SOFT_RST                       BIT(12)
#define BIT_RG_ADC2_EN                                BIT(8)
#define BIT_RG_ADC1_EN                                BIT(4)
#define BIT_RG_ADC0_EN                                BIT(0)

#define BIT_RG_ADC2_EN_S                              8
#define BIT_RG_ADC1_EN_S                              4
#define BIT_RG_ADC0_EN_S                              0

/*---------------------------------------------------------------------------
 * Register Name  :AUD_CFGA_AUD_ADC_CFG1
 * Register Offset:0x0034
 * Description    :
 */

#define BIT_RG_IFA_AD2_DATA_SEL(X)                    (((X) & 0x3) << 8)
#define BIT_RG_IFA_AD1_DATA_SEL(X)                    (((X) & 0x3) << 4)
#define BIT_RG_IFA_AD0_DATA_SEL(X)                    ((X) & 0x3)

#define ADC_SEL_MIC1 0x0
#define ADC_SEL_MIC2 0x1
#define ADC_SEL_MIC3 0x2

/*---------------------------------------------------------------------------
 * Register Name  :AUD_CFGA_AUD_ADC_CFG2
 * Register Offset:0x0038
 * Description    :
 */

#define BIT_RG_AUD_IV_SENSE_SWITCH_SEL                BIT(8)
#define BIT_RG_ADC_I_SENSE_EN                         BIT(4)
#define BIT_RG_ADC_V_SENSE_EN                         BIT(0)

/*---------------------------------------------------------------------------
 * Register Name  :AUD_CFGA_AUD_ADC_CFG3
 * Register Offset:0x003C
 * Description    :
 */

/*---------------------------------------------------------------------------
 * Register Name  :AUD_CFGA_AUD_VTS_CFG0
 * Register Offset:0x0040
 * Description    :
 */

#define BIT_RG_AUD_VTS_MODE                           BIT(12)
#define BIT_RG_VTS_CLK_SOFT_RST                       BIT(8)
#define BIT_RG_AUD_VTS_ADC_CLK_EN                     BIT(4)
#define BIT_RG_AUD_VTS_EN                             BIT(0)

/*---------------------------------------------------------------------------
 * Register Name  :AUD_CFGA_AUD_VTS_CFG1
 * Register Offset:0x0044
 * Description    :
 */

#define BIT_RG_VTSADC_MANUAL_MODE                     BIT(2)
#define BIT_RG_VTSADC_MANUAL_MODE_SEL                 BIT(1)
#define BIT_RG_VTSADC_MODE_SWITCH                     BIT(0)

/*---------------------------------------------------------------------------
 * Register Name  :AUD_CFGA_AUD_VTS_CFG2
 * Register Offset:0x0048
 * Description    :
 */

/*---------------------------------------------------------------------------
 * Register Name  :AUD_CFGA_AUD_VTS_CFG3
 * Register Offset:0x004C
 * Description    :
 */

/*---------------------------------------------------------------------------
 * Register Name  :AUD_CFGA_AUD_DBG_CFG0
 * Register Offset:0x0050
 * Description    :
 */

#define BIT_RG_AUD_LOOP_PATH_ADC_SEL                  BIT(13)
#define BIT_RG_AUD_LOOP_IV_DATA_SEL                   BIT(12)
#define BIT_RG_AUD_LOOP_MIC_ADC_SEL(X)                (((X) & 0x3) << 8)
#define BIT_RG_IV_MIC_LOOP_DATA_SEL                   BIT(4)
#define BIT_RG_AUDIO_ADIE_LOOP_EN                     BIT(0)

/*---------------------------------------------------------------------------
 * Register Name  :AUD_CFGA_AUD_DBG_CFG1
 * Register Offset:0x0054
 * Description    :
 */

#define BIT_RG_IFA_TXDBG_CHK_CLR                      BIT(4)
#define BIT_RG_IFA_TXDBG_MODE                         BIT(0)

/*---------------------------------------------------------------------------
 * Register Name  :AUD_CFGA_AUD_DBG_CFG2
 * Register Offset:0x0058
 * Description    :
 */

#define BIT_RG_ADC_TEST_EN                            BIT(0)

/*---------------------------------------------------------------------------
 * Register Name  :AUD_CFGA_AUD_DBG_CFG3
 * Register Offset:0x005C
 * Description    :
 */

/*---------------------------------------------------------------------------
 * Register Name  :AUD_CFGA_AUD_STS0
 * Register Offset:0x0060
 * Description    :
 */

#define BIT_RG_CLK_VTS_DIG_WORKING_STATUS(X)          (((X) & 0xF) << 12)
#define BIT_RG_CLK_VTS_ANA_WORKING_STATUS(X)          (((X) & 0xF) << 8)
#define BIT_RG_CLK_AUD_WORKING_STATUS(X)              ((X) & 0xFF)

/*---------------------------------------------------------------------------
 * Register Name  :AUD_CFGA_AUD_STS1
 * Register Offset:0x0064
 * Description    :
 */

#define BIT_RG_IFA_TXDBG_DAC1_ERRCNT(X)              (((X) & 0xFF) << 8)
#define BIT_RG_IFA_TXDBG_DAC0_ERRCNT(X)              ((X) & 0xFF)

/*---------------------------------------------------------------------------
 * Register Name  :AUD_CFGA_AUD_STS2
 * Register Offset:0x0068
 * Description    :
 */

#define BIT_RG_IFA_TXDBG_DAC2_ERRCNT(X)              ((X) & 0xFF)

/*---------------------------------------------------------------------------
 * Register Name  :AUD_CFGA_AUD_STS3
 * Register Offset:0x006C
 * Description    :
 */

static inline void sprd_codec_audif_dc_os_set(struct snd_soc_component *codec,
	int offset)
{
	int mask, val;

	mask = BIT_RG_AUD_DALR_DC(0x7f) | BIT_RG_AUD_DAS_DC(0x7f);
	val =  (BIT_RG_AUD_DALR_DC(offset) | BIT_RG_AUD_DAS_DC(offset));
	snd_soc_component_update_bits(codec, SOC_REG(AUD_CFGA_AUD_ET1), mask, val);
}

static void sprd_codec_audif_clk_enable(struct snd_soc_component *codec, int en)
{
	int msk, val;

	if (en) {
		msk = BIT_RG_CLK_AUD_SOFT_RST;
		snd_soc_component_update_bits(codec, SOC_REG(AUD_CFGA_AUD_IFA_CFG0), msk, msk);
		udelay(10);
		snd_soc_component_update_bits(codec, SOC_REG(AUD_CFGA_AUD_IFA_CFG0), msk, 0);
	}
	msk = BIT_RG_IFA_EN;
	val = en ? msk:0;
	snd_soc_component_update_bits(codec, SOC_REG(AUD_CFGA_AUD_IFA_CFG0), msk, val);
}


#endif /* _AUD_TOPA_RF_REG_H */
