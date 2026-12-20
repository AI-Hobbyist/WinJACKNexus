// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include <WinJACKNexus/Common/SignalSplitter.hpp>
#include <QJsonArray>
#include <QJsonObject>
#include <optional>

namespace WinJACKNexus::Common
{
inline QJsonObject splitterSettings(const SplitterConfig &config)
{
    QJsonArray groups;
    for (const auto &group : config.groups)
        groups.append(QJsonObject{{"id", int(group.id)}, {"enabled", group.enabled}});
    const auto type = config.midi ? (config.sum ? "midi-sum" : "midi-split") : (config.sum ? "sum" : "split");
    return {{"schema", 1},
            {"type", type},
            {"channels", config.channels},
            {"groups", groups},
            {"next", int(config.next)}};
}

inline std::optional<SplitterConfig> readSplitterSettings(const QJsonObject &data)
{
    const auto type = data.value("type").toString();
    const auto groups = data.value("groups").toArray();
    if (data.value("schema").toInt() != 1 ||
        (type != "sum" && type != "split" && type != "midi-sum" && type != "midi-split") ||
        groups.isEmpty() || groups.size() > SplitterConfig::maxGroups)
        return {};
    SplitterConfig config;
    config.sum = type == "sum" || type == "midi-sum";
    config.midi = type.startsWith("midi-");
    config.channels = data.value("channels").toInt();
    config.next = uint32_t(data.value("next").toInt());
    config.groups.clear();
    for (const auto &value : groups)
    {
        const auto group = value.toObject();
        if (!group.value("enabled").isBool())
            return {};
        config.groups.push_back({uint32_t(group.value("id").toInt()), group.value("enabled").toBool()});
    }
    if (!config.valid())
        return {};
    return config;
}
}
