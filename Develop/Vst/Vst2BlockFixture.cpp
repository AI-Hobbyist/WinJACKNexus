// Offline VST2 block/state fixture. SPDX-License-Identifier: AGPL-3.0-only
#include "pluginterfaces/vst2.x/aeffectx.h"
#include <array>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <atomic>
#include "RackFixtureEditor.hpp"

namespace
{
AEffect effect{};
audioMasterCallback host{};
std::atomic<float> gain{0.5F};
float savedGain = 0.5F;
RackFixtureEditor editor;
ERect editorSize{0, 0, 70, 220};
double rate = 48000;
std::array<int, 1024> offsets{};
int events{};
VstIntPtr VSTCALLBACK dispatch(AEffect *, VstInt32 opcode, VstInt32, VstIntPtr value, void *pointer,
                               float option)
{
    switch (opcode)
    {
    case effOpen:
    case effClose:
    case effMainsChanged:
        return 1;
    case effGetPlugCategory:
        return kPlugCategEffect;
    case effGetNumMidiInputChannels:
        return 1;
    case effSetSampleRate:
        rate = option;
        return 1;
    case effGetParamName:
        std::memcpy(pointer, "Gain", 5);
        return 1;
    case effGetParamDisplay:
        std::snprintf(static_cast<char *>(pointer), 8, "%.2f", gain.load());
        return 1;
    case effCanBeAutomated:
        return 1;
    case effEditGetRect:
        *static_cast<ERect **>(pointer) = &editorSize;
        return 1;
    case effEditOpen:
        editor.attach(static_cast<HWND>(pointer), [] {
            gain = 0.75F;
            host(&effect, audioMasterAutomate, 0, 0, nullptr, gain.load());
        });
        return 1;
    case effEditClose:
        editor.detach();
        return 1;
    case effGetChunk:
        savedGain = gain.load();
        *static_cast<void **>(pointer) = &savedGain;
        return sizeof(savedGain);
    case effSetChunk:
        if (value == sizeof(savedGain))
        {
            std::memcpy(&savedGain, pointer, sizeof(savedGain));
            gain = savedGain;
        }
        return 1;
    case effProcessEvents: {
        auto *block = static_cast<VstEvents *>(pointer);
        events = 0;
        for (int index = 0; index < block->numEvents && events < int(offsets.size()); ++index)
            if (block->events[index]->type == kVstMidiType)
                offsets[events++] = block->events[index]->deltaFrames;
        return 1;
    }
    default:
        return 0;
    }
}
void VSTCALLBACK process(AEffect *, float **inputs, float **outputs, VstInt32 frames)
{
    const auto *time =
        reinterpret_cast<const VstTimeInfo *>(host(&effect, audioMasterGetTime, 0, 0, nullptr, 0));
    const auto position = time ? uint64_t(time->samplePos) : 0;
    for (int frame = 0; frame < frames; ++frame)
    {
        outputs[0][frame] = inputs[0][frame] * gain + float(rate / 1000000);
        outputs[1][frame] = float(position % 1000 + frame);
    }
    for (int index = 0; index < events; ++index)
        if (offsets[index] >= 0 && offsets[index] < frames)
            outputs[1][offsets[index]] = float(1000 + offsets[index]);
    events = 0;
}
}
extern "C" __declspec(dllexport) AEffect *VSTPluginMain(audioMasterCallback callback)
{
    host = callback;
    gain = 0.5F;
    effect = {};
    effect.magic = kEffectMagic;
    effect.dispatcher = dispatch;
    effect.processReplacing = process;
    effect.numInputs = 2;
    effect.numOutputs = 2;
    effect.flags = effFlagsCanReplacing | effFlagsProgramChunks | effFlagsHasEditor;
    effect.version = 1;
    effect.numParams = 1;
    if (GetEnvironmentVariableW(L"WJN_RACK_FIXTURE_INSTRUMENT", nullptr, 0))
    {
        effect.flags |= effFlagsIsSynth;
        effect.flags &= ~effFlagsHasEditor;
        effect.numParams = 0;
    }
    effect.getParameter = [](AEffect *, VstInt32) {
        return gain.load();
    };
    effect.setParameter = [](AEffect *, VstInt32, float value) {
        gain = value;
    };
    effect.uniqueID = 0x574a5335;
    return &effect;
}
