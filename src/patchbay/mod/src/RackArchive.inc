// SPDX-License-Identifier: AGPL-3.0-only
namespace WinJACKNexus::Patchbay::Rack
{
namespace
{
bool under(const std::string &id, const std::string &root)
{
    return id == root || id.starts_with(root + "/");
}

QString freshId()
{
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}

QJsonObject savedPosition(const QSettings &settings, const QString &key)
{
    QJsonObject values;
    for (const auto *entry : {"x", "y", "split", "input/x", "input/y", "output/x", "output/y"})
    {
        const auto field = QStringLiteral("layout/%1/%2").arg(key, QLatin1String(entry));
        if (settings.contains(field))
            values.insert(entry, settings.value(field).toJsonValue());
    }
    return values;
}

using NameMap = std::map<std::string, std::string>;

bool rewriteTree(Archive &data, const std::string &oldRoot, const std::string &newRoot)
{
    using Kind = Core::PortKind;
    using Direction = Core::Direction;
    const auto rebase = [&](const std::string &id) {
        return newRoot + id.substr(oldRoot.size());
    };
    NameMap clients, pins;
    std::map<std::string, PatchbaySubGraphProject *> graphs;
    std::map<std::string, std::map<std::string, Kind>> signalKinds;
    std::map<std::string, std::set<std::string>> devices;
    QJsonObject positions;
    for (auto &graph : data.graphs)
    {
        auto &id = graph.context.id;
        if (!under(id, oldRoot) || graph.context.title.trimmed().isEmpty())
            return false;
        id = rebase(id);
        if (!graphs.emplace(id, &graph).second)
            return false;
        for (auto &port : graph.interfaces)
        {
            const auto prefix =
                oldRoot + id.substr(newRoot.size()) + "/interface-" + port.type.toStdString() + "-";
            const bool audio = port.type == "audio_in" || port.type == "audio_out";
            const bool input = port.type.endsWith("_in");
            if ((!audio && port.type != "midi_in" && port.type != "midi_out") ||
                port.kind != (audio ? Kind::audio : Kind::midi) ||
                port.direction != (input ? Direction::output : Direction::input) ||
                !port.id.starts_with(prefix) || port.id.find('/', prefix.size()) != std::string::npos ||
                port.portId != port.id + ":port")
                return false;
            const auto original = port.portId;
            port.id = rebase(port.id);
            port.portId = port.id + ":port";
            port.externalPortId.clear();
            if (!pins.emplace(original, port.portId).second)
                return false;
            signalKinds[id].emplace(original, port.kind);
            if (id != newRoot)
                signalKinds[id.substr(0, id.rfind('/'))].emplace(original, port.kind);
        }
    }
    if (!graphs.contains(newRoot))
        return false;
    std::set<std::string> children;
    for (auto &[id, graph] : graphs)
    {
        for (auto &child : graph->nodes)
        {
            const auto path = id + "/" + child.id;
            if (child.id.find_first_of("/\\:") != std::string::npos || child.id == "." || child.id == ".." ||
                !graphs.contains(path) || !children.insert(path).second)
                return false;
            child.interfaces = graphs.at(path)->interfaces;
            graphs.at(path)->context.title = child.name;
        }
    }
    if (children.size() + 1 != graphs.size())
        return false;
    for (auto &module : data.modules)
    {
        if (!under(module.contextId, oldRoot) || module.clientId.empty() || module.clientId == "@io" ||
            module.ports.empty())
            return false;
        module.contextId = rebase(module.contextId);
        if (!graphs.contains(module.contextId))
            return false;
        const auto original = module.clientId;
        module.clientId = module.contextId + "/node-" + freshId().toStdString();
        if (!clients.emplace(original, module.clientId).second)
            return false;
        devices[module.contextId].insert(original);
        const auto position = data.positions.value(QString::fromStdString(original));
        if (position.isObject())
            positions.insert(QString::fromStdString(module.clientId), position);
        for (auto &port : module.ports)
        {
            if (!port.id.starts_with(original + ":port-") || port.kind == Kind::unknown ||
                port.direction == Direction::unknown)
                return false;
            const auto oldPort = port.id;
            port.clientId = module.clientId;
            port.id = module.clientId + port.id.substr(original.size());
            if (!pins.emplace(oldPort, port.id).second)
                return false;
            signalKinds[module.contextId].emplace(oldPort, port.kind);
        }
        auto state = QJsonDocument::fromJson(QByteArray::fromStdString(module.settingsJson)).object();
        if (state.contains("switchId"))
        {
            state.insert("switchId", freshId());
            // Keep the project owner's keyboard assignment unique.
            if (state.contains("shortcut"))
                state.insert("shortcut", QString{});
            module.settingsJson = QJsonDocument(state).toJson(QJsonDocument::Compact).toStdString();
        }
        if (QFileInfo(module.modulePath).completeBaseName() == "mod_vst_host")
        {
            state.insert("instanceId", freshId());
            module.settingsJson = QJsonDocument(state).toJson(QJsonDocument::Compact).toStdString();
        }
    }
    data.positions = std::move(positions);
    for (auto &graph : data.graphs)
    {
        const auto &local = signalKinds[graph.context.id];
        std::set<std::string> occupied;
        for (auto &edge : graph.connections)
        {
            auto &from = edge.sourcePortId;
            auto &to = edge.destinationPortId;
            if (!local.contains(from) || !local.contains(to) || local.at(from) != local.at(to) ||
                !occupied.insert(from).second || !occupied.insert(to).second)
                return false;
            from = pins.at(from);
            to = pins.at(to);
        }
    }

    Layout layout;
    clients.emplace("@io", "@io");
    for (const auto &[oldId, source] : data.layout.cabinets)
    {
        if (!under(oldId, oldRoot) || !graphs.contains(rebase(oldId)))
            return false;
        const auto id = rebase(oldId);
        const auto &available = devices[id];
        auto &target = layout.cabinets[id];
        for (const auto &key : source.order)
            if (available.contains(key))
                target.order.push_back(clients.at(key));
        for (const auto &[key, device] : source.devices)
        {
            if (key != "@io" && !available.contains(key))
                continue;
            const auto &client = clients.at(key);
            layout.copyDevice(device, id, client);
            auto &angles = target.devices.at(client).plugAngles;
            angles.clear();
            for (const auto &[pin, angle] : device.plugAngles)
            {
                const auto slash = pin.indexOf('/');
                if (slash < 0)
                    continue;
                const auto mapped = pins.find(pin.mid(slash + 1).toStdString());
                if (mapped != pins.end())
                    angles.emplace(pin.left(slash + 1) + QString::fromStdString(mapped->second), angle);
            }
        }
    }
    data.layout = std::move(layout);
    return true;
}
}

bool saveArchive(const QString &path, const std::string &root, const QString &title, Archive data)
{
    if (!root.starts_with("main/") || title.trimmed().isEmpty() ||
        !path.endsWith(".wjnrack", Qt::CaseInsensitive))
        return false;
    std::erase_if(data.graphs, [&](const auto &graph) { return !under(graph.context.id, root); });
    std::erase_if(data.modules, [&](const auto &module) { return !under(module.contextId, root); });
    std::erase_if(data.layout.cabinets, [&](const auto &item) { return !under(item.first, root); });
    const auto settings = patchbaySettings();
    for (const auto &module : data.modules)
    {
        const auto client = QString::fromStdString(module.clientId);
        data.positions.insert(client, savedPosition(settings, client));
    }
    bool found = false;
    for (auto &graph : data.graphs)
    {
        if (graph.context.id == root)
        {
            found = true;
            graph.context.title = title;
        }
        // Interfaces on each child canvas are authoritative. Parent mirrors
        // and machine-specific JACK names are reconstructed on import.
        for (auto &child : graph.nodes)
            child.interfaces.clear();
        for (auto &port : graph.interfaces)
            port.externalPortId.clear();
    }
    QJsonObject record{{"app", "WinJACKNexus"},
                       {"format", "wjnrack"},
                       {"version", 1},
                       {"root", QString::fromStdString(root)},
                       {"rackView", data.layout.save()},
                       {"positions", data.positions}};
    if (!found || !writeProjectNodes(record, data.modules, data.graphs))
        return false;
    const auto bytes = QJsonDocument(record).toJson(QJsonDocument::Indented);
    QSaveFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.commit();
}

bool readArchive(const QString &path, const std::string &newRoot, Archive &archive, QString &error)
{
    QFile file(path);
    if (!newRoot.starts_with("main/") || !path.endsWith(".wjnrack", Qt::CaseInsensitive) ||
        !file.open(QIODevice::ReadOnly))
        return false;
    const auto record = QJsonDocument::fromJson(file.readAll()).object();
    const auto oldRoot = record.value("root").toString().toStdString();
    if (record.value("app") != "WinJACKNexus" || record.value("format") != "wjnrack" ||
        record.value("version").toInt() != 1 || !oldRoot.starts_with("main/") ||
        !record.value("modules").isArray() || !record.value("vsts").isArray() ||
        !record.value("subgraphs").isArray() ||
        record.value("rackView").toObject().value("schema").toInt() != 1)
        return false;
    Archive data;
    data.layout = Layout::read(record.value("rackView").toObject());
    data.positions = record.value("positions").toObject();
    if (!readProjectNodes(record, data.modules, data.graphs) ||
        data.modules.size() !=
            record.value("modules").toArray().size() + record.value("vsts").toArray().size() ||
        !rewriteTree(data, oldRoot, newRoot))
        return false;
    std::sort(data.graphs.begin(), data.graphs.end(),
              [](const auto &a, const auto &b) { return a.context.id < b.context.id; });
    // Borrow the full project's splitter and direction validation. Only the
    // ancestor chain is synthesized; no live parent edges participate.
    const auto count = data.graphs.size();
    for (auto path = newRoot; path != "main";)
    {
        const auto slash = path.rfind('/');
        const auto id = path.substr(slash + 1);
        path.resize(slash);
        PatchbaySubGraphProject parent;
        parent.context.id = path;
        parent.nodes.push_back({id, data.graphs.front().context.title, {}});
        data.graphs.push_back(std::move(parent));
    }
    QJsonObject report;
    Core::Snapshot empty;
    if (!prepareProject(3, empty, data.modules, data.graphs, report, error))
        return false;
    data.graphs.resize(count);
    archive = std::move(data);
    return true;
}

void restorePositions(const Archive &archive)
{
    auto settings = patchbaySettings();
    for (const auto &module : archive.modules)
    {
        const auto key = QString::fromStdString(module.clientId);
        const auto fields = archive.positions.value(key).toObject();
        for (const auto *entry : {"x", "y", "split", "input/x", "input/y", "output/x", "output/y"})
        {
            const auto value = fields.value(entry);
            if (value.isDouble() || value.isBool())
                settings.setValue(QStringLiteral("layout/%1/%2").arg(key, QLatin1String(entry)),
                                  value.toVariant());
        }
    }
}
}
