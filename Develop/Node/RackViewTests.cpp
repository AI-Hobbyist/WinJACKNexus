// SPDX-License-Identifier: AGPL-3.0-only
// This executable uses the production patchbay host with the JACK observer
// disabled. The DSP schedule, node DLLs, widgets and Windows HWNDs are real.
#include "../../src/patchbay/mod/src/Library.cpp"
#include <mod_patchbay/RackCable.hpp>
#include <mod_patchbay/RackParameterModel.hpp>
#include <mod_patchbay/ProjectStateCodec.hpp>
#include <mod_patchbay/RackGeometry.hpp>
#include <WinJACKNexus/UI/HostI18n.hpp>
#include <WinJACKNexus/UI/ConsoleControls.hpp>
#include <WinJACKNexus/UI/RackStyle.hpp>
#include <WinJACKNexus/UI/MixerWindow.hpp>
#include <WinJACKNexus/UI/AuxSettingsWindow.hpp>
#include <WinJACKNexus/UI/ThemeCore.hpp>
#include <WinJACKNexus/Common/DigitalMixerProcessor.hpp>
#include "WindowShowCounter.hpp"
#include <QTest>
#include <QHelpEvent>
#include <QToolTip>
#include <WinJACKNexus/UI/ApplicationSettings.hpp>
#include <QPainter>
#include <chrono>
#include <numbers>
#include <thread>
#include <psapi.h>
#include <WinJACKNexus/UI/RackSounds.hpp>
#include <QLoggingCategory>
#include <QMutex>
#include <QSaveFile>
#include <mmdeviceapi.h>
#include <audiopolicy.h>
#include <endpointvolume.h>
#include <wrl/client.h>
// The Windows RPC headers define "small" as a macro.
#ifdef small
#undef small
#endif
#include <WinJACKNexus/Common/MeterProbeRegistry.hpp>
#include <WinJACKNexus/Common/MeterLogDirectory.hpp>
#include <WinJACKNexus/Meter/LiveMeterDataProvider.hpp>
#include "Sound.hpp"
#include <QScrollArea>
#include <QDataStream>
#include <WinJACKNexus/UI/AudioAnalysisWidget.hpp>
#include <TlHelp32.h>
#include <QTableWidget>
#include <QLabel>
#include <QFileDialog>
#include <set>
#include <QFontDatabase>
#include <QTemporaryDir>
#include <QScreen>
#include <QWindow>
#include <QGraphicsItem>
#include <QContextMenuEvent>
#include <QMessageBox>
#include <QThread>
#include <cstdio>
#include <cstdlib>

namespace
{
using namespace WinJACKNexus;
using Id = std::string;
using Endpoint = Rack::Endpoint;
using Graph = Patchbay::VirtualGraph;

static int checks = 0;
void expect(bool result, const char *what)
{
    ++checks;
    if (!result)
    {
        std::fprintf(stderr, "FAIL %d %s\n", checks, what);
        std::fflush(stderr);
        std::exit(2);
    }
}

void report(const QString &text)
{
    std::printf("%s\n", text.toUtf8().constData());
    std::fflush(stdout);
}

void settle(int ms = 80)
{
    QTest::qWait(ms);
    QCoreApplication::processEvents();
}

class DialogGuard final : public QObject
{
    bool eventFilter(QObject *object, QEvent *event) override
    {
        if (event->type() == QEvent::Show)
            if (auto *box = qobject_cast<QMessageBox *>(object))
            {
                report("Unexpected dialog: " + box->text());
                QTimer::singleShot(0, box, &QDialog::reject);
            }
        return false;
    }
};

struct RackViewChecks
{
    PatchbayNode &host;
    QDir images;
    QWidget *window{};
    QTreeWidget *tree{};
    QTabWidget *tabs{};
    PatchbayCanvas *main{};
    Rack::Session *session{};
    Rack::RackWindow *rack{};
    PatchbayCanvas *root{}, *voice{}, *space{};
    Id comp, split, sum, eq, reverb;
    QTimer sampleClock;
    uint64_t position{};

    RackViewChecks(PatchbayNode &node, QDir dir) : host(node), images(dir)
    {
        window = node.window_.data();
        expect(window && window->isVisible() && node.offline_ && !node.jackObserver_.isOpen(),
               "offline host window without a JACK connection");
        tree = window->findChild<QTreeWidget *>("patchbay.nodeTree");
        main = canvas("main");
        tabs = window->findChild<QTabWidget *>();
        for (auto *object : window->children())
            if (auto *instance = dynamic_cast<Rack::Session *>(object))
                session = instance;
        expect(main && tree && session && tabs && tabs->indexOf(main) >= 0, "patchbay controls and session");
    }
    PatchbayCanvas *canvas(const Id &id)
    {
        for (auto *graph : window->findChildren<PatchbayCanvas *>())
            if (graph->sceneContext().id == id)
                return graph;
        return nullptr;
    }
    void showGraph(PatchbayCanvas *graph)
    {
        tabs->setCurrentWidget(graph);
        expect(tabs->currentWidget() == graph, "target graph selected");
        settle(25);
    }
    PatchbayCanvas *addCabinet(PatchbayCanvas *parent, QString name)
    {
        const auto id = parent->addSubGraph(name, {});
        auto *child = canvas(parent->sceneContext().id + "/" + id);
        expect(!id.empty() && child, "new child graph owns a rack cabinet");
        return child;
    }
    Id insert(PatchbayCanvas *owner, const QString &module)
    {
        showGraph(owner);
        const auto count = host.loadedModuleNodes_.size();
        bool found = false;
        for (QTreeWidgetItemIterator it(tree); *it; ++it)
        {
            const auto path = (*it)->data(0, Qt::UserRole).toString();
            if (QFileInfo(path).completeBaseName() != module)
                continue;
            expect(!(*it)->isHidden(), "requested node visible in node library");
            found = true;
            tree->itemDoubleClicked(*it, 0);
            break;
        }
        settle(30);
        report("LIBRARY " + module + " visible=" + QString::number(found) +
               " count=" + QString::number(host.loadedModuleNodes_.size()));
        expect(found && host.loadedModuleNodes_.size() == count + 1, "select module from virtual library");
        const auto &node = host.loadedModuleNodes_.back();
        expect(node->isVirtual() && node->contextId() == owner->sceneContext().id, "one virtual instance");
        return node->clientId();
    }
    static Id boundary(PatchbayCanvas *owner, const char *type, int index)
    {
        for (const auto &port : owner->interfaceNodes())
            if (port.type == type && index-- == 0)
                return port.portId;
        expect(false, "interface present");
        return {};
    }
    static Id port(PatchbayCanvas *owner, const Id &client, bool output, int ordinal)
    {
        for (const auto &p : owner->snapshot().ports)
            if (p.clientId == client && (p.direction == Patchbay::Core::Direction::output) == output &&
                ordinal-- == 0)
                return p.id;
        expect(false, "published device port present");
        return {};
    }
    static Endpoint endpoint(PatchbayCanvas *owner, const Id &port)
    {
        return {owner->sceneContext().id, port};
    }
    void wire(PatchbayCanvas *owner, const Id &from, const Id &to)
    {
        if (!owner->editConnection(from, to, true))
        {
            report("Rejected route: " + QString::fromStdString(from + " -> " + to));
            expect(false, "actual graph accepts cable command");
        }
    }
    Graph &graph()
    {
        return host.subGraphPorts_->at(root->sceneContext().id)->graph;
    }
    void audio()
    {
        auto &dsp = graph();
        constexpr uint32_t frames = 256;
        expect(dsp.begin(frames), "real audio block accepted");
        for (int ch = 0; ch < 8; ++ch)
        {
            const auto input = boundary(root, "audio_in", ch);
            auto *buffer = dsp.audio(dsp.slot(input));
            expect(buffer != nullptr, "boundary has audio buffer");
            for (uint32_t i = 0; i < frames; ++i)
                buffer[i] = float((0.82 - 0.082 * ch) * std::sin((position + i) * (0.042 + ch * 0.002)));
        }
        dsp.process(frames, position);
        position += frames;
    }
    QImage capture(QWidget *widget, const QString &name)
    {
        settle(70);
        auto *frame = widget->window();
        const auto handle = frame->winId();
        expect(widget->isVisible() && frame->windowHandle() && frame->windowHandle()->isExposed() &&
                   IsWindowVisible(reinterpret_cast<HWND>(handle)),
               "visible Windows HWND exposed");
        const auto screen = widget->screen();
        const QRect screenRect(widget->mapToGlobal(QPoint()), widget->size());
        expect(screen && screen->geometry().contains(screenRect), "whole client area on physical screen");
        // Windows menu windows can use a layered surface with an empty HWND bitmap.
        // Capture just the visible menu rectangle from the composited desktop.
        const auto offset = widget->mapTo(frame, QPoint());
        const auto image = qobject_cast<QMenu *>(widget)
                               ? screen->grabWindow(0, screenRect.x() - screen->geometry().x(),
                                                    screenRect.y() - screen->geometry().y(),
                                                    screenRect.width(), screenRect.height())
                               : screen->grabWindow(handle, offset.x(), offset.y(), widget->width(),
                                                    widget->height());
        const auto path = images.absoluteFilePath(name + ".png");
        expect(!image.isNull() && image.save(path), "capture client area through QScreen");
        report(QString("CAPTURE %1 %2x%3 DPR=%4")
                   .arg(path)
                   .arg(image.width())
                   .arg(image.height())
                   .arg(widget->devicePixelRatioF()));
        return image.toImage();
    }
    void prepare()
    {
        root = addCabinet(main, QStringLiteral("主总线"));
        for (int i = 2; i < 8; ++i)
        {
            expect(root->addInterfaceNode("audio_in", {}), "add audio input");
            expect(root->addInterfaceNode("audio_out", {}), "add audio output");
        }
        voice = addCabinet(root, QStringLiteral("人声"));
        space = addCabinet(voice, QStringLiteral("空间"));
        comp = insert(root, "mod_compressor");
        split = insert(root, "mod_signal_splitter");
        sum = insert(root, "mod_signal_sum");
        eq = insert(voice, "mod_parametric_eq");
        reverb = insert(space, "mod_reverb");
        for (int i = 0; i < 2; ++i)
        {
            wire(root, boundary(root, "audio_in", i), port(root, comp, false, i));
            wire(root, port(root, comp, true, i), port(root, split, false, i));
            wire(root, port(root, split, true, i), port(root, sum, false, i));
            if (i != 0)
                wire(root, port(root, split, true, i + 2), boundary(voice, "audio_in", i));
            wire(root, boundary(voice, "audio_out", i), port(root, sum, false, i + 2));
            wire(root, port(root, sum, true, i), boundary(root, "audio_out", i));
            wire(voice, boundary(voice, "audio_in", i), port(voice, eq, false, i));
            wire(voice, port(voice, eq, true, i), boundary(space, "audio_in", i));
            wire(space, boundary(space, "audio_in", i), port(space, reverb, false, i));
            wire(space, port(space, reverb, true, i), boundary(space, "audio_out", i));
            wire(voice, boundary(space, "audio_out", i), boundary(voice, "audio_out", i));
        }
        settle();
        session->refresh();
        expect(session->cabinets().size() == 3 && session->wires().size() == 21,
               "three cabinets and 21 graph cables");
        for (const auto &cabinet : session->cabinets())
            expect(cabinet.boundary.sockets.size() == canvas(cabinet.context)->interfaceNodes().size() * 2,
                   "both internal and EXT audio and MIDI jacks");
        report("PASS initial topology: live node library, three levels, paired EXT and internal jacks");
        const auto &first = session->cabinets().front();
        rack = session->openWindow(first.context);
        expect(rack != nullptr, "host opens rack");
        const auto area = rack->screen()->availableGeometry();
        const auto size = QSize(2068, 1044).boundedTo(area.size() - QSize(32, 76));
        auto *frame = rack->window();
        frame->resize(size);
        frame->move(area.topLeft() + QPoint(8, 8));
        frame->raise();
        frame->activateWindow();
        expect(QTest::qWaitForWindowExposed(frame), "rack exposed");
        QObject::connect(&sampleClock, &QTimer::timeout, &sampleClock, [this] { audio(); });
        sampleClock.start(1000 / UI::ApplicationSettings::instance().frameRate());
        settle(210);
        expect(!rack->rear() && !rack->findChildren<QWidget *>("rack.mapping").empty(),
               "front has real Native Fx parameter mappings");
        const auto front = capture(rack, "01-front");
        int visibleKnobs = 0;
        for (const auto *control : rack->findChildren<QWidget *>("rack.parameter"))
        {
            if (!dynamic_cast<const UI::Controls::ConsoleKnob *>(control) || !control->isVisible())
                continue;
            const auto bounds = control->geometry();
            if (!rack->rect().contains(bounds))
                continue;
            const auto corner = bounds.topLeft() + QPoint(4, 6);
            const auto color = [&](QPoint point) {
                return front.pixelColor(point * rack->devicePixelRatioF());
            };
            expect(color(corner) == color(corner - QPoint(8, 0)),
                   "knob corners show surrounding panel color");
            ++visibleKnobs;
        }
        expect(visibleKnobs > 0, "visible independent mapped dials");
        report("PASS transparent knob backgrounds in real window");
        rack->setRear(true);
        settle(100);
    }
    QPoint center(const Endpoint &key)
    {
        const auto point = rack->socketCenter(key);
        if (!point)
            report("Missing visible endpoint " + session->describe(key));
        expect(point.has_value(), "actual visible socket position");
        return *point;
    }
    void mouse(QEvent::Type type, QPoint pos, Qt::KeyboardModifiers keys = {})
    {
        const bool moving = type == QEvent::MouseMove;
        const bool up = type == QEvent::MouseButtonRelease;
        QMouseEvent ev(type, QPointF(pos), QPointF(rack->mapToGlobal(pos)),
                       moving ? Qt::NoButton : Qt::LeftButton, up ? Qt::NoButton : Qt::LeftButton, keys);
        QApplication::sendEvent(rack, &ev);
        settle(20);
    }
    void exerciseWires()
    {
        const auto from = endpoint(root, port(root, split, true, 2));
        const auto to = endpoint(root, boundary(voice, "audio_in", 0));
        const auto inner = endpoint(voice, to.port);
        expect(session->connection(inner) && !session->connection(to),
               "boundary sides occupied independently");
        const auto a = center(from), b = center(to);
        const auto before = graph().slot(to.port);
        expect(before != Graph::invalidSlot && session->canConnect(from, to),
               "available parent-to-child route");
        mouse(QEvent::MouseButtonPress, a);
        mouse(QEvent::MouseMove, (a + b) / 2);
        mouse(QEvent::MouseMove, b);
        expect(!session->connection(from), "preview cannot publish a cable");
        capture(rack, "02-drag-connect");
        mouse(QEvent::MouseButtonRelease, b);
        expect(session->connection(from) && session->connection(from)->target == to &&
                   root->logicalConnections().size() == 12,
               "rear drag publishes one real route to canvas");
        expect(!session->canConnect(from, to), "occupied connected end rejected");
        const auto rootID = root->sceneContext().id;
        const auto count = host.loadedModuleNodes_.size();
        settle(430);
        capture(rack, "03-rear");
        const int h = rack->height();
        const QPoint blank(172, h - 108);
        const auto originalEdges = session->wires();
        mouse(QEvent::MouseButtonPress, b);
        mouse(QEvent::MouseMove, blank);
        QTest::keyClick(rack, Qt::Key_Escape);
        mouse(QEvent::MouseButtonRelease, blank);
        expect(session->wires() == originalEdges, "Escape retains the cable");
        mouse(QEvent::MouseButtonPress, a);
        mouse(QEvent::MouseMove, b);
        mouse(QEvent::MouseButtonRelease, b);
        expect(session->wires() == originalEdges, "occupied target retains the cable");
        mouse(QEvent::MouseButtonPress, b, Qt::AltModifier);
        mouse(QEvent::MouseMove, b + QPoint(65, 10), Qt::AltModifier);
        mouse(QEvent::MouseButtonRelease, b + QPoint(65, 10), Qt::AltModifier);
        settle(150);
        const auto *io = session->device(voice->sceneContext().id, "@io");
        expect(io && !io->layout.plugAngles.empty() && session->wires() == originalEdges,
               "rotate elbow without publishing a graph edit");
        capture(rack, "04-rotated");
        if (h < 878)
        {
            // For a short display, expose the drop space below the root devices.
            const auto bars = rack->findChildren<QScrollBar *>("rack.vertical");
            for (auto *bar : bars)
                if (bar->isVisible() && bar->x() < 710)
                    bar->setValue(bar->maximum());
            settle(110);
        }
        mouse(QEvent::MouseButtonPress, center(to));
        mouse(QEvent::MouseMove, blank);
        capture(rack, "05-drag-disconnect");
        mouse(QEvent::MouseButtonRelease, blank);
        expect(!session->connection(from) && session->connection(inner) &&
                   root->logicalConnections().size() == 11,
               "pulling EXT plug removes only the parent wire");
        QTest::keyClick(rack, Qt::Key_Z, Qt::ControlModifier);
        expect(session->connection(from) && session->wires().size() == 22, "rack undo restores wire");
        QTest::keyClick(rack, Qt::Key_Y, Qt::ControlModifier);
        expect(!session->connection(from), "rack redo removes wire");
        wire(root, from.port, to.port);
        settle();
        session->refresh();
        expect(session->connection(from) && session->connection(from)->target == to,
               "node graph to rack connect");
        expect(root->editConnection(from.port, to.port, false), "graph can disconnect");
        settle();
        session->refresh();
        expect(!session->connection(to), "node graph to rack disconnect");
        expect(session->undo() && session->connection(to), "shared history restores graph-origin edit");
        expect(!session->canConnect(endpoint(root, boundary(root, "midi_in", 0)),
                                    endpoint(root, port(root, comp, false, 2))),
               "MIDI cannot patch audio");
        expect(!session->canConnect(endpoint(root, port(root, comp, true, 2)),
                                    endpoint(root, port(root, comp, false, 2))),
               "feedback rejected");
        expect(!session->canConnect(endpoint(root, port(root, comp, true, 3)),
                                    endpoint(voice, port(voice, eq, false, 3))),
               "cannot bypass rack boundary");
        rack->window()->resize(680, 650);
        settle();
        const auto remoteJack = endpoint(space, port(space, reverb, true, 7));
        expect(!rack->socketCenter(remoteJack).has_value(), "clipped sockets are not clickable");
        auto *remote = session->openWindow(space->sceneContext().id);
        expect(remote && remote != rack && QTest::qWaitForWindowExposed(remote->window()),
               "distinct nested rack");
        remote->window()->resize(680, 650);
        settle();
        expect(remote->reveal(remoteJack) && remote->target() == space->sceneContext().id &&
                   rack->target() == rootID && !rack->socketCenter(remoteJack),
               "reveal in the nested window without moving the parent");
        capture(remote, "06-narrow");
        expect(host.loadedModuleNodes_.size() == count && session->wires().size() == 22,
               "scroll and flip preserve graph topology and instances");
        expect(rootID == root->sceneContext().id, "stable owner");
        report(
            "PASS real drag, cancellation, rotation, history, bidirectional sync, direction, type, scope, scroll");
    }
    void appearance()
    {
        prepare();
        wire(root, port(root, split, true, 2), boundary(voice, "audio_in", 0));
        settle(570);
        capture(rack, "03-rear");
        checkCable();
        sampleClock.stop();
    }

    static void checkCable()
    {
        for (const auto &[a, b] : std::array<std::pair<QPointF, QPointF>, 4>{{{{524, 736}, {436, 242}},
                                                                              {{868, 245}, {312, 738}},
                                                                              {{912, 244}, {1705, 244}},
                                                                              {{250, 218}, {250, 460}}}})
        {
            Rack::Cable lead;
            const QPointF down(0, 1);
            lead.attach(a, b, down, down, 2, 10, 888);
            for (int i = 0; i < 180 && lead.moving(); ++i)
                lead.advance(1.0 / 60.0);
            expect(!lead.moving(), "damped cable comes to rest");
            const auto &path = lead.path();
            expect(path.pointAtPercent(0) == a && path.pointAtPercent(1) == b, "sleeve anchors pinned");
            expect(path.boundingRect().bottom() < 888, "long cables hang inside the rack");
            const auto trough = path.boundingRect().bottom();
            expect(trough > std::max(a.y(), b.y()) + 14, "cable hangs below the plugs");
            const auto size = path.length();
            QPointF last = a, prior;
            for (double length = 3; length < size; length += 3)
            {
                const auto current = path.pointAtPercent(path.percentAtLength(length));
                const auto step = current - last;
                if (length >= 6)
                    expect(QPointF::dotProduct(prior, step) > 0, "no sharp reversal on return arm");
                prior = step;
                last = current;
            }
            const auto middle = path.pointAtPercent(0.5);
            expect(lead.contains(middle), "settled path hit region follows cable");
            lead.attach(a + QPointF(20, 0), b, down, down, 2, 10, 888);
            const auto displaced = lead.path().pointAtPercent(0.5);
            expect(lead.advance(1.0 / 60.0) && lead.path().pointAtPercent(0.5) != displaced,
                   "body responds to moved plug with inertia");
        }
        report("PASS cable sag, smooth return, inertia, pinned ends, damping and hit region");
    }

#include "RackNavigationChecks.inc"
#include "RackSplitterChecks.inc"
#include "RackMixerSendChecks.inc"
#include "RackOrderChecks.inc"
#include "RackMigrationChecks.inc"
#include "RackArchiveChecks.inc"
#include "RackLanguageChecks.inc"
#include "RackParameterChecks.inc"
#include "RackStereoLabChecks.inc"
#include "RackVstChecks.inc"
#include "RackPanelChecks.inc"
#include "RackAnalysisChecks.inc"
#include "RackOverflowChecks.inc"
#include "RackMidiChecks.inc"
#include "RackWireFocusChecks.inc"
#include "RackScaleChecks.inc"
#include "RackStageBoxChecks.inc"
#include "RackThemeChecks.inc"
#include "RackFanChecks.inc"
#include "RackCsvChecks.inc"
#include "RackMuteChecks.inc"
#include "RackSupplyChecks.inc"
#include "RackSoundChecks.inc"
#include "RackPerformanceChecks.inc"
#include "RackAppearanceChecks.inc"

    void run()
    {
        prepare();
        exerciseWires();
        sampleClock.stop();
    }
};
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    app.setQuitOnLastWindowClosed(false);
    expect(app.platformName() == "windows", "Qt Windows desktop required");
    const auto systemFont = QFontDatabase::systemFont(QFontDatabase::GeneralFont);
    app.setFont(systemFont);
    QTemporaryDir isolated;
    expect(isolated.isValid(), "isolated user settings");
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, isolated.path());
    expect(patchbaySettings().fileName().startsWith(isolated.path()),
           "test project cannot touch live profile");
    expect(app.arguments().size() >= 3, "locale root and capture path arguments");
    QDir captures(app.arguments().at(2));
    expect(captures.mkpath("."), "screenshot destination");
    WindowShowCounter counter;
    DialogGuard guard;
    app.installEventFilter(&counter);
    app.installEventFilter(&guard);
    QString error;
    UI::HostI18n lang({isolated.filePath("ui.ini"), {"zh-CN"}, false});
    expect(lang.initialize(app.arguments().at(1), &error), "real host localization installed");
    UI::ThemeCore theme;
    expect(theme.isValid() && theme.setOverride("--wjn-theme-global-font-source", "system", {}, &error),
           "real built-in theme with Windows fonts");
    UI::ThemeManager::installThemeCore(&theme);
    UI::ThemeManager manager;
    manager.watchApplication(&app);
    expect(app.font().family() == systemFont.family(), "system font selected");
    report("WINDOWS " + app.platformName() + " font=" + systemFont.family() +
           " locale=" + UI::I18nManager::installed()->effectiveLanguage());
    PatchbayNode host(true);
    expect(host.init() && host.createWindow(nullptr), "actual offline host");
    settle();
    {
        RackViewChecks run(host, captures);
        const bool stageBox = app.arguments().contains("--stage-box");
        if (!stageBox)
            UI::ApplicationSettings::instance().setRackOpenInTabs(false);
        if (stageBox || app.arguments().contains("--external-connections"))
            run.stageBox(app.arguments().size() > 4 ? app.arguments().at(4) : QString{}, !stageBox);
        else if (app.arguments().contains("--appearance"))
            run.appearance();
        else if (app.arguments().contains("--navigation"))
            run.navigation();
        else if (app.arguments().contains("--power"))
            run.splitters();
        else if (app.arguments().contains("--sends"))
            run.mixerSends();
        else if (app.arguments().contains("--graph-focus"))
            run.graphFocus();
        else if (app.arguments().contains("--rack-group"))
            run.rackGroup();
        else if (app.arguments().contains("--order"))
            run.deviceOrder();
        else if (app.arguments().contains("--offline-device"))
            run.offlineDevice();
        else if (app.arguments().contains("--boundary-names"))
            run.boundaryNames(app.arguments().last());
        else if (app.arguments().contains("--monitor-orphan"))
            run.monitorReconnect(app.arguments().last(), true);
        else if (app.arguments().contains("--monitor-project"))
            run.monitorReconnect(app.arguments().last());
        else if (app.arguments().contains("--migration"))
            run.migration();
        else if (app.arguments().contains("--archive"))
            run.archive();
        else if (app.arguments().contains("--blank-import"))
            run.blankArchive();
        else if (app.arguments().contains("--languages"))
            run.languages();
        else if (app.arguments().contains("--parameters"))
            run.parameters();
        else if (app.arguments().contains("--stereo-lab"))
            run.stereoLab();
        else if (app.arguments().contains("--quick-visibility"))
            run.quickVisibility();
        else if (app.arguments().contains("--rack-recovery"))
            run.rackRecovery();
        else if (app.arguments().contains("--vst"))
            run.vst();
        else if (app.arguments().contains("--panels"))
            run.panels();
        else if (app.arguments().contains("--analysis"))
            run.analysisPanels();
        else if (app.arguments().contains("--overflow"))
            run.overflow();
        else if (app.arguments().contains("--midi"))
            run.midiPanels();
        else if (app.arguments().contains("--focus-wire"))
            run.wireFocus();
        else if (app.arguments().contains("--numbered"))
            run.numberedPorts();
        else if (app.arguments().contains("--hardware"))
            run.rearHardware();
        else if (app.arguments().contains("--scale"))
            run.scaleChecks();
        else if (app.arguments().contains("--themes"))
            run.themes();
        else if (app.arguments().contains("--fan"))
            run.fanChecks();
        else if (app.arguments().contains("--csv"))
            run.csvLogs();
        else if (app.arguments().contains("--mute-routing"))
            run.muteRouting();
        else if (app.arguments().contains("--supply"))
            run.supplyControls();
        else if (app.arguments().contains("--sound"))
            run.rackSounds();
        else if (app.arguments().contains("--performance"))
            run.performance();
        else if (app.arguments().contains("--finish"))
            run.sharedFinish();
        else
            run.run();
    }
    expect(counter.shows <= 100, "window budget");
    report(QString("PASS rack checks=%1 top-level shows=%2").arg(checks).arg(counter.shows));
    host.shutdown();
    return 0;
}
