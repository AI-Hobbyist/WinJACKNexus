// SPDX-License-Identifier: AGPL-3.0-only
#include "StereoLab.hpp"
#include <WinJACKNexus/UI/I18nManager.hpp>
#include <QJsonArray>
#include <algorithm>
#include <cmath>

namespace StereoLab
{
QString text(const char *key, const char *english)
{
    const auto *i18n = WinJACKNexus::UI::I18nManager::installed();
    return i18n ? i18n->text("stereoLab", key, english) : QString::fromUtf8(english);
}

QString label(Field field)
{
    return text(fields[field].id, fields[field].english);
}

QStringList routes()
{
    return {text("stereo", "Stereo"), text("mono", "Mono"), text("swap", "Swap L/R")};
}

QString peakText(float peak)
{
    return peak > 0 ? QString::number(20 * std::log10(peak), 'f', 1) : QStringLiteral("−∞");
}

static QJsonObject layout()
{
    // No pixels, widget handles or theme overrides cross the DLL boundary.
    const auto cell = [](const char *type, Field field, int row, int column, int columns = 1, int rows = 1) {
        return QJsonObject{{"type", type},     {"parameter", fields[field].id}, {"row", row},
                           {"column", column}, {"columnSpan", columns},         {"rowSpan", rows}};
    };
    return {{"columns", 5},
            {"rows", 2},
            {"items", QJsonArray{cell("fader", Gain, 0, 0, 1, 2), cell("knob", Width, 0, 1),
                                 cell("choice", Mode, 0, 2, 2), cell("switch", Invert, 0, 4),
                                 cell("slider", Mix, 1, 1, 2), cell("value", InputPeak, 1, 3),
                                 cell("meter", OutputPeak, 1, 4)}}};
}

QJsonObject Model::describe(Field field, bool metadata) const
{
    const auto &spec = fields[field];
    const auto current = state();
    QJsonObject item{{"id", spec.id}};
    if (field >= InputPeak)
    {
        const auto level = peak(field);
        item.insert("value", std::clamp(level, 0.0f, 1.0f));
        item.insert("text", peakText(level));
    }
    else
    {
        const int tick = current.ticks[field];
        item.insert("value", double(tick) / spec.steps);
        if (field == Gain)
            item.insert("text", QString::number(current.gainDb(), 'f', 1));
        else if (field == Mode)
            item.insert("text", routes().at(tick));
        else if (field == Invert || field == Bypass)
            item.insert("text", tick ? text("on", "On") : text("off", "Off"));
        else
            item.insert("text", QString::number(tick));
    }
    if (!metadata)
        return item;
    item.insert("name", label(field));
    item.insert("steps", spec.steps);
    item.insert("writable", field < InputPeak);
    item.insert("bypass", field == Bypass);
    item.insert("group", field >= InputPeak ? text("levels", "Levels") : text("signal", "Signal"));
    if (field == Mode)
    {
        item.insert("list", true);
        item.insert("choices", QJsonArray::fromStringList(routes()));
    }
    else if (field >= InputPeak)
        item.insert("unit", "dBFS");
    else if (field == Gain || field == Mix || field == Width)
    {
        item.insert("unit", field == Gain ? "dB" : "%");
        item.insert("min", field == Gain ? -12 : 0);
        item.insert("max", field == Gain ? 12 : spec.steps);
    }
    return item;
}

static Field lookup(const QJsonValue &id)
{
    const auto name = id.toString();
    for (int i = 0; i < FieldCount; ++i)
        if (name == fields[i].id)
            return Field(i);
    return FieldCount;
}

QJsonObject Model::request(const QJsonObject &data)
{
    const auto op = data.value("op").toString();
    const QJsonObject rejected{{"ok", false}};
    QJsonObject reply{{"ok", true}, {"generation", generation_}, {"revision", 1}};
    if (op == "caps")
    {
        reply.insert("protocol", 1);
        reply.insert("panelLayout", 1);
        reply.insert("plugin", "org.winjacknexus.stereo-lab");
        reply.insert("name", text("name", "Stereo Lab"));
        reply.insert("format", "Node");
        reply.insert("count", int(FieldCount));
        reply.insert("editor", hasEditor);
        reply.insert("instrument", false);
        reply.insert("power", describe(Bypass, true));
        return reply;
    }
    if (data.value("generation").toString() != generation_)
        return rejected;
    if (op == "panel.layout" && data.value("version").toInt() == 1)
    {
        reply.insert("version", 1);
        reply.insert("layout", layout());
        return reply;
    }
    if (op == "list")
    {
        const int first = data.value("first").toInt(-1);
        if (first < 0 || first >= FieldCount)
            return rejected;
        QJsonArray items;
        // A short page demonstrates that a panel may refer to fields on a later page.
        for (int i = first; i < std::min(first + 4, int(FieldCount)); ++i)
            items.append(describe(Field(i), true));
        reply.insert("items", items);
        return reply;
    }
    if (op == "read" && data.value("ids").isArray())
    {
        QJsonArray items;
        for (const auto &id : data.value("ids").toArray())
        {
            const auto field = lookup(id);
            if (field == FieldCount)
                return rejected;
            items.append(describe(field, false));
        }
        reply.insert("items", items);
        return reply;
    }
    const auto field = lookup(data.value("id"));
    if (field >= InputPeak)
        return rejected;
    if (op == "begin" || op == "end")
        return reply;
    const auto normalized = data.value("value").toDouble(-1);
    if (op != "set" || !(normalized >= 0 && normalized <= 1))
        return rejected;
    edit(field, qRound(normalized * fields[field].steps));
    reply.insert("item", describe(field, false));
    return reply;
}
}
