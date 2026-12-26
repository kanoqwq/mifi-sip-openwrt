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

// Add For FSM FS1599N
#if defined (CONFIG_ZTE_SND_SOC_FS1599) || defined(CONFIG_ZTE_SND_SOC_CODEC_FS1815N)
extern void fsm_speaker_onn(void);
extern void fsm_speaker_off(void);
extern void fsm_init(void);
extern void fsm_set_scene(int scene);
extern int fsm_dev_count(void);
extern bool zte_get_fsm_chip_state(void);
#endif

#if defined ( CONFIG_ZTE_SND_SOC_AW87XXX) || defined(CONFIG_ZTE_SND_SOC_AW87XXX_AW87381_AW87565)
extern int aw87xxx_set_profile(int dev_index, char *profile);
extern void aw87xxx_get_mode_profile(int dev_index, char **profile_name);
extern bool zte_get_aw873xx_chip_state(void);
static char *aw_profile[] = {"Music", "Voice", "Receiver", "Off"}; /*aw87xxx_acf.bin*/
enum aw_profile_num {
    Aw_Music = 0,
    Aw_Voice = 1,
    Aw_Receiver = 2,
    Aw_Off = 3
};
enum aw87xxx_dev_index {
	AW_DEV_0 = 0,
	AW_DEV_1 = 1,
};
#endif

#if defined (CONFIG_ZTE_SND_SOC_AW87XXX) && defined (CONFIG_ZTE_SND_SOC_FS1599)
static int hook_spk_zte(int id, int on, void *data)
{
    pr_info("%s id: %d, on: %d\n", __func__, id, on);
#if defined ( CONFIG_ZTE_SND_SOC_AW87XXX)
    #ifdef CONFIG_ZTE_SND_SOC_AW87XXX_2IN1
        if(zte_get_aw873xx_chip_state() == true) {
            if(!on) {
                aw87xxx_set_profile(AW_DEV_0, aw_profile[Aw_Off]);
            }
        }
    #else
        if(zte_get_aw873xx_chip_state() == true) {
            pr_info("%s success to get aw87xxx pa chip state\n", __func__);
            if(on)
                    aw87xxx_set_profile(AW_DEV_0, aw_profile[Aw_Music]);
            else
                    aw87xxx_set_profile(AW_DEV_0, aw_profile[Aw_Off]);
        }
    #endif
#endif
#if defined (CONFIG_ZTE_SND_SOC_FS1599)
    else if(zte_get_fsm_chip_state() == true) {
		pr_info("%s success to get fsm pa chip state\n", __func__);
	    if (on) {
	        fsm_speaker_onn();
	    } else {
	        fsm_speaker_off();
	    }
	}
#endif
	else {
		pr_info("%s fail to get pa chip state\n", __func__);
	}

    return HOOK_OK;
}
#elif defined (CONFIG_ZTE_SND_SOC_AW87XXX) || defined(CONFIG_ZTE_SND_SOC_AW87XXX_AW87381_AW87565)
	#ifdef CONFIG_ZTE_SND_SOC_AW87XXX_DOUBLE
	static int hook_spk_zte(int id, int on, void *data)
	{
		pr_info("%s id: %d, on: %d\n", __func__, id, on);

		if(!on) {
			aw87xxx_set_profile(AW_DEV_1, aw_profile[Aw_Off]);
		}
		return HOOK_OK;
	}
	#elif defined(CONFIG_ZTE_SND_SOC_AW87XXX_2IN1) || defined(CONFIG_ZTE_SND_SOC_AW87XXX_USE_SCENE_SWITCH)
	static int hook_spk_zte(int id, int on, void *data)
	{
		pr_info("%s id: %d, on: %d\n", __func__, id, on);

		if(!on) {
			aw87xxx_set_profile(AW_DEV_0, aw_profile[Aw_Off]);
		}
		return HOOK_OK;
	}
	#else
	static bool is_valid_profile_name(char *profile_name)
	{
		bool valid_profile = false;
		int i;
		if (profile_name != NULL) {
			for (i = 0; i < sizeof(aw_profile) / sizeof(aw_profile[0]); i++) {
				if (strcmp(aw_profile[i], profile_name) == 0) {
					valid_profile = true;
					break;
				}
			}
		}
		return valid_profile;
	}

	static int hook_spk_zte(int id, int on, void *data)
	{
		char* profile_name = NULL;
		pr_info("%s id: %d, on: %d\n", __func__, id, on);

		if(on) {
			aw87xxx_get_mode_profile(AW_DEV_0, &profile_name);
			if (is_valid_profile_name(profile_name)
					&& strcmp(profile_name, aw_profile[Aw_Off])) {
				aw87xxx_set_profile(AW_DEV_0, profile_name);
			} else {
				pr_err("[Awinic] %s: get mode profile failed, use default profile", __func__);
				aw87xxx_set_profile(AW_DEV_0, aw_profile[Aw_Music]);
			}
		} else {
			aw87xxx_set_profile(AW_DEV_0,  aw_profile[Aw_Off]);
		}
		return HOOK_OK;
	}
	#endif
#elif defined (CONFIG_ZTE_SND_SOC_FS1599) || defined (CONFIG_ZTE_SND_SOC_CODEC_FS1815N)
static int hook_spk_zte(int id, int on,  void *data)
{
	pr_info("%s id: %d, on: %d\n", __func__, id, on);
#if defined(CONFIG_ZTE_SND_SOC_CODEC_FS1815N_DOUBLE)
	if(!on)  {
		fsm_speaker_off();
	}
#else
	if (on) {
		fsm_speaker_onn();
	} else {
		fsm_speaker_off();
	}
#endif
	return HOOK_OK;
}
#endif

#if defined (CONFIG_ZTE_SND_SOC_AW87XXX) || defined (CONFIG_ZTE_SND_SOC_CODEC_FS1815N)|| defined(CONFIG_ZTE_SND_SOC_AW87XXX_AW87381_AW87565)
#if defined(CONFIG_ZTE_SND_SOC_AW87XXX_DOUBLE) || defined(CONFIG_ZTE_SND_SOC_CODEC_FS1815N_DOUBLE)
static int hook_receiver_zte(int id, int on, void *data)
{
	pr_info("%s id: %d, on: %d\n", __func__, id, on);
#if defined(CONFIG_ZTE_SND_SOC_AW87XXX_DOUBLE)
	if(!on)  {
		aw87xxx_set_profile(AW_DEV_0, aw_profile[Aw_Off]);
	}
#endif
#if defined(CONFIG_ZTE_SND_SOC_CODEC_FS1815N_DOUBLE)
	if(!on)  {
		fsm_speaker_off();
	}
#endif
	return HOOK_OK;
}
#endif
#endif


int zte_asoc_card_parse_iic_pa_hook(struct device *dev) {
#ifdef CONFIG_ZTE_SND_DMIC_VDD_EN
	struct device_node *np = dev->of_node;
	int ret = 0;
	int rst_gpio = of_get_named_gpio(np, "zte,dmic-vdd-en-gpio", 0);
	if (gpio_is_valid(rst_gpio)) {
		ret = devm_gpio_request_one(dev, rst_gpio, GPIOF_OUT_INIT_LOW, "ZTE_DMIC_EN");
		if (!ret) {
		    pr_info("zte_audio success to request gpio%s\n", __func__);
			gpio_set_value(rst_gpio, 1);
		} else {
			pr_info("zte_audio failed to request gpio%s\n", __func__);
		}
	}
#endif
	pr_info("zte_audio enter %s\n", __func__);
#if defined (CONFIG_ZTE_SND_SOC_AW87XXX) || defined(CONFIG_ZTE_SND_SOC_AW87XXX_AW87381_AW87565) ||defined (CONFIG_ZTE_SND_SOC_FS1599) || defined (CONFIG_ZTE_SND_SOC_CODEC_FS1815N)
	sprd_asoc_ext_hook_register(BOARD_FUNC_SPK, hook_spk_zte, NULL);
#endif
#if defined (CONFIG_ZTE_SND_SOC_AW87XXX) || defined (CONFIG_ZTE_SND_SOC_CODEC_FS1815N)|| defined(CONFIG_ZTE_SND_SOC_AW87XXX_AW87381_AW87565)
#if defined(CONFIG_ZTE_SND_SOC_AW87XXX_DOUBLE) || defined(CONFIG_ZTE_SND_SOC_CODEC_FS1815N_DOUBLE)
	sprd_asoc_ext_hook_register(BOARD_FUNC_EAR, hook_receiver_zte, NULL);
#endif
#endif
	return 0;
}
EXPORT_SYMBOL(zte_asoc_card_parse_iic_pa_hook);