// SPDX-License-Identifier: AGPL-3.0-only
#include <WinJACKNexus/UI/RackStyle.hpp>
#include <WinJACKNexus/UI/ThemeCore.hpp>
#include <WinJACKNexus/UI/ThemeManager.hpp>
#include <QFontMetricsF>
#include <QIconEngine>
#include <QPainter>
#include <QPainterPath>
#include <algorithm>
#include <cmath>

namespace WinJACKNexus::UI::Controls
{
namespace
{
using Icon = RackStyle::Icon;
class RackIcon final : public QIconEngine
{
  public:
    RackIcon(Icon kind, QColor color) : kind_(kind), color_(std::move(color)) {}
    QIconEngine *clone() const override
    {
        return new RackIcon(kind_, color_);
    }
    void paint(QPainter *p, const QRect &area, QIcon::Mode, QIcon::State) override
    {
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        p->translate(area.topLeft());
        p->scale(area.width() / 24.0, area.height() / 24.0);
        p->setPen(QPen(color_, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p->setBrush(Qt::NoBrush);
        switch (kind_)
        {
        case Icon::rack:
            for (int y : {3, 14})
            {
                p->drawRoundedRect(QRectF(2, y, 20, 7), 1, 1);
                p->drawLine(5, y + 3, 8, y + 3);
            }
            break;
        case Icon::front:
            p->drawRoundedRect(QRectF(1.5, 4, 21, 16), 2, 2);
            p->drawEllipse(QPointF(8, 12), 3.5, 3.5);
            p->drawLine(8, 12, 10, 10);
            for (int x : {15, 19})
                p->drawLine(x, 8, x, 16);
            break;
        case Icon::rear: {
            p->drawRoundedRect(QRectF(1.5, 3, 21, 12), 2, 2);
            for (int x : {7, 17})
                p->drawEllipse(QPointF(x, 9), 2.6, 2.6);
            QPainterPath cord;
            cord.moveTo(7, 9);
            cord.cubicTo(7, 26, 17, 26, 17, 9);
            p->drawPath(cord);
            break;
        }
        case Icon::addDevice:
            p->drawRoundedRect(QRectF(2, 3, 20, 8), 1, 1);
            p->drawLine(5, 7, 8, 7);
            p->drawLine(12, 14, 12, 22);
            p->drawLine(8, 18, 16, 18);
            break;
        case Icon::graph:
            p->drawRect(2, 3, 7, 6);
            p->drawRect(15, 15, 7, 6);
            p->drawLine(9, 6, 18, 6);
            p->drawLine(18, 6, 18, 15);
            break;
        case Icon::addKnob:
            p->drawArc(QRectF(2, 3, 16, 16), -28 * 16, 270 * 16);
            p->drawLine(10, 11, 13, 6);
            p->drawLine(14, 18, 22, 18);
            p->drawLine(18, 14, 18, 22);
            break;
        case Icon::editor:
            for (int i = 0; i < 3; ++i)
            {
                int x = 5 + i * 7, y = i == 1 ? 7 : 15;
                p->drawLine(x, 3, x, y - 3);
                p->drawLine(x, y + 3, x, 21);
                p->drawRoundedRect(QRectF(x - 2.5, y - 2.5, 5, 5), 1, 1);
            }
            break;
        case Icon::parameters:
            for (int y : {5, 12, 19})
            {
                p->drawLine(3, y, 5, y);
                p->drawLine(10, y, 21, y);
            }
            break;
        case Icon::more:
        case Icon::handle:
            p->setPen(Qt::NoPen);
            p->setBrush(color_);
            for (int i : {5, 12, 19})
            {
                if (kind_ == Icon::more)
                    p->drawEllipse(QPointF(i, 12), 2, 2);
                else
                    for (int x : {9, 15})
                        p->drawEllipse(QPointF(x, i), 1.6, 1.6);
            }
            break;
        case Icon::window:
            p->drawRoundedRect(QRectF(2, 7, 15, 14), 1, 1);
            p->drawPolyline(QPolygonF{{7, 4}, {7, 2}, {22, 2}, {22, 16}, {20, 16}});
            break;
        case Icon::configure:
            p->drawEllipse(QPointF(12, 12), 6.8, 6.8);
            p->drawEllipse(QPointF(12, 12), 2.4, 2.4);
            p->translate(12, 12);
            for (int i = 0; i < 8; ++i)
            {
                p->drawLine(0, 7, 0, 10);
                p->rotate(45);
            }
            break;
        case Icon::redo:
        case Icon::undo: {
            if (kind_ == Icon::redo)
            {
                p->translate(24, 0);
                p->scale(-1, 1);
            }
            p->drawPolyline(QPolygonF{{9, 3}, {3, 9}, {9, 15}});
            QPainterPath path;
            path.moveTo(3, 9);
            path.lineTo(14, 9);
            path.cubicTo(23, 9, 23, 20, 14, 20);
            p->drawPath(path);
            break;
        }
        case Icon::file:
            p->drawPolyline(QPolygonF{{3, 17}, {3, 5}, {10, 5}, {12, 8}, {20, 8}, {20, 10}});
            p->drawPolygon(QPolygonF{{3, 19}, {6, 11}, {22, 11}, {19, 19}});
            break;
        case Icon::play:
            p->drawPolygon(QPolygonF{{6, 4}, {20, 12}, {6, 20}});
            break;
        case Icon::stop:
            p->drawRoundedRect(QRectF(5, 5, 14, 14), 1, 1);
            break;
        case Icon::remove:
            p->drawLine(5, 5, 19, 19);
            p->drawLine(5, 19, 19, 5);
            break;
        }
        p->restore();
    }

  private:
    Icon kind_;
    QColor color_;
};

// Use the same keyboard, accessibility and checked-state contract as the
// other icon actions. The lit end sits lower in the bezel when pressed.
class RackRocker final : public IconActionButton
{
  public:
    RackRocker(const RackStyle &style, QWidget *parent) : IconActionButton(parent), s(style)
    {
        setCheckable(true);
        setFocusPolicy(Qt::StrongFocus);
        setToolButtonStyle(Qt::ToolButtonIconOnly);
    }

  protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.scale(width() / 54.0, height() / 32.0);
        const bool on = isEnabled() && isChecked();
        const auto rim = hasFocus() || underMouse() ? s.rockerFocus : s.rockerEdge;
        const QPointF lamp(9, 16);
        drawMarker(p, lamp, 6.5, s.rockerShadow, s.pilotRim);
        QRadialGradient glass(lamp - QPointF(1, 1), 6.3);
        glass.setColorAt(0, on ? s.pilotGlint : s.pilotRim);
        glass.setColorAt(0.45, on ? s.pilotLit : s.pilotDark);
        glass.setColorAt(1, s.pilotDark);
        drawMarker(p, lamp, 4.8, glass, s.rockerShadow);

        drawSurface(p, {19.5, 1.5, 33, 29}, s.rockerRim, rim, s.radius);
        drawSurface(p, {22, 4, 28, 24}, s.rockerShadow, s.rockerShadow, s.radius);
        p.translate(36, 16);
        const qreal tilt = isDown() ? 0 : on ? 2 : -2;
        QPolygonF face{{-12, -10 + tilt}, {12, -10 - tilt}, {12, 10 + tilt}, {-12, 10 - tilt}};
        QLinearGradient enamel(-12, 0, 12, 0);
        const auto body = on ? s.rockerOn : s.rockerOff;
        enamel.setColorAt(0, on ? s.rockerShadow : s.rockerEdge);
        enamel.setColorAt(0.25, body);
        enamel.setColorAt(0.75, body);
        enamel.setColorAt(1, on ? s.rockerEdge : s.rockerShadow);
        p.setBrush(enamel);
        p.setPen(QPen(s.rockerShadow, 1));
        p.drawPolygon(face);
        p.setPen(QPen(s.rockerText, 1.5, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        p.drawLine(QPointF(-6, -3), QPointF(-6, 3));
        p.drawEllipse(QPointF(5.5, 0), 2.7, 2.7);
    }

  private:
    RackStyle s;
};
}

RackStyle::RackStyle(const QWidget &owner) : base(owner.font())
{
    const auto role = [&](const char *name, const char *scope, const char *parent, const char *defaultColor) {
        return themeTokenColor("module-winjacknexus-patchbay", QStringLiteral("rack-") + name,
                               themeTokenColor(scope, parent, QColor(defaultColor)));
    };
    bg = role("bg", "global", "surface-window", "#11181a");
    rail = role("rail", "global", "surface-raised", "#263437");
    slot = role("slot", "global", "control-knob-background-base", "#0b1929");
    screw = role("screw", "patchbay", "node-card-border", "#4b5f73");
    blank = role("blank", "patchbay", "overview-surface", "#101820");
    front = role("front", "global", "surface-panel", "#1b2527");
    rear = role("rear", "global", "surface-raised", "#263437");
    header = role("header", "patchbay", "surface-toolbar", "#22313f");
    edge = role("edge", "patchbay", "node-card-border", "#4b5f73");
    border = role("border", "global", "border-normal", "#3b4d4d");
    text = role("text", "global", "text-primary", "#e7f0ec");
    muted = role("muted", "global", "text-muted", "#9aada5");
    accent = role("accent", "global", "accent-primary", "#43c7a8");
    amber = role("amber", "global", "accent-secondary", "#e0a04a");
    danger = role("danger", "global", "state-danger", "#ee6b67");
    success = role("success", "global", "state-success", "#6fd08c");
    in = role("in", "patchbay", "node-port-audio-input-color", "#66bb6a");
    out = role("out", "patchbay", "node-port-audio-output-color", "#66bb6a");
    plug = role("plug", "global", "meter-level-label", "#afc7e5");
    boundary = role("boundary", "patchbay", "node-card-selected-border", "#81d4fa");
    cableAudio = role("cable-audio", "patchbay", "node-wire-audio-color", "#66bb6a");
    cableMidi = role("cable-midi", "patchbay", "node-wire-midi-color", "#ef5350");
    cableControl = role("cable-control", "global", "accent-secondary", "#e0a04a");
    cableShadow = role("cable-shadow", "global", "control-knob-background-base", "#0b1929");
    cableFocus = role("cable-focus", "patchbay", "node-wire-audio-selected", "#a8e5aa");
    cableMuted = role("cable-muted", "patchbay", "node-wire-audio-invalid", "#395d3a");
    cableHighlight = role("cable-highlight", "global", "meter-level-peak", "#f7fbff");
    socketWall = role("socket-wall", "global", "control-knob-background-base", "#0b1929");
    socketRim = role("socket-rim", "patchbay", "node-card-border", "#4b5f73");
    plugShell = role("plug-shell", "patchbay", "node-card-background", "#263542");
    plugMetal = role("plug-metal", "global", "meter-level-label", "#afc7e5");
    plugMetalLight = role("plug-metal-light", "global", "meter-level-peak", "#f7fbff");
    plugBoot = role("plug-boot", "global", "surface-window", "#11181a");
    plugRib = role("plug-rib", "global", "border-normal", "#3b4d4d");
    plugShadow = role("plug-shadow", "patchbay", "overview-surface", "#101820");
    plugHighlight = role("plug-highlight", "global", "text-primary", "#e7f0ec");
    plugInsulator = role("plug-insulator", "global", "surface-window", "#11181a");
    cablePreview = role("cable-preview", "global", "accent-primary", "#43c7a8");
    cableHover = role("cable-hover", "patchbay", "node-wire-audio-hover", "#89d48c");
    cableEdge = role("cable-edge", "global", "surface-window", "#11181a");
    cableInvalid = role("cable-invalid", "global", "state-danger", "#ee6b67");
    cableMidiFocus = role("cable-midi-focus", "patchbay", "node-wire-midi-selected", "#f79c9a");
    cableMidiHover = role("cable-midi-hover", "patchbay", "node-wire-midi-hover", "#f47775");
    cableMidiMuted = role("cable-midi-muted", "patchbay", "node-wire-midi-invalid", "#743735");
    plate = role("power-plate", "global", "surface-panel", "#1b2527");
    plateInk = role("power-ink", "global", "text-primary", "#e7f0ec");
    plateLabel = role("power-label", "global", "text-muted", "#9aada5");
    plateEdge = role("power-plate-edge", "patchbay", "node-card-border", "#4b5f73");
    dcSocket = role("dc-socket", "global", "control-knob-background-base", "#0b1929");
    dcSocketRim = role("dc-socket-rim", "patchbay", "node-card-border", "#4b5f73");
    dcHousing = role("dc-housing", "patchbay", "node-card-background", "#263542");
    dcGrip = role("dc-grip", "global", "border-normal", "#3b4d4d");
    dcCollar = role("dc-collar", "global", "meter-level-label", "#afc7e5");
    dcCable = role("dc-cable", "global", "surface-window", "#11181a");
    dcShadow = role("dc-shadow", "patchbay", "overview-surface", "#101820");
    dcShine = role("dc-highlight", "global", "meter-level-peak", "#f7fbff");
    pilotRim = role("pilot-rim", "patchbay", "node-card-border", "#4b5f73");
    pilotLit = role("pilot-lit", "global", "state-success", "#6fd08c");
    pilotDark = role("pilot-dark", "global", "control-knob-background-base", "#0b1929");
    pilotGlint = role("pilot-glint", "global", "meter-level-peak", "#f7fbff");
    rockerRim = role("rocker-rim", "global", "control-knob-background-base", "#0b1929");
    rockerOn = role("rocker-on", "patchbay", "node-wire-midi-color", "#ef5350");
    rockerOff = role("rocker-off", "patchbay", "node-card-border", "#4b5f73");
    rockerShadow = role("rocker-shadow", "patchbay", "overview-surface", "#101820");
    rockerEdge = role("rocker-edge", "global", "meter-level-label", "#afc7e5");
    rockerText = role("rocker-text", "global", "meter-level-peak", "#f7fbff");
    rockerFocus = role("rocker-focus", "global", "accent-primary", "#43c7a8");
    lcdFrame = role("lcd-frame", "global", "control-knob-background-base", "#0b1929");
    lcdRim = role("lcd-rim", "patchbay", "node-card-border", "#4b5f73");
    lcdSurface = role("lcd-surface", "patchbay", "overview-surface", "#101820");
    lcdTrack = role("lcd-track", "global", "surface-raised", "#263437");
    lcdText = role("lcd-text", "global", "text-primary", "#e7f0ec");
    lcdLabel = role("lcd-label", "global", "meter-level-label", "#afc7e5");
    lcdReference = role("lcd-reference", "global", "accent-primary", "#43c7a8");
    lcdCeiling = role("lcd-ceiling", "global", "accent-secondary", "#e0a04a");
    ventRecess = role("vent-recess", "global", "control-knob-background-base", "#0b1929");
    ventEdge = role("vent-edge", "patchbay", "node-card-border", "#4b5f73");
    fanBlade = role("fan-blade", "global", "border-normal", "#3b4d4d");
    fanRim = role("fan-rim", "global", "surface-window", "#11181a");
    fanGuard = role("fan-guard", "global", "text-muted", "#9aada5");
    fanHub = role("fan-hub", "global", "surface-panel", "#1b2527");
    if (const auto *core = ThemeManager::installedThemeCore())
    {
        if (const auto snapshot = core->snapshot())
        {
            auto size = [&](const char *role, double initial, double low, double high) {
                const auto value =
                    snapshot->value(QStringLiteral("--wjn-theme-module-winjacknexus-patchbay-rack-") + role);
                bool ok{};
                const double number = value.chopped(value.endsWith("px") ? 2 : 1).toDouble(&ok);
                const double pixels = value.endsWith('%') ? initial * number / 100.0 : number;
                return ok ? std::clamp(pixels, low, high) : initial;
            };
            gap = qRound(size("gap", gap, 4, 32));
            railWidth = qRound(size("rail-width", railWidth, 24, 44));
            radius = qRound(size("radius", radius, 0, 12));
            cableWidth = size("cable-width", cableWidth, 1.5, 8);
            hitWidth = qRound(size("hit-width", hitWidth, 14, 36));
            titleSize = qRound(size("title-size", titleSize, 12, 20));
            labelSize = qRound(size("label-size", labelSize, 10, 17));
            readoutSize = qRound(size("readout-size", readoutSize, 9, 15));
            plugRadius = size("plug-radius", plugRadius, 5, 10);
            socketRadius = size("socket-radius", socketRadius, 7, 12);
            bootLength = size("boot-length", bootLength, 11, 21);
            cableShadowWidth = size("cable-shadow-width", cableShadowWidth, 0, 10);
            cableHighlightWidth = size("cable-highlight-width", cableHighlightWidth, 0, 5);
            cableShadowOffset = size("cable-shadow-offset", cableShadowOffset, 0, 8);
            plugMetalWidth = size("plug-metal-width", plugMetalWidth, 0.5, 3);
            bootRibWidth = size("boot-rib-width", bootRibWidth, 0.5, 3);
            auto opacity = [&](const char *name, qreal fallback) {
                const auto value =
                    snapshot->value(QStringLiteral("--wjn-theme-module-winjacknexus-patchbay-rack-") + name);
                bool valid{};
                const qreal alpha = value.toDouble(&valid);
                return valid ? std::clamp(alpha, 0.0, 1.0) : fallback;
            };
            cableShadowOpacity = opacity("cable-shadow-opacity", cableShadowOpacity);
            cableHighlightOpacity = opacity("cable-highlight-opacity", cableHighlightOpacity);
            cableUnselectedOpacity = opacity("cable-unselected-opacity", cableUnselectedOpacity);
            plugHighlightOpacity = opacity("plug-highlight-opacity", plugHighlightOpacity);
            plugShadowOpacity = opacity("plug-shadow-opacity", plugShadowOpacity);
        }
    }
    auto level = [](const char *role, const QColor &fallback) {
        return themeTokenColor("global", QStringLiteral("meter-level-") + role, fallback);
    };
    meter.vertical = true;
    meter.peakColor = level("peak", meter.peakColor);
    meter.border = level("border", meter.border);
    meter.tickColor = level("tick", meter.tickColor);
    meter.labelColor = level("label", meter.labelColor);
    const char *zones[] = {"low", "mid", "high"};
    for (int i = 0; i < 3; ++i)
    {
        auto &zone = meter.zones[i];
        const auto name = QByteArray("zone-") + zones[i];
        zone.active = level((name + "-active").constData(), zone.active);
        zone.inactive = level((name + "-inactive").constData(), zone.inactive);
    }
}

QIcon RackStyle::icon(Icon kind) const
{
    const auto color = (kind == Icon::rack || kind == Icon::graph) ? accent : text;
    return QIcon(new RackIcon(kind, color));
}

void RackStyle::apply(QAbstractButton *button) const
{
    button->setProperty("accentColor", accent);
    button->setProperty("surfaceColor", rail);
    button->setProperty("borderColor", border);
    button->setProperty("textColor", text);
    button->setFont(font(Face::label));
    button->setFocusPolicy(Qt::StrongFocus);
}

PowerButton *RackStyle::powerButton(QWidget *parent) const
{
    auto *button = new PowerButton({rail, border, accent, muted, text}, parent);
    button->setFont(font(Face::label));
    return button;
}

IconActionButton *RackStyle::rockerButton(QWidget *parent) const
{
    return new RackRocker(*this, parent);
}

void RackStyle::drawDcPlug(QPainter &p, QPointF center) const
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.translate(center);
    drawSurface(p, {-14, -12, 29, 24}, dcSocket, dcSocketRim, radius);
    drawSurface(p, {-12, -10, 25, 20}, dcShadow, dcSocket, radius);
    p.setBrush(Qt::NoBrush);
    // Fade all three strokes as the cord bends back toward the mounting rail.
    QPainterPath wire;
    wire.moveTo(13, 0);
    wire.cubicTo(28, 0, 35, 10, 48, 9);
    wire.cubicTo(56, 8, 59, 4, 62, -3);
    auto strand = [&](QColor color, qreal size, qreal y) {
        QLinearGradient fade(16, 0, 62, 0);
        fade.setColorAt(0, color);
        fade.setColorAt(0.5, color);
        color.setAlpha(0);
        fade.setColorAt(1, color);
        p.setPen(QPen(QBrush(fade), size, Qt::SolidLine, Qt::RoundCap));
        p.drawPath(wire.translated(0, y));
    };
    strand(dcShadow, 6.2, 1);
    strand(dcCable, 5.4, 0);
    strand(dcGrip, 1.1, -1.1);
    drawMarker(p, {0, 1}, 10, dcShadow, dcGrip);
    QLinearGradient metal(-6, -7, 6, 7);
    metal.setColorAt(0, dcShine);
    metal.setColorAt(0.52, dcCollar);
    metal.setColorAt(1, dcGrip);
    drawMarker(p, {}, 8.6, metal, dcShadow);
    QLinearGradient barrel(0, -6, 0, 6);
    barrel.setColorAt(0, dcShadow);
    barrel.setColorAt(0.35, dcGrip);
    barrel.setColorAt(0.7, dcHousing);
    barrel.setColorAt(1, dcShadow);
    drawSurface(p, {6, -4.5, 14, 9}, barrel, dcShadow, radius);
    for (int x : {9, 12, 15, 18})
    {
        p.setPen(QPen(dcShadow, 2.0));
        p.drawLine(x, -4, x, 4);
        p.setPen(QPen(dcGrip, 1.35));
        p.drawLine(x - 1, -4, x - 1, 3);
    }
    drawSurface(p, {-6.5, -6.5, 16, 13}, barrel, dcShadow, radius);
    QRadialGradient cap(-2, -3, 9);
    cap.setColorAt(0, dcGrip);
    cap.setColorAt(0.6, dcHousing);
    cap.setColorAt(1, dcShadow);
    drawMarker(p, {}, 6, cap, dcShadow);
    p.setPen(QPen(dcCollar, 0.9, Qt::SolidLine, Qt::RoundCap));
    p.drawArc(QRectF(-5, -5, 10, 10), 85 * 16, 64 * 16);
    p.restore();
}

QFont RackStyle::font(Face face, bool bold) const
{
    auto result = base;
    result.setPixelSize(face == Face::title ? titleSize : face == Face::readout ? readoutSize : labelSize);
    result.setWeight(bold ? QFont::DemiBold : QFont::Normal);
    if (face == Face::readout)
        result.setStyleHint(QFont::Monospace);
    return result;
}

void RackStyle::drawSegmentNumber(QPainter &p, const QRectF &bounds, const QString &number,
                                  const QColor &color) const
{
    if (number.isEmpty() || bounds.width() <= 0.0 || bounds.height() <= 0.0)
        return;

    constexpr qreal kDigitW = 0.56;
    constexpr qreal kDotW = 0.20;
    constexpr qreal kSpaceW = 0.24;
    constexpr qreal kGap = 0.14;
    constexpr unsigned char kDigitMasks[10] = {
        0x3Fu, 0x06u, 0x5Bu, 0x4Fu, 0x66u, 0x6Du, 0x7Du, 0x07u, 0x7Fu, 0x6Fu,
    };
    static const QPolygonF kSegments[7] = {
        QPolygonF{{0.085, 0.06}, {0.145, 0.00}, {0.415, 0.00}, {0.475, 0.06}, {0.415, 0.12}, {0.145, 0.12}},
        QPolygonF{{0.50, 0.085}, {0.56, 0.145}, {0.56, 0.415}, {0.50, 0.475}, {0.44, 0.415}, {0.44, 0.145}},
        QPolygonF{{0.50, 0.525}, {0.56, 0.585}, {0.56, 0.855}, {0.50, 0.915}, {0.44, 0.855}, {0.44, 0.585}},
        QPolygonF{{0.085, 0.94}, {0.145, 0.88}, {0.415, 0.88}, {0.475, 0.94}, {0.415, 1.00}, {0.145, 1.00}},
        QPolygonF{{0.06, 0.525}, {0.12, 0.585}, {0.12, 0.855}, {0.06, 0.915}, {0.00, 0.855}, {0.00, 0.585}},
        QPolygonF{{0.06, 0.085}, {0.12, 0.145}, {0.12, 0.415}, {0.06, 0.475}, {0.00, 0.415}, {0.00, 0.145}},
        QPolygonF{{0.085, 0.50}, {0.145, 0.44}, {0.415, 0.44}, {0.475, 0.50}, {0.415, 0.56}, {0.145, 0.56}},
    };

    auto advance = [](QChar ch) -> qreal {
        if (ch == QLatin1Char('.'))
            return kDotW;
        if (ch == QLatin1Char(' '))
            return kSpaceW;
        if ((ch >= QLatin1Char('0') && ch <= QLatin1Char('9')) || ch == QLatin1Char('-'))
            return kDigitW;
        return 0.0;
    };

    qreal totalUnits = 0.0;
    int count = 0;
    for (QChar ch : number)
    {
        const qreal adv = advance(ch);
        if (adv <= 0.0)
            continue;
        if (count++ > 0)
            totalUnits += kGap;
        totalUnits += adv;
    }
    if (count == 0)
        return;

    const qreal scale = std::min(bounds.height(), bounds.width() / totalUnits);
    const qreal startX = bounds.left() + (bounds.width() - totalUnits * scale) * 0.5;
    const qreal startY = bounds.top() + (bounds.height() - scale) * 0.5;
    QColor unlit = lcdTrack;
    unlit.setAlphaF(0.45);

    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    p.translate(startX, startY);
    p.scale(scale, scale);

    qreal x = 0.0;
    bool first = true;
    for (QChar ch : number)
    {
        const qreal adv = advance(ch);
        if (adv <= 0.0)
            continue;
        if (!first)
            x += kGap;
        first = false;

        if (ch == QLatin1Char('.'))
        {
            p.setBrush(color);
            p.drawEllipse(QPointF(x + kDotW * 0.5, 0.935), 0.065, 0.065);
        }
        else if (ch != QLatin1Char(' '))
        {
            const unsigned char mask = (ch == QLatin1Char('-')) ? 0x40u : kDigitMasks[ch.unicode() - '0'];
            for (int s = 0; s < 7; ++s)
            {
                p.setBrush((mask & (1u << s)) != 0u ? color : unlit);
                p.drawPolygon(kSegments[s].translated(x, 0.0));
            }
        }
        x += adv;
    }
    p.restore();
}

void RackStyle::drawLoadDisplay(QPainter &p, const QRectF &bounds, const QString &label,
                                std::span<const float> history, const QColor &color, bool physical) const
{
    if (bounds.width() <= 0.0 || bounds.height() <= 0.0)
        return;

    const bool hasCurrent = !history.empty() && std::isfinite(history.back()) && history.back() >= 0.0f;
    const qreal clampedRatio =
        hasCurrent ? std::clamp<qreal>(static_cast<qreal>(history.back()) / 100.0, 0.0, 1.0) : 0.0;
    const QString numText = hasCurrent ? QString::number(qRound(history.back())) : QStringLiteral("-");
    const qreal corner = static_cast<qreal>(radius);

    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);

    if (physical)
    {
        drawSurface(p, bounds, lcdFrame, lcdRim, corner);
        const qreal bezel = std::min({bounds.width() * 0.1, bounds.height() * 0.1, 4.0});
        const QRectF screen = bounds.adjusted(bezel, bezel, -bezel, -bezel);
        const qreal innerCorner = std::max<qreal>(0.0, corner - 1.0);
        drawSurface(p, screen, lcdSurface, lcdFrame, innerCorner);

        const qreal padX = std::min(screen.width() * 0.06, 8.0);
        const qreal padY = std::min(screen.height() * 0.06, 6.0);
        const QRectF content = screen.adjusted(padX, padY, -padX, -padY);
        const qreal headerH = std::min<qreal>(content.height() * 0.22, labelSize + 4.0);
        const qreal barH = std::min<qreal>(content.height() * 0.16, 12.0);
        const qreal gapY = std::min<qreal>(content.height() * 0.05, 5.0);

        QFont labelFont = font(Face::label, true);
        labelFont.setPixelSize(std::clamp(qRound(headerH * 0.78), 1, labelSize));
        const QRectF labelRect(content.left(), content.top(), content.width(), headerH);
        drawElidedText(p, labelRect, label, labelFont, lcdLabel, Qt::AlignLeft | Qt::AlignVCenter);

        const qreal midTop = labelRect.bottom() + gapY;
        const qreal midH = std::max<qreal>(0.0, content.bottom() - barH - gapY - midTop);
        const QRectF midRect(content.left(), midTop, content.width(), midH);

        QFont pctFont = font(Face::readout, true);
        pctFont.setPixelSize(std::clamp(qRound(midH * 0.36), 1, readoutSize));
        const qreal pctW = QFontMetricsF(pctFont, p.device()).horizontalAdvance(QStringLiteral("%")) + 2.0;
        const qreal pctGap = std::min<qreal>(midRect.width() * 0.03, 4.0);
        const qreal numW = std::max<qreal>(0.0, midRect.width() - pctW - pctGap);
        const qreal numH = midRect.height() * 0.84;
        const QRectF numRect(midRect.left(), midRect.center().y() - numH * 0.5, numW, numH);
        drawSegmentNumber(p, numRect, numText, color);

        p.setFont(pctFont);
        p.setPen(color);
        p.drawText(QRectF(numRect.right() + pctGap, numRect.top(), pctW, numRect.height()),
                   Qt::AlignLeft | Qt::AlignBottom, QStringLiteral("%"));

        constexpr int kSegments = 25;
        const QRectF barRect(content.left(), content.bottom() - barH, content.width(), barH);
        const qreal segGap = std::min<qreal>(barRect.width() * 0.012, 2.0);
        const qreal segW = std::max<qreal>(0.0, (barRect.width() - segGap * (kSegments - 1)) / kSegments);
        const int lit = hasCurrent ? std::clamp(qRound(clampedRatio * kSegments), 0, kSegments) : 0;
        const qreal segR = std::min<qreal>(corner, 1.0);
        p.setPen(Qt::NoPen);
        for (int i = 0; i < kSegments; ++i)
        {
            p.setBrush(i < lit ? color : lcdTrack);
            p.drawRoundedRect(
                QRectF(barRect.left() + i * (segW + segGap), barRect.top(), segW, barRect.height()), segR,
                segR);
        }
        drawDisplayFinish(p, screen, innerCorner);
    }
    else
    {
        drawSurface(p, bounds, rail, border, corner);
        const qreal padX = std::min(bounds.width() * 0.065, 10.0);
        const qreal padY = std::min(bounds.height() * 0.06, 8.0);
        const QRectF content = bounds.adjusted(padX, padY, -padX, -padY);
        const qreal headerH = std::min<qreal>(content.height() * 0.18, labelSize + 4.0);
        const qreal trendH = std::min<qreal>(content.height() * 0.24, 30.0);
        const qreal gapY = std::min<qreal>(content.height() * 0.04, 5.0);

        QFont labelFont = font(Face::label, true);
        labelFont.setPixelSize(std::clamp(qRound(headerH * 0.78), 1, labelSize));
        QFont spanFont = font(Face::readout, false);
        spanFont.setPixelSize(std::clamp(qRound(headerH * 0.72), 1, readoutSize));
        const qreal spanW =
            std::min(content.width() * 0.4,
                     QFontMetricsF(spanFont, p.device()).horizontalAdvance(QStringLiteral("60 s")) + 4.0);
        const QRectF labelRect(content.left(), content.top(),
                               std::max<qreal>(0.0, content.width() - spanW - 4.0), headerH);
        const QRectF spanRect(content.right() - spanW, content.top(), spanW, headerH);
        drawElidedText(p, labelRect, label, labelFont, text, Qt::AlignLeft | Qt::AlignVCenter);
        drawElidedText(p, spanRect, QStringLiteral("60 s"), spanFont, muted,
                       Qt::AlignRight | Qt::AlignVCenter);

        const qreal arcTop = labelRect.bottom() + gapY;
        const qreal arcAvailH = std::max<qreal>(0.0, content.bottom() - trendH - gapY - arcTop);
        const qreal diameter = std::min(content.width() * 0.62, arcAvailH);
        const qreal strokeW = std::min<qreal>(diameter * 0.11, 5.0);
        const qreal arcSize = std::max<qreal>(0.0, diameter - strokeW);
        const QRectF arcRect(content.center().x() - arcSize * 0.5, arcTop + (arcAvailH - arcSize) * 0.5,
                             arcSize, arcSize);

        if (arcSize > 0.0 && strokeW > 0.0)
        {
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(lcdFrame, strokeW, Qt::SolidLine, Qt::RoundCap));
            p.drawArc(arcRect, 225 * 16, -270 * 16);
            if (hasCurrent && clampedRatio > 0.0)
            {
                p.setPen(QPen(color, strokeW, Qt::SolidLine, Qt::RoundCap));
                p.drawArc(arcRect, 225 * 16, -qRound(270.0 * clampedRatio * 16.0));
            }
        }

        const QString valueText = hasCurrent ? (numText + QLatin1Char('%')) : numText;
        QFont valueFont = font(Face::readout, true);
        const int basePx = std::clamp(qRound(diameter * 0.27), 1, readoutSize);
        valueFont.setPixelSize(basePx);
        const qreal innerW = std::max<qreal>(1.0, arcRect.width() - strokeW * 1.2);
        const qreal textW = QFontMetricsF(valueFont, p.device()).horizontalAdvance(valueText);
        if (textW > innerW && basePx > 1)
            valueFont.setPixelSize(std::max(1, static_cast<int>(basePx * innerW / textW)));
        p.setFont(valueFont);
        p.setPen(text);
        p.drawText(arcRect, Qt::AlignCenter, valueText);

        const QRectF trendRect(content.left(), content.bottom() - trendH, content.width(), trendH);
        p.setPen(QPen(lcdFrame, 1.0));
        p.drawLine(trendRect.bottomLeft(), trendRect.bottomRight());

        constexpr std::size_t kWindow = 60;
        const auto samples = history.size() > kWindow ? history.last(kWindow) : history;
        if (!samples.empty() && trendRect.width() > 1.0 && trendRect.height() > 1.0)
        {
            const std::size_t offset = kWindow - samples.size();
            QPainterPath path;
            bool inSeg = false;
            for (std::size_t i = 0; i < samples.size(); ++i)
            {
                const float sample = samples[i];
                if (!std::isfinite(sample) || sample < 0.0f)
                {
                    inSeg = false;
                    continue;
                }
                const qreal ratio = std::clamp<qreal>(static_cast<qreal>(sample) / 100.0, 0.0, 1.0);
                const qreal x = trendRect.left() + trendRect.width() * static_cast<qreal>(offset + i) /
                                                       static_cast<qreal>(kWindow - 1);
                const qreal y = trendRect.bottom() - ratio * trendRect.height();
                if (!inSeg)
                {
                    path.moveTo(x, y);
                    inSeg = true;
                }
                else
                {
                    path.lineTo(x, y);
                }
            }
            if (!path.isEmpty())
            {
                CurveStyle curve;
                curve.stroke = color;
                curve.width = 1.75;
                curve.showFill = false;
                curve.showStroke = true;
                p.setBrush(Qt::NoBrush);
                drawCurvePath(p, path, curve);
            }
        }
    }

    p.restore();
}
}
