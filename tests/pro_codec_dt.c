/* Exercise the production binding adapter without any hardware registers. */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <errno.h>
#define EPROBE_DEFER 517
#define BIT(n) (1U << (n))
#define ERR_PTR(e) ((void *)(intptr_t)(e))
#define PTR_ERR(p) ((int)(intptr_t)(p))
#define IS_ERR(p) ((uintptr_t)(p) >= (uintptr_t)-4095)

enum { AON, CLOCK, AGCP, DVFS, AUD, DIGITAL, POWER, PMU };
static const char *properties[] = {"sprd,syscon-aon-apb", "clk26m_sinout_pmic_en",
    "sprd,syscon-agcp-apb", "sprd,syscon-dvfs-apb", "aud-aon-regs",
    "digital-codec", "power-domains", "sprd,syscon-pmu-apb"};
struct regmap { int id; };
struct device_node {
    const char *compatible;
    unsigned int properties;
    int references;
    struct device_node *domain, *aon, *aud;
    struct regmap *map;
};
static struct regmap modern = {1}, aon_map = {2}, aud_map = {3};
static int modern_error, modern_calls;

static void *of_find_property(struct device_node *np, const char *name, void *length)
{
    (void)length;
    for (unsigned i=0;i<sizeof(properties)/sizeof(*properties);i++)
        if (!strcmp(name,properties[i]) && (np->properties & BIT(i))) return np;
    return NULL;
}
static bool of_device_is_compatible(struct device_node *np, const char *compatible)
{ return np && np->compatible && !strcmp(np->compatible,compatible); }
static struct device_node *of_parse_phandle(struct device_node *np, const char *name, int index)
{
    assert(index==0);
    struct device_node *result = !strcmp(name,"power-domains") ? np->domain :
        !strcmp(name,"ap_access_ena") ? np->aon : !strcmp(name,"aud-aon-regs") ? np->aud : NULL;
    if (result) result->references++;
    return result;
}
static void of_node_put(struct device_node *np)
{ if (np) { assert(np->references>0); np->references--; } }
static struct regmap *syscon_node_to_regmap(struct device_node *np)
{ assert(np->references>0); return np->map; }
static struct regmap *syscon_regmap_lookup_by_phandle(struct device_node *np, const char *property)
{
    modern_calls++;
    if (!of_find_property(np,property,NULL)) return ERR_PTR(-ENODEV);
    return modern_error ? ERR_PTR(modern_error) : &modern;
}
static struct regmap *syscon_regmap_lookup_by_phandle_args(struct device_node *np,
    const char *property, int count, unsigned int *args)
{
    assert(count==2);
    args[0]=0x123; args[1]=0x80;
    return syscon_regmap_lookup_by_phandle(np,property);
}
#include "pro_codec_dt.inc"

int main(void)
{
    struct device_node aon = {.compatible="sprd,ums9632-glbregs",.map=&aon_map};
    struct device_node aud = {.compatible="sprd,ums9632-glbregs",.map=&aud_map};
    struct device_node domain = {.compatible="sprd,agdsp-pd",.aon=&aon};
    struct device_node codec = {.domain=&domain,.aud=&aud,
        .properties=BIT(AUD)|BIT(DIGITAL)|BIT(POWER)|BIT(PMU)};
    unsigned int args[2];
    assert(pro_codec_compact_dt(&codec));
    assert(pro_codec_syscon(&codec,properties[AON])==&aon_map);
    assert(pro_codec_syscon(&codec,properties[AGCP])==&aud_map);
    assert(pro_codec_syscon(&codec,properties[DVFS])==&aud_map);
    assert(pro_codec_clock_args(&codec,args)==&aon_map);
    assert(args[0]==0x350 && args[1]==BIT(6));
    assert(modern_calls==0);
    assert(pro_codec_syscon(&codec,properties[PMU])==&modern);
    assert(modern_calls==1);
    assert(!aon.references && !aud.references && !domain.references);

    codec.properties |= BIT(AON)|BIT(CLOCK)|BIT(AGCP)|BIT(DVFS);
    assert(!pro_codec_compact_dt(&codec));
    assert(pro_codec_syscon(&codec,properties[AON])==&modern);
    assert(pro_codec_clock_args(&codec,args)==&modern);
    assert(args[0]==0x123 && args[1]==0x80); /* Use actual full-binding tuple. */
    modern_error=-EPROBE_DEFER;
    assert(PTR_ERR(pro_codec_syscon(&codec,properties[AON]))==-EPROBE_DEFER);
    modern_error=0;

    codec.properties=BIT(AUD)|BIT(DIGITAL)|BIT(POWER)|BIT(PMU)|BIT(CLOCK);
    assert(!pro_codec_compact_dt(&codec)); /* A partial full binding is not compact. */
    assert(PTR_ERR(pro_codec_syscon(&codec,properties[AON]))==-ENODEV);
    codec.properties &= ~BIT(CLOCK);
    aon.map=ERR_PTR(-EPROBE_DEFER);
    assert(PTR_ERR(pro_codec_syscon(&codec,properties[AON]))==-EPROBE_DEFER);
    aon.map=&aon_map;
    domain.compatible="another-power-domain";
    assert(PTR_ERR(pro_codec_syscon(&codec,properties[AON]))==-EINVAL);
    domain.compatible="sprd,agdsp-pd";
    aon.compatible="another-soc-syscon";
    assert(PTR_ERR(pro_codec_syscon(&codec,properties[AON]))==-EINVAL);
    aon.compatible="sprd,ums9632-glbregs";
    aud.compatible="another-soc-syscon";
    assert(PTR_ERR(pro_codec_syscon(&codec,properties[AGCP]))==-EINVAL);
    aud.compatible="sprd,ums9632-glbregs";
    domain.aon=NULL;
    assert(PTR_ERR(pro_codec_syscon(&codec,properties[AON]))==-EINVAL);
    codec.domain=NULL;
    assert(PTR_ERR(pro_codec_clock_args(&codec,args))==-EINVAL);
    assert(!aon.references && !aud.references && !domain.references);
    return 0;
}
