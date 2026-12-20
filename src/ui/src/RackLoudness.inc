// SPDX-License-Identifier: AGPL-3.0-only
// The rack is a separate display for the shared loudness capture. Its
// arrangement never depends on the Control Deck editor's size or grid.
void paintRackLoudness(QPainter &painter, const std::vector<unsigned> &visible,
                       const std::array<Common::MeterValue, 8> &values, const char *const *names,
                       const char *const *units,
                       const std::optional<Common::MeterCustomLoudnessPreset> &reference)
{
    using Style = Controls::RackStyle;
    const auto &s = *rackStyle;
    const auto area = owner.rect().adjusted(10, 7, -10, -8);
    const auto small = s.font(Style::Face::readout);
    const auto title = s.font(Style::Face::label, true);
    const auto number = s.font(Style::Face::title, true);
    const int line = QFontMetrics(small).height() + 2;
    const int header = line + 6;
    const auto text = [&](const QRect &bounds, const QString &value, const QFont &font, const QColor &color,
                          Qt::Alignment align = Qt::AlignCenter) {
        Controls::drawElidedText(painter, bounds, value, font, color, align);
    };
    if (reference)
    {
        const auto &preset = *reference;
        QString name = preset.displayName;
        if (Common::findMeterLoudnessPreset(preset.id.toStdString()))
            name = preset.id.toUpper().replace('-', ' ');
        auto target = QString::number(preset.targetIntegratedLufs, 'g', 5);
        if (preset.alternateTargetHighLufs)
            target += " – " + QString::number(*preset.alternateTargetHighLufs, 'g', 5);
        target += " LUFS";
        const auto peak = QString::number(preset.maximumTruePeakDbtp, 'g', 5) + " dBTP";
        int right = area.right() - 3;
        const auto fixedReading = [&](const QString &label, const QString &value, const QColor &color) {
            const auto caption = label + "  " + value;
            const int measured = QFontMetrics(small).horizontalAdvance(caption) + 2;
            const auto shown = measured <= area.width() * 2 / 5 ? caption : value;
            const int width = QFontMetrics(small).horizontalAdvance(shown) + 3;
            text({right - width, area.y(), width, header}, shown, small, color);
            right -= width + 18;
        };
        fixedReading(UI::localizedText(domain.toUtf8().constData(), "analysisReferencePeak", "Max"), peak,
                     s.lcdCeiling);
        fixedReading(UI::localizedText(domain.toUtf8().constData(), "analysisReference", "Ref"), target,
                     s.lcdReference);
        text({area.x() + 4, area.y(), std::max(0, right - area.x() - 4), header}, name, title, s.lcdText,
             Qt::AlignVCenter | Qt::AlignLeft);
    }
    painter.fillRect(area.x(), area.top() + header, area.width(), 1, s.lcdTrack);
    if (visible.empty())
    {
        text(area, QStringLiteral("—"), number, s.lcdLabel);
        return;
    }
    const QRect body = area.adjusted(0, header + 4, 0, 0);
    const int count = int(visible.size());
    const int minimum = QFontMetrics(number).horizontalAdvance("-100.0") + 8;
    const int rows = body.width() / count < minimum ? 2 : 1;
    const int columns = (count + rows - 1) / rows;
    const int rowHeight = body.height() / rows;
    const auto valueFont = rows == 1 ? number : title;
    const int valueHeight = QFontMetrics(valueFont).height() + 2;
    for (int i = 0; i < count; ++i)
    {
        const auto index = visible[i];
        const auto metric = values[index];
        const int column = i % columns;
        const int row = i / columns;
        const int cells = std::min(columns, count - row * columns);
        const int x = body.left() + column * body.width() / cells;
        const auto cell = QRect(x, body.top() + row * rowHeight,
                                body.left() + (column + 1) * body.width() / cells - x, rowHeight);
        const auto accent = Controls::themeTokenColor("meter-bridge", accents[index], s.accent);
        if (column)
            painter.fillRect(cell.left(), cell.y() + 4, 1, cell.height() - 8, s.lcdTrack);
        if (!column && row)
            painter.fillRect(body.x(), cell.y(), body.width(), 1, s.lcdTrack);
        text({cell.x(), cell.y(), cell.width(), line + 2}, QString::fromLatin1(names[index]), title, accent);
        const auto value = !metric.valid                  ? QStringLiteral("—")
                           : !std::isfinite(metric.value) ? QStringLiteral("−∞")
                                                          : QString::number(metric.value, 'f', 1);
        const bool over =
            reference && index == 4 && metric.valid && metric.value > reference->maximumTruePeakDbtp;
        text({cell.x(), cell.bottom() - line - valueHeight, cell.width(), valueHeight}, value, valueFont,
             over ? s.danger : s.lcdText);
        text({cell.x(), cell.bottom() - line, cell.width(), line}, QString::fromLatin1(units[index]), small,
             s.lcdLabel);
        const int w = std::min(32, cell.width() / 2);
        const auto bar = QRect(cell.center().x() - w / 2, cell.y() + line + 6, w,
                               std::max(1, cell.height() - 2 * line - valueHeight - 10));
        Controls::MeterStyle meter;
        meter.minimumDb = index == 3 ? 0 : -72;
        meter.maximumDb = index == 3 ? 40 : 12;
        meter.vertical = true;
        meter.zones = {{meter.maximumDb, accent, s.lcdTrack}};
        meter.border = s.lcdTrack;
        Controls::drawMeter(painter, bar, metric.valid ? metric.value : meter.minimumDb, std::nullopt, meter);
        for (int y = bar.bottom() - 4; y > bar.top(); y -= 5)
            painter.fillRect(bar.x(), y, bar.width(), 1, s.lcdSurface);
    }
}
