// SPDX-License-Identifier: AGPL-3.0-only
void RackWindow::Impl::paintFrontPanel(QPainter &p)
{
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(q->rect(), style.bg);
    UI::ThemeBackground::paint(p, q->rect(), "patchbay");
    p.save();
    p.setOpacity(UI::ThemeBackground::componentOpacity("patchbay"));
    for (const auto &strip : strips)
    {
        if (!strip.rect.intersects(strip.clip))
            continue;
        paintChassis(p, strip);
        p.save();
        p.setClipRect(strip.clip, Qt::IntersectClip);
        paintFront(p, strip);
        p.restore();
    }
    p.restore();
    UI::ThemeBackground::paint(p, q->rect(), "patchbay", true);
}

void RackWindow::Impl::paint(QPainter &p)
{
    if (frontPanelTarget)
    {
        paintFrontPanel(p);
        return;
    }
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(q->rect(), style.bg);
    const int w = q->width(), h = q->height();
    const auto clock = session->clock ? session->clock() : Clock{};
    const auto state =
        clock.connected ? rackText("rack.connected", "JACK connected") : rackText("rack.offline", "Offline");
    p.fillRect(0, 0, w, Style::toolbar, style.header);
    p.fillRect(0, Style::toolbar - 1, w, 1, style.edge);
    const int end = addButton->x() - style.gap;
    if (end > 390)
    {
        const int boundary = style.gap + 104;
        label(p, {style.gap + 44.0, 1, 68, 46}, rackText("rack.title", "Rack"), style.text, Face::title,
              Qt::AlignCenter, true);
        p.fillRect(boundary + 12, 10, 1, 28, style.edge);
        const int reserved = clock.connected && end > 620 ? 235 : 0;
        label(p, QRect(boundary + 27, 0, end - boundary - 28 - reserved, Style::toolbar),
              active() ? active()->path : QString{}, style.text, Face::label,
              Qt::AlignVCenter | Qt::AlignLeft, true);
        if (reserved)
        {
            C::drawMarker(p, {qreal(end - reserved + 10), 24}, 4, style.success);
            label(p, QRect(end - reserved + 22, 0, reserved - 22, Style::toolbar),
                  rackText("rack.clock", "{rate} kHz  /  {frames} frames",
                           {{"rate", QString::number(clock.sampleRate / 1000.0, 'f', 1)},
                            {"frames", clock.frames}}),
                  style.text, Face::label, Qt::AlignCenter);
        }
    }
    else if (active())
        label(p,
              QRect(listButton->geometry().right() + 6, 0, end - listButton->geometry().right() - 6,
                    Style::toolbar),
              active()->path, style.text);
    p.save();
    p.setClipRect(viewport());
    const bool hasBackdrop = UI::ThemeBackground::paint(p, viewport(), "patchbay");
    p.setOpacity(UI::ThemeBackground::componentOpacity("patchbay"));
    panels.paint(p, viewport(), p.opacity(), [&](QPainter &layer) {
        for (int i = 0; i < int(columns.size()); ++i)
            if (x(i) < w && x(i) + stride() - style.gap >= 0)
                paintColumn(layer, i, hasBackdrop);
        for (const auto &strip : strips)
            if (strip.rect.intersects(strip.clip))
                paintChassis(layer, strip);
    });
    for (int i = 0; i < int(columns.size()); ++i)
        if (x(i) < w && x(i) + stride() - style.gap >= 0)
            paintHeading(p, i);
    ioMeters.clear();
    for (const auto &strip : strips)
    {
        if (!strip.rect.intersects(strip.clip))
            continue;
        p.save();
        p.setClipRect(strip.clip, Qt::IntersectClip);
        if (!strip.device->online)
            p.setOpacity(p.opacity() * PatchbayCanvas::offlineNodeOpacity());
        if (rear)
            paintRear(p, strip);
        else
            paintFront(p, strip);
        if (!strip.device->online)
        {
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(style.text, 1, Qt::DashLine));
            p.drawRect(strip.rect.adjusted(1, 1, -1, -1));
        }
        if (moving && strip.key == *moving)
            p.fillRect(strip.rect.x(), strip.rect.y(), Style::gutter, strip.rect.height(), style.accent);
        p.restore();
    }
    if (moving && !insertion.isEmpty())
        p.fillRect(insertion, style.accent);
    if (cabinets.empty())
        label(p, viewport(), rackText("rack.empty", "Add a subgraph in the node graph to create a cabinet."),
              style.muted, Face::title, Qt::AlignCenter);
    p.restore();
    UI::ThemeBackground::paint(p, viewport(), "patchbay", true);

    const int footer = h - Style::status;
    p.fillRect(0, footer, w, Style::status, style.header);
    p.fillRect(0, footer, w, 1, style.edge);
    C::drawMarker(p, {qreal(style.gap + 5), qreal(footer + Style::status / 2)}, 4,
                  clock.connected ? style.success : style.amber);
    const bool message = !status.isEmpty() && (!notice.isValid() || notice.elapsed() < 4500);
    const auto caption = message ? status
                                 : state + "     ·     " +
                                       rackText("rack.position", "Cabinet {number} / {count}",
                                                {{"number", active() ? currentIndex + 1 : 0},
                                                 {"count", int(cabinets.size())}});
    label(p, QRect(style.gap + 18, footer, message ? w - 2 * style.gap - 20 : w / 2 - 40, Style::status),
          caption, style.text);
    if (!message && w >= 780)
        label(p, QRect(w / 2, footer, w / 2 - style.gap, Style::status),
              rear ? rackText("rack.rearHint",
                              "Drag a plug to empty space to disconnect  ·  One cable per jack")
                   : rackText("rack.frontHint",
                              "Shift + wheel   Move across cabinets     /     Wheel   Scroll devices"),
              style.text, Face::label, Qt::AlignRight | Qt::AlignVCenter);
}

void RackWindow::Impl::paintHeading(QPainter &p, int index)
{
    const auto &column = columns[index];
    const auto &cabinet = cabinets[column.group];
    const auto header = column.heading;
    const int left = header.x(), y = header.y();
    const auto signal = column.group == currentIndex ? style.accent : style.boundary;
    box(p, header, style.header, style.edge);
    p.fillRect(left, y + 1, 4, header.height() - 2, signal);
    label(p, {left + 14.0, double(y), 42, 36}, rackNumber(column.group), signal, Face::label, Qt::AlignCenter, true);
    p.fillRect(left + 65, y + 9, 1, 18, style.edge);
    label(p, QRect(left + 81, y, width - 288, 36), cabinet.path, style.text, Face::title,
          Qt::AlignVCenter | Qt::AlignLeft, true);
    const int part = index + 1;
    const auto [in, out] = banks(cabinet.boundary, true);
    const auto detail = column.io ? rackText("rack.io", "Rack I/O")
                                  : rackText("rack.summary", "{in} in  /  {out} out   ·   {devices} devices",
                                             {{"in", int(in.ports.size())},
                                              {"out", int(out.ports.size())},
                                              {"devices", int(cabinet.devices.size())}});
    label(p, {left + width - 211.0, double(y), 194, 36}, detail + "   #" + QString::number(part),
          style.text, Face::label, Qt::AlignRight | Qt::AlignVCenter);
}

void RackWindow::Impl::paintColumn(QPainter &p, int index, bool hasBackdrop)
{
    const auto &column = columns[index];
    const auto area = column.content;
    {
        const int left = area.left();
        p.save();
        p.setClipRect(area, Qt::IntersectClip);
        const bool io = column.io;
        const int delta = column.vertical->value() % Style::pitch;
        for (const int offset : {left, left + width - style.railWidth})
        {
            if (!physical)
            {
                p.fillRect(offset, area.y(), style.railWidth, area.height(), style.rail);
                continue;
            }
            const int center = offset + style.railWidth / 2;
            QLinearGradient metal(offset, 0, offset + style.railWidth, 0);
            metal.setColorAt(0, style.bg);
            metal.setColorAt(0.22, style.rail);
            metal.setColorAt(0.48, style.border);
            metal.setColorAt(0.82, style.rail);
            metal.setColorAt(1, style.bg);
            p.fillRect(offset, area.y(), style.railWidth, area.height(), metal);
            for (int n = area.y() - delta + Style::pitch / 2; n < area.bottom() + Style::pitch;
                 n += Style::pitch)
            {
                p.fillRect(center - 9, n - 9, 18, 18, style.blank);
                p.fillRect(center - 7, n - 7, 14, 14, style.screw);
                p.fillRect(center - 5, n - 5, 10, 10, style.slot);
                p.fillRect(center - 5, n + 4, 10, 1, style.edge);
            }
        }
        p.restore();
        const int blankTop = std::max(column.occupied, area.top());
        if (blankTop >= bottom())
            return;
        const QRect empty{left + style.railWidth, blankTop, width - 2 * style.railWidth, bottom() - blankTop};
        // A theme underlay should remain visible through unoccupied rack space.
        C::drawSurface(p, QRectF(empty).adjusted(0.5, 0.5, -0.5, -0.5),
                       hasBackdrop ? QBrush(Qt::NoBrush) : QBrush(style.blank), style.border, style.radius);
        if (empty.height() >= 46)
        {
            if (hasBackdrop)
            {
                p.fillRect(QRect(empty.x() + 12, empty.bottom() - 36, 112, 24), style.blank);
                p.fillRect(QRect(empty.right() - 141, empty.bottom() - 36, 124, 24), style.blank);
            }
            label(p, QRect(empty.x() + 18, empty.bottom() - 36, 100, 24),
                  rackNumber(column.group) + "    /    " + (io ? QStringLiteral("I/O") : rackText("rack.free", "Free")), style.muted,
                  Face::readout);
            label(p, QRect(empty.right() - 135, empty.bottom() - 36, 112, 24),
                  rackText("rack.space", "Empty space"), style.muted, Face::label,
                  Qt::AlignRight | Qt::AlignVCenter);
        }
    }
}

void RackWindow::Impl::paintChassis(QPainter &p, const Strip &strip)
{
    p.save();
    p.setClipRect(strip.clip, Qt::IntersectClip);
    const auto r = strip.rect;
    if (!strip.device->online)
        p.setOpacity(p.opacity() * PatchbayCanvas::offlineNodeOpacity());
    const auto face = rear ? style.rear : style.front;
    if (!physical)
    {
        box(p, r, face, style.border);
        if (rear)
            paintRearSockets(p, strip);
        p.restore();
        return;
    }
    const int upper = r.y() + Style::pitch / 2;
    const int lower = r.bottom() + 1 + Style::gutter - Style::pitch / 2;
    const int leftStud = r.left() - style.railWidth + style.railWidth / 2;
    const int rightStud = r.right() + 1 + style.railWidth / 2;
    const auto plate = QRectF(r).adjusted(0.5, 0.5, -0.5, -0.5);
    // A single folded panel. Leave the flange open at its inner edge so
    // there is no line or strip of background between it and the face.
    QPainterPath chassis;
    chassis.addRoundedRect(plate, style.radius, style.radius);
    for (int side : {leftStud, rightStud})
    {
        const bool left = side == leftStud;
        for (int y : {upper, lower})
        {
            const qreal end = left ? plate.left() + style.radius + 1 : plate.right() - style.radius - 1;
            QRectF tab(left ? side - 8.5 : end, y - 8.5, 0, 17);
            tab.setRight(left ? end : side + 8.5);
            QPainterPath ear;
            ear.addRoundedRect(tab, style.radius, style.radius);
            chassis = chassis.united(ear);
        }
    }
    p.fillPath(chassis, face);
    p.setPen(QPen(style.border, 1));
    p.setBrush(Qt::NoBrush);
    p.drawPath(chassis);
    for (int side : {leftStud, rightStud})
    {
        for (int y : {upper, lower})
        {
            QRadialGradient cap(side - 2, y - 2, 8);
            cap.setColorAt(0, style.plug);
            cap.setColorAt(1, style.screw);
            C::drawMarker(p, QPointF(side, y), 6.5, cap, style.blank);
            p.setPen(QPen(style.slot, 1.6, Qt::SolidLine, Qt::RoundCap));
            p.drawLine(side - 3, y - 3, side + 3, y + 3);
            p.drawLine(side + 3, y - 3, side - 3, y + 3);
        }
    }
    if (rear)
        paintRearSockets(p, strip);
    p.restore();
}
