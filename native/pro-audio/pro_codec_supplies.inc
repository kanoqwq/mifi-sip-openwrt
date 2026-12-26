/* SPDX-License-Identifier: GPL-2.0-only */
static struct pro_supply_refs *pro_codec_supply(struct sprd_codec_priv *codec,
					       struct regulator *regu)
{
	struct regulator *rails[] = { codec->main_mic, codec->head_mic,
		codec->vb, codec->bg, codec->dahpl_chn, codec->bias };
	int i;
	if (IS_ERR_OR_NULL(regu))
		return NULL;
	for (i = 0; i < ARRAY_SIZE(rails); i++)
		if (rails[i] == regu)
			return &codec->pro_supply_refs[i];
	return NULL;
}

static int pro_regulator_enable(void *regu) { return regulator_enable(regu); }
static int pro_regulator_disable(void *regu) { return regulator_disable(regu); }

static int pro_codec_supply_change(struct sprd_codec_priv *codec,
				  struct regulator *regu, bool enable)
{
	struct pro_supply_refs *refs;
	int ret = -EINVAL;
	mutex_lock(&codec->pro_supply_lock);
	refs = pro_codec_supply(codec, regu);
	if (refs)
		ret = enable ? pro_supply_enable(refs, pro_regulator_enable, regu) :
			pro_supply_disable(refs, pro_regulator_disable, regu);
	mutex_unlock(&codec->pro_supply_lock);
	return ret;
}

static int sprd_codec_power_put(struct sprd_codec_priv *codec,
				struct regulator **regu)
{
	struct pro_supply_refs *refs;
	int ret = 0;
	if (!*regu)
		return 0;
	mutex_lock(&codec->pro_supply_lock);
	refs = pro_codec_supply(codec, *regu);
	if (!refs) {
		ret = -EINVAL;
		goto done;
	}
	while (refs->count) {
		ret = pro_supply_disable(refs, pro_regulator_disable, *regu);
		if (ret)
			goto done;
	}
	regulator_set_mode(*regu, REGULATOR_MODE_NORMAL);
	regulator_put(*regu);
	*regu = NULL;
done:
	mutex_unlock(&codec->pro_supply_lock);
	if (ret)
		pr_err("Pro codec supply cleanup failed: %d; ownership retained\n", ret);
	return ret;
}
