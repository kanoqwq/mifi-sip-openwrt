# U30 Pro / F50 Pro：独立插件范围

用户要求全部集成到插件，不能修改 OpenWrt 固件、boot、内核配置或主仓库来
完成适配。T551M 验证暂停，既有开发成果保留。这里记录模块化可行性，不能
当作已经可用的 Pro SIP 通话包。

## 2026-11-08 实机只读调查

当前连接的是 U30 Pro，运行 `6.12.94-u30pro-p1`：

- 实际 `/proc/config.gz` 为 `# CONFIG_SOUND is not set`。
- `/proc/asound/cards`、`/proc/asound/pcm`、`/dev/snd` 及已加载 ALSA 模块均不存在。
- 原机设备树仍含 `audiocp_boot`、`sprd,agdsp-pd`、MCDT、音频 SIPC、VBC 声卡
  和 UMP9650 codec；对应音频设备当前没有驱动绑定。
- 存在 `l_agdsp_a/b` 和 `ch_sys_a/b`。已有基带服务的 CH 配置处理 `ch_sys`，
  不能把它当成独立音频 DSP 已启动的证据。本轮没有读取或写入 NV、固件分区内容。
- 存在 `mu300-modemd` 的既有 ubus/AT owner，但没有 ModemManager、E5 原生
  通话快照服务或 `mu300-voice`。Pro 不能直接启用现有 E5/MM 后端。

F50 Pro 共用此仓库的 Pro 内核 ABI，但本轮没有连接 F50 Pro。它自己的设备树、
固件槽与卡板配置仍须独立核对，U30 Pro 结果不能替代 F50 Pro 验收。

## 已完成的模块编译验证

`tools/build.py --pro-audio-core` 读取既有、明确登记的 U30 Pro 6.12.94
源码和匹配对象缓存。只将 ALSA/ASoC 核心的源码子集放入插件自己的固定构建
目录，通过外部 Kbuild 编译，不运行 Kconfig、modules_prepare 或 Image 目标。
模块所需的 SND 编译宏局限于该子集，运行中固件和内核生成头文件不改。

目前以下 8 个核心模块已完成 ARM64 编译和 MODPOST 符号检查：

`soundcore`、`snd`、`snd_timer`、`snd_hwdep`、`snd_pcm`、
`snd_pcm_dmaengine`、`snd_compress`、`snd_soc_core`。

构建对每个实际 ELF 检查架构、vermagic 和依赖闭合，记录加载顺序与 SHA-256，
并比对前后 `.config`、Module.symvers 和 utsrelease。输出为明确标注
`hardware_validated=false` 的测试归档，不含安装/自动加载钩子或媒体配置。
归档内的模块路径按实际目录重写并逐文件校验，不依赖原构建目录。

### 本机核心模块临时加载验证

用户授权后，在上述 U30 Pro 的同一内核上临时上传并按归档依赖顺序加载 8 个
核心模块，全部成功。`/proc/asound/version` 正常返回，`/proc/asound/cards`
为 `--- no soundcards ---`，并出现 ALSA timer 设备。没有加载任何原厂 DSP
驱动、启动 DSP 或进行通话。测试后 8 个模块已逆序全部卸载，ALSA timer 和
`/proc/asound` 均已消失，临时模块文件已删除。操作记录保存在忽略的部署目录。

这证明当前运行内核可通过插件模块补齐 ALSA/ASoC 核心；不能由此宣称 DSP、
声卡和双向语音已经正常。归档继续保持 `hardware_validated=false`，避免把
核心验证误当作整个 Pro 音频后端通过验收。

### 电源域移植检查

现有内核没有启用 `CONFIG_PM_GENERIC_DOMAINS`。原厂 AGDSP 驱动调用的
`pm_genpd_init` 和 `of_genpd_add_provider_simple` 在这种配置下会落到
`-ENOSYS` / `-EOPNOTSUPP` 的内联实现，原代码还未正确阻止后续流程。
因此，仅让原厂音频驱动编译通过不足以启动 DSP。

不能在插件强行定义这一内核配置后直接套用 genpd：它会改变
`struct pm_subsys_data` 的布局，与现有内核分配的对象不一致。

插件已增加独立的 `pro_audio_pm` 兼容层，通过现有、已导出的 `dev_pm_domain`
接口连接插件自己的音频设备；不修改上述内核结构体，不监听整个 platform
总线，也不添加轮询。原厂 AGDSP 寄存器操作作为硬件回调，共用计数保护录放音
并存、最后一个使用者退出和失败重试。主机测试覆盖 1000 次双向开关、重复关闭、
唤醒失败、停电失败重试及计数越界。系统休眠回调代码已编译，但尚未实机验证。
当前没有加载新增的原厂驱动或 DMA 模块，不能把 DSP 常开或返回假成功当作解决办法。

## 2026-11-09 驱动链路编译

`tools/build.py --pro-audio-stack` 已完成 5 个 ARM64 模块的编译、MODPOST 符号
和段引用检查：`pro_audio_pm`、`pro_audio_base`、`pro_dma_core`、
`pro_sprd_audio_dma`、`pro_audio_stack`。这包括音频内存、SIPC、原厂 DSP boot、
MCDT、codec、DAI、PCM 和声卡；不包含任何固件镜像或原机 NV。

现有内核同时缺少 DMA 引擎，因此插件包含匹配 6.12 源码的 DMA core、OF DMA
和虚拟通道支持；控制器 probe 只接受 `agcp` 下的音频控制器，不能接管 AP DMA。
原厂 PCM 使用直接 DMA API，未依赖此前核心测试包中的通用 DMAENGINE PCM。
这些模块仅为编译候选，设备绑定、真实 PCM、DSP 握手、休眠及完整资源回收仍待验证。

HFIFO 和模块控制器已放到 DSP 启动后的单独阶段，避免在 DSP 启动接口尚未
准备好时先访问 PCM 电源域。加载工具分区只读、按驱动给定范围分块传输；驱动
以字节偏移接续短写，拒绝越界及未完成镜像的启动。短读、短写错误、取消和
启动错误的主机模拟测试保证不会继续启动不完整镜像；上传失败会尝试停止 DSP。
错误恢复、邮箱/延迟工作回收和供电器注册失败回收已在源码中处理，实机仍未验证。

### 固件来源不以槽位记录为门槛

用户明确不要求绑定 Android 固件槽。`internal/proaudio.SelectFirmware` 只读选择
DSP 镜像：优先已有无后缀别名，既有槽位记录只作可选偏好，缺失、无效或该镜像
不可用时继续检查其他可用候选；显式指定的来源不静默替换。仅核对已知镜像
头格式，不固定日期、版本或文件哈希；仍须在实际加载前核对驱动提供的加载范围。
这只是镜像选择，不能当作 DSP 已启动或校验了所有固件兼容性。

## 原厂音频源与后续范围

### 2026-11-09 首轮 DSP 临时试验与修正

在用户明确授权的一轮 U30 Pro 试验中，基础模块及音频侧 DMA 控制器已加载，
从本机 `l_agdsp_a` 只读取得的 14 MiB DSP 镜像完整传入 RAM，并成功提交启动。
这只证明驱动接受了启动请求，尚不证明 DSP 握手或媒体链路可用。
后续 `pro_audio_stack` 初始化失败（insmod exit 255），没有得到可用 PCM。
试验以正常重启结束，已核对 boot ID 改变且临时模块全部消失，原机恢复。

故障回收日志明确显示 codec 对未由该消费者启用的 regulator 执行 disable。
因此兼容层现在逐个记录 codec 消费者成功 enable/disable 的引用次数，退出仅
回收自己持有的引用，不以共享 `regulator_is_enabled()` 判断所有权。电源申请、
待机设置或使能失败会中止 codec probe；devres 在 ASoC 退出回调结束后回收句柄。

另经源码和主机预处理复现，原候选配置同时注册通用和 Lark 路由驱动，两者
名称均为 `sprd-pcm-routing`，必然冲突。已按实际声卡的 Lark 拓扑只注册 Lark
实现，保留 PCM、normal PCM、deepbuffer、compress 和 DAI 支持。故障日志的
原始首条初始化错误未被截断尾部保留，故不将此冲突宣称为唯一实机失败原因。

修正版已完成编译、MODPOST、14 项 Python/C 回归及 Go race/vet、网页检查。
回归包括复现旧配置重名、验证新配置全部注册名称唯一、六阶段失败逆序回收，
以及电源未开启/重复开启/关闭失败重试/引用越界。新版尚待再次获授权实机验证；
不自动重用已结束的上一轮硬件试验授权。

### 修正版实机结果与 A/B 对照

修正版 U30 Pro 试验已成功注册 `sprdphone-sc2730` 声卡及 `FE_ST_VOICE`、
`FE_ST_VOICE_C` 等 PCM，原先的路由驱动重名失败已排除。不能将这一结果写成
双向声音或 DSP 通信已通过：首次 MISC 地址握手仍超时，TX 写指针增加而 DSP
读指针保持 0，RX 写/读指针均为 0。未见对上述错误的成功应答。

在另行获准的对照中，同一套模块分别使用本机 A、B 的 DSP 镜像，均出现相同
现象。两个试验都已正常重启恢复，核对新 boot ID 与临时模块消失。不把这一
结果归因于槽位记录，也不通过强制绑定固件槽或文件哈希绕过问题。

只读核对原厂 Android 6.6.98 音频模块及同版本 HAL 后，已确认原厂也采用
N5 分支的 DSP 启动向量计算、镜像从 offset 0 读取及 4 KiB 上传；未找到须跳过
额外镜像头的依据。参考二进制、设备树、镜像头及设备日志均只存私有诊断目录，
不纳入公开插件或提交。

插件加载器现增加启动前目标内存回读：内核通过原映射分块计算 CRC32，与工具
上传时对实际镜像计算的结果比较；不一致或无法回读就停止 DSP，不能继续启动。
这不是固件版本白名单，也不会读取 NV。实际 C 校验函数覆盖分块边界、短尾、
未完成上传、分配失败和锁释放，Go 测试覆盖不一致/回读失败不启动及停止恢复。
新增回读的后续实机结果见下节。

### 2026-11-09 RAM 回读与后续三轮结果

启动前 RAM 回读已在 U30 Pro 本机 B 镜像上实际通过，完整 14 MiB 数据与
工具上传内容一致。随后 DSP 的 TX 读指针与 RX 写指针仍保持 0，因此没有把
传输/写入不完整继续当作既定原因。

源码核查还补齐两处启动生命周期：首轮 MISC 交换借用真实 Lark BE component
的 runtime-PM 引用，完成后释放；loader 的 stop/start 在 stock 电源锁保护下，
临时打开设备树给出的 AP 寄存器访问门控，结束恢复先前位值，不保持 DSP 常开。
声卡 late_probe 必须等初始交换成功再继续添加控制项，失败时不注册一个貌似
可用的 PCM；成功持有的 MISC 通道引用在 ASoC 卸载后通过 devres 关闭。

这两项修正的后续实机结果仍是 DSP 不回应，不能将其宣称为此次故障的根因或
已恢复声音。三轮均已正常重启，核对新 boot ID、匹配机型/内核、候选模块消失。
新增生命周期 C 测试覆盖 PM 获取/释放、通道申请、两次交换、devres 失败及
自动/手动门控、已有门控、读写失败和原状态保留，累计 17 项 Python/C 测试通过，
Go race/vet 和原 E5 网页回归也通过。

下个候选增加 `boot_regs` 只读快照：在 start 回调仍持有 AP 访问时保存 DT 给出
各控制项的回读值、错误码及期望启动向量；之后读取此属性不访问硬件、不改电源。
它用于区分启动向量/复位写入未生效与 DSP 已启动后的其他问题，不是已找到根因。
候选 `20261108-172210-sip-7806` 已编译、MODPOST 与回归完成，尚待下一轮实机
授权。没有新增电话测试、固件修改、NR0 读取者或 NV 写入。

通话适配的只读基础已位于 `internal/pro/`：显式选逻辑 SIM 的单次 CLCC 请求
经既有 `mu300.modem.at` owner，控制通道留给 owner 决策；错误或解析不完整时
不发布假的空通话列表。事件筛选仅接受 owner 发布的 `stty_nr0` RING/CRING/
CLIP/CCWA/NO CARRIER。没有新增 NR0 读取者或 AT 定时轮询，也尚未接入实际
拨号/接听入口；原 E5 backend 未切换。

### 2026-11-09 DMA 注册修复与 DSP 停滞定位

已核对本机运行内核的 Build ID 与注册对象目录 `vmlinux` 完全一致，
`/proc/config.gz` 的 CONFIG 项也与构建配置一致。运行内核仍未开启 SOUND、
DMADEVICES 和 GENPD；插件提供独立模块，没有修改固件配置或启动镜像。

本机原厂 Android `vendor_boot_a` 中的音频模块与先前只读参考逐字节相同；
其 DMA 模块确认 probe 阶段只注册控制器，不开时钟、不操作 DMA 寄存器。
原候选主线 DMA 驱动提前开时钟，并在寄存器映射和通道锁就绪前申请 IRQ，
与这台机器的原厂生命周期不一致。插件现在延后 IRQ 注册、先保持 IRQ 禁用、
按 DT 注册全部两路 IRQ，并以 suspended 状态注册控制器。runtime resume
才开启时钟与 IRQ；suspend 先屏蔽并同步 IRQ 再关时钟。没有描述符的遗留
中断也会清除并继续处理其他通道，避免遗留中断阻断整轮服务。

实机仅注册 DMA 的独立试验已通过：`56300000.dma-controller` 正常绑定，
`runtime_status=suspended`；正常重启后确认临时模块消失。这只证明注册和
本轮恢复成功，尚未验证活动 DMA 传输或语音 PCM。回归同时覆盖时钟失败
回收、两路 IRQ 的挂起/恢复顺序及旧中断缺陷复现。

DSP 初始化仍失败。完整 14 MiB 镜像 RAM CRC 回读通过，启动向量与复位
控制回读符合预期；原生邮箱显示目标 DSP 的 OUTBOX5 收到消息却未被取走，
共享消息区的 DSP 读指针和 RX 写指针仍为 0。没有将“镜像上传成功”或
“已注册声卡”当作 DSP 已运行的证据。仅基础模块的有界 MISC 交换也失败，
因此不能只将故障归因于 PCM 或 SIP 层。

一次额外复位后立即握手的试验导致机器失去响应，已物理重启恢复；该试验
入口已移除，`exchange` 只接受原来的单次握手请求，不再支持重复复位动作。
不得把这条失败路径重新作为常规初始化，或用永久开电源、无限重试掩盖。

本轮只读确认的当前槽位是 Linux B、原厂 Android A；B 的 vendor ramdisk
属于 OpenWrt，不能误当原厂 Android。两槽 vendor DTB 相同，原厂时钟二进制
明确区分 AON access bit0 和 AP access bit5，未发现可直接互换的依据。
下一步需要原厂运行时电源/时钟对照；切系统仍须获得授权。DSP 固件来源可
显式选择，不要求绑定现有基带的 Android 槽位，也不按固件哈希白名单锁版本。

后续离线核查确认：插件依赖的非 AON 时钟门控实现与所取得的原厂源码一致，
未发现应将 access bit0/bit5 互换的依据。原厂 DTBO 中四份能应用到当前基础
DTB 的覆盖项已实际合成比较，音频/AGCP/邮箱节点没有属性变化；另四份因
目标引用不存在而无法合成，不能将这部分未完成验证写成全部覆盖项均通过。
本机 PM 系统的启动在现有基带框架中已有流程，不能仅凭缺少音频 DSP 应答
便擅自再次启动或复位 PM 系统。原厂运行时对照仍是未取得的关键证据。

候选 `20261108-181907-sip-61736` 编译及 23 项 Python/C 回归、Go race/vet、
网页检查通过。新增覆盖显式 `power-domains` 与同总线 provider 两种 DMA
附件路径均保持注册时不提前上电，以及异常 DT 引用和引用计数回收。本候选
没有再次部署；实机仅 DMA 注册成功的证据属于前述已恢复的那一轮试验。

从用户已有 MU5358 Android 15 6.6 源码归档中只读检查音频子目录，定位到
`bsp_kernel/kernel6.6/unisoc-modules/audio/` 的原厂 AGDSP 电源域、音频内存、
audio SIPC、audcp boot、MCDT、codec、DAI、PCM 和 machine 驱动。
已将所需 GPL 音频源码子集作为不可变快照纳入 `native/pro-audio/vendor`，逐文件
记录来源和 SHA-256；保留原版权/许可，兼容修改只在插件自己的固定构建目录
生成。未导出完整内核，未纳入私有 Android 账户、固件二进制、NV 或录音。

后续插件需要包含并分别验证：

1. 核心模块临时加载/逆序卸载已完成；新增驱动仍须独立验证。
2. 本机原厂 DSP 驱动、固件只读加载及其启动/停止所有权，不能硬套 E5 驱动。
   注册后须有真实声卡与具名语音 PCM；保留现有 CP 与 NR0 owner。
3. Pro 通话控制适配器经现有 `mu300.modem.at` 串行执行显式选卡命令，订阅
   owner 发布的 NR0 事件；不能启动另一个 NR0 读取者或引入 AT 周期轮询。
4. 现有 MU300 短信工具/收件箱适配，以及逻辑 SIM 与物理卡源的明确区分。
5. 原厂参数与 SIP RTP 的双向声音、来去电、短信、解绑、断线与结束恢复。

实机加载、DSP 路由和真实电话仍按 AGENTS.md 分别获得授权；不能通过修改
`validated` 或返回假成功越过验证。若遇到模块无法补足的内核 ABI/导出接口，
应明确报告阻塞项，不能违背用户要求去重编或更换固件。

### 2026-11-09 DSP 无应答根因与已验证路径

以下结果更新前面的调查状态。用户已授权本次 DSP 目标内除 IMEI 以外的必要
操作，不再要求每轮重复确认；实际调查仍未修改 IMEI、NV、GPT、userdata 或
启动镜像。系统对照仅使用已有启动镜像及校验过的启动控制记录。

原厂 Android 本机日志显示，DSP 在音频 HAL 启动前已经完成通信。此前把 HAL
异常恢复中的停止、重载镜像、重新启动，误当成每次正常初始化的前置条件。
实机对照确认：旧路径虽然完整 RAM CRC 与控制寄存器回读通过，DSP 却不消费
消息；不复位、不上传镜像而直接执行两项原生 MISC 地址交换，两项均立即收到
成功应答。多次 OpenWrt 正常重启后重复通过，不只依赖刚从 Android 返回的
那一次状态。这里证明正常接管有效，不宣称已确定手动复位失败的所有芯片内部
原因，也没有用强制常开电源、频繁复位或固件哈希白名单掩盖问题。

常规入口已改为 `e5-sip-pro-audio init`：

- 基础模块先注册；确认原生 MISC 两项实际应答后，再加载声卡/PCM 模块。
- `attach` 拒绝本轮已经上传镜像或修改启动控制的 loader；失败不自动重载。
- `init` 不选择 A/B 镜像，不读取/写入固件分区，不要求绑定基带固件槽。
- 原有 `load` 只作为显式诊断重载保留，不能用于正常启动。

完整栈已实机注册 `sprdphone-sc2730` 和具名语音 PCM。只打开
`FE_ST_VOICE_PCM_P`、`FE_ST_VOICE_C` 仍收不到帧；原厂通话日志揭示还需要主
通话 `FE_ST_VOICE` 的双向 hostless 路径，8 kHz 单声道、160 帧 × 2。原厂实际
Lark 路由是 `VBC_DA0_CODEC VOICE_DA0_CODEC`、`VOICE VOICE_AD0_AD1_CODEC`、
`DSP_VOICE_PLAY VOICE_PLAY`、`DSP_VOICE_CAP VOICE_CAP`，不能套用旧 E5 的
`S_VOICE_*` 控件名。插件按具名 PCM 解析真实卡/设备编号，保存并回读四项
路由，结束逆序恢复。主通话 PCM 使用内核回传的 boundary 禁用 hostless
空缓冲自动停止，不能把 32 位 `-1` 直接当成 64 位 ALSA boundary。

补齐该路径后，既有 AT owner 接通运营商自动语音测试，成功读到实际采样。
后续持续试验读取 15,360 帧，其中 13,516 个采样非零；未保存录音。测试结束
经同一 owner 挂断，路由回读恢复，再正常重启确认所有临时模块消失。
这是 DSP/本机语音 PCM 证据，不等于 SIP RTP、Linphone 双向通话已经完成。

同时修复了两项会误导诊断的 ALSA 行为：录音超时但仍 RUNNING 时先 DROP
再 PREPARE/START，避免恢复过程产生二次 EBUSY；播放同时核对 ioctl 与
`xferi.result`，正确处理短写及负返回，不能将未入队采样作为成功播放回执。
有界持续检查的收发方向分别阻塞于 DSP 时钟，不引入额外定时器驱动音频。

这些改动都已进入独立插件源码、原生模块候选和 `tools/build.py` 构建流程。
原 E5/T551M 后端未切换，也未改三个固件仓库。F50 Pro、真正断电冷启动、
长时双向通话、热卸载和 Linphone 端到端测试仍须单独记录，不借用本机结果。
原厂完整 `clk_summary` 在本机触发过 SError，已留存故障证据；不再读取该入口，
只使用已确认安全的单项缓存/日志参考。

最终持续对照使用 `20261108-191324-sip-72392` 构建候选：本机 U30 Pro
接通运营商自动语音后，同步播放静音与采集 15,360 帧，其中 8,044 个采样
非零，播放 XRUN 为 0。采样只计数后丢弃。成功路径已全部由编译后的
`pcm-check` 和 `internal/voicepcm` 执行；外部脚本只负责经既有 AT owner
建立、结束这通有界测试电话，不再代替源码设置路由或打开主通话 PCM。
Go race/vet、23 项 Python/C 回归和网页检查通过，模块完成匹配 ABI 编译。

据此可关闭“DSP 初始化、通信与可用语音 PCM”这一短期目标。完整 SIP 插件
仍按迁移对照表单独验收，不将 `media_validated` 改为 true，也不声称已经验证
远端人声播放质量、Linphone 双向音频、长期稳定性或 F50 Pro 硬件。

### 2026-11-09 插件运行时与二维码集成

已将基带 owner 适配、原生短信池、DSP 接管、主通话 PCM 生命周期、具名
Lark 路由保存／恢复及无 amixer 时的原生六项控件访问纳入插件构建。E5 原有
ModemManager 后端保留；Pro 仅按实际 model=u30pro/f50pro 启用新适配器。

实机发现 `mu300.modem status` 登记的 NR0 实际归 command broker 管理，
目录为 /run/mu300-at2。它将 ^DSCI/^CONN/^CEND 写入该 owner 的 NR0 日志，
但没有全部发布到 ubus。此前只订阅 ubus 导致 SIP 保持 180／拨号中，基带
实际已经接通。本插件通过 owner 状态动态解析 NR0 日志路径，再以 inotify
补收新增语音行。不会打开 /dev/stty_nr0、抢串口、固定使用某个 at 目录或
把控制命令改送 NR0。监听包括持有写入 fd 未关闭时的 IN_MODIFY；查询回复
不触发下一次查询，并处理部分行、轮换、截断后快速增长和初始日志不存在。

构建 20261108-200831-sip-82837 已通过 Go race/vet、23 项 Python/C 回归、
LuCI 实际视图 fixture、翻译和 ARM64/模块包校验。热更新未更换主固件、
内核或模块，不重启机器，没有 IMEI／NV／GPT／userdata 写入。

U30 Pro 热部署后，二维码 RPC、CGI XML 内容、HEAD、重复 GET、无缓存头
与撤销后的 404 均通过。二维码源是 Linphone 官方支持的远程配置 URL，
生成和过期管理都由用户／HTTP 请求触发，不加入定时清理或 AT 查询。

随后实际 SIP 客户端验证 REGISTER、呼出、接通、非静音下行 RTP、BYE、
基带挂断与注销成功。四秒采样共 283 包、45,280 个 PCMU 采样，20,968 个
非静音；上行发送静音，不据此确认远端人声质量。私有证据分别保存于
out/deployments/20261109-040928-pro-qr-event-hotfix 和
out/deployments/20261109-040940-pro-sip-protocol，未纳入发布包。

剩余验收仍包括 Linphone App 实际扫码、来电、双向人声及真实短信连续收发、
F50 Pro 硬件与长期稳定性；当前 media.json 的 validated 保持 false。测试账号
凭据由本机私有部署记录保管，源码／发布包不携带固定账号或有效二维码。
