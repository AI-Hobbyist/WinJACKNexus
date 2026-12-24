// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include <algorithm>
#include <cmath>
#include <optional>
#include <QDebug>
#include <mod_patchbay/RackFrontPanel.hpp>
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
    bool accepts(const FrontPanel::Item &item) const
    {
        if (item.displayOnly())
            return true;
        if (!writable || bypass || steps < 0)
            return false;
        if (item.type == "choice" || (item.type == "parameter" && list))
            return list && steps > 0 && choices.size() == qint64(steps) + 1;
        if (item.type == "switch")
            return !list && steps == 1;
        return item.type == "parameter" || (!list && steps != 1);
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
    bool supportsPanel{};
    std::optional<FrontPanel> panel;

    enum class EditorTarget
    {
        unavailable,
        module,
        frontPanel
    };

    EditorTarget editorTarget(const Device &device) const
    {
        if (!device.online || !available)
            return EditorTarget::unavailable;
        if (device.editor && editor)
            return EditorTarget::module;
        // A saved manual layout skips the descriptor query until the user opens the panel.
        if (panel || (supportsPanel && device.layout.custom))
            return EditorTarget::frontPanel;
        return EditorTarget::unavailable;
    }

    bool loadFrontPanel(Session *owner, const Id &graph, const Device &device)
    {
        auto original = device;
        original.layout.custom = false;
        return load(owner, graph, original) && panel.has_value();
    }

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
               reply.value("revision").toInt(-1) == revision;
    }
    static bool normalized(const QJsonObject &item)
    {
        const double value = item.value("value").toDouble(-1);
        return value >= 0 && value <= 1;
    }
    bool page()
    {
        const auto reply = call({{"op", "list"}, {"first", int(entries.size())}});
        const auto items = reply.value("items").toArray();
        if (!valid(reply) || items.isEmpty() || entries.size() + items.size() > size_t(total))
            return false;
        for (const auto &item : items)
        {
            const auto data = item.toObject();
            if (supportsPanel && (!normalized(data) || data.value("id").toString().isEmpty()))
                return false;
            entries.emplace_back(data);
        }
        return true;
    }
    bool load(Session *owner, const Id &graph, const Device &device, QJsonObject reply = {})
    {
        context = graph;
        client = device.id;
        session = owner;
        project = owner->generation();
        entries.clear();
        masterBypass.reset();
        panel.reset();
        supportsPanel = false;
        mappings = device.layout.knobs;
        available = false;
        generation.clear();
        if (reply.isEmpty())
            reply = call({{"op", "caps"}});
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
        supportsPanel = reply.value("panelLayout").toInt() == 1;
        if (supportsPanel && reply.value("revision").toInt(-1) < 0)
            return false;
        if (supportsPanel && !device.layout.custom)
        {
            const auto descriptor = call({{"op", "panel.layout"}, {"version", 1}});
            if (!valid(descriptor) || descriptor.value("version").toInt() != 1)
                return false;
            panel = FrontPanel::parse(descriptor.value("layout").toObject());
            if (panel)
            {
                // Do not scan an unbounded list for a misspelled ID on the GUI thread.
                std::set<QString> pending;
                for (const auto &item : panel->items)
                    if (!item.parameter.isEmpty())
                        pending.insert(item.parameter);
                for (int pages = 0; !pending.empty() && int(entries.size()) < total && pages < 128; ++pages)
                {
                    const auto start = entries.size();
                    if (!page())
                    {
                        panel.reset();
                        return false;
                    }
                    for (auto i = start; i < entries.size(); ++i)
                        pending.erase(entries[i].id);
                }
                if (!pending.empty() ||
                    !std::all_of(panel->items.begin(), panel->items.end(), [this](const auto &item) {
                        if (item.type == "label")
                            return true;
                        const auto *entry = find(item.parameter);
                        return entry && entry->accepts(item);
                    }))
                    panel.reset();
            }
            if (panel)
            {
                mappings.clear();
                for (const auto &item : panel->items)
                    if (!item.displayOnly())
                        mappings.push_back(pin(*find(item.parameter), item.label));
                return available = true;
            }
            qWarning() << "Invalid rack panel layout or binding for" << plugin << "- using default mappings";
        }
        // Page lazily until the first six writable controls or all stored keys
        // are resolved. The full browser continues from exactly that cursor.
        while (int(entries.size()) < total)
        {
            if (!entries.empty() && device.layout.custom)
            {
                if (std::all_of(mappings.begin(), mappings.end(),
                                [this](const auto &knob) { return find(knob.parameter) != nullptr; }))
                    break;
            }
            else if (std::count_if(entries.begin(), entries.end(),
                                   [](const auto &entry) { return entry.writable && !entry.bypass; }) >= 6)
                break;
            if (!page())
                return false;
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
        if (supportsPanel)
        {
            std::set<QString> expected;
            for (const auto &id : ids)
                expected.insert(id.toString());
            for (const auto &item : items)
            {
                const auto data = item.toObject();
                if (!normalized(data) || !expected.erase(data.value("id").toString()))
                    return available = false;
            }
        }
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
        if (supportsPanel && reply.value("ok").toBool() && (!valid(reply) || !normalized(confirmed)))
            return available = false;
        if (!reply.value("ok").toBool() || reply.value("generation").toString() != generation ||
            confirmed.value("id").toString() != id)
            return false;
        find(id)->update(confirmed);
        return true;
    }
};
}
