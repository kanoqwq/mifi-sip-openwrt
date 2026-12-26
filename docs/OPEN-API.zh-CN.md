# 开放 API v1

入口：**服务 → SIP 蜂窝网关 → 开放 API**。先启动网关服务；只使用 API 时不必创建
Linphone 账号。开放 API 默认关闭，接口通过设备现有 HTTPS 提供，不新增公网管理
监听端口。HTTP 处理器在私有 Unix socket 上运行，网页管理仍由 LuCI/rpcd 鉴权。

## 接入

1. 在开放 API 页面启用开关，为每个应用分别创建密钥，选择权限、槽位和可选的到期时间。
2. 保存只显示一次的完整密钥。设备仅持久保存 SHA-256 哈希，不保存明文；不要把密钥放进
   网址、模型提示词、日志或版本库。最近使用时间只在内存记录，不因请求持续写闪存。
3. 从页面下载 OpenAPI JSON；页面下载的版本会带当前设备的 HTTPS 地址，适合导入 AI
   工具。也可下载 Python 标准库客户端，或直接使用任何 HTTP/SSE 客户端。
4. 信任自己设备的 HTTPS 证书。示例的 `device-ca.pem` 必须来自自己的设备／证书颁发者，
   不把关闭证书校验作为客户端默认行为。

```sh
export E5_API_KEY='从网页取得的密钥'
BASE='https://192.168.77.1/cgi-bin/e5-sip-api/v1'
curl --cacert device-ca.pem -H "Authorization: Bearer $E5_API_KEY" "$BASE/status"
curl -N --cacert device-ca.pem -H "Authorization: Bearer $E5_API_KEY" "$BASE/events"
```

密钥可编辑权限、允许槽位和到期时间，可停用、启用、轮换或删除。轮换使旧密钥立即失效；
权限变更使既有会话重新鉴权。停用、删除、过期或关闭 API 会关闭事件连接及该密钥拥有的
WebRTC／通话会话。已接受的短信可能已经进入原有发送队列，撤销密钥不等于撤回短信。
管理密钥的接口仅在 LuCI/rpcd 管理通道提供，API 密钥不能创建其他密钥或修改自身权限。
浏览器调用只允许设备 HTTPS 同源页面，不开放跨站 CORS；原生应用、Python 和 AI
服务端客户端直接使用 HTTPS Bearer 鉴权。

## 权限与槽位

| 权限 | 能力 |
| --- | --- |
| `status.read` | 服务和音频就绪状态 |
| `events.read` | SSE 订阅；具体事件还需对应的读权限 |
| `sms.read` / `sms.write` | 读取原生收件箱／发送短信 |
| `calls.read` / `calls.write` | 读取通话状态／创建媒体会话和控制通话 |
| `mailbox.read` / `mailbox.write` | 留言、提示音、设置的读取／修改 |
| `recordings.read` / `recordings.write` | 通话录音的读取／修改 |

逻辑编号固定为 **槽位 0（IMEI1）／槽位 1（IMEI2）**，不是内置／外置卡的编号。
所有列表、分页、音频下载、实时事件和历史续接都按允许槽位过滤。开始／停止通话录音
同时需要 `calls.write` 和 `recordings.write`；实际音频访问还需相应读权限。

## 不重复执行的短信与通话操作

这些 POST 请求须在 JSON 中带 `request_id`，格式为 8–128 位字母、数字、`_.:-`。
UUID 合适。**同一意图的重试保留同一个 ID 和内容；新意图才换 ID**。同一密钥用相同
ID 配不同内容返回 `409 request_id_conflict`。ID 不依赖客户端临时连接或 LuCI 事务。

```json
{"request_id":"唯一的UUID","slot":1,"number":"目标号码","text":"第一行\n第二行"}
```

`POST /sms` 返回 `202` 和操作对象。它表示设备已落盘接受意图，不代表运营商送达。
通过 `GET /operations/{id}` 或 `operation.completed` 查询结果。`complete` 表示当前命令
已处理：短信是原生发送器已返回成功，拨号仍需看通话状态是否真正接通。

`pending` 表示处理中；`failed` 表示命令失败；`uncertain` 表示重启或超时后不能确认结果。
后两种情况也不要自动换 ID 重发；先核对设备、收件人或通话状态。发送前落盘意图，服务
重启会把未完成意图标为不确定，不自动补发。设备保留七天的已完成意图，不确定意图不
自动删除；最多 16 条在处理、4096 条保存记录，满时拒绝新操作，不挤掉去重凭据。

## SSE 事件

每个密钥一条连接，每台设备最多两条。空闲时没有 AT 查询；仅活跃连接有一次 25 秒
保活注释，40 秒时正常结束，以适应 uhttpd CGI 超时及并发额度。客户端稍作等待后用
`?last_event_id=实例ID:序号` 续接。uhttpd 的 CGI 仅转发固定 HTTP 头，所以请求 ID 放
JSON、续接游标放查询参数；密钥始终放 Authorization。

- `ready`：已建立连接，包含该密钥可见的状态快照。
- `calls.changed`：允许槽位的通话状态变化。
- `sms.received`：原生短信服务确认的新收件；首次扫描不重放历史收件箱。
- `operation.completed`：本密钥提交的操作结果。
  它需要 `events.read` 和原操作的写权限，不要求额外授予短信／录音内容读取权限。
- `mailbox.*` / `recordings.*`：录制开始／结束、元数据修改、删除、设置／提示音变化。
  录制结束可能是成功、错误或中断，应据 ID 获取最终条目状态。
- `reset`：进程已重启或 512 条内存事件历史不足。重新获取收件箱／通话快照以对齐状态。
- `reconnect`：正常续接；`revoked`：当前凭据失效，停止使用旧密钥重连。

事件订阅和发布沿用现有基带 owner 的通知、文件事件及录音落盘通知，不增加 NR0 读取者。
SSE 不把短信正文写到另一份持久事件日志，进程间补漏依赖原生收件箱和持久操作结果。

## Python 示例

将网页下载的客户端保存为 `e5_sip_client.py`：

```python
import os
from e5_sip_client import Client, RequestUncertain

c = Client('https://192.168.77.1/cgi-bin/e5-sip-api/v1', os.environ['E5_API_KEY'], 'device-ca.pem')
print(c.request('GET', '/status'))

# 只有确实需要发送时才调用；保留 request_id，超时重试仍使用此值。
rid = c.new_request_id()
try:
    result = c.send_sms(1, '目标号码', '测试内容\n第二行', request_id=rid)
except RequestUncertain as error:
    print('请核对结果，重试仍使用：', error.request_id)

# 阻塞等待事件，不循环查询状态；连接结束自动按最后 ID 续接。
for event in c.events():
    print(event)
```

客户端只自动重连事件流，不自动重发短信或拨号；认证或证书错误会停止重连。

## 通话音频与 AI

REST 是控制面，声音使用已接入的 **WebRTC DTLS-SRTP／PCMU 8000 Hz 单声道**。
创建一个音轨和名为 `e5sip-control` 的有序数据通道，向 `POST /media/sessions` 提交
`{"slot":0,"sdp":"SDP offer"}`，把响应 SDP answer 设置回客户端。完成连接并发送音轨
（可以先送静音），收到数据通道 `{"type":"media","ready":true}` 后再操作。
AI 程序可把识别／合成音频接到这条音轨；没有有效媒体通路时不会盲目拨打或接听。

`POST /calls/dial` 的 JSON 含 `request_id`、`session_id` 和 `number`。接听使用
`POST /calls/answer`，`id` 取通话快照 `calls[].calls[].id` 中的原生来电 ID。
拨号／接听操作结果的 `result.id` 是插件通话 ID，供 `hangup`、`dtmf`、`record_start`
使用；`record_stop` 也使用同一个插件通话 ID，不使用录音文件 ID。`result.recording`
用于录音条目查询、下载和删除。会话固定槽位，只能控制自己
持有的通话，不抢走其他网页／SIP／语音信箱的已接通电话。

也可在数据通道沿用原有 `{seq, method, slot, ...}` 命令；同样检查密钥、槽位和权限。
同一意图不要同时从 REST 和数据通道重复提交。会话未连接 30 秒会释放；有效会话最长
两小时，密钥更早到期则提前关闭。关闭 `DELETE /media/sessions/{id}` 会结束其持有通话。

## 语音信箱与录音

OpenAPI 描述列出全部 26 条路径，包括单槽设置、留言和通话录音的列表／详情／修改／
删除／音频下载、提示音原件下载、恢复默认及有序上传。音频通过鉴权响应流式下载，
不创建公开可猜测的录音 URL。每次下载固定同一文件，替换提示音不会拼接新旧内容。

`c.upload_greeting(0, 'phone.wav', 'original.mp3', 'audio/mpeg')` 可原样保留原件；
电话副本必须是非空的 PCM16、单声道、8000 Hz WAV，不设固定时长上限，文件大小受 64 MiB 留言总配额及实际可用空间约束。后端不执行外部转码程序，
网页上传仍使用浏览器转换电话副本。上传出错保留旧提示音。

## 验证边界

本轮离线测试覆盖鉴权／权限／槽位、去重、SSE 续接与撤销、私有 CGI 代理、配置保留、
Python 客户端及真实回环 WebRTC 的音频、命令与权限。离线夹具不拨真实电话、不发送
运营商短信、不读写 NV。新 API 的真实电话与短信验收须由用户明确授权后进行。

传输适配依据：[uhttpd CGI 头与脚本处理源码](https://github.com/openwrt/uhttpd/blob/master/proc.c)。
