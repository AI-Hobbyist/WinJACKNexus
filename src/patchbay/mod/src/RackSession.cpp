// SPDX-License-Identifier: AGPL-3.0-only
#include <mod_patchbay/RackSession.hpp>
#include <mod_patchbay/RackText.hpp>
#include <WinJACKNexus/Common/DigitalMixerProcessor.hpp>
#include <WinJACKNexus/UI/ApplicationSettings.hpp>
#include <QtCore/qt_windows.h>

#include <algorithm>
#include <cmath>
#include <limits>

namespace WinJACKNexus::Patchbay::Rack
{
Session::Session(PatchbayCanvas *main, std::shared_ptr<Canvases> children, QObject *parent)
    : QObject(parent), main_(main), children_(std::move(children))
{
    time_.start();
    loadHistory();
    watch(main);
    for (const auto &[id, child] : *children_)
        watch(child);
}

const std::deque<LoadSample> &Session::loadHistory()
{
    // Driven by the rack's normal UI frames, shared by every open cabinet.
    const auto now = time_.elapsed();
    if (!loadHistory_.empty() && now - loadHistory_.back().timeMs < 1000)
        return loadHistory_;
    while (!loadHistory_.empty() && now - loadHistory_.front().timeMs >= 60000)
        loadHistory_.pop_front();

    LoadSample sample{now};
    FILETIME idle{}, kernel{}, user{};
    if (GetSystemTimes(&idle, &kernel, &user))
    {
        const auto ticks = [](FILETIME value) {
            return (uint64_t(value.dwHighDateTime) << 32) | value.dwLowDateTime;
        };
        const auto total = ticks(kernel) + ticks(user);
        const auto sleeping = ticks(idle);
        if (lastTotal_ && total > lastTotal_ && sleeping >= lastIdle_)
        {
            // Kernel time already includes time spent idle.
            const double busy = 1.0 - double(sleeping - lastIdle_) / double(total - lastTotal_);
            sample.percent[0] = float(100.0 * std::clamp(busy, 0.0, 1.0));
        }
        lastTotal_ = total;
        lastIdle_ = sleeping;
    }
    MEMORYSTATUSEX memory{sizeof(memory)};
    if (GlobalMemoryStatusEx(&memory) && memory.ullTotalPhys)
        sample.percent[1] = float(100.0 * (1.0 - double(memory.ullAvailPhys) / double(memory.ullTotalPhys)));
    if (readDspLoad)
        sample.percent[2] = readDspLoad();
    loadHistory_.push_back(sample);
    return loadHistory_;
}

const Session::Reading *Session::reading(const Id &context, const Id &port,
                                         std::span<const Socket *const> group)
{
    if (!readPeak)
        return nullptr;
    auto &sample = readings_[{{context, port}, !group.empty()}];
    const auto now = time_.elapsed();
    // One destructive peak read per display frame. A rear fan, a channel meter
    // and a grouped meter can all see the same block, even in different windows.
    const int interval = 1000 / UI::ApplicationSettings::instance().frameRate();
    if (sample.lastUpdate < 0 || now - sample.lastUpdate >= interval)
    {
        float peak = -1.0f;
        qint64 blockTime = now;
        if (group.empty())
            peak = readPeak(context, port);
        else
        {
            // Meter, fan and supply updates are not necessarily on the same
            // tick. A grouped sample keeps the original block timestamp.
            groupPeaks_.clear();
            blockTime = -1;
            for (const auto *socket : group)
            {
                if (!socket->online)
                    continue;
                const auto *channel = reading(context, socket->meterPort);
                if (!channel || channel->latestPeak < 0)
                    continue;
                groupPeaks_.push_back(channel->latestPeak);
                blockTime = std::max(blockTime, channel->lastBlock);
            }
            if (!groupPeaks_.empty())
                peak = Common::MixerLevelSnapshot::combinedPeak(groupPeaks_);
        }
        if (peak >= 0.0f)
        {
            sample.latestPeak = peak;
            sample.lastBlock = blockTime;
            if (peak > 0.0f)
            {
                sample.activityUntil = blockTime + 140;
                sample.heldPeak = peak;
            }
        }
        // No new block is distinct from an actual zero. Both windows keep
        // the last measured value until the source publishes again or its
        // original 500 ms data deadline below expires.
        const double elapsed = sample.lastUpdate < 0 ? 1.0 / UI::ApplicationSettings::instance().frameRate()
                                                     : (now - sample.lastUpdate) / 1000.0;
        const double db =
            sample.latestPeak > 0.0f ? std::clamp(20.0 * std::log10(sample.latestPeak), -72.0, 12.0) : -72.0;
        sample.meter.advance(db, elapsed, 1.0);
        sample.active = now < sample.activityUntil;
        sample.lastUpdate = now;
    }
    return sample.lastBlock >= 0 && now - sample.lastBlock <= 500 ? &sample : nullptr;
}

double Session::signalStrength(const Id &context, const Device &device, bool midi)
{
    double strength = 0;
    groupPeaks_.clear();
    for (const auto &socket : device.sockets)
    {
        // Rack I/O stores two sockets for one signal. Read the internal side only.
        if (!socket.online || socket.key.context != context ||
            (!midi && socket.kind != Core::PortKind::audio))
            continue;
        const auto *sample =
            reading(device.childContext.empty() ? context : device.childContext, socket.meterPort);
        if (!sample)
            continue;
        if (midi)
        {
            if (sample->active)
                strength = std::max(strength, 0.1 + 0.9 * sample->heldPeak);
        }
        else if (sample->latestPeak >= 0)
            groupPeaks_.push_back(sample->latestPeak);
    }
    if (!midi)
        strength = Common::MixerLevelSnapshot::combinedPeak(groupPeaks_);
    return std::clamp(strength, 0.0, 1.0);
}

// This is a DC nameplate simulation, not a hardware power measurement.
// One estimate per device, shared between all visible rack windows.
int Session::estimatedCurrent(const Id &context, const Device &device, const QString &worker)
{
    auto &value = supply_[{context, device.id}];
    const auto now = time_.elapsed();
    if (value.worker != worker)
    {
        value = {};
        value.worker = worker;
    }
    const auto channels = std::count_if(device.sockets.begin(), device.sockets.end(), [&](const Socket &s) {
        return s.key.context == context && s.kind == Core::PortKind::audio;
    });
    // Sample at the UI cadence even for stationary fans and short MIDI events.
    const auto &settings = UI::ApplicationSettings::instance();
    const auto elapsed = now - value.lastSignal;
    if (value.lastSignal >= 0 && elapsed < 500 / settings.frameRate())
        return value.milliamps;
    const bool reset = value.lastSignal < 0 || elapsed > 250;
    if (reset)
        value.signal = {};
    value.lastSignal = now;
    const double amplitude = value.signal.advance(
        reset ? 1000 / settings.frameRate() : int(elapsed), qRound(settings.rackFanWindowSeconds() * 1000),
        signalStrength(context, device, !channels), !channels);
    if (now < value.nextDisplay)
        return value.milliamps;
    value.nextDisplay = now + 200;
    if (!worker.isEmpty() && request && now >= value.nextSample)
    {
        value.nextSample = now + 1000;
        const auto sample = request(context, device.id, {{"op", "resources"}, {"generation", worker}});
        value.processLoad = 0;
        if (sample.value("ok").toBool() && sample.value("generation").toString() == worker)
        {
            const auto elapsed = sample.value("elapsedMs").toDouble();
            const auto cpu = sample.value("cpuMs").toDouble();
            if (value.elapsedMs > 0 && elapsed > value.elapsedMs)
                value.processLoad = std::clamp((cpu - value.cpuMs) / (elapsed - value.elapsedMs), 0.0, 2.0);
            value.processLoad += std::clamp(sample.value("workingSetMiB").toDouble() / 512.0, 0.0, 2.0);
            value.elapsedMs = elapsed;
            value.cpuMs = cpu;
        }
    }

    const auto &type = device.plugin;
    double work = 0.5;
    if (type == "mod_vst_host")
        work = 2.2 + value.processLoad;
    else if (type.startsWith("native/"))
        work = type.endsWith("reverb") || type.endsWith("graphic_eq") ? 2.0 : 1.4;
    else if (type.startsWith("mod_classic_mixer_") || type.contains("loudness") ||
             type.contains("spectrum") || type.contains("spectrogram"))
        work = 1.5;
    else if (device.splitter || !channels)
        work = 0.3;
    value.milliamps = qRound(25 + 40 * work + 3 * std::min<int>(int(channels), 64) + 55 * work * amplitude);
    return value.milliamps;
}

double Session::fanAngle(const Id &context, const Device &device, bool powered)
{
    auto &motion = fans_[{context, device.id}];
    const auto now = time_.elapsed();
    const auto &settings = UI::ApplicationSettings::instance();
    // Several windows or continuation strips can paint the same rotor.
    if (motion.lastUpdate() >= 0 && now - motion.lastUpdate() < 500 / settings.frameRate())
        return motion.angle();

    const auto mode = powered ? settings.rackFanMode() : FanMotion::Mode::stationary;
    const bool midi = std::none_of(device.sockets.begin(), device.sockets.end(),
                                   [](const Socket &socket) { return socket.kind == Core::PortKind::audio; });
    const double strength =
        mode == FanMotion::Mode::signal && device.online ? signalStrength(context, device, midi) : 0.0;
    return motion.advance(now, mode, settings.rackFanSpeedPercent(),
                          qRound(settings.rackFanWindowSeconds() * 1000), strength, midi);
}

PatchbayCanvas *Session::canvas(const Id &context) const
{
    if (context == "main")
        return main_.data();
    const auto found = children_->find(context);
    return found == children_->end() ? nullptr : found->second.data();
}

void Session::populateDeviceMenu(QMenu &menu, const Id &context) const
{
    if (auto *owner = canvas(context); owner && main_ && owner->sceneContext().id == context)
        owner->populateDeviceMenu(menu);
}

void Session::invalidate()
{
    if (main_)
        main_->invalidateRack();
}

void Session::refresh()
{
    if (!main_)
        return;
    const bool changedProject = generation_ != main_->rackGeneration();
    bool changed = changedProject || observed_.size() != children_->size() + 1;
    const auto observe = [&](const Id &id, PatchbayCanvas *graph) {
        auto &entry = observed_[id];
        auto revision = graph ? graph->rackRevision() : 0;
        if (entry.first != graph || entry.second != revision)
        {
            changed = true;
            entry = {graph, revision};
        }
    };
    observe("main", main_);
    for (const auto &[context, graph] : *children_)
        observe(context, graph);
    if (!changed)
        return;
    std::erase_if(observed_,
                  [&](const auto &it) { return it.first != "main" && !children_->contains(it.first); });
    if (changedProject)
    {
        generation_ = main_->rackGeneration();
        undo_.clear();
        readings_.clear();
        fans_.clear();
        supply_.clear();
        redo_.clear();
    }
    sockets_.clear();
    boundaryPeers_.clear();
    descriptions_.clear();
    occupied_.clear();
    conflicts_.clear();
    wires_.clear();
    cabinets_.clear();
    const auto nodes = modules ? modules() : std::vector<Module>{};
    visit(main_, {}, 0, nodes);
    for (const auto &cabinet : cabinets_)
    {
        const auto index = [&](const Device &device) {
            for (const auto &socket : device.sockets)
            {
                sockets_.emplace(socket.key, &socket);
                descriptions_[socket.key] = cabinet.path + " / " + device.name + " / " + socket.label;
            }
        };
        index(cabinet.boundary);
        const auto &pins = cabinet.boundary.sockets;
        for (size_t i = 0; i + 1 < pins.size(); i += 2)
        {
            boundaryPeers_.emplace(pins[i].key, &pins[i + 1].key);
            boundaryPeers_.emplace(pins[i + 1].key, &pins[i].key);
        }
        for (const auto &device : cabinet.devices)
            if (device.childContext.empty())
                index(device);
    }
    std::erase_if(readings_, [this](const auto &item) { return !sockets_.contains(item.first.first); });
    std::erase_if(fans_, [this](const auto &item) { return !device(item.first.context, item.first.port); });
    std::erase_if(supply_, [this](const auto &item) { return !device(item.first.context, item.first.port); });
    collectWires(main_);
    for (const auto &cabinet : cabinets_)
        collectWires(canvas(cabinet.context));
    ++revision_;
}

void Session::visit(PatchbayCanvas *owner, const QString &path, int depth, const std::vector<Module> &nodes,
                    size_t parentIndex)
{
    const auto &parentId = owner->sceneContext().id;
    for (const auto &sub : owner->subGraphNodes())
    {
        const auto id = parentId + "/" + sub.id;
        auto *graph = canvas(id);
        if (!graph)
            continue;
        Cabinet cabinet{id, path.isEmpty() ? sub.name : path + " / " + sub.name, sub.name, depth};
        cabinet.boundary.id = "@io";
        cabinet.boundary.name = rackText("rack.io", "Rack I/O");
        auto &records = main_->rackLayout().cabinets;
        const auto record = records.find(id);
        auto applyLayout = [&](Device &d) {
            if (record == records.end())
                return;
            const auto entry = record->second.devices.find(d.id);
            if (entry != record->second.devices.end())
                d.layout = entry->second;
        };
        applyLayout(cabinet.boundary);
        // Group only the rack projection. The canvas and DSP keep their port
        // order and IDs. Each EXT jack represents an adjacent pair of endpoints.
        const auto &interfaces = graph->interfaceNodes();
        for (const bool output : {false, true})
        {
            for (const bool midi : {false, true})
            {
                int channel = 0;
                for (const auto &port : interfaces)
                {
                    if ((port.direction == Core::Direction::input) != output ||
                        (port.kind == Core::PortKind::midi) != midi)
                        continue;
                    const auto &external = port.externalPortId.empty() ? port.portId : port.externalPortId;
                    QString caption;
                    const auto label = interfaceLabel(port.type, port.name, &caption);
                    cabinet.boundary.sockets.push_back({{parentId, external},
                                                        label,
                                                        port.kind,
                                                        output,
                                                        true,
                                                        port.portId,
                                                        caption,
                                                        port.name,
                                                        channel});
                    cabinet.boundary.sockets.push_back({{id, port.portId},
                                                        label,
                                                        port.kind,
                                                        !output,
                                                        true,
                                                        port.portId,
                                                        caption,
                                                        port.name,
                                                        channel});
                    ++channel;
                }
            }
        }
        for (const auto &node : nodes)
        {
            if (node.context != id || node.id.empty())
                continue;
            Device device{node.id,     node.name,   node.category, node.plugin,
                          node.online, node.editor, node.splitter, node.sum};
            device.deckId = node.deckId;
            applyLayout(device);
            const auto &snapshot = graph->snapshot();
            const auto client = std::find_if(snapshot.clients.begin(), snapshot.clients.end(),
                                             [&](const auto &c) { return c.id == node.id; });
            if (client != snapshot.clients.end())
            {
                if (!client->alias.empty())
                    device.name = QString::fromStdString(client->alias);
                device.online = node.online && client->alive;
            }
            const auto &ports = node.online ? snapshot.ports : node.savedPorts;
            for (const auto &port : ports)
                if (port.clientId == device.id)
                    device.sockets.push_back(
                        {{id, port.id},
                         QString::fromStdString(port.alias.empty() ? port.name : port.alias),
                         port.kind,
                         port.direction == Core::Direction::output,
                         device.online && port.alive,
                         port.id,
                         {},
                         QString::fromStdString(port.name)});
            cabinet.devices.push_back(std::move(device));
        }
        if (record != records.end())
        {
            const auto &order = record->second.order;
            auto position = [&](const Device &d) {
                return std::find(order.begin(), order.end(), d.id);
            };
            std::stable_sort(
                cabinet.devices.begin(), cabinet.devices.end(),
                [&](const auto &left, const auto &right) { return position(left) < position(right); });
        }
        // Mirror the next boundary only. The actual socket and routing identity
        // stay with the child's @io, including for nested racks with equal names.
        if (depth > 0)
        {
            Device box;
            box.id = sub.id;
            box.name = sub.name;
            box.childContext = id;
            box.layout = cabinet.boundary.layout;
            for (const auto &socket : cabinet.boundary.sockets)
                if (socket.key.context == parentId)
                    box.sockets.push_back(socket);
            cabinets_[parentIndex].devices.push_back(std::move(box));
        }
        const auto childPath = cabinet.path;
        cabinets_.push_back(std::move(cabinet));
        visit(graph, childPath, depth + 1, nodes, cabinets_.size() - 1);
    }
}

void Session::collectWires(PatchbayCanvas *graph)
{
    if (!graph)
        return;
    const auto &context = graph->sceneContext().id;
    const auto edges = graph->projectConnections();
    for (const auto &info : edges)
    {
        Wire wire{{context, info.sourcePortId}, {context, info.destinationPortId}, info.alive};
        const auto *from = socket(wire.source);
        const auto *to = socket(wire.target);
        if (!from && !to)
            continue;
        if ((from && !from->online) || (to && !to->online))
            wire.alive = false;
        for (const auto *end : {&wire.source, &wire.target})
            if (!occupied_.try_emplace(*end, wires_.size()).second)
                conflicts_.insert(*end);
        wires_.push_back(std::move(wire));
    }
}

const Socket *Session::socket(const Endpoint &key) const
{
    const auto it = sockets_.find(key);
    return it == sockets_.end() ? nullptr : it->second;
}

const Endpoint *Session::boundaryPeer(const Endpoint &key) const
{
    const auto it = boundaryPeers_.find(key);
    return it == boundaryPeers_.end() ? nullptr : it->second;
}

const Device *Session::device(const Id &context, const Id &client) const
{
    for (const auto &cabinet : cabinets_)
    {
        if (context != cabinet.context)
            continue;
        if (client == cabinet.boundary.id)
            return &cabinet.boundary;
        for (const auto &entry : cabinet.devices)
            if (entry.id == client)
                return &entry;
    }
    return nullptr;
}

const Wire *Session::connection(const Endpoint &key) const
{
    const auto it = occupied_.find(key);
    return it == occupied_.end() ? nullptr : &wires_[it->second];
}

QString Session::describe(const Endpoint &key) const
{
    const auto it = descriptions_.find(key);
    return it == descriptions_.end() ? QString::fromStdString(key.port) : it->second;
}

Id Session::rackContext(const Endpoint &key) const
{
    if (!socket(key))
        return {};
    if (key.context != "main")
        return key.context;
    if (const auto *inside = boundaryPeer(key))
        return inside->context;
    return {};
}

std::vector<Endpoint> Session::connectionTargets(const Endpoint &key) const
{
    std::vector<Endpoint> targets;
    const auto *from = socket(key);
    if (!from || !from->online || connection(key))
        return targets;
    for (const auto &[peer, to] : sockets_)
        if (peer.context == key.context && from->output != to->output && from->kind == to->kind &&
            (from->output ? canConnect(key, peer) : canConnect(peer, key)))
            targets.push_back(peer);
    return targets;
}

void Session::watch(PatchbayCanvas *graph)
{
    if (!graph)
        return;
    graph->setCableUndoHandler(
        [guard = QPointer<Session>(this)](bool redo) { return guard && guard->undo(redo); });
    connect(graph, &PatchbayCanvas::connectionEdited, this,
            [this, graph](const QString &source, const QString &target, bool connected) {
                const auto &id = graph->sceneContext().id;
                if (!main_ || canvas(id) != graph)
                    return;
                if (generation_ != main_->rackGeneration())
                    refresh();
                undo_.push_back(
                    {{{id, source.toStdString()}, {id, target.toStdString()}, true}, connected, graph});
                redo_.clear();
                main_->markProjectDirty();
            });
}

bool Session::canConnect(const Endpoint &source, const Endpoint &target) const
{
    if (!main_ || main_->rackGeneration() != generation_ || source.context != target.context)
        return false;
    auto *graph = canvas(source.context);
    const auto *from = socket(source);
    const auto *to = socket(target);
    // Main-graph devices outside the rack have no rack Socket. The canvas
    // validates both live ports, direction, signal type and occupancy.
    if (source.context == "main" && (from == nullptr) != (to == nullptr))
        return graph && graph->canConnectPorts(source.port, target.port);
    return graph && from && from->online && to && to->online && from->output && !to->output &&
           graph->canConnectPorts(source.port, target.port);
}

bool Session::patch(const Wire &edge, bool connect)
{
    const auto wire = edge;
    if (!main_ || generation_ != main_->rackGeneration() || wire.source.context != wire.target.context)
        return false;
    auto *graph = canvas(wire.source.context);
    if (!graph || (connect && !canConnect(wire.source, wire.target)))
        return false;
    if (!connect && std::none_of(wires_.begin(), wires_.end(), [&](const auto &entry) {
            return entry.source == wire.source && entry.target == wire.target;
        }))
        return false;
    const bool ok = graph->editConnection(wire.source.port, wire.target.port, connect);
    refresh();
    return ok;
}

bool Session::undo(bool redo)
{
    if (!main_ || generation_ != main_->rackGeneration())
        return false;
    auto &source = redo ? redo_ : undo_;
    auto &destination = redo ? undo_ : redo_;
    while (!source.empty() &&
           (!source.back().owner || canvas(source.back().wire.source.context) != source.back().owner))
        source.pop_back();
    if (source.empty())
        return false;
    const auto edit = source.back();
    const auto &wire = edit.wire;
    if (!edit.owner->editConnection(wire.source.port, wire.target.port, redo ? edit.connect : !edit.connect,
                                    false))
        return false;
    source.pop_back();
    destination.push_back(edit);
    main_->markProjectDirty();
    refresh();
    return true;
}

bool Session::setMuted(const Id &context, const Id &client, bool muted)
{
    if (!main_ || generation_ != main_->rackGeneration() || !applyMute)
        return false;
    const auto *entry = device(context, client);
    if (entry && !entry->childContext.empty())
        return setMuted(entry->childContext, "@io", muted);
    if (!entry || !entry->online || !applyMute(context, client, muted))
        return false;
    auto &layout = main_->rackLayout().cabinets[context].devices[client];
    if (layout.muted != muted)
    {
        layout.muted = muted;
        main_->markProjectDirty();
        invalidate();
    }
    return true;
}

void Session::setLayout(const Id &context, const Id &client, const DeviceLayout &layout)
{
    const auto *entry = device(context, client);
    if (!main_ || generation_ != main_->rackGeneration() || !entry)
        return;
    if (!entry->childContext.empty())
        return setLayout(entry->childContext, "@io", layout);
    auto &current = main_->rackLayout().cabinets[context].devices[client];
    if (current == layout)
        return;
    current = layout;
    main_->markProjectDirty();
    invalidate();
}

void Session::moveDevice(const Id &context, const Id &client, int index)
{
    if (!main_ || generation_ != main_->rackGeneration())
        return;
    for (const auto &cabinet : cabinets_)
    {
        if (cabinet.context != context)
            continue;
        std::vector<Id> order;
        int original = -1;
        for (const auto &d : cabinet.devices)
        {
            if (!d.childContext.empty())
                continue;
            if (d.id == client)
                original = int(order.size());
            else
                order.push_back(d.id);
        }
        index = std::clamp(index, 0, int(order.size()));
        if (original < 0 || original == index)
            return;
        order.insert(order.begin() + index, client);
        main_->rackLayout().cabinets[context].order = std::move(order);
        main_->markProjectDirty();
        invalidate();
        return;
    }
}
}
