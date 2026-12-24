# Agent 交接手册

## 2026-12-23 · Rack Front Panel API 与 Stereo Lab 增量交付

- **COMPLETED**。功能提交 `01008bef`、`daf3af99` 分阶段推送到 `origin/main` 并核验。交付时仅再提交此记录，提交后通过 `git ls-remote origin refs/heads/main` 确认。已跟踪工作区无其他修改，原有未跟踪工具、素材、主题和用户原包均保留。
- **PASS**。`build/WinJACKNexus-1.1-Rack-Front-Panel-StereoLab-x64-Overlay.zip` 为 Windows x64 Release 增量包，基于 1.1 的 `3367cf43`。替换 `ui.dll`、`mod_patchbay.dll` 和宿主语言清单及四语 JSON，新增 `nodes/stereo_lab/` 的示例 DLL、语言清单及四语 JSON。共 13 项，1,977,658 字节，SHA-256 `a13edfdcc70813aa565ff7570a4f970cdf448b40cbaaa46b59430dc18d3e4c1e`。另有示例源码、文档和实窗截图 `build/StereoLab-Node-Demo-Source.zip`。两份 ZIP 路径、CRC、逐文件 SHA-256 均通过。见 `build/stereo-lab-package.log` 和对应的 `.sha256`。
- **本机基线**。在运行的程序版本为 1.0.1，7 个原文件的哈希与正式 1.1 不同。只读核对确认两个 DLL 匹配快捷栏覆盖包 `45c20d57`，该提交到 1.1 的 UI 和机架源码无差异。二者导出名称和序号一致，3 份新 DLL 对本机及覆盖包的命名导入可解析，语言 JSON 内容仅增加两个菜单键。附正式版 `.manifest.json` 和本机专用 `.local.manifest.json`，证据见 `build/stereo-lab-{overlay-check,installed-compatibility}.log`。不能据此推断所有 1.0.1 安装都兼容。
- **SKIPPED**。人工安装、硬件与现场听音已跳过（用户指令），未验证本机实际覆盖启动，运行中的程序未受干预。若安装，先退出应用并备份待替换文件，再将增量包按相对路径覆盖到含 WinJACKNexus.exe 的目录，在子图 Tools 分类中添加 Stereo Lab。无剩余自动步骤。

## 2026-12-23 · Stereo Lab 节点示例

- **COMPLETED**。阶段二 `daf3af99` 交付 `Develop/Node/StereoLab/` 的 VIRT 双声道示例、机架布局、独立 Qt 编辑器、属性侧栏、四语资源、工程状态、CMake 目标，以及 `RackStereoLabChecks.inc`、机架测试入口和开发说明。没有改动现有 DSP 模块。
- **PASS**。原 build 显式重配，保持 VST2 开启。首编发现 MSVC C2397，已将端口方向赋给 uint32_t，Release 构建通过。Windows 实窗 `--stereo-lab` 135 项通过，显示 5 次，系统字体 Microsoft YaHei UI。真实 DLL 正常发现，三处控件和离线虚拟图联动，实际工程文件中的设置可恢复，手动映射、窄窗口及异常输入检查通过。已查四语目录、链接、三份 x64 DLL 依赖及 14 个示例导出。日志见 `build/stereo-lab-{configure,release,release-fixed,ui,verify}.log`，截图见 `build/stereo-lab-{sidebar,rack,editor,narrow}.png`。
- 未连接 JACK，生命周期测试 SKIPPED (Prohibited by user policy)。

## 2026-12-23 · Rack Front Panel API v1

- **COMPLETED**。阶段一 `01008bef`，基线 `63411c9e`。普通虚拟节点可通过 `caps.panelLayout` 和 `panel.layout` 声明多行网格，支持跨格、读写控件、只读显示和手动映射切换。原有专用设备、旧参数映射及工程格式沿用。涉及 `src/patchbay/mod` 的机架参数模型、前面板、布局、交互，`locate` 四语，`Develop/Node` 契约测试和开发指南、Native Fx 文档。
- **PASS**。现有 build 内 Release `wjn_rack_view_tests` 构建通过，有既有 C4273 告警。Windows 实窗 `--parameters` 1325 项通过，显示 7 次，Microsoft YaHei UI，未连接 JACK。四语键和开发文档链接通过。日志见 `build/rack-front-api-{build,ui,docs}.log`。生命周期测试 SKIPPED (Prohibited by user policy)，人工验收已跳过（用户指令）。

## 2026-12-20 · Windows x64 1.1 完整发行

- **COMPLETED**　从 `main` 的 `8f959565` 全量重编 Release，保留 VST2 和 VST3。2026-12-20 02:36:56 UTC 通过 GitHub API 发布 [WinJACKNexus 1.1](https://github.com/AI-Hobbyist/WinJACKNexus/releases/tag/1.1)，已核对为最新正式版。远端标签 `1.1` 指向 `3367cf436a0f873bb667c84d77bb64538731690f`。根目录用户原包 `WJN_Release.7z` 未修改。
- **文档范围**　同步简中、英文、日文和韩文 README 到仓库。发行包不放 README，安装步骤单独写在 `INSTALL.txt`，保留第三方许可。
- **配套软件**　使用原包的 JACK2 1.9.22、VAC 4.71 Full、VC++ x64 / x86 和 8 个已发行主题。用户已确认有公开再分发 VAC Full 的授权。提取后 VAC 曾被火绒隔离，恢复后签名有效且 SHA-256 与原包一致。未执行安装程序。JACK 安装程序未签名，SHA-256 与仓库记录一致。
- **PASS**　首轮全编报 C2665，`Develop/Node/SubGraphTests.cpp` 的测试数据仍直接传端口描述。改为同主程序一样传入描述与 `ioPower`，未改处理逻辑。重新清理两项 Win32 助手并在既有 `build` 全量重编 x64 Release `ALL_BUILD`，退出码 0。配置、首轮错误、通过日志及源码指纹见 `build/1.1-{configure,release-build-C2665,release-build}.log` 和 `build/1.1-release-build.json`。编译仍有 C4273 和第三方依赖警告。
- **PASS**　版本资源、嵌入清单、局部 clang-format、四语 README（每份 34 个链接和 19 处界面用语）、广播和机架离线测试、Control Deck 状态检查通过。Windows 实窗机架接线通过 90 项，显示 9 次，系统字体 Microsoft YaHei UI，未连接 JACK。预检覆盖 120 个 PE 文件、68 个节点导出、56 组四语目录和 10 个主题包。见 `build/1.1-{versions,docs,offline,control-deck,rack-ui,dependencies,app-preflight,themes}.log`。
- **源码交付**　`3367cf43` 已推送并核对。版本文件为 `CMakeLists.txt`、`src/app/WinJACKNexus.rc`、`src/app/WinJACKNexus.manifest` 和 `src/common/src/Library.cpp`。另改上述子图测试、四份 README、`Docs/CHANGELOG-1.1.md` 与本记录。共 11 个文件。GitHub Wiki 的首页、安装页、功能概览和 VST 宿主页已更新，远端 `master` 已核对为 `0d97df3e49c45232cecd051616ba8f1825884c22`，见 `build/1.1-wiki-final.log`。
- **打包与发布 PASS**　`build/WJN_Release.7z` 共 105,798,251 字节，SHA-256 为 `d1135df9646e43b1657f520f183c7521e3b847b52053cfcd098a333fa59d3696`。外层 3 项与内层 533 项均通过 7-Zip、路径、CRC、逐文件 SHA-256 检查，未打入项目 README。GitHub 草稿附件校验后发布，匿名下载整合包和 `WJN_Release.7z.sha256` 均与本地一致。详见 `build/1.1-package.log`、`build/1.1-release-manifest.json`、`build/1.1-github-*.log` 和 `build/1.1-public-verification.json`。
- **结束状态**　发布后的主仓库提交仅更新本交接记录，继续停留在 `main`，不移动版本标签。记录提交前已跟踪文件干净，原有未跟踪文件、主题、素材和本地工具均保留。可用 `git ls-remote origin refs/heads/main refs/tags/1.1` 与 `git status -sb` 对照本地状态。无剩余发布步骤。
- **SKIPPED**　人工安装与听音验收已跳过（用户指令），未验证现场 JACK、真实硬件或在线推流，未改运行中的程序。生命周期测试 SKIPPED (Prohibited by user policy)，包括含此类场景的子图测试程序，仅编译该目标。

## 2026-12-20 · 中文 README、GitHub Wiki 与 main 合并

- **COMPLETED**　用户要求更新根目录中文 README 和 Wiki，提交推送后将 `broadcast-system` 合入 `main` 并停留在 `main`。文档基线 `45c20d57`，合并前远端 `main` 为 `7549b84d`，其文件树与共同祖先 `5bfc5c38` 一致。主仓库只改 `README.md`、`Docs/Wiki/{Rack-View,Control-Deck,Broadcast-System}.md` 和本记录。三份外语 README、应用源码及原有未跟踪素材、主题和工具目录均保留。
- **Wiki 已推送并核对**　`WinJACKNexus.wiki.git` 的 `master` 从 `6ad9e7d` 快进至 `f42c38eeddc6a88776aea396758887507dc70d44`。新增机架页，更新首页、侧栏、操作指南和相关模块，共 16 个文件。其余 6 个文件与原版本逐字节一致。三份仓库 Wiki 源页与发布内容一致。
- **PASS**　通过 GitHub Releases 核实 `1.0.1` 和 `WJN_Release.7z`，区分发行包与后续源码功能。`build/readme-wiki-20261220.log` 记录 23 个 Markdown 文件、23 张表、126 个 Wiki 链接、50 个仓库路径与工作流、20 个侧栏内容页、38 个控制面板节点版本、机架菜单文案和广播 JSON 核对。两仓库 `git diff --check` 通过。沙箱内 Git 读取用户全局忽略文件有权限警告，远端操作使用本机 Git 环境。
- **交付核对**　本记录随文档提交至 `broadcast-system`。普通合并保留两支历史，提交号以 `git log -1 --format="%H %P" main` 的合并提交及第二父提交为准。用 `git ls-remote origin refs/heads/main refs/heads/broadcast-system` 比对，确认合并树与文档分支一致、当前分支为 `main`、无已跟踪改动。本次不发布新版本，不改安装目录。
- **SKIPPED**　仅更新文档与合并已有提交，未构建或运行应用。人工页面审校已跳过（用户指令），第三方链接只检查地址格式和域名，未验证外站可用性。生命周期测试 SKIPPED (Prohibited by user policy)。无新增功能实施或部署任务。

## 快捷栏空分类与设置入口 · COMPLETED

broadcast-system 基于 17ec2076。本条随功能同提交，推送后用远端 HEAD 核对，交付提交号见 build/WinJACKNexus-Quick-Visibility-Overlay.manifest.json。仅本次七个文件，原有未跟踪素材和工具目录保留。
TrayController.cpp、Library.cpp 隐藏空机架、主图 VST 和系统设备分类，托盘可用时快捷栏移除设置。同步 Docs/UI-API.md、机架计划、RackViewTests.cpp 和 RackVstChecks.inc。
Release PASS，既有 C4273 警告。首次截图遇自动收起，测试改为先展开。Windows 实窗 PASS 29+71 项，显示 2+7 次。日志见 build/quick-hide-build2.log、quick-hide-ui2.log、quick-hide-fallback.log，截图见 build/rack-images-recovery/quick-*.png。主图有条目使用菜单数据，未验证在线音频。生命周期 SKIPPED (Prohibited by user policy)。
MANUAL/PENDING 退出程序后覆盖 ui.dll 和 mod_patchbay.dll。未安装到生产目录。


## 2026-12-19 · 快捷栏仅显示主图 VST

- COMPLETED。broadcast-system 基于 f87b3f6，随本记录单独提交推送，提交号见 build/WinJACKNexus-Quick-VST-Overlay.manifest.json。原未跟踪资源保留。
- Library.cpp 收集快捷栏条目时排除非 main 的 VST。同步 RackVstChecks.inc 和机架计划。Release PASS，见 build/quick-vst-build.log，保留既有 C4273 警告。Windows 实窗 PASS，build/quick-vst-ui.log 共 72 项，8 次显示。仅子图加载 VST2 和 VST3 时快捷栏显示无相关条目，机架编辑器与参数检查通过。
- MANUAL/PENDING。离线环境不能加载主图 JACK 实例，主图与子图同时加载时的菜单待在线复核。生产目录未写入，退出后覆盖 mod_patchbay.dll。生命周期测试 SKIPPED (Prohibited by user policy)。

## 2026-12-19 · 按 EXT 固定孔位与外部接线

- COMPLETED。broadcast-system 基于 423a08c，随本节单独提交推送，最终提交号见 build/WinJACKNexus-Rack-External-Ports-Overlay.manifest.json。原未跟踪资源保留。
- RackWindow、RackControls、RackRear、RackWiring、RackSession 按顶层 EXT 布局，右键空孔通过「连接到」按主图设备选择空闲兼容端口。更新 RackScaleChecks、机架计划和指南。
- PASS。Release 见 build/rail-slots-build2.log，已有 C4273 警告保留。Windows 实窗 build/rail-slots-ui2.log 共 90 项，9 次显示，验证断线保位、空孔提示、设备分组、过滤及改接。实窗截图见 build/rack-images-recovery/graph-rails-empty.png 和 graph-rails-reconnected.png。生命周期测试 SKIPPED (Prohibited by user policy)。
- MANUAL/PENDING。离线主图数据验证，未运行在线 JACK 或覆盖生产目录。退出后替换 mod_patchbay.dll，实际设备接线待用户复核。

## 2026-12-19 · 顶层机架背板主图端口列

- COMPLETED。broadcast-system 基于 15d427e，本记录随本次修改单独提交推送，交付提交号见 build/WinJACKNexus-Rack-Graph-Rails-Overlay.manifest.json。已有未跟踪资源保留。
- RackControls、RackWindow 按组为主图已连接对端分配左右列，高度不足向外接续。RackDrawing、RackRear、RackLeads、RackWiring 复用插孔、线缆和断线交互。同步计划、指南、RackScaleChecks.inc 和 RackViewTests.cpp。未改变工程或音频处理。
- PASS。Release 见 build/rack-rails-build2.log，原有 C4273 警告保留。Windows 实窗 build/rack-rails-ui.log 59 项，build/rack-rails-group.log 60 项。截图 build/rack-images-recovery/graph-rails.png 和 graph-rails-short.png。生命周期测试 SKIPPED (Prohibited by user policy)。
- MANUAL/PENDING。实窗使用离线主图端口数据，未接入生产 JACK，未单独实测列头跳转和旋转。生产目录未修改。退出应用后覆盖 mod_patchbay.dll。

## 2026-12-19 · 顶层机架同名接口

- COMPLETED。broadcast-system 基于 335c1de，随本记录提交并推送，最终提交号见 build/WinJACKNexus-Rack-Boundary-Names-Overlay.manifest.json。保留已有未跟踪资源。
- Library.cpp 对 JACK 注册与重命名做短名去重，恢复时沿用已存编号，撤销删除使用原注册名。显示名和稳定 ID 不变。更新 RackMigrationChecks.inc、RackViewTests.cpp、机架计划。
- PASS。build/boundary-names-build.log 为 Release 编译，原有 C4273 警告保留。build/boundary-names-ui.log 为 Windows 实窗 --boundary-names，system.wjnproj 临时副本通过工程读取，22 个接口中 2 个需编号，读取子图接线 22 条，共 89 项检查。截图 build/rack-images-recovery/boundary-project.png。
- MANUAL/PENDING。未连接 JACK，未验证在线端口注册、插件或音频链路。实际报错与同名冲突的因果关系待在线复核。用户原工程和生产目录未写入。退出程序后覆盖 mod_patchbay.dll，打开原工程复核。生命周期测试 SKIPPED (Prohibited by user policy)。

## 2026-12-19 · 机架端口提示简化

- COMPLETED。broadcast-system 基于 1c21185，随本节单独提交推送，提交号由 build/WinJACKNexus-Rack-Port-Names-Overlay.manifest.json 记录。仅涉及 RackWiring.inc、RackScaleChecks.inc、RackVstChecks.inc、计划和指南及本记录，保留其他未跟踪文件。
- 端口、编号、远端标记和 I/O 表头提示只取端口名，空名取标签。保留线缆与操作说明。Release PASS 见 build/rack-tooltip-build.log，Windows 实窗 PASS 见 build/rack-tooltip-ui.log 80 项及 build/rack-tooltip-meter.log 65 项。远端标记未单独实测。生命周期测试 SKIPPED (Prohibited by user policy)。
- 生产目录未写入。下一步由用户退出后覆盖 mod_patchbay.dll，人工验收已跳过（用户指令）。

## 2026-12-19 · 机柜分组、参数恢复、信号负载和节点图拖线

- COMPLETED。broadcast-system 基于 32f5076，本节随本次单一交付提交，推送后以 origin/broadcast-system 和 build/WinJACKNexus-Rack-Parameter-Recovery-Overlay.manifest.json 核对提交。仅纳入本次跟踪文件，原未跟踪资源保留。
- PatchbayCanvas 拖线淡化无关节点与连线，恢复原透明度。RackWindow、Controls、Drawing、Leads、Rear、Wiring 按子图分组，I/O 与设备独立接续，支持同组跨柜排序。RackParameters、Front 修复暂时读失败后不再尝试的问题，I/O 编号与提示同步。RackFan、RackSession 共用信号窗口估算负载。同步计划、指南及 Develop/Node 定向用例。
- PASS。Release 见 build/graph-focus-capture-build.log。Windows 实窗见 build/rack-recovery-ui2.log 66 项、rack-group-io-ui.log 60 项、rack-group-supply2.log 87 项、graph-focus-ui2.log 38 项。实窗图片位于 build/rack-images-recovery。原有头文件 C4273 警告保留。生命周期测试 SKIPPED (Prohibited by user policy)。
- MANUAL/PENDING。未在用户第三方插件和实际 JACK 工程中复核。测试插件使用真实编辑器，控制读失败通过定向注入验证。生产目录未修改。交付后退出应用，覆盖 mod_patchbay.dll，再用原插件检查参数。

## 2026-12-19 · 语言增量包纠正

- COMPLETED。上一份本地 Offline-Device-Overlay 漏打包 ui.dll，生产目录仍是内嵌清单 12，外部语言目录已更新至 13。旧包停用。broadcast-system 本地及远端均为 32f5076，配套源码和编译产物已包含新版内嵌资源，错误仅在本地打包清单，无源码回滚或新推送。本次仅本地更新交接记录，原未跟踪文件保留。
- PASS。配套 Release ui.dll 读取生产目录的四语语言文件，Windows 实窗 360 项见 build/host13-languages.log。build/host13-package.log 已核对安装基线、x64、CRC 和 SHA-256。已安装旧包时只需 WinJACKNexus-Language-13-Fix.zip，未安装时改用 WinJACKNexus-Offline-Device-Overlay-v2.zip。后续语言版本或必需键变动须一并打包内嵌清单和英文目录所在的 ui.dll。
- 生产目录未写入，运行中实例未中断。退出后覆盖并启动待用户操作。生命周期测试 SKIPPED (Prohibited by user policy)。

## 2026-12-19 · 离线设备与已删除模块接线清理

- COMPLETED。分支 broadcast-system，基线 98f9073。变更涉及 PatchbayCanvas、Library、RackSession、RackWindow、RackControls、RackDrawing、RackFront、RackRear、RackLeads、四语目录及清单、RackMigrationChecks、RackViewTests、机架指南和计划。原有未跟踪项保留。
- Release 定向编译通过（build/offline-device-build2.log）。Windows 实窗 --monitor-orphan 71 项通过（build/offline-monitor-ui2.log），原工程临时副本清除 16 条失效分线器接线并逐条保留其余 54 条，临时补入 8 个监听测试输入后完成拖接、断开和重接。--offline-device 43 项通过（build/offline-device-ui2.log），验证离线虚线、重新检测失败保留、机架删除和已连接模块删除。初测遇到离线节点遮挡在线插孔及测试点击线缆菜单，调整层级、提示位置和测试落点后复测通过。在线 JACK 和实际设备恢复未验证。生命周期测试 SKIPPED (Prohibited by user policy)。
- 记录时待单提交、推送并核对远端。打包目标 build/WinJACKNexus-Offline-Device-Overlay.zip（mod_patchbay.dll 和 locate 目录 5 个文件），清单记录提交，校验见 build/offline-device-package.log。未写入生产目录和用户工程。安装后重新打开原工程，确认监听设备已在线并重接，正常保存清除残留。旧文件仅对能识别的失效内置分线器自动清除，其他离线设备手动删除。保留原有 C4273 警告。

## 2026-12-19 · 分线器端口顺序与背板编号

- COMPLETED。broadcast-system 基线 77ff5b7。修改接线盘 Library、RackSession、RackWindow、RackRear、RackWiring，RackViewTests 与 RackScaleChecks，机架计划和指南。仅修改显示顺序、编号和悬停信息。
- Release 定向编译通过（build/rack-numbered-build.log）。模拟保留立体声端口后追加 7.1 声道的快照，校验分配、汇合两种排序和 ID。Windows 实窗验证数字和插孔提示，79 项通过（build/rack-numbered-ui.log）。200% 缩放下覆盖接续面板和 49 个 MIDI 插孔，88 项通过（build/rack-numbered-scale-ui.log）。未接入现场 JACK。生命周期测试 SKIPPED (Prohibited by user policy)。
- 记录时待提交上述文件、推送并核对远端，随后生成 WinJACKNexus-Port-Order-Overlay.zip，仅替换 mod_patchbay.dll。原有未跟踪文件保留，生产目录和工程未修改。

## 2026-12-19 · MONITOR 主图重新接线

- **COMPLETED**　分支 `broadcast-system` 基线 `7217e70`。按确认备份测试工程，移除 8 路 MONITOR 的 34 条旧接线，其余 63 条及设备参数未改。原件备份后缀为 `.before-monitor-34.bak`，文件未纳入版本库。应用中已有的旧工程勿回存覆盖清理后的文件。
- **改动及交付**　接线盘 `Library.cpp` 不再把现场已断开的在线连接合回快照。定向用例位于 `RackMigrationChecks.inc` 和 `RackViewTests.cpp`，检查结果见计划末尾。仅本次修复单次提交推送，保留原有未跟踪项。交付包 `build/WinJACKNexus-Monitor-Reconnect-Overlay.zip` 仅替换 `mod_patchbay.dll`，包清单记录提交号和摘要，校验日志 `build/rack-monitor-package.log`。
- **PASS**　Release 编译与 68 项离线实窗检查。在线 JACK 与生产安装未验证，生命周期 SKIPPED（Prohibited by user policy）。保留已记录的 C4273 告警。用户退出后替换 DLL，重新打开清理后的工程手动接线。

## 2026-12-19 · 旧工程部分恢复与添加组件

- **COMPLETED**　在 `broadcast-system` 的 `0228b66` 基线上，修改接线盘 LegacyRecovery、PatchbayCanvas、迁移提示和参数操作，更新四语、两项定向检查、用户指南及计划。合为一个修复提交推送，提交号以本节所在提交为准。保留原有未跟踪文件。
- **PASS**　Release 及三个定向 Windows 实窗用例通过，见[开发计划末尾](WJN_RACK_VIEW_DEVELOPMENT_PLAN.md)。`build/WinJACKNexus-Rack-Partial-Recovery-Overlay.zip` 共七项，SHA-256 `5ed3179810cbe4f10f94f61c39fdf23035a1385cb48473cb67e472605ab5b547`，生产目录只读。
- **范围**　仅处理旧工程的身份冲突，无法解析或剩余拓扑无法安全转换仍拒绝加载。截图对应原工程未提供，实际文件和安装验收 MANUAL/PENDING。生命周期 SKIPPED（Prohibited by user policy），无在线 JACK 或 offscreen 测试。已有 C4273 警告未改。部署时备份后退出并覆盖，部分恢复后查看跳过项并另存副本。

## 2026-12-19 · 虚拟机架 Phase 2

- **COMPLETED**　P2.1–P2.7 功能、定向验证、用户与开发文档及 Windows Release 增量包已完成。用户已验收 Phase 1，原型保留在 Penpot「新建文件 3」Page 1，修订 72。分项结果、例外及日志索引见[开发计划第 12 节](WJN_RACK_VIEW_DEVELOPMENT_PLAN.md#12-phase-2-交付核对)。
- **范围**　`src/patchbay/mod` 的机架、子图导航、接线和工程迁移，`src/signal_splitter` 和 `src/common` 的音频与 MIDI 分线器及静音，`src/native_fx`、`src/vst`、`tools/vst_process`、`src/classic_mixer` 的参数及控制，`src/app`、`src/ui`、`src/control_deck`、`src/meter` 的公共控件与设置。另有构建清单、`locate/`、两套主题模板、`sfx/`、`Develop/` 下的定向用例与 API、仓库约束和交付文档。实际清单使用 `git diff --name-only 324708d..HEAD` 核对。
- **PASS**　现有 build 下的 Release 运行目标和定向测试程序编译成功，VST2 保持 ON。实窗使用 Windows 平台和系统字体。旧工程信号转换、四语、机柜与节点图、面板和参数、主题、音效、CSV、独立工程均有定向记录。最终日志为 `build/rack-release-runtime.log`、`build/rack-final-signal.log`、`build/rack-release-navigation-ui.log` 和 `build/rack-release-overlay.log`。三柜实窗在 `build/rack-images-final-appearance/`，主题实窗留在 `tests/preview/rack/`。
- **增量包**　`build/WinJACKNexus-Rack-Phase2-Release-Overlay.zip`，11,449,333 字节，SHA-256 `ddd56cdc343064446624872d2c524ac12686869874799cb09f3ac41eb0c97979`。同名 `.manifest.json` 区分 129 个替换项和 13 个新增项，附 `.zip.sha256`。ZIP 目录、CRC、逐文件摘要和内部导入符号通过。8 个个人主题只在本机副本中补充 Token，不纳入源码提交。未写入 `D:\Program Files\WinJACKNexus`，未停止应用或音频进程。
- **验证边界**　MANUAL/PENDING 为跨应用前台切换和跨物理屏幕的 DPI 迁移。接线盘在机架上方且正确聚焦子图，桌面前台仍属其他进程。第三方 VST 只使用开发插件验证协议。在线 JACK、外部连线冲突、现场 xrun 和录放为 SKIPPED（项目限制）。生命周期、压力和长稳均 SKIPPED（Prohibited by user policy）。禁止 offscreen。安装、主观听音和主题外观人工验收已跳过（用户指令），未验证生产运行效果。
- **后续约束**　多窗 CPU 占用、Node 和 Native Fx 翻译声明的 C4273 警告见[独立可优化项](Docs/Rack-Optimization-Notes.md)。两项均未授权。功能实施期间禁止无关优化，计划完成后仍须用户明确指定事项和范围才可处理。
- **Git**　分支 `broadcast-system`。交接记录写入时，远端为 `324708d`，本地 34 个开发检查点至 `4a6281d`，尚未分批推送。将本记录与全部检查点合为其上的一个提交，保持文件树一致，普通快进推送后用 `git ls-remote` 核对。最终提交号见本节所在提交及交付回复。原有未跟踪的 `.claude/`、`.omc/`、两张原型图、提示文档、`midi_tools_node_ref/` 和两项 Furina 主题素材原样保留。交付压缩包、日志和截图留在本机。
- **下一步**　无待实现的计划内功能。部署前按[操作与回退指南](WJN_RACK_VIEW_GUIDE.md)备份旧文件和原工程，正常退出后按相对路径覆盖，迁移工程另存副本。后续节点接入参照[前面板适配开发](Develop/Node/Rack-Front-Panel.md)。

## 2026-12-19 · 虚拟机架 Phase 1 静态原型

- **COMPLETED**　Penpot「新建文件 3」的 Page 1 已保存版本「WJN · Phase 1 静态原型 · EXT 成组直连」（保存时修订 72）。12 张静态画板覆盖 P1.1–P1.6。先查看 02 三柜背板、03 同级柜和 06 拖动分镜。07、12 说明密集端口的对应关系。用户自行打开 Penpot。
- **设计决定**　每个嵌套子图单独占柜，全部横向排列，机柜间通过 EXT 直接连接，父柜不增加代理条。左组 EXT-IN → SEND，右组 RETURN → EXT-OUT。短箭头表示内部通道关系，真实跳线一孔一线，允许从任一端拖出。旧工程音频分叉与汇入分别用分配型和汇合型兼容。
- **PASS**　Penpot 文件校验问题数为 0，无交互和流程。13 组端口的标签、箭头和对齐关系已核对。主接线示例中的 41 条线、82 个端点匹配，四个 EXT-OUT 插孔初稿偏移 6 像素，修正后复核无偏移。正反面各 8 个设备区对齐，两侧导轨等距连续。44 个色板值与内置主题一致，9 个本地组件位于画板 11。检查证据见 [Phase 1 记录](WJN_RACK_VIEW_PHASE1.md)。
- **范围与日志**　仅更新 `WJN_RACK_VIEW_DEVELOPMENT_PLAN.md`、`WJN_RACK_VIEW_PHASE1.md` 和本文件。无生产代码变动，未执行应用构建、实窗或 JACK 验证，未更新 build.log。生命周期测试 SKIPPED（Prohibited by user policy）。人工验收已跳过（用户指令），不计通过。UI 操作、字体、音频、性能与工程迁移仍待实现阶段验证。
- **Git**　源码核对基线为 `5bfc5c3`。设计文档提交 `dafa2118867e2dbc81fb9f6b40f509f0ae4e3881` 已推送至 `origin/broadcast-system`。已通过 `git ls-remote` 核实与当时本地 `broadcast-system` 一致，领先和落后均为 0。`git diff --check` 通过，交付文件无未提交改动。本条仅补记推送结果。保留工作区原有的工具目录、需求原稿、midi_tools_node_ref/ 和 Furina 主题文件。
- **MANUAL/PENDING**　原型审阅未标为批准。用户仅授权当前静态设计。若补充设计意见，继续修改对应画板和记录。通过审阅且用户启动 Phase 2 后，才按[计划书](WJN_RACK_VIEW_DEVELOPMENT_PLAN.md)第 8 节 P2.1 开始。未发现未处理的静态检查错误。

## 历史任务 · 广播发送队列积压（2026-11-07）

- 用户截图源丢2048/过期288并报超队列预算停止，收听stream_unavailable。发现Worker每次唤醒仅读每流10ms，延迟调度下消费速率不足。生产Worker的离线真实网络RED（48kHz/256帧、20ms唤醒）丢43520/过期43200；未测量现场实际定时器间隔，不宣称现场必定20ms。
- 最小修复src/bc/Service.cpp：每流每次唤醒最多10批，每批10ms，读空提前停；不变更100ms队列/时效、generation/连续性策略，不改JACK回调。新Develop/Broadcast/PumpProbe.cpp直接包含生产Worker实现，测试中设20ms，生产不加测试接口；CMake仅新增该探针目标，PumpTests.py经真实Rust/UDP/HTTP回归。
- 必要Release构建通过build/bc-pump-final-build.log；PumpTests+ServiceTests共5项通过23.605秒，build/bc-pump-final-tests.log。延迟唤醒零丢/零过期且HTTP取到WAV；四布局完整及所有分声道WAV/Opus、两个owner、停止重启/移除和断网本地监听继续均通过。测试直接运行Python，不冒称CTest枚举。
- 初始测试构建缺numbers头、Python缺模块路径均已修正。最终diff已检查/格式化，无offscreen或Computer Use，未启动/停止用户应用或JACK进程。真实现场JACK/域名WS-UDP/听音和人工安装验收SKIPPED（用户指令），未向远端发布测试音频。
- 用户明确要求不要反复询问；优先从日志/源码/离线测试自主排查。原回复“4800/256”作为参考，回归采用48k/256，不再追问。继续保留无关未跟踪文件及旧包。文档Docs/Broadcast/推流队列积压修复.md。
- 修复检查点e83cc0f9c52dc26873dcaa23762e50bc12535104已提交推送，远端核对一致。交付build/Broadcast-Queue-Fix-20261107.zip：1600588字节，3个payload加manifest，只含broadcast_runtime.dll、说明、许可证；SHA-256 f91d305d9a782aea45d40a598edc9f615d6e1da2c943a59df896e6b560525949，附.zip.sha256。x64 PE、清单、CRC、逐文件/归档哈希通过，build/bc-pump-package.log。已包含Token行尾修复，无需替换服务端或其他运行DLL。
- 本任务实施、自动验证和增量交付完成，无剩余实施阶段。此收尾提交仅记录交付，运行源码保持e83cc0f；用户正常退出后自行覆盖DLL并重新开始推流。现场验收按用户指令跳过，不记PASS、不作为受阻条件。
- 最近可靠额度10080分钟池已用33%、剩余67%，重置1794405624，未触发交接阈值。

## 历史任务：广播Token行尾修复

- 用户从 build/Remote-Audio-Config-20261107.zip 的publish.token复制后保存失败。仅检查字节元数据：64正文+CRLF=66字节，无BOM/NUL，未输出Token。服务端trim文件而旧客户端拒绝行尾；隔离RED复现同一错误。
- 已在 src/bc/Connection.cpp 的 Credentials::write 规范化首尾ASCII空白，保留正文长度/中间CRLF/NUL校验，空白正文仍拒绝，失败不覆盖旧凭据。Develop/Broadcast/ConnectionTests.cpp新增6个回归检查。没有改变服务端协议或凭据存储位置。
- 必要Release构建通过 build/bc-token-crlf-final-build.log；凭据与真实Windows广播GUI测试2/2通过（3.40秒），build/bc-token-crlf-final-tests.log。测试仅临时设置和唯一虚构凭据，无用户凭据访问/写入。无offscreen/Computer Use，未覆盖安装目录或启动/停止用户应用。
- 匿名HTTPS检查已确认该域名DNS/TLS及/bc/publish(401 unauthorized)、/bc/listen(400 invalid_publisher)反代可达。带真实Token的检查首次被自动审批拒绝且未执行，已告知用户。用户随后明确“授权验证”，重新请求指定域名/bc/publish返回400 websocket_required，按服务端先认证后校验升级的路径证明该Token通过认证。没有显示Token、建立WS会话或发布流；实际WS/UDP音频仍未验证。
- 修复源码98993c0c7e331837689c2e5c62e76dc353e490f9已提交推送，远端核对一致。文档 Docs/Broadcast/Token行尾修复.md；当前收尾记录远端认证结果和最终两包哈希，运行源码未再变动。保持broadcast-system及同名上游，保留所有旧包及无关未跟踪文件。
- 最终交付 build/Broadcast-Token-Fix-20261107.zip，1600411字节，3个payload加manifest；SHA-256 1c8d93b3b4ce3bc3ffe1dcddeb57957aabf00190739ac06411aefe0f565dff8b。仅broadcast_runtime.dll、说明、许可证；x64 PE/CRC/精确清单/哈希通过，源码检查点98993c0。配置副本 build/Remote-Audio-Config-20261107-No-CRLF.zip，1382字节，SHA-256 25b29dd7e505ff691fff7f63508df2a3b59fdabd7ed12c60f22bb7e9dcf53bd5；仅删除publish.token尾部CRLF，正文及其他三个文件字节不变。原配置包保持不变，含Token的副本只在忽略的build目录，未入Git。两包均附.zip.sha256，日志build/bc-token-crlf-package.log。
- 本任务实施、回归、授权远端认证检查和增量交付均完成，没有剩余实施。未自动安装或启动用户应用；真实WS/UDP/听音与人工现场安装验收SKIPPED（用户指令），不记PASS。最近可靠额度10080分钟池已用32%，剩余68%，重置1794405624，无额度交接。

## 历史任务：极坐标轮廓模式

- 实施及自动验证完成。新增右键显示模式“声道射线”（保留默认）/“填充能量轮廓”，支持1/2/6/8声道；复用 common/MixerPolarCurve 功率域插值、时间平滑和公共 drawPolarCurve，无新增算法或音频回调工作。5.1/7.1 中 LFE 独立颜色的中心强度圈按自身 RMS 缩放，不参与空间方位插值。
- 只修改公共 ui 的 AudioAnalysisWidget.cpp 和 ControlDeckLayout.cpp；沿用现有 AnalysisCapture.overlay 和 JSON analysisOverlay，无公共结构/模块 ABI 改动。新增3个全局 Token analysis-polar-stroke/fill/lfe-stroke，16个极坐标四语言 catalog。文档规范、组件指南、UI API、Wiki源及极坐标轮廓替换说明已同步。
- 必要 Release 构建及24分析/响度布局最终实窗回归全部通过，21次窗口/菜单显示；覆盖菜单默认与切换、保存恢复、旧JSON缺省、填充透明度、LFE token改色和LFE独立静音圈消失（其他声道仍有信号）、既有分析/响度功能。日志 build/control-deck-polar-contour-final-{build,tests}.log；四种轮廓截图在 build 下，7.1已检查。16个运行catalog与源码字节一致。
- 初次实窗检查发现填充 Token 使用了主题系统不支持的8位HEX，已改成受支持的 rgba(67,199,168,0.18)，增加 alpha 检查，重新构建和完整回归通过。没有改动主题解析器或现有主题行为。
- 源码检查点 be0cdbe64601aea418fb5d668b5083bf06b365a0 已提交推送并核对远端一致。实际 Wiki master 6ad9e7d1b68dda4eeac4f6093474ed0f464b6a4b 已发布并核对；保留原文追加新模式、LFE 和主题说明，页面 https://github.com/AI-Hobbyist/WinJACKNexus/wiki/Control-Deck 。
- 已交付 build/Control-Deck-Polar-Contour-20261107.zip，1232453字节，20个payload加manifest；ui.dll、control_deck.dll、16个catalog及说明/许可证。SHA-256 8e0d7bf5a18bdc8a08957b97945f464b4759ef64f90f6edaa645c1cebd9c45ef，附.zip.sha256；x64 PE、catalog源码一致性、精确清单、CRC、逐文件及归档SHA-256通过。日志 build/control-deck-polar-contour-{package,wiki}.log。包内源码检查点为be0cdbe；未修改旧归档。
- 本任务实施、自动验证、Wiki发布和增量交付全部完成，无剩余实施阶段。当前收尾提交只记录交付结果；用户可自行正常退出后按包内说明覆盖。人工现场验收按指令跳过，不作为受阻条件。
- 未覆盖安装目录、未启动/停止用户应用或音频进程，无 Computer Use/offscreen。正常Windows Qt实窗、系统字体；人工安装、JACK/硬件/听音验收 SKIPPED（用户指令）。broadcast-system 跟踪 origin/broadcast-system，禁止codex/前缀；保留旧归档及无关未跟踪文件。
- 最近可靠额度10080分钟池已用30%、剩余70%，重置1794405624；未触发交接阈值。

## 历史任务：分类展开卡死修复

- 实施及自动验证完成：公共 DragTreeWidget 在折叠/展开信号中同步发送辅助功能 ModelReset，修正 Qt 6.10.3 过期行缓存；动画、UIA 和音频行为保持。修改 src/ui/src/Controls.cpp、src/control_deck/CategoryTests.cpp；公共行为已写入 Docs/UI-API.md。
- 现场 GUI 线程两次采样位于 Windows UI Automation/COM；仅短暂暂停 GUI 线程，音频线程未暂停，未终止进程。安装41 DLL 与上一交付包相符。测试 RED 证明折叠后 Analysis 第13行反向索引为0，退出码4。具体记录 Docs/ControlDeck/分类展开修复.md。
- 最终必要 Release 构建通过；公共树及离线真实 Patchbay 宿主实窗回归均通过，覆盖三级分类、辅助功能缓存、0/16/100ms 快速切换、GUI 心跳和38模块迁移；广播 GUI 回归通过。日志 build/control-deck-tree-cache-{final-build,shared-tests,host-tests,broadcast-tests}.log。旧主题诊断回归也通过；最终测试不读取安装主题或用户设置。
- 正常 Windows Qt 平台、系统字体，实窗截图已检查；无 offscreen/Computer Use。现场安装后人工复测、JACK/硬件/听音验收 SKIPPED（用户指令），不作为受阻条件。没有覆盖安装目录或启动/停止用户应用。
- 修复检查点 a74b76294b1239d3ca0a7070d8c78046e37abaa4 已提交推送，ls-remote 核对一致。broadcast-system 跟踪 origin/broadcast-system；本次收尾提交仅记录交付结果，不改变运行源码。
- 已交付 build/Control-Deck-Tree-Fix-20261107.zip，1060982 字节，3个文件加 manifest，仅 ui.dll/修复说明/许可证；SHA-256 6ab861a39938f7929acd91b0d3dd333d3ce5714a5cf9dd82eea69a3ed1cc58da，附 .zip.sha256。x64 PE、精确清单、CRC、逐文件/归档哈希通过，日志 build/control-deck-tree-cache-package.log。包内源码检查点为 a74b762，旧功能归档未改动。
- 本任务实施、自动验证和增量交付全部完成，没有剩余实施阶段；用户可自行退出应用后替换 ui.dll。现场安装后复测按人工项跳过，不记 PASS。保留无关未跟踪 .omc/、midi_tools_node_ref/、themes/Furina/、themes/org.eryth.furina.wjnskin；诊断脚本与线程日志仅在被忽略的 build/ 下。
- 最近可靠额度：10080分钟池已用29%，剩余71%，重置1794405624；未触发额度交接。当前文档按 writing-for-agents 技能整理。

## 当前检查点

分支broadcast-system，跟踪origin/broadcast-system，禁止codex/前缀。S0 72aec55、S1 05da24f、S2 723273d、S3 85808b05a6f73fafdffe98cc9d8add4dd96f69c4均已提交推送，S3远端一致。S4已提交推送4a2008f62c24e459d0293ea0ea717ff4d867653b，远端核对一致。S5限定联调、自动验证及三个交付包已完成，提交a3fe7cebc4ab5fbdbe8f3a29e3a009cf0227333a已推送origin/broadcast-system，ls-remote与本地一致。本文后续收尾提交仅记录该已核实结果。

## 后续任务：配置文件、可选TLS、README/Wiki及重新打包（2026-11-07）

- 用户先要求本地TLS证书，后明确为NGINX反代将TLS改为可选；本次不生成生产证书。服务端未配置证书/key即HTTP/WS，同时配置则HTTPS/WSS，仅一项报错；既有insecure-loopback仍限制双回环绑定。UDP上行仍为会话/HMAC保护、未加密，不经过HTTP反代。
- 新增bc/server/src/config.rs与--config JSON，全部六项配置均支持；CLI覆盖JSON且不受顺序影响，JSON文件路径相对于配置文件目录，CLI路径相对于cwd；未知字段/重复参数/缺值拒绝。无新Cargo依赖。新增server.example.json及nginx.example.conf，服务端Action产物附两示例。
- 验证：原生Release及Action同target Windows x64构建通过，3项Rust单元测试通过；ConfigTests/RelayTests/SessionTests共23项真实进程/socket回归通过6.999秒，含无TLS HTTP/WS、配置TLS HTTPS/WSS、相对路径与CLI覆盖。实际节点DLL12项回归通过，主程序增量所需mod_broadcast Release构建通过。日志build/bc-config-{build,rust-tests,process-tests,network-regression,actionlint,action-windows-build,action-windows-tests,client-release-build,client-module-tests}.log。MSBuild因测试TEMP指向build出现MSB8029提示，构建成功，不改变应用或音频进程。
- 已更新四语言主README、服务端README、Protocol-v1和运行说明。服务端定位为独立远程音频公共后端，目前实现广播，其他远程音频能力仅为后续规划，未扩展实现或重命名程序。Wiki新增Broadcast-System页及Home/Features/User-Guide/_Sidebar导航；本地正文Docs/Wiki/Broadcast-System.md，待发布。
- Wiki使用Git独立仓库https://github.com/AI-Hobbyist/WinJACKNexus.wiki.git，原master/HEAD为29e43df3aa52a7dea0b6e8937ac2835b7dff79c3。仅在现有build下建立bare元数据build/broadcast-wiki.git，不创建代码工作区；五页草稿build/bc-wiki-pages，保留既有页面和行尾。用户已明确授权更新Wiki，可正常快进push，禁止force覆盖。
- 当前源代码与测试已完成；后续仅需按用户要求生成主程序增量包、服务端程序/通用配置部署包，使用package_broadcast.py --component client|server --label 20261107-Config避免覆盖旧S5哈希包。本地复制部署所需发布Token只能生成到build下私有部署目录，绝不入Git/公共Action。Linux二进制由对应Action取得，本机不冒称已构建Linux。实际NGINX/人工安装按指令跳过，不阻塞。

## 后续任务：独立服务端 GitHub Action（2026-11-07）

- 新增.github/workflows/broadcast-server.yml，手动workflow_dispatch，独立于桌面release.yml。原生runner矩阵Windows x64/MSVC、Linux x64/GNU、Linux ARM64/aarch64/GNU；ARM64已由用户明确确认，不含ARMv7。仅构建/测试bc-server，不安装Qt/JACK/收听端依赖。产物Windows ZIP、Linux tar.gz，附README/LICENSE/Cargo.lock/build-info.json及SHA-256，失败也上传日志。
- actionlint与git diff --check通过；按同一目标/锁文件本地Windows Release构建成功，Cargo test执行成功但当前Rust crate为0项测试，不冒称运行了功能单元测试。复用workflow原文打包步骤实测ZIP，五文件清单、CRC、target元数据、SHA-256通过。日志build/bc-server-action-{lint,windows-build,windows-tests,windows-package,package-verification}.log。
- Linux x64/ARM64和GitHub托管执行尚未实际运行；不将静态验证视为跨平台构建PASS。新Action为手动触发，按GitHub规则需先进入默认分支后才能在Actions UI中Run workflow。本次不合并默认分支、不触发云构建。bc/server/README.md已记录平台、产物与操作说明。没有未完成实现；提交推送状态以本记录所属提交及远端核对为准。

## 已实现和验证

- Rust relay bc/server独立于Qt/JACK，WSS Bearer控制+认证分片UDP上行，匿名HTTP GET参数返回WAV PCM16及Ogg Opus，服务器不转码。bc/listen实际CLI解码、CPAL设备播放、全/分声道、重连及检查导出。Protocol-v1固定。
- JACK-only节点nodes/bc/mod_broadcast.dll，1/2/6/8输入及同布局监听输出，多流、多级分类、稳定UUID端口、克隆身份保护、工程恢复事务。Listen/S不持久化且恢复关闭，M广播+监听，S仅本实例监听；每轨max绝对样本总体峰值。
- AudioStream预分配100ms SPSC队列、5ms增益平滑、generation隔离；节点callback只做音频/有界队列，无编码/网络/等待锁。源率改变由原子通知和控制线程重建。broadcast_runtime.dll进程全局Service/QThread拥有所有网络、Encoder/重采样和UDP组件；停止/断网保留本地监听，最后owner释放join自身worker。连续性/100ms预算失败明确停止发布要求重启，不无界追赶。
- 官方libopus1.6.1/libsamplerate0.2.2固定源码SHA256，静态构建在现有build/release/_deps，SRC_SINC_MEDIUM_QUALITY。S5需附两库COPYING。137帧输入/四布局/多采样率/抗混叠真实编码通过，96k源30kHz下采样稳态峰值0.00000522。
- S3最终Release build/bc-s3-final-build.log，加断网probe最后增量bc-s3-service-fault-build.log。C++5/5（71断言）及Python39/39（50.807秒）通过，bc-s3-final-cpp-tests.log、bc-s3-final-network-tests.log。真实共享线程四布局完整和所有分声道双格式、两个owner同会话、停止重启/移除/断网本地输出继续。实际DLL工厂状态与Common/worker音频分别验证，不冒称真实JACK或实际Node DLL音频回调端到端。
- S4 Window.hpp/cpp独立窗口，左侧共享DragTreeWidget+父分类/名字/布局事务编辑，右侧每轨GroupPanel/单列FxLevelMeterWidget/ConsoleKnob/M/S/Listen。顶端全局服务器/发布者/Token保存及Start/Stop；保存停止全局发布，空Token保留旧凭据。匿名完整或分声道URL复制。关闭隐藏不销毁节点。共享global Theme Token，无业务QSS/硬编码颜色；四语言Node i18n v2域broadcast、locate目录；刷新遵循全局FPS。
- S4 RED真实DLL未声明GUI：bc-s4-red.log。最终Release bc-s4-final-build.log；C++6/6通过2.29秒，含实际Windows GUI95检查；Service网络4/4通过21.360秒。日志bc-s4-final-cpp-tests.log、bc-s4-final-service-tests.log。GUI3次顶层显示；windows、真实HWND可见/exposed、系统Microsoft YaHei UI、96DPI/1.00、CJK glyph无缺失；截图build/bc-s4-window.png。完整GUI输出build/release/Testing/Temporary/LastTest.log。测试通过临时INI隔离全局设置，未写用户现有凭据；所有自建窗口/进程已关闭，无在途构建句柄。

## S5最终状态与收尾

- 实际Node DLL回调由显式离线JACK fixture驱动（复用现有SubGraphJackFixture.cpp，不改生产API、不增加VIRT），4流/34端口。四布局完整/所有分声道经真实UDP/Rust/HTTP/CLI双格式核验，WAV证明一次-6.0206dB增益，默认全部监听输出全零，销毁后端口和客户端清零。不是实际JACK服务/硬件验证。
- 最终Release build/bc-s5-final-build.log，加移除TLS诊断后的bc-s5-tls-final-build.log。C++6/6通过2.54秒（GUI仍95检查/3次显示）；Python41/41通过69.141秒。bc-s5-final-cpp-tests.log、bc-s5-final-network-tests.log，无在途句柄。
- S5隔离部署TLS实际使用包内Schannel，Qt插件目录及PATH不借用SDK；拒绝未信任证书、仅进程信任临时CA后成功。既有环境实际OpenSSL；临时测试CA改用setCaCertificates的封闭信任集，证书校验保持，没有系统CA安装或生产策略变化。额外证书插件实验撤销，临时诊断已移除。RelayTests只扩展TLS夹具函数，已撤回其余无关Black格式差异。
- 前50ms Opus峰值不适合作精确幅值证据；250ms样本后100ms稳态以同一误差限通过，未修改生产编码/增益。WAV精确样本与独立声道频率继续验证。
- 交付文件：build/Broadcast-Client-Overlay-20261107.zip（2693206字节）、Broadcast-Server-20261107.zip（1799157）、Broadcast-Listener-20261107.zip（1727845），均有.zip.sha256。精确清单/x64 PE/JSON/CRC/逐文件及ZIP SHA-256通过，build/bc-s5-package.log。哈希详见Docs/Broadcast/S5交付记录.md，运行说明Docs/Broadcast/运行与替换说明.md。客户端是兼容安装增量包，不是完整包；Rust两包独立，不依赖Qt/JACK。未终止应用或覆盖运行目录。
- 没有剩余产品实施或自动验证任务，不新增阶段。最终交付复核build/bc-s5-delivery-verification.log再次确认三包清单/CRC/哈希一致；运行源码自S4检查点未变，包内manifest记录该源码检查点。没有部署到用户运行目录，无需等待人工验收。

## 未验证与用户决定

不用Computer Use，也不得用其他外部UI自动化绕过。浏览器原生控件/点击播放及人工视觉、听音、安装验收：已跳过（用户指令），不记PASS、不阻塞。Qt程序化测试允许Windows可见实窗、系统字体，每批<=100次显示，严禁offscreen。真实JACK连线、现场音频不中断及物理环绕输出未验证。当前UI仅显示客户端UDP发送计数/源丢帧及控制RTT，不虚构服务端收包率/音频延迟；冻结协议无服务端stats。

## 必须遵守

- 精确任务范围与阶段顺序，达标即结束阶段；人工项不阻塞。全局配置只存地址/发布者/凭据引用，Token仅Credential Manager，工程JSON无Token，开机不自动推流。服务端不依赖WinJACKNexus，音频上行UDP、收听HTTP+参数且audio/*，无接收端GUI、无混音/下混。
- CodeGraph先定位源码；索引遗漏的配置/文档可读文件。minecraft-dev-mcp只限未来实际Minecraft对接，本项目不用。不启动子agent，只有额度<=2%交接阈值才按指令委派gpt-6-luna写手册。
- 仅现有build/release、Release、必要目标；不新建构建树、不ALL_BUILD、不停止现有WinJACKNexus/音频进程。每次构建/测试/打包前台PowerShell 2>&1 | Tee-Object -FilePath build.log，立即检查LASTEXITCODE，失败读log，不能并发覆盖日志。正常权限前台MSBuild使用MSBUILDDISABLENODEREUSE=1，受限MSBuild曾停滞。
- VS18 CMake：D:/Program Files/Microsoft Visual Studio/18/Community/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe。Python D:/ProgramData/miniconda3/python.exe，Black --workers 1（默认并行曾挂起）；Qt C:/Qt/6.10.3/msvc2022_64，PATH及QT_PLUGIN_PATH按需设；网络测试TEMP/TMP设现有build，localhost需沙箱外执行。使用系统WindowsPowerShell、login:false。Rust target build/bc-target，FFmpeg D:/Program Files/ffmpeg/bin。
- 保留未跟踪用户文件.omc/、midi_tools_node_ref/、themes/Furina/、themes/org.eryth.furina.wjnskin，不暂存。Docs被忽略，精确git add -f。相关文档Docs/广播推流系统实施计划书.md、Docs/Broadcast/{Protocol-v1,Progress}.md、Develop/Node/Node-API.md、Docs/UI-API.md。新增/修改代码格式化及git diff --check。

## 额度

最近可靠接口10080分钟窗口已用21%、剩余79%，重置1794405624；未达到阈值，不猜订阅类型。S5推送后已查询。不因额度充足省略完成时手册。

## 2026-11-07 LAN & Remote Audio follow-up checkpoint

- Current branch: broadcast-system, upstream origin/broadcast-system. Config/optional TLS checkpoint d27722f is pushed. New runtime folder is nodes/lan_remote_audio, category is exactly LAN & Remote Audio. Source src/bc, mod_broadcast.dll, stable IDs and /bc endpoints are unchanged.
- Host maps legacy nodes/bc/mod_broadcast.dll project paths when the new DLL exists, suppresses old discovery duplicates, and escapes literal ampersands in category menus. Overlay must include mod_patchbay.dll.
- Release build passed for mod_broadcast, mod_patchbay, module/gui tests and node probe. Module test: 13 checks, including relocated DLL/category. Real Windows Qt GUI: 95 checks, 3 top-level shows; ctest 2/2 passed in 2.52 s. Logs build/bc-lan-remote-{build,host-build,tests}.log. Legacy saved-project migration was statically inspected, not exercised in a running project. Manual install/listening/NGINX/hardware acceptance SKIPPED per user instruction.
- Main README in four languages, Node API, runtime instructions and Wiki source updated. Actual Wiki master 31054495d649439cfd6e8f396d1340ccfc79f04f pushed and remote verified. No Computer Use.
- Next minimal work: generate and verify final labeled incremental client/server/config ZIPs, update this handoff with results, commit/push delivery record. Do not overwrite old S5 ZIPs. Private generated token stays only under ignored build; never add it to Git or public Actions.

## Final delivery checkpoint (2026-11-07)

- All requested implementation and autonomous validation completed. Source commit 4f181ef2fe4e368251d034aab0bf25a602103007 pushed to origin/broadcast-system and remote hash verified. This final record is committed/pushed separately; package source checkpoint remains 4f181ef.
- Client incremental overlay: build/Broadcast-Client-Overlay-20261107-Config.zip, 3,047,643 bytes, SHA-256 3a04eec91abeea0323e3636d85cc64389d23ae0c8868ab9ce125188562e54a27. 18 payload files plus manifest; includes mod_patchbay.dll and nodes/lan_remote_audio/mod_broadcast.dll/catalogs. Exact file set, x64 PE, JSON, CRC and per-file SHA-256 verified. No full application rebuild/package claim.
- Windows standalone server: build/Broadcast-Server-20261107-Config.zip, 1,813,517 bytes, SHA-256 f88aef63aa98fb8edf2fc2ee2f57b584f92f63c4f5b109dc3f2dfcc115ca906d. Seven payload files plus manifest, verified. Paired private deployment config: build/Remote-Audio-Config-20261107.zip; random publish.token generated only under ignored build and never logged/committed. Keep this configuration archive private. Copy its files beside the platform-specific server binary; Linux binaries come from the corresponding Action. No production TLS certificate generated following user's optional-TLS/NGINX revision.
- Extracted Windows program plus actual private config smoke passed: relative token lookup from another cwd, CLI ephemeral port overrides, HTTP route and authenticated WS. Test process cleaned up. Log build/bc-config-deployment-smoke.log. ZIP verification logs build/bc-config-final-{client,server}-package.log and bc-config-private-package.log.
- Current Action Windows packaging replay passed with all seven files (including JSON/NGINX examples), target metadata, CRC and SHA-256: build/bc-config-action-package-verification.log. Actual Linux x64/ARM64 and GitHub-hosted runs NOT executed. NGINX not installed locally; actual deployment/manual install/browser playback/listening/hardware acceptance SKIPPED (user instruction), never PASS. No actual user project migration run; path alias and discovery suppression inspected statically.
- Actual Wiki master is 31054495d649439cfd6e8f396d1340ccfc79f04f, push verified. Main README and Node API updated. Prior config tests 23/23, Rust 3/3, and this checkpoint module/real-window GUI 2/2 remain passing. No remaining implementation or active processes from this task. Preserve unrelated untracked .omc/, midi_tools_node_ref/, themes/Furina/, themes/org.eryth.furina.wjnskin. No quota handoff: reliable usage was 22% used in 10080-minute pool.

## Default broadcast stream bug fix (2026-11-07)

- User reported dropping a broadcast node showed nothing in D:/Program Files/WinJACKNexus. Installed mod_patchbay.dll, mod_broadcast.dll and broadcast_runtime.dll hashes matched the Config overlay. Real log: C:/Users/eryth/AppData/Local/WinJACKNexus/logs/WinJACKNexus-20261107-084150-241-8116.log. Separate exit-time access violation dump 084352-037-8116.dmp identifies Qt6Core+0xf1dd6; not attributed to this issue or fixed here, retain as follow-up.
- Deterministic RED through actual LoadedModuleNode::create with offline JACK fixture: initialized default node had zero streams/ports, so port-based Snapshot::capture omitted its client; build/bc-empty-host-red.log. Initial host empty-node synthesis experiment was withdrawn completely after user specified a default reserved stream. No production host changes remain.
- Final behavior: new BroadcastNode has one stereo Stream 1, 2 source inputs + 2 monitor outputs, Listen/Solo off. At least one stream must remain: disabled Delete action plus handler and Node::apply guard. Valid legacy empty saved state normalizes to a default stereo stream; nonempty state/IDs preserved. Default UUID participates in existing live identity registry.
- Release targets passed. ctest broadcast_host/module/gui: 3/3 in 4.05 seconds; actual DLL + production host loader and snapshot, real Windows canvas/standalone GUI, existing GUI checks expanded for default, legacy recovery and final-stream deletion guard. System fonts/windows backend; no actual JACK server, no Computer Use. Logs build/bc-default-stream-{build,final-build,tests}.log. Initial missing C++ headers/namespacing in experiment failed compilation and were corrected before final pass. Manual actual hardware/listening acceptance SKIPPED per user instruction.
- Source, Node API and runtime instructions ready. Next atomic delivery: commit/push, generate a mod_broadcast-only fix ZIP with SHA-256; if application is not running, back up and replace installed nodes/lan_remote_audio/mod_broadcast.dll. Do not stop user application/audio or launch it. Preserve prior archives and unrelated untracked files.

## Default stream delivery completed (2026-11-07)

- Source commit 30189d9326f7be8cef95979ce5abbcdf34712922 is pushed and verified on origin/broadcast-system. No production mod_patchbay source change remains; experimental host synthesis was fully restored to HEAD.
- Fix package build/Broadcast-Default-Stream-Fix-20261107.zip: 86,450 bytes, SHA-256 d6ba416ebd9273100c6f9c1d2b62e50168ef3e0e2048020c2ee3cd301a0d406e. Only changed nodes/lan_remote_audio/mod_broadcast.dll plus runtime instructions and manifest; exact contents, x64 PE, CRC and hashes verified. Original Config ZIP preserved. Log build/bc-default-stream-package.log.
- Installed the verified DLL directly to D:/Program Files/WinJACKNexus/nodes/lan_remote_audio/mod_broadcast.dll after confirming WinJACKNexus was not running. Backup build/bc-default-stream-installed-backup/mod_broadcast.dll preserved. Installed/source SHA-256 matched. Log build/bc-default-stream-install.log. Did not launch or stop application/audio processes. Real installed application interaction remains manual and SKIPPED per user instruction; automated real-window host/module/GUI validation passed as recorded above.
- No remaining implementation or autonomous delivery work. User can launch the installed application normally; a new node now has one stereo stream and the last stream cannot be deleted. Separate exit-time Qt6Core dump remains follow-up, not claimed fixed. This closing record is committed/pushed separately from source checkpoint.

## Compact broadcast strips and descriptive JACK names (2026-11-07)

- User requested ports named category-subcategory-stream, no black control backgrounds, shared button M/S/monitor, thinner meters/strips, centered/elided names/categories, and silence as negative infinity. Implemented in src/common/src/BroadcastState.cpp and src/bc/{Node,Window}.cpp. Ports use category-path-stream-in/out-speaker; duplicate/overlong prefixes get a UUID suffix within JACK limits. UUID/direction/role keys retain existing port objects during rename; temporary rename staging supports name swaps and frees removed port names. Network stream UUIDs/endpoints unchanged.
- UI uses existing shared ActionButton (checkable), TextLabel elision/full tooltip, ConsoleKnob and bindMidiToolsTheme passive surfaces. Strips 124 px (previously180), meter widget64 px with narrow single overall bar. Shared FxLevelMeterWidget adds opt-in setReadoutBelow(bool), default false with no new data members; existing horizontal/two-row layouts unchanged. Broadcast opts in and passes negative infinity for zero peak (existing floor readout shows -infinity). New API and call-site behavior documented in Docs/UI-API.md and Develop/Node/Node-API.md.
- Release affected targets built. Final ctest host/gui/state/module 4/4 passed4.47s; GUI117 checks,3 shows plus bounded2-show host real-window test, windows backend/system fonts. Actual category/name edit retained JACK port handle in offline fixture. Long Unicode/duplicate path naming covered. No real JACK server used. build/bc-compact-silence-{build,tests}.log; earlier naming pass build/bc-compact-names-{build,tests}.log.
- Real node DLL callback + real UDP/HTTP four-layout/all-channel network test1/1 passed18.099s, build/bc-compact-names-node-network.log. Shared UI-only readout follow-up was then rebuilt and ctest passed; no additional audio logic edits after the network pass. Actual stable Windows screenshot build/bc-compact-window.png inspected: black rectangles gone, centered elided names, shared buttons, thin bars, fully visible -infinity readout below. Manual actual installed application/JACK/listening acceptance SKIPPED per user instruction.
- Dependency exports verified against installed directory with replacement mod_broadcast.dll, broadcast_runtime.dll, ui.dll: build/bc-compact-dependency-check.log. Standard client packager now includes ui.dll due to the added exported method. No new controls, theme colors, fonts or private styles. User must reconnect old UUID-named JACK connections and save projects; current rename keeps port objects but old saved paths changed intentionally.
- Next atomic delivery: commit/push source, package the three changed DLLs plus instructions/license in a new compact-names overlay, preserve old ZIPs, replace installed files only if WinJACKNexus is not running, record final package/install/push status. Preserve unrelated untracked files. No Computer Use, no user process stopped or started.

## Compact/names delivery completed (2026-11-07)

- Source checkpoint 5a947251fb6e0221fe458741cfde2a1717d0a006 pushed and remote verified on broadcast-system. Final package build/Broadcast-Compact-Names-20261107.zip: 2,715,517 bytes; SHA-256 d87615c3f57dfb00ebb932a19414f5b3c741b568a2fac0c1974714a0b1505165. Five payload files plus manifest: mod_broadcast.dll at nodes/lan_remote_audio/, broadcast_runtime.dll, ui.dll, runtime instructions and project license. x64 PE/exact contents/CRC/per-file and archive hashes passed; build/bc-compact-package.log. Prior packages preserved.
- Verified WinJACKNexus was not running, backed up the three installed DLLs to build/bc-compact-installed-backup/ with relative paths, replaced them under D:/Program Files/WinJACKNexus, and matched SHA-256 against built replacements. build/bc-compact-install.log. No user application/audio process stopped or launched. No remaining implementation/autonomous delivery work; only manual installed-app/JACK/listening acceptance remains SKIPPED per user instruction.
- Old saved UUID-based JACK port connections intentionally changed names: user needs to reconnect affected broadcast ports and save the project. This is the project update step, not a blocked task. Current stream/category edits retain native port handles as verified by offline host regression. Separate previously recorded exit-time Qt6Core dump remains follow-up, not claimed fixed.
- Final GUI evidence:117 checks/3 shows, host bounded real Windows canvas + editor, 4/4 ctest4.47s and audio network1/1. Screenshot build/bc-compact-window.png inspected with no black rectangles, centered elision, thin meters, buttons and uncropped -infinity readout. Latest reliable usage23% used/10080-minute window; no quota handoff. Closing record commit/push is separate from source checkpoint.

## Control Deck meter variants checkpoint (2026-11-07)

- Stage 1 implemented legacy mono plus new peak_stereo/peak_5_1/peak_7_1 DLLs, input-only JACK/VIRT, independent atomic peaks, existing channel order L/R/C/LFE/Ls/Rs/Lrb/Rrb. New four-language catalogs. Endpoint ABI unchanged: contiguous atomic array length determined by new domain names; legacy domain remains1. Control Deck uses existing shared meters per channel with horizontal/vertical grouping and outside readouts. Shared setReadoutOutside(bool), defaultfalse, uses right-hand horizontal or bottom vertical text; public global text token supports light/dark surfaces. Docs/UI-API.md and Node-API.md updated.
- Release build passed. New direct wjn_control_deck_peak_tests.exe passed all four layouts, input ports, distinct channel levels, both orientations/outside-readout flag and reset with real Windows/system fonts; no JACK server. Four editor show calls, below100. Root CTest currently did not enumerate src/control_deck tests, so executed new test directly, not claimed as CTest pass. Broadcast GUI CTest1/1 passed2.61s final. Logs build/control-deck-peak-{final-build,final-tests,broadcast-regression}.log. 7.1 horizontal/vertical captures build/control-deck-peak-7.1-*.png; final vertical inspected with visible colored levels and readable external numbers.
- Next checkpoint actions: commit/push Stage1, package control_deck.dll/ui.dll + four peak modules/catalogs, preserve older archives. Then Stage2 user-approved new oscilloscope/spectrogram/polar widgets: 1/2/6/8-channel variants, combined/separate oscilloscope modes with per-channel colors, colored spectrogram with linear/log and combined/separate modes, polar channel-direction/energy distribution (NOT stereo vectorscope). User explicitly chose shared public UI library implementations, composed by Control Deck. Organize node folders by function into nested categories; write Control Deck specification. Do not begin Stage2 production edits until Stage1 commit/push verified. Manual checks skipped, no Computer Use.

## Current Control Deck Stage 2 checkpoint (2026-11-07)

- Stage 1 e6a8cb99d17e018a4333b586536ba3add80154e6 pushed and verified. Stage 2 implementation and automated validation are complete; final Wiki publication and unified incremental package remain to be performed after this source checkpoint. Branch broadcast-system tracks origin/broadcast-system.
- Added 24 analysis/loudness modules (five plots plus loudness, each mono/stereo/5.1/7.1), total 38 categorized modules. Functional nested runtime folders and host legacy path migration/deduplication are verified. Existing IDs/ports are preserved.
- Common owns bounded 16384-frame capture, Hann FFT1024, RMS and power aggregation; public AudioAnalysisWidget owns plots. LoudnessSession reuses common LoudnessEngine/layout/silence controller and Meterbridge CSV writer. Measurement/CSV continue hidden, use global silence settings, default CSV off/global directory with independent override. No DSP, locks, allocations or file/settings I/O in audio callback.
- Right-menu modes/settings only; no inline dropdowns. Metric submenu default M/S/I/LRA/dBTP, optional SP/RMS/LFE. Exclusivity actions hidden outside switch buttons and mixed selections. Loudness numeric mode composes public Meterbridge MetricReadout cards and existing metric theme colors; meter mode is one horizontal row of vertical bars, outside bottom readouts. Presets and reference lines reuse Meterbridge, all state persists.
- Release builds passed in existing build/release. Final analyzer tests pass all 24 real DLL VIRT callbacks, exact common loudness reference, anti-phase FFT aggregation, 8192-frame capture, state/menu defaults, hidden global/independent CSV and silence/resume reset. Windows backend/system fonts; 9 top-level/window/menu shows per analyzer batch, no offscreen/Computer Use/live JACK. Latest logs build/control-deck-loudness-row-{build,tests}.log; earlier numeric card test compilation used findChildren on a class without Q_OBJECT and was corrected to dynamic_cast; final build passed.
- Category test passed 38 modules, five functional groups/five analysis subcategories and old path/overlay dedup; peak test passed four layouts/orientations; routing test passed after updating its obsolete category assertion to exact Control Deck / Routing; broadcast GUI CTest1/1 passed2.21s. Logs build/control-deck-category-final-tests.log, control-deck-peak-regression-tests.log, control-deck-routing-regression.log, control-deck-broadcast-regression.log. Installed-directory dependency exports passed38 nested modules +3 shared DLLs, no extra common DLL required.
- Docs/ControlDeck/规范.md and 组件开发指南.md, public UI/Node contracts, 14 theme tokens and Docs/Wiki/Control-Deck.md updated. Actual Wiki fetched before drafting; publish only Control-Deck.md preserving other pages. Bare metadata build/broadcast-wiki.git. No product process launched/stopped or installation changed. Real JACK/hardware/listening/manual installation acceptance SKIPPED per user instruction, never PASS.
- Next: commit/push source checkpoint and verify remote; fast-forward publish Wiki; package ui.dll/control_deck.dll/mod_patchbay.dll, all38 nested DLL/catalog folders, docs/license into ONE final incremental ZIP; verify CRC/manifest/hashes/catalogs; update delivery record and handoff, commit/push final record. Preserve unrelated .omc/, midi_tools_node_ref/, themes/Furina/, themes/org.eryth.furina.wjnskin and old ZIPs. No new development stage remains.

## Control Deck arrangement follow-up checkpoint (2026-11-07)

- Source stage2 commit987c368ea5f52d54ca840aacd4162cda218344f2 pushed and remote verified. Wiki initial update17c83aa426bbcfa41049bb784dc30f5bb22efc4d published/verified; subsequent layout additions await republish after this checkpoint.
- User added horizontal/vertical/custom rows and columns for numeric loudness and multichannel oscilloscope/spectrogram/spectrum curve/bars. Implemented right-menu arrangement with shared IntegerField dialog, default vertical, persisted analysisVerticalArrangement/analysisLayoutRows/analysisLayoutColumns. Custom1–8 rows/columns; insufficient cells expand rows, never hide channels. Loudness meter mode remains one horizontal row of vertical bars. Numeric cards use existing public MetricReadout, no inline settings.
- Histogram now64 filled bands, common analysisSpectrumBands max-power bin reduction preserves narrow peaks. Existing theme energy colors reused. New menu/dialog text in four-language catalogs. Default loudness card520x480 accommodates vertical cards. No unrelated UI change.
- Release final build passed build/control-deck-arrangement-final-build.log. Analysis24/24 passed with default menu check, horizontal action, all three arrangements captured on7.1, actual mutation-before-restore persistence;9 window/menu shows. Category38/dedup and installed dependency exports passed. Logs build/control-deck-arrangement-tests.log, control-deck-arrangement-category-tests.log, control-deck-dependency-check.log. Real Windows captures inspected; no offscreen, Computer Use or live JACK.
- Specification, developer guide, public UI API and Wiki source updated. tools/package_control_deck.py prepares exact38 module/catalog overlay and checks runtime/source catalog equality. Docs/ControlDeck/增量替换说明.md explains required three DLLs and migration. Next: commit/push this checkpoint, republish Wiki, generate final unified ZIP, write final hashes/status and close with delivery commit. No remaining feature implementation. Manual hardware/listening/install acceptance SKIPPED by user instruction; no installed files changed, no user process started/stopped.

## Spectrum curve overlay checkpoint (2026-11-07)

- Arrangement checkpoint26b6bac771bbbbdcb1c226b7fe06a2486bf85ccf pushed/verified, Wiki462b17cf0aa11eeddd798e1c908baa4715f94f1b published/verified. A pre-overlay archive build/Control-Deck-Overlay-20261107.zip was generated and verified; preserve it as intermediate, NOT the final delivery after latest user addition.
- User requested optional per-channel colored spectrum-curve overlay like oscilloscope. Added third right-menu mode alongside combined power and separate panels, theme channel colors/role legend, persisted analysisOverlay(defaultfalse). Single combined/overlay canvas uses full bounds even when a custom separate grid remains saved. All four layouts support it.
- Release build passed control-deck-curve-overlay-{build,final-build}.log. Final24 analyzer/loudness tests passed, actual overlay action for all four curve layouts and mutation-before-restore state checks;13 top-level/window/menu shows. Offline VIRT callbacks, Windows backend/system fonts. Screenshot build/control-deck-spectrum-curve-overlay.png inspected with eight colored curves/legend/full canvas. Dependency export check passed38 modules+3 DLLs. No live JACK/Computer Use/offscreen/user process interruption.
- Four-language curve catalogs, specification/guide/UI contract/Wiki source updated. Final packager now writes Control-Deck-Overlay-20261107-CurveOverlay.zip, preserving previous archive. Next atomic work: commit/push source checkpoint, republish Wiki, generate and verify final235-file overlay, record hashes and final handoff, commit/push delivery record. No feature implementation remains; manual hardware/listening/install acceptance SKIPPED.

## Axes, channel cards and rainbow checkpoint (2026-11-07)

- Overlay source46ef7899a538ebb4c5aea3c9c722d6157b960a55 pushed/verified, Wiki b72bf1d50a55682083919dc55087c6bfa7fac892 published/verified. Intermediate CurveOverlay archive235 payloads verified, retained; latest axes/cards/rainbow additions require the newly named final archive, not that intermediate.
- User requested axes for bars/curves/spectrogram; multichannel cards; independently auto-hidden X/Y axes; combined defaults except meters; default rainbow spectrogram. Implemented all in shared AudioAnalysisWidget. Frequency plots Hz/kHz vs -90..0dBFS; spectrogram relative seconds vs linear/log frequency. History now updates per512 audio samples,256 columns, so seconds scale is sample-rate based and independent of UI FPS. Each separate channel has themed card surface/border and colored role label; axes independently use font/available space, preserving plot when hidden.
- Default combined (separate=false,overlay=false) explicitly verified for all24 newly created analyzers/loudness; persisted modes still restored. Spectrogram seven stops dark/violet/blue/cyan/green/yellow/red via four additional public tokens,18 new analysis/reference colors in total. No business QSS or new fonts.
- Final Release build and24 analyzer/loudness regression cases passed,15 window/menu shows, windows backend/system fonts. build/control-deck-rainbow-final-{build,tests}.log. Real screenshots inspected for X-only (narrow/tall), Y-only (wide/short), both axes, compact hidden axes, independent cards and rainbow combined spectrogram. Additional axes logs control-deck-axes-cards-{final-build,final-tests}.log. Installed dependency exports38+3 DLLs passed. No JACK server/offscreen/Computer Use/user process stop/start.
- Docs specification/developer guide/UI API/Wiki source updated. Final packager filename Control-Deck-Overlay-20261107-Axes-Cards-Rainbow.zip, exact235 payloads expected. Next only: checkpoint commit/push, republish Wiki, package+hash, final delivery record/handoff and closing commit/push. Manual installation/hearing/hardware acceptance SKIPPED, no installation changed.

## Spectrogram palettes, intensity and excess checkpoint (2026-11-07)

- Previous source cd879e692f86fd4983e518820ef875bffa0d3753 and Wiki4ef32f857c5b7b6cc133e2f3363ac712a5ff78ed were pushed/verified. Preserve pre-palette Axes-Cards-Rainbow ZIP as intermediate; latest final package is now Control-Deck-Overlay-20261107-Palettes.zip.
- User explicitly requested Rainbow(default), Fire, Blue Cyan, Grayscale, Custom; only Custom reads theme LUT colors. Added common/SpectrogramPalette.hpp pure fixed-LUT interpolation. Rainbow/Fire/Blue Cyan stops sampled from supplied reference PNG color bands; grayscale black-white. This fixed preset data is explicitly user-authorized; do not convert built-ins back to theme colors. Custom retains seven public theme stops. Palette selection persists optional integer0..4, missing defaultsRainbow; switch clears old history.
- Shared spectrogram intensity colorbar at right uses same -72..+12 range and -72/-48/-24/-12/0/+12 ticks as peak meter, reuses public drawMeterScale. common spectrogramColorAmount saturates at0dBFS; +0..+12 uses exact highest palette color, with explicit zero gradient stop. Small views hide the scale to preserve plot; X/Y axes still independent.
- Title-adjacent shared TextLabel shows Over +X.X dB only above0; default red global analysis-overload-text(#f04452), configurable via theme. New public AudioAnalysisWidget::overloadDb() uses common analysisOverloadDb (highest displayed spectral-bin level, mean power for combined/worst channel for separate); clear automatically on normal incoming audio. No audio callback work added.19 new analysis/reference/theme colors in total.
- Release final build passed build/control-deck-overload-final-build.log. Final24 analyzer/loudness cases passed;17 window/menu shows, real windows/system fonts. Pure LUT/interpolation, -72/0/+12 saturation, combined/per-channel excess calculation, actual palette menus/defaultRainbow, five palette captures, persistence after mutation, excess show/hide and red->green token override passed. build/control-deck-palettes-overload-tests.log. Installed dependency exports38 nodes+3 shared DLLs passed, including new UI getter import.
- Initial palette run failed one loudness-menu assertion (AnalysisTests.cpp:310). Test now finds the root native menu even when a submenu is active and waits for native close animation before capture; final full pass succeeded. No production UI workaround/offscreen/Computer Use. Final reference palette/colorbar/title screenshots inspected; live JACK/hardware/listening/manual install SKIPPED by user instruction. No installed files changed or user process started/stopped.
- Four-language catalogs, spec/guide/UI contract and Wiki source updated. Next only: source checkpoint commit/push, Wiki publish, final235-file incremental package and hashes, completion record/handoff plus closing commit/push. Reliable usage28% used of10080-minute pool, no quota handoff.

## FINAL Control Deck delivery completed (2026-11-07)

- All requested feature implementation and autonomous validation/delivery complete. Final source a13390ea0ceb369dd6f32ee23e464b936c52bf48 pushed and remote verified on broadcast-system; upstream origin/broadcast-system. Closing record commit contains documentation only; package source checkpoint stays a13390ea0ceb369dd6f32ee23e464b936c52bf48.
- Final unified incremental archive build/Control-Deck-Overlay-20261107-Palettes.zip: 2497024 bytes, 235 payloads plus manifest; SHA-256 92a6571729970a511e094c0388843563c4135d3a366dcee5ead300da367425c6. Sidecar .zip.sha256 present. Exact paths, source/runtime catalog equality, PE/JSON/CRC and per-file/archive hashes passed. Only three root DLLs plus all38 functional node/catalog folders and required docs/license; not a full rebuild/package. Preserve all earlier intermediate archives.
- Actual Control Deck Wiki master 2d3488912892293dc691df3a7193220c8f77a328 pushed/remote verified. Public Node/UI contracts, specification, component developer guide,19 theme tokens and docs updated. Delivery record Docs/ControlDeck/交付记录.md, replacement instructions Docs/ControlDeck/增量替换说明.md.
- Final Release build/24 analyzer-loudness cases passed,17 real-window/menu shows. Excess default red, theme override, five LUT palettes/defaultRainbow, onlyCustom theme data, -72..+12 scale/0 saturation, modes/grids, reference DSP, auto silence reset and background CSV verified. Dependency exports38+3 DLLs passed. Peak/category/routing/broadcast GUI regressions remain passing as detailed in delivery record.
- Manual JACK/hardware/hearing/install acceptance SKIPPED by user instruction, never PASS. No app/audio processes started/stopped, no installed files overwritten. No remaining implementation or automatic delivery work; user may apply overlay following instructions. No quota handoff (latest reliable28% used/10080-minute pool).
- Preserve unrelated .omc/, midi_tools_node_ref/, themes/Furina/, themes/org.eryth.furina.wjnskin. No new stages are implied.

## 2026-12-24 Penpot MCP 连接检查（COMPLETED）
只读查询 PASS，当前页返回 13 个顶层对象，结果见会话。未测试写入，无已知问题或后续步骤。未构建。main 仅本地更新 AGENT_HANDOFF.md，未提交或推送，原有未跟踪项保留。

## 2026-12-24 Penpot 接口箱前面板（COMPLETED）
- agy 按安装皮肤 org.genshin.furina-nocturne 与 Qt 绘制规则修订新建文件 3 / 子图机架 · 接口箱与分页。两版静态设计与 WJN / Rack 四个本地组件已完成，逐板导出 PASS，证据见会话。32 入 16 出及负载为示例。无已知越界。未实现运行时或分页交互，无构建测试。若后续实施，优先复用 Qt 公共控件，缺失才新增。
- main 仅本地更新 AGENT_HANDOFF.md，未提交推送，保留原未跟踪项。无剩余设计步骤。

## 2026-12-24 子图耗时设计（COMPLETED）
- agy 在上述两版固定监控区设计平均与峰值耗时，Penpot 已应用。两组导出 PASS，见会话。0.83 / 1.26 ms 为示例，未接入统计，未构建，无剩余设计步骤。main 仅更新本地 AGENT_HANDOFF.md，未提交推送，原未跟踪项保留。

## 2026-12-25 子图接口箱、分页与 EXT 接线（COMPLETED）

- 用户已确认的决策见 WJN_RACK_VIEW_DEVELOPMENT_PLAN.md 首节。原机架把多个子图和主图端口列铺在同一视图，内外两端分列。现按完整路径复用单个子图视图，默认新标签页，可统一设为新窗口。父子菜单、子机架入口和节点定位保留。每路 EXT 同址展示内外两端，右键外接直接修改直属父图，外侧占用指示与内部拖线独立。工程与端口 ID 不改。
- 改动涉及 src/patchbay/mod 的 Library、VirtualGraph、SubgraphTiming、RackSession、RackGeometry、RackWindow 及机架绘制和交互文件，src/ui 的 RackStyle 与 ApplicationSettings，四语言 locate 及清单，Develop/Node/Rack* 检查、UI-API、机架计划与指南和本地 Wiki 源。Codex 完成处理、路由及测试，agy 实施前端。段码由公共库矢量绘制，无字体依赖。
- PASS 现有 build 下的 x64 Release 增量构建和 Windows 可见实窗定向检查。日志 build/rack-stagebox-ext-build.log、build/rack-stagebox-ext-windows.log。先前 Windows max 宏冲突和测试缺少 MIDI 输出夹具均已修正。保留既有 C4273 声明警告。使用系统字体 Microsoft YaHei UI 和 org.genshin.furina-nocturne，7181 次断言，本批显示 19 次。三级嵌套、两种打开方式、实际父图边、外接后内接及单侧断开、分组与 32 入 16 出、负载和离线块耗时通过。截图在 build/rack-images/stage-box-*.png。
- PASS build/rack-stagebox-compatibility.log。7 个替换路径与上版覆盖包基线相符，四个语言包各 318 个接线盘必需键完整，原有 1208 个 UI 导出均保留，41 个已安装调用方导入符号均可解析。未覆盖安装目录，未中断用户程序和音频。实际 JACK、硬件、听音与人工安装验收已跳过（用户指令），未验证现场 DSP 数值和设备信号。生命周期检查 SKIPPED (Prohibited by user policy)。
- main 基线 eb8c43c0，功能提交 366be3ce182adf913382ac9dcc6147f8654cbdb9 已推送且与 origin/main 远端查询结果一致。打包时已跟踪文件干净。收尾提交仅更新此记录。原有 .claude/、.omc/、两张参考图、计划提示词、WJN_Release.7z、midi_tools_node_ref/ 和两个主题条目保留。
- PASS build/WinJACKNexus-1.1-Rack-StageBox-x64-Overlay.zip 共 1965548 字节，SHA-256 为 1b88a932a2af4edf05de5c4899fda647ba1ce2560d493dd9c30d4a15990bb1d9。仅含 ui.dll、mod_patchbay.dll 和 locate 下的 manifest、zh-CN、en-US、ja-JP、ko-KR 五个 JSON。压缩条目路径、CRC、各文件与整包 SHA-256、安装目录基线验证通过，旁附 .manifest.json 与 .zip.sha256，详见 build/rack-stagebox-package.log。
- 无剩余自动交付步骤。用户需要应用时，在自行退出程序后将 ZIP 中七个文件按原目录结构覆盖已核对的安装版本。清单和校验文件不需安装。未发现本次范围内未解决的失败。

## 2026-12-25 · 机架独立机柜、嵌套 EXT 与效果器面板

- COMPLETED。基线为 main 的 `2a16abcd`，包含上一版接口箱 `366be3ce`。本次用户决策已记入 `WJN_RACK_VIEW_DEVELOPMENT_PLAN.md` 首节。父机架为每个子图单列接口箱，输入写 `TO EXT-IN`，输出写 `FROM EXT-OUT`，本级接口名称和端口 ID 沿用。插孔上方指示灯只反映外侧连接，红断绿通，可分开改色。线缆在最上层，悬停被挡控件时仅相关线缆变淡，点击穿透。
- 接口箱按面板接续，效果器优先整台换柜。节点网格高于整柜才临时使用 VST 式映射。编辑器优先打开自带 GUI，只有前面板的节点另开完整面板，两端共用实例。Codex 实施编辑器选择、参数模型、主题注册、测试和打包，agy 实施原生 Qt 前端。改动涉及 `src/patchbay/mod` 的 RackParameterModel、RackWindow、Library 和 Rack*.inc，`Develop/Node` 的机架检查、测试专用 Stereo Lab 变体、CMake 与前面板契约，两套主题模板及内嵌资源、UI-API、指南、计划和本地 Wiki 源。
- PASS。原 `build`，Visual Studio 18，x64 Release，VST2 保持开启，未全量重编。构建记录在 `build/rack-cabinets-{configure,fixture,ext-build,fit-build}.log`。保留既有 Node / Native Fx 声明 C4273 警告。测试 DLL 仅在测试目录，不进入交付包。
- PASS。当前芙宁娜主题、Microsoft YaHei UI、Windows 可见实窗。组合检查 7,931 项，显示 23 次。主题检查 3,540 项，显示 2 次。核对 8 个主题副本仅增加两项颜色，并验证旧主题继承、两套模板和内置资源。详见 `build/rack-cabinets-{windows,theme-windows,themes}.log`。早期拟物灯取色、子柜定位和指针路由断言失败已处理，测试以可见 HWND 定向移动鼠标并检查遮挡按钮可点击。失效的专用测试进程已结束，用户程序和音频未中断。
- PASS。实窗截图曾显示满柜上叠加空机位。同步重绘在布局完成前读取最后一柜，日志 `build/rack-cabinets-diagnostic-windows.log` 记录长度 300、占用 0。布局中暂缓缓存绘制，已移除调试输出，新增相邻空柜与满柜提示差异断言。最终分柜实窗定向复验 273 项，显示 5 次，通过 460 / 459 像素临界高度与参数联动。见 `build/rack-cabinets-fit-windows.log`、`build/rack-images/rack-effects-continued.png` 和 `rack-group-siblings-rear.png`。
- PASS `build/rack-cabinets-compatibility.log`。已核对本机安装基线、上一版 StageBox 覆盖包、四语目录、DLL 导入导出与 41 个已安装调用方。实机 JACK、硬件听音、人工安装和人工验收已跳过（用户指令），未验证实机信号和安装后启动。生命周期检查 SKIPPED (Prohibited by user policy)。
- 功能提交 `4d3839aacba4592ebd623dd72298784d9faa3b9d` 已推送并经 `git ls-remote origin refs/heads/main` 确认。打包时已跟踪文件干净，现有未跟踪工具、主题、素材、原包及参考文件均保留。最后一次提交只更新此交接记录，提交后核对远端和工作区。
- PASS。本机当前文件匹配 `daf3af99` 前面板 / Stereo Lab 基线，应选 `build/WinJACKNexus-1.1-Rack-Cabinets-x64-Overlay.zip`。16 项，9,467,787 字节，SHA-256 `d425949e96ab013c9ec8ca09577c809c80a80d5e4a5fde36ca496d3d470822a0`。包含 ui.dll、mod_patchbay.dll、wjn_default_theme.dll、五个语言目录文件与八个皮肤。
- PASS。已覆盖 `366be3ce` StageBox 的版本可选 `build/WinJACKNexus-1.1-Rack-Cabinets-From-StageBox-x64-Overlay.zip`。10 项，8,270,933 字节，SHA-256 `d4ba86248d676076c3797d9a088270d5656f39d46f7bf4015f0c05ebf3683679`。保留上一版 ui.dll 和语言文件。两个包均附 .manifest.json 和 .zip.sha256，已逐项核对路径、CRC、文件摘要、共享文件一致性、两个 EXT 文案和无调试输出，见 `build/rack-cabinets-{package,bundle-check}.log`。打包时沙箱内 Git 读取用户级 ignore 出现权限警告，源文件、安装基线及包校验均成功。
- 无剩余自动步骤。安装目录未覆盖，当前进程仍运行。使用时先退出软件并备份待替换文件，按基线二选一，将压缩包按原路径覆盖到 WinJACKNexus.exe 所在目录。单独修改过的主题请先保留副本。
