// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include <WinJACKNexus/UI/ApplicationSettings.hpp>
#include <algorithm>
#include <cmath>
#include <deque>

namespace WinJACKNexus::Patchbay::Rack
{
// GUI-thread history shared by every visible view of a device. Each sample
// covers real elapsed time so the window is independent of display FPS.
class SignalWindow
{
  public:
    double advance(int elapsed, int windowMs, double value, bool midi)
    {
        const double power = value * value;
        if (!intervals_.empty() && intervals_.back().power == power)
            intervals_.back().ms += elapsed;
        else
            intervals_.push_back({elapsed, power});
        duration_ += elapsed;
        energy_ += elapsed * power;
        while (duration_ > windowMs)
        {
            auto &first = intervals_.front();
            const int discard = std::min(first.ms, duration_ - windowMs);
            first.ms -= discard;
            duration_ -= discard;
            energy_ -= discard * first.power;
            if (!first.ms)
                intervals_.pop_front();
        }
        if (intervals_.size() == 1 && intervals_.front().power == 0)
            energy_ = 0;
        const auto rms = std::sqrt(std::max(0.0, energy_) / duration_);
        return midi ? rms : std::clamp((20.0 * std::log10(std::max(rms, 0.001)) + 60.0) / 60.0, 0.0, 1.0);
    }

  private:
    struct Interval
    {
        int ms;
        double power;
    };

    std::deque<Interval> intervals_;
    double energy_{};
    int duration_{};
};

class FanMotion
{
  public:
    using Mode = UI::ApplicationSettings::RackFanMode;

    qint64 lastUpdate() const
    {
        return lastUpdate_;
    }
    double angle() const
    {
        return angle_;
    }
    double speed() const
    {
        return speed_;
    }

    double advance(qint64 now, Mode mode, int fixedPercent, int windowMs, double strength, bool midi)
    {
        auto elapsed = now - lastUpdate_;
        if (lastUpdate_ < 0 || elapsed > 250 || mode != mode_ || midi != midi_)
        {
            signal_ = {};
            speed_ = 0;
            elapsed = 0;
        }
        lastUpdate_ = now;
        mode_ = mode;
        midi_ = midi;
        if (mode == Mode::stationary)
            return angle_;
        if (mode == Mode::constant)
            speed_ = fixedPercent / 100.0;
        else if (elapsed > 0)
        {
            const auto target = signal_.advance(int(elapsed), windowMs, strength, midi);
            const auto inertiaMs = target > speed_ ? 115.0 : 230.0;
            speed_ += (target - speed_) * -std::expm1(-elapsed / inertiaMs);
            if (speed_ < 0.001 && target == 0)
                speed_ = 0;
        }
        // At full speed the rotor makes two turns per second.
        angle_ = std::fmod(angle_ + speed_ * 720.0 * elapsed / 1000.0, 360.0);
        return angle_;
    }

  private:
    SignalWindow signal_;
    qint64 lastUpdate_{-1};
    Mode mode_{Mode::stationary};
    bool midi_{};
    double angle_{};
    double speed_{};
};
} // namespace WinJACKNexus::Patchbay::Rack
