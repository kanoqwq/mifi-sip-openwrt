/* SPDX-License-Identifier: GPL-2.0-only */
/* Execute the actual DT selection functions with bounded, refcounted DT stubs. */
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#define ENODEV 19
#define EINVAL 22
#define EOPNOTSUPP 95
#define EXPORT_SYMBOL_GPL(x)
struct device_node {
	struct device_node *parent, *next, *child;
	const char *name;
	bool provider, explicit_domain;
	int refs;
};
struct device { struct device_node *of_node; };
struct of_phandle_args { struct device_node *np; int args_count; };
static struct device_node *explicit_provider;
static int domains = 1, args_count, parse_error, attached;
static struct device_node *selected;
static bool powered;
static bool of_node_name_eq(struct device_node *n, const char *name)
{ return n && !strcmp(n->name, name); }
static void *of_find_property(struct device_node *n, const char *name, void *unused)
{ (void)name; (void)unused; return n->explicit_domain ? n : NULL; }
static int of_count_phandle_with_args(struct device_node *n, const char *a, const char *b)
{ (void)n; (void)a; (void)b; return domains; }
static struct device_node *of_node_get(struct device_node *n)
{ if (n) n->refs++; return n; }
static void of_node_put(struct device_node *n)
{ if (n) { assert(n->refs > 0); n->refs--; } }
static int of_parse_phandle_with_args(struct device_node *n, const char *a,
	const char *b, int index, struct of_phandle_args *s)
{
	(void)n; (void)a; (void)b; (void)index;
	if (parse_error) return parse_error;
	s->np = of_node_get(explicit_provider); s->args_count = args_count; return 0;
}
static bool of_device_is_compatible(struct device_node *n, const char *compatible)
{ (void)compatible; return n->provider; }
static struct device_node *next_child(struct device_node *parent, struct device_node *prev)
{
	struct device_node *next = prev ? prev->next : parent->child;
	of_node_put(prev); return of_node_get(next);
}
#define for_each_available_child_of_node(parent, child) \
	for (child = next_child(parent, NULL); child; child = next_child(parent, child))
static int pro_audio_pm_attach_provider(struct device *dev, struct device_node *node, bool probe_power)
{ (void)dev; attached++; selected=node; powered=probe_power; return 0; }
#include "attach.inc"
int main(void)
{
	struct device_node bus={.name="agcp"}, node={.parent=&bus},
		provider={.parent=&bus,.provider=true}, second={.parent=&bus,.provider=true};
	struct device d={.of_node=&node};
	assert(devm_pro_audio_pm_attach(&d)==0 && !attached);
	assert(devm_pro_audio_pm_attach_dma(&d)==-ENODEV && !attached);
	bus.child=&provider;
	assert(devm_pro_audio_pm_attach_dma(&d)==0 && attached==1 && !powered && selected==&provider);
	assert(provider.refs==0);
	provider.next=&second;
	assert(devm_pro_audio_pm_attach_dma(&d)==-EINVAL && attached==1);
	assert(provider.refs==0 && second.refs==0);
	node.explicit_domain=true; explicit_provider=&second;
	assert(devm_pro_audio_pm_attach_dma(&d)==0 && attached==2 && !powered && selected==&second);
	assert(devm_pro_audio_pm_attach(&d)==0 && attached==3 && powered);
	assert(second.refs==0);
	domains=2;
	assert(devm_pro_audio_pm_attach_dma(&d)==-EOPNOTSUPP && attached==3);
	domains=1; args_count=1;
	assert(devm_pro_audio_pm_attach_dma(&d)==-EOPNOTSUPP && attached==3 && second.refs==0);
	args_count=0; parse_error=-EINVAL;
	assert(devm_pro_audio_pm_attach_dma(&d)==-EINVAL && attached==3);
	bus.name="ap";
	assert(devm_pro_audio_pm_attach_dma(&d)==-ENODEV && attached==3);
	d.of_node=NULL;
	assert(devm_pro_audio_pm_attach_dma(&d)==-ENODEV);
	assert(devm_pro_audio_pm_attach(&d)==0);
	return 0;
}
