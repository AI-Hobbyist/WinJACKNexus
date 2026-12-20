// SPDX-License-Identifier: AGPL-3.0-only
// Shared by complete patchbay projects and portable rack subtrees.
bool writeProjectNodes(QJsonObject &root, const std::vector<PatchbayProjectModule> &modules,
                       const std::vector<PatchbaySubGraphProject> &subGraphs)
{
    QJsonArray moduleRecords;
    QJsonArray vstRecords;
    for (const auto &module : modules)
    {
        QJsonValue settings = QJsonObject{};
        if (!module.settingsJson.empty())
        {
            QJsonParseError error;
            const auto document =
                QJsonDocument::fromJson(QByteArray::fromStdString(module.settingsJson), &error);
            if (error.error != QJsonParseError::NoError || !document.isObject())
                return false;
            settings = document.object();
        }
        QJsonObject moduleRecord{{QStringLiteral("path"), modulePathForStorage(module.modulePath)},
                                 {QStringLiteral("index"), static_cast<int>(module.index)},
                                 {QStringLiteral("client"), QString::fromStdString(module.clientId)},
                                 {QStringLiteral("settings"), settings},
                                 {QStringLiteral("context"), QString::fromStdString(module.contextId)}};
        if (!module.ports.empty())
            moduleRecord.insert(QStringLiteral("ports"), savePorts(module.ports));
        const auto settingsObject = settings.toObject();
        const bool isVst =
            QFileInfo(module.modulePath).completeBaseName() == QStringLiteral("mod_vst_host") &&
            !settingsObject.value(QStringLiteral("path")).toString().isEmpty() &&
            !settingsObject.value(QStringLiteral("bits")).toString().isEmpty();
        if (!isVst)
        {
            moduleRecords.append(WinJACKNexus::Patchbay::ProjectStateCodec::archiveModuleSettings(
                moduleRecord, settingsObject));
            continue;
        }
        const auto pluginPath = settingsObject.value(QStringLiteral("path")).toString();
        vstRecords.append(QJsonObject{
            {QStringLiteral("node"), QString::fromStdString(module.clientId)},
            {QStringLiteral("modulePath"), moduleRecord.value(QStringLiteral("path"))},
            {QStringLiteral("index"), static_cast<int>(module.index)},
            {QStringLiteral("type"), pluginPath.endsWith(QStringLiteral(".vst3"), Qt::CaseInsensitive)
                                         ? QStringLiteral("vst3")
                                         : QStringLiteral("vst2")},
            {QStringLiteral("path"), pluginPath},
            {QStringLiteral("internalPlugin"), settingsObject.value(QStringLiteral("internalPlugin"))},
            {QStringLiteral("clientName"), settingsObject.value(QStringLiteral("clientName"))},
            {QStringLiteral("portDisplayMode"), settingsObject.value(QStringLiteral("portDisplayMode"))},
            {QStringLiteral("settings"), settings},
            {QStringLiteral("ports"), moduleRecord.value(QStringLiteral("ports"))},
            {QStringLiteral("context"), QString::fromStdString(module.contextId)}});
    }

    const auto interfaceToJson = [](const PatchbayInterfaceInfo &interfaceNode) {
        return QJsonObject{
            {QStringLiteral("id"), QString::fromStdString(interfaceNode.id)},
            {QStringLiteral("port"), QString::fromStdString(interfaceNode.portId)},
            {QStringLiteral("externalPort"), QString::fromStdString(interfaceNode.externalPortId)},
            {QStringLiteral("type"), interfaceNode.type},
            {QStringLiteral("name"), interfaceNode.name},
            {QStringLiteral("kind"), portKindName(interfaceNode.kind)},
            {QStringLiteral("direction"), directionName(interfaceNode.direction)},
            {QStringLiteral("x"), interfaceNode.position.x()},
            {QStringLiteral("y"), interfaceNode.position.y()}};
    };
    QJsonArray subGraphRecords;
    for (const auto &subGraph : subGraphs)
    {
        QJsonArray nodes;
        for (const auto &node : subGraph.nodes)
        {
            QJsonArray nodeInterfaces;
            for (const auto &interfaceNode : node.interfaces)
                nodeInterfaces.append(interfaceToJson(interfaceNode));
            nodes.append(QJsonObject{{QStringLiteral("id"), QString::fromStdString(node.id)},
                                     {QStringLiteral("name"), node.name},
                                     {QStringLiteral("x"), node.position.x()},
                                     {QStringLiteral("y"), node.position.y()},
                                     {QStringLiteral("interfaces"), nodeInterfaces}});
        }
        QJsonArray interfaces;
        for (const auto &interfaceNode : subGraph.interfaces)
            interfaces.append(interfaceToJson(interfaceNode));
        QJsonArray graphConnections;
        for (const auto &connection : subGraph.connections)
        {
            graphConnections.append(QJsonObject{
                {QStringLiteral("source"), QString::fromStdString(connection.sourcePortId)},
                {QStringLiteral("destination"), QString::fromStdString(connection.destinationPortId)},
                {QStringLiteral("alive"), connection.alive}});
        }
        subGraphRecords.append(
            QJsonObject{{QStringLiteral("context"), QString::fromStdString(subGraph.context.id)},
                        {QStringLiteral("title"), subGraph.context.title},
                        {QStringLiteral("nodes"), nodes},
                        {QStringLiteral("interfaces"), interfaces},
                        {QStringLiteral("connections"), graphConnections}});
    }
    root.insert("modules", moduleRecords);
    root.insert("vsts", vstRecords);
    root.insert("subgraphs", subGraphRecords);
    return true;
}

bool readProjectNodes(const QJsonObject &root, std::vector<PatchbayProjectModule> &loadedModules,
                      std::vector<PatchbaySubGraphProject> &loadedSubGraphs)
{
    const auto appendModule = [&loadedModules](const QJsonObject &item, const QString &pathField,
                                               const QString &clientField) {
        PatchbayProjectModule module;
        module.modulePath = modulePathFromStorage(item.value(pathField).toString());
        if (module.modulePath.isEmpty())
            return true;
        module.index = static_cast<std::uint32_t>(item.value(QStringLiteral("index")).toInt());
        module.clientId = item.value(clientField).toString().toStdString();
        module.contextId =
            item.value(QStringLiteral("context")).toString(QStringLiteral("main")).toStdString();
        if (!readPorts(item.value(QStringLiteral("ports")).toArray(), module.ports) ||
            std::any_of(module.ports.begin(), module.ports.end(),
                        [&](const auto &port) { return port.clientId != module.clientId; }))
            return false;
        QJsonObject restored;
        if (!WinJACKNexus::Patchbay::ProjectStateCodec::restoreModuleSettings(item, restored))
            return false;
        if (item.contains(QStringLiteral("settingsBase64")) ||
            item.value(QStringLiteral("settings")).isObject())
            module.settingsJson = QJsonDocument(restored).toJson(QJsonDocument::Compact).toStdString();
        loadedModules.push_back(std::move(module));
        return true;
    };
    for (const auto &value : root.value(QStringLiteral("modules")).toArray())
    {
        if (!appendModule(value.toObject(), QStringLiteral("path"), QStringLiteral("client")))
            return false;
    }
    for (const auto &value : root.value(QStringLiteral("vsts")).toArray())
    {
        const auto item = value.toObject();
        if (item.value(QStringLiteral("modulePath")).toString().isEmpty())
            continue;
        if (!appendModule(item, QStringLiteral("modulePath"), QStringLiteral("node")))
            return false;
    }

    const auto interfaceFromJson = [](const QJsonObject &item, PatchbayInterfaceInfo &interfaceNode) {
        interfaceNode.id = item.value(QStringLiteral("id")).toString().toStdString();
        interfaceNode.portId = item.value(QStringLiteral("port")).toString().toStdString();
        interfaceNode.externalPortId = item.value(QStringLiteral("externalPort")).toString().toStdString();
        interfaceNode.type = item.value(QStringLiteral("type")).toString();
        interfaceNode.name = item.value(QStringLiteral("name")).toString();
        interfaceNode.kind = portKindFromName(item.value(QStringLiteral("kind")).toString());
        interfaceNode.direction = directionFromName(item.value(QStringLiteral("direction")).toString());
        interfaceNode.position = {item.value(QStringLiteral("x")).toDouble(),
                                  item.value(QStringLiteral("y")).toDouble()};
        return !interfaceNode.id.empty() && !interfaceNode.type.isEmpty() && !interfaceNode.name.isEmpty() &&
               interfaceNode.kind != PortKind::unknown && interfaceNode.direction != Direction::unknown;
    };
    std::unordered_set<std::string> contextIds;
    for (const auto &value : root.value(QStringLiteral("subgraphs")).toArray())
    {
        const auto item = value.toObject();
        PatchbaySubGraphProject subGraph;
        subGraph.context.id = item.value(QStringLiteral("context")).toString().toStdString();
        subGraph.context.title = item.value(QStringLiteral("title")).toString();
        subGraph.context.isSubGraph = subGraph.context.id != "main";
        if (subGraph.context.id.empty() || !contextIds.insert(subGraph.context.id).second)
            return false;
        for (const auto &nodeValue : item.value(QStringLiteral("nodes")).toArray())
        {
            const auto nodeItem = nodeValue.toObject();
            PatchbaySubGraphInfo node;
            node.id = nodeItem.value(QStringLiteral("id")).toString().toStdString();
            node.name = nodeItem.value(QStringLiteral("name")).toString();
            node.position = {nodeItem.value(QStringLiteral("x")).toDouble(),
                             nodeItem.value(QStringLiteral("y")).toDouble()};
            if (node.id.empty() || node.name.isEmpty())
                return false;
            for (const auto &interfaceValue : nodeItem.value(QStringLiteral("interfaces")).toArray())
            {
                PatchbayInterfaceInfo interfaceNode;
                if (!interfaceFromJson(interfaceValue.toObject(), interfaceNode))
                    return false;
                node.interfaces.push_back(std::move(interfaceNode));
            }
            subGraph.nodes.push_back(std::move(node));
        }
        for (const auto &interfaceValue : item.value(QStringLiteral("interfaces")).toArray())
        {
            PatchbayInterfaceInfo interfaceNode;
            if (!interfaceFromJson(interfaceValue.toObject(), interfaceNode))
                return false;
            subGraph.interfaces.push_back(std::move(interfaceNode));
        }
        for (const auto &connectionValue : item.value(QStringLiteral("connections")).toArray())
        {
            const auto connectionItem = connectionValue.toObject();
            ConnectionInfo connection;
            connection.sourcePortId = connectionItem.value(QStringLiteral("source")).toString().toStdString();
            connection.destinationPortId =
                connectionItem.value(QStringLiteral("destination")).toString().toStdString();
            connection.alive = connectionItem.value(QStringLiteral("alive")).toBool(true);
            if (connection.sourcePortId.empty() || connection.destinationPortId.empty())
                return false;
            subGraph.connections.push_back(std::move(connection));
        }
        loadedSubGraphs.push_back(std::move(subGraph));
    }
    return true;
}
