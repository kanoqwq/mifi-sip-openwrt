/* SPDX-License-Identifier: GPL-2.0-only */
static void sprd_codec_power_regulator_exit(struct sprd_codec_priv *sprd_codec);

static void pro_codec_release_supplies(void *context)
{
	sprd_codec_power_regulator_exit(context);
}

static int sprd_codec_power_regulator_init(struct sprd_codec_priv *sprd_codec,
					 struct device *dev)
{
	int ret;
	ret = sprd_codec_power_get(dev, &sprd_codec->head_mic, "HEADMICBIAS");
	if (ret)
		goto failed;
	ret = sprd_codec_power_get(dev, &sprd_codec->vb, "VB");
	if (ret)
		goto failed;
	ret = sprd_codec_power_get(dev, &sprd_codec->bg, "BG");
	if (ret)
		goto failed;
	ret = pro_codec_supply_change(sprd_codec, sprd_codec->vb, true);
	if (ret)
		goto failed;
	ret = regulator_set_mode(sprd_codec->vb, REGULATOR_MODE_STANDBY);
	if (ret)
		goto failed;
	ret = pro_codec_supply_change(sprd_codec, sprd_codec->vb, false);
	if (ret)
		goto failed;
	ret = sprd_codec_power_get(dev, &sprd_codec->dahpl_chn, "DAHPL_CHN");
	if (ret)
		goto failed;
	ret = sprd_codec_power_get(dev, &sprd_codec->bias, "BIAS");
	if (ret)
		goto failed;
	return devm_add_action_or_reset(dev, pro_codec_release_supplies, sprd_codec);
failed:
	sprd_codec_power_regulator_exit(sprd_codec);
	return ret;
}
