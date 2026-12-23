# Stereo Lab · 可编译的虚拟节点示例

Stereo Lab 是一个双输入、双输出的 Node v4 示例。它只在虚拟子图中运行，分类为 `Tools`，无需自己创建 JACK 客户端。三处界面操作同一实例。

| 入口 | 可用功能 |
| --- | --- |
| 机架正面 | 两行五列网格，纵向增益推杆、宽度旋钮、声道路由选择、右声道极性开关、干湿滑块、输入读数和输出表。电源绑定旁通。 |
| 独立编辑器 | 三个带单位的旋钮、声道路由、极性、输入输出峰值、旁通与恢复默认值。 |
| 节点侧栏 | 选择节点后可调增益或旁通。 |

## 构建与运行

在项目根目录的 PowerShell 中使用现有的 Windows x64 Release 构建树。已安装增量包时可以直接从第 2 步开始。

1. 构建 `mod_patchbay` 和 `mod_stereo_lab`。示例 DLL 和自己的四语目录一起输出到 `build/release/bin/nodes/stereo_lab/`。
2. 在节点图中新建或打开一个子图，在子图的 `Tools` 下添加 `Stereo Lab`。主图不会列出此节点。
3. 将子图音频输入 1、2 接到 In L、In R，将 Out L、Out R 接回子图的两个音频输出。选中节点查看侧栏，打开机架切到正面，从设备编辑器按钮打开独立窗口。
4. 修改增益并核对三处读数。设置“左右互换”可交换输出。把干湿混合设为 0% 或打开旁通可听到原始输入。保存工程时，节点保存六个参数，机架单独保存手动映射。

```powershell
$cmake = 'D:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
& $cmake -S . -B build -DWJN_ENABLE_VST2=ON 2>&1 | Tee-Object -FilePath build.log
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& $cmake --build build --config Release --target mod_patchbay mod_stereo_lab 2>&1 | Tee-Object -FilePath build.log
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
```

## 代码导读

| 文件 | 修改入口 |
| --- | --- |
| [StereoLab.hpp](StereoLab.hpp) | 稳定参数 ID、区间数、初值和共享的 Model。 |
| [Module.cpp](Module.cpp) | Node v4 元数据、四个单声道端口、处理回调、工程设置、窗口与侧栏导出。 |
| [Panel.cpp](Panel.cpp) | `layout()` 定义网格。参数描述、分页、归一化读写和代次校验遵循 [Rack Front Panel API v1](../Rack-Front-Panel-API.md)。 |
| [Views.cpp](Views.cpp) | `makeSidebar()`、`Editor`、公共 UI 控件、主题与语言更新。 |
| [locate/manifest.json](locate/manifest.json) | 模块自己的 `stereoLab` 语言域。四个目录文件跟随 DLL 部署。 |
| [定向测试](../RackStereoLabChecks.inc) | 通过真实节点库和虚拟图验证交互、信号、保存、异常请求和窄屏裁剪。 |

### 参数与处理顺序

设置采用 `version: 1` 的整数刻度 JSON。默认值为 `{"version":1,"gain":120,"width":100,"mix":100,"mode":0,"invert":0,"bypass":0}`。

- gain 为 0–240，对应 −12.0 到 +12.0 dB，每格 0.1 dB。width 为 0–200%，mix 为 0–100%。mode 分别为 0 立体声、1 单声道、2 左右互换。invert 和 bypass 取 0 或 1。
- 实时线程每块读取一次无锁状态。令 M = (L + R) / 2，S = (L − R) / 2。立体声模式把 S 乘以宽度，单声道设 S 为 0，互换模式反转 S。用 M ± S 重建左右声道，施加增益和右声道极性，再与原信号混合。旁通直接听干声。未接入的输入按静音处理。
- 输入输出读数为最近一个处理块两个声道的最大绝对值，显示为 dBFS。表条在 0 dBFS 封顶，数值允许正值。示例没有限制器，增益和宽度可能使输出超过 0 dBFS。
- UI 写入先量化，再发布完整参数快照。独立窗口和侧栏通过 `Model::changed` 更新。机架按帧请求可见参数，独立电平表使用 `bindRefreshTimer` 跟随应用帧率。工程保存不包含峰值、代次或窗口句柄。

### 定向验证

使用可见的 Windows 桌面，在现有 build 中构建 `wjn_rack_view_tests` 后运行以下命令。测试自动隔离设置，不连接 JACK。成功时在 build 中生成 `stereo-lab-{sidebar,rack,editor,narrow}.png`。

```powershell
$env:QT_QPA_PLATFORM = 'windows'
$env:PATH = "$PWD\build\release\bin;C:\Qt\6.10.3\msvc2022_64\bin;$env:PATH"
& '.\build\release\bin\wjn_rack_view_tests.exe' "$PWD" "$PWD\build" --stereo-lab 2>&1 | Tee-Object -FilePath build.log
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
```
