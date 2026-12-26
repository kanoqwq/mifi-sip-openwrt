/* SPDX-License-Identifier: GPL-2.0-only */
/* UMP9650 has two stock UMS9632 bindings. The compact binding retains the
 * DSP power-domain references but omits redundant codec syscon properties.
 * Resolve those references on this device; never copy another DT's phandles
 * or physical addresses. Explicit, incomplete full bindings remain errors. */
static bool pro_codec_compact_dt(struct device_node *np)
{
	return !of_find_property(np, "sprd,syscon-aon-apb", NULL) &&
		!of_find_property(np, "clk26m_sinout_pmic_en", NULL) &&
		!of_find_property(np, "sprd,syscon-agcp-apb", NULL) &&
		!of_find_property(np, "sprd,syscon-dvfs-apb", NULL) &&
		of_find_property(np, "aud-aon-regs", NULL) &&
		of_find_property(np, "digital-codec", NULL) &&
		of_find_property(np, "power-domains", NULL);
}

static struct regmap *pro_codec_compact_syscon(struct device_node *np,
					      const char *property)
{
	struct device_node *domain = NULL, *target;
	struct regmap *map;

	if (!strcmp(property, "sprd,syscon-aon-apb")) {
		domain = of_parse_phandle(np, "power-domains", 0);
		if (!domain || !of_device_is_compatible(domain, "sprd,agdsp-pd")) {
			of_node_put(domain);
			return ERR_PTR(-EINVAL);
		}
		target = of_parse_phandle(domain, "ap_access_ena", 0);
	} else {
		target = of_parse_phandle(np, "aud-aon-regs", 0);
	}
	if (!target || !of_device_is_compatible(target, "sprd,ums9632-glbregs")) {
		of_node_put(target);
		of_node_put(domain);
		return ERR_PTR(-EINVAL);
	}
	map = syscon_node_to_regmap(target);
	of_node_put(target);
	of_node_put(domain);
	return map;
}

static struct regmap *pro_codec_syscon(struct device_node *np,
				     const char *property)
{
	if (pro_codec_compact_dt(np) &&
	    (!strcmp(property, "sprd,syscon-aon-apb") ||
	     !strcmp(property, "sprd,syscon-agcp-apb") ||
	     !strcmp(property, "sprd,syscon-dvfs-apb")))
		return pro_codec_compact_syscon(np, property);
	return syscon_regmap_lookup_by_phandle(np, property);
}

static struct regmap *pro_codec_clock_args(struct device_node *np,
					 unsigned int args[2])
{
	if (pro_codec_compact_dt(np)) {
		/* UMS9632 AON CLK26M_SINOUT_PMIC_EN, from the stock full binding:
		 * clk26m_sinout_pmic_en = <&aon_apb_regs 0x350 BIT(6)>.
		 * These are SoC register definitions, not MMIO base addresses. */
		args[0] = 0x350;
		args[1] = BIT(6);
		return pro_codec_compact_syscon(np, "sprd,syscon-aon-apb");
	}
	return syscon_regmap_lookup_by_phandle_args(np,
			"clk26m_sinout_pmic_en", 2, args);
}
