// SPDX-License-Identifier: AGPL-3.0-only
    // GUI-thread edit path shared by the mounted and detached panels.
    rack->request = [rackNode, rack, canvas, subGraphCanvases, subGraphPorts,
                     refreshJackGraph](const std::string &context, const std::string &client,
                                       const QJsonObject &data) -> QJsonObject {
        using namespace WinJACKNexus::Common;
        auto *node = rackNode(context, client);
        if (!node)
            return {};
        const auto op = data.value("op").toString();
        if (op != "links" && !(op == "set" && data.contains("config")))
        {
            const auto reply = node->rackRequest(data);
            if ((op == "mix.set" || op == "set") && reply.value("ok").toBool())
                canvas->markProjectDirty();
            return reply;
        }
        const auto current =
            readSplitterSettings(node->rackRequest({{"op", "state"}}).value("config").toObject());
        if (!current)
            return {};
        auto *owner = canvas;
        if (node->isVirtual())
        {
            const auto found = subGraphCanvases->find(context);
            if (found == subGraphCanvases->end() || found->second.isNull())
                return {};
            owner = found->second.data();
        }
        auto identity = [&](const SplitterConfig::Port &port) {
            return client + ":" + (node->isVirtual() ? "port-" + std::to_string(port.id) : port.name);
        };
        if (op == "links")
        {
            QJsonArray peers;
            const auto id = uint32_t(data.value("id").toInt());
            const auto edges =
                node->isVirtual() ? owner->savedLogicalConnections() : owner->snapshot().connections;
            for (const auto &port : current->ports())
                if (port.id == id)
                {
                    const auto key = identity(port);
                    for (const auto &edge : edges)
                    {
                        if (edge.sourcePortId == key || edge.destinationPortId == key)
                            peers.append(
                                QString::fromStdString(edge.sourcePortId + " → " + edge.destinationPortId));
                    }
                }
            return {{"peers", peers}};
        }
        const auto next = readSplitterSettings(data.value("config").toObject());
        if (!next || next->sum != current->sum || next->midi != current->midi)
            return {};
        const bool structural = !current->samePorts(*next);
        std::unordered_set<std::string> removed;
        if (structural)
        {
            for (const auto &port : current->ports())
                removed.insert(identity(port));
            for (const auto &port : next->ports())
                removed.erase(identity(port));
        }
        QJsonObject result;
        if (structural && node->isVirtual())
        {
            const auto entry = subGraphPorts->find(rootSubGraphContext(context));
            if (entry == subGraphPorts->end() || !entry->second)
                return {};
            auto &root = *entry->second;
            const bool active = root.client.isActive();
            const auto previousPorts = root.modulePorts;
            const auto previousRoutes = root.routes;
            if (!root.pause())
                return {};
            result = node->rackRequest(data);
            if (result.value("ok").toBool())
            {
                const auto ports = node->virtualPorts();
                std::erase_if(root.modulePorts, [&](const auto &port) { return port.owner == client; });
                root.modulePorts.insert(root.modulePorts.end(), ports.begin(), ports.end());
                std::erase_if(root.routes, [&](const auto &edge) {
                    return removed.contains(edge.sourcePortId) || removed.contains(edge.destinationPortId);
                });
                if (ports.empty() || !root.rebuild() || !root.resume(active))
                    result.insert("ok", false);
            }
            if (!result.value("ok").toBool())
            {
                const auto restored =
                    node->rackRequest({{"op", "set"}, {"config", splitterSettings(*current)}});
                root.modulePorts = previousPorts;
                root.routes = previousRoutes;
                if (!restored.value("ok").toBool() || !root.rebuild() || !root.resume(active))
                {
                    root.clockReady.store(false);
                    QJsonArray failures;
                    for (const auto &edge : root.suspendedConnections)
                        failures.append(QString::fromStdString(edge.source + " → " + edge.destination));
                    result.insert("failed", failures);
                    qWarning() << "Splitter topology rollback failed" << QString::fromStdString(client)
                               << failures;
                }
                return result;
            }
        }
        else
            result = node->rackRequest(data);
        if (result.value("ok").toBool())
        {
            owner->forgetRemovedPorts(removed);
            owner->markProjectDirty();
            canvas->markProjectDirty();
            if (structural)
                refreshJackGraph();
            rack->invalidate();
        }
        return result;
    };
