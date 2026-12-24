// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include <algorithm>
#include <atomic>
#include <cstdint>

namespace WinJACKNexus::Patchbay
{
struct ProcessingTime
{
    float averageMs{-1};
    float peakMs{-1};
};

// One audio-thread writer. Readers always get the mean and maximum of the
// same set of blocks, even when more than one window displays the result.
struct SubgraphTiming
{
    static_assert(std::atomic<ProcessingTime>::is_always_lock_free);
    std::atomic<ProcessingTime> published{ProcessingTime{}};
    SubgraphTiming *parent{};
    int64_t blockTicks{};
    int64_t totalTicks{};
    int64_t peakTicks{};
    uint64_t blocks{};

    void finishBlock(double msPerTick, bool endOfWindow) noexcept
    {
        if (parent)
            parent->blockTicks += blockTicks;
        ++blocks;
        totalTicks += blockTicks;
        peakTicks = std::max(peakTicks, blockTicks);
        blockTicks = 0;
        if (endOfWindow || published.load(std::memory_order_relaxed).averageMs < 0)
            published.store({float(totalTicks * msPerTick / blocks), float(peakTicks * msPerTick)},
                            std::memory_order_relaxed);
        if (endOfWindow)
        {
            totalTicks = peakTicks = 0;
            blocks = 0;
        }
    }
};
}
