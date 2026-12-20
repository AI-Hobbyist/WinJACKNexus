// Offline VST3 block/state fixture. SPDX-License-Identifier: AGPL-3.0-only
#include "public.sdk/source/vst/vstsinglecomponenteffect.h"
#include "public.sdk/source/main/pluginfactory.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "public.sdk/source/common/pluginview.h"
#include "RackFixtureEditor.hpp"

using namespace Steinberg;
using namespace Steinberg::Vst;
namespace
{
class Editor final : public CPluginView
{
  public:
    explicit Editor(EditController &owner) : owner_(owner)
    {
        setRect({0, 0, 220, 70});
    }
    tresult PLUGIN_API isPlatformTypeSupported(FIDString type) override
    {
        return type && std::strcmp(type, kPlatformTypeHWND) == 0 ? kResultTrue : kResultFalse;
    }
    void attachedToParent() override
    {
        editor_.attach(static_cast<HWND>(systemWindow), [this] {
            owner_.beginEdit(100);
            owner_.setParamNormalized(100, 0.75);
            owner_.performEdit(100, 0.75);
            owner_.endEdit(100);
        });
    }
    void removedFromParent() override
    {
        editor_.detach();
    }

  private:
    EditController &owner_;
    RackFixtureEditor editor_;
};

class BlockFixture final : public SingleComponentEffect
{
  public:
    static FUnknown *create(void *)
    {
        return static_cast<IComponent *>(new BlockFixture);
    }
    tresult PLUGIN_API initialize(FUnknown *context) override
    {
        const auto result = SingleComponentEffect::initialize(context);
        if (result != kResultOk)
            return result;
        addAudioInput(STR16("Input"), SpeakerArr::kStereo);
        addAudioOutput(STR16("Output"), SpeakerArr::kStereo);
        addEventInput(STR16("MIDI"));
        parameters.addParameter(STR16("Gain"), nullptr, 0, 0.5, ParameterInfo::kCanAutomate, 100);
        parameters.addParameter(STR16("Mute"), nullptr, 1, 0, ParameterInfo::kCanAutomate, 101);
        auto *mode = new StringListParameter(STR16("Mode"), 102);
        mode->appendString(STR16("A"));
        mode->appendString(STR16("B"));
        mode->appendString(STR16("C"));
        parameters.addParameter(mode);
        parameters.addParameter(STR16("Steps"), nullptr, 4, 0, ParameterInfo::kCanAutomate, 103);
        parameters.addParameter(STR16("Readback"), nullptr, 0, 0.5, ParameterInfo::kIsReadOnly, 104);
        parameters.addParameter(STR16("Bypass"), nullptr, 1, 0,
                                ParameterInfo::kCanAutomate | ParameterInfo::kIsBypass, 105);
        return kResultOk;
    }
    IPlugView *PLUGIN_API createView(FIDString) override
    {
        return new Editor(*this);
    }
    tresult PLUGIN_API setProcessing(TBool) override
    {
        return kResultOk;
    }
    tresult PLUGIN_API getState(IBStream *stream) override
    {
        return stream ? stream->write(&gain_, sizeof(gain_)) : kInvalidArgument;
    }
    tresult PLUGIN_API setState(IBStream *stream) override
    {
        if (!stream || stream->read(&gain_, sizeof(gain_)) != kResultOk)
            return kInvalidArgument;
        setParamNormalized(100, gain_);
        return kResultOk;
    }
    tresult PLUGIN_API setComponentState(IBStream *stream) override
    {
        return setState(stream);
    }
    tresult PLUGIN_API getEditorState(IBStream *stream) override
    {
        return getState(stream);
    }
    tresult PLUGIN_API setEditorState(IBStream *stream) override
    {
        return setState(stream);
    }
    tresult PLUGIN_API process(ProcessData &data) override
    {
        if (!data.numOutputs || !data.outputs[0].channelBuffers32)
            return kResultOk;
        if (auto *changes = data.inputParameterChanges)
        {
            for (int32 i = 0; i < changes->getParameterCount(); ++i)
            {
                auto *queue = changes->getParameterData(i);
                int32 offset{};
                ParamValue value{};
                if (!queue || queue->getPointCount() <= 0 ||
                    queue->getPoint(queue->getPointCount() - 1, offset, value) != kResultOk)
                    continue;
                if (queue->getParameterId() == 100)
                    gain_ = float(value);
                if (queue->getParameterId() == 101)
                    mute_ = value >= 0.5;
                if (queue->getParameterId() == 105)
                    bypass_ = value >= 0.5;
            }
        }
        if (auto *changes = data.outputParameterChanges)
        {
            int32 index{};
            if (auto *queue = changes->addParameterData(104, index))
                queue->addPoint(0, gain_, index);
        }
        auto **outputs = data.outputs[0].channelBuffers32;
        auto **inputs = data.numInputs ? data.inputs[0].channelBuffers32 : nullptr;
        const auto position =
            data.processContext ? uint64(data.processContext->projectTimeSamples) : 0;
        for (int32 frame = 0; frame < data.numSamples; ++frame)
        {
            const auto dry = inputs && inputs[0] ? inputs[0][frame] : 0.0F;
            outputs[0][frame] = bypass_ ? dry
                                : mute_ ? 0.0F
                                        : dry * gain_ + float(processSetup.sampleRate / 1000000);
            outputs[1][frame] = float(position % 1000 + frame);
        }
        if (data.inputEvents)
        {
            for (int32 index = 0; index < data.inputEvents->getEventCount(); ++index)
            {
                Event event{};
                if (data.inputEvents->getEvent(index, event) == kResultOk &&
                    event.sampleOffset >= 0 && event.sampleOffset < data.numSamples)
                    outputs[1][event.sampleOffset] = float(1000 + event.sampleOffset);
            }
        }
        data.outputs[0].silenceFlags = 0;
        return kResultOk;
    }

  private:
    float gain_ = 0.5F;
    bool mute_{}, bypass_{};
};
}
BEGIN_FACTORY_DEF("WinJACKNexus fixture", "", "")
DEF_CLASS2(INLINE_UID(0x12345678, 0x11223344, 0x55667788, 0x1234abcd), PClassInfo::kManyInstances,
           kVstAudioEffectClass, "S5 Block Fixture", 0,
           GetEnvironmentVariableW(L"WJN_RACK_FIXTURE_INSTRUMENT", nullptr, 0) ? "Instrument|Synth" : "Fx",
           "1.0", kVstVersionString,
           BlockFixture::create)
END_FACTORY
extern "C" __declspec(dllexport) bool InitDll()
{
    return true;
}
extern "C" __declspec(dllexport) bool ExitDll()
{
    return true;
}
