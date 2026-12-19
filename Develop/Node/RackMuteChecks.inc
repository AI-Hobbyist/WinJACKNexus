// SPDX-License-Identifier: AGPL-3.0-only
    void muteRouting()
    {
        root = addCabinet(main, QStringLiteral("总线"));
        voice = addCabinet(root, QStringLiteral("监听"));
        for (auto *cabinet : {root, voice})
            expect(cabinet->addInterfaceNode("midi_out", {}), "MIDI return");
        for (const char *type : {"audio", "midi"})
        {
            const auto input = Id(type) + "_in";
            const auto output = Id(type) + "_out";
            wire(root, boundary(root, input.c_str(), 0), boundary(voice, input.c_str(), 0));
            wire(root, boundary(voice, output.c_str(), 0), boundary(root, output.c_str(), 0));
            wire(voice, boundary(voice, input.c_str(), 0), boundary(voice, output.c_str(), 0));
        }
        wire(root, boundary(root, "audio_in", 1), boundary(root, "audio_out", 1));
        const auto context = voice->sceneContext().id;
        const auto channels = insert(voice, "mod_midi_spilit");
        expect(voice->addInterfaceNode("midi_in", {}), "second MIDI path");
        wire(voice, boundary(voice, "midi_in", 1), port(voice, channels, false, 0));
        showRack(context, 1392, 736);
        const auto before = session->wires();
        auto &dsp = graph();
        const auto audio = [&](PatchbayCanvas *owner, const char *type, int index = 0) {
            return dsp.audio(dsp.slot(boundary(owner, type, index)));
        };
        const auto messages = [&](const Id &portId) {
            return dsp.midi(dsp.slot(portId));
        };
        constexpr unsigned frames = 256;
        using Message = std::array<unsigned char, 3>;
        auto process = [&](std::initializer_list<Message> input, bool device = false) {
            expect(dsp.begin(frames), "virtual routing block");
            for (int i = 0; i < 2; ++i)
                std::fill_n(audio(root, "audio_in", i), frames, 0.5f);
            const auto send = device ? boundary(voice, "midi_in", 1) : boundary(root, "midi_in", 0);
            uint32_t at = 13;
            for (const auto &event : input)
                expect(dsp.appendMidi(dsp.slot(send), {at++, 3, event.data()}, frames),
                       "MIDI events stored at their actual offsets");
            dsp.process(frames, position);
            position += frames;
            expect(audio(root, "audio_out", 1)[0] == 0.5f && audio(root, "audio_out", 1)[frames - 1] == 0.5f,
                   "unrelated path untouched");
            return messages(device ? port(voice, channels, true, 4) : boundary(root, "midi_out", 0));
        };
        auto initial =
            process({{0x92, 61, 90}, {0xb6, 64, 127}, {0x93, 41, 80}, {0x93, 41, 0}, {0xb8, 1, 55}});
        expect(initial->eventCount == 5 && initial->events[1].frame == 14,
               "normal notes, sustain, completed note and unrelated control");
        expect(voice->addInterfaceNode("audio_out", {}), "append an unrelated port");
        session->refresh();
        expect(session->setMuted(context, "@io", true), "mute nested Rack I/O");
        auto released = process({{0x99, 62, 127}});
        expect(released->eventCount == 2 && !released->dropped && released->events[0].frame == 0 &&
                   released->events[1].frame == 0 && released->events[0].data[0] == 0x82 &&
                   released->events[0].data[1] == 61 && released->events[1].data[0] == 0xb6 &&
                   released->events[1].data[1] == 64 && !released->events[1].data[2],
               "only held note and sustain released after graph edit");
        for (unsigned i = 0; i < frames; ++i)
        {
            const float gain = std::max(0.f, 1.f - float(i + 1) / 240);
            expect(std::abs(audio(voice, "audio_in")[i] - 0.5f * gain) < 1e-6f,
                   "5 ms sample-accurate interface fade");
        }
        const auto saved = Rack::Layout::read(main->rackLayout().save());
        expect(saved.muted(context, "@io") && !saved.muted(root->sceneContext().id, "@io") &&
                   !Rack::Layout::read({}).muted(context, "@io"),
               "independent cabinet mute, old projects default on");
        expect(!process({{0x90, 35, 127}})->eventCount && audio(root, "audio_out")[0] == 0,
               "next block is entirely silent, no second release");
        expect(session->setMuted(context, "@io", false), "restore Rack I/O");
        expect(!process({})->eventCount && audio(root, "audio_out")[255] == 0.5f,
               "restoring signal never replays muted notes");
        expect(process({{0x94, 71, 105}}, true)->eventCount == 1, "note reaches MIDI Split channel 5");
        expect(session->setMuted(context, channels, true), "mute a processor without native bypass");
        const auto channelOff = process({{0x94, 66, 90}}, true);
        expect(channelOff->eventCount == 1 && channelOff->events[0].data[0] == 0x84 &&
                   channelOff->events[0].data[1] == 71,
               "processor output releases once without duplicates");
        expect(!process({}, true)->eventCount, "muted channel stays idle");
        expect(session->setMuted(context, channels, false) && !process({}, true)->eventCount,
               "no replay on processor unmute");
        session->refresh();
        expect(session->wires() == before && host.loadedModuleNodes_.size() == 1,
               "muting never changes connections or instances");
    }
