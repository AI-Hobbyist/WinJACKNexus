// SPDX-License-Identifier: AGPL-3.0-only
// Only normalize legacy project records, before any session state is published.
// An ID with distinct owners cannot be resolved by taking the first record.
QJsonArray recoverLegacyIdentities(QJsonObject &root)
{
    using Key = QPair<QString, QString>;
    QJsonArray skipped;
    QSet<QString> excludedGraphs;
    QSet<Key> excludedClients, excludedPorts;
    auto context = [](const QJsonObject &item) { return item.value("context").toString("main"); };
    auto note = [&](const QString &graph, const QString &id) {
        skipped.append(QJsonObject{{"context", graph}, {"id", id}});
    };
    auto excluded = [&](QString graph) {
        while (!graph.isEmpty())
        {
            if (excludedGraphs.contains(graph))
                return true;
            const auto pos = graph.lastIndexOf('/');
            if (pos < 0)
                break;
            graph.truncate(pos);
        }
        return false;
    };
    auto blockPort = [&](const QString &graph, const QJsonObject &item) {
        for (const auto &field : {"id", "port", "externalPort"})
        {
            const auto id = item.value(field).toString();
            if (!id.isEmpty())
                excludedPorts.insert({graph, id});
        }
    };
    // Equal records are safe to coalesce. Keep distinct records until all
    // references to both sides of the conflict have been collected.
    auto scan = [&](const QJsonArray &items, const QString &field, auto conflict) {
        QMap<QString, QJsonValue> first;
        QJsonArray result;
        for (const auto &value : items)
        {
            const auto id = value.toObject().value(field).toString();
            if (!id.isEmpty() && first.contains(id))
            {
                if (first.value(id) == value)
                    continue;
                conflict(id);
            }
            first.insert(id, value);
            result.append(value);
        }
        return result;
    };
    auto graphs = scan(root.value("subgraphs").toArray(), "context", [&](const QString &id) {
        if (id != "main")
            excludedGraphs.insert(id);
    });
    QSet<Key> badInterfaces;
    auto interfaces = [&](const QString &graph, const QJsonObject &owner) {
        return scan(owner.value("interfaces").toArray(), "id",
                    [&](const QString &id) { badInterfaces.insert({graph, id}); });
    };
    for (qsizetype i = 0; i < graphs.size(); ++i)
    {
        auto graph = graphs.at(i).toObject();
        const auto path = context(graph);
        auto nodes = scan(graph.value("nodes").toArray(), "id",
                          [&](const QString &id) { excludedGraphs.insert(path + "/" + id); });
        for (qsizetype j = 0; j < nodes.size(); ++j)
        {
            auto node = nodes.at(j).toObject();
            const auto id = node.value("id").toString();
            const auto child = path + "/" + id;
            if (id.contains('/'))
                excludedGraphs.insert(child);
            node.insert("interfaces", interfaces(child, node));
            nodes.replace(j, node);
        }
        graph.insert("nodes", nodes);
        graph.insert("interfaces", interfaces(path, graph));
        graphs.replace(i, graph);
    }
    auto filterInterfaces = [&](QJsonObject &owner, const QString &path, const QString &parent) {
        QJsonArray kept;
        for (const auto &value : owner.value("interfaces").toArray())
        {
            const auto item = value.toObject();
            const auto id = item.value("id").toString();
            if (excluded(path) || badInterfaces.contains({path, id}))
            {
                blockPort(path, item);
                blockPort(parent, item);
                note(path, id);
            }
            else
                kept.append(value);
        }
        owner.insert("interfaces", kept);
    };
    QJsonArray keptGraphs;
    for (const auto &value : graphs)
    {
        auto graph = value.toObject();
        const auto path = context(graph);
        filterInterfaces(graph, path, path.section('/', 0, -2));
        if (excluded(path))
        {
            note(path, "subgraph");
            continue;
        }
        QJsonArray nodes;
        for (const auto &entry : graph.value("nodes").toArray())
        {
            auto node = entry.toObject();
            const auto id = node.value("id").toString();
            const auto child = path + "/" + id;
            filterInterfaces(node, child, path);
            if (excluded(child))
                note(path, id);
            else
                nodes.append(node);
        }
        graph.insert("nodes", nodes);
        keptGraphs.append(graph);
    }

    // modules.client and vsts.node share the same client namespace.
    QMap<Key, QJsonObject> first;
    for (const auto &field : {"modules", "vsts"})
    {
        QJsonArray records;
        const bool vst = QString::fromLatin1(field) == "vsts";
        for (const auto &value : root.value(field).toArray())
        {
            const auto item = value.toObject();
            const auto id = item.value(vst ? "node" : "client").toString();
            const Key key{context(item), id};
            if (!id.isEmpty() && (!vst || !item.value("modulePath").toString().isEmpty()))
            {
                if (first.contains(key))
                {
                    if (first.value(key) == item)
                        continue;
                    excludedClients.insert(key);
                }
                first.insert(key, item);
            }
            records.append(value);
        }
        root.insert(field, records);
    }
    for (const auto &field : {"modules", "vsts", "clients", "ports"})
    {
        const QString section = QString::fromLatin1(field);
        QJsonArray kept;
        for (const auto &value : root.value(field).toArray())
        {
            const auto item = value.toObject();
            const auto id = item.value(section == "vsts"      ? "node"
                                       : section == "clients" ? "id"
                                                              : "client")
                                .toString();
            const auto path = context(item);
            if (excluded(path) || excludedClients.contains({path, id}))
            {
                note(path, id);
                if (section == "ports")
                    blockPort(path, item);
                for (const auto &port : item.value("ports").toArray())
                    blockPort(path, port.toObject());
            }
            else
                kept.append(value);
        }
        root.insert(field, kept);
    }
    if (!skipped.isEmpty())
    {
        auto prune = [&](QJsonObject &owner, const QString &path) {
            auto blocked = [&](const QString &pin) {
                const auto prefix = pin.section(':', 0, 0);
                return excludedClients.contains({path, prefix}) || excludedPorts.contains({path, pin}) ||
                       excludedPorts.contains({path, prefix});
            };
            QJsonArray kept;
            for (const auto &value : owner.value("connections").toArray())
            {
                const auto edge = value.toObject();
                const auto source = edge.value("source").toString();
                const auto target = edge.value("destination").toString();
                if (blocked(source) || blocked(target))
                    note(path, source + " → " + target);
                else
                    kept.append(value);
            }
            owner.insert("connections", kept);
        };
        prune(root, "main");
        for (qsizetype i = 0; i < keptGraphs.size(); ++i)
        {
            auto graph = keptGraphs.at(i).toObject();
            prune(graph, context(graph));
            keptGraphs.replace(i, graph);
        }
    }
    root.insert("subgraphs", keptGraphs);
    return skipped;
}
