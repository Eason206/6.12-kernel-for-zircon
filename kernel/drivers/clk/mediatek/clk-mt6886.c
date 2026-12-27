// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2022 MediaTek Inc.
 * Author: Chong-ming Wei <chong-ming.wei@mediatek.com>
 */

#include <linux/clk.h>
#include <linux/delay.h>
#include <linux/mfd/syscon.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/of_address.h>
#include <linux/of_device.h>
#include <linux/platform_device.h>
#include <linux/slab.h>

#include "clk-mtk.h"
#include "clk-mux.h"
#include "clk-gate.h"

#include <dt-bindings/clock/mt6886-clk.h>

/* TOPCK MUX SEL REG */
#define CLK_CFG_UPDATE				0x0004
#define CLK_CFG_UPDATE1				0x0008
#define CLK_CFG_UPDATE2				0x000c
#define VLP_CLK_CFG_UPDATE			0x0004
#define CLK_CFG_0				0x0010
#define CLK_CFG_0_SET				0x0014
#define CLK_CFG_0_CLR				0x0018
#define CLK_CFG_1				0x0020
#define CLK_CFG_1_SET				0x0024
#define CLK_CFG_1_CLR				0x0028
#define CLK_CFG_2				0x0030
#define CLK_CFG_2_SET				0x0034
#define CLK_CFG_2_CLR				0x0038
#define CLK_CFG_4				0x0050
#define CLK_CFG_4_SET				0x0054
#define CLK_CFG_4_CLR				0x0058
#define CLK_CFG_5				0x0060
#define CLK_CFG_5_SET				0x0064
#define CLK_CFG_5_CLR				0x0068
#define CLK_CFG_6				0x0070
#define CLK_CFG_6_SET				0x0074
#define CLK_CFG_6_CLR				0x0078
#define CLK_CFG_7				0x0080
#define CLK_CFG_7_SET				0x0084
#define CLK_CFG_7_CLR				0x0088
#define CLK_CFG_8				0x0090
#define CLK_CFG_8_SET				0x0094
#define CLK_CFG_8_CLR				0x0098
#define CLK_CFG_9				0x00A0
#define CLK_CFG_9_SET				0x00A4
#define CLK_CFG_9_CLR				0x00A8
#define CLK_CFG_10				0x00B0
#define CLK_CFG_10_SET				0x00B4
#define CLK_CFG_10_CLR				0x00B8
#define CLK_CFG_11				0x00C0
#define CLK_CFG_11_SET				0x00C4
#define CLK_CFG_11_CLR				0x00C8
#define CLK_CFG_12				0x00D0
#define CLK_CFG_12_SET				0x00D4
#define CLK_CFG_12_CLR				0x00D8
#define CLK_CFG_13				0x00E0
#define CLK_CFG_13_SET				0x00E4
#define CLK_CFG_13_CLR				0x00E8
#define CLK_CFG_14				0x00F0
#define CLK_CFG_14_SET				0x00F4
#define CLK_CFG_14_CLR				0x00F8
#define CLK_CFG_15				0x0100
#define CLK_CFG_15_SET				0x0104
#define CLK_CFG_15_CLR				0x0108
#define CLK_CFG_16				0x0110
#define CLK_CFG_16_SET				0x0114
#define CLK_CFG_16_CLR				0x0118
#define CLK_CFG_17				0x0120
#define CLK_CFG_17_SET				0x0124
#define CLK_CFG_17_CLR				0x0128
#define CLK_CFG_18				0x0130
#define CLK_CFG_18_SET				0x0134
#define CLK_CFG_18_CLR				0x0138
#define CLK_AUDDIV_0				0x0320
#define VLP_CLK_CFG_0				0x0008
#define VLP_CLK_CFG_0_SET				0x000C
#define VLP_CLK_CFG_0_CLR				0x0010
#define VLP_CLK_CFG_1				0x0014
#define VLP_CLK_CFG_1_SET				0x0018
#define VLP_CLK_CFG_1_CLR				0x001C
#define VLP_CLK_CFG_2				0x0020
#define VLP_CLK_CFG_2_SET				0x0024
#define VLP_CLK_CFG_2_CLR				0x0028
#define VLP_CLK_CFG_3				0x002C
#define VLP_CLK_CFG_3_SET				0x0030
#define VLP_CLK_CFG_3_CLR				0x0034
#define VLP_CLK_CFG_4				0x0038
#define VLP_CLK_CFG_4_SET				0x003c
#define VLP_CLK_CFG_4_CLR				0x0040

/* TOPCK MUX SHIFT */
#define TOP_MUX_AXI_SHIFT			0
#define TOP_MUX_PERI_HD_FAXI_SHIFT		1
#define TOP_MUX_UFS_HD_HAXI_SHIFT		2
#define TOP_MUX_BUS_AXIMEM_SHIFT		3
#define TOP_MUX_DISP0_SHIFT			4
#define TOP_MUX_MDP0_SHIFT			5
#define TOP_MUX_MMINFRA_SHIFT			6
#define TOP_MUX_MMUP_SHIFT			7
#define TOP_MUX_DSP_SHIFT			8
#define TOP_MUX_CAMTG_SHIFT			16
#define TOP_MUX_CAMTG2_SHIFT			17
#define TOP_MUX_CAMTG3_SHIFT			18
#define TOP_MUX_CAMTG4_SHIFT			19
#define TOP_MUX_CAMTG5_SHIFT			20
#define TOP_MUX_CAMTG6_SHIFT			21
#define TOP_MUX_UART_SHIFT			22
#define TOP_MUX_SPI_SHIFT			23
#define TOP_MUX_MSDC_MACRO_SHIFT		24
#define TOP_MUX_MSDC30_1_SHIFT			25
#define TOP_MUX_MSDC30_2_SHIFT			26
#define TOP_MUX_AUDIO_SHIFT			27
#define TOP_MUX_AUD_INTBUS_SHIFT		28
#define TOP_MUX_ATB_SHIFT			29
#define TOP_MUX_DISP_PWM_SHIFT			30
#define TOP_MUX_USB_TOP_SHIFT			0
#define TOP_MUX_SSUSB_XHCI_SHIFT		1
#define TOP_MUX_I2C_SHIFT			4
#define TOP_MUX_SENINF_SHIFT			5
#define TOP_MUX_SENINF1_SHIFT			6
#define TOP_MUX_SENINF2_SHIFT			7
#define TOP_MUX_SENINF3_SHIFT			8
#define TOP_MUX_AUD_ENGEN1_SHIFT		10
#define TOP_MUX_AUD_ENGEN2_SHIFT		11
#define TOP_MUX_AES_UFSFDE_SHIFT		12
#define TOP_MUX_UFS_SHIFT			13
#define TOP_MUX_UFS_MBIST_SHIFT			14
#define TOP_MUX_AUD_1_SHIFT			16
#define TOP_MUX_AUD_2_SHIFT			17
#define TOP_MUX_ADSP_SHIFT			18
#define TOP_MUX_DPMAIF_MAIN_SHIFT		19
#define TOP_MUX_VENC_SHIFT			20
#define TOP_MUX_VDEC_SHIFT			21
#define TOP_MUX_PWM_SHIFT			22
#define TOP_MUX_AUDIO_H_SHIFT			23
#define TOP_MUX_MCUPM_SHIFT			24
#define TOP_MUX_MEM_SUB_SHIFT			25
#define TOP_MUX_PERI_HF_FMEM_SHIFT		26
#define TOP_MUX_UFS_HF_FMEM_SHIFT		27
#define TOP_MUX_EMI_N_SHIFT			28
#define TOP_MUX_DSI_OCC_SHIFT			29
#define TOP_MUX_CCU_AHB_SHIFT			30
#define TOP_MUX_AP2CONN_HOST_SHIFT		0
#define TOP_MUX_IMG1_SHIFT			1
#define TOP_MUX_IPE_SHIFT			2
#define TOP_MUX_CAM_SHIFT			3
#define TOP_MUX_CCUSYS_SHIFT			4
#define TOP_MUX_CAMTM_SHIFT			5
#define TOP_MUX_MCU_ACP_SHIFT			6
#define TOP_MUX_CSI_OCC_SCAN_SHIFT		7
#define TOP_MUX_IPSWEST_SHIFT			8
#define TOP_MUX_IPSNORTH_SHIFT			9
#define TOP_MUX_AXI_L3GIC_SHIFT			11
#define TOP_MUX_SCP_VLP_SHIFT			0
#define TOP_MUX_PWRAP_ULPOSC_SHIFT		1
#define TOP_MUX_26M_APXGPT_CLK_VLP_SHIFT	2
#define TOP_MUX_DXCC_VLP_SHIFT			3
#define TOP_MUX_SPMI_P_MST_SHIFT		4
#define TOP_MUX_SPMI_M_MST_SHIFT		5
#define TOP_MUX_DVFSRC_SHIFT			6
#define TOP_MUX_PWM_VLP_SHIFT			7
#define TOP_MUX_AXI_VLP_SHIFT			8
#define TOP_MUX_DBGAO_26M_VLP_SHIFT		9
#define TOP_MUX_SYSTIMER_26M_VLP_SHIFT		10
#define TOP_MUX_SSPM_VLP_SHIFT			11
#define TOP_MUX_SSPM_F26M_SHIFT			12
#define TOP_MUX_SRCK_SHIFT			13
#define TOP_MUX_SCP_SPI_SHIFT			14
#define TOP_MUX_SCP_IIC_SHIFT			15
#define TOP_MUX_PSVLP_SHIFT			16

static DEFINE_SPINLOCK(mt6886_clk_lock);

static const struct mtk_fixed_factor top_divs[] = {
	FACTOR(CLK_TOP_CLKRTC, "clkrtc",
			"clk32k", 1, 1),
	FACTOR(CLK_TOP_TCK_26M_MX9, "tck_26m_mx9_ck",
			"clk26m", 1, 1),
	FACTOR(CLK_TOP_F26M_CK_D2, "f26m_d2",
			"clk13m", 1, 1),
	FACTOR(CLK_TOP_MMPLL_D4, "mmpll_d4",
			"mmpll", 1, 4),
	FACTOR(CLK_TOP_MMPLL_D4_D2, "mmpll_d4_d2",
			"mmpll", 1, 8),
	FACTOR(CLK_TOP_MMPLL_D5_D2, "mmpll_d5_d2",
			"mmpll", 1, 10),
	FACTOR(CLK_TOP_MMPLL_D6, "mmpll_d6",
			"mmpll", 1, 6),
	FACTOR(CLK_TOP_MMPLL_D6_D2, "mmpll_d6_d2",
			"mmpll", 1, 12),
	FACTOR(CLK_TOP_MMPLL_D7, "mmpll_d7",
			"mmpll", 1, 7),
	FACTOR(CLK_TOP_MMPLL_D9, "mmpll_d9",
			"mmpll", 1, 9),
	FACTOR(CLK_TOP_MAINPLL_D3, "mainpll_d3",
			"mainpll", 1, 3),
	FACTOR(CLK_TOP_MAINPLL_D4, "mainpll_d4",
			"mainpll", 1, 4),
	FACTOR(CLK_TOP_MAINPLL_D4_D2, "mainpll_d4_d2",
			"mainpll", 1, 8),
	FACTOR(CLK_TOP_MAINPLL_D4_D4, "mainpll_d4_d4",
			"mainpll", 1, 16),
	FACTOR(CLK_TOP_MAINPLL_D4_D8, "mainpll_d4_d8",
			"mainpll", 43, 1375),
	FACTOR(CLK_TOP_MAINPLL_D4_D16, "mainpll_d4_d16",
			"mainpll", 64, 4099),
	FACTOR(CLK_TOP_MAINPLL_D5, "mainpll_d5",
			"mainpll", 1, 5),
	FACTOR(CLK_TOP_MAINPLL_D5_D2, "mainpll_d5_d2",
			"mainpll", 1, 10),
	FACTOR(CLK_TOP_MAINPLL_D5_D4, "mainpll_d5_d4",
			"mainpll", 1, 20),
	FACTOR(CLK_TOP_MAINPLL_D5_D8, "mainpll_d5_d8",
			"mainpll", 1, 40),
	FACTOR(CLK_TOP_MAINPLL_D6, "mainpll_d6",
			"mainpll", 1, 6),
	FACTOR(CLK_TOP_MAINPLL_D6_D2, "mainpll_d6_d2",
			"mainpll", 1, 12),
	FACTOR(CLK_TOP_MAINPLL_D6_D4, "mainpll_d6_d4",
			"mainpll", 1, 24),
	FACTOR(CLK_TOP_MAINPLL_D7, "mainpll_d7",
			"mainpll", 1, 7),
	FACTOR(CLK_TOP_MAINPLL_D7_D2, "mainpll_d7_d2",
			"mainpll", 1, 14),
	FACTOR(CLK_TOP_MAINPLL_D7_D4, "mainpll_d7_d4",
			"mainpll", 1, 28),
	FACTOR(CLK_TOP_MAINPLL_D7_D8, "mainpll_d7_d8",
			"mainpll", 1, 56),
	FACTOR(CLK_TOP_MAINPLL_D9, "mainpll_d9",
			"mainpll", 1, 9),
	FACTOR(CLK_TOP_UNIVPLL_D3, "univpll_d3",
			"univpll", 1, 3),
	FACTOR(CLK_TOP_UNIVPLL_D4, "univpll_d4",
			"univpll", 1, 4),
	FACTOR(CLK_TOP_UNIVPLL_D4_D2, "univpll_d4_d2",
			"univpll", 1, 8),
	FACTOR(CLK_TOP_UNIVPLL_D4_D4, "univpll_d4_d4",
			"univpll", 1, 16),
	FACTOR(CLK_TOP_UNIVPLL_D4_D8, "univpll_d4_d8",
			"univpll", 1, 32),
	FACTOR(CLK_TOP_UNIVPLL_D5, "univpll_d5",
			"univpll", 1, 5),
	FACTOR(CLK_TOP_UNIVPLL_D5_D2, "univpll_d5_d2",
			"univpll", 1, 10),
	FACTOR(CLK_TOP_UNIVPLL_D5_D4, "univpll_d5_d4",
			"univpll", 1, 20),
	FACTOR(CLK_TOP_UNIVPLL_D6, "univpll_d6",
			"univpll", 1, 6),
	FACTOR(CLK_TOP_UNIVPLL_D6_D2, "univpll_d6_d2",
			"univpll", 1, 12),
	FACTOR(CLK_TOP_UNIVPLL_D6_D4, "univpll_d6_d4",
			"univpll", 1, 24),
	FACTOR(CLK_TOP_UNIVPLL_D6_D8, "univpll_d6_d8",
			"univpll", 1, 48),
	FACTOR(CLK_TOP_UNIVPLL_D6_D16, "univpll_d6_d16",
			"univpll", 1, 96),
	FACTOR(CLK_TOP_UNIVPLL_D7, "univpll_d7",
			"univpll", 1, 7),
	FACTOR(CLK_TOP_UNIVPLL_D7_D2, "univpll_d7_d2",
			"univpll", 1, 14),
	FACTOR(CLK_TOP_UNIVPLL_192M, "univpll_192m_ck",
			"univpll", 1, 13),
	FACTOR(CLK_TOP_UNIVPLL_192M_D2, "univpll_192m_d2",
			"univpll", 1, 26),
	FACTOR(CLK_TOP_UNIVPLL_192M_D4, "univpll_192m_d4",
			"univpll", 1, 52),
	FACTOR(CLK_TOP_UNIVPLL_192M_D8, "univpll_192m_d8",
			"univpll", 1, 104),
	FACTOR(CLK_TOP_UNIVPLL_192M_D10, "univpll_192m_d10",
			"univpll", 1, 130),
	FACTOR(CLK_TOP_UNIVPLL_192M_D16, "univpll_192m_d16",
			"univpll", 1, 208),
	FACTOR(CLK_TOP_UNIVPLL_192M_D32, "univpll_192m_d32",
			"univpll", 1, 416),
	FACTOR(CLK_TOP_MSDCPLL, "msdcpll_ck",
			"msdcpll", 1, 1),
	FACTOR(CLK_TOP_MSDCPLL_D2, "msdcpll_d2",
			"msdcpll", 1, 2),
	FACTOR(CLK_TOP_APLL1, "apll1_ck",
			"apll1", 1, 1),
	FACTOR(CLK_TOP_APLL1_D2, "apll1_d2",
			"apll1", 1, 2),
	FACTOR(CLK_TOP_APLL1_D4, "apll1_d4",
			"apll1", 1, 4),
	FACTOR(CLK_TOP_APLL1_D8, "apll1_d8",
			"apll1", 1, 8),
	FACTOR(CLK_TOP_APLL2, "apll2_ck",
			"apll2", 1, 1),
	FACTOR(CLK_TOP_APLL2_D2, "apll2_d2",
			"apll2", 1, 2),
	FACTOR(CLK_TOP_APLL2_D4, "apll2_d4",
			"apll2", 1, 4),
	FACTOR(CLK_TOP_APLL2_D8, "apll2_d8",
			"apll2", 1, 8),
	FACTOR(CLK_TOP_ADSPPLL, "adsppll_ck",
			"adsppll", 1, 1),
	FACTOR(CLK_TOP_EMIPLL, "emipll_ck",
			"emipll", 1, 1),
	FACTOR(CLK_TOP_IMGPLL_D2, "imgpll_d2",
			"imgpll", 1, 2),
	FACTOR(CLK_TOP_IMGPLL_D5, "imgpll_d5",
			"imgpll", 1, 5),
	FACTOR(CLK_TOP_UFSPLL_D2, "ufspll_d2",
			"ufspll", 1, 2),
	FACTOR(CLK_TOP_OSC, "osc_ck",
			"ulposc", 1, 1),
	FACTOR(CLK_TOP_ULPOSC, "ulposc_ck",
			"ulposc", 1, 1),
	FACTOR(CLK_TOP_OSC_D2, "osc_d2",
			"ulposc", 1, 2),
	FACTOR(CLK_TOP_OSC_D2P5, "osc_d2p5",
			"ulposc", 2, 5),
	FACTOR(CLK_TOP_OSC_D3, "osc_d3",
			"ulposc", 1, 3),
	FACTOR(CLK_TOP_OSC_D4, "osc_d4",
			"ulposc", 1, 4),
	FACTOR(CLK_TOP_OSC_D5, "osc_d5",
			"ulposc", 1, 5),
	FACTOR(CLK_TOP_OSC_D7, "osc_d7",
			"ulposc", 1, 7),
	FACTOR(CLK_TOP_OSC_D8, "osc_d8",
			"ulposc", 1, 8),
	FACTOR(CLK_TOP_OSC_D16, "osc_d16",
			"ulposc", 61, 973),
	FACTOR(CLK_TOP_OSC_D10, "osc_d10",
			"ulposc", 1, 10),
	FACTOR(CLK_TOP_OSC_D20, "osc_d20",
			"ulposc", 1, 20),
	FACTOR(CLK_TOP_OSC2_D4, "osc2_d4",
			"ulposc2", 1, 4),
	FACTOR(CLK_TOP_F26M, "f26m_ck",
			"clk26m", 1, 1),
	FACTOR(CLK_TOP_AXI, "axi_ck",
			"axi_sel", 1, 1),
	FACTOR(CLK_TOP_P_AXI, "peri_axi_ck",
			"peri_axi_sel", 1, 1),
	FACTOR(CLK_TOP_DISP0, "disp0_ck",
			"disp0_sel", 1, 1),
	FACTOR(CLK_TOP_MDP0, "mdp0_ck",
			"mdp0_sel", 1, 1),
	FACTOR(CLK_TOP_MMINFRA, "mminfra_ck",
			"mminfra_sel", 1, 1),
	FACTOR(CLK_TOP_DSP, "dsp_ck",
			"dsp_sel", 1, 1),
	FACTOR(CLK_TOP_UART, "uart_ck",
			"uart_sel", 1, 1),
	FACTOR(CLK_TOP_SPI, "spi_ck",
			"spi_sel", 1, 1),
	FACTOR(CLK_TOP_MSDC30_1, "msdc30_1_ck",
			"msdc30_1_sel", 1, 1),
	FACTOR(CLK_TOP_AUDIO, "audio_ck",
			"audio_sel", 1, 1),
	FACTOR(CLK_TOP_AUD_INTBUS, "aud_intbus_ck",
			"aud_intbus_sel", 1, 1),
	FACTOR(CLK_TOP_DISP_PWM, "disp_pwm_ck",
			"disp_pwm_sel", 1, 1),
	FACTOR(CLK_TOP_USB_TOP, "usb_ck",
			"usb_sel", 1, 1),
	FACTOR(CLK_TOP_USB_XHCI, "ssusb_xhci_ck",
			"ssusb_xhci_sel", 1, 1),
	FACTOR(CLK_TOP_I2C, "i2c_ck",
			"i2c_sel", 1, 1),
	FACTOR(CLK_TOP_AUD_ENGEN1, "aud_engen1_ck",
			"aud_engen1_sel", 1, 1),
	FACTOR(CLK_TOP_AUD_ENGEN2, "aud_engen2_ck",
			"aud_engen2_sel", 1, 1),
	FACTOR(CLK_TOP_AES_UFSFDE, "aes_ufsfde_ck",
			"aes_ufsfde_sel", 1, 1),
	FACTOR(CLK_TOP_UFS, "ufs_ck",
			"ufs_sel", 1, 1),
	FACTOR(CLK_TOP_AUD_1, "aud_1_ck",
			"aud_1_sel", 1, 1),
	FACTOR(CLK_TOP_DPMAIF_MAIN, "dpmaif_main_ck",
			"dpmaif_main_sel", 1, 1),
	FACTOR(CLK_TOP_VENC, "venc_ck",
			"venc_sel", 1, 1),
	FACTOR(CLK_TOP_VDEC, "vdec_ck",
			"vdec_sel", 1, 1),
	FACTOR(CLK_TOP_PWM, "pwm_ck",
			"pwm_sel", 1, 1),
	FACTOR(CLK_TOP_AUDIO_H, "audio_h_ck",
			"audio_h_sel", 1, 1),
	FACTOR(CLK_TOP_CCU_AHB, "ccu_ahb_ck",
			"ccu_ahb_sel", 1, 1),
	FACTOR(CLK_TOP_IMG1, "img1_ck",
			"img1_sel", 1, 1),
	FACTOR(CLK_TOP_IPE, "ipe_ck",
			"ipe_sel", 1, 1),
	FACTOR(CLK_TOP_CAM, "cam_ck",
			"cam_sel", 1, 1),
	FACTOR(CLK_TOP_CCUSYS, "ccusys_ck",
			"ccusys_sel", 1, 1),
	FACTOR(CLK_TOP_CAMTM, "camtm_ck",
			"camtm_sel", 1, 1),
	FACTOR(CLK_TOP_IMGAVS, "imgavs_ck",
			"tck_26m_mx9_ck", 1, 1),
	FACTOR(CLK_TOP_I2C_PSEUDO, "i2c_pseudo_ck",
			"ifrao_i2c_dummy", 1, 1),
};

static const char * const vlp_scp_vlp_parents[] = {
	"tck_26m_mx9_ck",
	"univpll_d4",
	"univpll_d3",
	"mainpll_d3",
	"univpll_d6",
	"apll1_ck",
	"mainpll_d4",
	"mainpll_d7",
	"osc_d10"
};

static const char * const vlp_pwrap_ulposc_parents[] = {
	"tck_26m_mx9_ck",
	"osc_d10",
	"osc_d7",
	"osc_d8",
	"osc_d16",
	"mainpll_d7_d8"
};

static const char * const vlp_26m_gpt_vlp_parents[] = {
	"tck_26m_mx9_ck",
	"osc_d10"
};

static const char * const vlp_dxcc_vlp_parents[] = {
	"tck_26m_mx9_ck",
	"mainpll_d4_d2",
	"mainpll_d4_d4",
	"mainpll_d4_d8",
	"osc_d10"
};

static const char * const vlp_spmi_p_parents[] = {
	"tck_26m_mx9_ck",
	"f26m_d2",
	"osc_d8",
	"osc_d10",
	"osc_d16",
	"osc_d7",
	"clkrtc",
	"mainpll_d7_d8"
};

static const char * const vlp_spmi_m_parents[] = {
	"tck_26m_mx9_ck",
	"f26m_d2",
	"osc_d8",
	"osc_d10",
	"osc_d16",
	"osc_d7",
	"clkrtc",
	"mainpll_d7_d8"
};

static const char * const vlp_dvfsrc_parents[] = {
	"tck_26m_mx9_ck",
	"osc_d10"
};

static const char * const vlp_pwm_vlp_parents[] = {
	"tck_26m_mx9_ck",
	"osc_d4",
	"clkrtc",
	"osc_d10"
};

static const char * const vlp_axi_vlp_parents[] = {
	"tck_26m_mx9_ck",
	"osc_d10",
	"osc_d2",
	"mainpll_d7_d4",
	"mainpll_d7_d2"
};

static const char * const vlp_dbg_26m_vlp_parents[] = {
	"tck_26m_mx9_ck",
	"osc_d10"
};

static const char * const vlp_stmr26m_vlp_parents[] = {
	"tck_26m_mx9_ck",
	"osc_d10"
};

static const char * const vlp_sspm_vlp_parents[] = {
	"tck_26m_mx9_ck",
	"osc_d10",
	"mainpll_d5_d2",
	"osc_ck",
	"mainpll_d6"
};

static const char * const vlp_sspm_f26m_parents[] = {
	"tck_26m_mx9_ck",
	"osc_d10"
};

static const char * const vlp_srck_parents[] = {
	"tck_26m_mx9_ck",
	"osc_d10"
};

static const char * const vlp_scp_spi_parents[] = {
	"tck_26m_mx9_ck",
	"mainpll_d7_d2",
	"mainpll_d5_d4",
	"osc_d10"
};

static const char * const vlp_scp_iic_parents[] = {
	"tck_26m_mx9_ck",
	"mainpll_d7_d2",
	"mainpll_d5_d4",
	"osc_d10"
};

static const char * const vlp_psvlp_parents[] = {
	"tck_26m_mx9_ck",
	"univpll_d3",
	"mainpll_d7"
};

static const struct mtk_mux vlp_ck_muxes[] = {
	/* VLP_CLK_CFG_0 */
	MUX_GATE_CLR_SET_UPD(CLK_VLP_CK_SCP_VLP_SEL, "vlp_scp_vlp_sel",
		vlp_scp_vlp_parents, VLP_CLK_CFG_0, VLP_CLK_CFG_0_SET,
		VLP_CLK_CFG_0_CLR, 0, 4,
		7, VLP_CLK_CFG_UPDATE,
		TOP_MUX_SCP_VLP_SHIFT),
	MUX_CLR_SET_UPD(CLK_VLP_CK_PWRAP_ULPOSC_SEL, "vlp_pwrap_ulposc_sel",
		vlp_pwrap_ulposc_parents, VLP_CLK_CFG_0, VLP_CLK_CFG_0_SET,
		VLP_CLK_CFG_0_CLR, 8, 3,
		VLP_CLK_CFG_UPDATE, TOP_MUX_PWRAP_ULPOSC_SHIFT),
	MUX_CLR_SET_UPD(CLK_VLP_CK_26M_GPT_VLP_SEL, "vlp_26m_gpt_vlp_sel",
		vlp_26m_gpt_vlp_parents, VLP_CLK_CFG_0, VLP_CLK_CFG_0_SET,
		VLP_CLK_CFG_0_CLR, 16, 1,
		VLP_CLK_CFG_UPDATE, TOP_MUX_26M_APXGPT_CLK_VLP_SHIFT),
	MUX_CLR_SET_UPD(CLK_VLP_CK_DXCC_VLP_SEL, "vlp_dxcc_vlp_sel",
		vlp_dxcc_vlp_parents, VLP_CLK_CFG_0, VLP_CLK_CFG_0_SET,
		VLP_CLK_CFG_0_CLR, 24, 3,
		VLP_CLK_CFG_UPDATE, TOP_MUX_DXCC_VLP_SHIFT),
	/* VLP_CLK_CFG_1 */
	MUX_CLR_SET_UPD(CLK_VLP_CK_SPMI_P_MST_SEL, "vlp_spmi_p_sel",
		vlp_spmi_p_parents, VLP_CLK_CFG_1, VLP_CLK_CFG_1_SET,
		VLP_CLK_CFG_1_CLR, 0, 3,
		VLP_CLK_CFG_UPDATE, TOP_MUX_SPMI_P_MST_SHIFT),
	MUX_CLR_SET_UPD(CLK_VLP_CK_SPMI_M_MST_SEL, "vlp_spmi_m_sel",
		vlp_spmi_m_parents, VLP_CLK_CFG_1, VLP_CLK_CFG_1_SET,
		VLP_CLK_CFG_1_CLR, 8, 3,
		VLP_CLK_CFG_UPDATE, TOP_MUX_SPMI_M_MST_SHIFT),
	MUX_CLR_SET_UPD(CLK_VLP_CK_DVFSRC_SEL, "vlp_dvfsrc_sel",
		vlp_dvfsrc_parents, VLP_CLK_CFG_1, VLP_CLK_CFG_1_SET,
		VLP_CLK_CFG_1_CLR, 16, 1,
		VLP_CLK_CFG_UPDATE, TOP_MUX_DVFSRC_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_VLP_CK_PWM_VLP_SEL, "vlp_pwm_vlp_sel",
		vlp_pwm_vlp_parents, VLP_CLK_CFG_1, VLP_CLK_CFG_1_SET,
		VLP_CLK_CFG_1_CLR, 24, 2,
		31, VLP_CLK_CFG_UPDATE,
		TOP_MUX_PWM_VLP_SHIFT),
	/* VLP_CLK_CFG_2 */
	MUX_CLR_SET_UPD(CLK_VLP_CK_AXI_VLP_SEL, "vlp_axi_vlp_sel",
		vlp_axi_vlp_parents, VLP_CLK_CFG_2, VLP_CLK_CFG_2_SET,
		VLP_CLK_CFG_2_CLR, 0, 3,
		VLP_CLK_CFG_UPDATE, TOP_MUX_AXI_VLP_SHIFT),
	MUX_CLR_SET_UPD(CLK_VLP_CK_DBG_26M_VLP_SEL, "vlp_dbg_26m_vlp_sel",
		vlp_dbg_26m_vlp_parents, VLP_CLK_CFG_2, VLP_CLK_CFG_2_SET,
		VLP_CLK_CFG_2_CLR, 8, 1,
		VLP_CLK_CFG_UPDATE, TOP_MUX_DBGAO_26M_VLP_SHIFT),
	MUX_CLR_SET_UPD(CLK_VLP_CK_STMR26M_VLP_SEL, "vlp_stmr26m_vlp_sel",
		vlp_stmr26m_vlp_parents, VLP_CLK_CFG_2, VLP_CLK_CFG_2_SET,
		VLP_CLK_CFG_2_CLR, 16, 1,
		VLP_CLK_CFG_UPDATE, TOP_MUX_SYSTIMER_26M_VLP_SHIFT),
	MUX_CLR_SET_UPD(CLK_VLP_CK_SSPM_VLP_SEL, "vlp_sspm_vlp_sel",
		vlp_sspm_vlp_parents, VLP_CLK_CFG_2, VLP_CLK_CFG_2_SET,
		VLP_CLK_CFG_2_CLR, 24, 3,
		VLP_CLK_CFG_UPDATE, TOP_MUX_SSPM_VLP_SHIFT),
	/* VLP_CLK_CFG_3 */
	MUX_CLR_SET_UPD(CLK_VLP_CK_SSPM_F26M_SEL, "vlp_sspm_f26m_sel",
		vlp_sspm_f26m_parents, VLP_CLK_CFG_3, VLP_CLK_CFG_3_SET,
		VLP_CLK_CFG_3_CLR, 0, 1,
		VLP_CLK_CFG_UPDATE, TOP_MUX_SSPM_F26M_SHIFT),
	MUX_CLR_SET_UPD(CLK_VLP_CK_SRCK_SEL, "vlp_srck_sel",
		vlp_srck_parents, VLP_CLK_CFG_3, VLP_CLK_CFG_3_SET,
		VLP_CLK_CFG_3_CLR, 8, 1,
		VLP_CLK_CFG_UPDATE, TOP_MUX_SRCK_SHIFT),
	MUX_CLR_SET_UPD(CLK_VLP_CK_SCP_SPI_SEL, "vlp_scp_spi_sel",
		vlp_scp_spi_parents, VLP_CLK_CFG_3, VLP_CLK_CFG_3_SET,
		VLP_CLK_CFG_3_CLR, 16, 2,
		VLP_CLK_CFG_UPDATE, TOP_MUX_SCP_SPI_SHIFT),
	MUX_CLR_SET_UPD(CLK_VLP_CK_SCP_IIC_SEL, "vlp_scp_iic_sel",
		vlp_scp_iic_parents, VLP_CLK_CFG_3, VLP_CLK_CFG_3_SET,
		VLP_CLK_CFG_3_CLR, 24, 2,
		VLP_CLK_CFG_UPDATE, TOP_MUX_SCP_IIC_SHIFT),
	/* VLP_CLK_CFG_4 */
	MUX_GATE_CLR_SET_UPD(CLK_VLP_CK_PSVLP_SEL, "vlp_psvlp_sel",
		vlp_psvlp_parents, VLP_CLK_CFG_4, VLP_CLK_CFG_4_SET,
		VLP_CLK_CFG_4_CLR, 0, 2,
		7, VLP_CLK_CFG_UPDATE,
		TOP_MUX_PSVLP_SHIFT),
};

static const char * const axi_parents[] = {
	"tck_26m_mx9_ck",
	"mainpll_d4_d4",
	"mainpll_d7_d2",
	"mainpll_d4_d2",
	"mainpll_d5_d2",
	"mainpll_d6_d2",
	"osc_d4"
};

static const char * const peri_axi_parents[] = {
	"tck_26m_mx9_ck",
	"mainpll_d4_d4",
	"mainpll_d7_d2",
	"mainpll_d4_d2",
	"mainpll_d5_d2",
	"mainpll_d6_d2",
	"osc_d4"
};

static const char * const ufs_haxi_parents[] = {
	"f26m_d2",
	"mainpll_d4_d8",
	"mainpll_d7_d4",
	"mainpll_d4_d4",
	"mainpll_d5_d4",
	"mainpll_d6_d4",
	"osc_d8"
};

static const char * const bus_aximem_parents[] = {
	"tck_26m_mx9_ck",
	"mainpll_d7_d2",
	"mainpll_d5_d2",
	"mainpll_d4_d2",
	"mainpll_d6"
};

static const char * const disp0_parents[] = {
	"tck_26m_mx9_ck",
	"univpll_d6_d2",
	"mainpll_d5_d2",
	"mmpll_d6_d2",
	"univpll_d5_d2",
	"univpll_d4_d2",
	"mmpll_d7",
	"univpll_d6",
	"mmpll_d6",
	"mainpll_d4",
	"univpll_d4",
	"imgpll_d2",
	"mmpll_d5_d2"
};

static const char * const mdp0_parents[] = {
	"tck_26m_mx9_ck",
	"mainpll_d5_d2",
	"mmpll_d6_d2",
	"mainpll_d4_d2",
	"mmpll_d4_d2",
	"mainpll_d6",
	"univpll_d6",
	"mmpll_d6",
	"mainpll_d4",
	"univpll_d4",
	"imgpll_d2",
	"mmpll_d5_d2"
};

static const char * const mminfra_parents[] = {
	"tck_26m_mx9_ck",
	"osc_d2",
	"mainpll_d5_d2",
	"mmpll_d6_d2",
	"mainpll_d4_d2",
	"mmpll_d4_d2",
	"univpll_d6",
	"mmpll_d6",
	"univpll_d5",
	"mainpll_d4",
	"univpll_d4",
	"imgpll_d2",
	"mmpll_d5_d2"
};

static const char * const mmup_parents[] = {
	"tck_26m_mx9_ck",
	"mainpll_d5_d2",
	"mmpll_d4_d2",
	"univpll_d4",
	"mmpll_d4",
	"mainpll_d3"
};

static const char * const dsp_parents[] = {
	"tck_26m_mx9_ck",
	"univpll_d6_d2",
	"univpll_d4_d2",
	"univpll_d5",
	"univpll_d4",
	"mmpll_d4",
	"mainpll_d3",
	"univpll_d3"
};

static const char * const camtg_parents[] = {
	"tck_26m_mx9_ck",
	"f26m_d2",
	"univpll_192m_d32",
	"univpll_192m_d16",
	"univpll_192m_d10",
	"univpll_192m_d8",
	"univpll_d6_d16",
	"univpll_d6_d8",
	"osc_d20",
	"osc_d16",
	"osc_d10"
};

static const char * const camtg2_parents[] = {
	"tck_26m_mx9_ck",
	"f26m_d2",
	"univpll_192m_d32",
	"univpll_192m_d16",
	"univpll_192m_d10",
	"univpll_192m_d8",
	"univpll_d6_d16",
	"univpll_d6_d8",
	"osc_d20",
	"osc_d16",
	"osc_d10"
};

static const char * const camtg3_parents[] = {
	"tck_26m_mx9_ck",
	"f26m_d2",
	"univpll_192m_d32",
	"univpll_192m_d16",
	"univpll_192m_d10",
	"univpll_192m_d8",
	"univpll_d6_d16",
	"univpll_d6_d8",
	"osc_d20",
	"osc_d16",
	"osc_d10"
};

static const char * const camtg4_parents[] = {
	"tck_26m_mx9_ck",
	"f26m_d2",
	"univpll_192m_d32",
	"univpll_192m_d16",
	"univpll_192m_d10",
	"univpll_192m_d8",
	"univpll_d6_d16",
	"univpll_d6_d8",
	"osc_d20",
	"osc_d16",
	"osc_d10"
};

static const char * const camtg5_parents[] = {
	"tck_26m_mx9_ck",
	"f26m_d2",
	"univpll_192m_d32",
	"univpll_192m_d16",
	"univpll_192m_d10",
	"univpll_192m_d8",
	"univpll_d6_d16",
	"univpll_d6_d8",
	"osc_d20",
	"osc_d16",
	"osc_d10"
};

static const char * const camtg6_parents[] = {
	"tck_26m_mx9_ck",
	"f26m_d2",
	"univpll_192m_d32",
	"univpll_192m_d16",
	"univpll_192m_d10",
	"univpll_192m_d8",
	"univpll_d6_d16",
	"univpll_d6_d8",
	"osc_d20",
	"osc_d16",
	"osc_d10"
};

static const char * const uart_parents[] = {
	"tck_26m_mx9_ck",
	"univpll_192m_d4",
	"univpll_d6_d8",
	"univpll_192m_d2"
};

static const char * const spi_parents[] = {
	"tck_26m_mx9_ck",
	"univpll_d6_d2",
	"mainpll_d6_d2",
	"univpll_d4_d4",
	"mainpll_d4_d4",
	"univpll_d5_d4",
	"univpll_d6_d4",
	"mainpll_d7_d4"
};

static const char * const msdc_macro_parents[] = {
	"tck_26m_mx9_ck",
	"msdcpll_ck",
	"univpll_d6_d4"
};

static const char * const msdc30_1_parents[] = {
	"tck_26m_mx9_ck",
	"univpll_d6_d2",
	"mainpll_d6_d2",
	"mainpll_d7_d2",
	"msdcpll_d2"
};

static const char * const msdc30_2_parents[] = {
	"tck_26m_mx9_ck",
	"univpll_d6_d2",
	"mainpll_d6_d2",
	"mainpll_d7_d2",
	"msdcpll_d2"
};

static const char * const audio_parents[] = {
	"tck_26m_mx9_ck",
	"mainpll_d5_d8",
	"mainpll_d7_d8",
	"mainpll_d4_d16"
};

static const char * const aud_intbus_parents[] = {
	"tck_26m_mx9_ck",
	"mainpll_d4_d4",
	"mainpll_d7_d4"
};

static const char * const atb_parents[] = {
	"tck_26m_mx9_ck",
	"mainpll_d4_d2",
	"mainpll_d5_d2"
};

static const char * const disp_pwm_parents[] = {
	"tck_26m_mx9_ck",
	"univpll_d6_d4",
	"osc_d2",
	"osc_d4",
	"osc_d16",
	"univpll_d5_d4",
	"mainpll_d4_d4"
};

static const char * const usb_parents[] = {
	"tck_26m_mx9_ck",
	"univpll_d5_d4",
	"univpll_d6_d4",
	"univpll_d5_d2"
};

static const char * const ssusb_xhci_parents[] = {
	"tck_26m_mx9_ck",
	"univpll_d5_d4",
	"univpll_d6_d4",
	"univpll_d5_d2"
};

static const char * const i2c_parents[] = {
	"tck_26m_mx9_ck",
	"mainpll_d4_d8",
	"univpll_d5_d4",
	"mainpll_d4_d4"
};

static const char * const seninf_parents[] = {
	"tck_26m_mx9_ck",
	"univpll_d6_d2",
	"mainpll_d9",
	"univpll_d4_d2",
	"univpll_d7",
	"univpll_d6",
	"mmpll_d6",
	"univpll_d5",
	"osc_d5",
	"osc_d4",
	"osc_d2p5",
	"osc_d2"
};

static const char * const seninf1_parents[] = {
	"tck_26m_mx9_ck",
	"univpll_d6_d2",
	"mainpll_d9",
	"univpll_d4_d2",
	"univpll_d7",
	"univpll_d6",
	"mmpll_d6",
	"univpll_d5",
	"osc_d5",
	"osc_d4",
	"osc_d2p5",
	"osc_d2"
};

static const char * const seninf2_parents[] = {
	"tck_26m_mx9_ck",
	"univpll_d6_d2",
	"mainpll_d9",
	"univpll_d4_d2",
	"univpll_d7",
	"univpll_d6",
	"mmpll_d6",
	"univpll_d5",
	"osc_d5",
	"osc_d4",
	"osc_d2p5",
	"osc_d2"
};

static const char * const seninf3_parents[] = {
	"tck_26m_mx9_ck",
	"univpll_d6_d2",
	"mainpll_d9",
	"univpll_d4_d2",
	"univpll_d7",
	"univpll_d6",
	"mmpll_d6",
	"univpll_d5",
	"osc_d5",
	"osc_d4",
	"osc_d2p5",
	"osc_d2"
};

static const char * const aud_engen1_parents[] = {
	"tck_26m_mx9_ck",
	"apll1_d2",
	"apll1_d4",
	"apll1_d8"
};

static const char * const aud_engen2_parents[] = {
	"tck_26m_mx9_ck",
	"apll2_d2",
	"apll2_d4",
	"apll2_d8"
};

static const char * const aes_ufsfde_parents[] = {
	"tck_26m_mx9_ck",
	"mainpll_d4",
	"mainpll_d4_d2",
	"mainpll_d6",
	"mainpll_d4_d4",
	"univpll_d4_d2",
	"univpll_d6"
};

static const char * const ufs_parents[] = {
	"tck_26m_mx9_ck",
	"mainpll_d4_d4",
	"mainpll_d4_d8",
	"univpll_d4_d4",
	"mainpll_d6_d2",
	"mainpll_d5_d2",
	"msdcpll_d2",
	"univpll_d6_d2"
};

static const char * const ufs_mbist_parents[] = {
	"tck_26m_mx9_ck",
	"mainpll_d4_d2",
	"univpll_d4_d2",
	"ufspll_d2"
};

static const char * const aud_1_parents[] = {
	"tck_26m_mx9_ck",
	"apll1_ck"
};

static const char * const aud_2_parents[] = {
	"tck_26m_mx9_ck",
	"apll2_ck"
};

static const char * const adsp_parents[] = {
	"tck_26m_mx9_ck",
	"mainpll_d6",
	"mainpll_d5_d2",
	"univpll_d4_d4",
	"univpll_d4",
	"univpll_d6",
	"ulposc_ck",
	"adsppll_ck"
};

static const char * const dpmaif_main_parents[] = {
	"tck_26m_mx9_ck",
	"univpll_d5",
	"mainpll_d5",
	"univpll_d6",
	"univpll_d4_d4",
	"mainpll_d6",
	"mainpll_d4_d2",
	"univpll_d4_d2"
};

static const char * const venc_parents[] = {
	"tck_26m_mx9_ck",
	"mmpll_d4_d2",
	"mainpll_d6",
	"univpll_d4_d2",
	"mainpll_d4_d2",
	"univpll_d6",
	"mmpll_d6",
	"mainpll_d5_d2",
	"mainpll_d6_d2",
	"mmpll_d9",
	"mmpll_d4",
	"mainpll_d4",
	"univpll_d4",
	"univpll_d5",
	"univpll_d5_d2",
	"mainpll_d5"
};

static const char * const pwm_parents[] = {
	"tck_26m_mx9_ck",
	"univpll_d4_d8"
};

static const char * const audio_h_parents[] = {
	"tck_26m_mx9_ck",
	"univpll_d7_d2",
	"apll1_ck",
	"apll2_ck"
};

static const char * const mcupm_parents[] = {
	"tck_26m_mx9_ck",
	"mainpll_d5_d2",
	"mainpll_d6_d2"
};

static const char * const mem_sub_parents[] = {
	"tck_26m_mx9_ck",
	"univpll_d4_d4",
	"mainpll_d6_d2",
	"mainpll_d5_d2",
	"mainpll_d4_d2",
	"mainpll_d6",
	"mmpll_d7",
	"mainpll_d5",
	"univpll_d5",
	"mainpll_d4",
	"univpll_d4"
};

static const char * const peri_mem_parents[] = {
	"tck_26m_mx9_ck",
	"univpll_d4_d4",
	"mainpll_d5_d2",
	"mainpll_d4_d2",
	"mainpll_d6",
	"univpll_d6",
	"univpll_d5",
	"mainpll_d4"
};

static const char * const ufs_mem_parents[] = {
	"tck_26m_mx9_ck",
	"univpll_d4_d4",
	"mainpll_d5_d2",
	"mainpll_d4_d2",
	"mainpll_d6",
	"univpll_d6",
	"univpll_d5",
	"mainpll_d4"
};

static const char * const emi_n_parents[] = {
	"tck_26m_mx9_ck",
	"mainpll_d6_d2",
	"osc_d2",
	"emipll_ck"
};

static const char * const dsi_occ_parents[] = {
	"tck_26m_mx9_ck",
	"univpll_d6_d2",
	"univpll_d5_d2",
	"univpll_d4_d2"
};

static const char * const ccu_ahb_parents[] = {
	"tck_26m_mx9_ck",
	"osc2_d4",
	"ulposc_ck",
	"mainpll_d4",
	"univpll_d5",
	"univpll_d6",
	"univpll_d4_d2",
	"mainpll_d4_d2"
};

static const char * const ap2conn_host_parents[] = {
	"tck_26m_mx9_ck",
	"mainpll_d7_d4"
};

static const char * const ccusys_parents[] = {
	"tck_26m_mx9_ck",
	"ulposc_ck",
	"osc2_d4",
	"mmpll_d7",
	"mmpll_d6",
	"mainpll_d4",
	"univpll_d5",
	"univpll_d6",
	"univpll_d4_d2",
	"osc_d2",
	"mainpll_d4_d2"
};

static const char * const camtm_parents[] = {
	"tck_26m_mx9_ck",
	"osc2_d4",
	"osc_d2",
	"univpll_d6_d2",
	"univpll_d6_d4"
};

static const char * const mcu_acp_parents[] = {
	"tck_26m_mx9_ck",
	"mainpll_d4",
	"univpll_d4",
	"univpll_d4_d2",
	"univpll_192m_ck"
};

static const char * const csi_occ_scan_parents[] = {
	"univpll_d6_d2",
	"univpll_d4_d2",
	"univpll_d7"
};

static const char * const ipswest_parents[] = {
	"tck_26m_mx9_ck",
	"univpll_d3",
	"univpll_d4",
	"univpll_d4_d2"
};

static const char * const ipsnorth_parents[] = {
	"tck_26m_mx9_ck",
	"univpll_d3",
	"univpll_d4",
	"univpll_d4_d2"
};

static const char * const axi_l3gic_parents[] = {
	"tck_26m_mx9_ck",
	"mainpll_d7_d2"
};

static const struct mtk_mux top_muxes[] = {
	/* CLK_CFG_0 */
	MUX_CLR_SET_UPD(CLK_TOP_AXI_SEL, "axi_sel",
		axi_parents, CLK_CFG_0, CLK_CFG_0_SET,
		CLK_CFG_0_CLR, 0, 3,
		CLK_CFG_UPDATE, TOP_MUX_AXI_SHIFT),
	MUX_CLR_SET_UPD(CLK_TOP_P_AXI_SEL, "peri_axi_sel",
		peri_axi_parents, CLK_CFG_0, CLK_CFG_0_SET,
		CLK_CFG_0_CLR, 8, 3,
		CLK_CFG_UPDATE, TOP_MUX_PERI_HD_FAXI_SHIFT),
	MUX_CLR_SET_UPD(CLK_TOP_U_HAXI_SEL, "ufs_haxi_sel",
		ufs_haxi_parents, CLK_CFG_0, CLK_CFG_0_SET,
		CLK_CFG_0_CLR, 16, 3,
		CLK_CFG_UPDATE, TOP_MUX_UFS_HD_HAXI_SHIFT),
	MUX_CLR_SET_UPD(CLK_TOP_BUS_AXIMEM_SEL, "bus_aximem_sel",
		bus_aximem_parents, CLK_CFG_0, CLK_CFG_0_SET,
		CLK_CFG_0_CLR, 24, 3,
		CLK_CFG_UPDATE, TOP_MUX_BUS_AXIMEM_SHIFT),
	/* CLK_CFG_1 */
	MUX_GATE_CLR_SET_UPD(CLK_TOP_DISP0_SEL, "disp0_sel",
		disp0_parents, CLK_CFG_1, CLK_CFG_1_SET,
		CLK_CFG_1_CLR, 0, 4,
		7, CLK_CFG_UPDATE,
		TOP_MUX_DISP0_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_MDP0_SEL, "mdp0_sel",
		mdp0_parents, CLK_CFG_1, CLK_CFG_1_SET,
		CLK_CFG_1_CLR, 8, 4,
		15, CLK_CFG_UPDATE,
		TOP_MUX_MDP0_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_MMINFRA_SEL, "mminfra_sel",
		mminfra_parents, CLK_CFG_1, CLK_CFG_1_SET,
		CLK_CFG_1_CLR, 16, 4,
		23, CLK_CFG_UPDATE,
		TOP_MUX_MMINFRA_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_MMUP_SEL, "mmup_sel",
		mmup_parents, CLK_CFG_1, CLK_CFG_1_SET,
		CLK_CFG_1_CLR, 24, 3,
		31, CLK_CFG_UPDATE,
		TOP_MUX_MMUP_SHIFT),
	/* CLK_CFG_2 */
	/* CLK_CFG_4 */
	MUX_GATE_CLR_SET_UPD(CLK_TOP_CAMTG_SEL, "camtg_sel",
		camtg_parents, CLK_CFG_4, CLK_CFG_4_SET,
		CLK_CFG_4_CLR, 0, 4,
		7, CLK_CFG_UPDATE,
		TOP_MUX_CAMTG_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_CAMTG2_SEL, "camtg2_sel",
		camtg2_parents, CLK_CFG_4, CLK_CFG_4_SET,
		CLK_CFG_4_CLR, 8, 4,
		15, CLK_CFG_UPDATE,
		TOP_MUX_CAMTG2_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_CAMTG3_SEL, "camtg3_sel",
		camtg3_parents, CLK_CFG_4, CLK_CFG_4_SET,
		CLK_CFG_4_CLR, 16, 4,
		23, CLK_CFG_UPDATE,
		TOP_MUX_CAMTG3_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_CAMTG4_SEL, "camtg4_sel",
		camtg4_parents, CLK_CFG_4, CLK_CFG_4_SET,
		CLK_CFG_4_CLR, 24, 4,
		31, CLK_CFG_UPDATE,
		TOP_MUX_CAMTG4_SHIFT),
	/* CLK_CFG_5 */
	MUX_GATE_CLR_SET_UPD(CLK_TOP_CAMTG5_SEL, "camtg5_sel",
		camtg5_parents, CLK_CFG_5, CLK_CFG_5_SET,
		CLK_CFG_5_CLR, 0, 4,
		7, CLK_CFG_UPDATE,
		TOP_MUX_CAMTG5_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_CAMTG6_SEL, "camtg6_sel",
		camtg6_parents, CLK_CFG_5, CLK_CFG_5_SET,
		CLK_CFG_5_CLR, 8, 4,
		15, CLK_CFG_UPDATE,
		TOP_MUX_CAMTG6_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_UART_SEL, "uart_sel",
		uart_parents, CLK_CFG_5, CLK_CFG_5_SET,
		CLK_CFG_5_CLR, 16, 2,
		23, CLK_CFG_UPDATE,
		TOP_MUX_UART_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_SPI_SEL, "spi_sel",
		spi_parents, CLK_CFG_5, CLK_CFG_5_SET,
		CLK_CFG_5_CLR, 24, 3,
		31, CLK_CFG_UPDATE,
		TOP_MUX_SPI_SHIFT),
	/* CLK_CFG_6 */
	MUX_GATE_CLR_SET_UPD(CLK_TOP_MSDC_MACRO_SEL, "msdc_macro_sel",
		msdc_macro_parents, CLK_CFG_6, CLK_CFG_6_SET,
		CLK_CFG_6_CLR, 0, 2,
		7, CLK_CFG_UPDATE,
		TOP_MUX_MSDC_MACRO_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_MSDC30_1_SEL, "msdc30_1_sel",
		msdc30_1_parents, CLK_CFG_6, CLK_CFG_6_SET,
		CLK_CFG_6_CLR, 8, 3,
		15, CLK_CFG_UPDATE,
		TOP_MUX_MSDC30_1_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_MSDC30_2_SEL, "msdc30_2_sel",
		msdc30_2_parents, CLK_CFG_6, CLK_CFG_6_SET,
		CLK_CFG_6_CLR, 16, 3,
		23, CLK_CFG_UPDATE,
		TOP_MUX_MSDC30_2_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_AUDIO_SEL, "audio_sel",
		audio_parents, CLK_CFG_6, CLK_CFG_6_SET,
		CLK_CFG_6_CLR, 24, 2,
		31, CLK_CFG_UPDATE,
		TOP_MUX_AUDIO_SHIFT),
	/* CLK_CFG_7 */
	MUX_GATE_CLR_SET_UPD(CLK_TOP_AUD_INTBUS_SEL, "aud_intbus_sel",
		aud_intbus_parents, CLK_CFG_7, CLK_CFG_7_SET,
		CLK_CFG_7_CLR, 0, 2,
		7, CLK_CFG_UPDATE,
		TOP_MUX_AUD_INTBUS_SHIFT),
	MUX_CLR_SET_UPD(CLK_TOP_ATB_SEL, "atb_sel",
		atb_parents, CLK_CFG_7, CLK_CFG_7_SET,
		CLK_CFG_7_CLR, 8, 2,
		CLK_CFG_UPDATE, TOP_MUX_ATB_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_DISP_PWM_SEL, "disp_pwm_sel",
		disp_pwm_parents, CLK_CFG_7, CLK_CFG_7_SET,
		CLK_CFG_7_CLR, 16, 3,
		23, CLK_CFG_UPDATE,
		TOP_MUX_DISP_PWM_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_USB_TOP_SEL, "usb_sel",
		usb_parents, CLK_CFG_7, CLK_CFG_7_SET,
		CLK_CFG_7_CLR, 24, 2,
		31, CLK_CFG_UPDATE1,
		TOP_MUX_USB_TOP_SHIFT),
	/* CLK_CFG_8 */
	MUX_GATE_CLR_SET_UPD(CLK_TOP_USB_XHCI_SEL, "ssusb_xhci_sel",
		ssusb_xhci_parents, CLK_CFG_8, CLK_CFG_8_SET,
		CLK_CFG_8_CLR, 0, 2,
		7, CLK_CFG_UPDATE1,
		TOP_MUX_SSUSB_XHCI_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_I2C_SEL, "i2c_sel",
		i2c_parents, CLK_CFG_8, CLK_CFG_8_SET,
		CLK_CFG_8_CLR, 24, 2,
		31, CLK_CFG_UPDATE1,
		TOP_MUX_I2C_SHIFT),
	/* CLK_CFG_9 */
	MUX_GATE_CLR_SET_UPD(CLK_TOP_SENINF_SEL, "seninf_sel",
		seninf_parents, CLK_CFG_9, CLK_CFG_9_SET,
		CLK_CFG_9_CLR, 0, 4,
		7, CLK_CFG_UPDATE1,
		TOP_MUX_SENINF_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_SENINF1_SEL, "seninf1_sel",
		seninf1_parents, CLK_CFG_9, CLK_CFG_9_SET,
		CLK_CFG_9_CLR, 8, 4,
		15, CLK_CFG_UPDATE1,
		TOP_MUX_SENINF1_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_SENINF2_SEL, "seninf2_sel",
		seninf2_parents, CLK_CFG_9, CLK_CFG_9_SET,
		CLK_CFG_9_CLR, 16, 4,
		23, CLK_CFG_UPDATE1,
		TOP_MUX_SENINF2_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_SENINF3_SEL, "seninf3_sel",
		seninf3_parents, CLK_CFG_9, CLK_CFG_9_SET,
		CLK_CFG_9_CLR, 24, 4,
		31, CLK_CFG_UPDATE1,
		TOP_MUX_SENINF3_SHIFT),
	/* CLK_CFG_10 */
	MUX_GATE_CLR_SET_UPD(CLK_TOP_AUD_ENGEN1_SEL, "aud_engen1_sel",
		aud_engen1_parents, CLK_CFG_10, CLK_CFG_10_SET,
		CLK_CFG_10_CLR, 8, 2,
		15, CLK_CFG_UPDATE1,
		TOP_MUX_AUD_ENGEN1_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_AUD_ENGEN2_SEL, "aud_engen2_sel",
		aud_engen2_parents, CLK_CFG_10, CLK_CFG_10_SET,
		CLK_CFG_10_CLR, 16, 2,
		23, CLK_CFG_UPDATE1,
		TOP_MUX_AUD_ENGEN2_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_AES_UFSFDE_SEL, "aes_ufsfde_sel",
		aes_ufsfde_parents, CLK_CFG_10, CLK_CFG_10_SET,
		CLK_CFG_10_CLR, 24, 3,
		31, CLK_CFG_UPDATE1,
		TOP_MUX_AES_UFSFDE_SHIFT),
	/* CLK_CFG_11 */
	MUX_GATE_CLR_SET_UPD(CLK_TOP_U_SEL, "ufs_sel",
		ufs_parents, CLK_CFG_11, CLK_CFG_11_SET,
		CLK_CFG_11_CLR, 0, 3,
		7, CLK_CFG_UPDATE1,
		TOP_MUX_UFS_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_U_MBIST_SEL, "ufs_mbist_sel",
		ufs_mbist_parents, CLK_CFG_11, CLK_CFG_11_SET,
		CLK_CFG_11_CLR, 8, 2,
		15, CLK_CFG_UPDATE1,
		TOP_MUX_UFS_MBIST_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_AUD_1_SEL, "aud_1_sel",
		aud_1_parents, CLK_CFG_11, CLK_CFG_11_SET,
		CLK_CFG_11_CLR, 24, 1,
		31, CLK_CFG_UPDATE1,
		TOP_MUX_AUD_1_SHIFT),
	/* CLK_CFG_12 */
	MUX_GATE_CLR_SET_UPD(CLK_TOP_AUD_2_SEL, "aud_2_sel",
		aud_2_parents, CLK_CFG_12, CLK_CFG_12_SET,
		CLK_CFG_12_CLR, 0, 1,
		7, CLK_CFG_UPDATE1,
		TOP_MUX_AUD_2_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_ADSP_SEL, "adsp_sel",
		adsp_parents, CLK_CFG_12, CLK_CFG_12_SET,
		CLK_CFG_12_CLR, 8, 3,
		15, CLK_CFG_UPDATE1,
		TOP_MUX_ADSP_SHIFT),
	MUX_CLR_SET_UPD(CLK_TOP_DPMAIF_MAIN_SEL, "dpmaif_main_sel",
		dpmaif_main_parents, CLK_CFG_12, CLK_CFG_12_SET,
		CLK_CFG_12_CLR, 16, 3,
		CLK_CFG_UPDATE1, TOP_MUX_DPMAIF_MAIN_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_VENC_SEL, "venc_sel",
		venc_parents, CLK_CFG_12, CLK_CFG_12_SET,
		CLK_CFG_12_CLR, 24, 4,
		31, CLK_CFG_UPDATE1,
		TOP_MUX_VENC_SHIFT),
	/* CLK_CFG_13 */
	MUX_GATE_CLR_SET_UPD(CLK_TOP_PWM_SEL, "pwm_sel",
		pwm_parents, CLK_CFG_13, CLK_CFG_13_SET,
		CLK_CFG_13_CLR, 8, 1,
		15, CLK_CFG_UPDATE1,
		TOP_MUX_PWM_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_AUDIO_H_SEL, "audio_h_sel",
		audio_h_parents, CLK_CFG_13, CLK_CFG_13_SET,
		CLK_CFG_13_CLR, 16, 2,
		23, CLK_CFG_UPDATE1,
		TOP_MUX_AUDIO_H_SHIFT),
	MUX_CLR_SET_UPD(CLK_TOP_MCUPM_SEL, "mcupm_sel",
		mcupm_parents, CLK_CFG_13, CLK_CFG_13_SET,
		CLK_CFG_13_CLR, 24, 2,
		CLK_CFG_UPDATE1, TOP_MUX_MCUPM_SHIFT),
	/* CLK_CFG_14 */
	MUX_CLR_SET_UPD(CLK_TOP_MEM_SUB_SEL, "mem_sub_sel",
		mem_sub_parents, CLK_CFG_14, CLK_CFG_14_SET,
		CLK_CFG_14_CLR, 0, 4,
		CLK_CFG_UPDATE1, TOP_MUX_MEM_SUB_SHIFT),
	MUX_CLR_SET_UPD(CLK_TOP_P_MEM_SEL, "peri_mem_sel",
		peri_mem_parents, CLK_CFG_14, CLK_CFG_14_SET,
		CLK_CFG_14_CLR, 8, 3,
		CLK_CFG_UPDATE1, TOP_MUX_PERI_HF_FMEM_SHIFT),
	MUX_CLR_SET_UPD(CLK_TOP_U_MEM_SEL, "ufs_mem_sel",
		ufs_mem_parents, CLK_CFG_14, CLK_CFG_14_SET,
		CLK_CFG_14_CLR, 16, 3,
		CLK_CFG_UPDATE1, TOP_MUX_UFS_HF_FMEM_SHIFT),
	MUX_CLR_SET_UPD(CLK_TOP_EMI_N_SEL, "emi_n_sel",
		emi_n_parents, CLK_CFG_14, CLK_CFG_14_SET,
		CLK_CFG_14_CLR, 24, 2,
		CLK_CFG_UPDATE1, TOP_MUX_EMI_N_SHIFT),
	/* CLK_CFG_15 */
	MUX_GATE_CLR_SET_UPD(CLK_TOP_DSI_OCC_SEL, "dsi_occ_sel",
		dsi_occ_parents, CLK_CFG_15, CLK_CFG_15_SET,
		CLK_CFG_15_CLR, 0, 2,
		7, CLK_CFG_UPDATE1,
		TOP_MUX_DSI_OCC_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_CCU_AHB_SEL, "ccu_ahb_sel",
		ccu_ahb_parents, CLK_CFG_15, CLK_CFG_15_SET,
		CLK_CFG_15_CLR, 8, 3,
		15, CLK_CFG_UPDATE1,
		TOP_MUX_CCU_AHB_SHIFT),
	MUX_CLR_SET_UPD(CLK_TOP_AP2CONN_HOST_SEL, "ap2conn_host_sel",
		ap2conn_host_parents, CLK_CFG_15, CLK_CFG_15_SET,
		CLK_CFG_15_CLR, 16, 1,
		CLK_CFG_UPDATE2, TOP_MUX_AP2CONN_HOST_SHIFT),
	/* CLK_CFG_16 */
	MUX_GATE_CLR_SET_UPD(CLK_TOP_CCUSYS_SEL, "ccusys_sel",
		ccusys_parents, CLK_CFG_16, CLK_CFG_16_SET,
		CLK_CFG_16_CLR, 16, 4,
		23, CLK_CFG_UPDATE2,
		TOP_MUX_CCUSYS_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_CAMTM_SEL, "camtm_sel",
		camtm_parents, CLK_CFG_16, CLK_CFG_16_SET,
		CLK_CFG_16_CLR, 24, 3,
		31, CLK_CFG_UPDATE2,
		TOP_MUX_CAMTM_SHIFT),
	/* CLK_CFG_17 */
	MUX_CLR_SET_UPD(CLK_TOP_MCU_ACP_SEL, "mcu_acp_sel",
		mcu_acp_parents, CLK_CFG_17, CLK_CFG_17_SET,
		CLK_CFG_17_CLR, 0, 3,
		CLK_CFG_UPDATE2, TOP_MUX_MCU_ACP_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_CSI_OCC_SCAN_SEL, "csi_occ_scan_sel",
		csi_occ_scan_parents, CLK_CFG_17, CLK_CFG_17_SET,
		CLK_CFG_17_CLR, 8, 2,
		15, CLK_CFG_UPDATE2,
		TOP_MUX_CSI_OCC_SCAN_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_IPSWEST_SEL, "ipswest_sel",
		ipswest_parents, CLK_CFG_17, CLK_CFG_17_SET,
		CLK_CFG_17_CLR, 16, 2,
		23, CLK_CFG_UPDATE2,
		TOP_MUX_IPSWEST_SHIFT),
	MUX_GATE_CLR_SET_UPD(CLK_TOP_IPSNORTH_SEL, "ipsnorth_sel",
		ipsnorth_parents, CLK_CFG_17, CLK_CFG_17_SET,
		CLK_CFG_17_CLR, 24, 2,
		31, CLK_CFG_UPDATE2,
		TOP_MUX_IPSNORTH_SHIFT),
	/* CLK_CFG_18 */
	MUX_CLR_SET_UPD(CLK_TOP_AXI_L3GIC_SEL, "axi_l3gic_sel",
		axi_l3gic_parents, CLK_CFG_18, CLK_CFG_18_SET,
		CLK_CFG_18_CLR, 8, 1,
		CLK_CFG_UPDATE2, TOP_MUX_AXI_L3GIC_SHIFT),
};

/*
 * Keep the binding indices even for the missing IPI / hardware voter muxes
 * and audio composites. mtk_clk_simple_probe sizes its array by counting
 * descriptors, which is unsafe for a sparse clock provider.
 */
static int mt6886_top_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct clk_hw_onecell_data *data;
	int ret;

	data = mtk_devm_alloc_clk_data(dev, CLK_TOP_NR_CLK);
	if (!data)
		return -ENOMEM;
	ret = mtk_clk_register_factors(top_divs, ARRAY_SIZE(top_divs), data);
	if (ret)
		return ret;
	ret = mtk_clk_register_muxes(dev, top_muxes, ARRAY_SIZE(top_muxes),
				     dev->of_node, &mt6886_clk_lock, data);
	if (ret)
		goto undo_factors;
	ret = of_clk_add_hw_provider(dev->of_node, of_clk_hw_onecell_get, data);
	if (!ret)
		return 0;
	mtk_clk_unregister_muxes(top_muxes, ARRAY_SIZE(top_muxes), data);
undo_factors:
	mtk_clk_unregister_factors(top_divs, ARRAY_SIZE(top_divs), data);
	return ret;
}

static const struct of_device_id mt6886_top_match[] = {
	{ .compatible = "mediatek,mt6886-topckgen" },
	{}
};

static struct platform_driver mt6886_top = {
	.probe = mt6886_top_probe,
	.driver = {
		.name = "mt6886-topckgen",
		.of_match_table = mt6886_top_match,
		.suppress_bind_attrs = true,
	},
};
builtin_platform_driver(mt6886_top);

static_assert(ARRAY_SIZE(vlp_ck_muxes) == CLK_VLP_CK_NR_CLK);
static const struct mtk_clk_desc mt6886_vlp_desc = {
	.mux_clks = vlp_ck_muxes,
	.num_mux_clks = ARRAY_SIZE(vlp_ck_muxes),
	.clk_lock = &mt6886_clk_lock,
};

static const struct of_device_id mt6886_vlp_match[] = {
	{ .compatible = "mediatek,mt6886-vlp_cksys", .data = &mt6886_vlp_desc },
	{}
};

static struct platform_driver mt6886_vlp = {
	.probe = mtk_clk_simple_probe,
	.remove = mtk_clk_simple_remove,
	.driver = {
		.name = "mt6886-vlp",
		.of_match_table = mt6886_vlp_match,
	},
};
builtin_platform_driver(mt6886_vlp);
