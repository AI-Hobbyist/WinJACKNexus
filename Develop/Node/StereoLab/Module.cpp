// SPDX-License-Identifier: AGPL-3.0-only
#include "StereoLab.hpp"
#include <QJsonDocument>
#include <algorithm>
#include <cmath>
#include <new>

namespace StereoLab
{
void Model::publish(State next)
{
    if (next != state())
    {
        state_.store(next, std::memory_order_relaxed);
        emit changed();
    }
}

void Model::edit(Field field, int tick)
{
    if (field < Gain || field >= InputPeak || tick < 0 || tick > fields[field].steps)
        return;
    auto next = state();
    next.ticks[field] = uint8_t(tick);
    publish(next);
}

QByteArray Model::save() const
{
    const auto current = state();
    QJsonObject data{{"version", 1}};
    for (int i = 0; i < InputPeak; ++i)
        data.insert(fields[i].id, int(current.ticks[i]));
    return QJsonDocument(data).toJson(QJsonDocument::Compact);
}

bool Model::restore(const char *json)
{
    const auto data = QJsonDocument::fromJson(json).object();
    if (data.value("version").toInt() != 1)
        return false;
    State next;
    for (int i = 0; i < InputPeak; ++i)
    {
        const int tick = data.value(fields[i].id).toInt(-1);
        if (tick < 0 || tick > fields[i].steps)
            return false;
        next.ticks[i] = uint8_t(tick);
    }
    publish(next);
    return true;
}

void Model::resetMeters()
{
    for (auto &peak : peaks_)
        peak.store(0, std::memory_order_relaxed);
}

void Model::process(WjnNodeProcessV1 &block)
{
    // Bind by stable port ID, independent of the order of the host's buffer arrays.
    const float *in[2]{};
    float *out[2]{};
    for (uint32_t i = 0; i < block.audioInputCount; ++i)
    {
        const auto &port = block.audioInputs[i];
        if ((port.portId == 1 || port.portId == 2) && port.channels && port.samples)
            in[port.portId - 1] = port.samples[0];
    }
    for (uint32_t i = 0; i < block.audioOutputCount; ++i)
    {
        const auto &port = block.audioOutputs[i];
        if ((port.portId == 3 || port.portId == 4) && port.channels && port.samples)
            out[port.portId - 3] = port.samples[0];
    }
    const auto current = state();
    const auto &ticks = current.ticks;
    const float gain = std::pow(10.0f, float(current.gainDb()) / 20.0f);
    const float mix = ticks[Bypass] ? 0.0f : ticks[Mix] * 0.01f;
    const float width = ticks[Mode] == 1 ? 0.0f : ticks[Width] * (ticks[Mode] == 2 ? -0.01f : 0.01f);
    float inputPeak = 0, outputPeak = 0;
    for (uint32_t i = 0; i < block.frames; ++i)
    {
        const float left = in[0] ? in[0][i] : 0;
        const float right = in[1] ? in[1][i] : 0;
        const float mid = (left + right) * 0.5f;
        const float side = (left - right) * 0.5f * width;
        const float wetL = gain * (mid + side);
        const float wetR = gain * (mid - side) * (ticks[Invert] ? -1.0f : 1.0f);
        const float resultL = std::lerp(left, wetL, mix);
        const float resultR = std::lerp(right, wetR, mix);
        if (out[0])
            out[0][i] = resultL;
        if (out[1])
            out[1][i] = resultR;
        inputPeak = std::max({inputPeak, std::abs(left), std::abs(right)});
        outputPeak = std::max({outputPeak, std::abs(resultL), std::abs(resultR)});
    }
    peaks_[0].store(inputPeak, std::memory_order_relaxed);
    peaks_[1].store(outputPeak, std::memory_order_relaxed);
}

class Node final : public WinJACKNexus::Node::INode
{
  public:
    Model model;
    QPointer<QWidget> editor, sidebar;
    QByteArray settings, response;
    uint32_t maxFrames{};

    WinJACKNexus::Node::NodeInfo info() const noexcept override
    {
        return {"Stereo Lab", "Tools", "1.0", "WinJACKNexus", "Stereo routing and level demo"};
    }
    bool init() noexcept override
    {
        return false;
    } // VIRT uses prepare().
    void shutdown() noexcept override
    {
        delete sidebar.data();
        destroyWindow(nullptr);
    }
    ~Node() override
    {
        shutdown();
    }
    HWND createWindow(HWND) noexcept override
    {
#ifdef WJN_STEREO_LAB_PANEL_ONLY
        return nullptr;
#else
        if (!editor)
            editor = makeEditor(model);
        editor->showNormal();
        editor->raise();
        editor->activateWindow();
        return reinterpret_cast<HWND>(editor->winId());
#endif
    }
    void destroyWindow(HWND) noexcept override
    {
        delete editor.data();
    }
};

constexpr std::array<const char *, 4> ports{"In L", "In R", "Out L", "Out R"};
}

using Instance = StereoLab::Node;
using INode = WinJACKNexus::Node::INode;

const char *wjn_get_node_api_version()
{
    return "4";
}
const char *wjn_get_node_name()
{
    return "Stereo Lab";
}
const char *wjn_get_node_category()
{
    return "Tools";
}
int32_t wjn_get_node_metadata_v4(WjnNodeMetadataV4 *data)
{
    if (!data || data->structSize != sizeof(*data))
        return 0;
    *data = {sizeof(*data),
             WJN_NODE_METADATA_VERSION,
             WJN_NODE_VIRT_NODE,
             StereoLab::hasEditor ? WJN_NODE_HAS_GUI : 0u,
             {0, 0}};
    return 1;
}
INode *wjn_create_node_v4(uint32_t mode)
{
    return mode == WJN_NODE_MODE_VIRT ? new (std::nothrow) Instance : nullptr;
}
INode *wjn_create_node()
{
    return nullptr;
}
void wjn_destroy_node(INode *node)
{
    delete node;
}

const WjnNodeVirtualApiV1 *wjn_get_node_virtual_api_v1()
{
    static const WjnNodeVirtualApiV1 api{
        sizeof(api),
        WJN_NODE_VIRTUAL_API_VERSION,
        [](void *node) -> uint32_t { return node ? uint32_t(StereoLab::ports.size()) : 0; },
        [](void *node, uint32_t index, WjnNodePortV1 *port) -> int32_t {
            if (!node || !port || port->structSize != sizeof(*port) || index >= StereoLab::ports.size())
                return 0;
            const uint32_t direction = index < 2 ? WJN_NODE_PORT_INPUT : WJN_NODE_PORT_OUTPUT;
            *port = {sizeof(*port), index + 1, direction, WJN_NODE_PORT_AUDIO, 1, 0, StereoLab::ports[index]};
            return 1;
        },
        [](void *node, const WjnNodePrepareV1 *context) -> int32_t {
            if (!node || !context || context->structSize != sizeof(*context) || !context->maxFrames ||
                !std::isfinite(context->sampleRate) || context->sampleRate <= 0)
                return 0;
            auto &instance = *static_cast<Instance *>(node);
            instance.maxFrames = context->maxFrames;
            instance.model.resetMeters();
            return 1;
        },
        [](void *node, WjnNodeProcessV1 *block) {
            auto *instance = static_cast<Instance *>(node);
            if (instance && block && block->structSize == sizeof(*block) &&
                block->frames <= instance->maxFrames && (!block->audioInputCount || block->audioInputs) &&
                (!block->audioOutputCount || block->audioOutputs))
                instance->model.process(*block);
        },
        [](void *node) {
            if (node)
                static_cast<Instance *>(node)->model.resetMeters();
        },
        [](void *node) {
            if (node)
                static_cast<Instance *>(node)->maxFrames = 0;
        }};
    return &api;
}

#ifndef WJN_STEREO_LAB_PANEL_ONLY
QWidget *wjn_create_settings_widget(INode *node, QWidget *parent)
{
    auto *instance = static_cast<Instance *>(node);
    if (!instance)
        return nullptr;
    if (!instance->sidebar)
        instance->sidebar = StereoLab::makeSidebar(instance->model, parent);
    return instance->sidebar.data();
}
void wjn_destroy_settings_widget(INode *node, QWidget *widget)
{
    if (node && static_cast<Instance *>(node)->sidebar == widget)
        delete widget;
}
#endif
const char *wjn_get_node_settings_json(INode *node)
{
    auto *instance = static_cast<Instance *>(node);
    if (!instance)
        return nullptr;
    instance->settings = instance->model.save();
    return instance->settings.constData();
}
int wjn_set_node_settings_json(INode *node, const char *json)
{
    return node && json && static_cast<Instance *>(node)->model.restore(json);
}
extern "C" WINJACK_NODE_API const char *wjn_rack_request(INode *node, const char *json)
{
    auto *instance = static_cast<Instance *>(node);
    if (!instance || !json)
        return nullptr;
    const auto reply = instance->model.request(QJsonDocument::fromJson(json).object());
    instance->response = QJsonDocument(reply).toJson(QJsonDocument::Compact);
    return instance->response.constData();
}

#ifndef WJN_STEREO_LAB_PANEL_ONLY
uint32_t wjn_get_node_i18n_api_version()
{
    return WJN_NODE_I18N_API_VERSION;
}
const char *wjn_get_node_i18n_descriptor_json()
{
    return R"json({"descriptorVersion":1,"i18nApiVersion":1,"moduleId":"wjn-stereo-lab",
        "domains":["stereoLab"],"locatePath":"locate","catalogVersion":1,
        "displayNameKey":{"domain":"stereoLab","key":"name"}})json";
}
#endif
