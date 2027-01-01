"""Compile-only port of the stock GPL audio foundation into plugin modules.

The vendor snapshot is immutable and hash checked. Compatibility edits happen
only in the plugin's fixed staging, never in the firmware kernel tree.
"""
import fcntl
import hashlib
import io
import json
from pathlib import Path
import re
import runpy
import subprocess
import tarfile

ROOT=Path(__file__).resolve().parents[1]
STACK_OPTIONS=('UNISOC_AUDIO_MISC_MODULE_KCTR','UNISOC_AUDIO_MISC_HFIFO_AP',
    'UNISOC_AUDIO_DAI_LARK','UNISOC_AUDIO_DAI_VBC_V4',
    'UNISOC_AUDIO_CODEC_UMP9650','NO_AUDCP_IRAM',
    'UNISOC_AUDIO_PLAT_COMPRESS','UNISOC_AUDIO_PLAT_DMAENGINE',
    'UNISOC_AUDIO_PLAT_ROUTING_LARK','UNISOC_AUDIO_PLAT_DEEPBUFFER',
    'UNISOC_AUDIO_PLAT_DMA_LARK_NORMAL')


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def replace_once(text, old, new):
    if text.count(old)!=1:
        raise ValueError('Stock compatibility edit no longer matches: '+old[:80])
    return text.replace(old,new,1)


def function_span(text, name):
    match=re.search(r'static (?:int|ssize_t|void) '+re.escape(name)+r'\([^;]+?\)\s*\{',text)
    if not match:raise ValueError('Missing stock function: '+name)
    start=match.start();brace=text.index('{',match.start());depth=1;end=brace+1
    while depth:
        if text[end]=='{':depth+=1
        if text[end]=='}':depth-=1
        end+=1
    return start,end


def adapt(relative, text):
    # platform_driver.remove became void in Linux 6.11. Keep the public stock
    # snapshot unchanged and apply this narrow API conversion in staging.
    removers={'sprd_audio/audiomem/audio_mem.c':'audio_mem_remove',
              'sprd_audio/audiocpboot/sprd_audcp_boot.c':'sprd_audcp_boot_remove'}
    if relative=='sprd_audio/audiomem/audio_mem.c':
        text=replace_once(text,'#include <linux/vmalloc.h>',
            '#include <linux/vmalloc.h>\n#include <linux/platform_device.h>\n#include <linux/slab.h>')
        text=replace_once(text,'\t\tmap->ddr_map_flag = 0;','\t\tif (!vaddr) { kfree(map); return NULL; }\n\t\tmap->ddr_map_flag = 0;')
        text=replace_once(text,'\t\tmap->mem_real = (void *)((size_t)vaddr + offset_in_page(start));',
            '\t\tif (!vaddr) { kfree(pages); kfree(map); return NULL; }\n\t\tmap->mem_real = (void *)((size_t)vaddr + offset_in_page(start));')
    if relative=='sprd_audio/audiosipc/audio-sipc.c':
        text=replace_once(text,'\tif (!smsg_base_v) {','\tif (IS_ERR_OR_NULL((void *)smsg_base_v)) {')
        text=replace_once(text,'\tmemset_io((void *)buf_v, 0, size);',
            '\tif (IS_ERR_OR_NULL((void *)buf_v))\n\t\treturn -ENOMEM;\n\tmemset_io((void *)buf_v, 0, size);')
        text=replace_once(text,'\t\tif (aud_ipc->param_addr_v == 0)\n\t\t\tpr_err("%s ioremap_nocache failed\\n", __func__);',
            '\t\tif (IS_ERR_OR_NULL((void *)aud_ipc->param_addr_v)) {\n\t\t\taud_ipc->param_addr_v = 0;\n\t\t\treturn -ENOMEM;\n\t\t}')
        # The original code discards each block initialization error.
        a,b=function_span(text,'aud_ipc_block_param_init')
        text=text[:a]+'''static int aud_ipc_block_param_init(void)
{
	struct audio_ipc *ipc = aud_ipc_get();
	const int types[] = { IRAM_SHM_AUD_STR, IRAM_SHM_DSP_VBC,
		IRAM_SHM_NXP, IRAM_SHM_REG_DUMP, IRAM_SHM_IVS_SMARTPA };
	int i, ret;
	for (i = 0; i < ARRAY_SIZE(types); i++) {
		ret = aud_block_param_init(&ipc->block_param[i], types[i]);
		if (ret)
			return ret;
	}
	return 0;
}'''+text[b:]
        a,b=function_span(text,'audio_sipc_probe')
        text=text[:a]+(ROOT/'native/pro-audio/pro_sipc_lifecycle.inc').read_text()+text[b:]
        # The remove callback shares the exact same resource cleanup used on
        # failed/deferred probes; no mailbox callback may outlive mappings.
        a=text.index('static int audio_sipc_remove(');b=text.index('\nstatic const struct of_device_id audio_sipc_match_table',a)
        text=text[:a]+'''static void audio_sipc_remove(struct platform_device *pdev)
{
	pro_sipc_cleanup(aud_ipc_get());
}
'''+text[b:]
    if relative=='sprd_audio/audiosipc/audio-smsg.c':
        text=replace_once(text,'\taud_smsg_irq_handler(&ipc->target_id, ipc);\n}\nEXPORT_SYMBOL(aud_smsg_rx_handler);',
            '\tif (ipc)\n\t\taud_smsg_irq_handler(&ipc->target_id, ipc);\n}\nEXPORT_SYMBOL(aud_smsg_rx_handler);')
        text+='''
void pro_aud_smsg_quiesce(void)
{
	cancel_delayed_work_sync(&aud_smsg_dump);
	log_dump_func = NULL;
	mem_dump_func = NULL;
}
'''
    if relative=='sprd_audio/audiodspdump/audio_sblock.c':
        text=replace_once(text,'struct sched_param param = {.sched_priority = 90};',
            'struct sched_attr param = { .size = sizeof(param), .sched_policy = SCHED_RR, .sched_priority = 90 };')
        text=replace_once(text,'sched_setscheduler(current, SCHED_RR, &param);',
            'ret = sched_setattr_nocheck(current, &param);\n\tif (ret)\n\t\tpr_warn("audio RT scheduling unavailable: %d\\n", ret);')
    if relative=='sprd_audio/audiocpboot/sprd_audcp_boot.c':
        text=replace_once(text,'#include <linux/kernel.h>','#include <linux/kernel.h>\n#include <linux/mutex.h>')
        text=replace_once(text,'#include <linux/mutex.h>',
            '#include <linux/mutex.h>\n#include <linux/crc32.h>\n#include <linux/slab.h>\n#include "pro_boot_access.h"')
        text=replace_once(text,'static ssize_t start_store(',
            'EXPORT_SYMBOL_GPL(agdsp_reboot_later_handle);\n\nstatic ssize_t start_store(')
        text=replace_once(text,'\tloff_t ppos;',
            '\tloff_t ppos;\n\tstruct mutex load_lock;\n\tbool pro_boot_snapshot, pro_boot_touched;\n\tssize_t pro_boot_result;\n\tu32 pro_boot_values[AUDCPBOOT_CTRL_MAX];\n\tint pro_boot_errors[AUDCPBOOT_CTRL_MAX];')
        text=replace_once(text,'\tdata->lnode.load_phy_addr = data->base_addr_phy;',
            '\tmutex_init(&data->load_lock);\n\tdata->lnode.load_phy_addr = data->base_addr_phy;')
        a,b=function_span(text,'agdsp_store')
        text=text[:a]+(ROOT/'native/pro-audio/pro_agdsp_write.inc').read_text()+text[b:]
        for name in ('start_store','stop_store','status_show'):
            a,b=function_span(text,name);body=text[a:b]
            body=body.replace(name+'(',name+'_unlocked(',1)
            body=replace_once(body,'\tu32 index, val;','\tu32 index, val;\n\tint io_ret, first_error = 0;')
            if name=='start_store':
                body=replace_once(body,'\tmap = pdata->ctrl_rmaps;',
                    '\tif (pdata->ppos != pdata->lnode.size)\n\t\treturn -ENODATA;\n\tmap = pdata->ctrl_rmaps;')
            expression=r'\b(regmap_(?:update_bits|write|read)\([^;]+\));'
            def checked(m):
                call='io_ret = '+m[1]+';'
                if name=='stop_store':return call+'\n\tif (io_ret && !first_error) first_error = io_ret;'
                return call+'\n\tif (io_ret) return io_ret;'
            body=re.sub(expression,checked,body)
            if name=='stop_store':body=replace_once(body,'\treturn count;','\treturn first_error ? first_error : count;')
            else:body=body.replace('int io_ret, first_error = 0;','int io_ret;')
            text=text[:a]+body+text[b:]
        wrappers=(ROOT/'native/pro-audio/pro_agdsp_control.inc').read_text()
        wrappers+='\n'+(ROOT/'native/pro-audio/pro_dsp_exchange.inc').read_text()
        checksum=(ROOT/'native/pro-audio/pro_agdsp_checksum.inc').read_text()
        text=replace_once(text,'static DEVICE_ATTR_RO(ldinfo);',wrappers+'\n'+checksum+'\nstatic DEVICE_ATTR_WO(attach);\nstatic DEVICE_ATTR_WO(exchange);\nstatic DEVICE_ATTR_RO(boot_regs);\nstatic DEVICE_ATTR_RO(checksum);\nstatic DEVICE_ATTR_RO(ldinfo);')
        text=replace_once(text,'\t&dev_attr_ldinfo.attr,','\t&dev_attr_ldinfo.attr,\n\t&dev_attr_checksum.attr,\n\t&dev_attr_boot_regs.attr,\n\t&dev_attr_attach.attr,\n\t&dev_attr_exchange.attr,')
    if relative in removers:
        name=removers[relative];a,b=function_span(text,name)
        body=text[a:b].replace('static int '+name,'static void '+name,1)
        body=re.sub(r'\breturn (?:0|-EINVAL);','return;',body)
        text=text[:a]+body+text[b:]
    if relative=='sprd_audio/agdsp_pd/agdsp_pd.c':
        text=replace_once(text,'struct agdsp_access {',
            'struct agdsp_access {\n\tbool pro_exchange_powered; /* Retain ownership if release fails. */')
        text=replace_once(text,'#include <linux/pm_domain.h>','#include "pro_audio_pm.h"\n#include "pro_boot_access.h"')
        text=text.replace('struct generic_pm_domain','struct pro_audio_pm')
        text=text.replace('struct pro_audio_pm *domain','void *context')
        start,end=function_span(text,'agdsp_pd_init')
        implementation=(ROOT/'native/pro-audio/agdsp_pm_init.inc').read_text()
        text=text[:start]+implementation+text[end:]
        # The source keeps the singleton after a failed probe. Clear/free it;
        # consumers must defer rather than access a partially initialized DSP.
        a,b=function_span(text,'agdsp_pd_probe')
        body=text[a:b]
        allocated=body.index('\tmsg_index = 0;')
        body=body[:allocated]+body[allocated:].replace('return -EINVAL;', '{ ret = -EINVAL; goto failed; }').replace('return ret;', 'goto failed;')
        body=replace_once(body,'\treturn 0;','\tplatform_set_drvdata(pdev, g_agdsp_access);\n\treturn 0;\nfailed:\n\tkfree(g_agdsp_access);\n\tg_agdsp_access = NULL;\n\treturn ret;')
        text=text[:a]+body+text[b:]
        text=replace_once(text,'struct platform_driver agdsp_pd_driver = {',
            (ROOT/'native/pro-audio/agdsp_pm_remove.inc').read_text()+'\nstruct platform_driver agdsp_pd_driver = {\n\t.remove = pro_agdsp_remove,')
        text=replace_once(text,'.name   = "sprd-agdsp-pd",','.name   = "sprd-agdsp-pd",\n\t\t.suppress_bind_attrs = true,')
        a,b=function_span(text,'sprd_agdsp_wait_pw_on')
        body=replace_once(text[a:b],'\treturn 0;','\treturn ret;')
        text=text[:a]+body+text[b:]
        text+='\n'+(ROOT/'native/pro-audio/pro_boot_access.inc').read_text()
        text+='\n'+(ROOT/'native/pro-audio/pro_agdsp_power.inc').read_text()
    return text


def adapt_stack(relative, text):
    if relative=='sprd/codec/sprd/ump9650/sprd-codec.c':
        text='#include "pro_supply_refs.h"\n'+text
        # Normalize the two real stock DT bindings only in this consumer;
        # do not edit the live DT, firmware kernel or immutable vendor input.
        marker='static int sprd_codec_probe(struct platform_device *pdev)'
        text=replace_once(text,marker,(ROOT/'native/pro-audio/pro_codec_dt.inc').read_text()+'\n'+marker)
        a,b=function_span(text,'sprd_codec_probe')
        body=text[a:b]
        body,count=re.subn(r'\bsyscon_regmap_lookup_by_phandle\(\s*np,','pro_codec_syscon(np,',body)
        if count!=5:raise ValueError('Unexpected codec syscon consumers')
        body=replace_once(body,'syscon_regmap_lookup_by_phandle_args(np, "clk26m_sinout_pmic_en",\n\t\t2, args)',
                          'pro_codec_clock_args(np, args)')
        text=text[:a]+body+text[b:]
        text=replace_once(text,'struct sprd_codec_priv {',
            'struct sprd_codec_priv {\n\tstruct mutex pro_supply_lock;\n\tstruct pro_supply_refs pro_supply_refs[6];')
        # Only persistent codec consumers need teardown accounting. Temporary
        # cp_short_check handles retain their original paired get/enable/put.
        text=re.sub(r'\bregulator_(enable|disable)\(sprd_codec->(\w+)\)',
            lambda m:'pro_codec_supply_change(sprd_codec, sprd_codec->'+m[2]+', '+('true' if m[1]=='enable' else 'false')+')',text)
        a,b=function_span(text,'sprd_codec_power_put')
        text=text[:a]+(ROOT/'native/pro-audio/pro_codec_supplies.inc').read_text()+text[b:]
        text=text.replace('sprd_codec_power_put(&sprd_codec->','sprd_codec_power_put(sprd_codec, &sprd_codec->')
        text=replace_once(text,'\tplatform_set_drvdata(pdev, sprd_codec);',
            '\tmutex_init(&sprd_codec->pro_supply_lock);\n\tplatform_set_drvdata(pdev, sprd_codec);')
        a,b=function_span(text,'sprd_codec_power_regulator_init')
        text=text[:a]+(ROOT/'native/pro-audio/pro_codec_supply_init.inc').read_text()+text[b:]
        a,b=function_span(text,'sprd_codec_power_get')
        body=text[a:b]
        body=replace_once(body,'\t\t\t*regu = 0;\n\t\t\treturn -1;',
            '\t\t\tint ret = PTR_ERR(*regu);\n\t\t\t*regu = NULL;\n\t\t\treturn ret;')
        text=text[:a]+body+text[b:]
        text=replace_once(text,'\tsprd_codec_power_regulator_init(sprd_codec, &pdev->dev);','')
        text=replace_once(text,'\tret = snd_soc_register_component(&pdev->dev,',
            '\tret = sprd_codec_power_regulator_init(sprd_codec, &pdev->dev);\n\tif (ret)\n\t\tgoto clk26m_sinout;\n\n\tret = snd_soc_register_component(&pdev->dev,')
        # ASoC teardown can still run DAPM power callbacks. Release consumer
        # handles only after it has finished, and stop runtime PM callbacks.
        text=replace_once(text,'\tsprd_codec_power_regulator_exit(sprd_codec);\n\tsnd_soc_unregister_component(&pdev->dev);',
            '\tpm_runtime_disable(&pdev->dev);\n\tsnd_soc_unregister_component(&pdev->dev);\n\t/* devres releases supplies after ASoC callbacks have completed. */')
    if relative.startswith('sprd_audio/audio_module_kctr/'):
        # These non-userspace helper names were private to separate vendor
        # modules. Namespace them when composing one loadable PCM stack.
        private=('vbc_get_profile_name','vbc_profile_loading','dsp_audio_aec_set',
            'dsp_audio_ns_set','dsp_audio_zoom_focus_set','dsp_audio_zoom_ratio_set',
            'dsp_audio_zoom_st_set','dsp_call_mute_set','dsp_hp_crosstalk_en_set',
            'dsp_hp_crosstalk_gain','dsp_ivsence_func','dsp_vbc_dg_set',
            'dsp_vbc_loopback_set','dsp_vbc_set_volume')
        for name in private:
            text=re.sub(r'\b'+name+r'\b','pro_kctrl_'+name,text)
    text=text.replace('asoc_rtd_to_cpu(', 'snd_soc_rtd_to_cpu(').replace('asoc_substream_to_rtd(', 'snd_soc_substream_to_rtd(')
    if 'struct asoc_simple_dai' in text:
        text='#include <sound/simple_card_utils.h>\n'+text.replace('struct asoc_simple_dai','struct simple_util_dai')
    if relative.endswith('.c') and 'of_find_device_by_node(' in text:
        text='#include <linux/of_platform.h>\n'+text
    if relative.endswith('.c') and ('vmalloc(' in text or 'vfree(' in text):
        text='#include <linux/vmalloc.h>\n'+text
    if relative=='sprd/machine/common/sprd-asoc-card-utils.c':
        text=text.replace('SND_SOC_DPCM_TRIGGER_BESPOKE','SND_SOC_DPCM_TRIGGER_POST')
        text=replace_once(text,'\t\tif (val[0] >= SND_SOC_DPCM_TRIGGER_PRE',
            '\t\tif (val[0] > SND_SOC_DPCM_TRIGGER_POST || val[1] > SND_SOC_DPCM_TRIGGER_POST)\n\t\t\treturn -EINVAL;\n\t\tif (val[0] >= SND_SOC_DPCM_TRIGGER_PRE')
    if relative=='sprd/machine/sprd_card/sprd_card.c':
        text=replace_once(text,'#include "audio_mem.h"',
            '#include "audio_mem.h"\n#include <linux/pm_runtime.h>\n#include <linux/of.h>')
        a,b=function_span(text,'sprd_card_late_probe')
        body=text[a:b]
        begin=body.index('\tphys_addr_t agdsp_access_en_phys, agdsp_exception_info_phys;')
        end=body.index('\n\tsprd_asoc_board_controls_late_probe',begin)
        body=body[:begin]+'''\tint ret = pro_card_bootstrap(card);
\tif (ret) {
\t\tdev_err(card->dev, "Initial DSP exchange failed: %d\\n", ret);
\t\treturn ret;
\t}
'''+body[end:]
        begin=body.index('\n#if IS_ENABLED(CONFIG_UNISOC_AUDIO_SOC_N5)')
        end=body.index('\n#endif',begin)+len('\n#endif')
        body=body[:begin]+body[end:]
        text=text[:a]+(ROOT/'native/pro-audio/pro_card_bootstrap.inc').read_text()+'\n'+body+text[b:]
    if relative=='sprd/machine/sprd_card/sprd_card_ext_hooks.c':
        text=replace_once(text,'\t\tgpio_flag = GPIOF_DIR_OUT;\n\t\tgpio_flag |= ext_hook_arr[hook_sel].en_level ?\n\t\t\tGPIOF_INIT_HIGH : GPIOF_INIT_LOW;',
            '\t\tgpio_flag = ext_hook_arr[hook_sel].en_level ?\n\t\t\tGPIOF_OUT_INIT_HIGH : GPIOF_OUT_INIT_LOW;')
    if relative=='sprd_audio/audio-misc-base.c':
        # DSP boot must be available before registering PCM-side consumers.
        for option in ('UNISOC_AUDIO_MISC_HFIFO_AP','UNISOC_AUDIO_MISC_MODULE_KCTR'):
            text=text.replace('#if IS_ENABLED(CONFIG_'+option+')','#if 0 /* registered by the post-DSP stack */')
    if relative=='sprd_audio/audiocpboot/sprd_audcp_boot.c':
        text=text.replace('#if IS_ENABLED(CONFIG_UNISOC_AUDIO_MISC_HFIFO_AP)',
            '#if 0 /* HFIFO belongs to the separately loaded PCM stack */')
    if relative=='sprd/codec/sprd/ump9650/sprd-audio-power-dev.c':
        text=replace_once(text,'static struct platform_device sprd_audio_regulator_devices[] = {',
            'static void pro_regulator_release(struct device *dev) {}\n\nstatic unsigned int pro_regulator_count;\nstatic struct platform_device sprd_audio_regulator_devices[] = {')
        begin=text.index('int sprd_codec_ump9650_power_add_devices(void)')
        end=text.index('EXPORT_SYMBOL(sprd_codec_ump9650_power_add_devices);',begin)
        text=text[:begin]+(ROOT/'native/pro-audio/pro_codec_devices.inc').read_text()+'\n'+text[end:]
    if relative=='sprd/codec/audio-codec-base.c':
        text=replace_once(text,'#include "audio-codec.h"',
            '#include "audio-codec.h"\nvoid pro_codec_ump9650_power_remove_devices(void);')
        text=replace_once(text,'\tsprd_codec_ump9650_power_add_devices();',
            '\tret = sprd_codec_ump9650_power_add_devices();\n\tif (ret) return ret;')
        registration='\tret = platform_register_drivers(sprd_audio_codec_drivers,\n\t\t\t\tARRAY_SIZE(sprd_audio_codec_drivers));'
        text=replace_once(text,registration+'\n\tif (ret)\n\t\treturn ret;',
            registration+'\n\tif (ret) {\n\t\tpro_codec_ump9650_power_remove_devices();\n\t\treturn ret;\n\t}')
        # The first "if (ret)" above follows platform_register_drivers; the
        # earlier add-devices guard is deliberately one line.
        marker='\tplatform_unregister_drivers(sprd_audio_codec_drivers,\n\t\t\t\tARRAY_SIZE(sprd_audio_codec_drivers));'
        text=replace_once(text,marker,marker+'\n\tpro_codec_ump9650_power_remove_devices();')
    if relative in ('sprd/dai/audio-dai-base.c','sprd/platform/audio-platform-base.c',
                    'sprd/codec/audio-codec-base.c','sprd/machine/audio-card-base.c'):
        text=re.sub(r'module_(?:init|exit)\([a-z_]+\);','',text)
        text=re.sub(r'static (int __init|void __exit) (sprd_audio_\w+)',r'\1 \2',text)
        # The same cleanup runs during failed initialization, so it cannot
        # live in a module-exit-only section.
        text=text.replace('void __exit sprd_audio_', 'void sprd_audio_')
    if not relative.endswith('.c'):return text
    probes=set();removers=set()
    for match in re.finditer(r'struct platform_driver\s+\w+\s*=\s*\{',text):
        pos=match.end();level=1
        while level:
            if text[pos]=='{':level+=1
            elif text[pos]=='}':level-=1
            pos+=1
        body=text[match.end():pos]
        probes.update(re.findall(r'\.probe\s*=\s*(\w+)',body))
        removers.update(re.findall(r'\.remove\s*=\s*(\w+)',body))
    for name in sorted(removers):
        if not re.search(r'static int '+re.escape(name)+r'\(',text):continue
        a,b=function_span(text,name)
        body=text[a:b].replace('static int '+name,'static void '+name,1)
        body=re.sub(r'\breturn ([^;]+);',lambda m:'(void)('+m[1]+'); return;',body)
        text=text[:a]+body+text[b:]
    # Only plugin-owned audio probes opt in; the rest of the platform bus is
    # untouched. Firmware loading precedes this module's registration.
    consumers=not relative.startswith('sprd_audio/') or relative in (
        'sprd_audio/audio_module_kctr/audio_module_kctr.c','sprd_audio/hfifo_ap/hfifo_ap.c')
    if probes and consumers:
        text='#include "pro_audio_pm.h"\n'+text
        for name in sorted(probes):
            a,b=function_span(text,name)
            body=text[a:b]
            arg=re.search(r'struct platform_device\s*\*\s*(\w+)',body)
            if not arg:raise ValueError('Unexpected audio probe ABI: '+name)
            brace=body.index('{')+1
            body=body[:brace]+'\n\tint pro_pm_ret = devm_pro_audio_pm_attach(&'+arg[1]+'->dev);\n\tif (pro_pm_ret)\n\t\treturn pro_pm_ret;\n'+body[brace:]
            text=text[:a]+body+text[b:]
    return text


def build(workspace, command, jobs=4, stack=False, layout=None, stage_suffix=''):
    workspace=Path(workspace).resolve()
    with (workspace/'locks/openwrt-release.lock').open('a+') as lock:
        fcntl.flock(lock,fcntl.LOCK_EX|fcntl.LOCK_NB)
        core=runpy.run_path(str(ROOT/'tools/pro_audio_core.py'))
        write=core['write_if_changed']
        core_stage=core['_build_locked'](workspace,command,jobs,layout=layout,stage_suffix=stage_suffix)
        source,objects=runpy.run_path(str(ROOT/'tools/pro_audio_layout.py'))['kernel_inputs'](workspace,layout=layout)
        evidence=[objects/'.config',objects/'Module.symvers',objects/'include/generated/utsrelease.h']
        kernel_before={str(p):sha(p) for p in evidence}
        stage=workspace/(('native/e5-sip-gateway/pro-audio-stack' if stack else 'native/e5-sip-gateway/pro-audio-vendor')+stage_suffix)
        stage.mkdir(parents=True,exist_ok=True)
        vendor=ROOT/'native/pro-audio/vendor'
        origin=json.loads((vendor/'ORIGIN.json').read_text())
        inputs={};changes={}
        for relative,row in origin['files'].items():
            path=vendor/relative
            if sha(path)!=row['sha256']:raise ValueError('Vendor source differs: '+relative)
            text=path.read_text();updated=adapt(relative,text)
            if stack:
                updated=adapt_stack(relative,updated)
            target=stage/'vendor'/relative
            target.parent.mkdir(parents=True,exist_ok=True)
            write(target,updated)
            inputs[relative]=sha(path)
            if updated!=text:changes[relative]=sha(target)
        for name in ('pro_audio_pm.c','pro_audio_pm.h','pro_audio_power.h','pro_supply_refs.h','pro_boot_access.h'):
            path=ROOT/'native/pro-audio'/name
            write(stage/name,path.read_bytes());inputs[name]=sha(path)
        options=['UNISOC_AUDIO_SOC_N5','UNISOC_AUDIO_MISC_MEM','UNISOC_AUDIO_MISC_SIPC',
                 'UNISOC_AUDIO_MISC_AGDSP_PD','UNISOC_AUDIO_MISC_CPBOOT','UNISOC_AUDIO_MISC_MCDT_LARK_R1',
                 'UNISOC_AUDIO_MCDT_LARK_R1P0']
        if stack:
            options+=STACK_OPTIONS
        flags=' '.join('-DCONFIG_'+name+'=1' for name in options)
        includes=sorted({(stage/'vendor'/p).parent for p in origin['files'] if p.endswith('.h')})
        paths=' '.join('-I'+str(p) for p in includes)
        sources=['sprd_audio/audio-misc-base','sprd_audio/audiomem/audio_mem',
                 'sprd_audio/agdsp_pd/agdsp_pd','sprd_audio/audiosipc/audio-sipc',
                 'sprd_audio/audiosipc/audio-smsg','sprd_audio/audiocpboot/sprd_audcp_boot',
                 'sprd_audio/audiodspdump/audio_sblock','sprd_audio/mcdt/mcdt_lark_r1p0/mcdt_lark_r1p0']
        extra=''
        if stack:
            # The existing kernel has no DMA engine. Build the matching Linux
            # core and controller as plugin modules instead of silently using
            # the header's -ENODEV stubs in the PCM driver.
            dma=stage/'dma';dma.mkdir(exist_ok=True)
            for name in ('dmaengine.c','dmaengine.h','virt-dma.c','virt-dma.h','of-dma.c','sprd-dma.c'):
                path=source/'drivers/dma'/name
                text=path.read_text();inputs['kernel/drivers/dma/'+name]=sha(path)
                if name=='dmaengine.c':
                    text=replace_once(text,'arch_initcall(dma_channel_table_init);','')
                    text=replace_once(text,'arch_initcall(dma_bus_init);','')
                    text+='\n'+(ROOT/'native/pro-audio/pro_dma_lifecycle.inc').read_text()
                if name=='sprd-dma.c':
                    text=runpy.run_path(str(ROOT/'tools/pro_audio_dma.py'))['adapt'](text)
                write(dma/name,text)
                changes['kernel/drivers/dma/'+name]=sha(dma/name)
            flags+=' -DCONFIG_DMA_ENGINE=1 -DCONFIG_DMA_OF=1 -DCONFIG_DMA_VIRTUAL_CHANNELS=1'
            stack_sources=sorted(p[:-2] for p in origin['files'] if p.startswith('sprd/') and p.endswith('.c'))
            stack_sources+=['sprd_audio/audio_module_kctr/audio_module_kctr','sprd_audio/audio_module_kctr/audio_module_kctr_phy','sprd_audio/hfifo_ap/hfifo_ap']
            write(stage/'pro_audio_stack_entry.c',(ROOT/'native/pro-audio/pro_audio_stack.c').read_bytes())
            write(stage/'pro_pcm_state.c',(ROOT/'native/pro-audio/pro_pcm_state.c').read_bytes())
            inputs['pro_pcm_state.c']=sha(ROOT/'native/pro-audio/pro_pcm_state.c')
            inputs['pro_audio_stack.c']=sha(ROOT/'native/pro-audio/pro_audio_stack.c')
            extra='obj-m += pro_dma_core.o pro_sprd_audio_dma.o pro_audio_stack.o\npro_dma_core-y := dma/dmaengine.o dma/of-dma.o dma/virt-dma.o\npro_sprd_audio_dma-y := dma/sprd-dma.o\npro_audio_stack-y := pro_audio_stack_entry.o pro_pcm_state.o '+' '.join('vendor/'+p+'.o' for p in stack_sources)+'\n'
        write(stage/'Makefile','subdir-ccflags-y := -include '+str(core_stage/'plugin-config.h')+' -I$(src) '+flags+' '+paths+'\n'
            'obj-m += pro_audio_pm.o pro_audio_base.o\npro_audio_base-y := '+' '.join('vendor/'+s+'.o' for s in sources)+'\n'+extra)
        command(['make','-C',str(source),'O='+str(objects),'M='+str(stage),
                 'ARCH=arm64','LLVM=-18','LLVM_IAS=1','-j'+str(jobs),
                 'KBUILD_EXTRA_SYMBOLS='+str(core_stage/'Module.symvers'),'modules'])
        if kernel_before!={str(p):sha(p) for p in evidence}:raise ValueError('Firmware kernel inputs changed')
        details={}
        for path in sorted(stage.glob('*.ko')):
            if path.read_bytes()[:6]!=b'\x7fELF\x02\x01' or path.read_bytes()[18:20]!=b'\xb7\x00':
                raise ValueError('Expected ARM64 module')
            name=subprocess.check_output(['modinfo','-F','name',str(path)],text=True).strip()
            vermagic=subprocess.check_output(['modinfo','-F','vermagic',str(path)],text=True).strip()
            expected=json.loads((core_stage/'BUILD.json').read_text())['kernel_release']
            if not vermagic.split() or vermagic.split()[0]!=expected:raise ValueError('Module differs from the selected kernel objects')
            details[name]={'sha256':sha(path),'vermagic':vermagic,
                'depends':subprocess.check_output(['modinfo','-F','depends',str(path)],text=True).strip()}
        build_id=re.search(r'Build ID:\s*([0-9a-f]+)',subprocess.check_output(['llvm-readelf-18','-n',str(objects/'vmlinux')],text=True))
        if not build_id:raise ValueError('Registered kernel Build ID is missing')
        abi=runpy.run_path(str(ROOT/'tools/kernel_abi.py'))['receipt'](source,objects)
        if abi['kernel_build_id']!=build_id.group(1):raise ValueError('Kernel changed during ABI inspection')
        record={'format':1,'kernel_build_id':build_id.group(1),'kernel_abi':abi['abi_sha256'],'kernel_inputs':kernel_before,'source_inputs':inputs,'adapted_sources':changes,
                'modules':details,'module_only':True,'hardware_validated':False,'automatic_loading':False,
                'scope':'compile-only stock audio foundation and private PM bridge; sound card, DSP firmware loader and lifecycle validation pending'}
        (stage/'BUILD.json').write_text(json.dumps(record,indent=2)+'\n')
        return stage


def package(stage, destination, helper=None, stage_suffix=''):
    """A dependency-closed diagnostic candidate, with no install/start hooks."""
    stage=Path(stage)
    core_stage=stage.parent/('pro-audio-core'+stage_suffix)
    core=json.loads((core_stage/'BUILD.json').read_text())
    vendor=json.loads((stage/'BUILD.json').read_text())
    files={};details={}
    for name,row in core['modules'].items():
        relative=Path(row['file']);path=core_stage/relative
        if relative.is_absolute() or '..' in relative.parts or path.is_symlink() or not path.resolve().is_relative_to(core_stage.resolve()):
            raise ValueError('Core module path escapes staging')
        details[name]=dict(row);files[name]=path
    roots=set(vendor['modules'])
    for name,row in vendor['modules'].items():
        if not re.fullmatch(r'[a-zA-Z0-9_]+',name):raise ValueError('Invalid vendor module name')
        details[name]=dict(row);files[name]=stage/(name+'.ko')
    for name,row in details.items():
        if isinstance(row['depends'],str):row['depends']=[p for p in row['depends'].split(',') if p]
        row['depends']=[p.replace('-','_') for p in row['depends']]
        if row['vermagic'].split()[0]!=core['kernel_release']:raise ValueError('Mixed module ABI in candidate')
    wanted=set();pending=list(roots)
    while pending:
        name=pending.pop()
        if name in wanted:continue
        if name not in details:raise ValueError('Unresolved module dependency: '+name)
        wanted.add(name);pending.extend(details[name]['depends'])
    order=[]
    while len(order)<len(wanted):
        ready=sorted(n for n in wanted-set(order) if set(details[n]['depends'])<=set(order))
        if not ready:raise ValueError('Cyclic module dependencies in candidate')
        order.extend(ready)
    members={}
    for name in order:
        path=files[name];row=details[name]
        if sha(path)!=row['sha256']:raise ValueError('Changed module before packaging: '+name)
        row['file']='modules/'+path.name
        members[row['file']]=path.read_bytes()
    later={'pro_audio_stack','pro_sprd_audio_dma'}
    record={'format':1,'kernel_release':core['kernel_release'],'kernel_build_id':vendor.get('kernel_build_id'),'kernel_abi':vendor.get('kernel_abi',''),
        'hardware_validated':False,'media_validated':False,'automatic_loading':False,
        'restore_after_hardware_trial':'normal reboot; do not force-unload the stock driver stack',
        'scope':'Pro audio diagnostic candidate only; no SIP runtime or firmware blobs; initialize by adopting bootloader DSP, never automatic reset/reload',
        'initialization':{'command':'e5-sip-pro-audio init','requires_native_replies':True,'automatic_reload':False},
        'load_order':order,'before_dsp':[n for n in order if n not in later],
        'after_dsp':[n for n in order if n in later],
        'modules':{n:details[n] for n in order},'kernel_inputs':vendor['kernel_inputs'],
        'source_inputs':{'alsa':core['source_inputs'],'vendor':vendor['source_inputs'],
            'compatibility':{p.relative_to(ROOT).as_posix():sha(p) for p in (ROOT/'native/pro-audio').glob('*') if p.is_file()}}}
    if helper is not None:
        members['tools/e5-sip-pro-audio']=Path(helper).read_bytes()
        record['helper']={'file':'tools/e5-sip-pro-audio','sha256':sha(Path(helper)),
            'default_operation':'none; init confirms bootloader DSP replies without reset, image is read-only, load is explicit diagnostic RAM reload'}
    members['licenses/GPL-2.0']=(ROOT/'native/pro-audio/LICENSE.GPL-2.0').read_bytes()
    members['licenses/GPL-3.0']=(ROOT/'LICENSE').read_bytes()
    members['README.zh-CN.md']=(ROOT/'native/pro-audio/README.zh-CN.md').read_bytes()
    members['BUILD.json']=(json.dumps(record,indent=2)+'\n').encode()
    destination=Path(destination);destination.mkdir(parents=True,exist_ok=False)
    archive=destination/'pro-audio-module-candidate-aarch64.tar.gz'
    with tarfile.open(archive,'w:gz') as tar:
        for name,data in sorted(members.items()):
            info=tarfile.TarInfo(name);info.size=len(data);info.mode=0o700 if name.startswith('tools/') else 0o600
            tar.addfile(info,io.BytesIO(data))
    with tarfile.open(archive) as tar:
        if sorted(tar.getnames())!=sorted(members):raise ValueError('Unexpected candidate contents')
        for name,data in members.items():
            if tar.extractfile(name).read()!=data:raise ValueError('Candidate archive verification failed')
    (destination/'BUILD.json').write_bytes(members['BUILD.json'])
    (destination/'SHA256SUMS').write_text(sha(archive)+'  '+archive.name+'\n')
    return archive
