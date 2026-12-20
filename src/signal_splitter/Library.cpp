// SPDX-License-Identifier: AGPL-3.0-only
#include <WinJACKNexus/Audio/JackMidiBuffer.hpp>
#include <WinJACKNexus/Audio/JackPort.hpp>
#include <WinJACKNexus/Common/MidiSplitter.hpp>
#include <WinJACKNexus/Common/SplitterState.hpp>
#include <WinJACKNexus/Node/NodeApi.h>
#include <WinJACKNexus/UI/SplitterPanel.hpp>
#include <QApplication>
#include <QJsonDocument>
#include <QPointer>
#include <cerrno>
#include <cstring>
#include <map>
#include <memory>
#include <thread>

namespace
{
using namespace WinJACKNexus;
using Config = Common::SplitterConfig;
using Panel = UI::Controls::SplitterPanel;
using Event = Common::MidiSplitter::Event;
using EditCallback = const char *(*)(void *, const char *);
#ifdef WJN_SIGNAL_SUM
constexpr bool sum = true;
#else
constexpr bool sum = false;
#endif
#ifdef WJN_MIDI
constexpr bool midi = true;
#else
constexpr bool midi = false;
#endif
constexpr auto title = midi ? (sum ? "MIDI Merger" : "MIDI Distributor")
                            : (sum ? "Signal Summing Splitter" : "Signal Distribution Splitter");
constexpr auto clientBase =
    midi ? (sum ? "MIDI_Merger" : "MIDI_Distributor") : (sum ? "Signal_Sum" : "Signal_Splitter");
using PortPtr = std::shared_ptr<Audio::JackPort>;
constexpr size_t maxSide = Config::maxGroups * Config::maxChannels;

struct Routing
{
    Routing(const Config &config, double rate)
        : descriptions(config.ports()), inputs(config.inputs()), outputs(config.outputs()),
          audio(config, rate), events(config)
    {
    }
    std::vector<Config::Port> descriptions;
    int inputs, outputs;
    Common::SignalSplitter audio;
    Common::MidiSplitter events;
    std::vector<PortPtr> ports;

    void setEnabled(uint32_t mask) noexcept
    {
        if constexpr (midi)
            events.setEnabled(mask);
        else
            audio.setEnabled(mask);
    }

    template <class Buffer>
    static Buffer *find(Buffer *buffers, uint32_t count, int position, uint32_t id) noexcept
    {
        if (!buffers)
            return nullptr;
        if (uint32_t(position) < count && buffers[position].portId == id)
            return buffers + position;
        for (uint32_t i = 0; i < count; ++i)
            if (buffers[i].portId == id)
                return buffers + i;
        return nullptr;
    }

    void processVirtual(WjnNodeProcessV1 &block) noexcept
    {
        if constexpr (midi)
        {
            std::array<const WjnNodeMidiInputV1 *, Config::maxGroups> in{};
            std::array<WjnNodeMidiOutputV1 *, Config::maxGroups> out{};
            for (int i = 0; i < inputs; ++i)
                in[i] = find(block.midiInputs, block.midiInputCount, i, descriptions[i].id);
            for (int i = 0; i < outputs; ++i)
            {
                out[i] = find(block.midiOutputs, block.midiOutputCount, i, descriptions[inputs + i].id);
                if (out[i])
                    out[i]->eventCount = out[i]->byteCount = 0;
            }
            events.process(
                block.frames,
                [&](int i, uint32_t position, Event &event) {
                    const auto *port = in[i];
                    if (!port || !port->events || position >= port->eventCount)
                        return false;
                    const auto &item = port->events[position];
                    event = {item.frame, item.data, item.size};
                    return true;
                },
                [&](int i, const Event &event) {
                    auto *port = out[i];
                    if (!port)
                        return false;
                    if (!port->events || !port->bytes || port->eventCount >= port->eventCapacity ||
                        port->byteCount > port->byteCapacity ||
                        event.size > port->byteCapacity - port->byteCount)
                    {
                        ++port->dropped;
                        return false;
                    }
                    auto *bytes = port->bytes + port->byteCount;
                    std::memcpy(bytes, event.data, event.size);
                    port->events[port->eventCount++] = {event.frame, uint32_t(event.size), bytes};
                    port->byteCount += uint32_t(event.size);
                    return true;
                });
        }
        else
        {
            std::array<const float *, maxSide> in{};
            std::array<float *, maxSide> out{};
            for (int i = 0; i < inputs; ++i)
            {
                const auto *port = find(block.audioInputs, block.audioInputCount, i, descriptions[i].id);
                if (port && port->channels && port->samples)
                    in[i] = port->samples[0];
            }
            for (int i = 0; i < outputs; ++i)
            {
                auto *port = find(block.audioOutputs, block.audioOutputCount, i, descriptions[inputs + i].id);
                if (port && port->channels && port->samples)
                    out[i] = port->samples[0];
            }
            audio.process(in.data(), out.data(), block.frames);
        }
    }

    void processJack(jack_nframes_t frames) noexcept
    {
        if constexpr (midi)
        {
            Audio::JackMidiBuffer buffers[Config::maxGroups + 1];
            for (int i = 0; i < inputs + outputs; ++i)
            {
                buffers[i].reset(ports[i]->midiBuffer(frames));
                if (i >= inputs)
                    buffers[i].clear();
            }
            events.process(
                frames,
                [&](int i, uint32_t position, Event &event) {
                    Audio::JackMidiEventView item;
                    if (position >= buffers[i].eventCount() || !buffers[i].event(position, item))
                        return false;
                    event = {item.time, item.data, item.size};
                    return true;
                },
                [&](int i, const Event &event) {
                    return buffers[inputs + i].write(event.frame, event.data, event.size);
                });
        }
        else
        {
            std::array<const float *, maxSide> in{};
            std::array<float *, maxSide> out{};
            for (int i = 0; i < inputs; ++i)
                in[i] = ports[i]->audioBuffer(frames);
            for (int i = 0; i < outputs; ++i)
                out[i] = ports[inputs + i]->audioBuffer(frames);
            audio.process(in.data(), out.data(), frames);
        }
    }
};

class Splitter final : public Node::INode
{
  public:
    explicit Splitter(uint32_t mode) : mode_(mode)
    {
        config_.sum = sum;
        config_.midi = midi;
        if (midi)
            config_.channels = 1;
        state_ = prepare(config_);
    }
    ~Splitter() override
    {
        shutdown();
    }

    Node::NodeInfo info() const noexcept override
    {
        return {title, "Signal Splitter", "1.0.0", "WinJACKNexus", title};
    }
    bool init() noexcept override
    {
        if (mode_ != WJN_NODE_MODE_JACK || !client_.open({name_.c_str(), false, exactName_}))
            return false;
        name_ = client_.name();
        rate_ = client_.sampleRate();
        if (client_.setProcessCallback(
                [](jack_nframes_t frames, void *self) noexcept {
                    auto &node = *static_cast<Splitter *>(self);
                    node.readers_.fetch_add(1);
                    node.published_.load()->processJack(frames);
                    node.readers_.fetch_sub(1);
                    return 0;
                },
                this) != 0)
            return false;
        try
        {
            auto initial = prepare(config_);
            if (!initial)
                return false;
            state_ = std::move(initial);
            published_.store(state_.get());
            return client_.activate();
        }
        catch (const std::bad_alloc &)
        {
            return false;
        }
    }
    void shutdown() noexcept override
    {
        delete editor_.data();
        if (client_.isActive())
            client_.deactivate();
        state_.reset();
        if (client_.isOpen())
            client_.close();
    }
    HWND createWindow(HWND) noexcept override
    {
        if (!QApplication::instance())
            return nullptr;
        if (!editor_)
        {
            editor_ =
                new Panel([this] { return std::optional(config_); },
                          [this](const Config &next) {
                              if (callback_)
                                  return host({{"op", "set"}, {"config", Common::splitterSettings(next)}})
                                      .value("ok")
                                      .toBool();
                              // Structural changes to prepared virtual nodes require a host
                              // transaction to replace the compiled graph and its routes.
                              if (maxFrames_ && !config_.samePorts(next))
                                  return false;
                              return apply(next);
                          },
                          [this](int index) {
                              return midi ? state_->events.takePeak(index) : state_->audio.takePeak(index);
                          },
                          [this](uint32_t id) {
                              QStringList peers;
                              if (callback_)
                              {
                                  const auto links =
                                      host({{"op", "links"}, {"id", int(id)}}).value("peers").toArray();
                                  for (const auto &peer : links)
                                      peers.append(peer.toString());
                              }
                              else if (client_.isOpen())
                                  peers = connections(id);
                              return peers;
                          });
        }
        editor_->showNormal();
        editor_->raise();
        editor_->activateWindow();
        return reinterpret_cast<HWND>(editor_->winId());
    }
    void destroyWindow(HWND window) noexcept override
    {
        if (editor_ && reinterpret_cast<HWND>(editor_->winId()) == window)
            delete editor_.data();
    }
    uint32_t virtualPortCount() const noexcept
    {
        return state_ ? uint32_t(state_->descriptions.size()) : 0;
    }
    bool virtualPort(uint32_t index, WjnNodePortV1 *port) const noexcept
    {
        if (!port || port->structSize != sizeof(*port) || index >= virtualPortCount())
            return false;
        const auto &description = state_->descriptions[index];
        *port = {sizeof(*port),
                 description.id,
                 uint32_t(description.output ? WJN_NODE_PORT_OUTPUT : WJN_NODE_PORT_INPUT),
                 uint32_t(midi ? WJN_NODE_PORT_MIDI : WJN_NODE_PORT_AUDIO),
                 midi ? 0u : 1u,
                 0,
                 names_.at(description.id).c_str()};
        return true;
    }
    bool virtualPrepare(const WjnNodePrepareV1 *context) noexcept
    {
        if (mode_ != WJN_NODE_MODE_VIRT || !context || context->structSize != sizeof(*context) ||
            !context->maxFrames || !std::isfinite(context->sampleRate) || context->sampleRate <= 0)
            return false;
        rate_ = context->sampleRate;
        try
        {
            state_ = prepare(config_);
        }
        catch (const std::bad_alloc &)
        {
            return false;
        }
        maxFrames_ = context->maxFrames;
        return state_ != nullptr;
    }
    void virtualProcess(WjnNodeProcessV1 *block) noexcept
    {
        if (block && block->structSize == sizeof(*block) && block->frames && block->frames <= maxFrames_)
            state_->processVirtual(*block);
    }
    void virtualReset() noexcept
    {
        state_->events.reset();
        state_->audio.reset();
    }
    void virtualStop() noexcept
    {
        maxFrames_ = 0;
    }
    const char *clientName() const noexcept
    {
        return name_.c_str();
    }
    const char *settings()
    {
        auto data = Common::splitterSettings(config_);
        if (mode_ == WJN_NODE_MODE_JACK)
            data.insert("clientName", QString::fromStdString(name_));
        return encode(data);
    }
    bool restore(const QJsonObject &data)
    {
        if (data.isEmpty())
            return true;
        const auto next = Common::readSplitterSettings(data);
        if (!next || !apply(*next))
            return false;
        const auto name = data.value("clientName").toString().trimmed();
        if (!name.isEmpty() && !client_.isOpen() && mode_ == WJN_NODE_MODE_JACK)
        {
            name_ = name.toStdString();
            exactName_ = true;
        }
        return true;
    }
    void bind(void *object, EditCallback callback)
    {
        object_ = object;
        callback_ = callback;
    }
    const char *request(const QJsonObject &data)
    {
        const auto op = data.value("op").toString();
        bool ok = op == "state";
        if (op == "set")
        {
            const auto next = Common::readSplitterSettings(data.value("config").toObject());
            ok = next && apply(*next);
        }
        return encode({{"ok", ok}, {"config", Common::splitterSettings(config_)}, {"failed", failures_}});
    }

  private:
    const char *encode(const QJsonObject &data)
    {
        json_ = QJsonDocument(data).toJson(QJsonDocument::Compact);
        return json_.constData();
    }
    QJsonObject host(const QJsonObject &data)
    {
        const auto json = QJsonDocument(data).toJson(QJsonDocument::Compact);
        const auto *result = callback_(object_, json.constData());
        return result ? QJsonDocument::fromJson(QByteArray(result)).object() : QJsonObject{};
    }
    QStringList connections(uint32_t id) const
    {
        QStringList result;
        auto &api = Audio::JackApi::instance();
        for (size_t i = 0; i < state_->ports.size(); ++i)
            if (state_->descriptions[i].id == id)
            {
                const auto **peers = api.portGetConnections(state_->ports[i]->nativeHandle());
                if (peers)
                {
                    for (int j = 0; peers[j]; ++j)
                        result.append(QString::fromUtf8(peers[j]));
                    api.freeMemory(peers);
                }
                break;
            }
        return result;
    }

    std::unique_ptr<Routing> prepare(const Config &next)
    {
        auto routing = std::make_unique<Routing>(next, rate_);
        std::map<uint32_t, PortPtr> retained;
        if (state_)
            for (size_t i = 0; i < state_->ports.size(); ++i)
                retained.emplace(state_->descriptions[i].id, state_->ports[i]);
        for (const auto &port : routing->descriptions)
        {
            // Port names outlive all virtual descriptor reads.
            names_.try_emplace(port.id, port.name);
            if (!client_.isOpen())
                continue;
            if (const auto found = retained.find(port.id); found != retained.end())
            {
                routing->ports.push_back(found->second);
                continue;
            }
            auto added = std::make_shared<Audio::JackPort>();
            if (!added->registerPort(client_, port.name.c_str(),
                                     midi ? JACK_DEFAULT_MIDI_TYPE : JACK_DEFAULT_AUDIO_TYPE,
                                     port.output ? JackPortIsOutput : JackPortIsInput))
            {
                failures_.append(QString::fromStdString(name_ + ":" + port.name));
                return {};
            }
            routing->ports.push_back(std::move(added));
        }
        return routing;
    }
    bool apply(Config next)
    {
        failures_ = {};
        if (!next.valid() || next.sum != sum || next.midi != midi)
            return false;
        if (config_.samePorts(next))
            state_->setEnabled(next.enabledMask());
        else
        {
            auto candidate = prepare(next);
            if (!candidate)
                return false;
            // Retained JACK ports keep their handles and cables. Register all
            // new ports before publishing, then retire removed ports only once
            // the last process callback using the previous table has returned.
            state_.swap(candidate);
            if (client_.isActive())
            {
                published_.store(state_.get());
                while (readers_.load() != 0)
                    std::this_thread::yield();
            }
        }
        config_ = std::move(next);
        return true;
    }
    uint32_t mode_;
    Config config_;
    Audio::JackClient client_;
    std::string name_ = clientBase;
    bool exactName_{};
    double rate_ = 48000;
    uint32_t maxFrames_{};
    std::map<uint32_t, std::string> names_;
    std::unique_ptr<Routing> state_;
    std::atomic<Routing *> published_{};
    std::atomic<unsigned> readers_{};
    QPointer<Panel> editor_;
    QByteArray json_;
    QJsonArray failures_;
    void *object_{};
    EditCallback callback_{};
};
}

const char *wjn_get_node_api_version()
{
    return "4";
}
const char *wjn_get_node_name()
{
    return title;
}
const char *wjn_get_node_category()
{
    return "Signal Splitter";
}
WinJACKNexus::Node::INode *wjn_create_node()
{
    return wjn_create_node_v4(WJN_NODE_MODE_JACK);
}
void wjn_destroy_node(WinJACKNexus::Node::INode *node)
{
    delete node;
}
extern "C" WINJACK_NODE_API const char *wjn_get_node_client_id(WinJACKNexus::Node::INode *node)
{
    return node ? static_cast<Splitter *>(node)->clientName() : nullptr;
}
extern "C" WINJACK_NODE_API int wjn_show_node_gui(WinJACKNexus::Node::INode *node)
{
    return node && node->createWindow(nullptr);
}
const char *wjn_get_node_settings_json(WinJACKNexus::Node::INode *node)
{
    return node ? static_cast<Splitter *>(node)->settings() : nullptr;
}
int wjn_set_node_settings_json(WinJACKNexus::Node::INode *node, const char *json)
{
    if (!node || !json)
        return 0;
    const auto data = QJsonDocument::fromJson(QByteArray(json));
    return data.isObject() && static_cast<Splitter *>(node)->restore(data.object());
}
extern "C" WINJACK_NODE_API const char *wjn_rack_request(WinJACKNexus::Node::INode *node, const char *json)
{
    if (!node || !json)
        return nullptr;
    return static_cast<Splitter *>(node)->request(QJsonDocument::fromJson(QByteArray(json)).object());
}
extern "C" WINJACK_NODE_API void wjn_bind_splitter_host(WinJACKNexus::Node::INode *node, void *context,
                                                        EditCallback callback)
{
    if (node)
        static_cast<Splitter *>(node)->bind(context, callback);
}
#define WJN_NODE_MODULE_TYPE Splitter
#define WJN_NODE_MODULE_FEATURES WJN_NODE_HAS_GUI
#include <WinJACKNexus/Node/DualModeModuleV4.inc>
