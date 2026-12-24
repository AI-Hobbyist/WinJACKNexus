// SPDX-License-Identifier: AGPL-3.0-only
namespace
{
QString plugKey(const Endpoint &key, const Key &device, bool stageBox = false)
{
    // Port names may change. Use the port ID and the side of the boundary.
    return QString::fromStdString((!stageBox && key.context == device.context ? "local/" : "ext/") +
                                  key.port);
}

int plugAngle(QPointF delta)
{
    return (qRound(qRadiansToDegrees(std::atan2(delta.y(), delta.x()))) + 360) % 360;
}

WireId identityOf(const Wire &edge)
{
    return std::make_pair(edge.source, edge.target);
}
}

End RackWindow::Impl::terminal(const Endpoint &key, QPointF location, QPointF other, bool plugged) const
{
    End result;
    result.center = location;
    result.plugged = plugged;
    const auto delta = other - location;
    const qreal tilt = std::clamp(delta.x() * 0.00085, -0.46, 0.46);
    result.direction = QPointF(tilt, std::sqrt(1.0 - tilt * tilt));
    if (plugged)
    {
        std::optional<int> angle;
        if (drag && drag->anchor == key && drag->angle)
            angle = drag->angle;
        else if (const auto found = jacks.find(key); found != jacks.end())
        {
            const auto &owner = found->second.owner;
            if (const auto *device = session->device(owner.context, owner.device))
            {
                const bool box = !device->childContext.empty();
                const auto *storage = box ? session->device(device->childContext, "@io") : device;
                if (storage)
                {
                    const auto &angles = storage->layout.plugAngles;
                    const auto value = angles.find(plugKey(key, owner, box));
                    if (value != angles.end())
                        angle = value->second;
                }
            }
        }
        if (angle)
        {
            const auto radians = qDegreesToRadians(double(*angle));
            result.direction = QPointF(std::cos(radians), std::sin(radians));
        }
    }
    result.sleeve =
        location + (plugged ? result.direction * (style.bootLength + style.plugRadius * 0.5) : QPointF{});
    return result;
}

void RackWindow::Impl::rebuildWires()
{
    if (!geometryChanged || !rear)
        return;
    geometryChanged = false;
    resting.dirty = true;
    markers.clear();
    std::set<WireId> retained;
    const auto bounds = viewport();
    QRegion reserved;
    const int radius = qCeil(style.socketRadius) + 1;
    for (const auto &[key, jack] : jacks)
        if (jack.visible)
            reserved += QRect(jack.center - QPoint(radius, radius), QSize(2 * radius + 1, 2 * radius + 1));
    for (const auto *widget : placed)
        reserved += widget->geometry();
    for (const auto &wire : session->wires())
    {
        const auto a = jacks.find(wire.source), b = jacks.find(wire.target);
        if (a == jacks.end() || b == jacks.end())
            continue;
        const auto id = identityOf(wire);
        retained.insert(id);
        auto &lead = leads[id];
        const Jack *from = &a->second;
        const Jack *to = &b->second;
        const bool visibleA = from->visible, visibleB = to->visible;
        lead.visible = visibleA || visibleB;
        if (!lead.visible)
            continue;
        const auto *port = session->socket(wire.source);
        if (!port)
            port = session->socket(wire.target);
        lead.midi = port && port->kind == Core::PortKind::midi;
        lead.offline = !wire.alive;
        lead.muted = lead.offline || (from && from->muted) || (to && to->muted);
        const auto anchor = [&](const Endpoint &key, const Jack *jack, const Jack *other) -> QPointF {
            if (jack && jack->visible)
                return jack->center;
            // A true external peer outside the rack is reached in the graph.
            // For all rack peers the marker scrolls directly to the same port.
            int w = 78, h = 22;
            QPoint point;
            QString legend;
            bool lateral = false;
            if (!jack)
            {
                point = {other->center.x(), bounds.top() + h / 2 + 1};
                legend = QStringLiteral("↗ ") + rackText("rack.graph", "Node graph");
            }
            else
            {
                const auto &column = columns.at(jack->column);
                const auto &area = column.content;
                const int index = column.group;
                const bool above = jack->center.y() < area.top() + style.socketRadius;
                const bool below = jack->center.y() > area.bottom() - style.socketRadius;
                const bool left = jack->center.x() < bounds.left() + style.socketRadius;
                const bool right = jack->center.x() > bounds.right() - style.socketRadius;
                lateral = left || right || (!above && !below);
                QString arrow;
                if (lateral)
                {
                    const bool before = left || (!right && jack->center.x() < area.center().x());
                    // A two-line rail tag leaves the I/O sockets and the
                    // vertical scrollbar clear in a single-cabinet viewport.
                    w = std::max(26, style.railWidth - 2);
                    h = 2 * QFontMetrics(style.font(Face::readout, true)).height() + 2;
                    const int x = before ? bounds.left() + style.gap + w / 2 + 1
                                         : bounds.right() - style.gap - w / 2 - 1;
                    point = {x, jack->center.y()};
                    arrow = before ? "←" : "→";
                }
                else
                {
                    point = {jack->center.x(), above ? area.top() + h / 2 + 1 : area.bottom() - h / 2 - 1};
                    arrow = above ? "↑" : "↓";
                }
                legend =
                    lateral ? rackNumber(index) + "\n" + arrow + QString::number(jack->index + 1)
                            : QStringLiteral("%1 %2 · %3").arg(arrow, rackNumber(index)).arg(jack->index + 1);
            }
            QRect rect(0, 0, w, h);
            const auto clamp = [&](QPoint pos) {
                return QPoint(std::clamp(pos.x(), bounds.left() + w / 2 + 1, bounds.right() - w / 2 - 1),
                              std::clamp(pos.y(), bounds.top() + Style::heading + h / 2 + 1,
                                         bounds.bottom() - h / 2 - 1));
            };
            point = clamp(point);
            QRect fallback;
            const int slotsAvailable = lateral ? bounds.height() / (h + 2) : bounds.width() / (w + 2);
            for (int i = 0; i <= 2 * slotsAvailable; ++i)
            {
                const int offset = ((i + 1) / 2) * (i % 2 ? 1 : -1);
                rect.moveCenter(
                    clamp(point + (lateral ? QPoint(0, (h + 2) * offset) : QPoint((w + 2) * offset, 0))));
                if (std::any_of(markers.begin(), markers.end(),
                                [&](const auto &m) { return m.rect.intersects(rect); }))
                    continue;
                if (!reserved.intersects(rect))
                {
                    fallback = rect;
                    break;
                }
                if (fallback.isEmpty())
                    fallback = rect;
            }
            if (!fallback.isEmpty())
                rect = fallback;
            markers.push_back({rect, key, legend, !jack});
            return rect.center();
        };
        const auto start = anchor(wire.source, from, to);
        const auto end = anchor(wire.target, to, from);
        lead.from = terminal(wire.source, start, end, visibleA);
        lead.to = terminal(wire.target, end, start, visibleB);
        const int lane = (from ? from->index : to->index) % 4;
        lead.cable.attach(lead.from.sleeve, lead.to.sleeve, lead.from.direction, lead.to.direction, lane,
                          style.hitWidth, bottom(), selected == id);
    }
    std::erase_if(leads, [&](const auto &item) { return !retained.contains(item.first); });
    if (selected && !leads.contains(*selected))
        selected.reset();
    if (focused && !jacks.contains(*focused))
        focused.reset();
    if (drag &&
        (!jacks.contains(drag->anchor) || (drag->existing && !leads.contains(identityOf(*drag->existing)))))
        cancel();
}

void RackWindow::Impl::paintPlug(QPainter &p, const End &end, QColor color)
{
    if (!end.plugged)
        return;
    p.save();
    p.translate(end.center);
    p.rotate(qRadiansToDegrees(std::atan2(end.direction.y(), end.direction.x())) - 90.0);
    const auto radius = style.plugRadius;
    const auto length = style.bootLength + radius * 0.5;
    const auto shaft = std::max(style.cableWidth * 0.65, radius * 0.46);
    if (!physical)
    {
        p.setPen(QPen(color, style.cableWidth, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(), QPointF(0, length));
        C::drawMarker(p, {}, radius, color, style.blank, style.plugMetalWidth);
        p.setPen(QPen(style.blank, style.plugMetalWidth, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(), QPointF(0, radius * 0.72));
        p.restore();
        return;
    }
    const auto alpha = p.opacity();

    p.setPen(Qt::NoPen);
    p.setOpacity(alpha * style.plugShadowOpacity);
    p.setBrush(style.plugShadow);
    p.drawEllipse(QPointF(1, 2), radius + 1, radius + 1);
    p.drawRoundedRect(QRectF(-shaft + 1, radius / 2 + 1, 2 * shaft + 1, length - radius / 2 + 1), shaft / 2,
                      shaft / 2);
    p.setOpacity(alpha);

    // Tapered flexible boot, ridges, metal sleeve, then the elbow housing.
    QLinearGradient boot(-shaft, 0, shaft, 0);
    boot.setColorAt(0, style.plugBoot);
    boot.setColorAt(0.35, style.plugRib);
    boot.setColorAt(1, style.plugBoot);
    p.setBrush(boot);
    p.setPen(QPen(style.plugInsulator, style.bootRibWidth));
    p.drawPolygon(QPolygonF{{-shaft * 1.14, radius * 0.6},
                            {shaft * 1.14, radius * 0.6},
                            {shaft * 0.72, length},
                            {-shaft * 0.72, length}});
    p.setPen(QPen(style.plugRib, style.bootRibWidth, Qt::SolidLine, Qt::RoundCap));
    for (int i = 1; i <= 3; ++i)
    {
        const auto y = radius + (length - radius) * (0.3 + i * 0.17);
        const auto w = shaft * (1 - i * 0.06);
        p.drawLine(QPointF(-w, y), QPointF(w, y));
    }
    QLinearGradient metal(-radius, 0, radius, 0);
    metal.setColorAt(0, style.plugMetal);
    metal.setColorAt(0.32, style.plugMetalLight);
    metal.setColorAt(0.74, style.plugMetal);
    metal.setColorAt(1, style.plugRib);
    p.setPen(QPen(style.plugInsulator, style.bootRibWidth));
    p.setBrush(metal);
    p.drawRoundedRect(QRectF(-shaft * 1.28, radius * 0.5, shaft * 2.56, radius * 0.95), 1.5, 1.5);
    p.drawLine(QPointF(-shaft * 1.18, radius * 1.19), QPointF(shaft * 1.18, radius * 1.19));
    p.drawEllipse(QPointF(), radius, radius);
    QRadialGradient shell(-radius * 0.35, -radius * 0.38, radius * 1.5);
    shell.setColorAt(0, style.plugRib);
    shell.setColorAt(0.5, style.plugShell);
    shell.setColorAt(1, style.plugInsulator);
    p.setPen(Qt::NoPen);
    p.setBrush(shell);
    const qreal inside = std::max(2.5, radius - style.plugMetalWidth);
    p.drawEllipse(QPointF(), inside, inside);
    p.setBrush(color);
    p.drawEllipse(QPointF(), inside * 0.70, inside * 0.70);
    p.setBrush(Qt::NoBrush);
    p.setOpacity(alpha * style.plugHighlightOpacity);
    p.setPen(QPen(style.plugHighlight, style.plugMetalWidth, Qt::SolidLine, Qt::RoundCap));
    p.drawArc(QRectF(-inside, -inside, 2 * inside, 2 * inside), 94 * 16, 77 * 16);
    p.restore();
}

void RackWindow::Impl::paintCable(QPainter &p, const Cable &cable, QColor color, bool dashed, bool muted)
{
    const auto &path = cable.path();
    const auto thickness = style.cableWidth;
    const auto line = dashed ? Qt::DashLine : Qt::SolidLine;
    auto stroke = [&](const QColor &tint, double w) {
        p.setPen(QPen(tint, w, line, Qt::RoundCap, Qt::RoundJoin));
        p.drawPath(path);
    };
    p.save();
    p.setBrush(Qt::NoBrush);
    if (physical && !dashed)
    {
        if (style.cableShadowWidth > 0 && style.cableShadowOpacity > 0)
        {
            p.save();
            p.translate(style.cableShadowOffset, style.cableShadowOffset);
            p.setOpacity(p.opacity() * style.cableShadowOpacity);
            stroke(style.cableShadow, thickness + style.cableShadowWidth);
            p.restore();
        }
        stroke(style.cableEdge, thickness * 1.52);
    }
    stroke(color, thickness);
    if (physical && !dashed && style.cableHighlightWidth > 0)
    {
        p.save();
        p.translate(-thickness * 0.17, -thickness * 0.18);
        p.setOpacity(p.opacity() * style.cableHighlightOpacity);
        stroke(style.cableHighlight, std::min(style.cableHighlightWidth, thickness * 0.5));
        p.restore();
    }
    if (muted)
    {
        const auto at = path.pointAtPercent(0.5);
        C::drawMarker(p, at, 8, style.blank, color);
        p.setPen(QPen(style.muted, 2));
        p.drawLine(at - QPointF(3, 3), at + QPointF(3, 3));
    }
    p.restore();
}

QRect RackWindow::Impl::hoveredControlRect() const
{
    if (!rear || frontPanelTarget || moving || (drag && drag->moved) || !q->isVisible() || !hoverPosition)
        return {};
    const QPoint pos = *hoverPosition;
    const QRect area = viewport();
    if (!area.contains(pos))
        return {};
    if (QWidget *child = q->childAt(pos))
    {
        QWidget *control = child;
        while (control->parentWidget() && control->parentWidget() != q)
            control = control->parentWidget();
        if (control != cableLayer && control != horizontal && control != listButton &&
            control != addButton && control != frontButton && control != rearButton &&
            control != graphButton && placed.contains(control))
        {
            QRect rect = control->geometry();
            if (!control->mask().isEmpty())
                rect = control->mask().boundingRect().translated(rect.topLeft());
            rect = rect.intersected(area);
            if (!rect.isEmpty())
                return rect;
        }
    }
    const int jackRadius = qCeil(style.socketRadius) + 2;
    for (const auto &[key, jack] : jacks)
    {
        if (!jack.visible || !jack.viewport.contains(pos))
            continue;
        const QRect socketRect(jack.center.x() - jackRadius, jack.center.y() - jackRadius, 2 * jackRadius,
                               2 * jackRadius);
        if (socketRect.contains(pos))
            return socketRect.intersected(jack.viewport).intersected(area);
        if (jack.jackOffset > 0)
        {
            const QRect indicator = QRect(jack.center.x() - 6, jack.center.y() - 25, 12, 12)
                                        .intersected(jack.viewport)
                                        .intersected(area);
            if (indicator.contains(pos))
                return indicator;
        }
        if (jack.hasCaption)
        {
            const QRect caption = jack.captionRect().intersected(jack.viewport).intersected(area);
            if (caption.contains(pos))
                return caption;
        }
    }
    return {};
}

bool RackWindow::Impl::leadOccludes(const Lead &lead, const QRectF &target) const
{
    if (target.isEmpty() || !lead.visible)
        return false;
    const auto &path = lead.cable.path();
    const qreal strokeWidth = physical ? style.cableWidth * 1.52 : style.cableWidth;
    const qreal margin = strokeWidth * 0.5 + 1.0;
    if (path.boundingRect().adjusted(-margin, -margin, margin, margin).intersects(target))
    {
        QPainterPathStroker stroker;
        stroker.setWidth(strokeWidth);
        stroker.setCapStyle(Qt::RoundCap);
        stroker.setJoinStyle(Qt::RoundJoin);
        if (stroker.createStroke(path).intersects(target))
            return true;
    }
    const auto plugHits = [&](const End &end) {
        if (!end.plugged)
            return false;
        const qreal r = style.plugRadius;
        QPainterPath head;
        head.addEllipse(end.center, r, r);
        if (head.intersects(target))
            return true;
        QPainterPath boot;
        boot.moveTo(end.center);
        boot.lineTo(end.sleeve);
        QPainterPathStroker stroker;
        stroker.setWidth(std::max(style.cableWidth * 1.3, r * 0.92));
        stroker.setCapStyle(Qt::RoundCap);
        return stroker.createStroke(boot).intersects(target);
    };
    return plugHits(lead.from) || plugHits(lead.to);
}

void RackWindow::Impl::drawWires(QPainter &p)
{
    rebuildWires();
    const std::optional<WireId> pulled = drag && drag->moved && !drag->angle && drag->existing
                                             ? std::optional(identityOf(*drag->existing))
                                             : std::nullopt;
    const QRect occludedRect = hoveredControlRect();
    const QRectF occludedArea(occludedRect);
    const qreal baseOpacity = p.opacity();
    const qreal fadedOpacity = baseOpacity * style.cableUnselectedOpacity;
    const auto draw = [&](QPainter &out, const WireId &id, const Lead &lead, bool fade = false) {
        if (!lead.visible)
            return;
        const bool pulling = pulled == id;
        const auto color = lead.muted       ? (lead.midi ? style.cableMidiMuted : style.cableMuted)
                           : selected == id ? (lead.midi ? style.cableMidiFocus : style.cableFocus)
                           : hot == id      ? (lead.midi ? style.cableMidiHover : style.cableHover)
                           : lead.midi      ? style.cableMidi
                                            : style.cableAudio;
        if (fade)
        {
            out.save();
            out.setOpacity(fadedOpacity);
        }
        paintCable(out, lead.cable, pulling ? style.cableMuted : color, pulling || lead.offline, lead.muted);
        if (!pulling)
        {
            paintPlug(out, lead.from, color);
            paintPlug(out, lead.to, color);
        }
        if (fade)
            out.restore();
    };
    const bool isolate = selected && leads.contains(*selected) && leads.at(*selected).visible;
    const auto opacity = isolate ? fadedOpacity : baseOpacity;
    if (resting.selected != selected || resting.hot != hot || resting.pulled != pulled ||
        resting.occluded != occludedRect)
    {
        resting.dirty = true;
        resting.selected = selected;
        resting.hot = hot;
        resting.pulled = pulled;
        resting.occluded = occludedRect;
    }
    if (!leads.empty())
        resting.paint(p, viewport(), opacity, [&](QPainter &layer) {
            for (const auto &[id, lead] : leads)
                if (selected != id && hot != id && !lead.cable.moving())
                    draw(layer, id, lead, !isolate && leadOccludes(lead, occludedArea));
        });
    p.save();
    p.setOpacity(opacity);
    for (const auto &[id, lead] : leads)
        if (selected != id && hot != id && lead.cable.moving())
            draw(p, id, lead, !isolate && leadOccludes(lead, occludedArea));
    if (hot && selected != hot && leads.contains(*hot))
    {
        const auto &lead = leads.at(*hot);
        draw(p, *hot, lead, !isolate && leadOccludes(lead, occludedArea));
    }
    p.restore();
    if (isolate)
    {
        const auto &lead = leads.at(*selected);
        draw(p, *selected, lead, leadOccludes(lead, occludedArea));
    }
    if (moving)
        return;
    if (drag && drag->moved && !drag->angle)
    {
        const bool unplugging = drag->existing.has_value();
        const auto *socket = session->socket(drag->anchor);
        const auto color = over && !drag->candidate && !unplugging && over != drag->anchor
                               ? style.cableInvalid
                           : socket && socket->kind == Core::PortKind::midi ? style.cableMidiFocus
                           : unplugging                                     ? style.cableFocus
                                                                            : style.cablePreview;
        paintCable(p, drag->preview, color, !unplugging, false);
        paintPlug(p, drag->from, color);
        paintPlug(p, drag->to, color);
        if (drag->mayDisconnect || drag->candidate)
        {
            const int w = std::min(212, q->width() - 12);
            const auto text = drag->mayDisconnect
                                  ? rackText("rack.releaseDisconnect", "Release to disconnect")
                                  : rackText("rack.releaseConnect", "Release to connect");
            const int x = std::clamp(pointer.x() - w / 2, 6, q->width() - w - 6);
            const int y = pointer.y() + 46 < bottom() ? pointer.y() + 14 : pointer.y() - 42;
            const QRect hint(x, y, w, 28);
            const auto border = drag->mayDisconnect ? style.amber : style.accent;
            box(p, hint, style.blank, border);
            label(p, hint, text, border, Face::label, Qt::AlignCenter, true);
        }
    }
    for (const auto &marker : markers)
    {
        box(p, marker.rect, style.header, style.boundary);
        if (marker.caption.contains('\n'))
        {
            auto line = marker.rect;
            line.setHeight(marker.rect.height() / 2);
            label(p, line, marker.caption.section('\n', 0, 0), style.boundary, Face::readout, Qt::AlignCenter,
                  true);
            line.translate(0, line.height());
            label(p, line, marker.caption.section('\n', 1), style.boundary, Face::readout, Qt::AlignCenter,
                  true);
        }
        else
            label(p, marker.rect, marker.caption, style.boundary, Face::readout, Qt::AlignCenter, true);
    }
}

void RackWindow::Impl::advanceWires(double seconds)
{
    if (drag && drag->moved && !drag->angle && !drag->keyboard)
    {
        // Use elapsed time so edge scrolling has the same speed at every FPS.
        panDistance += seconds * 510;
        const int pixels = int(panDistance);
        panDistance -= pixels;
        if (viewport().contains(pointer))
        {
            if (pointer.x() < 28 || pointer.x() >= q->width() - 28)
                horizontal->setValue(horizontal->value() + (pointer.x() < 28 ? -pixels : pixels));
            for (auto &column : columns)
            {
                if (!column.content.contains(pointer))
                    continue;
                const auto area = column.content;
                auto *bar = column.vertical;
                const int scrollBy = pointer.y() < area.top() + 18      ? -pixels
                                     : pointer.y() > area.bottom() - 18 ? pixels
                                                                        : 0;
                if (scrollBy && bar->maximum())
                    bar->setValue(bar->value() + scrollBy);
                break;
            }
        }
    }
    const bool changed = geometryChanged;
    rebuildWires();
    for (auto &[id, lead] : leads)
        if (lead.visible && lead.cable.moving())
        {
            lead.cable.advance(seconds);
            if (!lead.cable.moving())
                resting.dirty = true;
        }
    if (drag && drag->moved && !drag->angle)
    {
        if (changed)
            updatePreview();
        if (drag)
            drag->preview.advance(seconds);
    }
}
