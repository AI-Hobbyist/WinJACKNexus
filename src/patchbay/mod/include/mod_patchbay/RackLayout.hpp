// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QUuid>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace WinJACKNexus::Patchbay::Rack
{
struct Mapping
{
    QString id;
    QString plugin;
    QString parameter;
    QString label;
    bool operator==(const Mapping &) const = default;
};

struct DeviceLayout
{
    bool custom{};
    std::vector<Mapping> knobs;
    bool operator==(const DeviceLayout &) const = default;
    std::map<QString, int> plugAngles;
    bool muted{};
};

struct CabinetLayout
{
    std::vector<std::string> order;
    std::map<std::string, DeviceLayout> devices;
    bool operator==(const CabinetLayout &) const = default;
};

struct Layout
{
    std::map<std::string, CabinetLayout> cabinets;

    bool muted(const std::string &context, const std::string &client) const
    {
        const auto cabinet = cabinets.find(context);
        if (cabinet == cabinets.end())
            return false;
        const auto device = cabinet->second.devices.find(client);
        return device != cabinet->second.devices.end() && device->second.muted;
    }

    void removeTree(const std::string &context)
    {
        std::erase_if(cabinets, [&](const auto &entry) {
            return entry.first == context || entry.first.starts_with(context + "/");
        });
    }

    void erase(const std::string &context, const std::string &device)
    {
        auto cabinet = cabinets.find(context);
        if (cabinet == cabinets.end())
            return;
        std::erase(cabinet->second.order, device);
        cabinet->second.devices.erase(device);
    }

    void copyDevice(const DeviceLayout &source, const std::string &context, const std::string &newId)
    {
        auto &layout = cabinets[context].devices[newId];
        layout = source;
        for (auto &knob : layout.knobs)
            knob.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    }

    QJsonObject save() const
    {
        QJsonObject records;
        for (const auto &[context, cabinet] : cabinets)
        {
            QJsonArray order;
            for (const auto &id : cabinet.order)
                order.append(QString::fromStdString(id));
            QJsonObject devices;
            for (const auto &[id, device] : cabinet.devices)
            {
                QJsonArray knobs;
                for (const auto &knob : device.knobs)
                    knobs.append(QJsonObject{{"id", knob.id},
                                             {"plugin", knob.plugin},
                                             {"parameter", knob.parameter},
                                             {"label", knob.label}});
                QJsonObject angles;
                for (const auto &[port, degrees] : device.plugAngles)
                    angles.insert(port, degrees);
                devices.insert(QString::fromStdString(id), QJsonObject{{"muted", device.muted},
                                                                       {"plugAngles", angles},
                                                                       {"custom", device.custom},
                                                                       {"knobs", knobs}});
            }
            records.insert(QString::fromStdString(context),
                           QJsonObject{{"order", order}, {"devices", devices}});
        }
        return {{"schema", 1}, {"cabinets", records}};
    }

    static Layout read(const QJsonObject &json)
    {
        Layout result;
        if (json.value("schema").toInt() != 1)
            return result;
        const auto records = json.value("cabinets").toObject();
        for (auto c = records.begin(); c != records.end(); ++c)
        {
            if (c.key().isEmpty() || !c.value().isObject())
                continue;
            auto &cabinet = result.cabinets[c.key().toStdString()];
            std::set<std::string> seen;
            for (const auto &value : c.value().toObject().value("order").toArray())
            {
                const auto id = value.toString().toStdString();
                if (!id.empty() && seen.insert(id).second)
                    cabinet.order.push_back(id);
            }
            const auto devices = c.value().toObject().value("devices").toObject();
            for (auto d = devices.begin(); d != devices.end(); ++d)
            {
                if (d.key().isEmpty() || !d.value().isObject())
                    continue;
                auto &device = cabinet.devices[d.key().toStdString()];
                const auto data = d.value().toObject();
                device.custom = data.value("custom").toBool();
                device.muted = data.value("muted").toBool();
                const auto angles = data.value("plugAngles").toObject();
                for (auto angle = angles.begin(); angle != angles.end(); ++angle)
                {
                    const int degrees = angle.value().toInt(-1);
                    if (!angle.key().isEmpty() && degrees >= 0 && degrees < 360)
                        device.plugAngles.emplace(angle.key(), degrees);
                }
                std::set<QString> ids;
                std::set<std::pair<QString, QString>> parameters;
                for (const auto &entry : data.value("knobs").toArray())
                {
                    const auto obj = entry.toObject();
                    Mapping knob{obj.value("id").toString(), obj.value("plugin").toString(),
                                 obj.value("parameter").toString(), obj.value("label").toString()};
                    if (!knob.id.isEmpty() && !knob.plugin.isEmpty() && !knob.parameter.isEmpty() &&
                        ids.insert(knob.id).second && parameters.emplace(knob.plugin, knob.parameter).second)
                        device.knobs.push_back(std::move(knob));
                }
            }
        }
        return result;
    }
};
}
