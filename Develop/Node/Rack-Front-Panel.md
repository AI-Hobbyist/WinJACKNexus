# 机架前面板适配指南

适用于可在虚拟子图中创建的节点。前面板是同一实例的另一个控制入口。处理器、插件进程、端口、参数和工程状态由原节点及其所属图持有。打开第二个机架窗口时仍使用同一个 `Rack::Session`。

## 先选接入方式

**由节点 DLL 自定义布局**时，先读 [Rack Front Panel API v1 开发文档](Rack-Front-Panel-API.md)。普通虚拟节点可以直接声明多行网格、跨格控件和只读显示。布局由宿主绘制，不必修改下面的专用面板实现。

| 节点 | 正面 | 主要入口 |
| --- | --- | --- |
| Rack I/O、普通虚拟节点 | 按真实音频端口显示电平，按 MIDI 端口显示活动灯。Rack I/O 的同一路 EXT 与内部插孔共用列 | `RackSession.cpp`、`RackFront.inc` |
| Native Fx、VST2、VST3 | 直接映射旋钮、布尔开关和选项，保留独立编辑器。右侧输入、输出各一根综合表，乐器只显示输出 | `RackParameterModel.hpp`、`RackParameters.inc` |
| 经典调音台 8、16、24 | 推子和 M/S 直接绑定已有通道。主输出无独奏，监听只有推子 | `RackMixer.inc` |
| 音频分配与汇合 | 每组一根综合表，分支开关位于表下方。独立窗口保留分声道读数 | `RackSplitters.inc`、`SplitterPanel.cpp` |
| MIDI 分配与汇合 | 每组一个活动灯，分支开关位于灯下方。独立窗口与机架绑定同一配置 | 同上 |
| MIDI Split、MIDI Matrix | Split 显示 16 路 Note On 力度，范围 0–127。Matrix 提供编辑器入口 | `RackFront.inc`、`RackControls.inc` |
| Control Deck 信号开关、联动增益 | 信号开关配音频输入输出表或 MIDI 活动灯。增益复用原范围和一个联动旋钮，逐声道显示输入输出表 | `RackControlDeck.inc` |
| Control Deck 声音播放、峰值 | 播放器显示音源、状态、选文件、播放、停止、立体声电平。峰值设备逐声道显示 dBFS、峰值保持与削波 | 同上及 `RackFront.inc` |
| 响度、示波器、声谱图、极坐标能量、柱状与曲线频谱 | 同一分析数据源的彩色 LCD。响度沿用所选指标和预设，参考值小字固定，机架独立排版 | `AudioAnalysisWidget.cpp`、`RackLoudness.inc` |

普通虚拟节点有端口即可使用通用面板。需要新增专用交互时，先确认节点在 `populateNodeLibrary` 的虚拟节点筛选中可用，核对 [Node API](Node-API.md)。独立系统设备、数字调音台、SF2 Loader 等未进入虚拟节点菜单的类型，不能仅靠注册前面板取得虚拟处理能力。

## 在宿主内接入专用面板的顺序

1. 在 [RackSession](../../src/patchbay/mod/src/RackSession.cpp) 的设备描述中复用节点的稳定客户端 ID、上下文、端口 ID、方向、种类和在线状态。标题和翻译只用于显示。嵌套子图单独占柜，外侧与内侧端口使用不同上下文。不要在父柜复制子柜接口。
2. 在 [RackControls.inc](../../src/patchbay/mod/src/RackControls.inc) 的 `deviceRows`、`placeDevice` 中分配占用行，按 [PortRow](../../src/patchbay/mod/include/mod_patchbay/RackGeometry.hpp) 统一计算端口。每横排输入和输出合计最多 16 路。Rack I/O 优先 8 入 8 出，单侧余位让给另一侧。面板只有一块时用原名，多块按 A、B、C 接续。折行只增加视图行，设备顺序和信号图不变。
3. 在 [RackFront.inc](../../src/patchbay/mod/src/RackFront.inc) 绘制静态名称和仪表，在专用的 `place…` 函数布置可操作控件。通过 `controls[{key, segment, role}]` 复用子控件，使用 `place` 同步位置和裁剪。整机操作只在首段放置。控件保留可访问名称、键盘操作和工具提示。
4. 在 `RackWindow::advanceFrame` 的对应分支更新可见读数。使用应用的 30/60/120 FPS 设置。自绘曲线用 `Qt::NoBrush`，填充另走路径。不要在绘制时提交参数或改变拓扑。
5. 通过 `Session` 在当前上下文执行命令。跨对话框操作复查工程代次与设备 ID，删除或换工程后丢弃过期操作。读值回填用 `QSignalBlocker` 或无回写的显示接口。实例失效时禁用不安全操作，保留可用的原编辑器和节点图入口。

## 参数与持久化

可选导出 `wjn_rack_request` 的内存约定见 [Node API](Node-API.md#机架可选控制接口)。请求只从非实时控制线程进入，宿主立即复制 UTF-8 JSON。Native Fx 和 VST 的参数模型都使用协议 1。

| 操作 | 接入要点 |
| --- | --- |
| `caps` | 返回 `ok`、`protocol`、`plugin`、`generation`、`revision`、`count`、`editor` 与 `instrument`。可单独声明可写旁通参数 `power`。 |
| `list` | 用 `first` 分页。提供稳定的 `id`、`name`、`unit`、`group`、`value`、`text`、`steps`、`writable`、`bypass` 等字段。枚举用 `list` 和 `choices`。 |
| `read` | 按请求中的 `ids` 返回同一代次、同一修订的读数。宿主以控制器回读显示格式化文本。 |
| `begin`、`set`、`end` | 一个连续手势配对一次开始和结束，`set` 使用参数 ID 与 0–1 归一化值。布尔旁通的开启状态和设备电源状态相反。 |

首次自动选择最多六个可写、非旁通参数。手动映射使用 `Mapping` 的独立 ID、插件身份、参数 ID 和可选标签。存在参数签名时身份包含签名。旧映射无法解析时应允许重新绑定，不能用同名参数猜测目标。详见 [参数模型](../../src/patchbay/mod/include/mod_patchbay/RackParameterModel.hpp)、[Native Fx API](../NativeFx/NativeFx-API.md) 和 [VST 协议](../Vst/Virtual-Processing.md)。

经典调音台用 `mix.read` 与 `mix.set` 操作通道索引和 `fader`、`mute`、`solo`。分线器用 `state` 和 `set`，保留各组永久 ID。添加、删除声道组交给宿主结构事务。设备展示顺序、映射、插头角度和设备静音保存在 [RackLayout](../../src/patchbay/mod/include/mod_patchbay/RackLayout.hpp)。设备名、排列位置和插孔图形均不参与信号路由。导出 `.wjnrack` 时需要一并保留这些信息。

## 仪表、电源和主题

- 单声道和整组读数使用 `Session::reading`。综合电平复用 `Common::MixerLevelSnapshot::combinedPeak`，取声道线性峰值的最大值，再转换为 dB。分配和汇合面板使用同一算法。音频汇合的实际 DSP 为逐声道单位增益相加，不能将电平统计用于混音。
- MIDI Split 读取 Note On 力度，普通 MIDI 分线器只显示事件活动。分析器通过 `ControlDeck::Service::analysis` 取得已有数据，给 `AudioAnalysisWidget` 设置 `wjn.rackDisplay`，响度另设 `wjn.inlineLoudness`。多个显示面共享原分析历史。
- 整机电源的读写入口为 [RackPower.inc](../../src/patchbay/mod/src/RackPower.inc)。优先操作节点原有开关或旁通。分线器任一分支开启即点亮，背面开关一次切换所有组。无原生旁通的设备使用信号静音，保留接线和参数。切断 MIDI 前只释放仍有音符或延音的通道，恢复后不重放旧事件。
- 组合控件使用 [公共 UI API](../../Docs/UI-API.md#公共外观与分段电平表)。默认继承容器。机架外观由 `ApplicationSettings` 选择，局部可通过 `setAppearance` 或 `setMeterDisplay` 覆盖。复用 `RackStyle` 和公共材质，新增角色同步更新描述符、两套模板、默认包及主题检查。数字扁平分支必须保留所有操作。
- 界面文本使用 `rackText` 和对应的模块语言域。在 `locate/manifest.json` 登记键，补齐中、日、英、韩。保留用户命名、插件原始参数标识和接口规范中的缩写。

## 针对改动验证

使用已有 `build` 目录的 Release 目标。涉及前面板时，选取 `wjn_rack_view_tests` 对应的单个功能参数。参数映射选 `--parameters` 或 `--vst`，调音台与控制面板选 `--panels`，分析图选 `--analysis`，MIDI 选 `--midi`，接续选 `--overflow`，公共外观选 `--finish`。实窗必须使用 Windows 平台、系统字体和可见 HWND。检查控件值、双向回读、声道与端口对应、可见裁剪、截图和显示计数。跳过生命周期、压力循环和在线 JACK 验证。
