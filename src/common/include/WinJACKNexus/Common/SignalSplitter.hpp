// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace WinJACKNexus::Common
{
struct SplitterConfig
{
    static constexpr int maxGroups = 32;
    static constexpr int maxChannels = 8;
    static constexpr int maxPorts = (maxGroups + 1) * maxChannels;
    static constexpr uint32_t maxId = 0x03ffffff;
    struct Group
    {
        uint32_t id{};
        bool enabled = true;
        bool operator==(const Group &) const = default;
    };
    struct Port
    {
        uint32_t id{};
        std::string name;
        bool output{};
        int branch = -1;
        int channel{};
    };
    bool sum{};
    bool midi{};
    int channels = 2;
    std::vector<Group> groups{{1, true}, {2, true}};
    uint32_t next = 3;
    bool operator==(const SplitterConfig &) const = default;
    bool valid() const noexcept
    {
        if ((midi && channels != 1) || (channels != 1 && channels != 2 && channels != 6 && channels != 8) ||
            groups.empty() || groups.size() > maxGroups || next == 0 || next > maxId + 1)
            return false;
        for (size_t i = 0; i < groups.size(); ++i)
        {
            const auto id = groups[i].id;
            if (!id || id >= next)
                return false;
            for (size_t j = 0; j < i; ++j)
                if (groups[j].id == id)
                    return false;
        }
        return true;
    }
    bool resize(int count)
    {
        if (count < 1 || count > maxGroups || next + std::max(0, count - int(groups.size())) > maxId + 1)
            return false;
        while (int(groups.size()) < count)
            groups.push_back({next++, true});
        groups.resize(count);
        return true;
    }
    bool samePorts(const SplitterConfig &other) const noexcept
    {
        if (midi != other.midi || sum != other.sum || channels != other.channels ||
            groups.size() != other.groups.size())
            return false;
        for (size_t i = 0; i < groups.size(); ++i)
            if (groups[i].id != other.groups[i].id)
                return false;
        return true;
    }
    int inputs() const noexcept
    {
        return channels * (sum ? int(groups.size()) : 1);
    }
    int outputs() const noexcept
    {
        return channels * (sum ? 1 : int(groups.size()));
    }
    uint32_t enabledMask() const noexcept
    {
        uint32_t mask = 0;
        for (size_t i = 0; i < groups.size(); ++i)
            if (groups[i].enabled)
                mask |= uint32_t(1) << i;
        return mask;
    }
    static std::string branchName(uint32_t id)
    {
        return (id < 10 ? "B0" : "B") + std::to_string(id);
    }
    const char *channelName(int index) const noexcept
    {
        static constexpr const char *names[]{"L", "R", "C", "LFE", "Ls", "Rs", "Lrb", "Rrb"};
        return midi ? "MIDI" : channels == 1 ? "M" : names[index];
    }
    std::vector<Port> ports() const
    {
        std::vector<Port> result;
        if (!valid())
            return result;
        result.reserve(inputs() + outputs());
        for (bool output : {false, true})
        {
            const bool multi = output != sum;
            for (int b = 0; b < (multi ? int(groups.size()) : 1); ++b)
            {
                const auto group = multi ? groups[b].id : 0u;
                const auto prefix =
                    (multi ? branchName(group) + " " : std::string{}) + (output ? "Out " : "In ");
                for (int ch = 0; ch < channels; ++ch)
                {
                    // Mono has its own semantic channel code. Neither changing
                    // layout nor removing an earlier group can rebind it to L.
                    const auto code = midi ? 10u : channels == 1 ? 9u : uint32_t(ch + 1);
                    const auto id = (group << 5) | (output ? 16u : 0u) | code;
                    result.push_back({id, prefix + channelName(ch), output, multi ? b : -1, ch});
                }
            }
        }
        return result;
    }
};

// The control thread changes dimensions only while the graph is quiescent.
// Group switches publish one mask. Each sample advances a shared group gain.
class SignalSplitter
{
  public:
    static constexpr double rampSeconds = 0.005;
    explicit SignalSplitter(const SplitterConfig &config, double rate = 48000)
        : groups_(int(config.groups.size())), channels_(config.channels), sum_(config.sum),
          step_(float(1.0 / std::max(1.0, std::round(rate * rampSeconds))))
    {
        setEnabled(config.enabledMask());
        reset();
    }
    void setEnabled(uint32_t mask) noexcept
    {
        enabled_.store(mask, std::memory_order_release);
    }
    void reset() noexcept
    {
        const auto mask = enabled_.load(std::memory_order_acquire);
        for (int b = 0; b < groups_; ++b)
            gains_[b] = mask & (uint32_t(1) << b) ? 1.0f : 0.0f;
        for (auto &peak : peaks_)
            peak.store(-1.0f, std::memory_order_relaxed);
    }
    float takePeak(int index) noexcept
    {
        if (index < 0 || index >= int(peaks_.size()))
            return -1.0F;
        return peaks_[index].exchange(-1.0F, std::memory_order_relaxed);
    }
    void process(const float *const *inputs, float *const *outputs, uint32_t frames) noexcept
    {
        const auto mask = enabled_.load(std::memory_order_acquire);
        const int inCount = sum_ ? groups_ * channels_ : channels_;
        const int outCount = sum_ ? channels_ : groups_ * channels_;
        for (int i = 0; i < inCount; ++i)
            publish(i, inputs[i], frames);
        for (int i = 0; i < outCount; ++i)
            if (outputs[i])
                std::fill_n(outputs[i], frames, 0.0f);
        for (int b = 0; b < groups_; ++b)
        {
            const bool active = (mask & (uint32_t(1) << b)) != 0;
            auto &gain = gains_[b];
            if (!active && gain == 0.0F)
                continue;
            for (uint32_t frame = 0; frame < frames; ++frame)
            {
                gain = active ? std::min(1.0f, gain + step_) : std::max(0.0f, gain - step_);
                if (std::abs(gain - (active ? 1.0F : 0.0F)) < step_ * 0.001F)
                    gain = active ? 1.0F : 0.0F;
                for (int channel = 0; channel < channels_; ++channel)
                {
                    const int branch = b * channels_ + channel;
                    const auto *source = inputs[sum_ ? branch : channel];
                    auto *target = outputs[sum_ ? channel : branch];
                    if (source && target)
                        target[frame] += source[frame] * gain;
                }
            }
        }
        for (int i = 0; i < outCount; ++i)
            publish(inCount + i, outputs[i], frames);
    }

  private:
    void publish(int index, const float *samples, uint32_t frames) noexcept
    {
        if (!samples)
            return;
        float value = 0.0F;
        for (uint32_t i = 0; i < frames; ++i)
            value = std::max(value, std::abs(samples[i]));
        auto &peak = peaks_[index];
        auto held = peak.load(std::memory_order_relaxed);
        while (held < value && !peak.compare_exchange_weak(held, value, std::memory_order_relaxed))
        {
        }
    }
    static_assert(std::atomic<float>::is_always_lock_free);
    int groups_, channels_;
    bool sum_;
    float step_;
    std::atomic<uint32_t> enabled_{};
    std::array<float, SplitterConfig::maxGroups> gains_{};
    std::array<std::atomic<float>, SplitterConfig::maxPorts> peaks_{};
};
}
