// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include <algorithm>
#include <cmath>
#include <optional>
#include <mod_patchbay/RackSession.hpp>
#include <mod_patchbay/RackText.hpp>

namespace WinJACKNexus::Patchbay::Rack
{
struct Parameter
{
    QString id, name, unit, group, signature, text;
    double value{};
    int steps{};
    bool writable{}, bypass{}, list{};
    QStringList choices;
    QString range;

    QString formatted() const
    {
        const auto number = text.isEmpty() ? QString::number(value, 'g', 5) : text.trimmed();
        return unit.isEmpty() || number.endsWith(unit, Qt::CaseInsensitive) ? number : number + " " + unit;
    }
    QString kind() const
    {
        if (!writable)
            return rackText("rack.readOnly", "Read only");
        if (list)
            return rackText("rack.enum", "List");
        if (steps == 1)
            return rackText("rack.boolean", "Switch");
        return steps > 0 ? rackText("rack.stepped", "Stepped") : rackText("rack.continuous", "Continuous");
    }
    void update(const QJsonObject &data)
    {
        value = data.value("value").toDouble();
        text = data.value("text").toString();
    }
    explicit Parameter(const QJsonObject &data)
    {
        id = data.value("id").toString();
        name = data.value("name").toString();
        group = data.value("group").toString();
        signature = data.value("signature").toString();
        unit = data.value("unit").toString();
        steps = data.value("steps").toInt();
        writable = data.value("writable").toBool();
        bypass = data.value("bypass").toBool();
        list = data.value("list").toBool();
        for (const auto &item : data.value("choices").toArray())
            choices.append(item.toString());
        if (name.isEmpty())
            name = "ID " + id;
        if (data.contains("min") && data.contains("max"))
            range = QStringLiteral("%1 – %2 %3")
                        .arg(QString::number(data.value("min").toDouble()),
                             QString::number(data.value("max").toDouble()), unit);
        update(data);
    }
};

struct ParameterModel
{
    Id context, client;
    QPointer<Session> session;
    uint64_t project{};
    QString generation, plugin, name, format;
    int revision{}, total{};
    bool editor{}, instrument{}, available{};
    std::vector<Parameter> entries;
    std::optional<Parameter> masterBypass;
    std::vector<Mapping> mappings;

    QJsonObject call(QJsonObject data) const
    {
        if (!session || !session->request || session->generation() != project)
            return {};
        data.insert("generation", generation);
        return session->request(context, client, data);
    }
    Parameter *find(const QString &id)
    {
        for (auto &entry : entries)
            if (entry.id == id)
                return &entry;
        return masterBypass && masterBypass->id == id ? &*masterBypass : nullptr;
    }
    const Parameter *powerParameter() const
    {
        for (const auto &entry : entries)
            if (entry.bypass && entry.writable)
                return &entry;
        return masterBypass ? &*masterBypass : nullptr;
    }
    QString identity(const Parameter &entry) const
    {
        return entry.signature.isEmpty() ? plugin : plugin + "|" + entry.signature;
    }
    Parameter *resolve(const Mapping &mapping)
    {
        auto *entry = find(mapping.parameter);
        return entry && entry->writable && identity(*entry) == mapping.plugin ? entry : nullptr;
    }
    Mapping pin(const Parameter &entry, QString label = {}) const
    {
        return {QUuid::createUuid().toString(QUuid::WithoutBraces), identity(entry), entry.id,
                label.trimmed()};
    }
    bool valid(const QJsonObject &reply) const
    {
        return reply.value("ok").toBool() && reply.value("generation").toString() == generation &&
               reply.value("revision").toInt() == revision;
    }
    bool page()
    {
        const auto reply = call({{"op", "list"}, {"first", int(entries.size())}});
        const auto items = reply.value("items").toArray();
        if (!valid(reply) || items.isEmpty() || entries.size() + items.size() > size_t(total))
            return false;
        for (const auto &item : items)
            entries.emplace_back(item.toObject());
        return true;
    }
    bool load(Session *owner, const Id &graph, const Device &device)
    {
        context = graph;
        client = device.id;
        session = owner;
        project = owner->generation();
        entries.clear();
        masterBypass.reset();
        mappings = device.layout.knobs;
        available = false;
        const auto reply = call({{"op", "caps"}});
        if (!reply.value("ok").toBool() || reply.value("protocol").toInt() != 1)
            return false;
        plugin = reply.value("plugin").toString();
        generation = reply.value("generation").toString();
        name = reply.value("name").toString();
        format = reply.value("format").toString();
        editor = reply.value("editor").toBool();
        instrument = reply.value("instrument").toBool();
        revision = reply.value("revision").toInt();
        // VST3 can place its only bypass parameter beyond the first display page.
        if (reply.value("power").isObject())
        {
            const Parameter power(reply.value("power").toObject());
            if (!power.id.isEmpty() && power.bypass && power.writable)
                masterBypass = power;
        }
        total = reply.value("count").toInt(-1);
        if (plugin.isEmpty() || generation.isEmpty() || total < 0 || total > 1000000)
            return false;
        // Page lazily until the first six writable controls or all stored keys
        // are resolved. The full browser continues from exactly that cursor.
        while (int(entries.size()) < total)
        {
            if (!page())
                return false;
            if (device.layout.custom)
            {
                if (std::all_of(mappings.begin(), mappings.end(),
                                [this](const auto &knob) { return find(knob.parameter) != nullptr; }))
                    break;
            }
            else if (std::count_if(entries.begin(), entries.end(),
                                   [](const auto &entry) { return entry.writable && !entry.bypass; }) >= 6)
                break;
        }
        if (!device.layout.custom)
        {
            mappings.clear();
            for (const auto &entry : entries)
                if (entry.writable && !entry.bypass && mappings.size() < 6)
                    mappings.push_back(pin(entry));
        }
        return available = true;
    }

    bool refresh(const QJsonArray &ids)
    {
        if (!available || ids.isEmpty())
            return available;
        const auto reply = call({{"op", "read"}, {"ids", ids}});
        const auto items = reply.value("items").toArray();
        if (!valid(reply) || items.size() != ids.size())
            return available = false;
        for (const auto &item : items)
        {
            const auto object = item.toObject();
            if (auto *entry = find(object.value("id").toString()))
                entry->update(object);
        }
        return true;
    }
    bool change(const QString &id, double value)
    {
        const auto *entry = find(id);
        if (!available || !entry || !entry->writable || !std::isfinite(value))
            return false;
        const auto reply = call({{"op", "set"}, {"id", id}, {"value", std::clamp(value, 0.0, 1.0)}});
        const auto confirmed = reply.value("item").toObject();
        if (!reply.value("ok").toBool() || reply.value("generation").toString() != generation ||
            confirmed.value("id").toString() != id)
            return false;
        find(id)->update(confirmed);
        return true;
    }
};
}
