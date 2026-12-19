// SPDX-License-Identifier: AGPL-3.0-only
#include <WinJACKNexus/Common/DigitalMixerProcessor.hpp>
#include <WinJACKNexus/Common/MidiSplitter.hpp>
#include <WinJACKNexus/Common/SplitterState.hpp>
#include <mod_patchbay/RackMigration.hpp>
#include <QCoreApplication>
#include <QJsonDocument>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <set>

namespace
{
using namespace WinJACKNexus;
using namespace WinJACKNexus::Common;
using namespace WinJACKNexus::Patchbay;
void require(bool ok, const char *message)
{
    if (!ok)
    {
        std::fprintf(stderr, "FAIL %s\n", message);
        std::exit(2);
    }
}

void audio(bool sum, int channels, int groups)
{
    SplitterConfig config;
    config.sum = sum;
    config.channels = channels;
    require(config.resize(groups) && config.valid() &&
                readSplitterSettings(splitterSettings(config)) == config,
            "mode and group persistence");
    constexpr int frames = 256;
    using Block = std::array<float, frames>;
    std::vector<Block> in(config.inputs()), out(config.outputs());
    std::vector<const float *> sources;
    std::vector<float *> targets;
    for (int i = 0; i < config.inputs(); ++i)
    {
        in[i][i] = float(i + 1) / 16;
        sources.push_back(in[i].data());
    }
    for (auto &block : out)
        targets.push_back(block.data());
    SignalSplitter processor(config, 48000);
    const auto process = [&] {
        processor.process(sources.data(), targets.data(), frames);
    };
    process();
    for (int i = 0; i < config.outputs(); ++i)
    {
        Block expected{};
        for (int j = i % channels; j < config.inputs(); j += channels)
            expected[j] = in[j][j];
        require(out[i] == expected, "per-channel impulse identity");
    }
    const int count = config.inputs() + config.outputs();
    std::vector<float> peaks;
    for (int i = 0; i < count; ++i)
        peaks.push_back(processor.takePeak(i));
    for (int i = 0; i < count; i += channels)
    {
        const bool aggregate = sum ? i >= config.inputs() : i == 0;
        const int index = sum ? (aggregate ? groups : i / channels + 1) : 1;
        const auto range = std::span<const float>(peaks).subspan(i, channels);
        require(MixerLevelSnapshot::combinedPeak(range) == float(index * channels) / 16,
                "meter uses digital mixer maximum linear peak across the full group");
    }
    for (auto &block : in)
        block.fill(1);
    process();
    require(processor.takePeak(config.inputs()) == (sum ? groups : 1),
            "overload is metered without clipping");
    const auto mask = config.enabledMask();
    processor.setEnabled(mask & ~1u);
    process();
    for (int i = 0; i < config.outputs(); ++i)
        for (int frame = 0; frame < frames; ++frame)
        {
            const float fade = std::max(0.f, 1 - (frame + 1) / 240.f);
            const float wanted = sum ? groups - 1 + fade : (i < channels ? fade : 1.f);
            require(std::abs(out[i][frame] - wanted) < 0.00001f,
                    "exact 5 ms branch fade with isolated groups");
        }
    processor.setEnabled(0);
    process();
    for (const auto &block : out)
        require(block[239] == 0 && block.back() == 0, "all branches muted");
    processor.setEnabled(mask);
    process();
    for (const auto &block : out)
        for (int i = 0; i < frames; ++i)
            require(std::abs(block[i] - (sum ? groups : 1) * std::min(1.f, (i + 1) / 240.f)) < 0.00002f,
                    "linear restoration from silence");
    if (sum && groups > 1)
    {
        for (int i = channels; i < config.inputs(); ++i)
            in[i].fill(i < 2 * channels ? -1.f : 0.f);
        process();
        for (const auto &block : out)
            require(block == Block{}, "opposite polarity cancels at unity gain");
    }
}

void midi(bool sum)
{
    SplitterConfig config;
    config.midi = true;
    config.sum = sum;
    config.channels = 1;
    require(config.resize(3), "three MIDI groups");
    config.groups[1].enabled = false;
    MidiSplitter processor(config);
    const uint8_t bytes[][3] = {{0x90, 10, 96}, {0x91, 11, 97}, {0x92, 12, 98}};
    std::array<std::vector<int>, 3> received;
    auto read = [&](int input, unsigned i, MidiSplitter::Event &event) {
        if (i >= 2)
            return false;
        event = {i == 0 ? uint32_t(4 - input) : 9u, bytes[input], 3};
        return true;
    };
    auto write = [&](int output, const MidiSplitter::Event &event) {
        received[output].push_back(int(event.frame * 100 + event.data[1]));
        return true;
    };
    processor.process(16, read, write);
    if (sum)
    {
        require(received[0] == std::vector<int>{212, 410, 910, 912}, "time order and tie order after muting");
        require(processor.takePeak(1) == 1 && processor.takePeak(3) == 1, "input and output indicators");
    }
    else
    {
        require(received[0] == std::vector<int>{410, 910} && received[1].empty() &&
                    received[2] == received[0],
                "selective MIDI fan-out");
        require(processor.takePeak(0) == 1 && processor.takePeak(2) == 0,
                "MIDI input lit, muted output dark");
    }
}

void mainProject()
{
    Core::Snapshot graph;
    std::vector<PatchbayProjectModule> modules;
    std::vector<PatchbaySubGraphProject> pages;
    const auto port = [&](const std::string &id, bool output, Core::PortKind kind) {
        Core::PortInfo p;
        p.id = id;
        p.name = id.substr(id.find(':') + 1);
        p.clientId = id.substr(0, id.find(':'));
        p.kind = kind;
        p.direction = output ? Core::Direction::output : Core::Direction::input;
        graph.ports.push_back(p);
    };
    port("A:out", true, Core::PortKind::audio);
    port("B:out", true, Core::PortKind::audio);
    port("C:in", false, Core::PortKind::audio);
    port("D:in", false, Core::PortKind::audio);
    port("M:out", true, Core::PortKind::midi);
    port("MIDI:in", false, Core::PortKind::midi);
    graph.connections.push_back({"A:out", "C:in", true});
    QJsonObject report;
    QString error;
    require(Rack::prepareProject(1, graph, modules, pages, report, error) && report.isEmpty() &&
                modules.empty() && graph.connections.size() == 1 &&
                graph.connections.front().sourcePortId == "A:out",
            "nonconflicting v1 connection preserved");
    graph.connections.push_back({"A:out", "D:in", true});
    graph.connections.push_back({"B:out", "D:in", true});
    graph.connections.push_back({"A:out", "unavailable:in", false});
    graph.connections.push_back({"M:out", "MIDI:in", true});
    graph.connections.push_back({"M:out", "offline:in", false});
    graph.connections.push_back({"source:out", "MIDI:in", true});
    auto invalid = graph;
    invalid.connections.push_back({"B:out", "MIDI:in", true});
    require(!Rack::prepareProject(2, invalid, modules, pages, report, error) && !error.isEmpty() &&
                modules.empty(),
            "reject mixed types before publishing");
    error.clear();
    require(Rack::prepareProject(2, graph, modules, pages, report, error) && modules.size() == 4 &&
                graph.connections.size() == 11 && report.value("routes").toArray().size() == 7,
            "main snapshot converted, including inactive ports and both directions");
    std::set<std::string> sources, targets;
    int inactive = 0;
    for (const auto &c : graph.connections)
    {
        require(sources.insert(c.sourcePortId).second && targets.insert(c.destinationPortId).second,
                "converted graph has unique inputs and outputs");
        if (!c.alive)
            ++inactive;
    }
    require(inactive == 2 && Rack::requiresSplitters(modules), "offline routes retained");
    for (const auto &module : modules)
    {
        const auto data = QJsonDocument::fromJson(QByteArray::fromStdString(module.settingsJson)).object();
        const auto config = readSplitterSettings(data);
        require(config && config->channels == 1 && config->groups.size() >= 2 &&
                    config->enabledMask() == (1u << config->groups.size()) - 1,
                "mono unity branches enabled");
        for (const auto &p : module.ports)
            require(p.id == module.clientId + ":" + p.name, "main snapshot uses actual JACK short names");
    }
    QJsonObject nextReport;
    require(Rack::prepareProject(3, graph, modules, pages, nextReport, error) && nextReport.isEmpty() &&
                modules.size() == 4 && graph.connections.size() == 11,
            "v3 reparse inserts no device");
    graph.connections.push_back({"A:out", "C:in", true});
    require(!Rack::prepareProject(3, graph, modules, pages, nextReport, error),
            "v3 multiple occupancy rejected");
}

void invalidSubgraph()
{
    Core::Snapshot graph;
    std::vector<PatchbayProjectModule> modules;
    for (const auto *id : {"source", "sink"})
    {
        PatchbayProjectModule module;
        module.modulePath = "mod_compressor.dll";
        module.contextId = "main/nested";
        module.clientId = id;
        modules.push_back(module);
    }
    PatchbaySubGraphProject outer, inner;
    outer.nodes.push_back({"nested", "Test"});
    inner.context.id = "main/nested";
    inner.connections = {{"source:port-5", "sink:port-1", true},
                         {"source:port-5", "sink:port-2", true},
                         {"sink:port-3", "source:port-4", true}};
    std::vector<PatchbaySubGraphProject> pages{outer, inner};
    QJsonObject report;
    QString error;
    require(!Rack::prepareProject(2, graph, modules, pages, report, error) && !error.isEmpty() &&
                report.isEmpty(),
            "feedback rejected in temporary graph before publication");
}
}

int main(int argc, char **argv)
{
    QCoreApplication application(argc, argv);
    for (bool sum : {false, true})
    {
        for (int channels : {1, 2, 6, 8})
            for (int groups : {1, 3})
                audio(sum, channels, groups);
        midi(sum);
    }
    std::puts("PASS 16 audio configurations, exact 240-sample transitions, digital mixer peaks and MIDI");
    mainProject();
    invalidSubgraph();
    std::puts(
        "PASS legacy v1/v2 snapshot, disjoint signal types, offline targets, cycles and v3 idempotence");
    return 0;
}
