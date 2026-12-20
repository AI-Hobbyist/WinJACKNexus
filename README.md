# WinJACKNexus

[简体中文](README.md) · [日本語](README.ja.md) · [English](README.en.md) · [한국어](README.ko.md)

WinJACKNexus 是 Windows x64 上的实时音频处理与 MIDI 路由工具，可用作直播机架。在接线盘里连接 JACK 端口，把设备、调音台、Native Fx 和 VST 插件串成处理链。常用的一组设备可以放进机架，在前面板调参数，在后面板接线。

[下载发行包](https://github.com/AI-Hobbyist/WinJACKNexus/releases) · [安装与首次启动](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/Getting-Started) · [使用指南](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/User-Guide) · [常见问题](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/FAQ)

> **[1.1 更新与升级说明](Docs/CHANGELOG-1.1.md)**　1.1 新增机架视图、分线器、广播推流，以及控制面板的多声道峰值表、分析表盘和响度表组。从 [1.0.1](https://github.com/AI-Hobbyist/WinJACKNexus/releases/tag/1.0.1) 升级时，请先备份工程，检查接线转换清单后另存副本。

## 下载与运行

1. 解压 `WJN_Release.7z` 整合包，安装 `1_安装JACK.exe`，需要虚拟音频线时再安装 `2_安装VAC.exe`。已有可用的 JACK2 或虚拟音频线时可跳过相应安装步骤。
2. 解压 `3_解压WinJACKNexus.7z`，保留目录结构。按需安装 `prerequisites/` 中的 Microsoft Visual C++ x64、x86 运行库，然后运行 `WinJACKNexus.exe`。
3. 若 JACK 尚未就绪，程序会按设置尝试自动启动或打开「JACK 服务器设置」。确认驱动、设备和采样率，点「启动 JACK」。服务器就绪后程序继续启动，直接关闭设置窗口会退出程序。
4. 打开[接线盘](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/Patchbay)，添加 WASAPI 输入并选择录音设备。把一条有信号的输出接到单声道电平探针，打开电平表桥查看读数。这个例子无需接通扬声器。用「文件 → 保存工程」保存为 `.wjnproj`。

**增量覆盖包**需要匹配的完整安装。先备份工程和将被替换的文件，等音频工作结束后正常退出程序，再按相对路径覆盖。

## 功能导航

| 想做什么 | 从哪里开始 |
| --- | --- |
| 接入声卡、虚拟音频线或 MIDI 设备 | [设备节点](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/Device-Nodes)提供 WASAPI 和系统 MIDI 输入、输出 |
| 整理和复用处理链 | [机架](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/Rack-View)支持嵌套子图、参数映射、音频与 MIDI 分配和汇合、独立导入导出 |
| 混音与监听 | [数字调音台](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/Mixer)支持 AUX、Sub Mix、监听和 FX 链，也可使用 [8、16、24 通道 Classic Mixer](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/Classic-Mixer) |
| 处理声音 | [Native Fx](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/Native-Fx) 包含 Gate、31 段图示 EQ、De-Esser、Compressor、Limiter、Delay、参量 EQ 和 Reverb |
| 加载第三方插件 | 1.1 整合包的 [VST 宿主](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/VST-Host)支持 VST2 和 VST3。自行构建 VST2 支持需另备 SDK |
| 路由 MIDI 或加载音源 | [MIDI Tools](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/MIDI-Tools) 提供通道拆分、16×16 矩阵和 SF2/SFZ 加载器 |
| 查看电平和响度 | [电平表桥](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/Meterbridge)集中显示多路探针，支持历史曲线和 CSV 记录 |
| 集中控制和分析 | [Control Deck](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/Control-Deck) 可自由排列信号开关、音效按钮、增益旋钮、电平表、分析表盘和响度表组 |
| 向其他设备推流 | [广播与远程音频](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/Broadcast-System)支持多条流、本地监听、独立服务端和 WAV / Opus 收听 |
| 调整外观与语言 | [主题](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/Themes)支持自定义配色、字体和背景。界面提供简体中文、日语、英语、韩语 |

## 在机架中接线

从节点库的「子图」分类添加机架。双击机架节点打开机架视图，右键选「编辑子图」可以继续在节点图中工作。两个视图共用设备和接线，拖动面板排序不会改变信号流。

以压缩器为例，切到「后面板」，按声道连接下列路径。每个箭头表示信号方向，同编号的 `EXT-IN` 与 `SEND`、`RETURN` 与 `EXT-OUT` 在机架 I/O 内部已配对。

`主图信号源 → EXT-IN → SEND → 压缩器 → RETURN → EXT-OUT → 主图目标`

- 顶层机架两侧的空孔可右键选「连接到」，按主图设备选择空闲端口。切回「前面板」，用「全部参数」查看参数，用「添加组件」把常用控制放到面板上。
- 每个插孔接一条线。要同时送往扬声器和电平探针，用分配型分线器。要把多路信号送到同一输入，用汇合型分线器。音频汇合按单位增益相加，请留意削波。
- 打开旧工程遇到「接线已自动转换」时，先查看转换清单，再「另存为副本」保留原件。复用单个机架可另存为 `.wjnrack`，导入后重新连接外部端口。第三方插件和外部媒体需另备。

详见[机架使用指南](WJN_RACK_VIEW_GUIDE.md)，包括跨柜接线、离线设备恢复、键盘操作和旧工程迁移。

## Control Deck

在主图或子图添加 Control Deck 节点，再从快捷栏选择「控制面板 → 打开编辑器」。可以拖动、框选、分组并锁定布局，让控件置顶。启用鼠标穿透后，用 Alt + 左键操作控件。

| 控件 | 用法 |
| --- | --- |
| 信号开关与增益旋钮 | 开关默认开启，可设互斥组，另有 MIDI 版本。增益旋钮联动本节点的全部声道 |
| 音效按钮 | 立体声输出，点击或用全局快捷键从头播放。工程保存路径和快捷键，音频文件另存 |
| 峰值电平表与响度表组 | 峰值按声道独立显示，响度按整组测量。响度表组可选数字或电平表模式，并可在后台记录 CSV |
| 分析表盘 | 示波器、声谱图、频谱直方图、频谱曲线图和极坐标能量图。右键可调整对应的显示模式与布局 |

除音效按钮和 MIDI 开关外，以上音频控件均提供单声道、立体声、5.1 和 7.1 版本。测量节点只有输入。需要同时播放和测量时，请从分配型分线器接入。开启响度 CSV 记录后，默认写入程序目录下的 `lufs_log`，目录不可写时可在「全局设置」更改。

## 广播与远程音频

在主图的 `LAN & Remote Audio` 分类添加「广播推流节点」。新节点预建一条立体声流，可调整为单声道、5.1 或 7.1，也可添加更多流并分组。将信号接入对应输入，按需开启「实时监听」。保存服务器设置后点「开始推流」，再复制整条流或单个声道的收听地址。关闭窗口后推流继续。

独立 Rust 服务端 `bc-server` 无需安装 WinJACKNexus、Qt 或 JACK。发布控制需要 Token，音频经 UDP 上传。听众通过 HTTP 或 HTTPS 匿名收听 WAV 或 Opus，服务端只转发，不转码。使用 NGINX 时需单独转发 UDP，HTTPS 不会加密 UDP 音频载荷。

[服务端配置与反向代理](bc/server/README.md) · [命令行收听工具](bc/listen/README.md) · [广播操作指南](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/Broadcast-System)

## 窗口与设置

- 快捷栏只列出主图的 VST 实例。机架、主图 VST 和系统设备没有条目时，对应按钮会隐藏。子图插件可从机架或节点图打开。
- 从系统托盘打开「全局设置」。没有可用托盘时，快捷栏会提供设置入口。「Windows 进程优先级」立即作用于本程序，之后启动的 jackd、VST 宿主和扫描器会沿用该设置。已有子进程保持原值。实时优先级可能影响系统响应，Windows 拒绝修改时会恢复原值并提示失败。
- 数字调音台的「通道总览」「通道详情」各有独立任务栏缩略图。切换通道时，总览高亮和主调音台滚动位置同步更新。有关 AUX Pre / Post 的信号路径，见 [1.0.1 更新日志](Docs/CHANGELOG-1.0.1.md)。

## 构建与许可

DAW Bridge、Carla 集成和主会话音频设备管理仍在规划或开发中。各版本的交付范围请查阅对应的 [Release 说明](https://github.com/AI-Hobbyist/WinJACKNexus/releases)。

在 Actions 中手动运行 [Build full Release package](.github/workflows/release.yml)，成功后下载 `WinJACKNexus-Release-x64-VST3`。其中包含应用 ZIP、SHA-256 校验文件和 `prerequisites/` 下的 JACK2 与 VC++ 运行库安装程序。该工作流只启用 VST3。独立服务端使用 [Build standalone broadcast server](.github/workflows/broadcast-server.yml)，目标平台为 Windows x64、Linux x64 和 Linux ARM64。

[开发指南](Develop/Development-Guide.md) · [机架前面板适配](Develop/Node/Rack-Front-Panel.md) · [自定义主题](Docs/Theme-Customization.md)

WinJACKNexus 自有源码采用 [AGPL-3.0](LICENSE)。Qt、JACK、VST SDK、FluidSynth、sfizz、BASS/BASSmix 等依赖保留各自许可。BASS 使用条件见随包的 `licenses/bass.txt` 和 `licenses/bassmix.txt`。
