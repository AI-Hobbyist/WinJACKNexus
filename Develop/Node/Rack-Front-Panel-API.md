# Rack Front Panel API v1 开发文档

在虚拟子图中，节点 DLL 可以把参数排成多行网格。宿主负责标题、电源、编辑器入口、音频综合表、滚动、主题与键盘交互。节点只返回数据，不向机架传递 QWidget、窗口句柄、像素坐标或样式表。

## 接入路径

可运行示例见 [Stereo Lab](StereoLab/README.md)。[协议代码](StereoLab/Panel.cpp) 与[独立窗口、侧栏](StereoLab/Views.cpp) 使用同一个实例。可从这里开始修改控件类型和网格位置。

1. 按 [Node v4](Node-API.md) 声明 `WJN_NODE_VIRT_NODE`，提供完整的虚拟处理函数表。仅支持 JACK 的节点不能通过声明布局进入子图。
2. 导出下面的可选函数。在 `caps` 中同时返回 `protocol: 1` 和 `panelLayout: 1`。二者分别表示参数协议和布局协议。
3. 实现 `panel.layout`、`list`、`read`、`begin`、`set`、`end`。用同一份实例参数驱动 DSP、机架、独立编辑器和侧栏。
4. 在子图里添加节点并切到机架正面。节点声明决定默认排版，用户可在设备“更多”菜单选择“使用手动映射”，再选择“使用节点布局”恢复。

```cpp
extern "C" WINJACK_NODE_API const char *wjn_rack_request(
    WinJACKNexus::Node::INode *node, const char *json);
```

请求和响应都是以零结尾的 UTF-8 JSON 对象。宿主在非实时控制线程调用并立即复制结果。每个实例持有自己的响应缓冲区，至少保持到该实例的下一次请求。不得返回局部 QByteArray 的指针。未支持的操作或非法输入返回 `{"ok":false}`，不能修改状态。不要在音频回调中解析 JSON、分配内存、加锁或访问 QWidget。

## 一次完整协商

宿主先请求 `{"op":"caps"}`。第一次请求没有有效代次，节点不能要求先提供代次。示例设备有三个参数。

```json
{
  "ok": true, "protocol": 1, "panelLayout": 1,
  "plugin": "org.example.trim", "name": "Trim", "format": "Node",
  "generation": "instance-42", "revision": 1, "count": 3,
  "editor": true, "instrument": false
}
```

- `plugin` 是稳定的类型标识，`generation` 是每个运行实例唯一的非空字符串，不能把工程中旧实例的代次复用到新实例。示例中的字符串仅作演示。
- `revision` 是非负整数。布局、参数表、范围或枚举语义变化时递增，单纯数值变化保持不变。除 caps 外必须验证请求中的 generation。成功响应都带 `ok: true`、当前 generation 和 revision。宿主在刷新读数时检测变化，失效后停止写入并重新协商。
- `count` 是参数总数，范围 0–1000000。参数使用稳定、区分大小写的字符串 ID，不能使用本地化标题或临时数组下标。
- `editor` 配合 Node v4 的 `WJN_NODE_HAS_GUI` 和窗口入口使用。`instrument: true` 只显示输出综合表。可选 `power` 是完整的可写旁通参数对象，供宿主在列表未翻到该项时使用。无旁通时使用既有设备静音。

布局请求为 `{"op":"panel.layout","version":1,"generation":"instance-42"}`。下例第一行放一个跨两列的推杆，第二行放开关和只读表。

```json
{
  "ok": true, "generation": "instance-42", "revision": 1, "version": 1,
  "layout": {
    "columns": 2, "rows": 2,
    "items": [
      {"type": "slider", "parameter": "gain", "row": 0, "column": 0, "columnSpan": 2},
      {"type": "switch", "parameter": "invert", "row": 1, "column": 0},
      {"type": "meter", "parameter": "peak", "row": 1, "column": 1, "label": "Peak"}
    ]
  }
}
```

### 网格约束

| 字段 | 规则 |
| --- | --- |
| `columns`、`rows` | 必填整数，列数 1–16，行数 1–8。行数决定设备正面占用高度，不改变背面插孔。 |
| `items` | 1–64 个对象。空格可用于留白。声明顺序也是初次切换为手动映射时的可编辑参数顺序。 |
| `column`、`row` | 从 0 开始的整数。左上角是 (0, 0)。 |
| `columnSpan`、`rowSpan` | 可选正整数，默认均为 1。矩形必须完全在网格内，不能相交。 |
| `parameter` | 除 label 外必填，最多 256 个 UTF-16 单元，同一参数只能绑定一个格子。声明引用的 ID 需在前 128 次 list 分页内可解析。 |
| `label` | 可选纯文本，最多 128 个 UTF-16 单元。默认使用参数名。节点提供当前语言的显示文本。 |

宿主分配等宽列，窄窗口出现局部横向滚动条。机柜余高不足时整台移入下一柜。单台网格高于整柜可用高度时临时使用 VST 式参数映射，按声明顺序取可编辑项。恢复足够高度后重新显示网格，尺寸变化不改写工程的 `custom` 或 `knobs`。跨格控制的是分配区域，旋钮等固定尺寸控件在该区域居中。网格不用包含电源、设备标题、端口和背面插孔。

编辑器按钮优先打开节点自带 GUI。节点没有独立 GUI、但提供有效 `panel.layout` 时，宿主在独立窗口展示原始网格，机架内的自动或手动映射保持原样。两个视图共用实例和参数协议，打开面板不重新创建处理器。面板窗口只属于机架，不改变节点的 `WJN_NODE_HAS_GUI` 声明。

| type | 展示与约束 |
| --- | --- |
| `parameter` | 根据元数据自动选择枚举、布尔开关或旋钮。 |
| `knob` | 连续或多级数值旋钮。 |
| `slider`、`fader` | 横向滑块、纵向推杆，均带格式化读数。支持连续或多级数值。 |
| `switch` | 非枚举布尔项，steps 为 1。 |
| `choice` | list 为 true，steps 大于 0，choices 长度等于 steps + 1。 |
| `value`、`meter` | 只读文本、归一化进度表。可绑定可写或只读参数，不发出写请求。meter 的量程与显示文本由节点提供。 |
| `label` | 静态分区标题。必须提供非空 label，不能提供 parameter。 |

编辑控件必须绑定可写、非旁通参数。旁通交给设备电源，旁通值 1 对应电源关闭。协议 v1 没有任意脚本、绘图回调和动态 QWidget 工厂。需要特殊分析图或自绘编辑器时，参阅[专用面板适配](Rack-Front-Panel.md)。

## 参数读写

`{"op":"list","generation":"instance-42","first":0}` 从指定下标起返回连续的非空页，宿主用已收条数继续翻页。参数名、工程单位、显示文本由节点提供。归一化 value 必须是 0 到 1 之间的有限数，steps 是区间数，0 表示连续。

```json
{
  "ok": true, "generation": "instance-42", "revision": 1,
  "items": [
    {"id": "gain", "name": "Gain", "group": "Level", "value": 0.5, "text": "0.0", "unit": "dB", "min": -12, "max": 12, "steps": 0, "writable": true},
    {"id": "invert", "name": "Invert", "value": 0, "steps": 1, "writable": true},
    {"id": "peak", "name": "Peak", "value": 0.75, "text": "-2.5", "unit": "dBFS", "writable": false}
  ]
}
```

可选 `signature` 标识参数语义版本。手动映射按插件身份、签名和参数 ID 恢复，旧签名失效时禁止按同名参数猜测。枚举示例为 `{"id":"mode","name":"Mode","list":true,"choices":["L/R","Mono","Swap"],"steps":2,"writable":true,"value":0.5,"text":"Mono"}`。

| 请求（均携带 generation） | 成功响应中除公共字段以外的内容 |
| --- | --- |
| `{"op":"read","ids":["gain","peak"]}` | `"items":[{"id":"gain","value":0.5,"text":"0.0"},{"id":"peak","value":0.75,"text":"-2.5"}]`。每个请求 ID 恰好一次。 |
| `{"op":"begin","id":"gain"}` | 开始一次手势，无额外字段。 |
| `{"op":"set","id":"gain","value":0.75}` | `"item":{"id":"gain","value":0.75,"text":"6.0"}`。返回实际提交值，包括量化或限幅结果。 |
| `{"op":"end","id":"gain"}` | 结束手势，无额外字段。 |

连续拖动只包一对 begin/end。按键、开关与离散修改可独立成对。拒绝过期代次、未知 ID、只读写入和越界值。读数按应用帧率跟随可见控件，节点不要为机架启动私有刷新定时器。外部编辑时更新同一参数源，宿主通过 read 回填控件，不触发新的 set。

## 兼容、保存与排错

- 普通节点未声明版本 1 时保留原端口面板。Native Fx / VST 沿用原参数映射。既有分线器、经典调音台、Control Deck 和专用 MIDI 面板保留自己的交互路径。
- 布局结构非法、引用缺失或控件类型冲突时整体拒绝布局，日志以 `Invalid rack panel layout` 开头，使用通用参数映射。协商、分页或读取失败时不写入过期实例，保留机架原有恢复机制。
- 工程的 `custom` 和 `knobs` 保存手动选择与别名。切回节点布局保留已有映射，节点布局本身由 DLL 提供。参数值通过 `wjn_get_node_settings_json` 和 `wjn_set_node_settings_json` 保存和恢复。机架布局不改变信号路由。
- 开发定位可查[解析器](../../src/patchbay/mod/include/mod_patchbay/RackFrontPanel.hpp)、[协商与分页](../../src/patchbay/mod/include/mod_patchbay/RackParameterModel.hpp)、[控件及裁剪](../../src/patchbay/mod/src/RackFrontPanel.inc)、[读写和手势](../../src/patchbay/mod/src/RackParameters.inc)。
- 回归检查用现有 Release 的 `wjn_rack_view_tests.exe <仓库根目录> <截图目录> --parameters`，要求 Windows 可见桌面和系统字体，无需连接 JACK。检查解析边界、旧版映射、编辑器联动与工程映射往返。
