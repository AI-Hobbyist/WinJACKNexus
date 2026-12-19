// SPDX-License-Identifier: AGPL-3.0-only
#include <QImage>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QStyle>
#include <QTimer>
#include <WinJACKNexus/Common/LoudnessEngine.hpp>
#include <WinJACKNexus/Common/MeterCustomLoudnessPresets.hpp>
#include <WinJACKNexus/Common/MeterLoudnessPresetCatalog.hpp>
#include <WinJACKNexus/Common/MixerPolarCurve.hpp>
#include <WinJACKNexus/UI/ApplicationSettings.hpp>
#include <WinJACKNexus/UI/AudioAnalysisWidget.hpp>
#include <WinJACKNexus/UI/Controls.hpp>
#include <WinJACKNexus/UI/LocalizedText.hpp>
#include <WinJACKNexus/UI/MetricReadout.hpp>
#include <WinJACKNexus/UI/RackStyle.hpp>
#include <WinJACKNexus/UI/ThemeCore.hpp>
#include <WinJACKNexus/UI/ThemeManager.hpp>
#include <WinJACKNexus/UI/MixerPolarPlot.hpp>
#include <algorithm>
#include <bit>
#include <cstring>
#include <numbers>
#include <map>
#include <vector>

namespace WinJACKNexus::UI
{
namespace
{
using Kind = Common::AnalysisKind;
const char *roles[]{"MONO", "L", "R", "C", "LFE", "Ls", "Rs", "Lrb", "Rrb"};
QString role(unsigned channel, unsigned count)
{
    return QString::fromLatin1(roles[count == 1 ? 0 : channel + 1]);
}
QColor color(const QWidget &widget, const QString &token, QPalette::ColorRole fallback)
{
    return Controls::themeTokenColor("global", token, widget.palette().color(fallback));
}
QColor channelColor(const QWidget &widget, unsigned channel)
{
    return color(widget, QStringLiteral("analysis-channel-%1").arg(channel + 1), QPalette::Highlight);
}
QColor blend(const QColor &first, const QColor &second, double position)
{
    return QColor::fromRgbF(first.redF() + (second.redF() - first.redF()) * position,
                            first.greenF() + (second.greenF() - first.greenF()) * position,
                            first.blueF() + (second.blueF() - first.blueF()) * position);
}
// A single GUI-side history for each SPSC capture. Multiple visible views
// consume blocks on the GUI thread and use the same FFT, waveform and cursor.
struct PlotHistory
{
    std::array<std::array<float, 1024>, 8> wave{};
    std::array<std::array<double, 512>, 8> powers{};
    std::array<double, 8> rms{};
    Common::MixerPolarCurve polarCurve;
    std::uint64_t polarSamples{};
    std::array<QImage, 8> history;
    unsigned position{}, pending{}, rate{48000};
    std::uint64_t revision{};
    bool lastSeparate{}, lastLog{};
    Common::SpectrogramPalette lastPalette = Common::SpectrogramPalette::rainbow;
};

std::shared_ptr<PlotHistory> sharedHistory(Common::AnalysisCapture *capture)
{
    static std::map<Common::AnalysisCapture *, std::weak_ptr<PlotHistory>> histories;
    std::erase_if(histories, [](const auto &item) { return item.second.expired(); });
    auto &entry = histories[capture];
    if (auto existing = entry.lock())
        return existing;
    auto result = std::make_shared<PlotHistory>();
    entry = result;
    return result;
}
} // namespace
class AudioAnalysisWidget::Impl
{
  public:
    AudioAnalysisWidget &owner;
    std::shared_ptr<Common::AnalysisCapture> source;
    QTimer timer;
    QString domain;
    std::array<MetricReadout *, 8> readouts{};
    std::shared_ptr<PlotHistory> plot = sharedHistory(source.get());
    std::optional<Controls::RackStyle> rackStyle;
    static constexpr const char *accents[]{"chart-series-momentary-stroke",  "chart-series-short-term-stroke",
                                           "chart-series-integrated-stroke", "chart-series-lra-stroke",
                                           "chart-series-true-peak-stroke",  "chart-series-peak-stroke",
                                           "chart-series-rms-stroke",        "chart-series-peak-stroke"};

    Impl(AudioAnalysisWidget &widget, std::shared_ptr<Common::AnalysisCapture> capture, QString domain)
        : owner(widget), source(std::move(capture)), domain(std::move(domain))
    {
        timer.setParent(&owner);
        bindRefreshTimer(timer, &owner);
        QObject::connect(&timer, &QTimer::timeout, &owner, [this] { refresh(); });
        if (source->kind == Kind::spectrogram && plot->history[0].isNull())
            for (unsigned channel = 0; channel < source->channels; ++channel)
            {
                plot->history[channel] = QImage(256, 128, QImage::Format_RGB32);
                plot->history[channel].fill(spectrumColor(0));
            }
        owner.setMinimumSize(200, 120);
        if (auto *core = ThemeManager::installedThemeCore())
            QObject::connect(core, &ThemeCore::themeChanged, &owner, [this] { rackStyle.reset(); });
        if (source->kind == Kind::loudness)
        {
            const char *names[]{"M", "S", "I", "LRA", "dBTP", "Sample Peak", "RMS", "LFE Peak"};
            const char *units[]{"LUFS", "LUFS", "LUFS", "LU", "dBTP", "dBFS", "dBFS", "dBFS"};
            for (unsigned index = 0; index < readouts.size(); ++index)
            {
                auto *readout = new MetricReadout(&owner);
                readout->setObjectName(QStringLiteral("controlDeck.loudnessReadout.%1").arg(index));
                readout->setLabel(QString::fromLatin1(names[index]));
                readout->setUnit(QString::fromLatin1(units[index]));
                readout->setPrecision(1);
                readout->setShowSurface(true);
                readout->setMinimumSize(0, 0);
                readout->setAttribute(Qt::WA_TransparentForMouseEvents);
                readout->hide();
                readouts[index] = readout;
            }
        }
    }
    std::pair<unsigned, unsigned> grid(unsigned count) const
    {
        const unsigned customColumns = source->layoutColumns.load();
        const unsigned customRows = source->layoutRows.load();
        const unsigned columns = customColumns && customRows          ? customColumns
                                 : source->verticalArrangement.load() ? 1
                                                                      : std::max(1u, count);
        const unsigned rows = std::max(1u, (count + columns - 1) / columns);
        return {columns, customColumns && customRows ? std::max(customRows, rows) : rows};
    }
    // Only the embedding widget chooses this display mode. A second viewer
    // must never change the node's own metric mask or numeric layout.
    bool numericCards() const
    {
        return source->numeric.load() && !owner.property("wjn.inlineLoudness").toBool();
    }
    void refreshLoudnessReadouts()
    {
        const auto snapshot = source->loudnessSnapshot();
        const std::array values{snapshot.momentaryLufs,   snapshot.shortTermLufs, snapshot.integratedLufs,
                                snapshot.loudnessRangeLu, snapshot.truePeakDbtp,  snapshot.samplePeakDbfs,
                                snapshot.rmsDbfs,         snapshot.lfePeakDbfs};
        auto palette = ThemePalette::darkRack();
        palette.setColor("panel-bg", color(owner, "surface-panel", QPalette::Base));
        palette.setColor("panel-raised", color(owner, "surface-raised", QPalette::Window));
        palette.setColor("border", color(owner, "border-normal", QPalette::Mid));
        palette.setColor("text", color(owner, "text-primary", QPalette::WindowText));
        palette.setColor("text-muted", color(owner, "text-muted", QPalette::WindowText));
        const int margin = owner.style()->pixelMetric(QStyle::PM_LayoutLeftMargin);
        const QRect area = owner.rect().adjusted(margin, margin, -margin, -margin);
        const auto mask = source->metricMask.load();
        const unsigned count = std::popcount(mask & 0xffu);
        const auto [columns, rows] = grid(count);
        unsigned cell = 0;
        for (unsigned index = 0; index < readouts.size(); ++index)
        {
            auto *readout = readouts[index];
            const bool visible = numericCards() && (mask & (1u << index));
            readout->setVisible(visible);
            if (!visible)
                continue;
            const int width = area.width() / int(columns);
            const int height = area.height() / int(rows);
            readout->setGeometry(QRect(area.left() + int(cell % columns) * width,
                                       area.top() + int(cell / columns) * height, width, height)
                                     .adjusted(margin / 2, margin / 2, -margin / 2, -margin / 2));
            readout->setThemePalette(palette);
            readout->setAccentColor(Controls::themeTokenColor(
                "meter-bridge", accents[index], color(owner, "accent-primary", QPalette::Highlight)));
            readout->setValue(values[index].valid ? std::optional<double>(values[index].value)
                                                  : std::nullopt);
            ++cell;
        }
    }
    void clear()
    {
        plot->wave = {};
        plot->powers = {};
        plot->rms = {};
        plot->polarCurve.clear();
        plot->polarSamples = 0;
        plot->position = plot->pending = 0;
        for (auto &image : plot->history)
            image.fill(spectrumColor(0));
    }
    void analyzeWindow()
    {
        for (unsigned channel = 0; channel < source->channels; ++channel)
        {
            std::array<float, 1024> ordered{};
            for (unsigned sample = 0; sample < 1024; ++sample)
                ordered[sample] = plot->wave[channel][(plot->position + sample) % 1024];
            plot->rms[channel] = Common::analysisRms(ordered);
            if (source->kind != Kind::oscilloscope && source->kind != Kind::polar)
                plot->powers[channel] = Common::analysisSpectrum(ordered);
        }
        if (source->kind == Kind::polar)
        {
            Common::MixerPolarSnapshot snapshot;
            snapshot.sampleRate = plot->rate;
            snapshot.sampleCount = plot->pending;
            snapshot.firstSample = plot->polarSamples;
            plot->polarSamples += plot->pending;
            snapshot.endSample = plot->polarSamples;
            snapshot.sourceLayout = source->channels == 1   ? Common::MixerLayout::mono
                                    : source->channels == 2 ? Common::MixerLayout::stereo
                                    : source->channels == 6 ? Common::MixerLayout::surround51
                                                            : Common::MixerLayout::surround71;
            snapshot.targetLayout = snapshot.sourceLayout;
            for (unsigned channel = 0; channel < source->channels; ++channel)
                snapshot.inputSumSquares[channel] = plot->rms[channel] * plot->rms[channel] * plot->pending;
            plot->polarCurve.accept(snapshot);
        }
        if (source->kind == Kind::spectrogram)
            addSpectrum();
        plot->pending = 0;
    }
    void refresh()
    {
        if (source->kind == Kind::loudness)
        {
            if (!owner.property("wjn.inlineLoudness").toBool())
                refreshLoudnessReadouts();
            owner.setToolTip(source->recordingStatus());
            owner.update();
            return;
        }
        const auto currentRevision = source->revision.load(std::memory_order_acquire);
        if (plot->revision != currentRevision)
        {
            plot->revision = currentRevision;
            source->samples.clear();
            clear();
        }
        const bool separate = source->separate.load();
        const bool logarithmic = source->logarithmic.load();
        const auto palette = source->spectrogramPalette.load();
        if (plot->lastSeparate != separate || plot->lastLog != logarithmic || plot->lastPalette != palette)
        {
            for (auto &image : plot->history)
                image.fill(spectrumColor(0));
            plot->lastSeparate = separate;
            plot->lastLog = logarithmic;
            plot->lastPalette = palette;
        }
        Common::AnalysisFrame frame;
        unsigned read = 0;
        while (read++ < source->samples.capacity() && source->samples.try_pop(frame))
        {
            if (frame.sampleRate != plot->rate)
            {
                plot->rate = frame.sampleRate;
                clear();
            }
            for (unsigned channel = 0; channel < source->channels; ++channel)
                plot->wave[channel][plot->position] = frame.samples[channel];
            plot->position = (plot->position + 1) % 1024;
            ++plot->pending;
            if (source->kind == Kind::spectrogram && plot->pending >= 512)
                analyzeWindow();
        }
        if (plot->pending >= 512)
            analyzeWindow();
        owner.update();
    }
    double power(unsigned panel, unsigned bin) const
    {
        if (source->separate.load())
            return plot->powers[panel][bin];
        return Common::analysisMeanPower(plot->powers, source->channels, bin);
    }
    unsigned binFor(double fraction) const
    {
        const double frequency = source->logarithmic.load()
                                     ? 20 * std::pow(std::max(1.0, plot->rate / 40.0), fraction)
                                     : fraction * plot->rate / 2;
        return std::clamp(unsigned(frequency * 1024 / plot->rate), 0u, 511u);
    }
    QColor spectrumColor(double power) const
    {
        const double db = power > 0 ? 10 * std::log10(power) : -90;
        const double amount = source->kind == Kind::spectrogram ? Common::spectrogramColorAmount(db)
                                                                : std::clamp((db + 90) / 90, 0.0, 1.0);
        const auto palette = source->spectrogramPalette.load();
        if (source->kind == Kind::spectrogram && palette != Common::SpectrogramPalette::custom)
        {
            const auto rgb = Common::spectrogramPaletteColor(palette, amount);
            return QColor::fromRgbF(rgb[0], rgb[1], rgb[2]);
        }
        const auto low = color(owner, "analysis-spectrum-floor", QPalette::Base);
        const auto middle = color(owner, "analysis-spectrum-mid", QPalette::Highlight);
        const auto high = color(owner, "analysis-spectrum-hot", QPalette::BrightText);
        if (source->kind == Kind::spectrogram)
        {
            const std::array stops{low,
                                   color(owner, "analysis-spectrum-violet", QPalette::Highlight),
                                   middle,
                                   color(owner, "analysis-spectrum-cyan", QPalette::Highlight),
                                   color(owner, "analysis-spectrum-green", QPalette::Highlight),
                                   high,
                                   color(owner, "analysis-spectrum-red", QPalette::BrightText)};
            const double position = amount * (stops.size() - 1);
            const auto index = std::min(unsigned(position), unsigned(stops.size() - 2));
            return blend(stops[index], stops[index + 1], position - index);
        }
        return amount < 0.5 ? blend(low, middle, amount * 2) : blend(middle, high, amount * 2 - 1);
    }
    void addSpectrum()
    {
        const unsigned panels = source->separate.load() ? source->channels : 1;
        for (unsigned panel = 0; panel < panels; ++panel)
            for (int row = 0; row < 128; ++row)
            {
                auto *pixels = reinterpret_cast<QRgb *>(plot->history[panel].scanLine(row));
                std::memmove(pixels, pixels + 1, 255 * sizeof(QRgb));
                pixels[255] = spectrumColor(power(panel, binFor(1 - row / 127.0))).rgb();
            }
    }
    QColor chartBorder() const
    {
        return rackStyle ? rackStyle->lcdRim : color(owner, "border-normal", QPalette::Mid);
    }
    QColor chartLabel() const
    {
        return rackStyle ? rackStyle->lcdLabel : color(owner, "text-muted", QPalette::WindowText);
    }
    QColor chartText() const
    {
        return rackStyle ? rackStyle->lcdText : color(owner, "text-primary", QPalette::WindowText);
    }
    QRectF drawAxes(QPainter &painter, const QRectF &bounds)
    {
        const bool spectrogram = source->kind == Kind::spectrogram;
        const auto metrics = owner.fontMetrics();
        const qreal labelHeight = metrics.height();
        const qreal labelWidth = metrics.horizontalAdvance("-90 dBFS") + 4;
        const bool showVertical =
            bounds.width() >= labelWidth + labelHeight * 3 && bounds.height() >= labelHeight * 2;
        const qreal leftMargin = showVertical ? labelWidth : 0;
        const bool showHorizontal =
            bounds.height() >= labelHeight * 3 &&
            bounds.width() - leftMargin - labelHeight / 2 >= metrics.horizontalAdvance("-2.73 s") * 2;
        if (!showHorizontal && !showVertical)
            return bounds;
        const QRectF plotRect =
            bounds.adjusted(leftMargin, showVertical ? labelHeight / 2 : 0,
                            showHorizontal ? -labelHeight / 2 : 0, showHorizontal ? -labelHeight - 4 : 0);
        painter.setPen(chartBorder());
        if (showHorizontal)
            painter.drawLine(plotRect.bottomLeft(), plotRect.bottomRight());
        if (showVertical)
            painter.drawLine(plotRect.bottomLeft(), plotRect.topLeft());
        const auto frequencyText = [](double frequency)
        {
            return frequency >= 1000 ? QString::number(frequency / 1000, 'g', 3) + " kHz"
                                     : QString::number(frequency, 'f', 0) + " Hz";
        };
        for (unsigned tick = 0; showVertical && tick < 3; ++tick)
        {
            const double fraction = tick / 2.0;
            if (tick == 1 && plotRect.height() < labelHeight * 3)
                continue;
            const double frequency = source->logarithmic.load()
                                         ? 20 * std::pow(std::max(1.0, plot->rate / 40.0), fraction)
                                         : fraction * plot->rate / 2;
            const auto text = spectrogram ? frequencyText(frequency)
                                          : QString::number(-90 + fraction * 90, 'f', 0) + " dBFS";
            const double y = plotRect.bottom() - fraction * plotRect.height();
            painter.setPen(chartBorder());
            painter.drawLine(QPointF(plotRect.left() - 3, y), QPointF(plotRect.left(), y));
            painter.setPen(chartLabel());
            painter.drawText(QRectF(bounds.left(), y - labelHeight / 2, labelWidth - 4, labelHeight),
                             Qt::AlignRight | Qt::AlignVCenter,
                             metrics.elidedText(text, Qt::ElideRight, int(labelWidth - 4)));
        }
        for (unsigned tick = 0; showHorizontal && tick < 3; ++tick)
        {
            const double fraction = tick / 2.0;
            if (tick == 1 && plotRect.width() < metrics.horizontalAdvance("12 kHz") * 3)
                continue;
            const double x = plotRect.left() + fraction * plotRect.width();
            const auto text = spectrogram
                                  ? QString::number((fraction - 1) * 256 * 512 / plot->rate, 'f', 2) + " s"
                                  : frequencyText(fraction * plot->rate / 2);
            painter.setPen(chartBorder());
            painter.drawLine(QPointF(x, plotRect.bottom()), QPointF(x, plotRect.bottom() + 3));
            const qreal width = plotRect.width() / 2;
            const qreal left = std::clamp(x - width / 2, plotRect.left(), plotRect.right() - width);
            const auto alignment = tick == 0 ? Qt::AlignLeft : tick == 2 ? Qt::AlignRight : Qt::AlignHCenter;
            painter.setPen(chartLabel());
            painter.drawText(QRectF(left, plotRect.bottom() + 4, width, labelHeight),
                             alignment | Qt::AlignVCenter,
                             metrics.elidedText(text, Qt::ElideRight, int(width)));
        }
        return plotRect;
    }
    void drawIntensityScale(QPainter &painter, const QRectF &bounds)
    {
        const auto metrics = owner.fontMetrics();
        const qreal height = metrics.height();
        const QRectF bar(bounds.left(), bounds.top() + height / 2, height / 2, bounds.height() - height);
        QLinearGradient gradient(bar.bottomLeft(), bar.topLeft());
        for (unsigned stop = 0; stop <= 64; ++stop)
        {
            const double fraction = stop / 64.0;
            const double db = Common::spectrogramMinimumDb +
                              fraction * (Common::spectrogramMaximumDb - Common::spectrogramMinimumDb);
            gradient.setColorAt(fraction, spectrumColor(std::pow(10.0, db / 10)));
        }
        gradient.setColorAt(-Common::spectrogramMinimumDb /
                                (Common::spectrogramMaximumDb - Common::spectrogramMinimumDb),
                            spectrumColor(1));
        painter.fillRect(bar, gradient);
        painter.setPen(chartBorder());
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(bar);
        Controls::MeterStyle style;
        style.vertical = true;
        style.minimumDb = Common::spectrogramMinimumDb;
        style.maximumDb = Common::spectrogramMaximumDb;
        style.tickBandPixels = bounds.right() - bar.right();
        style.tickColor = chartBorder();
        style.labelColor = chartLabel();
        style.ticks = {{-72, "-72 dBFS"}, {-48, "-48 dBFS"}, {-24, "-24 dBFS"},
                       {-12, "-12 dBFS"}, {0, "0 dBFS"},     {12, "+12 dBFS"}};
        Controls::drawMeterScale(
            painter, QRectF(bar.right(), bar.top(), bounds.right() - bar.right(), bar.height()), style);
    }
    void paint(QPainter &painter)
    {
        painter.setRenderHint(QPainter::Antialiasing);
        if (owner.property("wjn.rackDisplay").toBool() || owner.property("wjn.inlineLoudness").toBool())
        {
            if (!rackStyle)
                rackStyle.emplace(owner);
            const auto &s = *rackStyle;
            const auto box = QRectF(owner.rect()).adjusted(0.5, 0.5, -0.5, -0.5);
            painter.fillRect(owner.rect(), s.front);
            // The LCD already owns its bezel and backdrop materials.
            const Controls::PaintAppearance bezel(painter, Controls::Appearance::digital);
            Controls::drawSurface(painter, box, s.lcdFrame, s.lcdRim, s.radius);
            Controls::drawSurface(painter, box.adjusted(3, 3, -3, -3), s.lcdSurface, s.lcdTrack, s.radius);
        }
        else
        {
            rackStyle.reset();
            painter.fillRect(owner.rect(), color(owner, "surface-panel", QPalette::Base));
        }
        const int margin = owner.style()->pixelMetric(QStyle::PM_LayoutLeftMargin);
        QRectF area = QRectF(owner.rect()).adjusted(margin, margin, -margin, -margin);
        if (source->kind == Kind::loudness)
        {
            paintLoudness(painter, area);
            return;
        }
        if (source->kind == Kind::polar)
        {
            polar(painter, area);
            return;
        }
        if (source->kind == Kind::spectrogram)
        {
            const auto metrics = owner.fontMetrics();
            const qreal scaleWidth = metrics.horizontalAdvance("-90 dBFS") + metrics.height();
            if (area.width() >= scaleWidth + metrics.horizontalAdvance("24 kHz") * 4 &&
                area.height() >= metrics.height() * 9)
            {
                drawIntensityScale(painter,
                                   QRectF(area.right() - scaleWidth, area.top(), scaleWidth, area.height()));
                area.adjust(0, 0, -scaleWidth - margin / 2, 0);
            }
        }
        const bool separate = source->separate.load();
        const unsigned panels = separate ? source->channels : 1;
        const bool overlay = !separate && source->kind == Kind::spectrumCurve && source->overlay.load();
        const auto [columns, rows] = panels == 1 ? std::pair{1u, 1u} : grid(panels);
        for (unsigned panel = 0; panel < panels; ++panel)
        {
            QRectF bounds(area.left() + (panel % columns) * area.width() / columns,
                          area.top() + (panel / columns) * area.height() / rows, area.width() / columns,
                          area.height() / rows);
            if (separate)
            {
                const qreal padding = std::min({margin / 2.0, bounds.width() / 8, bounds.height() / 8});
                bounds.adjust(padding / 2, padding / 2, -padding / 2, -padding / 2);
                Controls::drawSurface(
                    painter, bounds,
                    rackStyle ? rackStyle->lcdTrack : color(owner, "surface-raised", QPalette::Window),
                    chartBorder(),
                                      owner.style()->pixelMetric(QStyle::PM_DefaultFrameWidth));
                bounds.adjust(padding, padding, -padding, -padding);
            }
            const QString caption = separate ? role(panel, source->channels) : QStringLiteral("Σ/N");
            painter.setPen(separate ? channelColor(owner, panel)
                                    : chartText());
            if (!separate && (source->kind == Kind::oscilloscope || overlay))
            {
                qreal left = bounds.left();
                for (unsigned channel = 0; channel < source->channels; ++channel)
                {
                    const auto name = role(channel, source->channels);
                    const auto width = owner.fontMetrics().horizontalAdvance(name) + margin;
                    painter.setPen(channelColor(owner, channel));
                    painter.drawText(QRectF(left, bounds.top(), width, owner.fontMetrics().height()),
                                     Qt::AlignLeft | Qt::AlignTop, name);
                    left += width;
                }
            }
            else
                painter.drawText(bounds, Qt::AlignLeft | Qt::AlignTop, caption);
            bounds.adjust(0, owner.fontMetrics().height(), 0, -margin);
            if (source->kind == Kind::spectrogram || source->kind == Kind::spectrumBars ||
                source->kind == Kind::spectrumCurve)
                bounds = drawAxes(painter, bounds);
            painter.setPen(chartBorder());
            painter.setBrush(Qt::NoBrush);
            painter.drawRect(bounds);
            if (source->kind == Kind::spectrogram)
            {
                painter.drawImage(bounds, plot->history[panel]);
                continue;
            }
            painter.save();
            painter.setClipRect(bounds);
            painter.fillRect(bounds, rackStyle ? rackStyle->lcdSurface
                                               : color(owner, "surface-panel", QPalette::Base));
            if (rackStyle && bounds.width() >= 150 && bounds.height() >= 70)
            {
                painter.setPen(rackStyle->lcdTrack);
                for (int col = 1; col < 10; ++col)
                {
                    const auto x = bounds.left() + col * bounds.width() / 10;
                    painter.drawLine(QPointF(x, bounds.top()), QPointF(x, bounds.bottom()));
                }
                for (int row = 1; row < 6; ++row)
                {
                    const auto y = bounds.top() + row * bounds.height() / 6;
                    painter.drawLine(QPointF(bounds.left(), y), QPointF(bounds.right(), y));
                }
            }
            if (source->kind == Kind::oscilloscope)
            {
                painter.setPen(chartBorder());
                painter.drawLine(QPointF(bounds.left(), bounds.center().y()),
                                 QPointF(bounds.right(), bounds.center().y()));
                const unsigned first = separate ? panel : 0;
                const unsigned end = separate ? panel + 1 : source->channels;
                for (unsigned channel = first; channel < end; ++channel)
                {
                    QPainterPath path;
                    for (unsigned sample = 0; sample < 1024; ++sample)
                    {
                        const double value = plot->wave[channel][(plot->position + sample) % 1024];
                        const QPointF point(bounds.left() + sample * bounds.width() / 1023,
                                            bounds.center().y() - value * bounds.height() / 2);
                        if (sample == 0)
                            path.moveTo(point);
                        else
                            path.lineTo(point);
                    }
                    painter.setPen(channelColor(owner, channel));
                    painter.setBrush(Qt::NoBrush);
                    painter.drawPath(path);
                }
            }
            else if (source->kind == Kind::spectrumBars)
            {
                std::array<double, 512> spectrum{};
                for (unsigned bin = 0; bin < spectrum.size(); ++bin)
                    spectrum[bin] = power(panel, bin);
                const auto bands = Common::analysisSpectrumBands(spectrum);
                const double width = bounds.width() / bands.size();
                for (unsigned band = 0; band < bands.size(); ++band)
                {
                    const double value = bands[band];
                    const double db = value > 0 ? 10 * std::log10(value) : -90;
                    const double height = std::clamp((db + 90) / 90, 0.0, 1.0) * bounds.height();
                    painter.fillRect(QRectF(bounds.left() + (band + 0.1) * width, bounds.bottom() - height,
                                            width * 0.8, height),
                                     spectrumColor(value));
                }
            }
            else
            {
                const unsigned curves = overlay ? source->channels : 1;
                for (unsigned curve = 0; curve < curves; ++curve)
                {
                    QPainterPath path;
                    for (unsigned bin = 1; bin < 256; ++bin)
                    {
                        const double value = overlay ? plot->powers[curve][bin * 2] : power(panel, bin * 2);
                        const double db = value > 0 ? 10 * std::log10(value) : -90;
                        const QPointF point(bounds.left() + bin * bounds.width() / 255,
                                            bounds.bottom() -
                                                std::clamp((db + 90) / 90, 0.0, 1.0) * bounds.height());
                        if (bin == 1)
                            path.moveTo(point);
                        else
                            path.lineTo(point);
                    }
                    painter.setPen(channelColor(owner, overlay ? curve : panel));
                    painter.setBrush(Qt::NoBrush);
                    painter.drawPath(path);
                }
            }
            painter.restore();
        }
    }
#include "RackLoudness.inc"

    void paintLoudness(QPainter &painter, const QRectF &area)
    {
        if (numericCards())
            return;
        const auto snapshot = source->loudnessSnapshot();
        const std::array values{snapshot.momentaryLufs,   snapshot.shortTermLufs, snapshot.integratedLufs,
                                snapshot.loudnessRangeLu, snapshot.truePeakDbtp,  snapshot.samplePeakDbfs,
                                snapshot.rmsDbfs,         snapshot.lfePeakDbfs};
        const char *names[]{"M", "S", "I", "LRA", "dBTP", "SP", "RMS", "LFE"};
        const char *units[]{"LUFS", "LUFS", "LUFS", "LU", "dBTP", "dBFS", "dBFS", "dBFS"};
        std::optional<Common::MeterCustomLoudnessPreset> reference =
            Common::findCustomMeterLoudnessPreset(source->loudnessPreset);
        if (!reference)
            if (const auto *preset = Common::findMeterLoudnessPreset(source->loudnessPreset.toStdString()))
                reference = Common::MeterCustomLoudnessPreset{
                    QString::fromUtf8(preset->id), QString::fromUtf8(preset->displayName),
                    preset->targetIntegratedLufs, preset->alternateTargetHighLufs,
                    preset->maximumTruePeakDbtp};
        const int margin = owner.style()->pixelMetric(QStyle::PM_LayoutLeftMargin);
        const auto height = owner.fontMetrics().height();
        std::vector<unsigned> visible;
        const auto mask = source->metricMask.load();
        for (unsigned index = 0; index < values.size(); ++index)
            if (mask & (1u << index))
                visible.push_back(index);
        if (owner.property("wjn.inlineLoudness").toBool())
        {
            paintRackLoudness(painter, visible, values, names, units, reference);
            return;
        }
        if (visible.empty())
            return;
        const unsigned columns = unsigned(visible.size());
        for (unsigned cellIndex = 0; cellIndex < visible.size(); ++cellIndex)
        {
            const unsigned index = visible[cellIndex];
            QRectF cell(area.left() + cellIndex * area.width() / columns, area.top(), area.width() / columns,
                        area.height());
            cell.adjust(margin / 2, margin / 2, -margin / 2, -margin / 2);
            painter.setPen(chartText());
            painter.drawText(cell, Qt::AlignTop | Qt::AlignHCenter, QString::fromLatin1(names[index]));
            const auto value = values[index];
            const auto text = !value.valid                  ? QStringLiteral("—")
                              : !std::isfinite(value.value) ? QStringLiteral("−∞")
                                                            : QString::number(value.value, 'f', 1) + ' ' +
                                                                  QString::fromLatin1(units[index]);
            painter.drawText(cell, Qt::AlignBottom | Qt::AlignHCenter, text);
            QRectF bar = cell.adjusted(0, height + margin, -cell.width() / 2, -height - margin);
            Controls::MeterStyle style;
            style.vertical = true;
            style.minimumDb = index == 3 ? 0 : -72;
            style.maximumDb = index == 3 ? 40 : 12;
            style.zones = {{style.maximumDb, color(owner, "accent-primary", QPalette::Highlight),
                            color(owner, "surface-raised", QPalette::Base)}};
            style.border = chartBorder();
            Controls::drawMeter(painter, bar, value.valid ? value.value : style.minimumDb, std::nullopt,
                                style);
            const auto line = [&](double target, const QString &label, const QString &token,
                                  Qt::PenStyle penStyle, bool below = false)
            {
                const double position = (target - style.minimumDb) / (style.maximumDb - style.minimumDb);
                const double y = bar.bottom() - std::clamp(position, 0.0, 1.0) * bar.height();
                QPen pen(color(owner, token, QPalette::Highlight));
                pen.setStyle(penStyle);
                painter.setPen(pen);
                painter.drawLine(QPointF(bar.left(), y), QPointF(cell.right(), y));
                painter.drawText(
                    QRectF(bar.right(), below ? y : y - height, cell.right() - bar.right(), height),
                    Qt::AlignRight | Qt::AlignVCenter, label + ' ' + QString::number(target, 'f', 0));
            };
            if (reference && index < 3)
            {
                line(reference->targetIntegratedLufs,
                     UI::localizedText(domain.toUtf8().constData(), "analysisReference", "Ref"),
                     "analysis-reference-target", Qt::DashLine,
                     reference->alternateTargetHighLufs.has_value());
                if (reference->alternateTargetHighLufs)
                    line(*reference->alternateTargetHighLufs,
                         UI::localizedText(domain.toUtf8().constData(), "analysisReferenceHigh", "High"),
                         "analysis-reference-upper", Qt::DotLine);
            }
            if (reference && index == 4)
                line(reference->maximumTruePeakDbtp,
                     UI::localizedText(domain.toUtf8().constData(), "analysisReferencePeak", "Max"),
                     "analysis-reference-peak", Qt::DashDotLine);
        }
    }
    void polar(QPainter &painter, const QRectF &area)
    {
        const QPointF center = area.center();
        const double radius =
            std::max(1.0, std::min(area.width(), area.height()) / 2 - owner.fontMetrics().height());
        drawMixerPolarGrid(painter, center, radius, "sel-main");
        if (source->overlay.load())
        {
            polarContour(painter, area, center, radius);
            return;
        }
        const std::array<double, 8> angles{-30, 30, 0, 0, -110, 110, -150, 150};
        for (unsigned channel = 0; channel < source->channels; ++channel)
        {
            const bool lfe = source->channels >= 6 && channel == 3;
            const double angle = (source->channels == 1 ? 0 : angles[channel]) * std::numbers::pi / 180;
            const double length =
                Common::MixerPolarCurve::radiusForPower(plot->rms[channel] * plot->rms[channel]) * radius;
            const QPointF end(center.x() + std::sin(angle) * length, center.y() - std::cos(angle) * length);
            const QPointF label(center.x() + std::sin(angle) * radius, center.y() - std::cos(angle) * radius);
            painter.setPen(channelColor(owner, channel));
            painter.setBrush(Qt::NoBrush);
            if (lfe)
            {
                painter.drawEllipse(center, length / 5, length / 5);
                painter.drawText(QRectF(center, QSizeF(radius, owner.fontMetrics().height())),
                                 Qt::AlignCenter, "LFE");
            }
            else
            {
                painter.drawLine(center, end);
                painter.drawText(QRectF(label.x() - 25, label.y() - owner.fontMetrics().height(), 50,
                                        owner.fontMetrics().height()),
                                 Qt::AlignCenter, role(channel, source->channels));
            }
        }
    }
    void polarContour(QPainter &painter, const QRectF &area, QPointF center, double radius)
    {
        const auto contour = plot->polarCurve.contour();
        const auto stroke = color(owner, "analysis-polar-stroke", QPalette::Highlight);
        if (contour.valid)
        {
            Controls::CurveStyle style;
            style.stroke = stroke;
            style.fill = color(owner, "analysis-polar-fill", QPalette::Highlight);
            style.showFill = true;
            Controls::drawPolarCurve(painter, center, radius, contour.inputRadius, style);
        }
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(chartBorder(), 1, Qt::DotLine));
        const double zeroRadius = Common::MixerPolarCurve::radiusForPower(1) * radius;
        painter.drawEllipse(center, zeroRadius, zeroRadius);
        painter.setPen(chartLabel());
        painter.drawText(area, Qt::AlignTop | Qt::AlignLeft, "0 dBFS");
        const auto labelHeight = owner.fontMetrics().height();
        const double marker = labelHeight / 3.0;
        const std::array<double, 8> angles{-30, 30, 0, 0, -110, 110, -150, 150};
        for (unsigned channel = 0; channel < source->channels; ++channel)
        {
            const bool lfe = source->channels >= 6 && channel == 3;
            const double angle = (source->channels == 1 ? 0 : angles[channel]) * std::numbers::pi / 180;
            const QPointF point =
                lfe ? center : center + QPointF(std::sin(angle), -std::cos(angle)) * zeroRadius;
            const auto ink = lfe ? color(owner, "analysis-polar-lfe-stroke", QPalette::BrightText) : stroke;
            painter.setPen(QPen(ink, 2));
            painter.setBrush(Qt::NoBrush);
            if (lfe)
            {
                const double lfeRadius =
                    Common::MixerPolarCurve::radiusForPower(plot->rms[channel] * plot->rms[channel]) * radius;
                if (lfeRadius > 0)
                    painter.drawEllipse(center, lfeRadius, lfeRadius);
            }
            painter.setBrush(ink);
            painter.drawEllipse(point, marker, marker);
            painter.setPen(lfe ? ink : chartText());
            const QString name = role(channel, source->channels);
            const double width = owner.fontMetrics().horizontalAdvance(name) + marker * 2;
            painter.drawText(QRectF(point.x() - width / 2, point.y() + marker, width, labelHeight),
                             Qt::AlignHCenter | Qt::AlignTop, name);
        }
    }
};
AudioAnalysisWidget::AudioAnalysisWidget(std::shared_ptr<Common::AnalysisCapture> source, QWidget *parent,
                                         const QString &domain)
    : QWidget(parent), impl_(std::make_unique<Impl>(*this, std::move(source), domain))
{
}
AudioAnalysisWidget::~AudioAnalysisWidget() = default;
std::array<double, 8> AudioAnalysisWidget::rmsLevels() const
{
    return impl_->plot->rms;
}
double AudioAnalysisWidget::dominantFrequency(unsigned channel) const
{
    if (channel >= impl_->source->channels)
        return 0;
    const auto &powers = impl_->plot->powers[channel];
    const auto peak = std::max_element(powers.begin() + 1, powers.end());
    return std::distance(powers.begin(), peak) * double(impl_->plot->rate) / 1024;
}
Common::MeterSnapshot AudioAnalysisWidget::loudnessSnapshot() const
{
    return impl_->source->loudnessSnapshot();
}
double AudioAnalysisWidget::overloadDb() const
{
    return impl_->source->kind == Kind::spectrogram
               ? Common::analysisOverloadDb(impl_->plot->powers, impl_->source->channels,
                                            impl_->source->separate.load())
               : 0;
}
void AudioAnalysisWidget::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    impl_->paint(painter);
    const int margin = style()->pixelMetric(QStyle::PM_LayoutLeftMargin);
    Controls::drawDisplayFinish(painter, rect().adjusted(margin, margin, -margin, -margin));
}
void AudioAnalysisWidget::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    impl_->timer.start();
}
void AudioAnalysisWidget::hideEvent(QHideEvent *event)
{
    impl_->timer.stop();
    QWidget::hideEvent(event);
}
} // namespace WinJACKNexus::UI
