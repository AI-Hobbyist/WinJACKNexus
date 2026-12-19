// SPDX-License-Identifier: AGPL-3.0-only
void RackWindow::Impl::positionRear(Strip &strip)
{
    const auto r = strip.rect;
    const int segment = strip.segment;
    const auto registerJack = [&](const Socket &socket, int index, QPoint point, int caption, bool muted) {
        const int radius = qCeil(style.socketRadius);
        const QRect extent(point.x() - radius, point.y() - radius, 2 * radius + 1, 2 * radius + 1);
        jacks[socket.key] = {
            point, strip.clip,        strip.key,  index, segment, socket.output, strip.clip.contains(extent),
            muted, std::abs(caption), caption > 0, strip.cabinet};
    };
    if (!strip.groups.empty())
    {
        const auto &config = splitters.at(strip.key);
        for (const auto &group : strip.groups)
        {
            const bool multi = group.index >= 0;
            const bool output = multi != config.sum;
            const auto &bank = output ? strip.output : strip.input;
            const bool muted = multi && !config.groups[group.index].enabled;
            const auto rect = group.area;
            const int pitch = std::min(44, (rect.width() - 10) / config.channels);
            const int center = rect.center().x();
            const int y = rect.y() + std::min(56, rect.height() - 22);
            QString caption;
            if (multi)
                caption = QString::fromStdString(
                              Common::SplitterConfig::branchName(config.groups[group.index].id)) +
                          " ";
            caption += output ? "OUT" : "IN";
            const int w = std::min(rect.width() - 4, std::max(64, config.channels * pitch + 12));
            strip.panels.push_back({{center - w / 2, rect.top(), w, y - rect.top() + 23},
                                    caption,
                                    output,
                                    false,
                                    false,
                                    config.midi,
                                    !muted});
            for (int channel = 0; channel < config.channels; ++channel)
            {
                const int index = (multi ? group.index * config.channels : 0) + channel;
                if (index >= int(bank.ports.size()))
                    break;
                const int x = center + (2 * channel - config.channels + 1) * pitch / 2;
                registerJack(*bank.ports[index], index, {x, y}, pitch, muted);
            }
        }
        return;
    }

    int nextLeft = r.left() + 8;
    for (bool output : {false, true})
    {
        auto &bank = output ? strip.output : strip.input;
        const int first = bank.range.first;
        const int count = bank.range.count;
        if (!count)
            continue;
        // PortRow has already assigned the capacity. Pack short banks from
        // the same left edge, keeping their spare width clear of the jacks.
        auto area = bank.area;
        const int preferred =
            strip.io() ? (count <= 2 && area.width() >= 226 ? 226 : 70 + count * 34) : 12 + count * 44;
        area.moveLeft(nextLeft);
        area.setWidth(std::min(area.width(), preferred));
        nextLeft = area.right() + 17;
        if (strip.io())
        {
            const auto rect = area.adjusted(3, 1, -3, -5);
            const bool stacked = count > 2 || rect.width() < 220;
            strip.panels.push_back({rect, {}, output, true, stacked});
            const int pitch = stacked ? std::min(34, (rect.width() - 64) / count)
                                      : std::min(44, (rect.width() / 2 - 14) / count);
            for (int slot = 0; slot < count; ++slot)
            {
                const int offset = slot + first;
                const int dx = (2 * slot - count + 1) * pitch / 2;
                const int x = stacked ? rect.center().x() + 28 + dx : rect.center().x() + dx;
                const int side = (output ? 1 : -1) * rect.width() / 4;
                const QPoint outside = stacked
                                           ? QPoint(x, rect.top() + std::min(36, rect.height() / 3 + 2))
                                           : QPoint(x + side, rect.top() + std::min(60, rect.height() - 23));
                const QPoint inside = stacked ? QPoint(x, rect.bottom() - 19) : QPoint(x - side, outside.y());
                registerJack(*bank.ports[offset], offset, outside, pitch, false);
                registerJack(*bank.paired[offset], offset, inside, stacked ? -pitch : pitch, false);
            }
            continue;
        }

        // Group adjacent ports by signal kind, preserving the published port order.
        const int pitch = std::min(44, (area.width() - 10) / count);
        const int y = std::min(r.bottom() - 35, r.top() + (strip.plugin() && !segment ? 134 : 103));
        const int origin = area.left() + 6;
        for (int slot = 0; slot < count;)
        {
            const int index = first + slot;
            const bool midi = bank.ports[index]->kind == Core::PortKind::midi;
            int length = 1;
            while (slot + length < count && bank.ports[index + length]->kind == bank.ports[index]->kind)
                ++length;
            const auto direction = output ? QStringLiteral("OUT") : QStringLiteral("IN");
            const int w = length * pitch;
            const int padding = length == count ? 5 : -1;
            strip.panels.push_back({{origin + slot * pitch - padding, y - 56, w + 2 * padding, 82},
                                    midi ? QStringLiteral("MIDI") : direction,
                                    output,
                                    false,
                                    false,
                                    midi});
            for (int j = 0; j < length; ++j)
            {
                const int x = origin + (slot + j) * pitch + pitch / 2;
                registerJack(*bank.ports[index + j], index + j, {x, y}, pitch, false);
            }
            slot += length;
        }
    }
}

// Leave the same round opening for the moving fan and the stamped vent grid.
static QRect coolingArea(const Strip &strip, int &fanSize)
{
    fanSize = 0;
    if (strip.panels.empty())
        return {};
    const auto r = strip.rect;
    int left = r.left();
    for (const auto &panel : strip.panels)
        left = std::max(left, panel.area.right() + 16);
    const int top = r.top() + (strip.plugin() && !strip.segment ? 66 : 48);
    const QRect area(left, top, r.right() - left - 12, r.bottom() - top - 8);
    const int size = std::min(92, area.height() - 2);
    if (size >= 72 && area.width() >= size + 12)
        fanSize = size;
    return area;
}

static void drawRearFan(QPainter &p, QRect bounds, int size, const Style &style, double angle)
{
    const auto center = QPointF(bounds.right() - size / 2 - 2, bounds.center().y());
    const auto radius = size / 2.0;
    const QRectF frame(center.x() - radius, center.y() - radius, size, size);
    QLinearGradient metal(frame.topLeft(), frame.bottomRight());
    metal.setColorAt(0, style.ventEdge);
    metal.setColorAt(0.45, style.fanRim);
    metal.setColorAt(1, style.fanHub);
    C::drawMarker(p, center, radius, metal, style.ventRecess);
    p.save();
    p.translate(center);
    p.scale(radius / 48, radius / 48);
    C::drawMarker(p, {}, 45, style.ventRecess, style.ventEdge);
    QPainterPath blade;
    blade.moveTo(-6, -10);
    blade.cubicTo(-16, -19, -11, -32, 5, -41);
    blade.cubicTo(14, -41, 20, -36, 21, -31);
    blade.cubicTo(9, -24, 9, -13, 8, -9);
    blade.closeSubpath();
    QLinearGradient foil(-9, -31, 13, -17);
    foil.setColorAt(0, style.ventEdge);
    foil.setColorAt(0.4, style.fanBlade);
    foil.setColorAt(1, style.fanRim);
    p.save();
    p.rotate(angle);
    for (int i = 0; i < 7; ++i)
    {
        p.fillPath(blade, foil);
        p.rotate(360.0 / 7);
    }
    p.restore();
    QRadialGradient hub(-4, -5, 20);
    hub.setColorAt(0, style.fanBlade);
    hub.setColorAt(1, style.fanHub);
    C::drawMarker(p, {}, 14, hub, style.ventRecess);
    C::drawMarker(p, {}, 4, style.fanRim, style.ventEdge);
    QPainterPath guard;
    for (int ring : {17, 25, 33, 41})
        guard.addEllipse(QPointF(), ring, ring);
    for (int x : {-31, 31})
        for (int y : {-31, 31})
        {
            guard.moveTo(x, y);
            guard.lineTo(x * 0.3, y * 0.3);
        }
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(style.fanRim, 2.7, Qt::SolidLine, Qt::RoundCap));
    p.drawPath(guard.translated(0, 1));
    p.setPen(QPen(style.fanGuard, 1.1, Qt::SolidLine, Qt::RoundCap));
    p.drawPath(guard);
    for (int x : {-31, 31})
        for (int y : {-31, 31})
        {
            C::drawMarker(p, QPointF(x, y), 3.6, style.screw, style.ventRecess);
            p.setPen(QPen(style.slot, 1.3));
            p.drawLine(x - 2, y - 1, x + 2, y + 1);
        }
    p.restore();
}

static void drawRearVents(QPainter &p, const Strip &strip, const Style &style)
{
    int fanSize;
    auto bounds = coolingArea(strip, fanSize);
    if (fanSize)
        bounds.adjust(0, 0, -fanSize - 16, 0);
    if (bounds.width() < 36 || bounds.height() < 42)
        return;
    p.save();
    // Slotted vents are stamped into the chassis. Their rims inherit the device palette.
    const int rows = std::min(7, (bounds.height() - 8) / 10);
    const int columns = bounds.width() / 13;
    if (rows >= 2 && columns >= 3)
    {
        QPainterPath slotsPath;
        const int top = bounds.center().y() - (rows - 1) * 5;
        const int left = bounds.center().x() - (columns - 1) * 13 / 2;
        for (int row = 0; row < rows; ++row)
            for (int column = 0; column < columns; ++column)
                slotsPath.addRoundedRect(QRectF(left + column * 13 - 4.5, top + row * 10 - 2, 9, 4), 2, 2);
        p.fillPath(slotsPath.translated(0, 1), style.ventEdge);
        p.fillPath(slotsPath, style.ventRecess);
    }
    p.restore();
}

void RackWindow::Impl::paintRear(QPainter &p, const Strip &strip)
{
    const auto r = strip.rect;
    const auto &device = *strip.device;
    auto name = strip.io() ? rackText("rack.io", "Rack I/O") : device.name;
    const bool plugin = strip.plugin() && !strip.segment;
    const int titleX = r.x() + (strip.io() || strip.segment ? 16 : 44);
    const int titleWidth = device.online ? paintSupply(p, strip) - titleX : r.width() / 2 - 48;
    name = panelName(strip, name, titleWidth);
    label(p, QRect(titleX, r.top() + (plugin ? 6 : 0), titleWidth, 40), name,
          device.online ? style.text : style.muted, Face::title, Qt::AlignLeft | Qt::AlignVCenter, true);
    if (strip.io())
        p.fillRect(r.x() + 14, r.y() + 40, r.width() - 28, 1, style.border);
    if (plugin)
    {
        label(p, QRect(titleX, r.y() + 40, r.right() - titleX - 65, 20), device.category, style.muted,
              Face::readout);
    }
    if (!device.online)
        label(p, QRect(r.center().x(), r.top(), r.width() / 2 - 60, 40),
              rackText("rack.unavailable", "Offline · saved ports are unavailable"),
              style.danger, Face::readout, Qt::AlignRight | Qt::AlignVCenter, true);
    else if (device.sockets.empty())
        label(p, QRect(r.x() + 14, r.y() + 45, r.width() - 28, 23),
              rackText("rack.noPorts", "No ports"), style.muted, Face::readout, Qt::AlignRight | Qt::AlignVCenter);
    int fanSize;
    const auto cooling = coolingArea(strip, fanSize);
    if (physical && fanSize)
        drawRearFan(p, cooling, fanSize, style, session->fanAngle(strip.key.context, device, powered(strip)));

    if (!drag && !focused && !over)
        return;
    for (const auto &port : device.sockets)
    {
        const auto it = jacks.find(port.key);
        if (it == jacks.end() || it->second.strip != strip.segment || !it->second.visible ||
            session->conflict(port.key))
            continue;
        const bool checking = drag && drag->moved && !drag->existing && drag->anchor != port.key;
        const bool compatible = checking && drag->compatible.contains(port.key);
        if (focused == port.key || over == port.key || compatible || (drag && drag->anchor == port.key))
        {
            p.setPen(QPen(checking && !compatible                              ? style.cableInvalid
                          : drag && drag->existing && drag->anchor == port.key ? style.amber
                                                                               : style.accent,
                          over == port.key || focused == port.key ? 2.0 : 1.0));
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(QPointF(it->second.center), style.socketRadius + 3, style.socketRadius + 3);
        }
    }
}

void RackWindow::Impl::paintSocket(QPainter &p, QPoint center, QColor color)
{
    const qreal radius = style.socketRadius;
    if (physical)
    {
        QLinearGradient rim(center.x(), center.y() - radius, center.x(), center.y() + radius);
        rim.setColorAt(0, style.plugMetalLight);
        rim.setColorAt(0.48, style.socketRim);
        rim.setColorAt(1, style.plugMetal);
        C::drawMarker(p, center, radius, rim, style.plugShadow);
        C::drawMarker(p, center, radius - 2, color, style.socketRim);
        C::drawMarker(p, center, radius - 4, style.socketWall, style.plugInsulator);
    }
    else
        C::drawMarker(p, center, radius, style.blank, color, style.plugMetalWidth);
}

void RackWindow::Impl::paintGraphRails(QPainter &p)
{
    for (const auto &rail : graphRails)
    {
        if (!rail.rect.intersects(viewport()))
            continue;
        const QRect title(rail.rect.left(), top(), rail.rect.width(), Style::heading);
        box(p, title, style.header, style.edge);
        label(p, title, rail.left ? "→ IN" : "OUT →", style.boundary, Face::readout, Qt::AlignCenter, true);
        box(p, rail.rect, style.rear, style.edge);
        for (int row = 0; row < int(rail.ports.size()); ++row)
        {
            const auto &key = rail.ports[row];
            const auto found = jacks.find(key);
            if (found == jacks.end())
                continue;
            const auto *wire = session->connection(key);
            const auto *local = session->socket(key);
            const auto color = wire && !wire->alive ? style.muted
                               : local && local->kind == Core::PortKind::midi ? style.cableMidi
                               : rail.left ? style.in : style.out;
            const auto center = rail.center(row);
            const QRect caption(rail.rect.left(), center.y() - 34, rail.rect.width(), 18);
            label(p, caption, QString::number(found->second.index + 1), color, Face::readout, Qt::AlignCenter);
            paintSocket(p, center, color);
        }
    }
}

void RackWindow::Impl::paintRearSockets(QPainter &p, const Strip &strip)
{
    const auto &device = *strip.device;
    if (physical)
        drawRearVents(p, strip, style);
    for (const auto &panel : strip.panels)
    {
        const auto area = panel.area;
        const auto color = !panel.enabled ? style.muted
                           : panel.midi   ? style.cableMidi
                           : panel.output ? style.out
                                          : style.in;
        {
            // Keep the socket surround flush with the device's own rear finish.
            const C::PaintAppearance surround(p, C::Appearance::digital);
            box(p, area, style.rear, style.edge);
        }
        if (!panel.paired)
        {
            label(p, QRect(area.left() + 1, area.top(), area.width() - 2, 20), panel.title, color,
                  Face::readout, Qt::AlignCenter, true);
            continue;
        }
        const QString external = panel.output ? "EXT-OUT" : "EXT-IN";
        const QString internal = panel.output ? "RETURN" : "SEND";
        QPoint a, b;
        if (panel.stacked)
        {
            const int x = area.x() + 2;
            const int y = area.top() + std::min(36, area.height() / 3 + 2);
            label(p, QRect(x, y - 10, 58, 20), external, color, Face::readout, Qt::AlignCenter, true);
            label(p, QRect(x, area.bottom() - 29, 58, 20), internal, color, Face::readout, Qt::AlignCenter,
                  true);
            a = {x + 29, y + 10};
            b = {x + 29, area.bottom() - 29};
            if (panel.output)
                std::swap(a, b);
        }
        else
        {
            const int cx = area.center().x(), y = area.y() + 13;
            for (bool left : {true, false})
                label(p, QRect(cx + (left ? -1 : 1) * area.width() / 4 - 40, y - 10, 80, 20),
                      left != panel.output ? external : internal, color, Face::label, Qt::AlignCenter, true);
            a = {cx - 21, y};
            b = {cx + 21, y};
        }
        const QPointF direction = (QPointF(b) - a) / std::max(1.0, QLineF(a, b).length());
        const QPointF cross(-direction.y(), direction.x());
        p.setPen(QPen(style.accent, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawLine(a, b);
        p.drawPolyline(QPolygonF{QPointF(b) - direction * 5 + cross * 4, QPointF(b),
                                 QPointF(b) - direction * 5 - cross * 4});
    }
    for (const auto &port : device.sockets)
    {
        const auto it = jacks.find(port.key);
        if (it == jacks.end() || it->second.strip != strip.segment || !it->second.visible)
            continue;
        const auto &jack = it->second;
        const auto center = jack.center;
        const bool midi = port.kind == Core::PortKind::midi;
        const auto color = !port.online || jack.muted ? style.muted
                           : midi                     ? style.cableMidi
                           : port.output              ? style.out
                                                      : style.in;
        if (jack.hasCaption)
        {
            const int index = strip.groups.empty() || midi ? jack.index
                                                           : jack.index % splitters.at(strip.key).channels;
            label(p, jack.captionRect(), QString::number(index + 1), midi ? style.cableMidi : style.text,
                  Face::readout, Qt::AlignCenter);
        }
        paintSocket(p, center, color);
        if (jack.muted)
            p.fillRect(center.x() - 4, center.y() - 1, 8, 2, style.muted);
        if (session->conflict(port.key))
        {
            p.setPen(QPen(style.cableInvalid, 2));
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(QPointF(center), style.socketRadius + 4, style.socketRadius + 4);
        }
    }
}
