// SPDX-License-Identifier: AGPL-3.0-only
// Only accept module descriptors that are available in this host's virtual
// node library. Never pass a DLL path obtained solely from an archive to LoadLibrary.
bool resolveRackModules(Rack::Archive &archive, QString &error)
{
    if (archive.modules.empty())
        return true;
    const auto modules = scanNodeModules();
    const auto plugins = scanVstPlugins();
    for (auto &module : archive.modules)
    {
        const auto installed = std::find_if(modules.begin(), modules.end(), [&](const auto &node) {
            return (node.capabilities & WJN_NODE_MODE_VIRT) && node.index == module.index &&
                   node.modulePath.compare(module.modulePath, Qt::CaseInsensitive) == 0;
        });
        if (installed == modules.end() || isDigitalMixerModule(module.modulePath))
        {
            error = patchText("rack.archive.unavailable", "Unavailable rack device: {name}",
                              {{"name", QFileInfo(module.modulePath).fileName()}});
            return false;
        }
        module.modulePath = installed->modulePath;
        if (QFileInfo(module.modulePath).completeBaseName() != "mod_vst_host")
            continue;
        auto state = QJsonDocument::fromJson(QByteArray::fromStdString(module.settingsJson)).object();
        const auto path = QDir::fromNativeSeparators(state.value("path").toString());
        const auto bits = state.value("bits").toVariant().toInt();
        const auto plugin = std::find_if(plugins.begin(), plugins.end(), [&](const auto &item) {
            return item.bits == bits &&
                   QDir::fromNativeSeparators(item.path).compare(path, Qt::CaseInsensitive) == 0;
        });
        if (plugin == plugins.end())
        {
            error = patchText("rack.archive.unavailable", "Unavailable rack device: {name}",
                              {{"name", QFileInfo(path).fileName()}});
            return false;
        }
        state.insert("path", plugin->path);
        module.settingsJson = QJsonDocument(state).toJson(QJsonDocument::Compact).toStdString();
    }
    return true;
}

bool installRackDevices(const Rack::Archive &archive, SubGraphPortSet &root, Rack::Session *rack,
                        std::vector<std::unique_ptr<LoadedModuleNode>> &loaded, QString &error)
{
    std::vector<std::unique_ptr<LoadedModuleNode>> staged;
    for (const auto &module : archive.modules)
    {
        auto node = LoadedModuleNode::create(module.modulePath, module.index, module.settingsJson,
                                             WJN_NODE_MODE_VIRT, root.sampleRate, root.maxFrames);
        if (node)
        {
            node->setClientId(module.clientId);
            node->setContextId(module.contextId);
            node->setRackMuted(archive.layout.muted(module.contextId, module.clientId));
            Snapshot actual;
            node->appendVirtualSnapshot(actual);
            std::map<std::string, std::pair<WinJACKNexus::Patchbay::Core::PortKind,
                                            WinJACKNexus::Patchbay::Core::Direction>>
                ports;
            for (const auto &port : actual.ports)
                ports.emplace(port.id, std::pair{port.kind, port.direction});
            if (ports.size() == module.ports.size() &&
                std::all_of(module.ports.begin(), module.ports.end(), [&](const auto &port) {
                    const auto it = ports.find(port.id);
                    return it != ports.end() && it->second == std::pair{port.kind, port.direction};
                }))
            {
                staged.push_back(std::move(node));
                continue;
            }
        }
        error = patchText("rack.archive.incompatible", "Unable to restore the device or its ports: {name}",
                          {{"name", QFileInfo(module.modulePath).fileName()}});
        return false;
    }
    // Compile the imported modules and active routes in a single batch.
    // Inactive edges are retained by the canvas for the next project save.
    const auto active = root.client.isActive();
    if (active && !root.pause())
        return false;
    const auto processors = root.processors.size();
    const auto pins = root.modulePorts.size();
    const auto routes = root.routes.size();
    for (const auto &node : staged)
    {
        root.processors.push_back(node->virtualProcessor());
        const auto ports = node->virtualPorts();
        root.modulePorts.insert(root.modulePorts.end(), ports.begin(), ports.end());
    }
    for (const auto &graph : archive.graphs)
        for (const auto &edge : graph.connections)
            if (edge.alive)
                root.routes.push_back(edge);
    if (!root.rebuild() || !root.resume(active))
    {
        root.processors.resize(processors);
        root.modulePorts.resize(pins);
        root.routes.resize(routes);
        if (!root.rebuild() || !root.resume(active))
            error = patchText("rack.archive.rollback",
                              "Could not reactivate the original rack. Check the audio service.");
        return false;
    }
    for (auto &node : staged)
    {
        node->bindSplitterHost(rack);
        loaded.push_back(std::move(node));
    }
    return true;
}
