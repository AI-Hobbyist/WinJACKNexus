// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include <WinJACKNexus/Node/NodeApi.h>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QStringList>
#include <QUuid>
#include <QWidget>
#include <array>
#include <atomic>

namespace StereoLab
{
#ifdef WJN_STEREO_LAB_PANEL_ONLY
inline constexpr bool hasEditor = false;
#else
inline constexpr bool hasEditor = true;
#endif

enum Field
{
    Gain,
    Width,
    Mix,
    Mode,
    Invert,
    Bypass,
    InputPeak,
    OutputPeak,
    FieldCount
};

struct Spec
{
    const char *id;
    const char *english;
    int steps;
};
inline constexpr std::array<Spec, FieldCount> fields{{{"gain", "Gain", 240},
                                                      {"width", "Width", 200},
                                                      {"mix", "Mix", 100},
                                                      {"mode", "Routing", 2},
                                                      {"invert", "Invert R", 1},
                                                      {"bypass", "Bypass", 1},
                                                      {"inputPeak", "Input peak", 0},
                                                      {"outputPeak", "Output peak", 0}}};

// Six quantized controls fit in one lock-free snapshot. Meters travel back separately.
struct alignas(8) State
{
    std::array<uint8_t, InputPeak> ticks{120, 100, 100, 0, 0, 0};
    double gainDb() const
    {
        return (int(ticks[Gain]) - 120) / 10.0;
    }
    bool operator==(const State &) const = default;
};
static_assert(std::atomic<State>::is_always_lock_free && std::atomic<float>::is_always_lock_free);

QString text(const char *key, const char *english);
QString label(Field field);
QStringList routes();
QString peakText(float peak);

class Model final : public QObject
{
    Q_OBJECT
  public:
    State state() const
    {
        return state_.load(std::memory_order_relaxed);
    }
    void publish(State next);
    void edit(Field field, int tick);
    float peak(Field field) const
    {
        return peaks_[field - InputPeak].load(std::memory_order_relaxed);
    }
    void resetMeters();
    void process(WjnNodeProcessV1 &block);
    QByteArray save() const;
    bool restore(const char *json);
    QJsonObject request(const QJsonObject &data);

  signals:
    void changed();

  private:
    QJsonObject describe(Field field, bool metadata) const;
    std::atomic<State> state_{State{}};
    std::array<std::atomic<float>, 2> peaks_{};
    const QString generation_ = QUuid::createUuid().toString(QUuid::WithoutBraces);
};

QWidget *makeEditor(Model &model);
QWidget *makeSidebar(Model &model, QWidget *parent);
}
