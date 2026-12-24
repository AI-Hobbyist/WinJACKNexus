# UI API (v1)

The shared Qt UI library is `WinJACKNexus::UI` (`ui.dll`). Link the CMake
target `WinJACKNexus::UI` and include public headers from
[`src/ui/include/WinJACKNexus/UI`](../src/ui/include/WinJACKNexus/UI).
The exported surface is marked `WINJACK_UI_API`; implementation details in
`src/ui/src` are not an API. This document records the v1 contract for
application content controls.

## Internationalization core (optional v1)

`I18nManager.hpp` exports `I18nManager`, the move-only `I18nDomainLease` and
`I18nOptions`. It provides GUI-thread registration/switching, an immutable
translation snapshot, same-module English fallback, persisted auto/manual
selection and immediate lifetime-bound UI refresh. Link `WinJACKNexus::UI`.
The frozen signatures, package schema, formatter rules, DLL lifecycle and
thread contract are defined in [I18n API v1](I18n-API.md). This adds no control
styles or independent UI refresh timer. The host must initialize language
before constructing application windows; business text migration is separate.

## Shared controls

[`Controls.hpp`](../src/ui/include/WinJACKNexus/UI/Controls.hpp) is the
common drawing and interaction layer. Native Fx editors and mixer views use
it rather than copying a meter, curve, knob, fader or numeric editor into a
module. Each draw function accepts the caller's `QPainter` and logical Qt
coordinates; it does not own a widget or schedule repainting.

| API | Purpose |
| --- | --- |
| `Palette`, `applyPalette`, `paletteFor`, `themeColor`, `themeTokenColor` | Shared surface colors and per-widget host theme overrides. `themeTokenColor(scope, role, fallback)` resolves the active v1 theme's scoped color token; it uses `fallback` while the built-in skin is active so the current module appearance is preserved. Pass its result through `paletteFor` when a widget property override must retain precedence. |
| `drawSurface`, `drawText`, `drawMarker`, `drawButton`, `ButtonStyle`, `drawStyledButton`, `drawToggle`, `ToggleButton`, `drawDropdown`, `drawCardLabel` | Common rounded surface, label, circular graph marker, button, switch, list and card primitives. `drawSurface` accepts a brush, optional border and corner radius; `drawText` accepts the caller's font, color and alignment; `drawMarker` accepts fill, radius and optional outline; `ButtonStyle` sets active and inactive colors, radius and typography. |
| `drawKnob`, `drawPanKnob`, `drawSlider`, `drawFader` | Normalized rotary and linear controls. `drawFader` uses zero at the top of its track. |
| `MeterStyle`, `MeterZone`, `MeterTick`, `drawMeter`, `drawMeterScale` | Configurable meter range, orientation, colored zones, ticks, labels and peak marker. |
| `MeterBallistics` | Elapsed-time level smoothing and peak hold. |
| `CurveStyle`, `drawCurvePath`, `drawPolarCurve`, `drawChart`, `ChartGridStyle`, `drawChartGrid` | Configurable stroke/fill and common plot geometry. Grid divisions or normalized tick positions, color, pen style, width and background are configurable. |
| `NumericControlSpec`, `editNumericValue`, `resetNumericValue` | Exact numeric entry on readout click and default restoration on double-click. |
| `ControlRegistry` | Instance-local factory map for module-specific widgets. |
| `DragTreeWidget` | Reusable sidebar tree drag source. Its caller supplies a MIME-data factory for the selected item; the tree owns the drag and transfers the data to `QDrag`. Patchbay keeps its node payload format outside the UI library. On expand/collapse, the control synchronously invalidates accessible row indexes before animation and UIA sibling navigation; callers do not need their own cache workaround. |
| `TextField`, `SearchField`, `ReadOnlyField`, `ChoiceField`, `ActionButton` | Shared settings controls. Text fields draw their surface while Qt retains text editing; search enables clearing and disables predictive input; read-only fields reject edits. `ChoiceField` draws its surface with `drawDropdown`, leaving an editable field to draw its text once, and `ActionButton` uses `drawButton`. Dark and light themes supply their colors. `ChoiceField::setManualFilterEnabled(true)` enables case-insensitive contains filtering by typing; it is disabled by default. Its default filter placeholder follows the installed i18n manager without changing draft text or selection; an explicitly replaced placeholder belongs to the caller and stops receiving default updates. |
| `IntegerField`, `DecimalField` | Self-drawn themed numeric surfaces and step arrows with Qt numeric editing and step behavior. Callers supply their own range, step, suffix, value and commit behavior. |
| `ToggleField`, `RangeSlider` | Self-drawn settings checkbox and horizontal or vertical slider, using Qt only for input, focus and accessibility behavior. Callers configure label, range, orientation and value; the shared theme supplies painted indicator, track and handle colors. |
| `IconActionButton` | Self-drawn icon button using `drawButton`, with icon and text beside or below. It retains `QToolButton` action binding, check state and accessibility behavior. |
| `ZoomControl` | Self-drawn patchbay zoom control with magnifier plus, percentage readout and magnifier minus. `zoomInRequested`, `zoomOutRequested` and `zoomResetRequested` report clicks; `setZoomFactor(qreal)` updates the readout. |
| `TextLabel`, `ProgressField` | Shared label and progress display. The label preserves native selectable text, pixmaps and rich text where those features are requested. |
| `ListField`, `TableField`, `LogField` | Shared item and text views with common painted rows, text and scrollbars. Callers retain Qt item models, editing and selection signals. |
| `GroupPanel`, `TabField`, `ScrollField`, `SplitField`, `DockPanel` | Shared group, tab, scroll, split and dock containers. Tab close buttons and splitter handles use shared painting. `DockPanel` draws a plain title bar and places its collapse arrow at the canvas-facing edge midpoint; the same edge remains draggable for width changes, including when embedded settings use native child windows. It omits title-bar float and close buttons. `sidebarControlHeight` is the common 28 px minimum height for shared text, choice, numeric, action and toggle controls, including settings dialogs; callers may make a control taller. |
| `DialogButtonBar`, `ScrollBarField` | Dialog role/standard button behavior backed by shared buttons, and a shared painted scrollbar. |
| `ClientNameWidget`, `EmbeddedFxEditor` | Shared node name editor and mixer-hosted effect editor shell. |

Application content should instantiate these controls through this API.
The system main menu, tray menu, context menus and control popup menus use
Qt's native menu components.

`TrayController::setThemeLoadingProgress(int)` updates the shared
`ProgressField` beneath the quick access bar. Values are clamped to 0–100;
100 hides the bar after theme initialization. Call it from the GUI thread.

`TrayController::setQuickAccessFileMenu(QMenu*)` binds the patchbay's native
File menu to every quick access bar, sharing its existing project actions.
Call it from the GUI thread; ownership stays with the caller. A null or
destroyed menu disables the entry, and newly created bars retain the binding.

`TrayController::setQuickAccessSwitchMenu(QMenu*)` binds Signal Switch's native
dropdown to all quick access bars, including bars created afterwards. Call it
on the GUI thread. The caller retains menu ownership and clears the binding
before destroying it. Null disables the button. `switchAction()` returns the
bound menu's borrowed `menuAction()`, or null when no menu is bound. The module
owns editor and layout commands; the UI library only presents their menu.

The SEL MAIN polar legend uses Input and Output. Input measures the selected
strip after gain and before FX; Output measures that strip after FX and its
fader, before the MAIN routing matrix and MIX switch. Both measurements retain
the selected strip's channel layout, preserving the direction of each channel
instead of displaying the stereo downmix. Mute and solo still
affect Output; disabling MIX keeps the polar measurement available while
preventing that strip's signal from reaching the actual MAIN audio outputs.

`MeterStyle` defaults to a `-72..+12 dB` horizontal scale with three zones
and `showPeak = true`. Supply a finite peak value to `drawMeter` when the
source is a Peak meter; `std::nullopt` means no peak measurement is available.
The convenience `drawLevelMeter` uses the current level as its default peak
marker, so it always draws a peak line.
Zone boundaries are in the same units as `minimumDb` and `maximumDb`, in
ascending order. Use `fillOriginDb` for a reduction meter whose fill starts
at zero. `drawMeterScale` draws only ticks and labels when the filled meter
and scale occupy separate rectangles. `MeterBallistics::advance(inputDb,
elapsedSeconds, holdSeconds)` takes seconds, then exposes `levelDb()` and
`peakDb()` for painting.

`CurveStyle` selects stroke color, width, pen style, fill color or brush,
visible parts, label and numeric range. `drawCurvePath` draws a filled path
separately from its stroke and paints the stroke with `Qt::NoBrush`.
`drawPolarCurve` accepts at least three radius samples around a full circle;
its `minimum` and `maximum` map samples into the supplied radius. The mixer
and AUX panners share grid, handle and curve presentation through
[`MixerPolarPlot.hpp`](../src/ui/include/WinJACKNexus/UI/MixerPolarPlot.hpp).
The `drawMixerPolarCurves` overload taking `themeScope` resolves input and
output curve strokes from `chart-series-polar-input-stroke` and
`chart-series-polar-output-stroke`, using `sel-main` or `sel-aux` as the scope;
the existing signature retains `sel-main` behavior.
`drawMixerPolarGrid`, `drawMixerPolarReferencePoint`, `drawMixerPolarHandle`
and `drawMixerPolarCenter` also accept a `themeScope` overload. Their original
signatures continue to use `sel-main`. The scoped forms resolve polar grid,
reference, handle and center marker colors independently for `sel-main` and
`sel-aux`; the curve painter also resolves zero ring, axis label, legend and
overrange colors from the same scope. Reference gain and handle selection
still determine the existing alpha and geometry.
`drawChartGrid` clips to its bounds; explicit `verticalFractions` and
`horizontalFractions` override uniform column and row divisions.

For a value readout, pass its widget owner, logical `QRect`, current value,
valid range, default and decimal count to `editNumericValue`. It returns an
overlay `QLineEdit` or null for invalid arguments. Enter applies an acceptable
in-range number through the callback and closes the overlay. Escape or focus
loss closes it without changing the value. The owner paints its normal
readout again. A double-click handler calls `resetNumericValue` with the same
specification and an apply callback. The caller owns the underlying parameter
state and its audio commit; the shared helper owns only the temporary editor.

## Theme package memory API

[`ThemePackage.hpp`](../src/ui/include/WinJACKNexus/UI/ThemePackage.hpp) provides
the v1 `.wjnskin` package layer. `loadFromFile` closes the source file before
returning; `loadFromBytes` accepts a ZIP already in memory. Both validate the
archive and metadata before assigning `result`, so a failed load preserves its
previous snapshot. `create` builds a package from metadata, CSS bytes and an
`assets/` map; `withImportedAsset` reads a local image or font into a new
in-memory work copy. `exportToBytes` writes a standard Stored ZIP, and
`saveToFile` writes it atomically. Resource names are ZIP logical paths;
neither loading nor import creates an extraction directory.

The root `style.css` carries global tokens. Optional `host/`, `node/`, and
`native_fx/` folders carry one CSS file per module. `styleCss()` returns the
root CSS followed by module CSS in sorted path order; the parser accepts their
successive `:root` blocks. Legacy single-file packages remain valid, and
importing an asset preserves the module files in the archive. The original
`create` overload creates a single-file package; its new overload accepts a
map of module CSS paths and bytes alongside the global CSS and assets.

`resourceRef(name)` returns a `ResourceRef` with the package ID, logical path
and shared bytes. It remains usable after the originating `ThemePackage` is
released. This identity must accompany inherited module image references so
an `assets/` path resolves in its source package. A plain `resource(name)`
convenience call returns the bytes without provenance. Structural ZIP limits,
allowed paths, metadata schema and theme capability version are specified in
[`Theme-v1-Contract.md`](Theme-v1-Contract.md). CSS parsing, theme activation,
image decoding and font registration are separate layers; this API only owns
validated package bytes. `theme_package_tests` is the non-GUI call-site test
for the package API.

[`ThemeCore.hpp`](../src/ui/include/WinJACKNexus/UI/ThemeCore.hpp) provides the
S04 parser and resolution layer. `ThemeRegistry::builtIn` loads the embedded v1
registry. `ThemeCore::snapshot` returns a shared immutable `ThemeSnapshot` with
resolved values, resource references, source theme ID and diagnostics. A held
snapshot remains valid after a switch. `setFullTheme` activates a full package
and clears prior fragments and overrides; `applyFragment` adds a module scope
layer, with later fragments winning the same token; `setOverride` adds a user
layer. Missing module values inspect declared parent tokens before their own
built-in defaults. A missing module background image inherits the current
patchbay image; explicit `none` stops inheritance. An inherited or `var()`
referenced image keeps the source package's resource reference. Malformed CSS
is rejected without changing the active snapshot or emitting `themeChanged`.
Bad typed values and unknown tokens produce line-numbered diagnostics; bad
values fall back through the remaining layers. `beginPreview`, `cancelPreview`,
`commitPreview` and `restoreDefault` manage candidate snapshots. This layer
exposes the pinned prior snapshot through `previewBaseSnapshot` until cancel
or commit and emits `previewCompleted` after commit for font cleanup. It does
not decode images, register fonts or paint widgets. `theme_core_tests`
exercises these public call paths without a GUI.

`activeFullTheme` returns the installed complete package, or an invalid
package for built-in defaults. `declaredValue(token)` returns the winning raw
declaration from an override, fragment, or full package; empty means inherited
or registered default. Authoring UI uses this distinction for background mode.
`exportFullTheme(metadata, result)` writes resolved values, embedded image/font
bytes, and unknown declarations from absent modules to a portable package.
`exportFragment(namespacePrefix, metadata, result)` selects the exact owning
namespace, resolves inherited values and `var()` references, and embeds that
scope's image bytes. A module fragment excludes global font. Both methods
validate the result through `ThemePackage::create` before returning it.

[`ThemeManagementDialog.hpp`](../src/ui/include/WinJACKNexus/UI/ThemeManagementDialog.hpp)
is the shared-control authoring window. `openPackage` validates a candidate;
`preview`, `cancelPreview`, and `apply` route through the process `ThemeCore`;
`exportToFile` writes full, DLL default, or module fragment packages.
Import and export dialogs start in the main executable's `themes/` directory.
The window displays package metadata and diagnostics, edits color, font and
background settings, and opens the homepage only on an explicit click.
`theme_management_tests` exercises the actual Windows popup and saves its
screenshots in `tests/preview/S10/`.

`hasUserOverrides`, `exportUserOverrides` and `restoreUserOverrides` form the
S11 per-theme preference boundary. The exported fragment retains raw user
values and copies referenced image/font bytes; restoring replaces the current
user layer without changing the installed full theme. The catalog saves one
such fragment per stable theme ID and uses a preview transaction to roll back
a failed switch.

[`ThemeCatalog.hpp`](../src/ui/include/WinJACKNexus/UI/ThemeCatalog.hpp)
scans direct `.wjnskin` files and Dev theme folders in the EXE-adjacent
`themes/` directory, case-insensitively by package extension. `refresh` validates full packages and CSS,
sorts filenames deterministically, rejects duplicate IDs after the first
valid file, and returns diagnostic messages for rejected files. Entry labels
add author, then ID when names repeat. `activate` switches by ID, retains the
prior selection on failure, and saves per-ID user overrides through the
injected `QSettings`. `restoreSaved` loads the selected package on startup;
missing packages fall back to the required `wjn_default_theme.dll` with a diagnostic.
The DLL is adjacent to the EXE; if it is absent or invalid, startup fails.
The menu has one DLL default entry and marks folder themes with `(Dev)`.
`createMenu` builds a native Qt `QMenu` with exclusive checked theme actions,
a refresh action for the selected Dev theme, and a management action.
`theme_catalog_tests` opens that menu on the Windows
display and saves its screenshot under `tests/preview/S11/`.

`ThemeRegistry::withTokens` validates a combined built-in/module token table
without changing the source registry. `ThemeCore::refreshRegisteredNamespaces`
rebuilds its active registry from `ThemeNamespaceRegistry` descriptors and
reparses saved full/fragment CSS so previously unknown module declarations
become active after registration. The registry calls this after registering
or releasing a descriptor, outside its mutex; the resulting snapshot emits
`themeChanged`. A removed module token no longer participates in drawing,
while its declaration remains in the theme package for later re-registration.
The patchbay popup test checks registration, module isolation, unload and
retained CSS revalidation.
`PatchbayCanvas::setClientThemeScopes` binds a loaded Node type's descriptor
scope to its runtime client ID; absent node roles fall back to `patchbay`.
`setClientColorOverride` applies a runtime instance title color above that
scope, and an invalid `QColor` clears it so the current theme shows again.

[`ThemeBackground.hpp`](../src/ui/include/WinJACKNexus/UI/ThemeBackground.hpp)
exposes `ThemeBackground::paint(QPainter&, QRectF, scope, overlay, diagnostic)`
for GUI-thread drawing from the active snapshot's in-memory image resource.
Call with `overlay=false` before module components for the base-image mode, or
`overlay=true` after components for the upper-image mode; only the selected
mode paints. Size, proportional scale, repeat, position, opacity and Gaussian blur are resolved
within the module's logical-pixel viewport. Upper-image mode ignores blur.
All background image options outside `global` and the `patchbay` root inherit
their corresponding `patchbay` tokens by default. Explicit scoped declarations
override this inheritance; the default skin and editable template use references
to the patchbay options so patchbay changes propagate to other views.
`componentOpacity(scope)` supplies the base mode's foreground opacity and
returns `1` in upper-image mode. The renderer accepts a diagnostic output for
missing, invalid or oversized images. `theme_background_tests` exercises the
call site with actual Windows mixer and SEL windows. Decoded and prepared
images use bounded caches that clear when the installed theme changes.
`ThemeBackgroundOverlay(scope, parent)` is a transparent, input-pass-through
child for QWidget-based hosts; construct it after the host controls. It follows
parent resizing and theme changes without a separate refresh timer.

[`ThemeManager.hpp`](../src/ui/include/WinJACKNexus/UI/ThemeManager.hpp)
adapts the v1 snapshot to existing `ThemePalette`, `${key}` QSS variables
and `setVariable`/`removeVariable` callers. The application installs one
process `ThemeCore` with `installThemeCore`; subsequently constructed legacy
managers follow its current snapshot. `watchApplication` records the live
`QApplication` and immediately applies the current snapshot's mapped colors
and global font, including a theme restored before the manager was created.
A manager can also call
`bindThemeCore` for an explicit core and `applyToApp` or `applyToWidget` for
immediate application. Theme changes update existing widgets and inherited
fonts for new windows. The manager retains each widget's size, weight and
other font settings while replacing the family; a widget using a dedicated
icon font sets `wjnPreserveFontFamily=true`. The system UI font comes from
`QFontDatabase::systemFont(GeneralFont)`. The first application explicitly
sets it even when the application's default already compares equal, clearing
Qt's per-widget-class defaults. It is restored for `system`, invalid font
data, preview cancellation and default restoration. Native Qt stylesheets inherit
this family by omitting `font-family`; never emit the literal family `inherit`.
Custom TTF/OTF bytes are
registered with `QFontDatabase::addApplicationFontFromData`, keyed by content
hash and held through previews; no font file is extracted. `fontDiagnostic`
reports registration failure or multiple font families. `theme_adapter_tests`
exercises palette and stylesheet mapping, memory font registration, fallback,
preview rollback and mixed text metrics. The 1.5× DPI UI test runs through
the actual Windows window platform; offscreen testing has been abandoned.

`ThemeManager` is allocated by value in distributed modules. Preserve its object
layout across overlay releases; additional state belongs behind its existing
internal shared pointer. The runtime meterbridge regression opens, paints,
closes and recreates the window through the DLL's actual menu and node exports,
including verification against the previously distributed meterbridge DLL.

The mixer has no category cards or category title bands. Input, AUX and
Listen/Master retain separate channel areas with full-height separators styled
by `--wjn-theme-mixer-resize-handle` (Input/AUX) and
`--wjn-theme-mixer-category-divider` (AUX/Listen). Drag the Input/AUX separator to resize both
areas; each area retains its own horizontal scrollbar. The former input, AUX
and master group accent tokens have been removed from the registry and template.
The monitor strip also has no card background or outline; its `monitor-surface`
and `monitor-border` tokens were removed from the mixer namespace. Its yellow
fader, meter and SEL button remain available.

[`ThemeNamespaceRegistry.hpp`](../src/ui/include/WinJACKNexus/UI/ThemeNamespaceRegistry.hpp)
is the S06 host registry for optional Node/Native Fx theme descriptors. Call
`registerNodeModule` or `registerNativeFxModule` with a loaded DLL's dynamic
symbol resolver and stable source path. The returned move-only `Lease` owns
the registration until `reset` or destruction; release it before unloading
the DLL. `scopeFor(kind, source, index)` binds each exported type to its
validated namespace. `descriptor(moduleId)` returns a shared immutable copy
of all JSON fields and token definitions, safe after DLL unload. Matching
dual-API descriptors share references by stable module ID and exact JSON;
conflicting descriptors are rejected. `registerInternal` supports built-in
descriptor tests without a DLL. Legacy modules without either optional theme
export succeed with an empty lease. `theme_namespace_tests` covers versions,
multi-node indices, conflicts, compatibility and unload lifetime.

## Animation and global settings

[`ApplicationSettings.hpp`](../src/ui/include/WinJACKNexus/UI/ApplicationSettings.hpp)
is the single source for the 30, 60 and 120 FPS choices. `setFrameRate`
normalizes any other value to 60, persists the choice and emits
`frameRateChanged`. `bindRefreshTimer(QTimer&, QObject*)` configures a precise
timer and updates its interval when the setting changes. Continuous UI
sampling, ballistics and repaint requests belong on such a timer; input
events update state without starting a second repaint loop. The integer
timer interval is an approximation of the selected FPS, not a real-time
display deadline.
`AnimatedWidget::setFrameRate` and `MeterArrayWidget::setFrameRate` update
that application setting. They do not create per-widget frame-rate overrides;
child meters and the array timer follow the same 30, 60 or 120 FPS choice.

The same settings object owns `peakValueRefreshMilliseconds` (8..1000 ms,
default 50) and `peakHoldSeconds` (0..10 s, default 1). Numeric peak readouts
sample at the former interval while their bars animate every display
frame. Peak markers use the latter duration. These preferences are stored in
the application's `QSettings` entry.

`ApplicationSettings` stores the rack fan mode (`RackFanMode::stationary`,
`constant`, or `signal`, default `signal`). The `rackFanMode`,
`rackFanSpeedPercent` and `rackFanWindowSeconds` getters have corresponding
setters and `Changed` signals. Fixed speed is 1–100% (default 50%, 120 RPM
at 100%). The moving window is 0.1–30.0 seconds in tenths (default 2.0).
Changing modes preserves both values. The rack's existing display timer
drives the blades. All views of a device share its motion history.

`ApplicationSettings::rackSoundsEnabled()` defaults to false. The empty
`rackSoundDevice()` endpoint follows Windows. Both settings provide matching
setters and change signals. `UI::rackSoundOutputs()` returns the active render
endpoints with stable IDs and localized names. `UI::playRackSound(RackSound)`
is for accepted user actions on the GUI thread. The worker plays
`powerOn`, `powerOff`, `connectCable` and `disconnectCable` outside the
project graph. It reads the [replaceable WAV files](../sfx/README.md)
on each action and stays silent for missing files and unavailable devices.

`processPriorityClass()` returns the applied Windows process priority class
(default `ABOVE_NORMAL_PRIORITY_CLASS`; also used for invalid saved values).
`setProcessPriorityClass(quint32, QString*)`
accepts Idle, Below Normal, Normal, Above Normal, High and Realtime; it applies
the class immediately, persists it and emits `processPriorityClassChanged`
only on a change. Invalid values, OS failures and silent OS downgrades return
false with an error and preserve the prior setting. Initialization restores
the saved class; if Windows rejects it, the effective class is logged and
saved instead. The main application and standalone scanner initialize this
before starting work. Existing child processes retain their current class.
`Common::configureChildProcessPriority(QProcess&)` reads the global preference
at each launch and sets explicit Windows creation flags, preserving unrelated
flags. JACK's native launch path uses the same preference. This covers VST
hosts (32/64 bit), scanner and isolated probes (including grandchildren),
JACK startup and device discovery. `process_priority_tests` exercises the
public settings interface, persistence, real process creation and the visible
global settings dialog without a JACK server.

[`PaintableWidget`](../src/ui/include/WinJACKNexus/UI/PaintableWidget.hpp)
gates painting by visibility and rendering state. A subclass implements
`paintContent`; `requestRepaint` schedules a repaint when allowed.
[`AnimatedWidget`](../src/ui/include/WinJACKNexus/UI/AnimatedWidget.hpp)
adds a frame counter and a timer bound to the application setting. Override
`advanceFrame` for per-frame state; call `startAnimation` to request continuous
frames and `stopAnimation` to release the timer. Keep audio-thread work out of
paint and timer callbacks; pass snapshots into UI-owned state instead.

## Reusable meter and chart widgets

| Widget | Public contract |
| --- | --- |
| [`MeterWidget` / `PeakMeterWidget` / `MeterArrayWidget`](../src/ui/include/WinJACKNexus/UI/MeterWidget.hpp) | Scalar and multi-channel meters with range, thresholds, marks and channel labels. The array shares one animation timer and follows the application frame rate. `MidiVelocityWidget` specializes the array for 0..127. |
| [`MeterLevelBar`](../src/ui/include/WinJACKNexus/UI/MeterLevelBar.hpp) | Vertical level and peak bar with configurable range, marks, unit and theme. It draws through `Controls::drawMeter`. The `wjnThemeScope` widget property selects scoped v1 color tokens for level zones, border, peak, labels, and ticks; an unset property uses `global`. The meter bridge host sets it to `meter-bridge`. |
| [`FxLevelMeterWidget`](../src/ui/include/WinJACKNexus/UI/FxLevelMeterWidget.hpp) | Input/output effect meter. `setLevels` accepts dB values; its bar, held peak and numeric readout update on the application frame timer. Input/output readouts display −∞ at the silent meter floor. |
| [`HistoryChartWidget`](../src/ui/include/WinJACKNexus/UI/HistoryChartWidget.hpp) / [`HistoryLegendWidget`](../src/ui/include/WinJACKNexus/UI/HistoryLegendWidget.hpp) | Time-series chart and interactive series legend. Curves use the common `CurveStyle` painter. |
| [`MetricReadout`](../src/ui/include/WinJACKNexus/UI/MetricReadout.hpp) / [`MetricStatisticsWidget`](../src/ui/include/WinJACKNexus/UI/MetricStatisticsWidget.hpp) | Numeric measurement presentation and grouped statistics. Set `setPeakValueRefreshEnabled(true)` on peak readouts to sample their numbers at the global peak refresh interval; invalid values clear immediately. |

`MeterWidget`, `MeterLevelBar` and `FxLevelMeterWidget` calculate level and peak
decay from elapsed time between display callbacks. A delayed callback is capped
at 100 ms of visual motion, and a peak begins decaying only after its configured
hold time.

## Host windows and lifetime

[`MixerWindow`](../src/ui/include/WinJACKNexus/UI/MixerWindow.hpp) accepts a
`DigitalMixerState`, a topology commit callback and optional meter, polar
and effect-analysis readers. The callbacks remain valid for the lifetime of
the window. [`AuxSettingsWindow`](../src/ui/include/WinJACKNexus/UI/AuxSettingsWindow.hpp)
edits the source's AUX state in its own top-level window.
Its polar reader runs only while the source AUX master and selected target
send are both enabled. Disabling either switch clears both polar curves
immediately; disabled AUX routes do not return processor polar snapshots.
[`FxSettingsWindow`](../src/ui/include/WinJACKNexus/UI/FxSettingsWindow.hpp)
hosts the mixer FX chain and module-provided editors; a native effect keeps
its own processing and parameter snapshot under the Native Fx API. UI widgets
are created and destroyed on the Qt UI thread. Destroy an effect editor
before unloading the DLL that supplies its code.
The FX window and its header display the fixed title `FX 设置`; `setSourceName`
keeps its existing signature for source updates but does not append the source
name to that title. The channel choices remain centered in the space between
the title controls and preset controls.

The Node module export contract and project JSON envelope are specified in
[`Node-API.md`](../Develop/Node/Node-API.md); the Native Fx lifecycle, snapshots and live
analysis are specified in [`NativeFx-API.md`](../Develop/NativeFx/NativeFx-API.md). Changes to an
exported UI signature or behavior require updating this document and its
call-site tests before the API can be considered frozen.

### FX chain presets

`FxSettingsWindow` saves complete, independent chains under
`<application directory>/fx_chain_presets/*.json`. Save overwrites the selected
preset; Save As (or Save without a selection) asks for a display name and creates
a new UUID-named file. Files use `format=WinJACKNexus.FxChainPreset`, `version=1`,
`name`, `enabled`, and ordered `effects` containing `moduleId`, `enabled`,
`preset`, and `parameters` (including each Native Fx eight-channel snapshot).
Missing modules retain their saved data when a preset is loaded and saved again.
Selecting a preset commits it to the current channel. Refresh rescans the folder
without applying a chain; malformed or unsupported files are omitted with a log
warning. Writes are atomic, and failures leave the previous file intact.

Preset actions use registered `sel-fx` tokens
`control-preset-button-{text,surface,border,hover-surface,hover-border}`,
inheriting the corresponding ordinary button colors. Existing shared
ActionButton, ChoiceField and TextField controls are reused.

The quick access File menu shares project actions with the patchbay File menu
but excludes the close-window action.

### Custom LUFS references and history PNG export

The meter card's Custom reference opens an editor for a name, integrated loudness
(-70..0 LUFS), optional upper target, and maximum true peak (-60..12 dBTP).
Saving creates an atomic, independent JSON file in
`<application directory>/lufs_presets`. Refresh scans that directory and updates
all cards through the application's regular refresh cycle, preserving their
selection. The shared Common helper `MeterCustomLoudnessPresets.hpp` owns the
process-wide catalog; its refresh, lookup, revision and save functions are called
on the GUI thread. Custom IDs survive project reload and drive the actual history
reference lines, including optional lower/upper targets. Files use
`format=WinJACKNexus.LufsPreset`, `version=1`, `id`, `name`,
`targetIntegratedLufs`, optional `alternateTargetHighLufs`, and
`maximumTruePeakDbtp`; invalid or duplicate files are skipped with a log warning.

The history Export action prompts for a PNG filename and atomically writes the
current visible chart (axes, enabled curves and reference lines). Cancel writes
nothing. Sidebar fields, actions, switches and preset refresh controls use the
shared sidebar control height. Preset dropdown popups explicitly theme their
background, text and selection with registered `meter-bridge` tokens
`control-preset-popup-{surface,text,border,selected-surface,selected-text}`.
Custom preset actions use `control-preset-action-{surface,text,border}`.

The tracked `wjn_preset_tests` target verifies both preset editors, actual Native
Fx snapshots and missing-module roundtrips, LUFS file refresh and chart targets,
popup rendering, equal field heights, and PNG writes into a manually selected
subdirectory (plus cancellation). Run `ctest -C Release -R ^preset_tests$` in the
existing build tree. A generated template archive is also imported when present.

The display settings CSV directory remains the real recording root, independent
of the PNG Save As location. Snapshot refresh must not overwrite that field while
it has keyboard focus; the directory command commits on editingFinished.

AUX route lists display the custom source and destination channel names. Cached per-source AUX metadata follows target renames by bus ID; routing and self-route exclusion remain ID based. The accessible description exposes the same route labels drawn in the list.

Mixer strips show their custom names at the top. Bottom CH/AUX/MON/MAIN identity labels are hidden for every strip; internal routing IDs and control colors are retained. These removed labels have no dedicated theme tokens.

Mixer custom name backgrounds and strip outlines use the channel color. Name text switches between `--wjn-theme-mixer-control-name-text-dark` and `--wjn-theme-mixer-control-name-text-light` according to background brightness.

Monitor output is silent when no strip has PFL/AFL selected; enabling MIX alone does not feed monitor output. Mixer meters and faders use reclaimed footer space. AUX route names elide to available width and native Qt tooltips show the full source and target names.

Input and AUX PFL monitor taps sample after input gain and before FX, mute, solo gating and fader processing. AFL continues to sample the post-FX, post-fader path and follows mute. AUX pre-fader send taps retain their existing post-FX behavior.

`AuxSettingsWindow::setChannelMeterReadCallback(std::function<float(bool, std::size_t)>)` supplies each source channel peak independently; `bool` selects pre/post and the index follows L/R/C/LFE/Ls/Rs/Lb/Rb (mono index 0). It takes precedence over the legacy aggregate meter callback. Mixer AUX views use the per-channel provider and display silence when no provider exists rather than copying the strip peak to every channel. Each channel retains independent meter ballistics and peak hold.

Horizontal meter scale labels are centered on their tick coordinates, including minimum and maximum endpoints. Callers should allow 15 px of space beside the track for endpoint labels; this applies to scales above and below the meter.

## Shared standard channel names

Common `StandardChannelNames.hpp` owns the vocabulary L/C/R/Lw/Rw/Ls/Rs/Lrb/Rrb/LFE/Ltf/Rtf/Ltm/Rtm/Ltr/Rtr. `ChannelNames.hpp` supplies Qt labels and meter role names. Vocabulary order is not sample order: existing 5.1/7.1 buffers remain L/R/C/LFE/Ls/Rs[/Lrb/Rrb]; mono is M. Mixer ports, FX selectors, MAIN/AUX/monitor controls, spatial panner labels, Native Fx, adapter ports, VST standard-name ports and probe defaults reuse this source. Adapter audio ports are directly named M or their standard speaker names, replacing capture_N/playback_N. VST standard mode retains in_/out_ prefixes; Native Fx retains in_/out_ prefixes. Existing custom probe names are retained. After changed port names, reconnect affected ports and save the project.

SEL MAIN and SEL AUX per-channel controls render and accept pointer input only for channels present in the current source layout (mono 1, stereo 2, 5.1 6, 7.1 8). Unused rows are hidden, including their knobs, meters, and mute/solo controls.

## Sub Mix

`MixerStripKind::subMix` is a bus with mono/stereo/5.1/7.1 layout, Gain, FX, green fader, M/S and mutually exclusive PFL/AFL. Its MAIN panner and channel trims act on its own output before downstream mixing. `DigitalMixerState::subMixes()` exposes the buses. `setSend(sourceId,send,error)` accepts AUX or Sub Mix targets; Sub Mix sends must be post-fader. `setSubMix(sourceId,targetId,error)` adds an enabled post-fader send (target 0 clears all Sub Mix sends). Multiple enabled Sub Mix sends are supported. `hasSubMix(sourceId)` reports whether any are enabled. Self routing and cycles (including disabled edges and mixed AUX/Sub Mix paths) are rejected transactionally. A Sub Mix cannot send to AUX. MAIN and Monitor have no sends.

Any enabled Sub Mix send suppresses the source's direct MAIN contribution. An AUX with at least one enabled Sub Mix send hides its own output ports; disabling all such sends restores them. Sub Mix outputs remain exposed. Routes and per-send panners are saved by stable ID in the existing sends array; optional version-1 Sub Mix bus fields preserve old project compatibility. Removing a bus removes incoming routes. Reconnect affected ports and save existing projects when AUX output visibility changes.

SEL adds a Sub Mix tab for all strips except MAIN/Monitor. It reuses `AuxSettingsWindow::setSubMixMode(bool)` to show the shared send list, per-send panner and channel controls, with no Pre/Post or bus management buttons and permanently post-fader sampling. Sub Mix SEL has MAIN, FX and Sub Mix tabs without AUX. The detail header includes a categorized strip selector before MAIN. The shared send controls use the existing `aux` theme namespace; the green fader thumb/track/grip, Sub Mix scrollbar and adjustable divider have registered mixer tokens. IN/AUX/Sub Mix use independently scrollable regions with default widths 6:2:2 and two draggable dividers.

## Mixer channel overview

The native “查看大屏” menu contains “通道详情” (the SEL window) and “通道总览”. Overview is a separate window with three equal rows: Inputs, AUX and Sub Mix/Monitor/Master, preserving each category's strip order. Each row has an always-visible independent horizontal scrollbar using the existing mixer track and per-category thumb tokens, and scrolls horizontally and shows compact strips with channel names, a meter with peak hold, SEL and an editable fader. No M/S, routing or FX controls are added. Meter samples, ballistics and frame cadence come from the main mixer refresh; no separate timer is used. Fader and meter colors, channel name colors and SEL colors inherit the existing mixer tokens. Overview category headers use `overview-title-{input,aux,submix}-{surface,text,border}`; outer group cards use `overview-card-{surface,border}`, all in the mixer namespace.

Overview SEL resolves the channel's stable identity, switches the existing SEL window and aligns that strip to the leading edge of its main mixer region. Scroll ranges can extend with trailing space so even the last channel can be first in view. The three regions scroll independently. Compact fader travel reserves thumb clearance below the title and above the value readout. Double-clicking the fader resets to 0 dB; clicking its value opens the shared numeric editor with the main mixer’s -72 to +12 dB range. Numeric edits resolve stable channel identity at commit time. Overview edits commit to the same mixer model and remain synchronized with edits in the main mixer. Closed overview windows can be reopened; removed strips and changed ordering are reconciled during the main refresh.


Overview backgrounds have an independent `mixer-overview` namespace and a separate entry in the theme background editor. The eleven `--wjn-theme-mixer-overview-background-*` tokens mirror the existing image, size, position, repeat, scale, opacity, blur, overlay and component-opacity controls. Their default inheritance is directly from patchbay. Base backgrounds render beneath overview content; overlay backgrounds render above it through the shared input-transparent overlay, while component opacity applies to all three cards. Compact controls continue using mixer tokens.

## Independent mixer views and channel selection

`MixerWindow::openView(View)` opens and returns just the requested top-level view: `mixer=0`, `channelDetails=1`, or `channelOverview=2`. A hidden main mixer remains the shared controller, and closing it does not destroy the detail or overview window. The node owns the controller until explicit window destruction or shutdown. All views continue using the application's refresh cadence and actual mixer model. The quick-access mixer button opens a native Qt menu with exactly 调音台 / 通道详情 / 通道总览; each entry opens that view directly, including when the mixer has never been shown. `TrayController::mixerDetailsAction()` and `mixerOverviewAction()` expose the corresponding actions; availability follows the loaded Digital Mixer node.

The detail header's shared `IconActionButton` precedes MAIN and opens a native categorized menu: Inputs / AUX / Sub Mix / Listen/Master. Subitems use current custom names and stable identity, and are rebuilt when opened to reflect renamed, reordered, added or removed strips. Listen/Master contains MAIN and Monitor. Monitor uses the same detail window with only MAIN and its existing read-only plot and common sidebar. Header icons are vector microphone / send / summing / speaker / headphones artwork for Input / AUX / Sub Mix / MAIN / Monitor respectively. The selector uses `--wjn-theme-sel-main-control-channel-selector-{surface,text,border,accent}` and icons use `--wjn-theme-sel-main-control-header-icon`; all are registered colors.

The overview third row has fixed compact Monitor and MASTER strips on the **right**, outside the Sub Mix horizontal scroll area. Both have the actual fader, level/peak-hold meter and SEL, including double-click reset and manual numeric entry. Their controls inherit the mixer monitor/master tokens. Scrolling Sub Mix leaves these two strips stationary.

MASTER channel details have no input Gain label, knob or numeric readout; Input/AUX/Sub Mix retain their input Gain controls.

## SEL sidebar actions

When a process ThemeCore is installed, patchbay construction preserves the application stylesheet applied from the restored theme. Its legacy light/dark stylesheet is a fallback only when no valid process core exists. Startup sidebar buttons and choice fields therefore use the same selected theme as after a manual theme switch.

Input, AUX and Sub Mix detail sidebars use two rows of three shared-drawn buttons: M / S / MIX and PFL / AFL / FX. MASTER uses two rows of one button: M and FX, with no input Gain, Solo, MIX or listen controls. M toggles explicit mute, S toggles SIP solo, MIX enables routing to MAIN, and PFL/AFL are mutually exclusive listen selections. PFL samples after gain before mute/fader; AFL follows mute/fader. FX enables or bypasses the existing effect chain and synchronizes an open FX editor. Buttons use the same geometry for painting and hit detection; MIX uses the main mixer's `--wjn-theme-mixer-control-button-mix-accent`; `--wjn-theme-sel-main-control-fx-accent` is registered alongside existing M/S/PFL/AFL accents. Changes commit through the mixer model; failed commits restore button state. SEL input/output meter readouts display −∞ at the silent meter floor.

All four SEL strip types have an 音量 knob bound directly to the strip's fader position. Input/AUX/Sub Mix place it beside input Gain (labelled 增益); MASTER has this volume knob alone. Dragging updates the actual fader, main/overview fader edits repaint the same knob, double-click resets to 0 dB, and clicking its dB value opens the shared -72 to +12 dB numeric editor. The bottom knob position is −∞, matching the fader. Switching strips cancels knob dragging and numeric edits resolve the original stable strip identity. The volume knob shares the existing knob palette with Gain and the other SEL knobs, including `--wjn-theme-sel-main-control-knob-indicator-normal` and its global knob inheritance; it has no separate volume color token.

### S2 宿主语言与标准按钮扩展（S2 Release 与实窗验证通过）

宿主初始化与查询/绑定入口见 `HostI18n.hpp` 和 `Docs/I18n-API.md`。`TrayController::initializeFallback()` 在没有系统托盘时建立快捷栏及原生上下文菜单；`setQuickAccessSettingsAction(QAction*)` 仅在无托盘回退模式将宿主全局设置动作接到快捷栏，正常模式保留托盘菜单入口。动作由调用方持有，控制器使用 QPointer。

`Controls::DialogButtonBar::button(StandardButton)` 返回通过共享控件替换的标准按钮；LanguageChange 时同步其 Qt 标准译文。`IconManager::bindThemedIcon(QAbstractButton*, name, size=QSize(20,20))` 将主题文字颜色用于图标遮罩，绑定由按钮持有，调色板/主题属性变化后更新。`IconActionButton` 按实际字体和可用宽度省略显示长文本，完整 text 与无障碍名称保留；省略时 tooltip 保留完整名称及既有说明。

## 通用域文本绑定（S3 Release 与 Windows 调用点验证通过）

`WinJACKNexus/UI/LocalizedText.hpp` 提供内联 `localizedText(domain,key,english,arguments={})` 和 `bindLocalizedText(object,property,domain,key,english,arguments={})`。通过已安装 I18nManager 查询当前域；未安装时使用 English 格式化兜底。绑定立即应用，随后按快照修订刷新；QObject 上下文销毁后自动断开。域/key/property/English/参数均复制，不借用调用方字符缓冲区。绑定仅用于显示属性，不用于用户编辑文本或业务身份。`wjn.i18n.<property>` 与 `wjn.i18nDomain.<property>` 记录 key 和域，供实际调用点验证。动态状态在已有一次绑定中刷新，不能每次状态变化重复注册。


S3 新增 `TrayController::setNodeGuiEntries(entries, displayNames)` 重载，第二个参数是按稳定 entry.id 索引的 `QHash<QString,QString>`。原单参数接口与 TrayNodeGuiEntry 对象布局保持不变，name/category 继续保留原始元数据身份，用于设备方向、分类与排序；displayNames 只用于菜单显示，不覆盖 clientName 用户值。忽略不存在的 id 与空显示值；更新/清空列表会移除旧显示映射。实际模块切换语言时重新提供显示映射；快捷栏缓存签名包括显示值。原生节点动作 data 保存 entry.id；设备菜单重建先销毁旧子菜单与回调。`patchbay_i18n_tests` 在实际 Windows 快捷栏中检查两种重载、原始设备分类、用户名称和回调身份；S1/S2 回归同时通过。

S4 显示契约：Mixer、AUX/Sub Mix、FX 链和 meter 窗口使用当前语言刷新既有显示属性与自绘文字。语言刷新不得提交编辑、调用 setSource、切换声道、加载预设、替换 FX 编辑器或重读测量历史。`HistoryChartWidget` 的悬浮时间说明及 `MetricStatisticsWidget` 的极值说明自动刷新；点、时间游标、曲线可见性、数值、选择和扫描状态保持原值。公共函数签名不变。

S4 长文本契约：共享 `Controls::ChoiceField` 的非编辑显示和 `Controls::TextLabel` 的普通单行显示按实际字体/可用矩形省略，保留原始 `currentText()`/`text()` 及无障碍文本。鼠标提示在截断时提供完整文本，并保留已有帮助内容。普通单行 TextLabel 的最小宽度不由完整长名称撑开布局；富文本、图片、可选择文本与换行标签保持 QLabel 行为。Mixer 自绘名称在最小字体后仍过长时省略，名称区域提示全文。测试使用实际 SEL 的超长用户名称及实际探针的角色下拉框；窗口缩放、切换语言后显示与原始身份分别检查。S4 Release 与系统字体 Windows 实窗 100%/150%/200% 验证通过。

`HistoryLegendWidget` 的条目提示提供完整标签；`MetricStatisticsWidget` 的条目提示提供完整标签、当前数值/单位和按当前语言格式化的极值，即使卡片空间不足也能读到完整内容。文本查询仅发生于 GUI 提示事件，不修改条目或测量值。共享标签/选择框与 Mixer 的用户文本在看似富文本时转义显示，不能把用户名称当成 HTML。

`MeterCsvWriter::Status` 和 `MeterCsvPreviewState` 增加 `MeterCsvStatusKind`、原始详情及丢弃计数，供 GUI 按当前语言生成状态说明；旧 `rotationStatus` 字段保留兼容。写入线程不查询翻译，CSV 表头、数字格式和文件命名保持原协议。`unspecified` 状态仍显示调用方的旧状态文本。该新增数据布局要求本次涉及的 meter 模块与宿主一同重编，不能混用旧二进制。S4 测试源码已覆盖实际窗口、实际探针 DLL、CSV 写入和 PNG 导出；Release 与三档 Windows 实窗通过。

接线盘自绘节点的长标题按现有端口布局宽度省略，使用原有系统/主题字体及字号；完整标题保存在 tooltip，原始工程名称/别名仍保留全文。语言刷新重算显示几何及连线路径，不更新工程模型或重建音频客户端。实窗截图必须包含实际 OpenGL 视口；S3 使用 Windows 窗口表面捕获，不以漏掉加速视口的 QWidget 重绘截图验收画布。

## 自绘文本省略（S5 实施中，尚未 Release/实窗验收）

`Controls::drawElidedText(QPainter&, const QRectF&, const QString&, const QFont&, const QColor&, Qt::Alignment = Qt::AlignCenter)` 保留 `drawText` 的既有合同，新增按传入字体和可用宽度逐行省略的绘制方法。QWidget 的 paintEvent 调用时，以 combinedTransform 映射文字矩形，再除以绘制设备的 devicePixelRatioF，将设备像素转换回鼠标事件使用的控件逻辑坐标；同时保留 world 与 viewport 映射，为截断区域登记原生 tooltip 全文。绘制开始清理上次区域，控件销毁自动清理。QImage 等非 QWidget 绘制只提供省略文本，不创建 tooltip。语言或布局变化应重绘；不缩小字体、不修改语言源/参数/用户名称。八个 Native Fx 已有调用点，三档实窗和完整提示由 S5 调用点测试验收。

`Controls::ClientNameWidget` 的标签、应用按钮及空名称/成功/失败状态查询 `ui/clientName.*`，没有已安装管理器时使用调用点 English。语言通知仅刷新显示，保留名称草稿、选区和最后应用结果，不调用 ApplyHandler。用户编辑清除状态；应用成功时规范化已提交名称，并保留成功状态，直到再次编辑或显式 setClientName。调用点验证位于 `Develop/NativeFx/NativeFxI18nTests.cpp`，当前尚未执行验收。

`drawElidedText` 的已显示全文 tooltip 在语言通知时同步重绘所属 QWidget 并按原命中位置更新；该位置不再有省略区域时关闭提示。只刷新该控件此前显示且仍可见的提示，不在动画每帧重建 tooltip。绘制变换和已打开提示的实际 Windows 调用点验证尚待执行。

S6 shared display update (2026-10-04): `DockPanel` collapse/expand arrow tooltips follow both the installed language and collapsed state (`ui/dock.collapse`, `ui/dock.expand`). No exported signature changed. No manager installed uses complete English. Added call-site checks in `Develop/NativeFx/NativeFxI18nTests.cpp`; compiled only, not rerun under the user’s single module test instruction.

S6 Theme management display update (implementation in progress): the dialog binds labels, buttons and tabs to the `theme` domain. Known background enum labels have translated display text while their CSS/namespace values remain in item data. Language notification refreshes read-only identity and keyed status text separately from background/metadata editing; it does not call the full authoring refresh. Source call-site checks were added to `tests/theme/ThemeManagementTests.cpp`, including independent title expectations and retained drafts/enum selections. Returned diagnostics and open file dialogs now refresh separately from authoring; the necessary Release build and single Windows module run passed (195 checks).

S6 Theme diagnostic display update (implementation in progress): the private `LocalizedThemeMessages.hpp` adapter follows the existing canonical-model/display-copy boundary used by MixerErrors. ThemeCore source, public diagnostic tuple layout, codes, tokens, line numbers and English payloads stay unchanged. Known templates are translated only when presenting a diagnostic/status; named `detail` arguments preserve literal resource paths and token/type identifiers. Unknown diagnostics remain original text. The dialog retains canonical returned errors for language refresh and refreshes only read-only diagnostic text, bounded cursor positions and scroll position. Added call-site source checks cover an actual parser warning, stable snapshot, independent four-language displayed warning expectations and opaque/literal arguments; not compiled or run yet.

S6 package/namespace display extension (implementation in progress): the private display adapter now covers 69 package and 40 namespace templates, including 115 original source occurrences. Both backend source files retain their prior hashes. A recognized diagnostic preceded by a file/module identity is translated with the prefix retained; suffix searching is bounded to eight separators and unknown content remains original. Theme identity/status labels use plain text for literal metadata and diagnostics. Test source adds real invalid archive/UTF-8 descriptor failures, retained canonical payload and empty registry/lease, independent four-language display expectations and wrapper identity preservation; no compilation or runtime result is claimed yet.


S6 Theme file/menu display update (single Windows run passed): ThemeManagementDialog uses
owned Qt file dialogs for theme/font/image import and theme export. Open titles
and filters follow language changes while filename text, cursor, selection and
directory are retained. ThemeCatalog::createMenu's reportError callback supplies
the localized display copy of recognized project errors; direct Catalog methods
and diagnostics() retain canonical strings. No exported signatures or diagnostic
layouts changed. Fixture call-site checks cover live file refresh/cancellation
and actual menu failures; Release and the single Windows run passed. Translation
review and final S0 reconciliation remain pending.

S6 supplemental display contract (2026-10-04): Meter settings role choices keep the original speaker role in item data and dispatch `currentData()`. The canonical `未分配` role displays `meterbridge/settings.unassigned`; hot language updates block signals and retain selection. Mixer polar legends reuse `mixer/label.input` and `label.output`. JACK port registration/mapping, AUX cycle and invalid FX sample-rate failures are adapted at the GUI boundary without rewriting model errors. Missing Native Fx notices format `warning.unavailableEffect` from original module IDs supplied by the internal EffectGraph, use plain text, and bind title/body to the current language; canonical warning deduplication and persisted IDs remain unchanged. Call-site checks in `Develop/MixerMeterI18nTests.cpp` were extended for role data/dispatch and error mappings. These supplemental checks are compiled only: the module has already run once, so new behavior is not claimed as runtime verified.

## Node SDK v3 单节点迁移

Node 模块的必需发现/工厂入口和可选 Node 主题、语言描述符均不再接收类型索引；数量入口已删除。主题与语言描述符入口版本均为 2，JSON/Theme Token/主机语言服务仍遵守原 v1 数据契约。`ThemeNamespaceRegistry::registerNodeModule` 每个 DLL 只注册一个描述符。`I18nManager::registerLibrary(..., Extension::node, index, ...)` 的共享注册接口仅允许保留参数值 0；非零拒绝，Native Fx 的独立元数据索引不变。宿主在变更后的入口调用前检查 Node v3。详见 [Node SDK](../Develop/Node/Node-API.md)。

## MidiSynthWindow 资源激活契约（公开仓库前 S1，2026-10-11）

资源列表仅浏览目录，不触发完整 SF2/SFZ 引擎加载；导入后显示“未加载”。通过既有 `synth-prefer` 操作明确激活资源，绑定提交 `preferred` 稳定 ID。该 ID 现在表示唯一激活资源，空 ID 表示无激活资源，不再按目录顺序回退。重复激活 ready 资源不重载；失败资源可重试。切换先停止旧资源并由工作线程释放，再准备新资源；失败保持静音。`MidiSynthBindings::edit` 的既有 bool 参数保留签名兼容，不能要求加载失败恢复旧引擎。删除当前目录项清空激活 ID，关闭编辑窗口仍保持处理。新增 `ResourceState::unloaded` 表示未准备的目录项；读取预置仅针对激活资源。

## 节点能力显示契约（公开仓库前 S3，2026-10-11）

节点库及搜索、原生添加菜单按当前图过滤 Node v4 能力：主图只显示 JACK_NODE，子图只显示 VIRT_NODE。侧栏使用既有 Qt tooltip 在鼠标附近展示主图 JACK 节点、子图虚拟节点、自带 GUI 三项是/否；标签和值均来自 patchbay i18n 域，随语言切换更新。不创建窗口来探测 GUI 能力。无 WJN_NODE_HAS_GUI 的模块禁用既有自定义 GUI 按钮及原生菜单项，设置编辑器不等同于自定义 GUI。退出编辑器前解除其语言通知，防止子控件释放语言租约时访问销毁中的树模型；音频实例仍由节点生命周期管理。

## Classic Mixer shared console API (2026-10-18)

`ConsoleControls.hpp` adds `Controls::ConsoleKnob(scope, NumericControlSpec, logarithmic=false, parent=nullptr)`, `ConsoleFader(scope, role, channels, parent=nullptr)` and `ConsoleSeparator(scope,parent=nullptr)`. They own drag/wheel/keyboard interaction, exact numeric entry, reset and shared Controls painting; module windows compose them instead of implementing private controls. Knob specifications require a finite increasing range, with positive minimum for logarithmic frequency controls. `ConsoleKnob::setPanMode(bool)` selects the existing shared drawPanKnob painter for a linear -1..1 specification. Pan readouts use L/R plus rounded integer percent, with C0% at center (for example L100%, L50%, R100%); unit text is ignored in pan mode. Its numeric editor accepts signed -100..100 percent and converts commits back to -1..1. setValue/value/onChanged retain normalized values; enabling the display mode does not submit a parameter change. Faders follow the console mapping (+12 to -72 dB, bottom true silence), show one or two -72..+12 dBFS meters, and have independent input/master/monitor theme roles. `setValue` updates without submitting; `onChanged` owns user commits. `setLevels(peaks,elapsedSeconds,holdSeconds)` advances common MeterBallistics; `displayedLevelDb(channel=0)` exposes the displayed smoothed measurement. No control owns a timer. `bindConsoleTheme(root,scope)` applies module/shared palettes and follows theme changes.

`ClassicMixerWindow.hpp` exports `ClassicMixerWindow(state, Commit, MeterReader)`, `setState`, `setClientName`, and `chooseLayout(State&,parent=nullptr)`. Commit returns success with optional diagnostic output; MeterReader returns fixed-size real measurement snapshots. Its layout is fixed for a window lifetime. All strips share row slots and fader geometry, input strips scroll horizontally, and Master/Monitor stay fixed. Functional sections reuse GroupPanel cards, channel-name fields center their text, and routing/listen/mute/solo buttons occupy the space to the right of the fader meters; the EQ toggle remains inside the EQ card. `chooseLayout` remains available as a legacy public helper using the original `classicMixer` domain; the three fixed-layout node DLLs do not call it. The shared console now binds its content and diagnostic display to `classicMixer{state.layout}` (8, 16 or 24), matching the owning DLL catalog. The constructor signature and shared theme token scope remain unchanged. The standalone window owns the one visible-view refresh timer, bound to application FPS, stopping paint sampling while hidden. Closing it leaves the caller's DSP instance alive. Four-language bindings preserve editor drafts and user identities. No Qt offscreen path exists.

Control Deck shared control additions (2026-10-20):

- `ConsoleKnob::setRange(double minimum, double maximum)` returns false for non-finite or non-increasing ranges, or non-positive logarithmic minima. It preserves the current value when in range and clamps value/default on a valid range change, without submitting an onChanged callback.
- `ConsoleKnob::setMinimumIsSilence(bool)` controls the existing -72 dB floor readout convention. Existing callers keep the silence convention by default; Control Deck gain knobs set false so every finite range endpoint is displayed as a finite dB value.
- `FxLevelMeterWidget::setSingleChannel(bool, const QString &label = {})` displays one input-level row with its peak, readout and -72..+12 scale, using the caller's localized label. Default two-row behavior is unchanged. The option uses QObject properties and does not alter the widget's object layout. Timers still follow application FPS.
- The former Signal Switch panel is now Control Deck (`control_deck.dll`); borrowed quick-access menu functions and stable project keys retain their existing API names. Their ownership and lifecycle rules are unchanged.

- `FxLevelMeterWidget::setVertical(bool)` selects bottom-to-top -72..+12 dBFS display in single-channel mode; false retains the horizontal scale. Default two-row meters remain horizontal. Control Deck persists this option per meter node.

- `FxLevelMeterWidget::setSurfaceVisible(bool)` controls only its outer rectangular surface (visible by default); the meter bars, ticks and readout remain. Control Deck disables that surface and lets the card show through.

### Digital Mixer 1.0.1: MAIN 分控与发送采样点

通道处理顺序为：输入 → 输入增益 → FX → Pre 采样点 → MAIN 分控电平、声道 Mute/Solo → 通道总推子及整体 Mute/Solo → Post 采样点。MAIN 分控保持原声道布局，作用于 Input、AUX 和 Sub Mix 的 Post 路径；Pre 不受这些分控影响。AUX 发送仍有独立的 Pan、分控及开关。

普通通道 MAIN Pan 保留在 Post 到 Master 的独立分支中，不作用于 AUX Post；Sub Mix 保留原有的同布局输出 Pan。分控增益在 Master 汇总时不会再次叠加。MIX 仅控制是否汇入 Master，不影响 AUX Pre/Post。通道整体 Mute、Solo 和 AUX 开关继续按原有发送门控规则工作。

`AuxSettingsWindow` 的经典 Pan 模式支持分控旋钮独立及联动拖动；空间参数仍仅在空间 Pan 模式下可调。公开函数签名及工程序列化格式不变。对应回归为 `mixer_main_post_tests` 和 `mixer_classic_pan_drag_tests`；后者必须使用 Windows 实窗及系统字体。

### Broadcast Sender composition (S4)

The independent node window composes existing DragTreeWidget (outward dragging disabled), GroupPanel/ScrollField, TextField/ChoiceField/checkable ActionButton, ConsoleKnob and one vertical single-channel FxLevelMeterWidget per stream. There is no new exported shared-control signature or private visual stylesheet. bindMidiToolsTheme uses existing global tokens and passive surfaces; global FPS controls the visible window refresh and shared meter animations. The hidden view stops sampling while node processing continues. Category moves/names/layout edits commit a validated model transaction; deleting a nonempty category asks the user to move/delete its contents first.

Saving server settings updates the process-global service and all windows, stops publishing, and requires explicit Start to resume. A blank token field keeps the saved Credential Manager entry; a supplied token replaces it and is cleared from the editor after successful save. Listening URL copy uses stable publisher/stream/channel/format parameters, with no credential. Displayed UDP counters are sender-side OS-accepted counts; control RTT is not audio latency or server reception evidence.

Production-DLL Windows tests passed 95 checks with 3 top-level shows, Microsoft YaHei UI system font, DPI 96 and scale 1.00. Tests covered Chinese glyph fallback, actual window exposure/capture, four-language and theme changes, controls, model identities and isolated global configuration synchronization. Human visual/listening acceptance remains skipped by user instruction; actual JACK is not initialized by these tests.

- `FxLevelMeterWidget::setReadoutBelow(bool)` (default false) reserves a separate centered readout below a vertical single-channel bar. Horizontal/two-row meters retain existing rendering. This option uses an object property and adds no instance fields. Broadcast strips opt in with a 64 px meter; zero peak is passed as negative infinity and clamped to the existing -72 dB floor, whose readout is `−∞`. Call-site regression: `Develop/Broadcast/GuiTests.cpp`.

- `FxLevelMeterWidget::setReadoutOutside(bool)` (default false) reserves a right-hand readout beside horizontal bars and a bottom readout below vertical single-channel bars. Opt-in only; existing callers retain their layout. Control Deck mono/stereo/5.1/7.1 meters use it per channel and keep the existing orientation setting. Endpoint keeps its existing layout: `peak` points to one atomic for the legacy peak domain, or a contiguous 2/6/8-atomic array for `signalSwitch.peak-stereo`, `signalSwitch.peak-5-1`, `signalSwitch.peak-7-1`. Call-site regression: `src/control_deck/PeakTests.cpp`.

### Control Deck 公共分析控件（2026-11-07）

`<WinJACKNexus/UI/AudioAnalysisWidget.hpp>` 导出 `AudioAnalysisWidget(std::shared_ptr<Common::AnalysisCapture>, QWidget* parent=nullptr, const QString& domain="ui")`。使用 PImpl，公开 `rmsLevels()`、`dominantFrequency(unsigned)`、`loudnessSnapshot()`。普通分析控件是其 capture 的唯一消费者；响度控件只读取后台快照，不消费队列。响度数字模式组合现有公共 `MetricReadout`，引用 Meterbridge 指标强调色 Token；没有复制其绘制实现。控件隐藏时停止 UI 定时器，后台响度与 CSV 不停止。刷新遵守应用 FPS。设置由拥有者的右键菜单提供，控件表面不含设置下拉框或按钮。

公共 common `ControlDeckAnalysis.hpp` 提供固定 1/2/6/8 声道的有界采集、RMS、Hann FFT 和声道功率平均。绘图支持示波器、声谱图、声道能量极坐标、频谱直方图、频谱曲线及综合响度。主题使用 `analysis-channel-1..8`、`analysis-spectrum-floor/mid/hot` 和 `analysis-reference-target/upper/peak`，默认值及注册表属于公共主题系统。开发规则见 [组件开发指南](ControlDeck/组件开发指南.md)，实际模块回调与调用点测试位于 `src/control_deck/AnalysisTests.cpp`。

Control Deck 数字卡片及多声道分区排列支持默认垂直、水平和自定义行列。`AnalysisCapture` 的 `verticalArrangement`、`layoutRows`、`layoutColumns` 由控制线程写入，绘图线程读取；自定义尺寸为零时使用方向，非零时按行列布局并在容量不足时扩展行数。节点 JSON 对应 `analysisVerticalArrangement`、`analysisLayoutRows`、`analysisLayoutColumns`，旧状态缺省为垂直排列。响度电平模式始终为单排垂直表条。

频谱曲线另支持 `AnalysisCapture::overlay`，节点 JSON 为 `analysisOverlay`，缺省 false。彩色叠加模式按声道独立功率曲线绘制并显示匹配图例，继续复用 `analysis-channel-1..8`；综合功率模式和分声道模式保持独立。

公共分析控件为分声道图表绘制独立卡片，复用 drawSurface 和全局 surface-raised/border-normal/声道色 Token。频谱两轴为频率与 dBFS，声谱两轴为相对时间与频率。横纵轴依据字体度量和各分区尺寸独立自动隐藏/恢复。声谱每512样本写入历史列，时间刻度依照采样率而非 UI 刷新频率。

声谱图 Custom 色板使用 analysis-spectrum-violet/cyan/green/red，与既有 floor/mid/hot 一起组成七个色阶；新增项在主题注册表和默认 CSS 中统一声明。新建分析图表默认 separate=false、overlay=false，保存的模式按工程恢复。

声谱图右键光谱预设为 Rainbow（默认）、Fire、Blue Cyan、Grayscale、Custom。前四个使用 common/SpectrogramPalette.hpp 中的固定 LUT 数据，不读取主题光谱颜色；只有 Custom 从公共主题色阶构造 LUT。预设序号 0–4 保存为节点 JSON 的 spectrogramPalette，旧工程缺省为 Rainbow。切换色板清空旧光谱历史，避免混用颜色。坐标、文字和卡片仍由常规 UI 主题控制。

声谱图右侧显示共享的强度色带和 与电平表相同的 −72/−48/−24/−12/0/+12 dBFS 刻度，低能量在下、高能量在上；色带随所选光谱预设实时变化，多声道分区共用该强度标尺。空间不足时隐藏色带以保留图形，横纵坐标轴仍各自独立判断是否显示。

声谱强度标尺范围为 −72 至 +12 dBFS，复用公共 drawMeterScale；颜色只在 −72 至 0 dBFS 变化，0 dBFS 及以上一律使用所选色带最高点。common 的 spectrogramColorAmount 统一执行该饱和映射。

声谱图标题旁在强度超过 0 dBFS 时显示“超限 +X.X dB”，默认红色，使用公共 Token analysis-overload-text；恢复正常后自动隐藏。超限数值按当前显示模式的最高频谱格计算：综合模式先按声道功率平均，分声道模式取各声道最高值。公共 AudioAnalysisWidget::overloadDb() 提供这一实时只读值，common analysisOverloadDb 复用相同聚合算法。

## 极坐标填充能量轮廓

极坐标图的右键“显示模式”提供“声道射线”（默认，兼容旧工程）和“填充能量轮廓”。新模式复用 common/MixerPolarCurve 的功率域插值与时间平滑，以及公共 UI 的 drawPolarCurve；显示半透明闭合空间能量轮廓、固定声道方位圆点及标签。半径沿用 −72 至 +12 dBFS，虚线环标记 0 dBFS；无信号时轮廓回到中心，不归一化放大微弱信号。单声道、立体声、5.1、7.1 均支持，模式保存在既有 analysisOverlay 字段（极坐标下 true 表示填充轮廓），缺省 false 保持射线模式。

5.1/7.1 的 LFE 在中心另绘不同颜色的圆形强度轮廓，半径按 LFE 自身 RMS 映射；不参与空间轮廓插值，不赋予方位。LFE 静音时强度圈收至中心，保留中心标记及 LFE 标签。主题 Token 为全局 analysis-polar-stroke（空间轮廓/方位点）、analysis-polar-fill（含透明度的填充色）、analysis-polar-lfe-stroke（独立 LFE 圈/标记）。颜色、网格和文字均来自公共主题系统。

## 公共外观与分段电平表

`UI::Controls` 的外观选项适用于公共控件、组合控件、共享绘图函数和表头、列表项等内部绘制。未指定时沿用数字扁平外观和连续电平表。子控件沿父链查找最近的显式设置，到所属顶层窗口为止。独立编辑器和 Qt 原生菜单不会继承机架样式。

| 接口 | 用法 |
| --- | --- |
| `setAppearance(QWidget *, Appearance)`、`appearance(const QWidget *)` | `hardware` 为拟物，`digital` 为数字扁平，`inherit` 清除本级设置。查询返回当前生效的外观。 |
| `setMeterDisplay(QWidget *, MeterDisplay)`、`meterDisplay(const QWidget *)` | 可单独指定 `segmented` 或 `continuous`，也可用 `inherit` 恢复继承。没有显式表型时，拟物使用分段 LED，数字扁平使用连续表。 |
| `PaintAppearance(QPainter &, const QWidget *)` | 给缓存图层的画笔绑定所属控件的有效设置，作用域结束时恢复。直接绘制 QWidget 时自动读取所属控件。 |
| `PaintAppearance(QPainter &, Appearance, MeterDisplay = MeterDisplay::inherit)` | 仅对当前画笔显式选择外观和可选表型。可嵌套，`appearanceFor`、`meterDisplayFor` 读取画笔当前值。 |
| `drawDisplayFinish(QPainter &, const QRectF &, qreal radius = 0)` | 在已有读数或图表上绘制玻璃反光和内边框，数字扁平模式直接返回。 |

```cpp
namespace C = WinJACKNexus::UI::Controls;
C::setAppearance(panel, C::Appearance::hardware);
C::setMeterDisplay(channelMeter, C::MeterDisplay::continuous);
C::setAppearance(nameEditor, C::Appearance::digital);
```

切换外观只更新绘制。旋钮归一化范围、推子刻度、数据源、原有参数回调和控件命中区不变。分段表按现有 `MeterStyle` 的方向、量程、起点和分区计算各格，保留峰值线、标签和刻度。自绘组件使用公共画笔函数，主题扩展位于 `--wjn-theme-controls-`，定义见 [controls.css](../themes/template/host/controls.css)。

机架使用 `ApplicationSettings::rackAppearance()`、`setRackAppearance(RackAppearance)` 和 `rackAppearanceChanged`。设置键 `rackAppearance` 的值为 `hardware` 或 `digital`，空值和未知值使用 `hardware`。只在机架窗口根节点设置公共外观。平面背板使用 `PowerButton`，没有风扇、通风孔、直流插头和估算铭牌。风扇设置保留，接线路由和插头角度继续共用。

## 机架面板与参数读数

接线盘主题命名空间 `--wjn-theme-module-winjacknexus-patchbay-` 的 `rack-ext-connected` 和 `rack-ext-disconnected` 是背面 EXT 指示灯的两个颜色项，分别默认引用同一命名空间的 `rack-success` 和 `rack-danger`。旧主题可直接继承。父子机架按同一外侧连接绘制。机架通过公共 `drawMarker` 应用当前外观，线缆悬停淡化复用 `rack-cable-unselected-opacity`。

`ApplicationSettings::rackOpenInTabs() const noexcept` 返回所有子图共用的机架打开方式。`setRackOpenInTabs(bool)` 将偏好写入 `rackOpenMode`，值为 `tab` 或 `window`，变化时发出 `rackOpenInTabsChanged(bool)`。默认及未知值使用标签页。机架视图按完整子图路径复用，偏好只影响新开的视图。独立窗口和公共 `TabField` 内的页面分别保留正反面及滚动位置。

公共 `UI::Controls::RackStyle` 提供两项绘制方法，调用后恢复画笔状态。

- `drawSegmentNumber(QPainter &, const QRectF &, const QString &, const QColor &) const` 在给定范围等比绘制七段数字，支持小数点、减号和空格，无需安装字体。
- `drawLoadDisplay(QPainter &, const QRectF &, const QString &label, std::span<const float> history, const QColor &color, bool physical) const` 接收从旧到新的百分比数据，末项为当前值。拟物外观使用段码和条形指示，数字外观使用圆环和最近 60 秒的曲线。每个位置对应一秒，负数或非有限值表示缺测，曲线在缺测处断开。

`UI::Controls::RackStyle` 从当前公共主题快照解析机架颜色、间距、线缆和插头尺寸，`icon` 提供矢量图标，`apply` 绑定公共按钮颜色。主题切换后重建样式与图标。机架窗口复用 `AnimatedWidget` 的帧率和可见性控制，使用 `ScrollBarField`、`ConsoleKnob`、`ToggleField`、`ChoiceField` 和 `IconActionButton`。

公共控件 `Controls::PowerButton(const PowerButtonStyle &, QWidget *)` 继承 `IconActionButton`。通过 `setPowerStyle` 传入主题中的面板、边框、开启、关闭、文字五种颜色。按键和鼠标切换或外部 `setChecked` 均同步矢量图标，屏蔽信号时同样生效。回读只需 `setChecked`，业务写入可绑定 `clicked`。自绘缩放画布使用 `Controls::drawPowerButton(painter, bounds, on, style)`，调用方保留命中、滚动、裁剪与业务提交。数字调音台将两种接口分别用于 FX 链和模块、AUX 总发送及各 AUX/Submix 发送。调用方提供可访问名称与本地化提示。

`RackStyle::powerButton(QWidget *parent) const` 将机架主题应用到公共 `PowerButton`，由父窗口持有。效果器总开关把旁路值反转为启用状态，普通布尔映射保留原值，分线器开关按组工作。

`RackStyle::rockerButton(QWidget *parent) const` 返回可勾选的公共 `IconActionButton`，自绘凹槽、船型开关和状态灯。调用方通过 `clicked` 发出意图，通过 `setChecked` 回读实际状态；禁用时指示灯熄灭。外观使用 `rack-rocker-*` 和 `rack-pilot-*` 主题色。`RackStyle::drawDcPlug(QPainter &, QPointF center) const` 以直流插孔中心为原点，使用 `rack-dc-*` 绘制最右端的内嵌插座、横向弯头、防折环纹与右侧渐隐线缆。`RackStyle::dcWidth` 为标题栏预留插座和线缆宽度。铭牌沿用 `rack-power-*`。

`ConsoleKnob` 可选动态属性 `wjn.formattedReadout` 用于显示控制器回读文本。设置 `wjn.normalizedStep` 后，按键和滚轮依据归一化步长调整。未指定时沿用已有格式与步长。用 `setValue` 更新显示不触发 `onChanged`。

机架内的经典调音台使用 `ConsoleFader`，将 `wjn.hideMeterScale` 设为 `true` 会省略电平刻度并保留推子数值、峰值保持和各声道表。未设置时仍绘制完整刻度。

### SplitterPanel

`UI::Controls::SplitterPanel` 是音频及 MIDI 分线器共用的独立面板。Read 返回当前配置，Change 提交新配置并返回结果，Meter 依端口描述顺序返回峰值或活动状态，负值表示没有新读数。Edges 按永久端口 ID 查询连接，先列出删除的端口与跳线再提交。机架复用 configure、groupSwitch 和 drawChannel。音频多声道纵表按组排列，MIDI 使用活动灯。 分支开关 `groupSwitch` 返回可选中的 `IconActionButton *`，以自绘电源符号和组号呈现。点击时提交一次，拒绝后回滚状态。调用 `setChecked` 仅更新电源图标、提示和可访问说明，不回写节点。

`AudioAnalysisWidget` 的多个可见窗口共享同一 AnalysisCapture 的界面侧分析历史和读游标，各自按全局帧率绘制。响度沿用现有快照。不要创建第二个音频采集节点或在窗口内独立消费实时队列。

### 机架快捷入口与节点图

`TrayController::setQuickAccessRackMenu(QMenu *)` 把接线盘拥有的原生机架菜单绑定到当前和随后创建的快捷栏。传入空指针或销毁菜单会撤销绑定。标题、可访问名称与菜单语言同步。机架按钮跟随菜单动作可见性，在没有机架时隐藏。VST 和系统设备按钮仅在有可用条目时显示。菜单在显示时重新读取工程机柜，按父子顺序显示层级、编号与路径，依据完整 context 定位对应的标签页或窗口。

接线盘使用现有 TabField 保存画布，隐藏页签，用 ActionButton 和原生子菜单显示单行的 `主图/父机架/子机架` 面包屑。路径按 context 构造，不能按显示名称或斜线切分。机架「节点图」恢复同一接线盘窗口并切到目标画布。定位节点时额外选中并滚到该节点，当前画布负责搜索、缩放与属性。

纯文本 `ActionButton` 设为 `setFlat(true)` 时省去底板和边框，保留主题文字、选中色及焦点下划线。默认模式和带图标的按钮沿用已有绘制。

为机架中的示波器、声谱图、极坐标能量、柱状频谱、曲线频谱和响度表组设置 `wjn.rackDisplay = true`，使用统一彩屏底色、边框及网格。分析数据和线条配色与原控件共用。独立控制面板不设置该属性。

在机架上显示响度表组时，给 `AudioAnalysisWidget` 设置 `wjn.inlineLoudness = true`。LCD 使用同一份 `MeterSnapshot`、节点勾选的指标和响度预设。屏幕顶部保留预设名和小号参考值，彩色电平条、数值和单位在屏内按宽度排版。控制面板的数字或条形、行列和方向只影响控制面板。机架外壳与 LCD 的颜色使用 `RackStyle` 的 `rack-lcd-*`，指标颜色沿用表桥各数据系列的主题色。

全局设置在 `Controls::GroupPanel` 上设置 `wjn.insetGroupTitle = true`，使标题和标签共享分组面板底色。其他调用方默认保留跨边框标题。
