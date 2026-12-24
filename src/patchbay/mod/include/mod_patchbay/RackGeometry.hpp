// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include <WinJACKNexus/UI/RackStyle.hpp>
#include <algorithm>
#include <vector>

namespace WinJACKNexus::Patchbay::Rack
{
// One device, one processing instance. Continuation strips contain only ports.
struct PortRange
{
    int first{};
    int count{};
};

struct PortRow
{
    PortRange input, output;
    int division{};
    static constexpr int limit = UI::Controls::RackStyle::portsPerStrip;

    // Reserve the captions and prefer a complete short bank. A continuation
    // can then devote its full width to the remaining direction.
    static std::vector<PortRow> paired(int width, int inputs, int outputs, int fixed, int pitch,
                                       int controlWidth = 0)
    {
        std::vector<PortRow> rows;
        int in = 0, out = 0;
        do
        {
            const int controls = rows.empty() ? controlWidth : 0;
            const int left = inputs - in, right = outputs - out;
            int a = 0, b = 0, split = width / 2;
            if (left && right)
            {
                const int usable = width - 2 * fixed - controls;
                const int capacity = std::clamp(usable / pitch, 2, limit);
                const int count = std::min(capacity, left + right);
                a = std::clamp(count / 2, std::max(1, count - right), std::min(left, count - 1));
                b = count - a;
                if (left == right || controls)
                {
                    // Paired banks and a centre control stay symmetrical.
                    a = std::min(left, capacity / 2);
                    b = std::min(right, capacity / 2);
                }
                else
                    split = fixed + (usable * a + count / 2) / count;
            }
            else
            {
                const int capacity = std::clamp((width - fixed) / pitch, 1, limit);
                a = std::min(capacity, left);
                b = std::min(capacity, right);
                split = left ? width : 0;
            }
            rows.push_back({{in, a}, {out, b}, split});
            in += a;
            out += b;
        } while (in < inputs || out < outputs);
        return rows;
    }

    // Keep inputs and outputs on separate strips, filling audio then MIDI for
    // inputs followed by audio then MIDI for outputs.
    static std::vector<PortRow> separate(int width, int inputs, int outputs, int fixed, int pitch,
                                         int midiInputs = 0, int midiOutputs = 0)
    {
        std::vector<PortRow> rows;
        const int capacity = std::clamp((width - fixed) / pitch, 1, limit);
        const auto append = [&](int offset, int count, bool output) {
            for (int first = 0; first < count; first += capacity)
            {
                const PortRange range{offset + first, std::min(capacity, count - first)};
                if (output)
                    rows.push_back({{}, range, 0});
                else
                    rows.push_back({range, {}, width});
            }
        };
        append(0, inputs, false);
        append(inputs, midiInputs, false);
        append(0, outputs, true);
        append(outputs, midiOutputs, true);
        if (rows.empty())
            rows.push_back({{}, {}, width / 2});
        return rows;
    }

    // One aggregate group on the first panel, and each complete branch
    // exactly once. Keep the branch order when the direction is reversed.
    static std::vector<PortRow> branches(int width, int groupWidth, int channels, int groups, bool sum)
    {
        const int columns = std::clamp((width - 16) / groupWidth, 1, limit / channels);
        std::vector<PortRow> rows;
        int first = 0;
        do
        {
            const int bus = rows.empty() ? 1 : 0;
            const int count = std::min(columns - bus, groups - first);
            PortRange aggregate{0, bus * channels};
            PortRange branches{first * channels, count * channels};
            rows.push_back({sum ? branches : aggregate, sum ? aggregate : branches, width / 2});
            first += count;
        } while (first < groups);
        return rows;
    }

    static QString title(QString name, int segment, int count)
    {
        if (count < 2)
            return name;
        QString suffix;
        for (int n = segment + 1; n > 0; n = (n - 1) / 26)
            suffix.prepend(QChar(u'A' + (n - 1) % 26));
        return name + QLatin1Char(':') + suffix;
    }
};
}
