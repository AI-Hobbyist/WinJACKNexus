// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QRect>
#include <QStringList>
#include <optional>
#include <set>
#include <utility>
#include <vector>

namespace WinJACKNexus::Patchbay::Rack
{
// Logical cells only. The host owns pixel sizes, the header, power and port meters.
struct FrontPanel
{
    struct Item
    {
        QRect cells;
        QString type, parameter, label;
        bool operator==(const Item &) const = default;

        bool displayOnly() const
        {
            return type == "label" || type == "value" || type == "meter";
        }
    };
    int columns{}, rows{};
    std::vector<Item> items;
    bool operator==(const FrontPanel &) const = default;

    static std::optional<FrontPanel> parse(const QJsonObject &layout)
    {
        FrontPanel panel;
        panel.columns = layout.value("columns").toInt();
        panel.rows = layout.value("rows").toInt();
        const auto items = layout.value("items").toArray();
        if (panel.columns < 1 || panel.columns > 16 || panel.rows < 1 || panel.rows > 8 || items.isEmpty() ||
            items.size() > 64)
            return std::nullopt;

        static const QStringList types{"parameter", "knob",  "switch", "choice", "slider",
                                       "fader",     "value", "meter",  "label"};
        std::set<QString> parameters;
        for (const auto &value : items)
        {
            const auto data = value.toObject();
            const int x = data.value("column").toInt(-1);
            const int y = data.value("row").toInt(-1);
            const int w = data.contains("columnSpan") ? data.value("columnSpan").toInt() : 1;
            const int h = data.contains("rowSpan") ? data.value("rowSpan").toInt() : 1;
            if (x < 0 || y < 0 || w < 1 || h < 1 || x > panel.columns - w || y > panel.rows - h)
                return std::nullopt;
            Item item{{x, y, w, h},
                      data.value("type").toString(),
                      data.value("parameter").toString(),
                      data.value("label").toString().trimmed()};
            if (!types.contains(item.type) || item.label.size() > 128 ||
                (data.contains("label") && !data.value("label").isString()))
                return std::nullopt;
            if (item.type == "label")
            {
                if (item.label.isEmpty() || data.contains("parameter"))
                    return std::nullopt;
            }
            else if (item.parameter.trimmed().isEmpty() || item.parameter.size() > 256 ||
                     !parameters.insert(item.parameter).second)
                return std::nullopt;
            for (const auto &other : panel.items)
                if (other.cells.intersects(item.cells))
                    return std::nullopt;
            panel.items.push_back(std::move(item));
        }
        return panel;
    }
};
}
