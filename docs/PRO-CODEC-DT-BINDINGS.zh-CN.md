# UMP9650 codec 两种设备树绑定

用户的 U30 Pro 运行 2026-11-13 固件、插件 0.4.0-r12，报
pro_audio_voice_pcm_missing。只读结果确认模块均已加载，codec 及 sound@0
延迟探测，/proc/asound/cards 无声卡。codec 首个失败项是缺失的
sprd,syscon-aon-apb，而非模块 ABI 拒绝加载。

该设备的 UMP9650 节点包含 aud-aon-regs、digital-codec、power-domains 和
sprd,syscon-pmu-apb，但没有显式 AON、AGCP、DVFS 及 26MHz 控制属性。
这是与现有原厂参考完整绑定不同的精简形式。按设备本身的引用可解析：

- power-domains 指向 sprd,agdsp-pd，其 ap_access_ena 的 provider 是 AON syscon。
- aud-aon-regs 指向音频 APB syscon；原厂完整绑定的 AGCP、DVFS 引用也指向它。
- 本机两种 provider 均声明 sprd,ums9632-glbregs。phandle 数值和物理基址不写入代码。

26MHz 控制使用 UMS9632 硬件定义：AON 偏移 0x350、位 6。依据为维护机已保存
的原厂 U30 Pro 6.6 设备树和 F50 Pro 原厂参考，两者完整绑定均给出
clk26m_sinout_pmic_en = <AON-provider 0x350 0x40>。这些参考只证明该 SoC
定义，不代表故障机已做寄存器／音频验证；不把私有捕获文件加入源码或构建输入。

pro_codec_dt.inc 在 codec 消费端解析两种绑定：完整绑定继续使用它实际声明的
syscon 和参数；只有整组显式属性缺失且保留精简绑定引用时才采用精简形式。
无效的现有属性、不完整的显式形式、未知 provider 或未就绪 regmap 不改选其他
资源。不会修改 live DT、固件、clock provider、IMEI 或 NV，也不绕过 DSP／PCM 检查。
vendor/ 原始源码保持不变，tools/pro_audio_vendor.py 只在插件自己的固定 staging
应用兼容改动。改动会重编插件音频模块并随 APK 收录。

离线 C 夹具直接执行生产适配函数，覆盖两种绑定、实际完整参数、错误传播、
残缺配置、错误 power-domain／SoC、缺失引用和节点引用计数；生成后的生产
codec probe 也核对全部五项 syscon 消费者都使用适配函数。
硬件恢复仍需新 APK 安装并正常重启后检查声卡／PCM，不把离线通过视为实机通过。

## 本轮验证

- Go 全套竞态测试、go vet 和音频原生／构建检查 38 项通过。
- ARM64 codec 模块及依赖闭合集合编译通过，原固件内核输入未修改。
- OpenWrt APK 0.4.0-r13 构建完成；隔离 ARM64 容器中实际安装、可执行权限、
  E5／Pro 适配器、音频模块收录、默认关闭及配置保留／卸载检查通过。
- 构建日志：out/build-logs/20261114-150702-sip-65460/command.log。
- APK 检查：out/build-logs/20261114-150905-sip-67262/command.log。
- APK SHA256：01c54ff7c3b670ae242cabfae3e6bffbb38d6b2e06392b2d680a2708074d3c45。

升级会替换磁盘上的音频模块，旧驱动仍在内存时不能声称已应用新实现。
使用正常重启加载新模块，不强制卸载／重载活动 DSP，不需刷 OpenWrt 固件。
