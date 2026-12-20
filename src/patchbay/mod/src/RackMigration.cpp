// SPDX-License-Identifier: AGPL-3.0-only
#include <mod_patchbay/RackMigration.hpp>
#include <mod_patchbay/RackText.hpp>
#include <WinJACKNexus/Common/SplitterState.hpp>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <algorithm>
#include <map>
#include <set>

namespace WinJACKNexus::Patchbay::Rack
{
namespace
{
using Id = std::string;
using Kind = Core::PortKind;
using Direction = Core::Direction;
using Edge = Core::ConnectionInfo;
using Edges = std::vector<Edge>;
using Module = PatchbayProjectModule;
using Config = Common::SplitterConfig;

QString text(const Id &id)
{
    return QString::fromStdString(id);
}

QString splitterName(bool midi, bool sum)
{
    return midi ? (sum ? "mod_midi_sum" : "mod_midi_splitter")
                : (sum ? "mod_signal_sum" : "mod_signal_splitter");
}

bool splitter(const QString &name)
{
    return name == "mod_signal_splitter" || name == "mod_signal_sum" || name == "mod_midi_splitter" ||
           name == "mod_midi_sum";
}

// An older project may have saved only the module and its graph edges.
// Use known homogeneous module contracts. A mixed-format node with no
// declared port layout needs evidence from the connected side.
Kind knownKind(const QString &name, Direction direction)
{
    if (name == "mod_midi_spilit" || name == "mod_midi_matrix" || name == "mod_midi_sum" ||
        name == "mod_midi_splitter" || name == "wjn_signal_switch_midi")
        return Kind::midi;
    if (name == "mod_vst_host")
        return direction == Direction::output ? Kind::audio : Kind::unknown;
    static const std::set<QString> audio{"mod_gate",
                                         "mod_compressor",
                                         "mod_limiter",
                                         "mod_reverb",
                                         "mod_parametric_eq",
                                         "mod_graphic_eq",
                                         "mod_delay",
                                         "mod_deesser",
                                         "mod_signal_splitter",
                                         "mod_signal_sum",
                                         "mod_classic_mixer_8",
                                         "mod_classic_mixer_16",
                                         "mod_classic_mixer_24"};
    if (audio.contains(name) || name.startsWith("wjn_signal_switch_"))
        return Kind::audio;
    return Kind::unknown;
}

struct Port
{
    Kind kind = Kind::unknown;
    Direction direction = Direction::unknown;
    Id owner;
};

struct Graph
{
    Id context;
    Edges *edges{};
    std::map<Id, Port> ports;
    std::map<Id, Id> aliases;
    std::map<Id, QString> types;
    std::set<Id> junctions;
    Id canonical(const Id &name) const
    {
        const auto found = aliases.find(name);
        return found == aliases.end() ? name : found->second;
    }

    void boundary(const PatchbayInterfaceInfo &port, bool internal)
    {
        const auto stable = port.id + ":port";
        const auto real = context == "main" && !port.externalPortId.empty() ? port.externalPortId : stable;
        for (const auto *name : {&stable, &port.portId, &port.externalPortId})
            if (!name->empty())
                aliases[*name] = real;
        const auto direction = internal                             ? port.direction
                               : port.direction == Direction::input ? Direction::output
                                                                    : Direction::input;
        ports[real] = {port.kind, direction, real};
        junctions.insert(real);
    }

    bool observe(const Id &name, Direction direction)
    {
        auto &port = ports[name];
        if (port.direction != Direction::unknown && port.direction != direction)
            return false;
        port.direction = direction;
        if (port.owner.empty())
        {
            const auto marker = name.rfind(":port-");
            port.owner = name.substr(0, marker == Id::npos ? name.find(':') : marker);
        }
        if (port.kind == Kind::unknown)
        {
            const auto type = types.find(port.owner);
            if (type != types.end())
                port.kind = knownKind(type->second, direction);
        }
        return true;
    }
};

struct Generated
{
    Id aggregate;
    std::vector<Id> branches;
};

struct Conversion
{
    Core::Snapshot &main;
    std::vector<Module> &modules;
    QString &error;
    std::set<Id> reserved;
    int serial{};
    QJsonArray nodes;
    QJsonArray changes;
    std::set<Id> changedRoots;

    bool reject(const Graph &graph, const Id &endpoint, const QString &why)
    {
        error = text(graph.context) + " / " + text(endpoint) + "\n" + why;
        return false;
    }

    bool makeDevice(Graph &graph, const Id &endpoint, Kind kind, bool sum, int count, Generated &result)
    {
        Config config;
        config.midi = kind == Kind::midi;
        config.sum = sum;
        config.channels = 1;
        if (!config.resize(count) || !config.valid() || config.inputs() + config.outputs() > Config::maxPorts)
            return reject(graph, endpoint,
                          rackText("rack.migrate.capacity", "Splitter port capacity exceeded."));
        const auto name = splitterName(config.midi, sum);
        Module module;
        module.modulePath =
            QDir(QCoreApplication::applicationDirPath()).filePath("nodes/signal_splitter/" + name + ".dll");
        if (!QFileInfo(module.modulePath).isFile())
            return reject(graph, endpoint,
                          rackText("rack.migrate.missing", "Splitter module unavailable.") + " " + name);
        module.contextId = graph.context;
        do
        {
            module.clientId = Id(config.midi ? "WJN-MIDI-" : "WJN-Audio-") + (sum ? "Sum-" : "Split-") +
                              std::to_string(++serial);
        } while (!reserved.insert(module.clientId).second);
        auto state = Common::splitterSettings(config);
        state.insert("clientName", text(module.clientId));
        module.settingsJson = QJsonDocument(state).toJson(QJsonDocument::Compact).toStdString();
        const bool jack = graph.context == "main";
        for (const auto &port : config.ports())
        {
            Core::PortInfo item;
            item.id = module.clientId + ":" + (jack ? port.name : "port-" + std::to_string(port.id));
            item.name = port.name;
            item.kind = kind;
            item.clientId = module.clientId;
            item.direction = port.output ? Direction::output : Direction::input;
            item.ordinal = static_cast<uint32_t>(module.ports.size());
            if (!graph.ports.emplace(item.id, Port{kind, item.direction, module.clientId}).second)
                return reject(graph, item.id,
                              rackText("rack.migrate.identity", "Conflicting node or port identity."));
            if (port.branch < 0)
                result.aggregate = item.id;
            else
                result.branches.push_back(item.id);
            module.ports.push_back(std::move(item));
        }
        if (jack)
        {
            Core::ClientInfo client;
            client.id = client.name = module.clientId;
            client.x = (serial % 4) * 295.0;
            client.y = 280.0 + (serial / 4) * 950.0;
            main.clients.push_back(client);
            main.ports.insert(main.ports.end(), module.ports.begin(), module.ports.end());
        }
        nodes.append(QJsonObject{{"context", text(graph.context)},
                                 {"node", text(module.clientId)},
                                 {"endpoint", text(endpoint)},
                                 {"type", state.value("type")},
                                 {"groups", count}});
        modules.push_back(std::move(module));
        return true;
    }

    // Split chains reserve the last output for the next device. For a merge,
    // the accumulated result feeds input one of the next device, preserving
    // the original summation order as well as equal-frame MIDI event order.
    bool branch(Graph &graph, const Id &key, std::vector<size_t> indices, bool sum, Edges &patched,
                Edges &trunks, std::map<Id, Id> &through)
    {
        const auto kind = graph.ports.at(key).kind;
        if (kind != Kind::audio && kind != Kind::midi)
            return reject(graph, key, rackText("rack.migrate.type", "Cannot determine audio or MIDI type."));
        if (!sum)
            std::stable_sort(indices.begin(), indices.end(), [&](size_t a, size_t b) {
                return graph.edges->at(a).destinationPortId < graph.edges->at(b).destinationPortId;
            });
        const bool active =
            std::any_of(indices.begin(), indices.end(), [&](size_t i) { return patched[i].alive; });
        Id link = key;
        size_t cursor = 0;
        while (cursor < indices.size())
        {
            const int carry = sum && cursor != 0 ? 1 : 0;
            const auto remaining = indices.size() - cursor;
            const bool more = remaining + carry > Config::maxGroups;
            const auto count = more ? Config::maxGroups : static_cast<int>(remaining) + carry;
            Generated device;
            if (!makeDevice(graph, key, kind, sum, count, device))
                return false;
            for (const auto &port : device.branches)
                through.emplace(port, device.aggregate);
            if (!sum)
                trunks.push_back({link, device.aggregate, active});
            else if (carry)
                trunks.push_back({link, device.branches.front(), active});
            const int used = count - (!sum && more ? 1 : 0);
            for (int j = carry; j < used; ++j)
            {
                auto &edge = patched[indices[cursor++]];
                (sum ? edge.destinationPortId : edge.sourcePortId) = device.branches[j];
            }
            link = sum ? device.aggregate : device.branches.back();
        }
        if (sum)
            trunks.push_back({link, key, active});
        return true;
    }

    bool convert(Graph &graph, int version)
    {
        auto &edges = *graph.edges;
        std::map<std::pair<Id, Id>, size_t> unique;
        Edges original;
        std::map<Id, std::vector<size_t>> outputs, inputs;
        for (auto &edge : edges)
        {
            const auto source = graph.canonical(edge.sourcePortId);
            const auto target = graph.canonical(edge.destinationPortId);
            const auto [entry, added] = unique.emplace(std::pair{source, target}, original.size());
            if (!added)
            {
                auto &prior = original[entry->second];
                prior.alive = prior.alive || edge.alive;
                continue;
            }
            if (!graph.observe(source, Direction::output) || !graph.observe(target, Direction::input))
                return reject(graph, source + " → " + target,
                              rackText("rack.migrate.direction", "Invalid port direction."));
            outputs[source].push_back(original.size());
            inputs[target].push_back(original.size());
            original.push_back({source, target, edge.alive});
        }
        edges = std::move(original);
        const auto conflict = [](const auto &index) {
            return std::any_of(index.begin(), index.end(),
                               [](const auto &item) { return item.second.size() > 1; });
        };
        if (!conflict(outputs) && !conflict(inputs))
            return true;
        if (version >= 3)
            return reject(graph, {},
                          rackText("rack.migrate.occupied",
                                   "A converted project still contains multiply connected ports."));

        // Propagate a known signal kind across the connected component, never
        // between unrelated pins of a processor.
        std::vector<Id> known;
        for (const auto &[name, port] : graph.ports)
            if (port.kind != Kind::unknown)
                known.push_back(name);
        for (size_t cursor = 0; cursor < known.size(); ++cursor)
        {
            const auto port = graph.ports.at(known[cursor]);
            const bool out = port.direction == Direction::output;
            const auto &index = out ? outputs : inputs;
            const auto found = index.find(known[cursor]);
            if (found == index.end())
                continue;
            for (size_t i : found->second)
            {
                const auto &next = out ? edges[i].destinationPortId : edges[i].sourcePortId;
                auto &peer = graph.ports.at(next);
                if (peer.kind == Kind::unknown)
                {
                    peer.kind = port.kind;
                    known.push_back(next);
                }
                else if (peer.kind != port.kind)
                    return reject(graph, known[cursor] + " → " + next,
                                  rackText("rack.migrate.mismatch", "Conflicting signal types."));
            }
        }
        auto patched = edges;
        Edges trunks;
        std::map<Id, Id> through;
        for (const auto &[source, indices] : outputs)
            if (indices.size() > 1 && !branch(graph, source, indices, false, patched, trunks, through))
                return false;
        for (const auto &[target, indices] : inputs)
            if (indices.size() > 1 && !branch(graph, target, indices, true, patched, trunks, through))
                return false;

        // Prove each replacement leads back to the two original endpoints.
        // Each generated port is used exactly once. No branch can introduce
        // an additional destination or a hidden feedback path.
        std::map<Id, Id> forward, backward;
        const auto wire = [&](const Edge &e) {
            return forward.emplace(e.sourcePortId, e.destinationPortId).second &&
                   backward.emplace(e.destinationPortId, e.sourcePortId).second;
        };
        const auto invalid = rackText("rack.migrate.route", "Unable to preserve the original signal path.");
        for (const auto &edge : trunks)
            if (!wire(edge))
                return reject(graph, edge.sourcePortId, invalid);
        for (const auto &edge : patched)
            if (!wire(edge))
                return reject(graph, edge.sourcePortId, invalid);
        const auto walk = [&](Id current, const std::map<Id, Id> &paths) {
            for (size_t steps = 0; steps <= trunks.size(); ++steps)
            {
                const auto opposite = through.find(current);
                if (opposite == through.end())
                    return current;
                const auto next = paths.find(opposite->second);
                if (next == paths.end())
                    break;
                current = next->second;
            }
            return Id{};
        };
        for (size_t i = 0; i < edges.size(); ++i)
        {
            const auto &before = edges[i];
            const auto &after = patched[i];
            if (walk(after.sourcePortId, backward) != before.sourcePortId ||
                walk(after.destinationPortId, forward) != before.destinationPortId ||
                before.alive != after.alive)
                return reject(graph, before.sourcePortId + " → " + before.destinationPortId, invalid);
            if (before.sourcePortId != after.sourcePortId ||
                before.destinationPortId != after.destinationPortId)
                changes.append(QJsonObject{{"context", text(graph.context)},
                                           {"from", text(before.sourcePortId)},
                                           {"to", text(before.destinationPortId)},
                                           {"source", text(after.sourcePortId)},
                                           {"destination", text(after.destinationPortId)},
                                           {"alive", after.alive}});
        }
        patched.insert(patched.end(), trunks.begin(), trunks.end());
        edges = std::move(patched);
        if (graph.context != "main")
            changedRoots.emplace(graph.context.substr(0, graph.context.find('/', 5)));
        return true;
    }

    bool validateSchedule(const std::map<Id, Graph> &all)
    {
        // All virtual canvases below one root compile into one schedule.
        // Treat a paired EXT/internal jack as the same junction on both sides.
        for (const auto &root : changedRoots)
        {
            std::map<Id, std::vector<Id>> outgoing;
            std::map<Id, size_t> incoming;
            for (const auto &[context, graph] : all)
            {
                if (context != root && !context.starts_with(root + "/"))
                    continue;
                const auto owner = [&](const Id &port) {
                    return graph.junctions.contains(port) ? port : context + "|" + graph.ports.at(port).owner;
                };
                for (const auto &edge : *graph.edges)
                {
                    if (!edge.alive)
                        continue;
                    const auto source = owner(edge.sourcePortId);
                    const auto target = owner(edge.destinationPortId);
                    outgoing[source].push_back(target);
                    incoming.try_emplace(source, 0);
                    ++incoming[target];
                }
            }
            std::vector<Id> ready;
            for (const auto &[id, count] : incoming)
                if (!count)
                    ready.push_back(id);
            for (size_t i = 0; i < ready.size(); ++i)
                for (const auto &other : outgoing[ready[i]])
                    if (!--incoming[other])
                        ready.push_back(other);
            if (ready.size() != incoming.size())
            {
                const auto start =
                    std::find_if(incoming.begin(), incoming.end(), [](const auto &it) { return it.second; });
                return reject(all.at(root), start->first,
                              rackText("rack.migrate.cycle", "A zero-latency feedback loop was found."));
            }
        }
        return true;
    }
};
}

bool requiresSplitters(const std::vector<PatchbayProjectModule> &modules)
{
    return std::any_of(modules.begin(), modules.end(), [](const auto &module) {
        return splitter(QFileInfo(module.modulePath).completeBaseName());
    });
}

bool prepareProject(int version, Core::Snapshot &main, std::vector<PatchbayProjectModule> &modules,
                    std::vector<PatchbaySubGraphProject> &graphs, QJsonObject &report, QString &error)
{
    Conversion conversion{main, modules, error};
    std::map<Id, Graph> all;
    auto &root = all["main"];
    root.context = "main";
    root.edges = &main.connections;
    for (const auto &client : main.clients)
        conversion.reserved.insert(client.id);
    for (const auto &port : main.ports)
    {
        root.ports[port.id] = {port.kind, port.direction, port.clientId};
        conversion.reserved.insert(port.clientId);
    }
    const auto badGraph = rackText("rack.migrate.graph", "Missing or inconsistent subgraph.");
    const auto duplicate = rackText("rack.migrate.identity", "Conflicting node or port identity.");
    std::map<Id, PatchbaySubGraphProject *> projects;
    for (auto &project : graphs)
    {
        const auto &id = project.context.id;
        projects.emplace(id, &project);
        auto &graph = all[id];
        graph.context = id;
        if (id == "main")
        {
            main.connections.insert(main.connections.end(), project.connections.begin(),
                                    project.connections.end());
            project.connections.clear();
        }
        else
            graph.edges = &project.connections;
        std::set<Id> names;
        for (const auto &node : project.nodes)
            if (node.id.find('/') != Id::npos || !names.insert(node.id).second)
                return conversion.reject(graph, node.id, duplicate);
    }
    for (const auto &[id, project] : projects)
    {
        if (id == "main")
            continue;
        const auto delimiter = id.rfind('/');
        const auto parentId = id.substr(0, delimiter);
        const auto parent = projects.find(parentId);
        if (delimiter == Id::npos || !id.starts_with("main/") || parent == projects.end())
            return conversion.reject(root, id, badGraph);
        const auto &children = parent->second->nodes;
        const auto child = std::find_if(children.begin(), children.end(), [&](const auto &item) {
            return item.id == id.substr(delimiter + 1);
        });
        if (child == children.end())
            return conversion.reject(root, id, badGraph);
        auto &graph = all.at(id);
        auto &owner = all.at(parentId);
        std::set<Id> seen;
        for (const auto &port : child->interfaces)
            owner.boundary(port, false);
        for (const auto &port : project->interfaces)
        {
            if (!seen.insert(port.id).second)
                return conversion.reject(graph, port.id, duplicate);
            graph.boundary(port, true);
            owner.boundary(port, false);
        }
    }
    for (const auto &module : modules)
    {
        auto graph = all.find(module.contextId);
        if (graph == all.end())
            return conversion.reject(root, module.contextId, badGraph);
        const auto type = QFileInfo(module.modulePath).completeBaseName();
        if (!module.clientId.empty())
        {
            if (!graph->second.types.emplace(module.clientId, type).second)
                return conversion.reject(graph->second, module.clientId, duplicate);
            conversion.reserved.insert(module.clientId);
        }
        for (const auto &port : module.ports)
            graph->second.ports[port.id] = {port.kind, port.direction, port.clientId};
        if (splitter(type))
        {
            const auto data =
                QJsonDocument::fromJson(QByteArray::fromStdString(module.settingsJson)).object();
            const auto config = Common::readSplitterSettings(data);
            if (!config || splitterName(config->midi, config->sum) != type)
                return conversion.reject(graph->second, module.clientId,
                                         rackText("rack.migrate.invalid", "Invalid splitter configuration."));
        }
    }
    for (auto &[id, graph] : all)
        if (!conversion.convert(graph, version))
            return false;
    if (!conversion.validateSchedule(all))
        return false;
    if (!conversion.nodes.isEmpty())
        report = {{"schema", 1},
                  {"sourceVersion", version},
                  {"nodes", conversion.nodes},
                  {"routes", conversion.changes}};
    return true;
}
}
