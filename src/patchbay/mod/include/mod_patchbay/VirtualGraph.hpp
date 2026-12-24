// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include <WinJACKNexus/Node/ProcessingApi.h>
#include <WinJACKNexus/Common/ControlDeckProcessor.hpp>
#include <WinJACKNexus/Common/Timer.hpp>
#include <mod_patchbay/SubgraphTiming.hpp>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace WinJACKNexus::Patchbay
{
// The control thread compiles a root and all descendants into one schedule.
// Interface IDs are junctions shared by parent pins and child interface nodes.
// The host pauses the root callback before replacing topology or instances.
class VirtualGraph final
{
  public:
    static constexpr uint32_t midiEvents = 2048;
    static constexpr uint32_t midiBytes = 65536;
    static constexpr std::size_t invalidSlot = std::numeric_limits<std::size_t>::max();
    // The control thread only writes muted. All ports belonging to one physical
    // device share a single block snapshot, even for nested I/O junctions.
    struct Power
    {
        std::atomic_bool muted{};

        void beginBlock(float step, uint32_t frames) noexcept
        {
            const bool next = muted.load(std::memory_order_acquire);
            switchedOff = next && !silent;
            silent = next;
            if (!initialized)
            {
                end = silent ? 0.0f : 1.0f;
                initialized = true;
            }
            start = end;
            increment = silent ? -step : step;
            end = std::clamp(start + frames * increment, 0.0f, 1.0f);
        }

        bool initialized{};
        bool silent{};
        bool switchedOff{};
        float start{}, end{}, increment{};
    };
    using PowerHandle = std::shared_ptr<Power>;

    struct Port
    {
        std::string id;
        std::string owner;
        uint32_t apiId{};
        uint32_t type{};
        uint32_t channels{};
        uint32_t direction{};
        bool junction{};
        bool midiVelocity{};
        PowerHandle power;
    };
    struct Processor
    {
        std::string id;
        void *instance{};
        const WjnNodeVirtualApiV1 *api{};
        PowerHandle power;
        std::string context;
    };
    struct Route
    {
        std::string source;
        std::string destination;
    };
    struct Topology
    {
        std::vector<Port> ports;
        std::vector<Processor> processors;
        std::vector<Route> routes;
        double sampleRate = 48000.0;
    };

    bool rebuild(const Topology &topology, uint32_t maxFrames, std::string &error)
    {
        try
        {
            auto candidate = std::make_unique<State>();
            if (!candidate->compile(topology, maxFrames, error))
            {
                return false;
            }
            if (state_)
                candidate->retainHeldNotes(*state_);
            state_.swap(candidate);
            error.clear();
            return true;
        }
        catch (const std::exception &exception)
        {
            error = exception.what();
            return false;
        }
    }

    std::size_t slot(const std::string &id) const noexcept
    {
        if (!state_)
        {
            return invalidSlot;
        }
        const auto found = state_->portSlots.find(id);
        return found == state_->portSlots.end() ? invalidSlot : found->second;
    }
    // The GUI can preview a route without recompiling or pausing the graph.
    // Junctions have their own owners, even across multiple nesting levels.
    bool canRoute(const std::string &source, const std::string &destination) const
    {
        const auto from = slot(source), to = slot(destination);
        if (from == invalidSlot || to == invalidSlot || state_->hasOutput[from] || state_->hasInput[to])
            return false;
        const auto sourceOwner = state_->portOwners[from];
        std::vector<bool> visited(state_->operations.size());
        std::vector<std::size_t> pending{state_->portOwners[to]};
        while (!pending.empty())
        {
            const auto entry = pending.back();
            pending.pop_back();
            if (entry == sourceOwner)
                return false;
            if (visited[entry])
                continue;
            visited[entry] = true;
            for (const auto successor : state_->successors[entry])
                pending.push_back(successor);
        }
        return true;
    }


    // A negative value means that no block has arrived since the previous read.
    // One GUI-side consumer fans this out to every rack window.
    float takePeak(std::size_t index) noexcept
    {
        if (!state_ || index >= state_->buffers.size())
            return -1.0f;
        return state_->peaks[index].exchange(-1.0f, std::memory_order_relaxed);
    }

    ProcessingTime processingTime(const std::string &context) const noexcept
    {
        if (state_)
        {
            const auto found = state_->timings.find(context);
            if (found != state_->timings.end())
                return found->second.published.load(std::memory_order_relaxed);
        }
        return {};
    }

    bool begin(uint32_t frames) noexcept
    {
        if (!state_ || frames > state_->maxFrames)
        {
            return false;
        }
        for (auto &buffer : state_->buffers)
        {
            for (auto *channel : buffer.channels)
            {
                std::fill_n(channel, frames, 0.0f);
            }
            buffer.output.eventCount = 0;
            buffer.output.byteCount = 0;
        }
        return true;
    }

    float *audio(std::size_t index, uint32_t channel = 0) noexcept
    {
        return state_ && index < state_->buffers.size() &&
                       channel < state_->buffers[index].channels.size()
                   ? state_->buffers[index].channels[channel]
                   : nullptr;
    }

    const WjnNodeMidiOutputV1 *midi(std::size_t index) const noexcept
    {
        return state_ && index < state_->buffers.size() ? &state_->buffers[index].output : nullptr;
    }

    bool appendMidi(std::size_t index, const WjnNodeMidiEventV1 &event, uint32_t frames) noexcept
    {
        return state_ && index < state_->buffers.size() &&
               append(state_->buffers[index].output, event, frames);
    }

    void process(uint32_t frames, uint64_t samplePosition) noexcept
    {
        if (!state_ || frames > state_->maxFrames)
        {
            return;
        }
        if (!frames)
            return;
        for (auto *device : state_->power)
            device->beginBlock(state_->gainStep, frames);
        // The topological order can interleave parents and children. Time
        // contiguous runs, including routes and junctions, exactly once.
        SubgraphTiming *running = nullptr;
        int64_t start = 0;
        for (const auto index : state_->schedule)
        {
            auto &operation = state_->operations[index];
            if (running != operation.timing)
            {
                const auto now = Common::CpuClock::now().ticks;
                if (running)
                    running->blockTicks += now - start;
                running = operation.timing;
                start = now;
            }
            for (const auto &route : operation.incoming)
            {
                auto &source = state_->buffers[route.first];
                auto &destination = state_->buffers[route.second];
                for (std::size_t channel = 0; channel < source.channels.size(); ++channel)
                {
                    for (uint32_t frame = 0; frame < frames; ++frame)
                    {
                        destination.channels[channel][frame] += source.channels[channel][frame];
                    }
                }
                for (uint32_t event = 0; event < source.output.eventCount; ++event)
                {
                    append(destination.output, source.output.events[event], frames);
                }
            }
            const auto *power = operation.processor.power.get();
            for (const auto slot : operation.monitorBefore)
                state_->publish(slot, frames, power, operation.audioOutputs.empty());
            if (!operation.processor.api)
            {
                continue;
            }
            for (std::size_t index = 0; index < operation.midiInputSlots.size(); ++index)
            {
                const auto &buffer = state_->buffers[operation.midiInputSlots[index]];
                operation.midiInputs[index].eventCount = buffer.output.eventCount;
                operation.midiInputs[index].events = buffer.output.events;
            }
            for (std::size_t index = 0; index < operation.midiOutputSlots.size(); ++index)
            {
                operation.midiOutputs[index] =
                    state_->buffers[operation.midiOutputSlots[index]].output;
            }
            WjnNodeProcessV1 block{sizeof(block),
                                   frames,
                                   samplePosition,
                                   static_cast<uint32_t>(operation.audioInputs.size()),
                                   static_cast<uint32_t>(operation.audioOutputs.size()),
                                   operation.audioInputs.data(),
                                   operation.audioOutputs.data(),
                                   static_cast<uint32_t>(operation.midiInputs.size()),
                                   static_cast<uint32_t>(operation.midiOutputs.size()),
                                   operation.midiInputs.data(),
                                   operation.midiOutputs.data()};
            operation.processor.api->process(operation.processor.instance, &block);
            for (std::size_t index = 0; index < operation.midiOutputSlots.size(); ++index)
            {
                auto &output = operation.midiOutputs[index];
                if (output.eventCount > output.eventCapacity ||
                    output.byteCount > output.byteCapacity)
                {
                    output.eventCount = output.byteCount = 0;
                    ++output.dropped;
                }
                state_->buffers[operation.midiOutputSlots[index]].output = output;
            }
            for (const auto slot : operation.monitorAfter)
                state_->publish(slot, frames, power, true);
        }
        if (running)
            running->blockTicks += Common::CpuClock::now().ticks - start;
        state_->windowFrames += frames;
        const bool publish = state_->windowFrames >= state_->sampleRate;
        for (auto *timing : state_->childFirst)
            timing->finishBlock(state_->msPerTick, publish);
        if (publish)
            state_->windowFrames = 0;
    }

  private:
    struct Buffer
    {
        std::vector<float> samples;
        std::vector<float *> channels;
        std::vector<WjnNodeMidiEventV1> events;
        std::vector<uint8_t> bytes;
        WjnNodeMidiOutputV1 output{};
        bool midiVelocity{};
        std::unique_ptr<Common::ControlDeck::Midi> held;
        bool releasing{};

        void applyPower(const Power &power, uint32_t frames, bool ramp) noexcept
        {
            if (held)
            {
                releasing |= power.switchedOff;
                if (power.silent || releasing)
                {
                    output.eventCount = output.byteCount = 0;
                    if (releasing)
                        releasing = !held->release([&](Common::ControlDeck::Event event) {
                            return append(output, {0, uint32_t(event.bytes.size()), event.bytes.data()},
                                          frames);
                        });
                }
                return;
            }
            // Ramp a processor exactly once, at its output, or at the input
            // of a sink. Keep advancing the DSP with zero input after fade-out.
            if (power.silent && power.start == 0.0f)
            {
                for (auto *channel : channels)
                    std::fill_n(channel, frames, 0.0f);
            }
            else if (ramp && power.start != power.end)
            {
                for (auto *channel : channels)
                    for (uint32_t frame = 0; frame < frames; ++frame)
                        channel[frame] *= std::clamp(power.start + (frame + 1) * power.increment, 0.0f, 1.0f);
            }
        }
    };
    struct Operation
    {
        Processor processor;
        std::vector<std::pair<std::size_t, std::size_t>> incoming;
        std::vector<WjnNodeAudioBufferV1> audioInputs;
        std::vector<WjnNodeAudioBufferV1> audioOutputs;
        std::vector<WjnNodeMidiInputV1> midiInputs;
        std::vector<WjnNodeMidiOutputV1> midiOutputs;
        std::vector<std::size_t> midiInputSlots;
        std::vector<std::size_t> midiOutputSlots;
        std::vector<std::size_t> monitorBefore;
        std::vector<std::size_t> monitorAfter;
        SubgraphTiming *timing{};
    };
    struct State
    {
        uint32_t maxFrames{};
        std::map<std::string, std::size_t> portSlots;
        std::vector<Buffer> buffers;
        std::vector<Operation> operations;
        std::vector<std::size_t> schedule;
        std::vector<std::size_t> portOwners;
        std::vector<std::vector<std::size_t>> successors;
        std::vector<bool> hasInput, hasOutput;
        static_assert(std::atomic<float>::is_always_lock_free);
        std::unique_ptr<std::atomic<float>[]> peaks;

        float gainStep{};
        std::vector<Power *> power;
        std::map<std::string, SubgraphTiming> timings;
        std::vector<SubgraphTiming *> childFirst;
        double msPerTick{}, sampleRate{};
        uint64_t windowFrames{};

        SubgraphTiming *timingFor(const std::string &context)
        {
            if (context.empty() || context == "main")
                return nullptr;
            auto [it, added] = timings.try_emplace(context);
            const auto slash = context.rfind('/');
            if (added && slash != std::string::npos)
                it->second.parent = timingFor(context.substr(0, slash));
            return &it->second;
        }

        // Rewiring a different device must not forget an outstanding Note On.
        // Only transfer the ledger for the same port and exact runtime instance.
        void retainHeldNotes(State &old)
        {
            for (const auto &[id, index] : portSlots)
            {
                auto &buffer = buffers[index];
                if (!buffer.held)
                    continue;
                const auto previous = old.portSlots.find(id);
                if (previous == old.portSlots.end())
                    continue;
                const auto slot = previous->second;
                if (operations[portOwners[index]].processor.power !=
                        old.operations[old.portOwners[slot]].processor.power ||
                    !old.buffers[slot].held)
                    continue;
                buffer.held.swap(old.buffers[slot].held);
                buffer.releasing = old.buffers[slot].releasing;
            }
        }

        void publish(std::size_t index, uint32_t frames, const Power *device, bool ramp) noexcept
        {
            auto &buffer = buffers[index];
            const bool forwarding = device && buffer.held && !buffer.releasing && !device->silent;
            if (device)
                buffer.applyPower(*device, frames, ramp);
            // Share a normalized note velocity with the rack indicators and fans.
            // Control events keep activity visible without lighting a velocity meter.
            float peak = 0.0f;
            if (buffer.output.eventCount)
            {
                uint8_t velocity = buffer.midiVelocity ? 0 : 1;
                for (uint32_t i = 0; i < buffer.output.eventCount; ++i)
                {
                    const auto &event = buffer.output.events[i];
                    if (forwarding && event.data)
                        buffer.held->track({event.data, event.size});
                    if (event.size == 3 && event.data && (event.data[0] & 0xf0) == 0x90 &&
                        event.data[2] <= 127)
                        velocity = std::max(velocity, event.data[2]);
                }
                peak = float(velocity) / 127.0f;
            }
            for (const auto *channel : buffer.channels)
                for (uint32_t frame = 0; frame < frames; ++frame)
                    peak = std::max(peak, std::abs(channel[frame]));
            auto &value = peaks[index];
            auto held = value.load(std::memory_order_relaxed);
            while (held < peak && !value.compare_exchange_weak(held, peak, std::memory_order_relaxed))
            {
            }
        }

        bool compile(const Topology &topology, uint32_t frames, std::string &error)
        {
            const auto fail = [&error](const char *message) {
                error = message;
                return false;
            };
            if (!frames || frames > 65536)
            {
                return fail("Invalid virtual block capacity");
            }
            maxFrames = frames;
            if (!std::isfinite(topology.sampleRate) || topology.sampleRate <= 0.0)
                return fail("Invalid virtual sample rate");
            gainStep = float(1.0 / std::max(1.0, topology.sampleRate * 0.005));
            sampleRate = topology.sampleRate;
            msPerTick = 1000.0 / Common::CpuClock::frequency();
            std::map<std::string, std::size_t> owners;
            for (const auto &processor : topology.processors)
            {
                if (processor.id.empty() || !processor.instance || !processor.api ||
                    !processor.api->process ||
                    !owners.emplace(processor.id, operations.size()).second)
                {
                    return fail("Invalid or duplicate virtual processor");
                }
                operations.push_back({processor});
                operations.back().timing = timingFor(processor.context);
            }
            buffers.resize(topology.ports.size());
            peaks = std::make_unique<std::atomic<float>[]>(topology.ports.size());
            portOwners.reserve(topology.ports.size());
            hasInput.resize(topology.ports.size());
            hasOutput.resize(topology.ports.size());
            for (std::size_t index = 0; index < topology.ports.size(); ++index)
            {
                const auto &port = topology.ports[index];
                if (port.id.empty() || !portSlots.emplace(port.id, index).second ||
                    (port.type != WJN_NODE_PORT_AUDIO && port.type != WJN_NODE_PORT_MIDI) ||
                    (port.type == WJN_NODE_PORT_AUDIO && (!port.channels || port.channels > 64)) ||
                    (port.type == WJN_NODE_PORT_MIDI && port.channels) ||
                    (port.direction != WJN_NODE_PORT_INPUT &&
                     port.direction != WJN_NODE_PORT_OUTPUT))
                {
                    return fail("Invalid or duplicate virtual port");
                }
                const auto ownerId = port.junction ? port.id : port.owner;
                auto owner = owners.find(ownerId);
                if (port.junction && owner == owners.end())
                {
                    owner = owners.emplace(ownerId, operations.size()).first;
                    operations.emplace_back();
                    operations.back().processor.power = port.power;
                    operations.back().timing = timingFor(port.owner);
                }
                if (owner == owners.end())
                {
                    return fail("Virtual port has no processor");
                }
                portOwners.push_back(owner->second);
                auto &buffer = buffers[index];
                buffer.midiVelocity = port.midiVelocity;
                peaks[index].store(-1.0f, std::memory_order_relaxed);
                auto &monitor = port.junction || port.direction == WJN_NODE_PORT_INPUT
                                    ? operations[owner->second].monitorBefore
                                    : operations[owner->second].monitorAfter;
                monitor.push_back(index);
                if (port.type == WJN_NODE_PORT_AUDIO)
                {
                    buffer.samples.resize(static_cast<std::size_t>(frames) * port.channels);
                    for (uint32_t channel = 0; channel < port.channels; ++channel)
                    {
                        buffer.channels.push_back(buffer.samples.data() + channel * frames);
                    }
                }
                else
                {
                    if (operations[owner->second].processor.power)
                        buffer.held = std::make_unique<Common::ControlDeck::Midi>();
                    buffer.events.resize(midiEvents);
                    buffer.bytes.resize(midiBytes);
                    buffer.output = {port.apiId,
                                     midiEvents,
                                     buffer.events.data(),
                                     buffer.bytes.data(),
                                     midiBytes,
                                     0,
                                     0,
                                     0,
                                     0};
                }
                if (port.junction)
                {
                    continue;
                }
                auto &operation = operations[owner->second];
                const bool input = port.direction == WJN_NODE_PORT_INPUT;
                if (port.type == WJN_NODE_PORT_AUDIO)
                {
                    auto &ports = input ? operation.audioInputs : operation.audioOutputs;
                    ports.push_back({port.apiId, port.channels, buffer.channels.data()});
                }
                else if (input)
                {
                    operation.midiInputs.push_back({port.apiId, 0, buffer.events.data()});
                    operation.midiInputSlots.push_back(index);
                }
                else
                {
                    operation.midiOutputs.push_back(buffer.output);
                    operation.midiOutputSlots.push_back(index);
                }
            }
            // Every child path sorts after its parent. Compile this order
            // before activation so there are no map lookups in the callback.
            for (auto it = timings.rbegin(); it != timings.rend(); ++it)
                childFirst.push_back(&it->second);
            for (const auto &operation : operations)
                if (auto *device = operation.processor.power.get())
                    power.push_back(device);
            std::sort(power.begin(), power.end(), std::less<Power *>{});
            power.erase(std::unique(power.begin(), power.end()), power.end());
            successors.resize(operations.size());
            std::vector<std::size_t> incoming(operations.size());
            for (const auto &route : topology.routes)
            {
                const auto source = portSlots.find(route.source),
                           destination = portSlots.find(route.destination);
                if (source == portSlots.end() || destination == portSlots.end())
                {
                    return fail("Virtual route references a missing port");
                }
                const auto &from = topology.ports[source->second];
                const auto &to = topology.ports[destination->second];
                if ((!from.junction && from.direction != WJN_NODE_PORT_OUTPUT) ||
                    (!to.junction && to.direction != WJN_NODE_PORT_INPUT) || from.type != to.type ||
                    from.channels != to.channels)
                {
                    return fail("Virtual route direction or buffer type mismatch");
                }
                const auto fromOwner = portOwners[source->second],
                           toOwner = portOwners[destination->second];
                hasOutput[source->second] = true;
                hasInput[destination->second] = true;
                successors[fromOwner].push_back(toOwner);
                ++incoming[toOwner];
                operations[toOwner].incoming.emplace_back(source->second, destination->second);
            }
            for (std::size_t index = 0; index < incoming.size(); ++index)
            {
                if (!incoming[index])
                {
                    schedule.push_back(index);
                }
            }
            for (std::size_t index = 0; index < schedule.size(); ++index)
            {
                for (const auto successor : successors[schedule[index]])
                {
                    if (!--incoming[successor])
                    {
                        schedule.push_back(successor);
                    }
                }
            }
            return schedule.size() == operations.size() ||
                   fail("Zero-latency virtual cycle rejected");
        }
    };

    static bool append(WjnNodeMidiOutputV1 &output, const WjnNodeMidiEventV1 &event,
                       uint32_t frames) noexcept
    {
        if (!event.data || !event.size || event.frame >= frames ||
            output.eventCount >= output.eventCapacity ||
            event.size > output.byteCapacity - output.byteCount)
        {
            ++output.dropped;
            return false;
        }
        auto *bytes = output.bytes + output.byteCount;
        std::memcpy(bytes, event.data, event.size);
        output.byteCount += event.size;
        auto position = output.eventCount++;
        while (position && output.events[position - 1].frame > event.frame)
        {
            output.events[position] = output.events[position - 1];
            --position;
        }
        output.events[position] = {event.frame, event.size, bytes};
        return true;
    }

    std::unique_ptr<State> state_;
};
}
