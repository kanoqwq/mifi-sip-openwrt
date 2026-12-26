/* SPDX-License-Identifier: GPL-2.0-only*/
/*
 *
 * SPDX-FileCopyrightText: 2018 Unisoc (Shanghai) Technologies Co., Ltd
 *
 */

#ifndef __SPRD_HFIFO_AP_CTL_H
#define __SPRD_HFIFO_AP_CTL_H

#define HFIFO_AP_RF_VBC_TX_CH0_CFG0           0x0000
#define HFIFO_AP_RF_VBC_TX_CH0_CFG1           0x0004
#define HFIFO_AP_RF_VBC_TX_CH0_CFG2           0x0008
#define HFIFO_AP_RF_RESERVED0                 0x000C
#define HFIFO_AP_RF_VBC_TX_CH1_CFG0           0x0010
#define HFIFO_AP_RF_VBC_TX_CH1_CFG1           0x0014
#define HFIFO_AP_RF_VBC_TX_CH1_CFG2           0x0018
#define HFIFO_AP_RF_RESERVED1                 0x001C
#define HFIFO_AP_RF_VBC_TX_CH2_CFG0           0x0020
#define HFIFO_AP_RF_VBC_TX_CH2_CFG1           0x0024
#define HFIFO_AP_RF_VBC_TX_CH2_CFG2           0x0028
#define HFIFO_AP_RF_RESERVED2                 0x002C
#define HFIFO_AP_RF_VBC_TX_CH3_CFG0           0x0030
#define HFIFO_AP_RF_VBC_TX_CH3_CFG1           0x0034
#define HFIFO_AP_RF_VBC_TX_CH3_CFG2           0x0038
#define HFIFO_AP_RF_RESERVED3                 0x003C
#define HFIFO_AP_RF_VBC_RX_CH0_CFG0           0x0040
#define HFIFO_AP_RF_VBC_RX_CH0_CFG1           0x0044
#define HFIFO_AP_RF_VBC_RX_CH0_CFG2           0x0048
#define HFIFO_AP_RF_RESERVED4                 0x004C
#define HFIFO_AP_RF_VBC_RX_CH1_CFG0           0x0050
#define HFIFO_AP_RF_VBC_RX_CH1_CFG1           0x0054
#define HFIFO_AP_RF_VBC_RX_CH1_CFG2           0x0058
#define HFIFO_AP_RF_RESERVED5                 0x005C
#define HFIFO_AP_RF_VBC_RX_CH2_CFG0           0x0060
#define HFIFO_AP_RF_VBC_RX_CH2_CFG1           0x0064
#define HFIFO_AP_RF_VBC_RX_CH2_CFG2           0x0068
#define HFIFO_AP_RF_RESERVED6                 0x006C
#define HFIFO_AP_RF_VBC_RX_CH3_CFG0           0x0070
#define HFIFO_AP_RF_VBC_RX_CH3_CFG1           0x0074
#define HFIFO_AP_RF_VBC_RX_CH3_CFG2           0x0078
#define HFIFO_AP_RF_RESERVED7                 0x007C
#define HFIFO_AP_RF_HFIFO_AP_SRC_CFG0         0x0080
#define HFIFO_AP_RF_HFIFO_AP_SRC_CFG1         0x0084
#define HFIFO_AP_RF_HFIFO_AP_CFG              0x0088
#define HFIFO_AP_RF_HFIFO_AP_CLK_CFG          0x008C
#define HFIFO_AP_RF_HFIFO_AP_EN               0x0090
#define HFIFO_AP_RF_RESERVED8                 0x0094
#define HFIFO_AP_RF_RESERVED9                 0x0098
#define HFIFO_AP_RF_RESERVED10                0x009C
#define HFIFO_AP_RF_HFIFO_AP_INT_RAW          0x00A0
#define HFIFO_AP_RF_HFIFO_AP_INT_STATUS       0x00A4
#define HFIFO_AP_RF_VBC_TX_CH0_FIFO_STATUS    0x00A8
#define HFIFO_AP_RF_VBC_TX_CH1_FIFO_STATUS    0x00AC
#define HFIFO_AP_RF_VBC_TX_CH2_FIFO_STATUS    0x00B0
#define HFIFO_AP_RF_VBC_TX_CH3_FIFO_STATUS    0x00B4
#define HFIFO_AP_RF_VBC_RX_CH0_FIFO_STATUS    0x00B8
#define HFIFO_AP_RF_VBC_RX_CH1_FIFO_STATUS    0x00BC
#define HFIFO_AP_RF_VBC_RX_CH2_FIFO_STATUS    0x00C0
#define HFIFO_AP_RF_VBC_RX_CH3_FIFO_STATUS    0x00C4
#define HFIFO_AP_RF_VBC_CH_ERR_STATUS         0x00C8
#define HFIFO_AP_RF_VBC_TX_CH_UNDERFLOW_CNT   0x00CC
#define HFIFO_AP_RF_VBC_RX_CH_OVERFLOW_CNT    0x00D0
#define HFIFO_AP_RF_SRC_STATUS_0              0x00D4

//---------------------------------------------------------------------------
// Register Name   : REG_LARK_HFIFO_AP_RF_VBC_TX_CH0_CFG0
// Register Offset : 0x0000
// Description     : 
//---------------------------------------------------------------------------
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH0_CFG0_VBC_TX_CH0_SR(_X_)                        ((_X_) << 24 &(BIT(24)|BIT(25)))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH0_CFG0_VBC_TX_CH0_DATA_FORMAT(_X_)               ((_X_) << 20 &(BIT(20)|BIT(21)|BIT(22)))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH0_CFG0_VBC_TX_CH0_FIFO_DEPTH(_X_)                ((_X_) << 16 &(BIT(16)|BIT(17)|BIT(18)|BIT(19)))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH0_CFG0_VBC_TX_CH0_SA(_X_)                        ((_X_) & (BIT(0)|BIT(1)|BIT(2)|BIT(3)|BIT(4)|BIT(5)|BIT(6)|BIT(7)|BIT(8)|BIT(9)|BIT(10)|BIT(11)|BIT(12)))


//---------------------------------------------------------------------------
// Register Name   : REG_LARK_HFIFO_AP_RF_VBC_TX_CH0_CFG1
// Register Offset : 0x0004
// Description     : 
//---------------------------------------------------------------------------
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH0_CFG1_VBC_TX_CH0_FIFO_AF_LVL(_X_)               ((_X_) << 16 &(BIT(16)|BIT(17)|BIT(18)|BIT(19)|BIT(20)|BIT(21)|BIT(22)|BIT(23)|BIT(24)|BIT(25)|BIT(26)))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH0_CFG1_VBC_TX_CH0_FIFO_AE_LVL(_X_)               ((_X_) & (BIT(0)|BIT(1)|BIT(2)|BIT(3)|BIT(4)|BIT(5)|BIT(6)|BIT(7)|BIT(8)|BIT(9)|BIT(10)))


//---------------------------------------------------------------------------
// Register Name   : REG_LARK_HFIFO_AP_RF_VBC_TX_CH0_CFG2
// Register Offset : 0x0008
// Description     : 
//---------------------------------------------------------------------------
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH0_CFG2_VBC_TX_CH0_UNDERFLOW_CLR                  (BIT(14))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH0_CFG2_VBC_TX_CH0_INT_CLR                        (BIT(12))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH0_CFG2_VBC_TX_CH0_DMA_EN                         (BIT(9))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH0_CFG2_VBC_TX_CH0_INT_EN                         (BIT(8))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH0_CFG2_VBC_TX_CH0_SOFT_RST                       (BIT(4))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH0_CFG2_VBC_TX_CH0_EN                             (BIT(0))


//---------------------------------------------------------------------------
// Register Name   : REG_LARK_HFIFO_AP_RF_RESERVED0
// Register Offset : 0x000C
// Description     : 
//---------------------------------------------------------------------------


//---------------------------------------------------------------------------
// Register Name   : REG_LARK_HFIFO_AP_RF_VBC_TX_CH1_CFG0
// Register Offset : 0x0010
// Description     : 
//---------------------------------------------------------------------------
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH1_CFG0_VBC_TX_CH1_SR(_X_)                        ((_X_) << 24 &(BIT(24)|BIT(25)))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH1_CFG0_VBC_TX_CH1_DATA_FORMAT(_X_)               ((_X_) << 20 &(BIT(20)|BIT(21)|BIT(22)))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH1_CFG0_VBC_TX_CH1_FIFO_DEPTH(_X_)                ((_X_) << 16 &(BIT(16)|BIT(17)|BIT(18)|BIT(19)))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH1_CFG0_VBC_TX_CH1_SA(_X_)                        ((_X_) & (BIT(0)|BIT(1)|BIT(2)|BIT(3)|BIT(4)|BIT(5)|BIT(6)|BIT(7)|BIT(8)|BIT(9)|BIT(10)|BIT(11)|BIT(12)))


//---------------------------------------------------------------------------
// Register Name   : REG_LARK_HFIFO_AP_RF_VBC_TX_CH1_CFG1
// Register Offset : 0x0014
// Description     : 
//---------------------------------------------------------------------------
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH1_CFG1_VBC_TX_CH1_FIFO_AF_LVL(_X_)               ((_X_) << 16 &(BIT(16)|BIT(17)|BIT(18)|BIT(19)|BIT(20)|BIT(21)|BIT(22)|BIT(23)|BIT(24)|BIT(25)|BIT(26)))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH1_CFG1_VBC_TX_CH1_FIFO_AE_LVL(_X_)               ((_X_) & (BIT(0)|BIT(1)|BIT(2)|BIT(3)|BIT(4)|BIT(5)|BIT(6)|BIT(7)|BIT(8)|BIT(9)|BIT(10)))


//---------------------------------------------------------------------------
// Register Name   : REG_LARK_HFIFO_AP_RF_VBC_TX_CH1_CFG2
// Register Offset : 0x0018
// Description     : 
//---------------------------------------------------------------------------
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH1_CFG2_VBC_TX_CH1_UNDERFLOW_CLR                  (BIT(14))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH1_CFG2_VBC_TX_CH1_INT_CLR                        (BIT(12))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH1_CFG2_VBC_TX_CH1_DMA_EN                         (BIT(9))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH1_CFG2_VBC_TX_CH1_INT_EN                         (BIT(8))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH1_CFG2_VBC_TX_CH1_SOFT_RST                       (BIT(4))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH1_CFG2_VBC_TX_CH1_EN                             (BIT(0))


//---------------------------------------------------------------------------
// Register Name   : REG_LARK_HFIFO_AP_RF_RESERVED1
// Register Offset : 0x001C
// Description     : 
//---------------------------------------------------------------------------


//---------------------------------------------------------------------------
// Register Name   : REG_LARK_HFIFO_AP_RF_VBC_TX_CH2_CFG0
// Register Offset : 0x0020
// Description     : 
//---------------------------------------------------------------------------
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH2_CFG0_VBC_TX_CH2_SR(_X_)                        ((_X_) << 24 &(BIT(24)|BIT(25)))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH2_CFG0_VBC_TX_CH2_DATA_FORMAT(_X_)               ((_X_) << 20 &(BIT(20)|BIT(21)|BIT(22)))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH2_CFG0_VBC_TX_CH2_FIFO_DEPTH(_X_)                ((_X_) << 16 &(BIT(16)|BIT(17)|BIT(18)|BIT(19)))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH2_CFG0_VBC_TX_CH2_SA(_X_)                        ((_X_) & (BIT(0)|BIT(1)|BIT(2)|BIT(3)|BIT(4)|BIT(5)|BIT(6)|BIT(7)|BIT(8)|BIT(9)|BIT(10)|BIT(11)|BIT(12)))


//---------------------------------------------------------------------------
// Register Name   : REG_LARK_HFIFO_AP_RF_VBC_TX_CH2_CFG1
// Register Offset : 0x0024
// Description     : 
//---------------------------------------------------------------------------
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH2_CFG1_VBC_TX_CH2_FIFO_AF_LVL(_X_)               ((_X_) << 16 &(BIT(16)|BIT(17)|BIT(18)|BIT(19)|BIT(20)|BIT(21)|BIT(22)|BIT(23)|BIT(24)|BIT(25)|BIT(26)))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH2_CFG1_VBC_TX_CH2_FIFO_AE_LVL(_X_)               ((_X_) & (BIT(0)|BIT(1)|BIT(2)|BIT(3)|BIT(4)|BIT(5)|BIT(6)|BIT(7)|BIT(8)|BIT(9)|BIT(10)))


//---------------------------------------------------------------------------
// Register Name   : REG_LARK_HFIFO_AP_RF_VBC_TX_CH2_CFG2
// Register Offset : 0x0028
// Description     : 
//---------------------------------------------------------------------------
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH2_CFG2_VBC_TX_CH2_UNDERFLOW_CLR                  (BIT(14))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH2_CFG2_VBC_TX_CH2_INT_CLR                        (BIT(12))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH2_CFG2_VBC_TX_CH2_DMA_EN                         (BIT(9))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH2_CFG2_VBC_TX_CH2_INT_EN                         (BIT(8))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH2_CFG2_VBC_TX_CH2_SOFT_RST                       (BIT(4))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH2_CFG2_VBC_TX_CH2_EN                             (BIT(0))


//---------------------------------------------------------------------------
// Register Name   : REG_LARK_HFIFO_AP_RF_RESERVED2
// Register Offset : 0x002C
// Description     : 
//---------------------------------------------------------------------------


//---------------------------------------------------------------------------
// Register Name   : REG_LARK_HFIFO_AP_RF_VBC_TX_CH3_CFG0
// Register Offset : 0x0030
// Description     : 
//---------------------------------------------------------------------------
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH3_CFG0_VBC_TX_CH3_SR(_X_)                        ((_X_) << 24 &(BIT(24)|BIT(25)))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH3_CFG0_VBC_TX_CH3_DATA_FORMAT(_X_)               ((_X_) << 20 &(BIT(20)|BIT(21)|BIT(22)))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH3_CFG0_VBC_TX_CH3_FIFO_DEPTH(_X_)                ((_X_) << 16 &(BIT(16)|BIT(17)|BIT(18)|BIT(19)))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH3_CFG0_VBC_TX_CH3_SA(_X_)                        ((_X_) & (BIT(0)|BIT(1)|BIT(2)|BIT(3)|BIT(4)|BIT(5)|BIT(6)|BIT(7)|BIT(8)|BIT(9)|BIT(10)|BIT(11)|BIT(12)))


//---------------------------------------------------------------------------
// Register Name   : REG_LARK_HFIFO_AP_RF_VBC_TX_CH3_CFG1
// Register Offset : 0x0034
// Description     : 
//---------------------------------------------------------------------------
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH3_CFG1_VBC_TX_CH3_FIFO_AF_LVL(_X_)               ((_X_) << 16 &(BIT(16)|BIT(17)|BIT(18)|BIT(19)|BIT(20)|BIT(21)|BIT(22)|BIT(23)|BIT(24)|BIT(25)|BIT(26)))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH3_CFG1_VBC_TX_CH3_FIFO_AE_LVL(_X_)               ((_X_) & (BIT(0)|BIT(1)|BIT(2)|BIT(3)|BIT(4)|BIT(5)|BIT(6)|BIT(7)|BIT(8)|BIT(9)|BIT(10)))


//---------------------------------------------------------------------------
// Register Name   : REG_LARK_HFIFO_AP_RF_VBC_TX_CH3_CFG2
// Register Offset : 0x0038
// Description     : 
//---------------------------------------------------------------------------
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH3_CFG2_VBC_TX_CH3_UNDERFLOW_CLR                  (BIT(14))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH3_CFG2_VBC_TX_CH3_INT_CLR                        (BIT(12))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH3_CFG2_VBC_TX_CH3_DMA_EN                         (BIT(9))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH3_CFG2_VBC_TX_CH3_INT_EN                         (BIT(8))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH3_CFG2_VBC_TX_CH3_SOFT_RST                       (BIT(4))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH3_CFG2_VBC_TX_CH3_EN                             (BIT(0))


//---------------------------------------------------------------------------
// Register Name   : REG_LARK_HFIFO_AP_RF_RESERVED3
// Register Offset : 0x003C
// Description     : 
//---------------------------------------------------------------------------


//---------------------------------------------------------------------------
// Register Name   : REG_LARK_HFIFO_AP_RF_VBC_RX_CH0_CFG0
// Register Offset : 0x0040
// Description     : 
//---------------------------------------------------------------------------
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH0_CFG0_VBC_RX_CH0_DATA_FORMAT(_X_)               ((_X_) << 20 &(BIT(20)|BIT(21)|BIT(22)))
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH0_CFG0_VBC_RX_CH0_FIFO_DEPTH(_X_)                ((_X_) << 16 &(BIT(16)|BIT(17)|BIT(18)|BIT(19)))
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH0_CFG0_VBC_RX_CH0_SA(_X_)                        ((_X_) & (BIT(0)|BIT(1)|BIT(2)|BIT(3)|BIT(4)|BIT(5)|BIT(6)|BIT(7)|BIT(8)|BIT(9)|BIT(10)|BIT(11)|BIT(12)))


//---------------------------------------------------------------------------
// Register Name   : REG_LARK_HFIFO_AP_RF_VBC_RX_CH0_CFG1
// Register Offset : 0x0044
// Description     : 
//---------------------------------------------------------------------------
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH0_CFG1_VBC_RX_CH0_FIFO_AF_LVL(_X_)               ((_X_) << 16 &(BIT(16)|BIT(17)|BIT(18)|BIT(19)|BIT(20)|BIT(21)|BIT(22)|BIT(23)|BIT(24)|BIT(25)|BIT(26)))
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH0_CFG1_VBC_RX_CH0_FIFO_AE_LVL(_X_)               ((_X_) & (BIT(0)|BIT(1)|BIT(2)|BIT(3)|BIT(4)|BIT(5)|BIT(6)|BIT(7)|BIT(8)|BIT(9)|BIT(10)))


//---------------------------------------------------------------------------
// Register Name   : REG_LARK_HFIFO_AP_RF_VBC_RX_CH0_CFG2
// Register Offset : 0x0048
// Description     : 
//---------------------------------------------------------------------------
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH0_CFG2_VBC_RX_CH0_OVERFLOW_CLR                   (BIT(14))
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH0_CFG2_VBC_RX_CH0_INT_CLR                        (BIT(12))
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH0_CFG2_VBC_RX_CH0_DMA_EN                         (BIT(9))
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH0_CFG2_VBC_RX_CH0_INT_EN                         (BIT(8))
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH0_CFG2_VBC_RX_CH0_SOFT_RST                       (BIT(4))
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH0_CFG2_VBC_RX_CH0_EN                             (BIT(0))


//---------------------------------------------------------------------------
// Register Name   : REG_LARK_HFIFO_AP_RF_RESERVED4
// Register Offset : 0x004C
// Description     : 
//---------------------------------------------------------------------------


//---------------------------------------------------------------------------
// Register Name   : REG_LARK_HFIFO_AP_RF_VBC_RX_CH1_CFG0
// Register Offset : 0x0050
// Description     : 
//---------------------------------------------------------------------------
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH1_CFG0_VBC_RX_CH1_DATA_FORMAT(_X_)               ((_X_) << 20 &(BIT(20)|BIT(21)|BIT(22)))
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH1_CFG0_VBC_RX_CH1_FIFO_DEPTH(_X_)                ((_X_) << 16 &(BIT(16)|BIT(17)|BIT(18)|BIT(19)))
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH1_CFG0_VBC_RX_CH1_SA(_X_)                        ((_X_) & (BIT(0)|BIT(1)|BIT(2)|BIT(3)|BIT(4)|BIT(5)|BIT(6)|BIT(7)|BIT(8)|BIT(9)|BIT(10)|BIT(11)|BIT(12)))


//---------------------------------------------------------------------------
// Register Name   : REG_LARK_HFIFO_AP_RF_VBC_RX_CH1_CFG1
// Register Offset : 0x0054
// Description     : 
//---------------------------------------------------------------------------
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH1_CFG1_VBC_RX_CH1_FIFO_AF_LVL(_X_)               ((_X_) << 16 &(BIT(16)|BIT(17)|BIT(18)|BIT(19)|BIT(20)|BIT(21)|BIT(22)|BIT(23)|BIT(24)|BIT(25)|BIT(26)))
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH1_CFG1_VBC_RX_CH1_FIFO_AE_LVL(_X_)               ((_X_) & (BIT(0)|BIT(1)|BIT(2)|BIT(3)|BIT(4)|BIT(5)|BIT(6)|BIT(7)|BIT(8)|BIT(9)|BIT(10)))


//---------------------------------------------------------------------------
// Register Name   : REG_LARK_HFIFO_AP_RF_VBC_RX_CH1_CFG2
// Register Offset : 0x0058
// Description     : 
//---------------------------------------------------------------------------
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH1_CFG2_VBC_RX_CH1_OVERFLOW_CLR                   (BIT(14))
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH1_CFG2_VBC_RX_CH1_INT_CLR                        (BIT(12))
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH1_CFG2_VBC_RX_CH1_DMA_EN                         (BIT(9))
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH1_CFG2_VBC_RX_CH1_INT_EN                         (BIT(8))
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH1_CFG2_VBC_RX_CH1_SOFT_RST                       (BIT(4))
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH1_CFG2_VBC_RX_CH1_EN                             (BIT(0))


//---------------------------------------------------------------------------
// Register Name   : REG_LARK_HFIFO_AP_RF_RESERVED5
// Register Offset : 0x005C
// Description     : 
//---------------------------------------------------------------------------


//---------------------------------------------------------------------------
// Register Name   : REG_LARK_HFIFO_AP_RF_VBC_RX_CH2_CFG0
// Register Offset : 0x0060
// Description     : 
//---------------------------------------------------------------------------
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH2_CFG0_VBC_RX_CH2_DATA_FORMAT(_X_)               ((_X_) << 20 &(BIT(20)|BIT(21)|BIT(22)))
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH2_CFG0_VBC_RX_CH2_FIFO_DEPTH(_X_)                ((_X_) << 16 &(BIT(16)|BIT(17)|BIT(18)|BIT(19)))
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH2_CFG0_VBC_RX_CH2_SA(_X_)                        ((_X_) & (BIT(0)|BIT(1)|BIT(2)|BIT(3)|BIT(4)|BIT(5)|BIT(6)|BIT(7)|BIT(8)|BIT(9)|BIT(10)|BIT(11)|BIT(12)))


//---------------------------------------------------------------------------
// Register Name   : REG_LARK_HFIFO_AP_RF_VBC_RX_CH2_CFG1
// Register Offset : 0x0064
// Description     : 
//---------------------------------------------------------------------------
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH2_CFG1_VBC_RX_CH2_FIFO_AF_LVL(_X_)               ((_X_) << 16 &(BIT(16)|BIT(17)|BIT(18)|BIT(19)|BIT(20)|BIT(21)|BIT(22)|BIT(23)|BIT(24)|BIT(25)|BIT(26)))
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH2_CFG1_VBC_RX_CH2_FIFO_AE_LVL(_X_)               ((_X_) & (BIT(0)|BIT(1)|BIT(2)|BIT(3)|BIT(4)|BIT(5)|BIT(6)|BIT(7)|BIT(8)|BIT(9)|BIT(10)))


//---------------------------------------------------------------------------
// Register Name   : REG_LARK_HFIFO_AP_RF_VBC_RX_CH2_CFG2
// Register Offset : 0x0068
// Description     : 
//---------------------------------------------------------------------------
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH2_CFG2_VBC_RX_CH2_OVERFLOW_CLR                   (BIT(14))
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH2_CFG2_VBC_RX_CH2_INT_CLR                        (BIT(12))
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH2_CFG2_VBC_RX_CH2_DMA_EN                         (BIT(9))
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH2_CFG2_VBC_RX_CH2_INT_EN                         (BIT(8))
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH2_CFG2_VBC_RX_CH2_SOFT_RST                       (BIT(4))
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH2_CFG2_VBC_RX_CH2_EN                             (BIT(0))


//---------------------------------------------------------------------------
// Register Name   : REG_LARK_HFIFO_AP_RF_RESERVED6
// Register Offset : 0x006C
// Description     : 
//---------------------------------------------------------------------------


//---------------------------------------------------------------------------
// Register Name   : REG_LARK_HFIFO_AP_RF_VBC_RX_CH3_CFG0
// Register Offset : 0x0070
// Description     : 
//---------------------------------------------------------------------------
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH3_CFG0_VBC_RX_CH3_DATA_FORMAT(_X_)               ((_X_) << 20 &(BIT(20)|BIT(21)|BIT(22)))
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH3_CFG0_VBC_RX_CH3_FIFO_DEPTH(_X_)                ((_X_) << 16 &(BIT(16)|BIT(17)|BIT(18)|BIT(19)))
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH3_CFG0_VBC_RX_CH3_SA(_X_)                        ((_X_) & (BIT(0)|BIT(1)|BIT(2)|BIT(3)|BIT(4)|BIT(5)|BIT(6)|BIT(7)|BIT(8)|BIT(9)|BIT(10)|BIT(11)|BIT(12)))


//---------------------------------------------------------------------------
// Register Name   : REG_LARK_HFIFO_AP_RF_VBC_RX_CH3_CFG1
// Register Offset : 0x0074
// Description     : 
//---------------------------------------------------------------------------
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH3_CFG1_VBC_RX_CH3_FIFO_AF_LVL(_X_)               ((_X_) << 16 &(BIT(16)|BIT(17)|BIT(18)|BIT(19)|BIT(20)|BIT(21)|BIT(22)|BIT(23)|BIT(24)|BIT(25)|BIT(26)))
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH3_CFG1_VBC_RX_CH3_FIFO_AE_LVL(_X_)               ((_X_) & (BIT(0)|BIT(1)|BIT(2)|BIT(3)|BIT(4)|BIT(5)|BIT(6)|BIT(7)|BIT(8)|BIT(9)|BIT(10)))


//---------------------------------------------------------------------------
// Register Name   : REG_LARK_HFIFO_AP_RF_VBC_RX_CH3_CFG2
// Register Offset : 0x0078
// Description     : 
//---------------------------------------------------------------------------
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH3_CFG2_VBC_RX_CH3_OVERFLOW_CLR                   (BIT(14))
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH3_CFG2_VBC_RX_CH3_INT_CLR                        (BIT(12))
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH3_CFG2_VBC_RX_CH3_DMA_EN                         (BIT(9))
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH3_CFG2_VBC_RX_CH3_INT_EN                         (BIT(8))
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH3_CFG2_VBC_RX_CH3_SOFT_RST                       (BIT(4))
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH3_CFG2_VBC_RX_CH3_EN                             (BIT(0))


//---------------------------------------------------------------------------
// Register Name   : REG_LARK_HFIFO_AP_RF_RESERVED7
// Register Offset : 0x007C
// Description     : 
//---------------------------------------------------------------------------


//---------------------------------------------------------------------------
// Register Name   : REG_LARK_HFIFO_AP_RF_HFIFO_AP_SRC_CFG0
// Register Offset : 0x0080
// Description     : 
//---------------------------------------------------------------------------
#define    BIT_LARK_HFIFO_AP_RF_HFIFO_AP_SRC_CFG0_VBC_RX_SRC0_CFG(_X_)                    ((_X_) << 28 &(BIT(28)|BIT(29)))
#define    BIT_LARK_HFIFO_AP_RF_HFIFO_AP_SRC_CFG0_VBC_RX_SRC0_ADC_SEL(_X_)                ((_X_) << 24 &(BIT(24)|BIT(25)))
#define    BIT_LARK_HFIFO_AP_RF_HFIFO_AP_SRC_CFG0_VBC_RX_SRC0_SOFT_RST                    (BIT(20))
#define    BIT_LARK_HFIFO_AP_RF_HFIFO_AP_SRC_CFG0_VBC_RX_SRC0_EN                          (BIT(16))
#define    BIT_LARK_HFIFO_AP_RF_HFIFO_AP_SRC_CFG0_VBC_TX_SRC0_CFG(_X_)                    ((_X_) << 12 &(BIT(12)|BIT(13)|BIT(14)))
#define    BIT_LARK_HFIFO_AP_RF_HFIFO_AP_SRC_CFG0_VBC_TX_SRC0_DAC_SEL(_X_)                ((_X_) << 8 &(BIT(8)|BIT(9)))
#define    BIT_LARK_HFIFO_AP_RF_HFIFO_AP_SRC_CFG0_VBC_TX_SRC0_SOFT_RST                    (BIT(4))
#define    BIT_LARK_HFIFO_AP_RF_HFIFO_AP_SRC_CFG0_VBC_TX_SRC0_EN                          (BIT(0))


//---------------------------------------------------------------------------
// Register Name   : REG_LARK_HFIFO_AP_RF_HFIFO_AP_SRC_CFG1
// Register Offset : 0x0084
// Description     : 
//---------------------------------------------------------------------------
#define    BIT_LARK_HFIFO_AP_RF_HFIFO_AP_SRC_CFG1_HFAP_RX_SRC0_CKG_CFG(_X_)               ((_X_) << 24 &(BIT(24)|BIT(25)|BIT(26)))
#define    BIT_LARK_HFIFO_AP_RF_HFIFO_AP_SRC_CFG1_HFAP_TX_SRC0_CKG_CFG(_X_)               ((_X_) << 20 &(BIT(20)|BIT(21)|BIT(22)))


//---------------------------------------------------------------------------
// Register Name   : REG_LARK_HFIFO_AP_RF_HFIFO_AP_CFG
// Register Offset : 0x0088
// Description     : 
//---------------------------------------------------------------------------
#define    BIT_LARK_HFIFO_AP_RF_HFIFO_AP_CFG_INT_MASK_VBC_RX_CH23(_X_)                    ((_X_) << 22 &(BIT(22)|BIT(23)))
#define    BIT_LARK_HFIFO_AP_RF_HFIFO_AP_CFG_INT_MASK_VBC_RX_CH01(_X_)                    ((_X_) << 20 &(BIT(20)|BIT(21)))
#define    BIT_LARK_HFIFO_AP_RF_HFIFO_AP_CFG_INT_MASK_VBC_TX_CH23(_X_)                    ((_X_) << 18 &(BIT(18)|BIT(19)))
#define    BIT_LARK_HFIFO_AP_RF_HFIFO_AP_CFG_INT_MASK_VBC_TX_CH01(_X_)                    ((_X_) << 16 &(BIT(16)|BIT(17)))
#define    BIT_LARK_HFIFO_AP_RF_HFIFO_AP_CFG_INT_MASK_VBC_AUDRCD(_X_)                     ((_X_) << 8 &(BIT(8)|BIT(9)|BIT(10)|BIT(11)))
#define    BIT_LARK_HFIFO_AP_RF_HFIFO_AP_CFG_INT_MASK_VBC_AUDPLY(_X_)                     ((_X_) << 4 &(BIT(4)|BIT(5)|BIT(6)|BIT(7)))
#define    BIT_LARK_HFIFO_AP_RF_HFIFO_AP_CFG_INT_AUTO_CLR                                 (BIT(0))


//---------------------------------------------------------------------------
// Register Name   : REG_LARK_HFIFO_AP_RF_HFIFO_AP_CLK_CFG
// Register Offset : 0x008C
// Description     : 
//---------------------------------------------------------------------------
#define    BIT_LARK_HFIFO_AP_RF_HFIFO_AP_CLK_CFG_VBC_RX_CKG_CFG(_X_)                      ((_X_) << 8 &(BIT(8)|BIT(9)|BIT(10)))
#define    BIT_LARK_HFIFO_AP_RF_HFIFO_AP_CLK_CFG_VBC_TX_CKG_CFG(_X_)                      ((_X_) << 4 &(BIT(4)|BIT(5)|BIT(6)))
#define    BIT_LARK_HFIFO_AP_RF_HFIFO_AP_CLK_CFG_HFAP_CKG_CFG(_X_)                        ((_X_) & (BIT(0)|BIT(1)|BIT(2)))


//---------------------------------------------------------------------------
// Register Name   : REG_LARK_HFIFO_AP_RF_HFIFO_AP_EN
// Register Offset : 0x0090
// Description     : 
//---------------------------------------------------------------------------
#define    BIT_LARK_HFIFO_AP_RF_HFIFO_AP_EN_VBC_BUF_ERR_INT_CLR                           (BIT(12))
#define    BIT_LARK_HFIFO_AP_RF_HFIFO_AP_EN_VBC_BUF_ERR_INT_EN                            (BIT(8))
#define    BIT_LARK_HFIFO_AP_RF_HFIFO_AP_EN_HFIFO_AP_SOFT_RST                             (BIT(4))
#define    BIT_LARK_HFIFO_AP_RF_HFIFO_AP_EN_HFIFO_AP_EN                                   (BIT(0))


//---------------------------------------------------------------------------
// Register Name   : REG_LARK_HFIFO_AP_RF_RESERVED8
// Register Offset : 0x0094
// Description     : 
//---------------------------------------------------------------------------


//---------------------------------------------------------------------------
// Register Name   : REG_LARK_HFIFO_AP_RF_RESERVED9
// Register Offset : 0x0098
// Description     : 
//---------------------------------------------------------------------------


//---------------------------------------------------------------------------
// Register Name   : REG_LARK_HFIFO_AP_RF_RESERVED10
// Register Offset : 0x009C
// Description     : 
//---------------------------------------------------------------------------


//---------------------------------------------------------------------------
// Register Name   : REG_LARK_HFIFO_AP_RF_HFIFO_AP_INT_RAW
// Register Offset : 0x00A0
// Description     : 
//---------------------------------------------------------------------------
#define    BIT_LARK_HFIFO_AP_RF_HFIFO_AP_INT_RAW_VBC_BUF_ERR_INT_RAW                      (BIT(20))
#define    BIT_LARK_HFIFO_AP_RF_HFIFO_AP_INT_RAW_VBC_RX_CH3_INT_RAW                       (BIT(19))
#define    BIT_LARK_HFIFO_AP_RF_HFIFO_AP_INT_RAW_VBC_RX_CH2_INT_RAW                       (BIT(18))
#define    BIT_LARK_HFIFO_AP_RF_HFIFO_AP_INT_RAW_VBC_RX_CH1_INT_RAW                       (BIT(17))
#define    BIT_LARK_HFIFO_AP_RF_HFIFO_AP_INT_RAW_VBC_RX_CH0_INT_RAW                       (BIT(16))
#define    BIT_LARK_HFIFO_AP_RF_HFIFO_AP_INT_RAW_VBC_TX_CH3_INT_RAW                       (BIT(3))
#define    BIT_LARK_HFIFO_AP_RF_HFIFO_AP_INT_RAW_VBC_TX_CH2_INT_RAW                       (BIT(2))
#define    BIT_LARK_HFIFO_AP_RF_HFIFO_AP_INT_RAW_VBC_TX_CH1_INT_RAW                       (BIT(1))
#define    BIT_LARK_HFIFO_AP_RF_HFIFO_AP_INT_RAW_VBC_TX_CH0_INT_RAW                       (BIT(0))


//---------------------------------------------------------------------------
// Register Name   : REG_LARK_HFIFO_AP_RF_HFIFO_AP_INT_STATUS
// Register Offset : 0x00A4
// Description     : 
//---------------------------------------------------------------------------
#define    BIT_LARK_HFIFO_AP_RF_HFIFO_AP_INT_STATUS_VBC_BUF_ERR_INT_STATUS                (BIT(20))
#define    BIT_LARK_HFIFO_AP_RF_HFIFO_AP_INT_STATUS_VBC_RX_CH3_INT_STATUS                 (BIT(19))
#define    BIT_LARK_HFIFO_AP_RF_HFIFO_AP_INT_STATUS_VBC_RX_CH2_INT_STATUS                 (BIT(18))
#define    BIT_LARK_HFIFO_AP_RF_HFIFO_AP_INT_STATUS_VBC_RX_CH1_INT_STATUS                 (BIT(17))
#define    BIT_LARK_HFIFO_AP_RF_HFIFO_AP_INT_STATUS_VBC_RX_CH0_INT_STATUS                 (BIT(16))
#define    BIT_LARK_HFIFO_AP_RF_HFIFO_AP_INT_STATUS_VBC_TX_CH3_INT_STATUS                 (BIT(3))
#define    BIT_LARK_HFIFO_AP_RF_HFIFO_AP_INT_STATUS_VBC_TX_CH2_INT_STATUS                 (BIT(2))
#define    BIT_LARK_HFIFO_AP_RF_HFIFO_AP_INT_STATUS_VBC_TX_CH1_INT_STATUS                 (BIT(1))
#define    BIT_LARK_HFIFO_AP_RF_HFIFO_AP_INT_STATUS_VBC_TX_CH0_INT_STATUS                 (BIT(0))


//---------------------------------------------------------------------------
// Register Name   : REG_LARK_HFIFO_AP_RF_VBC_TX_CH0_FIFO_STATUS
// Register Offset : 0x00A8
// Description     : 
//---------------------------------------------------------------------------
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH0_FIFO_STATUS_VBC_TX_CH0_FIFO_FULL               (BIT(31))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH0_FIFO_STATUS_VBC_TX_CH0_FIFO_EMPTY              (BIT(30))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH0_FIFO_STATUS_VBC_TX_CH0_FIFO_WADDR(_X_)         ((_X_) << 16 &(BIT(16)|BIT(17)|BIT(18)|BIT(19)|BIT(20)|BIT(21)|BIT(22)|BIT(23)|BIT(24)|BIT(25)|BIT(26)|BIT(27)))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH0_FIFO_STATUS_VBC_TX_CH0_FIFO_AF                 (BIT(15))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH0_FIFO_STATUS_VBC_TX_CH0_FIFO_AE                 (BIT(14))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH0_FIFO_STATUS_VBC_TX_CH0_FIFO_RADDR(_X_)         ((_X_) & (BIT(0)|BIT(1)|BIT(2)|BIT(3)|BIT(4)|BIT(5)|BIT(6)|BIT(7)|BIT(8)|BIT(9)|BIT(10)|BIT(11)))


//---------------------------------------------------------------------------
// Register Name   : REG_LARK_HFIFO_AP_RF_VBC_TX_CH1_FIFO_STATUS
// Register Offset : 0x00AC
// Description     : 
//---------------------------------------------------------------------------
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH1_FIFO_STATUS_VBC_TX_CH1_FIFO_FULL               (BIT(31))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH1_FIFO_STATUS_VBC_TX_CH1_FIFO_EMPTY              (BIT(30))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH1_FIFO_STATUS_VBC_TX_CH1_FIFO_WADDR(_X_)         ((_X_) << 16 &(BIT(16)|BIT(17)|BIT(18)|BIT(19)|BIT(20)|BIT(21)|BIT(22)|BIT(23)|BIT(24)|BIT(25)|BIT(26)|BIT(27)))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH1_FIFO_STATUS_VBC_TX_CH1_FIFO_AF                 (BIT(15))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH1_FIFO_STATUS_VBC_TX_CH1_FIFO_AE                 (BIT(14))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH1_FIFO_STATUS_VBC_TX_CH1_FIFO_RADDR(_X_)         ((_X_) & (BIT(0)|BIT(1)|BIT(2)|BIT(3)|BIT(4)|BIT(5)|BIT(6)|BIT(7)|BIT(8)|BIT(9)|BIT(10)|BIT(11)))


//---------------------------------------------------------------------------
// Register Name   : REG_LARK_HFIFO_AP_RF_VBC_TX_CH2_FIFO_STATUS
// Register Offset : 0x00B0
// Description     : 
//---------------------------------------------------------------------------
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH2_FIFO_STATUS_VBC_TX_CH2_FIFO_FULL               (BIT(31))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH2_FIFO_STATUS_VBC_TX_CH2_FIFO_EMPTY              (BIT(30))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH2_FIFO_STATUS_VBC_TX_CH2_FIFO_WADDR(_X_)         ((_X_) << 16 &(BIT(16)|BIT(17)|BIT(18)|BIT(19)|BIT(20)|BIT(21)|BIT(22)|BIT(23)|BIT(24)|BIT(25)|BIT(26)|BIT(27)))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH2_FIFO_STATUS_VBC_TX_CH2_FIFO_AF                 (BIT(15))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH2_FIFO_STATUS_VBC_TX_CH2_FIFO_AE                 (BIT(14))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH2_FIFO_STATUS_VBC_TX_CH2_FIFO_RADDR(_X_)         ((_X_) & (BIT(0)|BIT(1)|BIT(2)|BIT(3)|BIT(4)|BIT(5)|BIT(6)|BIT(7)|BIT(8)|BIT(9)|BIT(10)|BIT(11)))


//---------------------------------------------------------------------------
// Register Name   : REG_LARK_HFIFO_AP_RF_VBC_TX_CH3_FIFO_STATUS
// Register Offset : 0x00B4
// Description     : 
//---------------------------------------------------------------------------
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH3_FIFO_STATUS_VBC_TX_CH3_FIFO_FULL               (BIT(31))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH3_FIFO_STATUS_VBC_TX_CH3_FIFO_EMPTY              (BIT(30))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH3_FIFO_STATUS_VBC_TX_CH3_FIFO_WADDR(_X_)         ((_X_) << 16 &(BIT(16)|BIT(17)|BIT(18)|BIT(19)|BIT(20)|BIT(21)|BIT(22)|BIT(23)|BIT(24)|BIT(25)|BIT(26)|BIT(27)))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH3_FIFO_STATUS_VBC_TX_CH3_FIFO_AF                 (BIT(15))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH3_FIFO_STATUS_VBC_TX_CH3_FIFO_AE                 (BIT(14))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH3_FIFO_STATUS_VBC_TX_CH3_FIFO_RADDR(_X_)         ((_X_) & (BIT(0)|BIT(1)|BIT(2)|BIT(3)|BIT(4)|BIT(5)|BIT(6)|BIT(7)|BIT(8)|BIT(9)|BIT(10)|BIT(11)))


//---------------------------------------------------------------------------
// Register Name   : REG_LARK_HFIFO_AP_RF_VBC_RX_CH0_FIFO_STATUS
// Register Offset : 0x00B8
// Description     : 
//---------------------------------------------------------------------------
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH0_FIFO_STATUS_VBC_RX_CH0_FIFO_FULL               (BIT(31))
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH0_FIFO_STATUS_VBC_RX_CH0_FIFO_EMPTY              (BIT(30))
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH0_FIFO_STATUS_VBC_RX_CH0_FIFO_WADDR(_X_)         ((_X_) << 16 &(BIT(16)|BIT(17)|BIT(18)|BIT(19)|BIT(20)|BIT(21)|BIT(22)|BIT(23)|BIT(24)|BIT(25)|BIT(26)|BIT(27)))
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH0_FIFO_STATUS_VBC_RX_CH0_FIFO_AF                 (BIT(15))
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH0_FIFO_STATUS_VBC_RX_CH0_FIFO_AE                 (BIT(14))
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH0_FIFO_STATUS_VBC_RX_CH0_FIFO_RADDR(_X_)         ((_X_) & (BIT(0)|BIT(1)|BIT(2)|BIT(3)|BIT(4)|BIT(5)|BIT(6)|BIT(7)|BIT(8)|BIT(9)|BIT(10)|BIT(11)))


//---------------------------------------------------------------------------
// Register Name   : REG_LARK_HFIFO_AP_RF_VBC_RX_CH1_FIFO_STATUS
// Register Offset : 0x00BC
// Description     : 
//---------------------------------------------------------------------------
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH1_FIFO_STATUS_VBC_RX_CH1_FIFO_FULL               (BIT(31))
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH1_FIFO_STATUS_VBC_RX_CH1_FIFO_EMPTY              (BIT(30))
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH1_FIFO_STATUS_VBC_RX_CH1_FIFO_WADDR(_X_)         ((_X_) << 16 &(BIT(16)|BIT(17)|BIT(18)|BIT(19)|BIT(20)|BIT(21)|BIT(22)|BIT(23)|BIT(24)|BIT(25)|BIT(26)|BIT(27)))
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH1_FIFO_STATUS_VBC_RX_CH1_FIFO_AF                 (BIT(15))
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH1_FIFO_STATUS_VBC_RX_CH1_FIFO_AE                 (BIT(14))
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH1_FIFO_STATUS_VBC_RX_CH1_FIFO_RADDR(_X_)         ((_X_) & (BIT(0)|BIT(1)|BIT(2)|BIT(3)|BIT(4)|BIT(5)|BIT(6)|BIT(7)|BIT(8)|BIT(9)|BIT(10)|BIT(11)))


//---------------------------------------------------------------------------
// Register Name   : REG_LARK_HFIFO_AP_RF_VBC_RX_CH2_FIFO_STATUS
// Register Offset : 0x00C0
// Description     : 
//---------------------------------------------------------------------------
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH2_FIFO_STATUS_VBC_RX_CH2_FIFO_FULL               (BIT(31))
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH2_FIFO_STATUS_VBC_RX_CH2_FIFO_EMPTY              (BIT(30))
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH2_FIFO_STATUS_VBC_RX_CH2_FIFO_WADDR(_X_)         ((_X_) << 16 &(BIT(16)|BIT(17)|BIT(18)|BIT(19)|BIT(20)|BIT(21)|BIT(22)|BIT(23)|BIT(24)|BIT(25)|BIT(26)|BIT(27)))
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH2_FIFO_STATUS_VBC_RX_CH2_FIFO_AF                 (BIT(15))
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH2_FIFO_STATUS_VBC_RX_CH2_FIFO_AE                 (BIT(14))
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH2_FIFO_STATUS_VBC_RX_CH2_FIFO_RADDR(_X_)         ((_X_) & (BIT(0)|BIT(1)|BIT(2)|BIT(3)|BIT(4)|BIT(5)|BIT(6)|BIT(7)|BIT(8)|BIT(9)|BIT(10)|BIT(11)))


//---------------------------------------------------------------------------
// Register Name   : REG_LARK_HFIFO_AP_RF_VBC_RX_CH3_FIFO_STATUS
// Register Offset : 0x00C4
// Description     : 
//---------------------------------------------------------------------------
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH3_FIFO_STATUS_VBC_RX_CH3_FIFO_FULL               (BIT(31))
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH3_FIFO_STATUS_VBC_RX_CH3_FIFO_EMPTY              (BIT(30))
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH3_FIFO_STATUS_VBC_RX_CH3_FIFO_WADDR(_X_)         ((_X_) << 16 &(BIT(16)|BIT(17)|BIT(18)|BIT(19)|BIT(20)|BIT(21)|BIT(22)|BIT(23)|BIT(24)|BIT(25)|BIT(26)|BIT(27)))
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH3_FIFO_STATUS_VBC_RX_CH3_FIFO_AF                 (BIT(15))
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH3_FIFO_STATUS_VBC_RX_CH3_FIFO_AE                 (BIT(14))
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH3_FIFO_STATUS_VBC_RX_CH3_FIFO_RADDR(_X_)         ((_X_) & (BIT(0)|BIT(1)|BIT(2)|BIT(3)|BIT(4)|BIT(5)|BIT(6)|BIT(7)|BIT(8)|BIT(9)|BIT(10)|BIT(11)))


//---------------------------------------------------------------------------
// Register Name   : REG_LARK_HFIFO_AP_RF_VBC_CH_ERR_STATUS
// Register Offset : 0x00C8
// Description     : 
//---------------------------------------------------------------------------
#define    BIT_LARK_HFIFO_AP_RF_VBC_CH_ERR_STATUS_VBC_RX_CH3_OVERFLOW                     (BIT(7))
#define    BIT_LARK_HFIFO_AP_RF_VBC_CH_ERR_STATUS_VBC_RX_CH2_OVERFLOW                     (BIT(6))
#define    BIT_LARK_HFIFO_AP_RF_VBC_CH_ERR_STATUS_VBC_RX_CH1_OVERFLOW                     (BIT(5))
#define    BIT_LARK_HFIFO_AP_RF_VBC_CH_ERR_STATUS_VBC_RX_CH0_OVERFLOW                     (BIT(4))
#define    BIT_LARK_HFIFO_AP_RF_VBC_CH_ERR_STATUS_VBC_TX_CH3_UNDERFLOW                    (BIT(3))
#define    BIT_LARK_HFIFO_AP_RF_VBC_CH_ERR_STATUS_VBC_TX_CH2_UNDERFLOW                    (BIT(2))
#define    BIT_LARK_HFIFO_AP_RF_VBC_CH_ERR_STATUS_VBC_TX_CH1_UNDERFLOW                    (BIT(1))
#define    BIT_LARK_HFIFO_AP_RF_VBC_CH_ERR_STATUS_VBC_TX_CH0_UNDERFLOW                    (BIT(0))


//---------------------------------------------------------------------------
// Register Name   : REG_LARK_HFIFO_AP_RF_VBC_TX_CH_UNDERFLOW_CNT
// Register Offset : 0x00CC
// Description     : 
//---------------------------------------------------------------------------
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH_UNDERFLOW_CNT_VBC_TX_CH3_UNDERFLOW_CNT(_X_)     ((_X_) << 24 &(BIT(24)|BIT(25)|BIT(26)|BIT(27)|BIT(28)|BIT(29)|BIT(30)|BIT(31)))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH_UNDERFLOW_CNT_VBC_TX_CH2_UNDERFLOW_CNT(_X_)     ((_X_) << 16 &(BIT(16)|BIT(17)|BIT(18)|BIT(19)|BIT(20)|BIT(21)|BIT(22)|BIT(23)))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH_UNDERFLOW_CNT_VBC_TX_CH1_UNDERFLOW_CNT(_X_)     ((_X_) << 8 &(BIT(8)|BIT(9)|BIT(10)|BIT(11)|BIT(12)|BIT(13)|BIT(14)|BIT(15)))
#define    BIT_LARK_HFIFO_AP_RF_VBC_TX_CH_UNDERFLOW_CNT_VBC_TX_CH0_UNDERFLOW_CNT(_X_)     ((_X_) & (BIT(0)|BIT(1)|BIT(2)|BIT(3)|BIT(4)|BIT(5)|BIT(6)|BIT(7)))


//---------------------------------------------------------------------------
// Register Name   : REG_LARK_HFIFO_AP_RF_VBC_RX_CH_OVERFLOW_CNT
// Register Offset : 0x00D0
// Description     : 
//---------------------------------------------------------------------------
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH_OVERFLOW_CNT_VBC_RX_CH3_OVERFLOW_CNT(_X_)       ((_X_) << 24 &(BIT(24)|BIT(25)|BIT(26)|BIT(27)|BIT(28)|BIT(29)|BIT(30)|BIT(31)))
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH_OVERFLOW_CNT_VBC_RX_CH2_OVERFLOW_CNT(_X_)       ((_X_) << 16 &(BIT(16)|BIT(17)|BIT(18)|BIT(19)|BIT(20)|BIT(21)|BIT(22)|BIT(23)))
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH_OVERFLOW_CNT_VBC_RX_CH1_OVERFLOW_CNT(_X_)       ((_X_) << 8 &(BIT(8)|BIT(9)|BIT(10)|BIT(11)|BIT(12)|BIT(13)|BIT(14)|BIT(15)))
#define    BIT_LARK_HFIFO_AP_RF_VBC_RX_CH_OVERFLOW_CNT_VBC_RX_CH0_OVERFLOW_CNT(_X_)       ((_X_) & (BIT(0)|BIT(1)|BIT(2)|BIT(3)|BIT(4)|BIT(5)|BIT(6)|BIT(7)))


//---------------------------------------------------------------------------
// Register Name   : REG_LARK_HFIFO_AP_RF_SRC_STATUS_0
// Register Offset : 0x00D4
// Description     : 
//---------------------------------------------------------------------------
#define    BIT_LARK_HFIFO_AP_RF_SRC_STATUS_0_RPT_TX_SRC0_DATA_EXHAUST                     (BIT(1))
#define    BIT_LARK_HFIFO_AP_RF_SRC_STATUS_0_RPT_TX_SRC0_DATA_CALC_STOP                   (BIT(0))

#endif