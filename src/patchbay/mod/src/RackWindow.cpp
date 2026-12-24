// SPDX-License-Identifier: AGPL-3.0-only
#include <mod_patchbay/RackWindow.hpp>
#include <mod_patchbay/RackGeometry.hpp>
#include <mod_patchbay/RackCable.hpp>
#include <mod_patchbay/RackText.hpp>
#include <mod_patchbay/RackParameterModel.hpp>
#include <WinJACKNexus/UI/ConsoleControls.hpp>
#include <WinJACKNexus/UI/ApplicationSettings.hpp>
#include <WinJACKNexus/Common/SplitterState.hpp>
#include <WinJACKNexus/UI/SplitterPanel.hpp>
#include <WinJACKNexus/UI/RackSounds.hpp>
#include <WinJACKNexus/UI/I18nManager.hpp>
#include <WinJACKNexus/UI/ThemeBackground.hpp>
#include <WinJACKNexus/UI/ThemeCore.hpp>
#include <WinJACKNexus/UI/ThemeManager.hpp>
#include <WinJACKNexus/UI/AudioAnalysisWidget.hpp>
#include "Service.hpp"
#include "Sound.hpp"
#include <QFileDialog>
#include <QGraphicsOpacityEffect>
#include <QFileInfo>

#include <QActionGroup>
#include <QApplication>
#include <QContextMenuEvent>
#include <QElapsedTimer>
#include <QDialog>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QHelpEvent>
#include <QHoverEvent>
#include <QKeyEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPainterPathStroker>
#include <QPixmap>
#include <QScreen>
#include <QRegularExpression>
#include <QSignalBlocker>
#include <QToolTip>
#include <QWheelEvent>
#include <QtMath>
#include <QTimer>
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <limits>
#include <map>
#include <set>

namespace WinJACKNexus::Patchbay::Rack
{
namespace
{
namespace C = WinJACKNexus::UI::Controls;

void playPowerSound(bool on)
{
    UI::playRackSound(on ? UI::RackSound::powerOn : UI::RackSound::powerOff);
}
using Style = C::RackStyle;
using Face = Style::Face;
using Icon = Style::Icon;

struct Key
{
    Id context;
    Id device;
    auto operator<=>(const Key &) const = default;
};

struct Column
{
    int group{};
    bool io{};
    int first{}, end{}, length{};
    int offset{};
    QRect heading;
    QRect content;
    C::ScrollBarField *vertical{};
    int occupied{};
    int deviceIndex = -1;
};

struct Bank
{
    std::vector<const Socket *> ports;
    std::vector<const Socket *> paired;
    QRect area;
    PortRange range;
};

struct SplitGroup
{
    int index{};
    QRect area;
};

struct JackPanel
{
    QRect area;
    QString title;
    bool output{};
    bool midi{};
    bool enabled = true;
};

struct Strip
{
    Key key;
    int cabinet{};
    int index{};
    const Device *device{};
    int segment{};
    QRect rect;
    QRect clip;
    Bank input, output;
    std::vector<SplitGroup> groups;
    std::vector<JackPanel> panels;
    bool io() const
    {
        return key.device == "@io";
    }
    bool stageBox() const
    {
        return device && !device->childContext.empty();
    }
    bool plugin() const
    {
        return panelDevice || device->plugin == "mod_vst_host" || device->plugin.startsWith("native/");
    }
    bool panelDevice{};
    static constexpr int meterColumn = 48;
    bool instrument{};
    int segments = 1;
    QRect parameterRect() const
    {
        const int meters =
            input.ports.empty() && output.ports.empty() ? 0 : (instrument ? 1 : 2) * meterColumn + 6;
        return rect.adjusted(6, 0, -meters - 6, 0);
    }
};

struct Jack
{
    QPoint center;
    QRect viewport;
    Key owner;
    int index{};
    int strip{};
    bool output{};
    bool visible{};
    bool muted{};
    int captionWidth{};
    bool hasCaption = true;
    int column{};
    int jackOffset{};
    QRect captionRect() const
    {
        return {center.x() - captionWidth / 2, center.y() - 34 - jackOffset, captionWidth, 18};
    }
};

struct ControlKey
{
    Key key;
    int segment{};
    int role{};
    auto operator<=>(const ControlKey &) const = default;
};
using WireId = std::pair<Endpoint, Endpoint>;
struct End
{
    QPointF center;
    QPointF direction;
    QPointF sleeve;
    bool plugged{};
};

struct Lead
{
    Cable cable;
    End from, to;
    bool midi{};
    bool muted{};
    bool offline{};
    bool visible{};
};

struct Marker
{
    QRect rect;
    Endpoint key;
    QString caption;
    bool graph{};
};

struct CableDrag
{
    Endpoint anchor;
    std::optional<Wire> existing;
    QPoint start;
    std::optional<int> angle;
    bool moved{};
    bool keyboard{};
    bool mayDisconnect{};
    uint64_t checkedRevision = std::numeric_limits<uint64_t>::max();
    std::set<Endpoint> compatible;
    std::optional<Wire> candidate;
    Cable preview;
    End from, to;
};

QString rackNumber(int index)
{
    return QStringLiteral("R%1").arg(index + 1, 2, 10, QLatin1Char('0'));
}

bool pluginDevice(const Device &device)
{
    return device.plugin == "mod_vst_host" || device.plugin.startsWith("native/");
}

std::pair<Bank, Bank> banks(const Device &device, bool io)
{
    std::pair<Bank, Bank> result;
    for (size_t i = 0; i < device.sockets.size(); ++i)
    {
        const auto &port = device.sockets[i];
        auto &side = port.output ? result.second : result.first;
        side.ports.push_back(&port);
        if (io && i + 1 < device.sockets.size())
            side.paired.push_back(&device.sockets[++i]);
    }
    return result;
}

bool mixerDevice(const Device &device)
{
    return device.online && device.plugin.startsWith("mod_classic_mixer_");
}

bool deckPlot(const Device &device)
{
    return device.online && !device.deckId.isEmpty() &&
           ControlDeck::Service::instance().analysis(device.deckId) != nullptr;
}

int standardHeight(const Device &device, int count, bool rear)
{
    if (!rear && pluginDevice(device))
        return Style::pluginHeight + Style::gutter;
    if (!rear && deckPlot(device))
        return 14 * Style::pitch;
    if (!rear && mixerDevice(device))
        return count * 16 * Style::pitch;
    if (device.plugin == "mod_midi_matrix" && !rear)
        return 3 * Style::pitch;
    return count * (Style::deviceHeight + Style::gutter) +
           (pluginDevice(device) ? Style::pluginHeight - Style::deviceHeight : 0);
}

QString directionLabel(bool output)
{
    return output ? rackText("rack.output", "Output") : rackText("rack.input", "Input");
}

void usePanelBackground(QWidget *control)
{
    // Keep the painted cabinet and theme background visible through controls.
    control->setAutoFillBackground(false);
    control->setAttribute(Qt::WA_NoSystemBackground);
    control->setAttribute(Qt::WA_StyledBackground, false);
}

QString portCaption(const Socket &port)
{
    if (!port.shortLabel.isEmpty())
        return port.shortLabel;
    const auto text = port.label.trimmed();
    if (text.startsWith("in_") || text.startsWith("out_"))
        return text.mid(text.indexOf('_') + 1);
    return text.section(' ', -1);
}
}

struct RackWindow::Impl
{
    explicit Impl(RackWindow *window, Session *session) : q(window), session(session), style(*window) {}
    RackWindow *q;
    QPointer<Session> session;
    Style style;
    QColor extDisconnectedColor;
    QColor extConnectedColor;
    std::vector<Cabinet> cabinets;
    std::vector<Column> columns;
    std::vector<Strip> strips;
    std::map<Key, std::vector<PortRow>> rows;
    std::map<ControlKey, QWidget *> controls;
    struct PanelModel : ParameterModel
    {
        QElapsedTimer failure;
        qint64 retryAt{};
        bool reported{};
        QJsonArray failedRead;
    };
    std::map<Key, PanelModel> models;
    std::map<Key, Common::SplitterConfig> splitters;
    std::optional<ControlKey> draggingPin;
    QPoint pinStart;
    std::optional<std::pair<Key, QString>> gesture;
    std::set<QWidget *> placed;
    std::map<Endpoint, Jack> jacks;
    std::vector<std::pair<QRect, Endpoint>> ioMeters;
    std::vector<Endpoint> socketOrder;
    std::map<WireId, Lead> leads;
    std::vector<Marker> markers;
    std::optional<WireId> selected, hot;
    struct Layer
    {
        QPixmap pixels;
        bool dirty = true;
        qreal opacity{};

        // Retain only the visible area. Always blend individual strokes at the
        // original component opacity, including where translucent leads cross.
        template <class Draw> void paint(QPainter &p, const QRect &area, qreal alpha, Draw draw)
        {
            const auto ratio = p.device()->devicePixelRatioF();
            const QSize size(qCeil(area.width() * ratio), qCeil(area.height() * ratio));
            if (dirty || opacity != alpha || pixels.size() != size || pixels.devicePixelRatio() != ratio)
            {
                if (pixels.size() != size)
                    pixels = QPixmap(size);
                if (pixels.isNull())
                {
                    p.save();
                    p.setOpacity(alpha);
                    draw(p);
                    p.restore();
                    return;
                }
                pixels.setDevicePixelRatio(ratio);
                pixels.fill(Qt::transparent);
                QPainter buffer(&pixels);
                const C::PaintAppearance finish(buffer, C::PaintAppearance::appearanceFor(p),
                                                C::PaintAppearance::meterDisplayFor(p));
                buffer.setRenderHints(p.renderHints());
                buffer.translate(-area.topLeft());
                buffer.setOpacity(alpha);
                draw(buffer);
                opacity = alpha;
                dirty = false;
            }
            p.save();
            p.setOpacity(1);
            p.drawPixmap(area.topLeft(), pixels);
            p.restore();
        }
    };
    Layer panels;
    // Highlighted, moving and loose cables stay live and keep their hit paths.
    struct RestingCables : Layer
    {
        std::optional<WireId> selected, hot, pulled;
        QRect occluded;
    } resting;
    std::optional<Endpoint> focused, over;
    std::optional<QPoint> hoverPosition;
    std::optional<CableDrag> drag;
    QPoint pointer;
    double panDistance{};
    bool geometryChanged = true;
    C::ScrollBarField *horizontal{};
    C::IconActionButton *listButton{}, *addButton{}, *frontButton{}, *rearButton{}, *graphButton{};
    UI::PaintableWidget *cableLayer{};
    Id current;
    int currentIndex = -1;
    uint64_t revision = std::numeric_limits<uint64_t>::max();
    uint64_t generation{};
    bool rear{};
    bool physical = true;
    bool layingOut{};
    bool panelSizeChanged{};
    bool dirty = true;
    int width = Style::normalWidth;
    QString status;
    QElapsedTimer notice;
    QElapsedTimer elapsed;
    std::optional<Key> frontPanelTarget;
    std::optional<Device> frontPanelDevice;
    std::map<Key, QPointer<RackWindow>> frontPanels;
    std::optional<Key> moving;
    QPoint moveStart;
    int moveIndex = -1;
    QRect insertion;

    int stride() const
    {
        return width + style.gap;
    }
    int top() const
    {
        return Style::toolbar + 12;
    }
    int bottom() const
    {
        return q->height() - Style::status - 32;
    }
    QRect viewport() const
    {
        return {0, top(), q->width(), std::max(0, bottom() - top())};
    }
    int x(int index) const
    {
        return style.gap + columns[index].offset - horizontal->value();
    }
    const Cabinet *active() const
    {
        return currentIndex >= 0 && currentIndex < int(cabinets.size()) ? &cabinets[currentIndex] : nullptr;
    }
    void notify(const QString &text)
    {
        status = text;
        notice.start();
        q->update();
    }
    void setup();
    void setupToolbar();
    void synchronize();
    void synchronizeFrontPanel();
    void localize();
    void layout();
    void layoutFrontPanel();
    void paintFrontPanel(QPainter &p);
    void openEditor(const Key &key);
    void openFrontPanel(const Key &key);
    void closeFrontPanels();
    static constexpr int panelRowHeight = 5 * Style::pitch;
    bool usesNodePanel(const PanelModel &model) const
    {
        if (frontPanelTarget)
            return model.panel.has_value();
        return !rear && model.panel &&
               Style::pluginHeight + (model.panel->rows - 1) * panelRowHeight <=
                   bottom() - top() - Style::heading;
    }
    int deviceHeight(const Id &context, const Device &device, int count) const;
    void discoverPanels();
    void placeDevice(const Cabinet &cabinet, const Device &device, int cabinetIndex, int index,
                     const QRect &container, int y);
    const std::vector<PortRow> &deviceRows(const Id &context, const Device &device, bool io);
    void placeActions(Strip &strip);
    static constexpr int frontPowerRole = 53;
    static constexpr int rearPowerRole = 54;
    static constexpr int panelCaptionRole = 55;
    static constexpr int panelReadoutRole = 56;
    static constexpr int panelControlRole = 57;
    static constexpr int panelScrollRole = 58;
    const Parameter *bypass(const Key &key) const;
    bool powered(const Strip &strip) const;
    void switchPower(const Key &key, bool on);
    void placePower(const Strip &strip, int right, int top);
    void updateSupply(const Strip &strip);
    static QString supplyCaption(int milliamps);
    int paintSupply(QPainter &p, const Strip &strip);
    void menu(Key key, const QPoint &point);
    void chooser();
    void applyStyle();
    void paint(QPainter &p);
    void paintHeading(QPainter &p, int index);
    void paintColumn(QPainter &p, int index, bool hasBackdrop);
    void paintChassis(QPainter &p, const Strip &strip);
    void paintRearSockets(QPainter &p, const Strip &strip);
    void paintSocket(QPainter &p, QPoint center, QColor color);
    void paintFront(QPainter &p, const Strip &strip);
    void paintSystemLoad(QPainter &p, const Strip &strip);
    void paintMeters(QPainter &p, const Strip &strip, const Bank &bank, bool output);
    void paintRear(QPainter &p, const Strip &strip);
    void positionRear(Strip &strip);
    void rebuildWires();
    void updatePreview();
    void paintPlug(QPainter &p, const End &end, QColor color);
    void paintCable(QPainter &p, const Cable &cable, QColor color, bool dashed, bool muted);
    End terminal(const Endpoint &key, QPointF location, QPointF other, bool plugged) const;
    void rotate(const Endpoint &key, std::optional<int> angle);
    void submit(const Wire &wire, bool connect);
    void history(bool redo);
    bool emptySpace(QPoint pos) const;
    void addGraphTargets(QMenu &menu, const Endpoint &key);
    std::optional<Endpoint> atSocket(QPoint pos, bool includeCaption = false) const;
    std::optional<WireId> atWire(QPoint pos) const;
    std::optional<Wire> pair(const Endpoint &a, const Endpoint &b) const;
    QString explain(const Endpoint &port) const;
    QString reject(const Endpoint &a, const Endpoint &b) const;
    void focusSocket(const Endpoint &key);
    QRect hoveredControlRect() const;
    bool leadOccludes(const Lead &lead, const QRectF &target) const;
    void drawWires(QPainter &p);
    void advanceWires(double seconds);
    void startMove(const Key &key, QPoint origin);
    void updateMove(double seconds = 0);
    void cancel();
    bool press(QMouseEvent *);
    bool move(QMouseEvent *);
    bool release(QMouseEvent *);
    bool key(QKeyEvent *);
    bool context(QContextMenuEvent *);
    bool tooltip(QHelpEvent *);
    void placeParameters(Strip &strip);
    void placePanel(Strip &strip, PanelModel &model);
    QWidget *parameterControl(const Key &key, Parameter *entry, const QString &type);
    void updateParameters();
    void placeMixer(Strip &strip);
    void placeDeck(Strip &strip);
    void updateDeck(const Strip &strip);
    void updateMixer(const Strip &strip, double elapsed);
    void setMixer(const Key &key, int index, const QString &field, const QJsonValue &value);
    void placeSplitter(Strip &strip);
    bool setSplitter(const Key &key, const Common::SplitterConfig &next);
    void paintSplitter(QPainter &p, const Strip &strip);
    void configureSplitter(const Key &key);
    void parameters(Key key, bool add, int replace = -1);
    void pinMenu(const Key &key, int index, QPoint point);
    void displayParameter(QWidget *widget, const Parameter &parameter);
    bool setParameter(const Key &key, const QString &id, double value);
    bool parameterEvent(QObject *object, QEvent *event);
    void endGesture();
    void applyMappings(const Key &key, const std::vector<Mapping> &knobs);
    void select(const Id &id)
    {
        for (int i = 0; i < int(cabinets.size()); ++i)
            if (cabinets[i].context == id)
            {
                current = id;
                currentIndex = i;
                break;
            }
    }

    Endpoint resolveJack(const Endpoint &endpoint) const
    {
        if (jacks.contains(endpoint))
            return endpoint;
        if (session)
            if (const auto *peer = session->boundaryPeer(endpoint))
                if (const auto found = jacks.find(*peer);
                    found != jacks.end() && found->second.owner.device == "@io")
                    return *peer;
        return endpoint;
    }
    void label(QPainter &p, QRectF region, const QString &value, QColor color, Face face = Face::label,
               Qt::Alignment align = Qt::AlignLeft | Qt::AlignVCenter, bool bold = false) const
    {
        if (!region.isEmpty() && !value.isEmpty())
            C::drawElidedText(p, region, value, style.font(face, bold), color, align);
    }
    QString panelName(const Strip &strip, const QString &name, int width) const
    {
        if (strip.segments == 1)
            return name;
        const auto suffix = PortRow::title({}, strip.segment, strip.segments);
        const auto font = QFontMetrics(style.font(Face::title, true));
        return font.elidedText(name, Qt::ElideRight, width - font.horizontalAdvance(suffix) - 2) + suffix;
    }
    void box(QPainter &p, QRect rect, QColor color, QColor border) const
    {
        C::drawSurface(p, QRectF(rect).adjusted(0.5, 0.5, -0.5, -0.5), color, border, style.radius);
    }
    void place(QWidget *widget, const QRect &area, const QRect &clip);
    C::ScrollBarField *scroll(const ControlKey &key, Qt::Orientation orientation, int length, int page,
                              int step);
    C::IconActionButton *action(const ControlKey &key, Icon icon, const QString &text,
                                std::function<void()> callback);
    void resetControls();
    void reflow()
    {
        if (!layingOut)
        {
            layout();
            q->update();
        }
    }

    class CableLayer final : public UI::PaintableWidget
    {
      public:
        explicit CableLayer(Impl *owner) : UI::PaintableWidget(owner->q), owner_(owner)
        {
            setObjectName("rack.cables");
            setFocusPolicy(Qt::NoFocus);
            setAttribute(Qt::WA_TransparentForMouseEvents, true);
            usePanelBackground(this);
            hide();
        }

      protected:
        void paintContent(QPainter &p) override
        {
            // Qt may paint synchronously while placing visible child widgets;
            // wait until layout finishes and triggers the normal refresh.
            if (!owner_ || !owner_->session || owner_->layingOut || !owner_->rear ||
                owner_->frontPanelTarget)
                return;
            owner_->synchronize();
            const auto area = owner_->viewport();
            if (area.isEmpty())
                return;
            p.setRenderHint(QPainter::Antialiasing);
            const C::PaintAppearance finish(p, owner_->q);
            p.translate(-area.topLeft());
            p.setOpacity(UI::ThemeBackground::componentOpacity("patchbay"));
            owner_->drawWires(p);
        }

      private:
        Impl *owner_{};
    };
};

#include "RackControls.inc"
#include "RackDrawing.inc"
#include "RackFront.inc"
#include "RackSplitters.inc"
#include "RackPower.inc"
#include "RackRear.inc"
#include "RackMixer.inc"
#include "RackControlDeck.inc"
#include "RackLeads.inc"
#include "RackWiring.inc"
#include "RackFrontPanel.inc"
#include "RackParameters.inc"

RackWindow::RackWindow(Session *session, const Id &context, QWidget *owner)
    : UI::AnimatedWidget(owner), d(std::make_unique<Impl>(this, session))
{
    if (!owner)
    {
        setWindowFlag(Qt::Window);
        setAttribute(Qt::WA_DeleteOnClose);
    }
    setObjectName("patchbay.rack");
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setAttribute(Qt::WA_Hover, true);
    setMinimumSize(480, 440);
    d->current = context;
    d->setup();
    if (!owner)
    {
        const auto available = screen()->availableGeometry().size();
        resize(QSize(2068, 1044).boundedTo(available - QSize(64, 84)).expandedTo(minimumSize()));
    }
    d->synchronize();
    startAnimation();
}

RackWindow::RackWindow(Session *session, const Id &context, const Id &device)
    : UI::AnimatedWidget(nullptr), d(std::make_unique<Impl>(this, session))
{
    setWindowFlag(Qt::Window);
    setAttribute(Qt::WA_DeleteOnClose);
    setObjectName("rack.frontPanelWindow");
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    d->current = context;
    d->frontPanelTarget = Key{context, device};
    d->setup();
    d->synchronize();
    if (const auto model = d->models.find(*d->frontPanelTarget);
        model != d->models.end() && model->second.panel)
    {
        const auto &panel = *model->second.panel;
        const int margin = d->style.gap;
        const int panelHeight = Style::pluginHeight + (panel.rows - 1) * Impl::panelRowHeight;
        const int meters = d->strips.empty()
                               ? 0
                               : d->strips.front().rect.width() - d->strips.front().parameterRect().width();
        const int idealWidth =
            std::max(Style::normalWidth, panel.columns * 86 + meters + 2 * d->style.railWidth + 2 * margin);
        const int idealHeight = panelHeight + 2 * margin;
        const auto available = screen()->availableGeometry().size();
        setMinimumSize(480, std::min(idealHeight, 320));
        resize(
            QSize(idealWidth, idealHeight).boundedTo(available - QSize(64, 84)).expandedTo(minimumSize()));
        d->reflow();
        startAnimation();
    }
}

RackWindow::~RackWindow()
{
    if (d)
        d->closeFrontPanels();
}

const Id &RackWindow::target() const
{
    return d->current;
}

void RackWindow::setRear(bool enabled)
{
    if (d->frontPanelTarget || d->rear == enabled)
        return;
    d->cancel();
    d->hoverPosition.reset();
    std::map<Id, std::pair<Id, int>> anchors;
    for (const auto &strip : d->strips)
        if (!strip.io() && strip.rect.intersects(strip.clip))
        {
            const auto &column = d->columns.at(strip.cabinet);
            anchors.try_emplace(strip.key.context, strip.key.device, strip.rect.y() - column.content.y());
        }
    d->rear = enabled;
    if (!enabled)
    {
        d->resting = {};
        if (d->cableLayer)
            d->cableLayer->hide();
    }
    d->rows.clear();
    d->frontButton->setChecked(!enabled);
    d->rearButton->setChecked(enabled);
    d->reflow();
    for (const auto &strip : d->strips)
    {
        const auto found = anchors.find(strip.key.context);
        if (!strip.segment && found != anchors.end() && strip.key.device == found->second.first)
        {
            auto &column = d->columns.at(strip.cabinet);
            const QSignalBlocker block(column.vertical);
            column.vertical->setValue(column.vertical->value() + strip.rect.top() - column.content.top() -
                                      found->second.second);
        }
    }
    d->reflow();
}

bool RackWindow::rear() const
{
    return d->rear;
}

std::optional<QPoint> RackWindow::socketCenter(const Endpoint &endpoint) const
{
    const auto key = d->resolveJack(endpoint);
    const auto found = d->jacks.find(key);
    if (found == d->jacks.end() || !found->second.visible)
        return std::nullopt;
    return found->second.center;
}

void RackWindow::paintContent(QPainter &p)
{
    // Qt may paint synchronously while placing visible child widgets;
    // wait until layout finishes and triggers the normal refresh.
    if (!d || !d->session || d->layingOut)
        return;
    d->synchronize();
    if (d->frontPanelTarget && !d->frontPanelDevice)
        return;
    d->paint(p);
}

void RackWindow::advanceFrame()
{
    if (!d->session)
        return;
    const double dt = std::clamp(d->elapsed.restart() * 0.001, 0.0, 0.05);
    d->synchronize();
    if (d->frontPanelTarget && !d->frontPanelDevice)
        return;
    if (d->moving)
        d->updateMove(dt);
    d->updateParameters();
    if (d->rear)
    {
        for (const auto &strip : d->strips)
            if (!strip.segment && strip.rect.intersects(strip.clip))
                d->updateSupply(strip);
        d->advanceWires(dt);
    }
    else
    {
        for (const auto &strip : d->strips)
            if (mixerDevice(*strip.device) && strip.rect.intersects(strip.clip))
                d->updateMixer(strip, dt);
            else if (!strip.segment && !strip.device->deckId.isEmpty() && strip.rect.intersects(strip.clip))
                d->updateDeck(strip);
    }
}

void RackWindow::resizeEvent(QResizeEvent *event)
{
    UI::AnimatedWidget::resizeEvent(event);
    if (d && (d->horizontal || d->frontPanelTarget))
        d->reflow();
}

void RackWindow::wheelEvent(QWheelEvent *event)
{
    QScrollBar *scroll = nullptr;
    const bool horizontal = (event->modifiers() & Qt::ShiftModifier) ||
                            std::abs(event->angleDelta().x()) > std::abs(event->angleDelta().y());
    if (d->frontPanelTarget)
    {
        const auto key = *d->frontPanelTarget;
        const auto findBar = [&](int role) -> QScrollBar * {
            const auto found = d->controls.find({key, 0, role});
            return found == d->controls.end() ? nullptr : qobject_cast<QScrollBar *>(found->second);
        };
        scroll = horizontal ? findBar(Impl::panelScrollRole) : findBar(1);
        if (!scroll || !scroll->maximum())
            scroll = horizontal ? findBar(1) : findBar(Impl::panelScrollRole);
        if (!scroll || !scroll->maximum())
        {
            event->ignore();
            return;
        }
    }
    else
    {
        scroll = d->horizontal;
        if (!horizontal)
        {
            for (const auto &c : d->columns)
            {
                if (!c.heading.united(c.content).contains(event->position().toPoint()))
                    continue;
                d->select(d->cabinets[c.group].context);
                scroll = c.vertical;
                if (!scroll->maximum())
                    scroll = d->horizontal;
                break;
            }
        }
    }
    const int pixels = event->pixelDelta().isNull()
                           ? (event->angleDelta().x() ? event->angleDelta().x() : event->angleDelta().y()) *
                                 scroll->singleStep() / 120
                           : (event->pixelDelta().x() ? event->pixelDelta().x() : event->pixelDelta().y());
    scroll->setValue(scroll->value() - pixels);
    event->accept();
}

void RackWindow::mousePressEvent(QMouseEvent *event)
{
    if (d->frontPanelTarget)
    {
        UI::AnimatedWidget::mousePressEvent(event);
        return;
    }
    for (const auto &column : d->columns)
    {
        if (column.heading.united(column.content).contains(event->pos()))
        {
            d->select(d->cabinets[column.group].context);
            if (event->button() == Qt::LeftButton && column.heading.contains(event->pos()))
                return;
            break;
        }
    }
    if (!d->press(event))
        UI::AnimatedWidget::mousePressEvent(event);
}

void RackWindow::mouseMoveEvent(QMouseEvent *event)
{
    if (d->frontPanelTarget || !d->move(event))
        UI::AnimatedWidget::mouseMoveEvent(event);
}

void RackWindow::mouseReleaseEvent(QMouseEvent *event)
{
    if (d->frontPanelTarget || !d->release(event))
        UI::AnimatedWidget::mouseReleaseEvent(event);
}

void RackWindow::contextMenuEvent(QContextMenuEvent *event)
{
    if (d->frontPanelTarget || !d->context(event))
        UI::AnimatedWidget::contextMenuEvent(event);
}

void RackWindow::keyPressEvent(QKeyEvent *event)
{
    if (d->frontPanelTarget || !d->key(event))
        UI::AnimatedWidget::keyPressEvent(event);
}

bool RackWindow::event(QEvent *event)
{
    if (d && d->frontPanelTarget)
        return UI::AnimatedWidget::event(event);
    if (d)
    {
        switch (event->type())
        {
        case QEvent::HoverEnter:
        case QEvent::HoverMove: {
            const QPoint next = static_cast<QHoverEvent *>(event)->position().toPoint();
            if (d->hoverPosition != next)
            {
                d->hoverPosition = next;
                if (d->rear && d->cableLayer && d->cableLayer->isVisible())
                    d->cableLayer->requestRepaint();
            }
            break;
        }
        case QEvent::HoverLeave:
        case QEvent::Hide:
        case QEvent::WindowDeactivate:
            if (d->hoverPosition.has_value())
            {
                d->hoverPosition.reset();
                if (d->rear && d->cableLayer && d->cableLayer->isVisible())
                    d->cableLayer->requestRepaint();
            }
            break;
        default:
            break;
        }
    }
    if (d && (event->type() == QEvent::WindowDeactivate || event->type() == QEvent::Hide ||
              (event->type() == QEvent::FocusOut && (d->drag || d->moving))))
        d->cancel();
    if (d && event->type() == QEvent::ToolTip && d->tooltip(static_cast<QHelpEvent *>(event)))
        return true;
    if (d && d->rear && event->type() == QEvent::KeyPress &&
        (static_cast<QKeyEvent *>(event)->key() == Qt::Key_Tab ||
         static_cast<QKeyEvent *>(event)->key() == Qt::Key_Backtab) &&
        d->key(static_cast<QKeyEvent *>(event)))
        return true;
    return UI::AnimatedWidget::event(event);
}

bool RackWindow::eventFilter(QObject *object, QEvent *event)
{
    if (d && d->parameterEvent(object, event))
        return true;
    if (d && event->type() == QEvent::MouseButtonPress)
    {
        auto *mouse = static_cast<QMouseEvent *>(event);
        if (mouse->button() == Qt::LeftButton && object->objectName() == "rack.handle")
        {
            for (const auto &[control, widget] : d->controls)
            {
                if (widget == object)
                {
                    d->startMove(control.key, mapFromGlobal(mouse->globalPosition().toPoint()));
                    return true;
                }
            }
        }
    }
    return UI::AnimatedWidget::eventFilter(object, event);
}
}
