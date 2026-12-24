// SPDX-License-Identifier: AGPL-3.0-only
void RackWindow::Impl::paintFront(QPainter &p, const Strip &strip)
{
    if (strip.io())
    {
        if (strip.segment == 0)
            paintSystemLoad(p, strip);
        else if (strip.input.range.count > 0)
            paintMeters(p, strip, strip.input, false);
        else if (strip.output.range.count > 0)
            paintMeters(p, strip, strip.output, true);
        return;
    }
    const auto r = strip.rect;
    const auto &device = *strip.device;
    const bool first = strip.segment == 0;
    const bool plugin = strip.plugin() && first;
    const bool matrix = device.plugin == "mod_midi_matrix";
    const int titleHeight = matrix ? r.height() : plugin ? 52 : 40;
    const int left = r.x() + (strip.stageBox() || !first ? 16 : 44);
    const int reserved = first ? (plugin          ? 226
                                  : device.splitter ? (r.width() > 520 ? 376 : 172)
                                                    : 164)
                               : 20;
    const int titleWidth = r.right() - reserved - left;
    auto name = strip.stageBox()
                    ? (device.name.isEmpty()
                           ? rackText("rack.stageBox", "Stage box")
                           : device.name + QStringLiteral("  ·  ") + rackText("rack.stageBox", "Stage box"))
                    : device.name;
    if (plugin)
    {
        const auto model = models.find(strip.key);
        if (model != models.end())
        {
            if (name.isEmpty() && !model->second.name.isEmpty())
                name = model->second.name;
            if (!usesNodePanel(model->second) && model->second.mappings.empty() &&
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
              rackText("rack.noPorts", "No ports"),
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
    const auto &device = *strip.device;
    const bool isIo = strip.io();
    const bool isStageBox = strip.stageBox();
    const auto fmtNum = [](int n) { return QStringLiteral("%1").arg(n, 2, 10, QLatin1Char('0')); };
    const auto &firstPort = *bank.ports[bank.range.first];
    const auto &lastPort = *bank.ports[bank.range.first + bank.range.count - 1];
    const bool isMidiBank = firstPort.kind == Core::PortKind::midi;
    const int firstIndex = firstPort.groupIndex >= 0 ? firstPort.groupIndex : bank.range.first;
    const int lastIndex =
        lastPort.groupIndex >= 0 ? lastPort.groupIndex : bank.range.first + bank.range.count - 1;
    int start = 0;
    int pitch = 1;
    int meterHeight = 10;
    int top = 0;
    if (isIo)
    {
        const auto r = strip.rect;
        const int titleHeight = 40;
        const int left = r.x() + 16;
        const QString kindPrefix =
            isMidiBank ? QStringLiteral("MIDI ") : rackText("rack.audio", "Audio") + QLatin1Char(' ');
        const QString title =
            kindPrefix +
            (output ? rackText("rack.outputBank", "Output {first}–{last}",
                               {{"first", fmtNum(firstIndex + 1)}, {"last", fmtNum(lastIndex + 1)}})
                    : rackText("rack.inputBank", "Input {first}–{last}",
                               {{"first", fmtNum(firstIndex + 1)}, {"last", fmtNum(lastIndex + 1)}}));
        const bool hasAudio = !isMidiBank;
        const int reserved = hasAudio ? 72 : 16;
        label(p, QRect(left, r.y(), r.right() - reserved - left, titleHeight), title,
              device.online ? style.text : style.muted, Face::title, Qt::AlignLeft | Qt::AlignVCenter, true);
        if (hasAudio)
            label(p, QRect(r.right() - 72, r.y(), 56, titleHeight), QStringLiteral("dBFS"), style.muted,
                  Face::label, Qt::AlignRight | Qt::AlignVCenter);
        p.fillRect(r.x() + 14, r.y() + titleHeight, r.width() - 28, 1, style.border);
        start = r.x() + 16;
        pitch = std::min(54, std::max(1, (r.width() - 32) / bank.range.count));
        top = r.y() + titleHeight + 28;
        meterHeight = std::max(10, r.bottom() - 26 - top);
    }
    else
    {
        auto area = bank.area;
        if (!device.online)
            area.adjust(0, 16, 0, 0);
        start = area.x() + 48;
        pitch = std::min(54, (area.width() - 48) / bank.range.count);
        meterHeight = std::min(63, std::max(10, area.height() - 41));
        top = area.top() + 20;
        label(p, QRect(area.x() + 5, top, 44, 24), directionLabel(output), style.text, Face::label);
        if (isStageBox)
        {
            label(p, QRect(area.x() + 5, top + 20, 46, 18),
                  isMidiBank ? QStringLiteral("MIDI") : rackText("rack.audio", "Audio"),
                  isMidiBank ? style.cableMidi : style.muted, Face::readout);
            label(p, QRect(area.x() + 5, top + 38, 46, 18),
                  QStringLiteral("%1–%2").arg(firstIndex + 1).arg(lastIndex + 1), style.muted, Face::readout);
        }
        else
        {
            const auto info = bank.range.count < int(bank.ports.size())
                                  ? QStringLiteral("%1–%2")
                                        .arg(bank.range.first + 1)
                                        .arg(bank.range.first + bank.range.count)
                                  : QStringLiteral("%1 CH").arg(bank.ports.size());
            label(p, QRect(area.x() + 5, top + 26, 46, 20), info, style.muted, Face::readout);
        }
    }
    const auto &meterContext = isStageBox ? device.childContext : strip.key.context;
    for (int j = 0; j < bank.range.count; ++j)
    {
        const auto &port = *bank.ports[bank.range.first + j];
        const int center = start + pitch * j + pitch / 2;
        const auto *sample = port.online ? session->reading(meterContext, port.meterPort) : nullptr;
        const QRectF meter(center - 5, top, 10, meterHeight);
        const QRect caption(center - pitch / 2, top - 20, pitch, 18);
        const int displayIndex = port.groupIndex >= 0 ? port.groupIndex : bank.range.first + j;
        label(p, caption,
              isIo         ? fmtNum(displayIndex + 1)
              : isStageBox ? QString::number(displayIndex + 1)
                           : portCaption(port),
              style.meter.labelColor, Face::readout, Qt::AlignCenter);
        if (isIo)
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

void RackWindow::Impl::paintSystemLoad(QPainter &p, const Strip &strip)
{
    const auto r = strip.rect;
    const auto &device = *strip.device;
    const int titleHeight = 40;
    const int left = r.x() + 16;
    const int reserved = 98;
    const QString title = rackText("rack.systemLoad", "System load");
    const QFontMetrics titleMetrics(style.font(Face::title, true));
    const QFontMetrics labelMetrics(style.font(Face::label));
    const QFontMetrics readoutMetrics(style.font(Face::readout));

    const ProcessingTime timing =
        session && session->processingTime ? session->processingTime(strip.key.context) : ProcessingTime{};
    const auto formatMs = [](float ms) -> QString {
        if (!std::isfinite(ms) || ms < 0.0f)
            return {};
        if (ms >= 100.0f)
            return QString::number(ms, 'f', 1);
        return QString::number(ms, 'f', 2);
    };
    const QString procText = rackText("rack.processing", "Subgraph");
    const QString avgLabel = rackText("rack.average", "Avg");
    const QString peakLabel = rackText("rack.peak", "Peak");
    const QString avgText = formatMs(timing.averageMs);
    const QString peakText = formatMs(timing.peakMs);
    const QString unit = QStringLiteral("ms");

    const int numWidth = std::max(readoutMetrics.horizontalAdvance(QStringLiteral("99.99")), 36);
    const int unitWidth = readoutMetrics.horizontalAdvance(unit) + 2;
    const int timingWidth = labelMetrics.horizontalAdvance(procText) + 10 +
                            labelMetrics.horizontalAdvance(avgLabel) + 4 + numWidth + unitWidth + 10 +
                            labelMetrics.horizontalAdvance(peakLabel) + 4 + numWidth + unitWidth;
    const int titleWidth = titleMetrics.horizontalAdvance(title);
    const int headerAvail = r.right() - reserved - left;
    const bool inlineTiming = headerAvail >= titleWidth + 12 + timingWidth;

    label(p, QRect(left, r.y(), inlineTiming ? titleWidth + 4 : headerAvail, titleHeight), title,
          device.online ? style.text : style.muted, Face::title, Qt::AlignLeft | Qt::AlignVCenter, true);

    const auto drawTiming = [&](int x, int y, int h) {
        auto advance = [&](const QString &text, const QColor &color, Face face, int width) {
            label(p, QRect(x, y, width, h), text, color, face, Qt::AlignLeft | Qt::AlignVCenter);
            x += width;
        };
        const int procW = labelMetrics.horizontalAdvance(procText);
        advance(procText, style.muted, Face::label, procW);
        x += 10;

        const auto drawMetric = [&](const QString &cap, const QString &val, const QColor &color) {
            const int capW = labelMetrics.horizontalAdvance(cap);
            advance(cap, style.muted, Face::label, capW);
            x += 4;
            const QRectF numRect(x, y + (h - 16) / 2.0, numWidth, 16);
            if (val.isEmpty())
            {
                label(p, QRect(x, y, numWidth, h), QStringLiteral("—"), style.muted, Face::readout,
                      Qt::AlignCenter);
            }
            else if (physical)
            {
                style.drawSegmentNumber(p, numRect, val, color);
            }
            else
            {
                label(p, QRect(x, y, numWidth, h), val, color, Face::readout,
                      Qt::AlignRight | Qt::AlignVCenter);
            }
            x += numWidth + 2;
            advance(unit, style.muted, Face::readout, unitWidth - 2);
        };
        drawMetric(avgLabel, avgText, style.accent);
        x += 10;
        drawMetric(peakLabel, peakText, style.amber);
    };

    if (inlineTiming)
        drawTiming(r.right() - reserved - timingWidth, r.y(), titleHeight);

    p.fillRect(r.x() + 14, r.y() + titleHeight, r.width() - 28, 1, style.border);

    int cardsTop = r.y() + titleHeight + 10;
    if (!inlineTiming)
    {
        drawTiming(left, r.y() + titleHeight + 2, 24);
        cardsTop = r.y() + titleHeight + 28;
    }

    std::array<std::array<float, 60>, 3> history;
    for (auto &series : history)
        series.fill(-1.0f);
    if (session)
    {
        const auto &samples = session->loadHistory();
        if (!samples.empty())
        {
            const qint64 latestMs = samples.back().timeMs;
            for (const auto &sample : samples)
            {
                const qint64 ageSec = (latestMs - sample.timeMs) / 1000;
                if (ageSec < 0 || ageSec >= 60)
                    continue;
                const size_t slot = size_t(59 - ageSec);
                for (size_t k = 0; k < 3; ++k)
                    history[k][slot] = sample.percent[k];
            }
        }
    }

    const int pad = 12;
    const int gap = 10;
    const int cardW = std::max(1, (r.width() - 2 * pad - 2 * gap) / 3);
    const int cardH = std::max(1, r.bottom() - cardsTop - 10);
    const std::array<QString, 3> labels = {
        QStringLiteral("CPU"),
        QStringLiteral("RAM"),
        QStringLiteral("JACK DSP"),
    };
    const std::array<QColor, 3> colors = {
        style.accent,
        style.boundary,
        style.amber,
    };
    for (int k = 0; k < 3; ++k)
    {
        const QRectF card(r.x() + pad + k * (cardW + gap), cardsTop, cardW, cardH);
        style.drawLoadDisplay(p, card, labels[size_t(k)], history[size_t(k)], colors[size_t(k)], physical);
    }
}
