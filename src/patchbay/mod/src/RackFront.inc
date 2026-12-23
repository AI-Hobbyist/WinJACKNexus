// SPDX-License-Identifier: AGPL-3.0-only
void RackWindow::Impl::paintFront(QPainter &p, const Strip &strip)
{
    const auto r = strip.rect;
    const auto &device = *strip.device;
    const bool first = strip.segment == 0;
    const bool plugin = strip.plugin() && first;
    const bool matrix = device.plugin == "mod_midi_matrix";
    const int titleHeight = matrix ? r.height() : plugin ? 52 : 40;
    const int left = r.x() + (strip.io() || !first ? 16 : 44);
    const int reserved = first ? (strip.io()        ? 98
                                  : plugin          ? 226
                                  : device.splitter ? (r.width() > 520 ? 376 : 172)
                                                    : 164)
                               : 20;
    const int titleWidth = r.right() - reserved - left;
    auto name = strip.io() ? rackText("rack.io", "Rack I/O") : device.name;
    if (plugin)
    {
        const auto model = models.find(strip.key);
        if (model != models.end())
        {
            if (name.isEmpty() && !model->second.name.isEmpty())
                name = model->second.name;
            if (!model->second.panel && model->second.mappings.empty() &&
                (model->second.available || model->second.reported))
                label(p, strip.parameterRect().adjusted(8, 55, -8, -9),
                      !model->second.available
                          ? rackText("rack.paramUnavailable", "Parameter controls unavailable")
                          : rackText("rack.noParameters", "No writable parameters"),
                      style.muted, Face::label, Qt::AlignCenter);
        }
    }
    name = panelName(strip, name, titleWidth);
    label(p, QRect(left, r.y(), titleWidth, titleHeight), name, device.online ? style.text : style.muted,
          Face::title, Qt::AlignLeft | Qt::AlignVCenter, true);
    if (matrix)
        return;
    p.fillRect(r.x() + 14, r.y() + titleHeight, r.width() - 28, 1, style.border);
    if (mixerDevice(device) || deckPlot(device))
        return;
    if (strip.io() && first && r.width() >= 436)
    {
        label(p, QRect(r.x() + 154, r.y(), 119, 40), rackText("rack.monitor", "Monitor"), style.accent,
              Face::readout);
        const bool audio = std::any_of(device.sockets.begin(), device.sockets.end(),
                                       [](const Socket &port) { return port.kind == Core::PortKind::audio; });
        if (audio)
            label(p, QRect(r.right() - 155, r.y(), 62, 40), QStringLiteral("dBFS"), style.muted, Face::label,
                  Qt::AlignRight | Qt::AlignVCenter);
    }
    if (!device.online)
        label(p, QRect(left, r.y() + titleHeight + 2, r.width() - 64, 20),
              rackText("rack.unavailable", "Offline · saved ports are unavailable"), style.danger);
    if (device.plugin == "mod_midi_spilit" && device.online)
    {
        // A MIDI Split output carries one channel. Display the Note On
        // velocity on a linear 0–127 scale, independently for all 16 ports.
        const int count = std::min(16, int(strip.output.ports.size()));
        const int pitch = (r.width() - 32) / 16;
        for (int i = 0; i < count; ++i)
        {
            const auto *port = strip.output.ports[i];
            const auto *sample =
                port->online ? session->reading(strip.key.context, port->meterPort) : nullptr;
            const int velocity =
                sample && sample->active ? qBound(0, qRound(127 * sample->heldPeak), 127) : 0;
            const int x = r.x() + 16 + i * pitch;
            const QRectF bar(x + pitch / 2 - 5, r.y() + 63, 10, 61);
            label(p, QRect(x, r.y() + 42, pitch, 20), QString::number(i + 1), style.meter.labelColor,
                  Face::readout, Qt::AlignCenter);
            auto velocityStyle = style.meter;
            velocityStyle.minimumDb = 0;
            velocityStyle.maximumDb = 127;
            velocityStyle.zones = {{127, style.cableMidi, style.blank}};
            velocityStyle.showPeak = false;
            C::drawMeter(p, bar, velocity, std::nullopt, velocityStyle);
            label(p, QRect(x, r.y() + 126, pitch, 22),
                  sample ? QString::number(velocity) : QStringLiteral("—"),
                  velocity ? style.cableMidi : style.muted, Face::readout, Qt::AlignCenter);
        }
        return;
    }
    if (device.splitter && device.online)
    {
        paintSplitter(p, strip);
        return;
    }
    if (plugin)
    {
        if (strip.input.ports.empty() && strip.output.ports.empty())
            return;
        const int divider = strip.parameterRect().right() + 4;
        p.fillRect(divider, r.top() + titleHeight + 8, 1, r.height() - titleHeight - 16, style.border);
        for (bool output : {false, true})
        {
            if (!output && strip.instrument)
                continue;
            const auto &ports = output ? strip.output.ports : strip.input.ports;
            const auto *sample = ports.empty()
                                     ? nullptr
                                     : session->reading(strip.key.context, ports.front()->meterPort, ports);
            const QRect meter(r.right() + 1 - 6 - (output ? 1 : 2) * Strip::meterColumn,
                              r.y() + titleHeight + 8, Strip::meterColumn, r.height() - titleHeight - 16);
            C::SplitterPanel::drawChannel(p, style, meter, directionLabel(output),
                                          sample ? &sample->meter : nullptr, true);
        }
        return;
    }
    if (strip.input.ports.empty() && strip.output.ports.empty())
    {
        label(p, QRect(r.x() + 12, r.bottom() - 48, r.width() - 24, 34),
              strip.io() ? rackText("rack.noBoundary", "Add boundary inputs and outputs in the node graph.")
                         : rackText("rack.noPorts", "No ports"),
              style.muted, Face::label, Qt::AlignCenter);
        return;
    }
    if (device.deckId.isEmpty() && strip.input.range.count && strip.output.range.count)
        p.fillRect(strip.output.area.left() - 8, r.y() + 52, 1, r.height() - 65, style.border);
    paintMeters(p, strip, strip.input, false);
    paintMeters(p, strip, strip.output, true);
}

void RackWindow::Impl::paintMeters(QPainter &p, const Strip &strip, const Bank &bank, bool output)
{
    if (!bank.range.count)
        return;
    auto area = bank.area;
    const auto &device = *strip.device;
    if (!device.online)
        area.adjust(0, 16, 0, 0);
    const int start = area.x() + 48;
    const int pitch = std::min(54, (area.width() - 48) / bank.range.count);
    const int meterHeight = std::min(63, std::max(10, area.height() - 41));
    const int top = area.top() + 20;
    label(p, QRect(area.x() + 5, top, 44, 24), directionLabel(output), style.text, Face::label);
    const auto info =
        bank.range.count < int(bank.ports.size())
            ? QStringLiteral("%1–%2").arg(bank.range.first + 1).arg(bank.range.first + bank.range.count)
            : QStringLiteral("%1 CH").arg(bank.ports.size());
    label(p, QRect(area.x() + 5, top + 26, 46, 20), info, style.muted, Face::readout);
    for (int j = 0; j < bank.range.count; ++j)
    {
        const auto &port = *bank.ports[bank.range.first + j];
        const int center = start + pitch * j + pitch / 2;
        const auto *sample = port.online ? session->reading(strip.key.context, port.meterPort) : nullptr;
        const QRectF meter(center - 5, top, 10, meterHeight);
        const QRect caption(center - pitch / 2, top - 20, pitch, 18);
        label(p, caption, strip.io() ? QString::number(bank.range.first + j + 1) : portCaption(port),
              style.meter.labelColor, Face::readout, Qt::AlignCenter);
        if (strip.io())
        {
            const QRect column(caption.x(), caption.y(), pitch, meterHeight + 37);
            ioMeters.emplace_back(column.intersected(strip.clip), port.key);
        }
        if (port.kind != Core::PortKind::audio)
        {
            C::drawMarker(p, meter.center(), 5, sample && sample->active ? style.cableMidi : style.blank,
                          sample ? style.cableMidi : style.muted);
            continue;
        }
        if (sample)
        {
            C::drawMeter(p, meter, sample->meter.levelDb(), sample->meter.peakDb(), style.meter);
            if (sample->meter.peakDb() > 0)
                p.fillRect(center - 6, top - 1, 12, 3, style.danger);
        }
        else
        {
            C::drawSurface(p, meter, style.blank, style.border, 0);
            label(p, meter.adjusted(-3, 0, 3, 0), QStringLiteral("—"), style.muted, Face::readout,
                  Qt::AlignCenter);
        }
        const auto db = sample ? sample->meter.levelDb() : -72.0;
        QString value = !sample ? QStringLiteral("—")
                        : db <= -72
                            ? QStringLiteral("−∞")
                            : (db > 0 ? QStringLiteral("+") : QString{}) + QString::number(db, 'f', 1);
        if (sample && db > -72 &&
            QFontMetrics(style.font(Face::readout)).horizontalAdvance(value) > pitch - 1)
            value = QString::number(db, 'f', 0);
        const QRect textRect(center - pitch / 2, top + meterHeight, pitch, 17);
        label(p, textRect, value, db > 0 ? style.danger : style.text, Face::readout, Qt::AlignCenter);
    }
}
