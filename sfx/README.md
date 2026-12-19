# 机架操作音效

把 WAV 放在 `WinJACKNexus.exe` 同级的 `sfx` 目录。在「全局设置」的「机架」区启用操作音效，选择 Windows 默认播放设备或指定输出。默认关闭。声音直接送到所选 Windows 设备，不接入工程的 JACK 端口。若录音软件采集整个播放设备的回环信号，仍可能录入音效。

| 文件名 | 操作 | 随附声音 |
| --- | --- | --- |
| `power-on.wav` | 打开开关 | 短促低频声与功放按键声 |
| `power-off.wav` | 关闭开关 | 轻咔哒 |
| `connect.wav` | 接上信号线 | 吉他插头插入 |
| `disconnect.wav` | 拔下信号线 | 吉他插头拔出 |

同名替换后，下次操作会读取新文件，无需重启。请使用普通的 16 位 PCM WAV，单声道或立体声，采样率 8–192 kHz，时长不超过 5 秒，文件不超过 4 MiB。建议用 48 kHz、短于半秒的声音，先调低试听音量。随附文件的峰值为 −16 或 −14 dBFS。缺失或格式不支持的音效会静音，其他操作照常执行。指定设备离线时保留原选择，可在设置中改回跟随 Windows。替换过声音的用户请在覆盖更新前备份此目录。

## 素材和许可

- [ottoojala · Plugging in electric guitar, no amp](https://freesound.org/people/ottoojala/sounds/877011/) 提供真实的插入和拔出录音，分别剪取两个不同动作。
- [Joao_Janz · Amplifier Snap Button 1_9](https://freesound.org/people/Joao_Janz/sounds/477519/) 提供功放按键录音。开机声叠加了快速衰减的下滑低频，关机声保留按键咔哒声。

上述录音均为 [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/)。随附四个 WAV 文件同样以 CC0 1.0 提供。制作时对原始预览录音进行了单声道转换、裁剪、低频滤波、首尾淡化与峰值调整。
