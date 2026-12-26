# OpenWrt 蜂窝 SIP 网关

在 OpenWrt 上将蜂窝语音和短信接入 SIP 客户端，并通过 LuCI 管理网关。插件适用于可信的 IPv4 局域网，当前处于开发阶段。通话可用性取决于本机固件和经过验证的媒体配置。

> [!WARNING]
> **合规使用与免责声明**
>
> 严禁将本项目用于任何违法用途，包括诈骗、骚扰、发送垃圾短信、非法外呼、冒用他人身份或号码、未经授权访问通信系统，以及非法监听、录制、截取或传播通信内容。
>
> 部署和使用前，请确认你有权操作相关设备、账号和通信线路。启用通话录音、语音信箱或处理短信时，应依法取得必要授权或同意，并妥善保护通话、短信及个人信息。使用者须遵守适用的法律法规，并对自己的部署和使用行为负责。

**固件要求**：本插件仅支持下列三个仓库构建的 OpenWrt 固件。请安装与所用固件及内核版本匹配的插件包。

- [E5 · sprd-linux-devs/e5-linux](https://github.com/sprd-linux-devs/e5-linux)
- [MU300 · kanoqwq/mu300-linux](https://github.com/kanoqwq/mu300-linux)
- [Pro · kanoqwq/u30pro_openwrt](https://github.com/kanoqwq/u30pro_openwrt)

## 功能

| 功能 | 使用方式 |
| --- | --- |
| SIP 客户端 | 使用 Linphone 等兼容客户端，通过 UDP 或 TCP 注册。支持蜂窝来去电、PCMU 音频、DTMF，以及已注册 SIP 账号之间的内线互拨。 |
| 短信 | 通过 SIP MESSAGE 提交和接收短信。离线客户端的待投递短信最多保留 72 小时。提交成功表示网关已受理，运营商送达状态需另行确认。 |
| 网页电话 | 通过 LuCI 使用 HTTPS 和 WebRTC 拨打、接听及挂断电话，支持联系人、通话记录和回拨。 |
| 语音信箱与录音 | 可按槽位设定自动接听条件和提示音，并在 LuCI 回放或下载留言和录音。语音信箱和自动录音默认关闭。 |
| 开放 API | 可选启用 HTTPS 接口和可续接的 SSE 事件。应用密钥可限制权限、槽位和有效期。 |

LuCI 界面支持简体中文、英语和土耳其语。

## 快速开始

1. 从 [OpenWrt ARM64 Release](https://github.com/kanoqwq/mifi-sip-openwrt/releases/tag/continuous) 下载 APK，在 OpenWrt 25.12 上执行 `apk add --allow-untrusted ./<软件包>.apk`。在 LuCI 打开 **服务 → SIP 蜂窝网关**，设置实际的局域网监听地址，再启用网关。首次安装时服务默认关闭。
2. 创建账号，选择 **槽位 0（IMEI1）** 或 **槽位 1（IMEI2）**。配置中的 `sim: 0/1` 对应这两个槽位，通话期间固定使用选定槽位。
3. 在 Linphone 添加第三方 SIP 账号，填写用户名、密码、监听 IP 和端口，选择 UDP 或 TCP，启用 PCMU。也可在 LuCI 生成五分钟有效的绑定二维码，交给预期客户端扫描。[Linphone 绑定说明](docs/LINPHONE-BINDING.zh-CN.md)
4. 使用网页电话时，通过 HTTPS 打开 LuCI，允许麦克风访问，并等待音频连接就绪。[网页电话与语音信箱](docs/WEB-PHONE-VOICEMAIL.zh-CN.md)

## 通话与兼容性

网关复用固件现有的通话和短信服务，语音状态来自已有快照或事件，每次最多桥接一通蜂窝电话。拨号、接听和语音信箱均要求本机媒体后端就绪。请按目标固件分别验证双向音频，并按实际用途验证网页电话、录音及来电流程。[媒体验证步骤](docs/HARDWARE-VALIDATION.zh-CN.md)

SIP 客户端使用 UDP／TCP 和 RTP，请将监听地址限定在可信 LAN。网页电话使用 HTTPS 和 WebRTC。管理 HTTP 绑定回环地址，安装后的控制面板由 LuCI／rpcd 鉴权。

## 构建与离线验证

在 Linux 或 WSL 下准备 Python 3、Node.js、Docker 和 `go.mod` 指定的 Go 工具链。Go 依赖已收录在 `vendor/`。构建优先复用已有的 `/home/kano/openwrt-build`，也可通过 `OPENWRT_BUILD_WORKSPACE` 指定路径。普通检出可直接构建，默认工作区为 `out/build-workspace/`。

```sh
python3 tools/build.py              # 生成 ARM64 开发归档
python3 tools/build.py --test-only  # 运行离线检查
python3 tools/build.py --apk        # 构建 OpenWrt aarch64_generic 软件包
```

公开构建自动下载并校验固定版本的 Pro 模块、MU300 模块和 `agdsp.bin`，用固定版本的公开 apk-tools 容器打包。用户无需提供内核、SDK、DSP 文件或私有仓库凭据。产物位于仓库的 `out/releases/`，构建日志位于 `out/build-logs/`。升级时保留设备上的账号、配置和录音。

可用 `--arm-smoke <归档>` 或 `--apk-smoke <软件包>` 在现有的断网 ARM64 容器中验证对应产物。离线验证使用模拟输入，实机通话和音频验收按目标固件单独进行。

`main` 更新后，GitHub Actions 会运行离线检查并更新 [OpenWrt ARM64 Release](https://github.com/kanoqwq/mifi-sip-openwrt/releases/tag/continuous)，提供完整 APK、归档和 SHA-256 校验值。

Pro 6.12.94 和 MU300 7.2.8 的模块及 MU300 DSP 由[独立音频资产 Release](https://github.com/kanoqwq/mifi-sip-audio-assets/releases/tag/audio-r26) 提供。对没有现成音频栈的 MU300，加载 DSP 时仍需目标固件已在启动阶段预留音频内存。

维护其他内核的模块时，可在已登记的工作区使用 `--apk-local`，并按需指定 `--mu300-module-profile` 或 `--mu300-dsp`。

## 文档与许可

- [架构与测试范围](docs/ARCHITECTURE.zh-CN.md)
- [通话录音、语音信箱与内线互拨](docs/RECORDING-AND-INTERNAL-CALLS.zh-CN.md)
- 开放 API 文档 ·[简体中文](docs/OPEN-API.zh-CN.md) · [English](docs/OPEN-API.en.md) · [Türkçe](docs/OPEN-API.tr.md)

项目按 [GPL-3.0](LICENSE) 授权。来源和迁移记录见 `ORIGIN.json`，随附依赖遵循各自的许可证。
