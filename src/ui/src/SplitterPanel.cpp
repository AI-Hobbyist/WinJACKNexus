// SPDX-License-Identifier: AGPL-3.0-only
#include <WinJACKNexus/UI/SplitterPanel.hpp>
#include <WinJACKNexus/UI/I18nManager.hpp>
#include <WinJACKNexus/UI/LocalizedText.hpp>
#include <WinJACKNexus/UI/ThemeCore.hpp>
#include <WinJACKNexus/UI/ThemeManager.hpp>
#include <QDialog>
#include <QFormLayout>
#include <QPainter>
#include <QSignalBlocker>
#include <QVBoxLayout>

namespace WinJACKNexus::UI::Controls
{
namespace
{
QString splitText(const char *key, const char *english, const QVariantMap &arguments = {})
{
    return localizedText("patchbay", key, english, arguments);
}
void modes(ChoiceField *field)
{
    field->clear();
    for (int channels : {1, 2, 6, 8})
        field->addItem(SplitterPanel::mode(channels), channels);
}
}

QString SplitterPanel::name(bool sum, bool midi)
{
    if (midi)
        return sum ? splitText("node.midiSum", "MIDI merger")
                   : splitText("node.midiSplitter", "MIDI distributor");
    return sum ? splitText("node.sum", "Signal summing splitter")
               : splitText("node.splitter", "Signal distribution splitter");
}

QString SplitterPanel::mode(int channels)
{
    if (channels == 1)
        return splitText("rack.mono", "Mono");
    if (channels == 2)
        return splitText("rack.stereo", "Stereo");
    return channels == 6 ? QStringLiteral("5.1") : QStringLiteral("7.1");
}

bool SplitterPanel::confirm(QWidget *owner, const Config &before, const Config &after, const Edges &edges)
{
    if (before.samePorts(after))
        return true;
    const auto keep = after.ports();
    QStringList affected;
    for (const auto &port : before.ports())
    {
        if (std::any_of(keep.begin(), keep.end(), [&](const auto &other) { return other.id == port.id; }))
            continue;
        affected.append(QString::fromStdString(port.name));
        if (edges)
            for (const auto &peer : edges(port.id))
                affected.append("    " + peer);
    }
    if (affected.isEmpty())
        return true;
    QDialog dialog(owner);
    dialog.setWindowTitle(splitText("rack.confirm", "Confirm port changes"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *prompt =
        new TextLabel(splitText("rack.affected", "These ports and their cables will be removed."), &dialog);
    layout->addWidget(prompt);
    auto *list = new ListField(&dialog);
    list->addItems(affected);
    layout->addWidget(list);
    auto *buttons = new DialogButtonBar(QDialogButtonBox::Cancel, &dialog);
    buttons->addButton(splitText("rack.apply", "Apply changes"), QDialogButtonBox::AcceptRole);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    dialog.resize(520, 300);
    return dialog.exec() == QDialog::Accepted;
}

std::optional<SplitterPanel::Config> SplitterPanel::configure(QWidget *owner, const Config &current,
                                                              const Edges &edges)
{
    QDialog dialog(owner);
    dialog.setWindowTitle(name(current.sum, current.midi));
    auto *form = new QFormLayout(&dialog);
    auto *channelMode = new ChoiceField(&dialog);
    modes(channelMode);
    channelMode->setCurrentIndex(channelMode->findData(current.channels));
    auto *count = new IntegerField(&dialog);
    count->setRange(1, Config::maxGroups);
    count->setValue(int(current.groups.size()));
    auto *remove = new ChoiceField(&dialog);
    for (auto group : current.groups)
        remove->addItem(QString::fromStdString(Config::branchName(group.id)));
    remove->setCurrentIndex(int(current.groups.size()) - 1);
    remove->setEnabled(false);
    connect(count, &QSpinBox::valueChanged, &dialog,
            [&](int number) { remove->setEnabled(number < int(current.groups.size())); });
    if (!current.midi)
        form->addRow(new TextLabel(splitText("rack.mode", "Channel layout"), &dialog), channelMode);
    else
        channelMode->hide();
    form->addRow(new TextLabel(splitText("rack.branches", "Branch groups"), &dialog), count);
    form->addRow(new TextLabel(splitText("rack.firstRemoved", "First group to remove"), &dialog), remove);
    auto *buttons = new DialogButtonBar(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    form->addRow(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted)
        return {};
    auto candidate = current;
    candidate.channels = current.midi ? 1 : channelMode->currentData().toInt();
    if (remove->isEnabled())
        candidate.groups.erase(candidate.groups.begin() + remove->currentIndex());
    if (!candidate.resize(count->value()) || !confirm(owner, current, candidate, edges))
        return {};
    return candidate;
}

IconActionButton *SplitterPanel::groupSwitch(QWidget *parent, const RackStyle &style,
                                             const Config::Group &group, std::function<bool(bool)> change)
{
    auto *toggle = style.powerButton(parent);
    toggle->setObjectName("rack.branch." + QString::number(group.id));
    toggle->setText(QString::fromStdString(Config::branchName(group.id)));
    toggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    toggle->setAccessibleName(toggle->text());
    const auto reflect = [toggle](bool enabled) {
        const auto state = enabled ? splitText("rack.on", "On") : splitText("rack.off", "Off");
        toggle->setToolTip(toggle->text() + " · " + state);
        toggle->setAccessibleDescription(state);
    };
    toggle->setChecked(group.enabled);
    reflect(group.enabled);
    connect(toggle, &QToolButton::toggled, toggle, reflect);
    connect(toggle, &QToolButton::clicked, toggle, [change = std::move(change), toggle](bool enabled) {
        if (!change(enabled))
            toggle->setChecked(!enabled);
    });
    return toggle;
}

void SplitterPanel::drawChannel(QPainter &p, const RackStyle &style, const QRect &rect, const QString &name,
                                const MeterBallistics *level, bool readout)
{
    const int height = std::max(6, rect.height() - 18 - (readout ? 18 : 0));
    const auto center = rect.center().x();
    const QRectF meter(center - 6, rect.y() + 17, 12, height);
    const auto font = style.font(RackStyle::Face::readout);
    drawElidedText(p, QRect(rect.x(), rect.y(), rect.width(), 16), name, font, style.meter.labelColor);
    if (level)
    {
        drawMeter(p, meter, level->levelDb(), level->peakDb(), style.meter);
        if (level->peakDb() > 0)
            p.fillRect(center - 7, rect.y() + 16, 14, 3, style.danger);
    }
    else
    {
        drawSurface(p, meter, style.blank, style.border, 0);
        drawText(p, meter.adjusted(-3, 0, 3, 0), QStringLiteral("—"), font, style.muted);
    }
    if (readout)
    {
        const double db = level ? level->levelDb() : -72;
        const auto value = !level ? QStringLiteral("—")
                           : db <= -72
                               ? QStringLiteral("−∞")
                               : (db > 0 ? QStringLiteral("+") : QString{}) + QString::number(db, 'f', 1);
        drawElidedText(p, QRect(rect.x(), rect.bottom() - 16, rect.width(), 17), value, font,
                       db > 0 ? style.danger : style.text);
    }
}

SplitterPanel::SplitterPanel(Read read, Change change, Meter meter, Edges edges, QWidget *parent)
    : AnimatedWidget(parent), read_(std::move(read)), change_(std::move(change)), meter_(std::move(meter)),
      edges_(std::move(edges)), style_(*this)
{
    setObjectName("rack.splitterPanel");
    setMinimumSize(520, 300);
    resize(684, 330);
    mode_ = new ChoiceField(this);
    count_ = new ChoiceField(this);
    configure_ = new IconActionButton(this);
    configure_->setToolButtonStyle(Qt::ToolButtonIconOnly);
    scroll_ = new ScrollBarField(Qt::Horizontal, this);
    for (int n = 1; n <= Config::maxGroups; ++n)
        count_->addItem(QString::number(n), n);
    connect(configure_, &QToolButton::clicked, this, [this] {
        if (auto after = configure(this, config_, edges_); after && change_(*after))
            sync();
    });
    connect(mode_, &QComboBox::activated, this, [this] { updateStructure(); });
    connect(count_, &QComboBox::activated, this, [this] { updateStructure(); });
    connect(scroll_, &QScrollBar::valueChanged, this, [this] {
        layoutControls();
        update();
    });
    if (auto *theme = ThemeManager::installedThemeCore())
        connect(theme, &ThemeCore::themeChanged, this, [this] {
            style_ = RackStyle(*this);
            rebuild();
        });
    if (auto *i18n = I18nManager::installed())
        i18n->bind(this, [this] {
            if (initialized_)
                rebuild();
        });
    clock_.start();
    sync();
    startAnimation();
}

void SplitterPanel::updateStructure()
{
    auto candidate = config_;
    candidate.channels = config_.midi ? 1 : mode_->currentData().toInt();
    if (candidate.resize(count_->currentData().toInt()) && confirm(this, config_, candidate, edges_))
        change_(candidate);
    sync();
    mode_->setCurrentIndex(mode_->findData(config_.channels));
    count_->setCurrentIndex(int(config_.groups.size()) - 1);
}

void SplitterPanel::sync()
{
    const auto next = read_();
    if (!next || !next->valid())
    {
        setEnabled(false);
        return;
    }
    setEnabled(true);
    const bool changed = !initialized_ || !next->samePorts(config_);
    initialized_ = true;
    config_ = *next;
    if (changed)
        rebuild();
    else
        for (size_t i = 0; i < switches_.size(); ++i)
            switches_[i]->setChecked(config_.groups[i].enabled);
}

void SplitterPanel::rebuild()
{
    setWindowTitle(name(config_.sum, config_.midi));
    mode_->setVisible(!config_.midi);
    modes(mode_);
    mode_->setCurrentIndex(mode_->findData(config_.channels));
    count_->setCurrentIndex(int(config_.groups.size()) - 1);
    mode_->setAccessibleName(splitText("rack.mode", "Channel layout"));
    count_->setAccessibleName(splitText("rack.branches", "Branch groups"));
    configure_->setIcon(style_.icon(RackStyle::Icon::configure));
    configure_->setToolTip(splitText("rack.configure", "Configure"));
    configure_->setAccessibleName(configure_->toolTip());
    style_.apply(configure_);
    scroll_->setAccessibleName(count_->accessibleName());
    for (auto *button : switches_)
    {
        button->hide();
        button->deleteLater();
    }
    switches_.clear();
    for (size_t i = 0; i < config_.groups.size(); ++i)
    {
        switches_.push_back(groupSwitch(this, style_, config_.groups[i], [this, i](bool enabled) {
            auto next = config_;
            next.groups[i].enabled = enabled;
            return change_(next);
        }));
    }
    meters_.assign(config_.inputs() + config_.outputs(), {});
    received_.assign(meters_.size(), false);
    flashes_.assign(meters_.size(), 0);
    layoutControls();
}

void SplitterPanel::resizeEvent(QResizeEvent *event)
{
    AnimatedWidget::resizeEvent(event);
    if (initialized_)
        layoutControls();
}

void SplitterPanel::layoutControls()
{
    if (!initialized_)
        return;
    mode_->setGeometry(130, 18, 114, 30);
    count_->setGeometry(374, 18, 72, 30);
    configure_->setGeometry(width() - 48, 18, 32, 30);
    const int columns = int(switches_.size()) + 1;
    groupWidth_ = std::max({110, config_.channels * 40 + 16, (width() - 32) / columns});
    const QSignalBlocker block(scroll_);
    scroll_->setGeometry(16, height() - 54, width() - 32, RackStyle::bar);
    scroll_->setRange(0, std::max(0, columns * groupWidth_ - (width() - 32)));
    scroll_->setSingleStep(groupWidth_);
    scroll_->setPageStep(width() - 32);
    scroll_->setVisible(scroll_->maximum() > 0);
    for (int i = 0; i < int(switches_.size()); ++i)
    {
        const int position = i + (config_.sum ? 0 : 1);
        const int center = 16 + groupWidth_ * position + groupWidth_ / 2 - scroll_->value();
        switches_[i]->setGeometry(center - 39, height() - 116, 78, RackStyle::actionSize);
        switches_[i]->setVisible(center >= 55 && center <= width() - 55);
    }
}

void SplitterPanel::advanceFrame()
{
    sync();
    if (!initialized_ || !isEnabled())
        return;
    const auto dt = std::min(0.5, clock_.restart() * 0.001);
    for (int i = 0; i < int(meters_.size()); ++i)
    {
        const float peak = meter_(i);
        received_[i] = received_[i] || peak >= 0;
        if (config_.midi)
            flashes_[i] = peak > 0 ? 0.14 : std::max(0.0, flashes_[i] - dt);
        else
            meters_[i].advance(peak > 0 ? 20 * std::log10(peak) : -72, dt, 1);
    }
}

void SplitterPanel::paintContent(QPainter &p)
{
    p.fillRect(rect(), style_.front);
    if (!initialized_)
        return;
    const auto font = style_.font(RackStyle::Face::label);
    drawElidedText(p, {12, 18, 112, 30}, config_.midi ? QStringLiteral("MIDI") : mode_->accessibleName(),
                   font, style_.muted);
    drawElidedText(p, {250, 18, 118, 30}, count_->accessibleName(), font, style_.muted);
    if (width() > 574)
        drawElidedText(p, QRect(460, 18, width() - 520, 30),
                       QStringLiteral("%1 IN    /    %2 OUT").arg(config_.inputs()).arg(config_.outputs()),
                       font, config_.sum ? style_.amber : style_.accent);
    p.fillRect(16, 59, width() - 32, 1, style_.border);
    p.save();
    p.setClipRect(16, 60, width() - 32, height() - 118);
    for (int i = 0; i <= int(switches_.size()); ++i)
    {
        const int left = 16 + i * groupWidth_ - scroll_->value();
        const bool aggregate = config_.sum ? i == int(switches_.size()) : i == 0;
        if (i)
            p.fillRect(left, 74, 1, height() - 149, style_.border);
        if (aggregate)
            drawElidedText(p, QRect(left + 5, height() - 116, groupWidth_ - 10, RackStyle::actionSize),
                           config_.sum ? splitText("rack.busOut", "Aggregate output")
                                       : splitText("rack.busIn", "Aggregate input"),
                           font, style_.text);
        for (int c = 0; c < config_.channels; ++c)
        {
            const int channel = i * config_.channels + c;
            const int pitch = (groupWidth_ - 12) / config_.channels;
            const int inset = (groupWidth_ - pitch * config_.channels) / 2;
            const QRect channels(left + inset + pitch * c, 67, pitch, height() - 190);
            if (config_.midi)
                drawMarker(p, QPointF(left + groupWidth_ / 2, channels.center().y()), 10,
                           flashes_[channel] > 0 ? style_.cableMidi : style_.blank,
                           received_[channel] ? style_.cableMidi : style_.muted);
            else
                drawChannel(p, style_, channels, QString::fromLatin1(config_.channelName(c)),
                            received_[channel] ? &meters_[channel] : nullptr, true);
        }
        if (!aggregate && !config_.groups[config_.sum ? i : i - 1].enabled)
            drawElidedText(p, QRect(left + 5, height() - 82, groupWidth_ - 10, 21),
                           splitText("rack.muted", "Muted"), font, style_.amber);
    }
    p.restore();
    p.fillRect(16, height() - 38, width() - 32, 1, style_.border);
    drawElidedText(
        p, QRect(16, height() - 35, width() - 32, 30),
        config_.midi ? splitText("rack.midiHint", "Indicators show incoming and transmitted MIDI events.")
        : config_.sum
            ? splitText("rack.sumHint",
                        "Inputs are metered before switching. Active groups sum at unity gain.")
            : splitText("rack.splitHint",
                        "Each active group copies all channels. Muting keeps the cables connected."),
        font, style_.muted, Qt::AlignLeft | Qt::AlignVCenter);
}
}
