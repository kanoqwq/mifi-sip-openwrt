# 结构与验证边界

## Pro 适配

`/etc/mu300/model` 明确为 `u30pro` / `f50pro` 才选择 Pro adapter。
MU300 发行版且实际为 UMS9620 的设备复用相同的基带／短信控制层，保留独立
媒体后端；E5 继续使用本机 ModemManager。原生 owner 的命令经既有
`mu300.modem.at`，每次以逻辑 SIM
前缀与操作组成单条事务；监听既有 owner 发布的 NR0 事件后查询通话，不增加
串口读取者或定时 AT 轮询。公开 call ID 包含本次进程随机会话与生命周期序号，
不能把两卡各自的 CLCC index 当作全局身份。挂断/按键音前重新核对目标；存在
同栈多通电话时拒绝含糊的全栈 CHUP。进程重启后不按可能复用的 index 认领旧电话。

Pro 语音由插件内核模块、原生 DSP 握手、主通话 hostless 子进程与额外注入/采集
子进程组成。驱动加载前校验整套包、模块格式与运行内核接口，不以 Build ID
作为版本白名单。只在确认原生 MISC 应答后注册完整音频栈，
不复位或重载 DSP。停服先结束媒体和挂断自有电话，再退出事件观察器；模块保持
无活动 PCM 的空闲状态，不强制卸载未经验证的驱动栈。模块升级若改变实际二进制，
需要正常重启清理旧实例；仅修改 UI/Go/文档不会使相同模块失去所有权。

Pro 使用本机 `sms-pool.sh` 解析工作池路径，读两个逻辑 SIM 的原生文件，不标记
已读、不删除、不复制接收器。发送使用原有 `mu300-sms`，干净环境及独立会话，
保留换行和明确选卡；无正向原生提交确认时报告未知，不自动重发。接收游标按
逻辑 SIM 独立保存，避免两个原生池从相同编号开始时相互遮蔽。

`tools/build.py --pro-plugin` 同时打包网关、网页、翻译、未验证的模型配置及
依赖闭合的驱动。默认不启用未验收媒体；`--media-trial` 或 root 写入的 RAM
验收标记仅供明确授权的开发验证，页面显示验收模式，不持久化 `validated=true`。

## 数据路径

Linphone 经 LAN SIP UDP/TCP 连接网关，LuCI/rpcd 承接管理鉴权。internal/gateway 将 SIP dialog 绑定账号、逻辑 SIM 和精确 MM call ID；internal/e5 调用现有 ModemManager 及短信服务，不读取 AT 端口。

既有语音状态 /run/e5-voice-audio/status.json 和收件箱 /etc/e5-sms/inbox.json 的原子更新由 inotify 监听。SIP 注册、事务和 RTP 的协议时钟不用于轮询基带。30 秒维护时钟只更新进程状态和处理 SIP 短信待投递重试。

| 目录 | 职责 |
| --- | --- |
| internal/sip | 消息编解码和 Digest |
| internal/gateway | 注册、通话状态、UDP/TCP、短信转接和持久化接收队列 |
| internal/e5 | MM 呼叫控制、已有短信工具、精确通话所有权恢复 |
| internal/media | RTP/G.711、命名 ALSA 端点、媒体配置和路由恢复 |
| internal/delivery | 短信提交前落盘去重，未知结果不重发 |
| internal/watch | 文件原子更新事件和可取消的 inotify 等待 |
| internal/config、internal/control | 配置原子保存、并发互斥、密码脱敏、rpcd |
| openwrt | procd、LuCI、ACL、主题样式和 SDK 软件包定义 |

## 通话

去电先确认媒体配置可用，预留桥接资源，再创建并启动返回的 MM call ID。呼叫进入 active 后启动真实 PCM 流，成功采到 PCM 才向 SIP 返回接通。取消与创建竞态会清理后返回的 call ID，不创建第二通电话。

来电只转接与账号 SIM 匹配的已注册客户端；客户端确认后才接受该 MM 通话。处理拒接、来电消失、迟到的 200、ACK、CANCEL、BYE、媒体故障和结束恢复。E5 原生语音快照会直接移除已结束通话，因此同时处理“已见过的 call ID 消失”。

正常停服会取消媒体并等待已有清理操作。呼叫所有权记录绑定本次系统启动、D-Bus 实例、MM owner、call ID、SIM 和号码摘要，恢复时逐项核对；不接管任意通话。仍须通过真实 MM 重启、蓝牙切路由和本机接听场景验证完整交接。

## 媒体

媒体配置位于 /etc/e5-sip/media.json，默认不提供已验证配置。只接受显式主板兼容标识、明确证据及当前支持的原厂 PCM 几何，不固定 ALSA device 编号。当前实现 8 kHz SIP、16 kHz 上行和 8 kHz 下行；其它几何须新增证据和适配。

仅操作媒体配置明确列出的 DSP 注入／捕获控制，不停止既有音频 owner。开始前保存原值，恢复时核对当前值仍是本次应用值，避免覆盖其他 owner 的后续修改。PCM 子进程绑定父进程生命周期，管道错误会结束桥接，不用静音伪装已打通音频。

上行已直接复用参考 SIP 仓库的原始 ALSA writer，通过本程序的 `voice-play`
子进程接收 8 kHz PCM，在 writer 内按硬件回读参数转换到 16 kHz；以 DSP
阻塞写入推进，不再使用 40 ms 定时器喂音频。子进程只有在参数、满缓冲和
START 完成后才通知父进程就绪。

原生通话 owner 必须属于相同 SIM 和 call ID。下行由本程序的 `voice-capture`
子进程通过 ALSA ioctl 完成，独立给出 PREPARED 标记；在收到父进程的明确
启动命令前不会 START 或读取音频。注入就绪、采集 PREPARED 后，
读取当前三项 DSP profile 和 `VBC_VOLUME` 并重新应用，再启动采集。
这保留原厂 HAL 配置参数位于录音 PREPARE 与首次读取之间的边界，
避免在运行中的采集场景上重应用参数。
不计算或固化校准值，不读取第二份 DSP 通知流。关闭额外 PCM 后也只对仍然
相同的原生通话重新应用其最新配置，换卡、换通话或 owner 结束则跳过。
子进程检查真实 HW_PARAMS 回读与 READI 的返回帧数；不输出未读取的缓冲尾部。
这些顺序与恢复路径已用离线进程 fixture 回归，新的采集顺序尚未完成真实声音验收。

固件的独立下行采集不可用时，可显式配置混合采集与 `echo_cancellation`。
此模式必须使用 E5 原生的 ADC2 数字增益静音，不关闭麦克风器件的供电路由。
参考仓库的回声消除器只接收 writer 确认已进入 PCM 的原始参考，不能把网络入队
或管道写入当作播放时刻；欠载重启会重置参考。该模式不自动激活，仍要求本机
媒体实测配置。恢复数字增益同时检查 native call ID、SIM 及用户静音意图。

## 短信

发送正文通过 0600 临时 UTF-8 文件交给已有发送工具，保留换行。按账号、Call-ID 和 CSeq 落盘记录 intent 后才回复 202 和提交基带。慢速多段短信不会让 SIP 客户端一直等待完整的基带发送事务。202 仅表示接受；失败或未知结果展示在网页，不能解释为送达报告。

完成的提交记录保留 30 天，启动时清理过期记录；未知 intent 不自动删除或重发。入站队列独立保存、按账号和 SIM 投递、按 SIP 响应确认，最长保留 72 小时，最多 2048 个投递副本，超限或保存失败不前移源收件箱游标。设备原收件箱由现有短信服务管理，本插件不删除短信或更改已读状态。

## 已做与未做的验证

已做：真实回环 UDP/TCP、Digest／重传、呼叫状态 fixture、取消竞态、迟到响应、精确 call ID、所有权恢复、CPIM／UTF-8／换行、发送去重、离线接收恢复、RTP 双向回环、DTMF 去重、事件监听、LuCI 账号流程、翻译对照、race 和 vet。

T551M 已完成 OpenWrt 部署、协议客户端注册／解绑及真实电话上行测试音；下行
尚未通过。未做：Linphone App 实际绑定／解绑与持续双向通话、真实运营商短信、
远航41S 双向 PCM／回声／音量／路由恢复、蓝牙／本机通话交接、SDK apk 构建。
这些项目未通过前，不能称为完整可用或正式发布。

协议依据：[RFC 3261](https://www.rfc-editor.org/rfc/rfc3261.html)、[RFC 3428](https://www.rfc-editor.org/rfc/rfc3428.html)。
