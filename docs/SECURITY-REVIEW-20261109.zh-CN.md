# 插件与开放 API 安全检查（2026-11-09）

范围：本独立插件的 Go 程序、LuCI 页面、REST/SSE/WebRTC 权限边界、短信／通话
队列、语音信箱／录音管理和浏览器依赖。攻击性验证均使用隔离夹具；不拨打真实电话、
不发送运营商短信、不读取或修改 NV／IMEI。本轮修正尚不能视为真实电话／短信验收。

## 确认并修正的问题

| 问题 | 原行为及触发条件 | 修正 |
| --- | --- | --- |
| API WebRTC 状态越权 | 持有 calls.write 的客户端建立媒体会话后，数据通道沿用 LuCI 的整机通话／录音状态，未应用 API 的读权限和槽位边界 | 数据通道按会话槽位和 calls.read 过滤原生通话；没有读权限仅保留自身控制所需的通话标识；录音事件另核对 recordings.read 和通话 owner，不披露其他会话的录音 |
| 仅写权限返回原内容 | 知道条目 ID 的 mailbox.write／recordings.write 密钥可通过 PATCH 响应读到原号码、标题和备注 | 没有相应 read 权限时只返回 `{ok:true}`；有读权限仍返回更新后条目，保留既有调用方式；OpenAPI 响应同步修正 |
| 慢请求跨过撤销 | 请求头认证通过后，密钥在请求体到达期间被停用，旧授权仍可保存设置 | 完整解析请求体后重新核对密钥版本／有效性；权限检查与 SSE 发送同样重查有效性 |
| 连续撤销通知丢失 | 处理第一次密钥变化时，基带状态刷新回调阻塞；第二次撤销发生在回调期间，可能错过清理事件 | 在处理回调前订阅下一次变化；用阻塞回调夹具确认两次撤销均完成清理，无新增轮询 |
| 完成结果落盘失败后永远 pending | 动作已经完成，但写结果遇到 I/O 错误，工作槽位一直不释放，客户端可能一直等待 | 在内存标记 uncertain 并释放工作槽位、发布结果通知；原有持久意图保留，重启及同 ID 重试均不会再次执行动作 |
| 录音停止文档使用错误 ID | 文档把 record_stop 的 id 写成录音文件 ID，实际控制器需要通话 ID | 三语文档和 OpenAPI 统一为插件通话 ID；录音文件 ID 仅用于条目管理及下载 |

SIP 摘要校验另改用解码后固定长度、常量时间比较，仍兼容十六进制大小写。
这是防御性加固，本轮没有证明原先的耗时差可以在实际网络上被利用。

## 依赖与工具链

原构建使用 Go 1.25.3，govulncheck 对该构建图报告了 31 个符号级可达告警。
这只表示静态调用图可达，不等于本机配置下存在 31 个已验证的远程利用方法。

现要求 Go **1.26.10**，并固定更新 x/net 至 **v0.62.0**、x/crypto 至 **v0.58.0**、
x/sys 至 **v0.50.0**；相应源码已重新 vendor，构建清单记录实际 Go 版本。
依据是 [Go 官方安全补丁记录](https://go.dev/doc/devel/release) 与
[Go 漏洞数据库](https://go.dev/doc/security/vuln/database)。例如旧版网络依赖涉及
[GO-2026-5942](https://pkg.go.dev/vuln/GO-2026-5942) 的 DNS 消息解析异常。

修正后源码符号级扫描为 0。数据库仍会在模块层面列出 x/crypto/openpgp 的弃用告警
GO-2026-5932；插件不导入该包，vendor 中也没有该目录，不能把它当成运行时暴露。
浏览器依赖 wavesurfer.js 8.0.5、webrtc-adapter 9.0.6、fflate 0.8.3 的 npm 公告查询为 0。
数据库有时间范围，零告警不代表不存在未知漏洞。

成品二进制扫描的额外结果：发行程序使用 `-s -w` 裁剪符号，govulncheck v1.8.0 和
v1.9.0 都对 OpenPGP 输出了一条保守告警。核对
[官方 binary.go 的处理](https://github.com/golang/vuln/blob/v1.9.0/internal/vulncheck/binary.go)
确认：无法取得符号时会退回整个模块级别，并用 `<包路径>/*` 作为占位符，而不是证明
该函数已编入成品。本工程的实际 `go list -deps` 和 vendor 均不含 OpenPGP；已将这一条
归为模块级保守告警，没有全局屏蔽该公告，也没有改扫描器退出码强行报零。

成品使用 Go 1.26.10，已核对待扫描程序与包内程序的 SHA-256 相同。
隔离 ARM64/uhttpd 验证通过了真实 HTTPS、Bearer 头、权限拒绝、明文拒绝、SSE
立即转发、并发页面访问和撤销关闭。此结果不等于真实运营商通话验收。

## 回归范围与复跑

- 从 OpenAPI 枚举全部 **33 个方法**：无密钥全部拒绝；只有状态权限的密钥无法进入短信、
  通话、语音信箱、录音等写入／读取流程。发现接口、状态和接口描述按文档允许读取。
- 已知资源 ID 的跨槽位、跨密钥、跨会话访问；媒体会话操作、上传令牌和操作结果归属；
  SSE 历史续接中的槽位、数据权限、操作所属密钥隔离。
- 路径穿越、错误 Origin、Cookie／URL 代替 Bearer、超大／畸形 JSON、未知字段、非法
  号码、速率限制；确认夹具短信后端未被调用。
- Go race 检查；真实回环 WebRTC 的音轨、控制及跨槽位状态隔离；原有 LuCI 通话行为。
- 文件替换／删除期间的流式下载；磁盘错误后的去重和服务重启恢复。
- JSON 181,782 次、ZIP/WAV 498,589 次、SIP 761,351 次变异测试，共 **1,441,722 次**，
  本轮未触发崩溃；这些数量只是有界变异测试，不构成穷尽证明。

使用登记的现有工作区，在 Linux／WSL 仓库根目录执行：

```sh
python3 tools/build.py --test-only
python3 tools/build.py --fuzz-only --fuzz-seconds 15
```

依赖审计器固定为官方 govulncheck v1.8.0，不安装到系统目录，也不运行设备操作：

```sh
GOBIN=/home/kano/openwrt-build/native/e5-sip-gateway/audit/bin \
  go install golang.org/x/vuln/cmd/govulncheck@v1.8.0
python3 tools/security_audit.py
```

成品另做二进制扫描与隔离 ARM64/uhttpd HTTPS 检查：

```sh
python3 tools/security_audit.py --binary /path/to/e5-sip-gateway
python3 tools/build.py --arm-smoke out/releases/任务/插件包.tar.gz
```

对裁剪符号的发行程序，上述二进制命令会因 OpenPGP 的保守告警返回非零；需要结合
报告和源码依赖图人工审阅，不能把退出码自行改成成功或宣称所有扫描均为零。

测试日志保存在 `out/build-logs/`，审计结果在 `out/security-reports/`，均不纳入提交。
报告不包含真实密钥、账号、电话号码或短信正文。硬件、内核、uhttpd／LuCI 的整个发行版
及真实运营商服务不属于此次依赖扫描的覆盖范围；实机部署需按仓库规则单独授权。
