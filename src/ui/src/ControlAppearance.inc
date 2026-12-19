// SPDX-License-Identifier: AGPL-3.0-only
namespace
{
constexpr auto appearanceKey = "wjn.controls.appearance";
constexpr auto meterDisplayKey = "wjn.controls.meterDisplay";
thread_local const PaintAppearance *paintBinding = nullptr;

template <class Option> void setVisualOption(QWidget *widget, const char *key, Option option)
{
    if (!widget || widget->property(key).toInt() == int(option))
        return;
    widget->setProperty(key, option == Option::inherit ? QVariant{} : QVariant(int(option)));
    widget->update();
    for (auto *child : widget->findChildren<QWidget *>())
        if (child->window() == widget->window())
            child->update();
}

template <class Option> Option visualOption(const QWidget *widget, const char *key, Option fallback)
{
    for (auto *item = widget; item; item = item->parentWidget())
    {
        const auto option = Option(item->property(key).toInt());
        if (option != Option::inherit)
            return option;
        if (item->isWindow())
            break;
    }
    return fallback;
}

MeterDisplay defaultMeterDisplay(Appearance mode)
{
    return mode == Appearance::hardware ? MeterDisplay::segmented : MeterDisplay::continuous;
}
}

void setAppearance(QWidget *widget, Appearance mode)
{
    setVisualOption(widget, appearanceKey, mode);
}

Appearance appearance(const QWidget *widget)
{
    return visualOption(widget, appearanceKey, Appearance::digital);
}

void setMeterDisplay(QWidget *widget, MeterDisplay display)
{
    setVisualOption(widget, meterDisplayKey, display);
}

MeterDisplay meterDisplay(const QWidget *widget)
{
    return visualOption(widget, meterDisplayKey, defaultMeterDisplay(appearance(widget)));
}

PaintAppearance::PaintAppearance(QPainter &painter, const QWidget *owner)
    : PaintAppearance(painter, appearance(owner), meterDisplay(owner))
{
}

PaintAppearance::PaintAppearance(QPainter &painter, Appearance mode, MeterDisplay display)
    : painter_(&painter), previous_(paintBinding),
      appearance_(mode == Appearance::inherit ? appearanceFor(painter) : mode),
      display_(display == MeterDisplay::inherit ? defaultMeterDisplay(appearance_) : display)
{
    paintBinding = this;
}

PaintAppearance::~PaintAppearance()
{
    paintBinding = previous_;
}

Appearance PaintAppearance::appearanceFor(const QPainter &painter)
{
    for (auto *it = paintBinding; it; it = it->previous_)
        if (it->painter_ == &painter)
            return it->appearance_;
    return appearance(dynamic_cast<const QWidget *>(painter.device()));
}

MeterDisplay PaintAppearance::meterDisplayFor(const QPainter &painter)
{
    for (auto *it = paintBinding; it; it = it->previous_)
        if (it->painter_ == &painter)
            return it->display_;
    return meterDisplay(dynamic_cast<const QWidget *>(painter.device()));
}

namespace
{
bool hardware(const QPainter &painter)
{
    return PaintAppearance::appearanceFor(painter) == Appearance::hardware;
}

struct Material
{
#define WJN_CONTROL_COLOR(member, name, value, desc) QColor member;
#define WJN_CONTROL_POSITION(member, name, value, desc) qreal member;
#define WJN_CONTROL_OPACITY(member, name, value, desc) qreal member;
#include "ControlMaterial.inc"
#undef WJN_CONTROL_COLOR
#undef WJN_CONTROL_POSITION
#undef WJN_CONTROL_OPACITY

    explicit Material(const ThemeSnapshot *snapshot)
    {
        const auto read = [&](const char *name, const char *fallback) {
            const QString key = QStringLiteral("--wjn-theme-controls-") + QLatin1StringView(name);
            return snapshot && snapshot->hasValue(key) ? snapshot->value(key) : QString::fromLatin1(fallback);
        };
        const auto color = [&](const QString &value) {
            if (!value.startsWith("var("))
                return parsedThemeColor(value, {});
            // The shared controls are also usable before the application installs a theme.
            const auto role = value.contains("text-primary")     ? QPalette::WindowText
                              : value.contains("border-normal")  ? QPalette::Mid
                              : value.contains("surface-raised") ? QPalette::Button
                                                                 : QPalette::Base;
            return QApplication::palette().color(role);
        };
        const auto length = [](const QString &value, const char *fallback) {
            const auto pixels = value.endsWith("px") ? value : QString::fromLatin1(fallback);
            return std::clamp(pixels.chopped(2).toDouble(), 0.0, 32.0);
        };
#define WJN_CONTROL_COLOR(member, name, value, desc) member = color(read(name, value));
#define WJN_CONTROL_POSITION(member, name, value, desc) member = length(read(name, value), value);
#define WJN_CONTROL_OPACITY(member, name, value, desc) member = read(name, value).toDouble();
#include "ControlMaterial.inc"
#undef WJN_CONTROL_COLOR
#undef WJN_CONTROL_POSITION
#undef WJN_CONTROL_OPACITY
    }
};

const Material &material()
{
    const auto *core = ThemeManager::installedThemeCore();
    const auto snapshot = core ? core->snapshot() : QSharedPointer<const ThemeSnapshot>{};
    static thread_local QWeakPointer<const ThemeSnapshot> previous;
    static thread_local std::optional<Material> result;
    static thread_local bool themed = false;
    if (!result || themed != bool(snapshot) || previous.toStrongRef() != snapshot)
    {
        result.emplace(snapshot.data());
        previous = snapshot;
        themed = bool(snapshot);
    }
    return *result;
}

// Add relief over the caller's own fill, so module accents, custom fader colours
// and semitransparent theme layers remain independent from the material.
void relief(QPainter &p, const QRectF &r, qreal radius, bool inset = false)
{
    if (!hardware(p) || r.width() < 3 || r.height() < 3)
        return;
    const auto &m = material();
    p.save();
    QLinearGradient tint(r.topLeft(), r.bottomLeft());
    tint.setColorAt(0, inset ? m.faceShade : m.faceLight);
    tint.setColorAt(0.46, Qt::transparent);
    tint.setColorAt(1, inset ? m.faceLight : m.faceShade);
    const auto rect = r.adjusted(m.edge, m.edge, -m.edge, -m.edge);
    if (!rect.isEmpty())
    {
        QLinearGradient rim(rect.topLeft(), rect.bottomLeft());
        rim.setColorAt(0, inset ? m.shade : m.light);
        rim.setColorAt(0.55, Qt::transparent);
        rim.setColorAt(1, inset ? m.light : m.shade);
        p.setPen(m.edge > 0 ? QPen(rim, m.edge) : QPen(Qt::NoPen));
        p.setBrush(tint);
        const auto inner = std::max(0.0, radius - m.edge);
        p.drawRoundedRect(rect, inner, inner);
    }
    p.restore();
}

void finishLens(QPainter &p, QPointF center, qreal radius)
{
    if (!hardware(p) || radius < 2)
        return;
    const auto &m = material();
    p.save();
    QRadialGradient light(center, radius, center - QPointF(radius * 0.38, radius * 0.45));
    light.setColorAt(0, m.lamp);
    light.setColorAt(0.4, Qt::transparent);
    light.setColorAt(1, m.shade);
    p.setPen(Qt::NoPen);
    p.setBrush(light);
    p.drawEllipse(center, radius, radius);
    p.restore();
}

void hardwareDial(QPainter &p, QPointF center, qreal radius, double amount, bool bipolar,
                  const Palette &colors)
{
    const auto &m = material();
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.translate(center);
    p.setPen(Qt::NoPen);
    p.setBrush(m.well);
    p.drawEllipse(QPointF(), radius, radius);
    const qreal width = std::min(radius * 0.22, m.arc);
    const qreal ring = radius - width / 2;
    const QRectF scale(-ring, -ring, ring * 2, ring * 2);
    p.setBrush(Qt::NoBrush);
    if (width > 0)
    {
        p.setPen(QPen(m.ring, width, Qt::SolidLine, Qt::RoundCap));
        p.drawArc(scale, 225 * 16, -270 * 16);
        const int start = bipolar ? 90 : 225;
        const int sweep = qRound((225 - 270 * amount - start) * 16);
        if (sweep)
        {
            p.setPen(QPen(colors.accent, width, Qt::SolidLine, Qt::RoundCap));
            p.drawArc(scale, start * 16, sweep);
        }
    }
    const auto cap = std::max(radius * 0.4, radius - width - std::min(radius * 0.15, m.depth));
    p.setPen(Qt::NoPen);
    p.setBrush(m.shade);
    p.drawEllipse(QPointF(0, m.depth), cap, cap);
    QLinearGradient metal(-cap, -cap, cap, cap);
    metal.setColorAt(0, m.light);
    metal.setColorAt(0.5, m.metal);
    metal.setColorAt(1, m.shade);
    p.setBrush(m.metal);
    p.drawEllipse(QPointF(), cap, cap);
    p.setBrush(metal);
    p.drawEllipse(QPointF(), cap, cap);
    if (m.ridging > 0 && m.edge > 0)
    {
        p.save();
        p.rotate(270 * amount - 135);
        const auto count = std::clamp(qRound(2 * 3.141592653589793 * cap / m.ridging), 8, 80);
        p.setPen(QPen(m.shade, m.edge));
        for (int i = 0; i < count; ++i)
        {
            p.drawLine(QPointF(0, -cap), QPointF(0, -cap * 0.83));
            p.rotate(360.0 / count);
        }
        p.restore();
    }
    const auto face = cap * 0.84;
    p.setPen(m.edge > 0 ? QPen(m.ring, m.edge) : QPen(Qt::NoPen));
    p.setBrush(m.knob);
    p.drawEllipse(QPointF(), face, face);
    QLinearGradient finish(-face * 0.35, -face, face * 0.35, face);
    finish.setColorAt(0, m.light);
    finish.setColorAt(0.43, m.faceLight);
    finish.setColorAt(1, m.faceShade);
    p.setPen(Qt::NoPen);
    p.setBrush(finish);
    p.drawEllipse(QPointF(), face, face);
    p.rotate(270 * amount - 135);
    if (m.pointer > 0)
    {
        const QPointF a(0, -cap * 0.31), b(0, -cap * 0.82);
        p.setPen(QPen(m.shade, m.pointer + m.edge * 2, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(a, b);
        p.setPen(QPen(m.indicator, m.pointer, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(a, b);
    }
    p.restore();
}

void hardwareFader(QPainter &p, const QRectF &thumb, qreal radius, QColor tint, bool vertical)
{
    const auto &m = material();
    p.save();
    p.setPen(Qt::NoPen);
    p.setBrush(m.shade);
    p.drawRoundedRect(thumb.translated(0, m.depth), radius, radius);
    p.setBrush(tint);
    p.drawRoundedRect(thumb, radius, radius);
    QLinearGradient ramp(thumb.topLeft(), vertical ? thumb.bottomLeft() : thumb.topRight());
    ramp.setColorAt(0, m.light);
    ramp.setColorAt(0.20, m.faceLight);
    ramp.setColorAt(0.48, m.faceShade);
    ramp.setColorAt(0.75, m.faceLight);
    ramp.setColorAt(1, m.shade);
    p.setBrush(ramp);
    p.drawRoundedRect(thumb, radius, radius);
    p.translate(thumb.center());
    if (!vertical)
        p.rotate(90);
    const auto w = (vertical ? thumb.width() : thumb.height()) * 0.38;
    const auto h = (vertical ? thumb.height() : thumb.width()) * 0.5;
    if (m.edge > 0)
    {
        if (h > 6 * m.edge)
        {
            p.setPen(QPen(m.grip, m.edge));
            for (double pos : {-0.6, -0.37, 0.37, 0.6})
                p.drawLine(QPointF(-w, pos * h), QPointF(w, pos * h));
        }
        p.setPen(QPen(m.index, m.edge * 2));
        p.drawLine(QPointF(-w, 0), QPointF(w, 0));
    }
    p.restore();
}

void segmentedMeter(QPainter &p, const QRectF &track, const MeterStyle &style, double activeLower,
                    double activeUpper)
{
    const auto &m = material();
    const auto length = style.vertical ? track.height() : track.width();
    const int count = std::max(1, qFloor((length + m.ledGap) / std::max(1.0, m.ledLength + m.ledGap)));
    const auto step = (length + m.ledGap) / count;
    const auto extent = step - m.ledGap;
    p.save();
    p.setRenderHint(QPainter::Antialiasing, false);
    p.setClipRect(track, Qt::IntersectClip);
    p.fillRect(track, m.ledBase);
    const auto alpha = p.opacity();
    auto zone = style.zones.begin();
    for (int i = 0; i < count && zone != style.zones.end(); ++i)
    {
        const auto db = style.minimumDb + (style.maximumDb - style.minimumDb) * (i + 0.5) / count;
        while (zone != style.zones.end() && db >= zone->upperDb)
            ++zone;
        if (zone == style.zones.end())
            break;
        const bool lit = db >= activeLower && db < activeUpper;
        const QRectF cell =
            style.vertical ? QRectF(track.left(), track.bottom() - i * step - extent, track.width(), extent)
                           : QRectF(track.left() + i * step, track.top(), extent, track.height());
        p.setOpacity(lit ? alpha : alpha * m.ledInactive);
        p.fillRect(cell, lit ? zone->active : zone->inactive);
        if (lit && extent > 2 * m.edge && m.edge > 0)
        {
            const QRectF reflection = style.vertical ? QRectF(cell.topLeft(), QSizeF(cell.width(), m.edge))
                                                     : QRectF(cell.topLeft(), QSizeF(m.edge, cell.height()));
            p.fillRect(reflection, m.ledGloss);
            p.fillRect(reflection.translated(style.vertical ? QPointF(0, extent - m.edge)
                                                            : QPointF(extent - m.edge, 0)),
                       m.ledSide);
        }
    }
    p.restore();
}

void buttonFinish(QPainter &p, const QRectF &r, qreal radius, bool active, QColor color)
{
    if (!hardware(p))
        return;
    relief(p, r, radius, active);
    const auto &m = material();
    if (active && m.glow > 0 && m.edge > 0)
    {
        p.save();
        p.setOpacity(p.opacity() * m.glow);
        p.setPen(QPen(color, m.edge * 2));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(r.adjusted(m.edge, m.edge, -m.edge, -m.edge), radius, radius);
        p.restore();
    }
}
}

void drawDisplayFinish(QPainter &p, const QRectF &bounds, qreal radius)
{
    if (!hardware(p) || bounds.isEmpty())
        return;
    const auto &m = material();
    p.save();
    QLinearGradient glass(bounds.topLeft(), bounds.bottomLeft());
    glass.setColorAt(0, m.glass);
    glass.setColorAt(0.47, Qt::transparent);
    glass.setColorAt(1, m.faceShade);
    p.setPen(m.edge > 0 ? QPen(m.well, m.edge) : QPen(Qt::NoPen));
    p.setBrush(glass);
    p.drawRoundedRect(bounds, radius, radius);
    p.restore();
}
