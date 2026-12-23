// SPDX-License-Identifier: AGPL-3.0-only
#include "StereoLab.hpp"
#include <WinJACKNexus/UI/ApplicationSettings.hpp>
#include <WinJACKNexus/UI/ConsoleControls.hpp>
#include <WinJACKNexus/UI/I18nManager.hpp>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QSignalBlocker>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>

namespace StereoLab
{
namespace UI = WinJACKNexus::UI;
namespace C = UI::Controls;

static void localize(QWidget *owner, const std::function<void()> &apply)
{
    if (auto *language = UI::I18nManager::installed())
        language->bind(owner, apply);
    else
        apply();
}

static C::ToggleField *toggle(Model &model, Field field, QWidget *parent)
{
    auto *button = new C::ToggleField({}, parent);
    button->setObjectName(fields[field].id);
    QObject::connect(button, &QCheckBox::clicked, &model,
                     [&model, field](bool on) { model.edit(field, on ? 1 : 0); });
    const auto update = [&model, field, button] { button->setChecked(model.state().ticks[field] != 0); };
    QObject::connect(&model, &Model::changed, button, update);
    update();
    localize(button, [button, field] { button->setText(label(field)); });
    return button;
}

QWidget *makeSidebar(Model &model, QWidget *parent)
{
    auto *panel = new C::GroupPanel({}, parent);
    panel->setObjectName("stereoLab.sidebar");
    auto *layout = new QVBoxLayout(panel);
    auto *value = new C::TextLabel(panel);
    auto *gain = new C::RangeSlider(Qt::Horizontal, panel);
    gain->setObjectName("gain");
    gain->setRange(0, fields[Gain].steps);
    gain->setPageStep(10);
    layout->addWidget(value);
    layout->addWidget(gain);
    layout->addWidget(toggle(model, Bypass, panel));

    const auto update = [&model, panel, value, gain] {
        const QSignalBlocker block(gain);
        const auto current = model.state();
        panel->setTitle(text("signal", "Signal"));
        value->setText(label(Gain) + "   " + QString::number(current.gainDb(), 'f', 1) + " dB");
        gain->setAccessibleName(label(Gain));
        gain->setAccessibleDescription(value->text());
        gain->setValue(current.ticks[Gain]);
    };
    QObject::connect(gain, &QSlider::valueChanged, &model, [&model](int tick) { model.edit(Gain, tick); });
    QObject::connect(&model, &Model::changed, panel, update);
    localize(panel, update);
    return panel;
}

static void addKnob(Model &model, Field field, C::NumericControlSpec range, QGridLayout *grid, int column)
{
    auto *panel = grid->parentWidget();
    auto *caption = new C::TextLabel(panel);
    auto *knob = new C::ConsoleKnob("patchbay", range, false, panel);
    knob->setObjectName(fields[field].id);
    knob->setUnit(field == Gain ? " dB" : "%");
    knob->setProperty("wjn.normalizedStep", 1.0 / fields[field].steps);
    grid->addWidget(caption, 0, column, Qt::AlignCenter);
    grid->addWidget(knob, 1, column, Qt::AlignCenter);
    localize(knob, [caption, knob, field] {
        caption->setText(label(field));
        knob->setAccessibleName(label(field));
    });
    const auto update = [&model, knob, field] {
        const auto current = model.state();
        knob->setValue(field == Gain ? current.gainDb() : double(current.ticks[field]));
    };
    knob->onChanged([&model, field, update](double value) {
        model.edit(field, field == Gain ? qRound(value * 10) + 120 : qRound(value));
        update(); // Also snap edits that quantize back to the previous tick.
    });
    QObject::connect(&model, &Model::changed, knob, update);
    update();
}

class Editor final : public QWidget
{
  public:
    explicit Editor(Model &model) : QWidget(nullptr, Qt::Window)
    {
        setObjectName("stereoLab.editor");
        auto *root = new QVBoxLayout(this);
        auto *top = new QHBoxLayout;
        auto *signal = new C::GroupPanel({}, this);
        auto *grid = new QGridLayout(signal);
        addKnob(model, Gain, {-12, 12, 0, 1}, grid, 0);
        addKnob(model, Width, {0, 200, 100, 0}, grid, 1);
        addKnob(model, Mix, {0, 100, 100, 0}, grid, 2);
        top->addWidget(signal, 3);

        auto *routing = new C::GroupPanel({}, this);
        auto *route = new QVBoxLayout(routing);
        auto *mode = new C::ChoiceField(routing);
        mode->setObjectName("mode");
        route->addWidget(mode);
        route->addWidget(toggle(model, Invert, routing));
        top->addWidget(routing, 2);
        root->addLayout(top);
        QObject::connect(mode, &QComboBox::activated, &model,
                         [&model](int index) { model.edit(Mode, index); });
        QObject::connect(&model, &Model::changed, mode,
                         [&model, mode] { mode->setCurrentIndex(model.state().ticks[Mode]); });

        auto *levels = new C::GroupPanel({}, this);
        auto *meters = new QGridLayout(levels);
        for (auto field : {InputPeak, OutputPeak})
        {
            const int row = field - InputPeak;
            auto *title = new C::TextLabel(levels);
            auto *bar = new C::ProgressField(levels);
            auto *readout = new C::TextLabel(levels);
            bar->setObjectName(fields[field].id);
            bar->setRange(0, 10000);
            bar->setTextVisible(false);
            readout->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
            readout->setMinimumWidth(readout->fontMetrics().horizontalAdvance("−100.0 dBFS"));
            meters->addWidget(title, row, 0);
            meters->addWidget(bar, row, 1);
            meters->addWidget(readout, row, 2);
            localize(bar, [field, bar, title] {
                title->setText(label(field));
                bar->setAccessibleName(label(field));
            });
            const auto update = [&model, field, bar, readout] {
                const auto peak = model.peak(field);
                bar->setValue(qRound(std::clamp(peak, 0.0f, 1.0f) * bar->maximum()));
                readout->setText(peakText(peak) + " dBFS");
            };
            QObject::connect(&timer_, &QTimer::timeout, bar, update);
            update();
        }
        meters->setColumnStretch(1, 1);
        root->addWidget(levels);

        auto *bottom = new QHBoxLayout;
        bottom->addWidget(toggle(model, Bypass, this));
        bottom->addStretch();
        auto *reset = new C::ActionButton({}, this);
        reset->setObjectName("reset");
        QObject::connect(reset, &QPushButton::clicked, &model, [&model] { model.publish(State{}); });
        bottom->addWidget(reset);
        root->addLayout(bottom);
        localize(this, [this, &model, signal, routing, mode, levels, reset] {
            setWindowTitle(text("name", "Stereo Lab"));
            signal->setTitle(text("signal", "Signal"));
            routing->setTitle(label(Mode));
            mode->setAccessibleName(label(Mode));
            const QSignalBlocker block(mode);
            mode->clear();
            mode->addItems(routes());
            mode->setCurrentIndex(model.state().ticks[Mode]);
            levels->setTitle(text("levels", "Levels"));
            reset->setText(text("reset", "Reset"));
        });
        UI::bindRefreshTimer(timer_, this);
        resize(sizeHint().expandedTo(QSize(550, 300)));
    }

  protected:
    void showEvent(QShowEvent *event) override
    {
        QWidget::showEvent(event);
        timer_.start();
    }
    void hideEvent(QHideEvent *event) override
    {
        timer_.stop();
        QWidget::hideEvent(event);
    }

  private:
    QTimer timer_;
};

QWidget *makeEditor(Model &model)
{
    return new Editor(model);
}
}
