# WinJACKNexus

[简体中文](README.md) · [日本語](README.ja.md) · [English](README.en.md) · [한국어](README.ko.md)

WinJACKNexus is a real-time audio processor and MIDI router for Windows x64. Use it as a live streaming rack. Connect JACK ports in the patchbay to build a signal chain with devices, mixers, Native Fx and VST plug-ins. Group the devices you use together in a rack, adjust controls on the front panel and patch cables on the rear.

[Download a release](https://github.com/AI-Hobbyist/WinJACKNexus/releases) · [Installation and first launch](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/Getting-Started) · [User guide](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/User-Guide) · [FAQ](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/FAQ)

> **[What's new in 1.1 and how to upgrade](Docs/CHANGELOG-1.1.md)** · Version 1.1 adds a rack view, splitters and sums, broadcast streaming, and multichannel peak meters, analyzers and loudness meters for Control Deck. When upgrading from [1.0.1](https://github.com/AI-Hobbyist/WinJACKNexus/releases/tag/1.0.1), back up your project, review the converted connections and save a copy. The linked wiki and release notes are in Chinese.

## Download and run

1. Extract `WJN_Release.7z` and run `1_安装JACK.exe`. If you need a virtual audio cable, run `2_安装VAC.exe` as well. Skip either step if you already have a working installation.
2. Extract `3_解压WinJACKNexus.7z` with its directory structure intact. Install the x64 and x86 Microsoft Visual C++ redistributables in `prerequisites/` as needed, then run `WinJACKNexus.exe`.
3. If JACK is unavailable, the app tries to start it automatically or opens **JACK server settings**, depending on your settings. Check the driver, device and sample rate, then select **Start JACK**. Startup resumes when JACK is ready. Closing the settings window before then exits the app.
4. In the [patchbay](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/Patchbay), add a WASAPI input and select a recording device. Connect an active output to a mono meter probe and open **Meter bridge** to check the level. You can leave the speakers disconnected. Choose **File → Save project** to save a `.wjnproj` file.

**Incremental updates** require a matching full installation. Back up your projects and the files you will replace. Once your audio session is over, exit the app and copy the update files to their matching paths.

## Find a feature

| Task | Where to start |
| --- | --- |
| Connect an audio interface, virtual cable or MIDI device | [Device nodes](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/Device-Nodes) provide WASAPI and system MIDI inputs and outputs |
| Reuse a signal chain | [Racks](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/Rack-View) support nested subgraphs, parameter mapping, audio and MIDI splitting and merging, and independent import and export |
| Mix and monitor | The [digital mixer](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/Mixer) has AUX sends, Sub Mix, monitoring and FX chains. [Classic Mixer](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/Classic-Mixer) comes in 8-, 16- and 24-channel versions |
| Process audio | [Native Fx](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/Native-Fx) includes a gate, 31-band graphic EQ, de-esser, compressor, limiter, delay, parametric EQ and reverb |
| Load third-party plug-ins | The [VST host](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/VST-Host) in the 1.1 bundle supports VST2 and VST3. Building with VST2 support requires a separate SDK |
| Route MIDI and play instruments | [MIDI Tools](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/MIDI-Tools) includes a channel splitter, a 16×16 matrix and an SF2/SFZ loader |
| Check levels and loudness | [Meter bridge](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/Meterbridge) displays multiple probes together, with history plots and CSV logging |
| Build a control surface | Arrange switches, sound buttons, gain knobs, peak meters, analyzers and loudness meters in [Control Deck](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/Control-Deck) |
| Stream to other devices | [Broadcast and remote audio](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/Broadcast-System) supports multiple streams, local monitoring, a standalone server and WAV or Opus playback |
| Change appearance or language | [Themes](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/Themes) let you choose colors, fonts and backgrounds. The interface is available in Simplified Chinese, Japanese, English and Korean |

## Wire a rack

Add a rack from **Subgraph** in the node library. Double-click the node to open the rack, or right-click and choose **Edit subgraph** to work in the graph. Both views share devices and connections. Rearranging panels leaves the signal path intact.

For a compressor, switch to **Rear** and wire each channel as shown below. Arrows indicate signal direction. Inside the rack I/O, each `EXT-IN` is paired with the `SEND` of the same number, and each `RETURN` with its matching `EXT-OUT`.

`Main graph source → EXT-IN → SEND → Compressor → RETURN → EXT-OUT → Main graph destination`

- Right-click an unused socket on either side of a top-level rack and choose **Connect to** to pick a free port on a main graph device. Switch to **Front**, open **All parameters**, then use **Add component** to place frequently used controls on the panel.
- Each socket takes one cable. Use a splitter to feed speakers and a meter probe in parallel. Use a sum node to combine several sources at one input. Audio signals add at unity gain, so watch for clipping.
- If an older project opens with **Connections converted**, review **Conversion details** and choose **Save a copy** to preserve the original. To reuse a rack, export it as a `.wjnrack` file and reconnect its external ports after import. Supply third-party plug-ins and external media separately.

The [rack guide](WJN_RACK_VIEW_GUIDE.md) covers wiring between cabinets, recovering offline devices, keyboard shortcuts and migrating older projects.

## Control Deck

Add a Control Deck node to the main graph or a subgraph. On the quick access bar, select **Control Deck → Open editor**. Drag, box-select and group controls, lock the layout or keep controls on top. When click-through is enabled, hold Alt and left-click to operate a control.

| Control | Behavior |
| --- | --- |
| Signal switch and gain knob | Switches start on, support mutually exclusive groups and have a MIDI variant. A gain knob changes all channels of its node together |
| Sound button | Click or use a global hotkey to play a stereo clip from the beginning. The project stores the file path and hotkey. Keep the audio file separately |
| Peak and loudness meters | Peak meters show each channel separately. Loudness is measured across the channel group. Choose numeric or meter display and optionally log CSV in the background |
| Analyzers | Choose an oscilloscope, spectrogram, spectrum bars, spectrum curve or polar energy plot. Right-click to adjust display and layout options |

Apart from the sound button and MIDI switch, the audio controls come in mono, stereo, 5.1 and 7.1 versions. Measurement nodes have inputs only. Use a splitter to play and measure the same signal. Loudness CSV logs go to `lufs_log` in the application directory by default. If it is read-only, choose a writable location in **Global settings**.

## Broadcast and remote audio

In the main graph, add **Broadcast Sender** from `LAN & Remote Audio`. It starts with one stereo stream. Switch it to mono, 5.1 or 7.1, or add and group more streams. Connect the corresponding inputs and enable **Live monitor** if needed. After saving the server settings, select **Start publishing** and copy the listening URL for a stream or an individual channel. Streaming continues when you close the window.

The standalone Rust server, `bc-server`, runs independently of WinJACKNexus, Qt and JACK. Publishing control requires a token. Audio travels over UDP. Listeners can play WAV or Opus anonymously over HTTP or HTTPS. The server forwards the audio without transcoding. If you use NGINX, configure UDP forwarding separately. HTTPS leaves the UDP audio payload unencrypted.

[Server configuration and reverse proxy](bc/server/README.md) · [Command-line listener](bc/listen/README.md) · [Broadcast guide](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/Broadcast-System)

## Windows and settings

- The quick access bar lists only main graph VST instances. Buttons for racks, main graph VSTs and system devices appear when they have entries. Open subgraph plug-ins from the rack or graph.
- Open **Global settings** from the system tray or, if the tray is unavailable, from the quick access bar. **Windows process priority** immediately affects the app and applies to future jackd, VST host and scanner processes. Existing child processes keep their current priority. Real-time priority can make Windows less responsive. If Windows denies the change, the app restores the previous value and reports the error.
- The digital mixer's **Channel overview** and **Channel details** have separate taskbar thumbnails. Selecting a channel updates the overview highlight and scrolls the main mixer to match. See the [1.0.1 changelog](Docs/CHANGELOG-1.0.1.md) for AUX Pre/Post signal paths.

## Building and licensing

DAW Bridge, Carla integration and main session audio device management are still planned or in development. See the [release notes](https://github.com/AI-Hobbyist/WinJACKNexus/releases) for what ships with each version.

In GitHub Actions, manually run [Build full Release package](.github/workflows/release.yml) and download `WinJACKNexus-Release-x64-VST3` when it finishes. This VST3-only workflow produces an application ZIP, a SHA-256 checksum and JACK2 and Visual C++ installers under `prerequisites/`. Run [Build standalone broadcast server](.github/workflows/broadcast-server.yml) for Windows x64, Linux x64 or Linux ARM64.

[Development guide](Develop/Development-Guide.md) · [Rack front panel integration](Develop/Node/Rack-Front-Panel.md) · [Custom themes](Docs/Theme-Customization.md)

WinJACKNexus's own source code is licensed under [AGPL-3.0](LICENSE). Qt, JACK, the VST SDKs, FluidSynth, sfizz, BASS/BASSmix and other dependencies retain their own licenses. See `licenses/bass.txt` and `licenses/bassmix.txt` in the bundle for BASS terms of use.
