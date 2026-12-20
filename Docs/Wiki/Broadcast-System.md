# 广播与远程音频

WinJACKNexus 负责采集和推流，独立 Rust 程序 `bc-server` 负责转发。听众通过播放器或 `bc-listen` 收听 WAV 或 Ogg Opus。服务端无需安装 WinJACKNexus、Qt、JACK 或音频设备，也不会转码或重采样。

> 广播在 1.0.1 之后加入。推流节点只支持主图的 JACK 模式。若已有可用的服务器地址、发布者 ID 和 Token，可直接从下面的步骤开始。

## 推送第一条流

1. 在[接线盘](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/Patchbay)主图的 `LAN & Remote Audio` 分类添加「广播推流节点」，打开它的独立窗口。
2. 新节点自带一条立体声流。可在「流通道管理」中改名、建立多级分类，或改为单声道、5.1、7.1。点「应用名称 / 分类 / 布局」确认。要推送其他节目，点「添加流」。最后一条流需保留。
3. 把信号源接到该流的输入，观察总体峰值表。若还要送到其他设备，在支持[分线器](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/Rack-View)的版本中用分配型分线器分出一路。
4. 填写服务器地址（例如 `https://stream.example.com/bc`）、发布者 ID 和 Token。点「保存服务器」，再点「开始推流」。状态应变为「推流中」。
5. 选中要分享的流，选择整条流 `all` 或其中一个声道，选择 Opus 或 WAV，点「复制收听地址」。收听地址不含 Token。

所有广播窗口共用服务器设置和发布会话。**保存服务器会停止当前推流**，修改后需要重新开始。Token 存入 Windows 凭据管理器，留空会保留已存凭据。工程文件不含 Token。关闭广播窗口后仍会继续处理，结束广播请点「停止推流」。

## 区分广播和本地监听

| 操作 | 广播 | 本地监听 |
| --- | --- | --- |
| 调整增益 | 改变发送电平 | 同步改变 |
| M 静音 | 静音 | 静音 |
| S 独奏 | 不变 | 只影响本节点的监听 |
| 实时监听 | 不变 | 默认关闭，打开后从同布局的监听输出送出 |

每轨的总体峰值取所有声道处理后的最大绝对样本。没有信号时显示 −∞。本地监听不经过服务端，断网时仍可使用。各流有独立的监听输出，不会自动混音或下混。

## 部署独立服务端

从 [Build standalone broadcast server](https://github.com/AI-Hobbyist/WinJACKNexus/actions/workflows/broadcast-server.yml) 成功运行的产物中选择 Windows x64、Linux x64 或 Linux ARM64 包。将 `server.example.json` 复制为 `server.json`，把发布用的 Token 写入同目录的 UTF-8 文件 `publish.token`。示例配置适用于本机 HTTP 反向代理，UDP 端口单独接收上行音频。

```json
{
  "bind": "127.0.0.1:9443",
  "udp_bind": "0.0.0.0:9444",
  "publish_token_file": "publish.token",
  "tls_cert": null,
  "tls_key": null,
  "insecure_loopback": false
}
```

在服务端目录执行对应命令。

| 平台 | 命令 |
| --- | --- |
| Windows PowerShell | `& ./bc-server.exe --config ./server.json` |
| Linux | `./bc-server --config ./server.json` |

`publish_token_file` 必填。JSON 中的文件路径相对于配置文件目录解析，命令行路径相对于启动目录。显式命令行参数优先。未知 JSON 字段、重复命令行参数或缺少值会报错。省略绑定地址时，默认使用 `0.0.0.0:9443` 和 `0.0.0.0:9444`。

### TLS 与 NGINX

- 同时设置 `tls_cert` 和 `tls_key`，服务端直接提供 HTTPS / WSS。只填一项或证书不可用会导致启动失败。
- 两项都省略或设为 `null` 时，服务端提供 HTTP / WS。使用 NGINX 终止 TLS 时，可沿用上面的本机 TCP 绑定，按[示例配置](https://github.com/AI-Hobbyist/WinJACKNexus/blob/main/bc/server/nginx.example.conf)修改域名和证书路径，保留 `/bc/` 路径、WebSocket Upgrade 和关闭响应缓冲的设置。客户端仍填公开的 HTTPS 地址。
- `--insecure-loopback` 只用于回环开发。普通反向代理后端无需开启它。

**UDP 9444 必须能独立到达服务端。** HTTP 反向代理只处理控制和收听链路。若 NGINX 与服务端分机部署，需将同一公网地址上的 UDP 端口另行转发。TLS 保护 HTTPS 和 WSS，UDP 音频使用会话鉴权和 HMAC 完整性校验，载荷未加密。

## 收听

优先使用窗口复制的地址，下面展示参数格式。

```text
https://stream.example.com/bc/listen?publisher=station&stream=流UUID&channel=all&format=opus
```

| 参数 | 取值 |
| --- | --- |
| `publisher`、`stream` | 必填，分别为发布者 ID 和流 UUID。流名和分类不进入地址 |
| `channel` | 默认 `all`。单声道可选 `M`，其他布局可选其中存在的 `L`、`R`、`C`、`LFE`、`Ls`、`Rs`、`Lrb`、`Rrb` |
| `format` | 默认 `opus`，返回 48 kHz Ogg Opus（`audio/ogg; codecs=opus`）。`wav` 返回源采样率 PCM16（`audio/wav`） |

听众匿名访问音频地址，只有发布控制需要 Bearer Token。支持对应格式的播放器或[命令行收听工具](https://github.com/AI-Hobbyist/WinJACKNexus/blob/main/bc/listen/README.md)可直接使用该地址。收听设备需支持所选布局。

## 排查连接和旧工程

- **本地有声音，远端无声**。先确认「推流中」和 M 状态，再检查流的输入以及 UDP 端口。UDP 已发送计数表示本机接受的发送量，控制 RTT 只反映控制连接往返时间。两者都不能证明听众已收到音频。
- **提示凭据被拒绝或发布者身份已被占用**。核对 Token 或发布者 ID，保存并重新开始推流。普通断网会自动重连，这两类错误需要先处理。
- **旧工程找不到广播端口**。当前 JACK 端口名包含分类和流名，例如 `节目-新闻-主输出-in-L`。从旧 UUID 端口名升级时，请重新连接受影响的端口并保存工程。收听地址仍使用流 UUID。
- **旧节点路径**。程序会将 `nodes/bc/mod_broadcast.dll` 映射到已安装的 `nodes/lan_remote_audio/` 新模块。恢复旧的空节点时会补一条默认流，已有流的工程保留原配置。

[服务端参数与构建](https://github.com/AI-Hobbyist/WinJACKNexus/blob/main/bc/server/README.md) · [JSON 示例](https://github.com/AI-Hobbyist/WinJACKNexus/blob/main/bc/server/server.example.json) · [NGINX WebSocket 代理](https://nginx.org/en/docs/http/websocket.html) · [响应缓冲](https://nginx.org/en/docs/http/ngx_http_proxy_module.html#proxy_buffering)
