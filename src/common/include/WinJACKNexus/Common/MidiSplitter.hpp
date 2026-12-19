// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include <WinJACKNexus/Common/SignalSplitter.hpp>
#include <WinJACKNexus/Common/ControlDeckProcessor.hpp>

namespace WinJACKNexus::Common
{
// Sources expose a sorted block of borrowed events. Destinations copy the
// entire payload before the next read, including variable-length SysEx.
class MidiSplitter
{
  public:
    struct Event
    {
        uint32_t frame{};
        const uint8_t *data{};
        std::size_t size{};
    };

    explicit MidiSplitter(const SplitterConfig &config)
        : groups_(int(config.groups.size())), sum_(config.sum), held_(config.midi ? groups_ : 0)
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
        previous_ = enabled_.load(std::memory_order_acquire);
        pending_ = 0;
        for (auto &channel : held_)
            channel.reset();
        for (auto &lamp : activity_)
            lamp.store(-1, std::memory_order_relaxed);
    }
    float takePeak(int index) noexcept
    {
        if (index < 0 || index > groups_)
            return -1;
        return float(activity_[index].exchange(-1, std::memory_order_relaxed));
    }

    template <class Read, class Write> void process(uint32_t frames, Read read, Write write) noexcept
    {
        if (!frames || held_.empty())
            return;
        auto mask = enabled_.load(std::memory_order_acquire);
        pending_ |= previous_ & ~mask;
        previous_ = mask;
        const int inputs = sum_ ? groups_ : 1;
        std::array<uint32_t, SplitterConfig::maxGroups> cursor{};
        std::array<Event, SplitterConfig::maxGroups> head{};
        std::array<bool, SplitterConfig::maxGroups + 1> active{};
        // Release each departing branch before forwarding any new events at frame zero.
        for (int group = 0; pending_ && group < groups_; ++group)
        {
            const auto bit = uint32_t(1) << group;
            if (!(pending_ & bit))
                continue;
            const int destination = sum_ ? 0 : group;
            if (held_[group].release([&](ControlDeck::Event event) {
                    if (!write(destination, Event{0, event.bytes.data(), event.bytes.size()}))
                        return false;
                    active[inputs + destination] = true;
                    return true;
                }))
                pending_ &= ~bit;
            else
                mask &= ~bit;
        }
        auto forward = [&](int group, const Event &event) {
            const int destination = sum_ ? 0 : group;
            if (!write(destination, event))
                return;
            held_[group].track({event.data, event.size});
            active[inputs + destination] = true;
        };
        auto next = [&](int i) {
            Event event;
            while (read(i, cursor[i]++, event))
            {
                if (event.data && event.size && event.frame < frames)
                {
                    active[i] = true;
                    head[i] = event;
                    return;
                }
            }
            head[i] = {};
        };
        for (int i = 0; i < inputs; ++i)
        {
            next(i);
            if (sum_ && !(mask & (uint32_t(1) << i)))
                head[i] = {};
        }
        if (sum_)
        {
            for (;;)
            {
                int first = -1;
                // Strict comparison drains an earlier input first on ties.
                for (int i = 0; i < inputs; ++i)
                    if (head[i].data && (first < 0 || head[i].frame < head[first].frame))
                        first = i;
                if (first < 0)
                    break;
                forward(first, head[first]);
                next(first);
            }
        }
        else
        {
            while (head[0].data)
            {
                for (int b = 0; b < groups_; ++b)
                    if (mask & (uint32_t(1) << b))
                        forward(b, head[0]);
                next(0);
            }
        }
        for (int i = 0; i <= groups_; ++i)
        {
            if (active[i])
                activity_[i].store(1, std::memory_order_relaxed);
            else
            {
                int empty = -1;
                activity_[i].compare_exchange_strong(empty, 0, std::memory_order_relaxed);
            }
        }
    }

  private:
    int groups_;
    bool sum_;
    std::vector<ControlDeck::Midi> held_;
    uint32_t previous_{};
    uint32_t pending_{};
    std::atomic<uint32_t> enabled_{};
    std::array<std::atomic<int>, SplitterConfig::maxGroups + 1> activity_{};
};
}
