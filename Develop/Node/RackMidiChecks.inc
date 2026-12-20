// SPDX-License-Identifier: AGPL-3.0-only
    void midiPanels()
    {
        root = addCabinet(main, QStringLiteral("乐器路由"));
        voice = addCabinet(root, QStringLiteral("空机架"));
        for (auto *owner : {root, voice})
            for (const char *kind : {"audio_in", "audio_out"})
                for (int i = 0; i < 2; ++i)
                    removeInterface(owner, boundary(owner, kind, 0));
        removeInterface(voice, boundary(voice, "midi_in", 0));
        expect(root->addInterfaceNode("midi_out", {}), "return MIDI pair");
        const auto context = root->sceneContext().id;
        showRack(context, 1420, 745);
        const auto send = endpoint(root, boundary(root, "midi_in", 0));
        const auto receive = endpoint(root, boundary(root, "midi_out", 0));
        const auto *io = session->device(context, "@io");
        expect(session->device(voice->sceneContext().id, "@io")->sockets.empty() && io &&
                   io->sockets.size() == 4 &&
                   std::all_of(io->sockets.begin(), io->sockets.end(),
                               [](const auto &p) { return p.kind == Patchbay::Core::PortKind::midi; }),
               "pure MIDI cabinet and empty sibling have no audio sockets");
        rack->setRear(true);
        settle(80);
        const auto key = [&](Qt::Key code, Qt::KeyboardModifiers modifiers = {}) {
            QTest::keyClick(rack, code, modifiers);
            settle(35);
        };
        key(Qt::Key_Tab);
        key(Qt::Key_Tab);
        key(Qt::Key_Return);
        key(Qt::Key_Right);
        key(Qt::Key_Space);
        expect(session->connection(send) && session->connection(send)->target == receive &&
                   root->logicalConnections().size() == 1,
               "keyboard plugs the two accessible MIDI sockets");
        capture(rack, "50-midi-paired");
        key(Qt::Key_Delete);
        expect(!session->connection(send) && root->logicalConnections().empty(),
               "keyboard removes the same cable");
        key(Qt::Key_Z, Qt::ControlModifier);
        expect(session->connection(send), "keyboard restores a MIDI route");
        key(Qt::Key_Y, Qt::ControlModifier);
        expect(!session->connection(send), "redo the disconnect");
        key(Qt::Key_Escape);
        const auto channels = insert(root, "mod_midi_spilit");
        const auto matrix = insert(root, "mod_midi_matrix");
        wire(root, send.port, port(root, channels, false, 0));
        wire(root, port(root, channels, true, 15), port(root, matrix, false, 0));
        session->refresh();
        rack->setRear(false);
        rack->raise();
        rack->activateWindow();
        settle(100);
        auto &dsp = graph();
        const auto velocity = [](int i) {
            return 7 + 8 * i;
        };
        const auto block = [&] {
            constexpr uint32_t frames = 256;
            if (!dsp.begin(frames))
                expect(false, "MIDI input block");
            for (int i = 0; i < 16; ++i)
            {
                const uint8_t note[] = {uint8_t(0x90 + i), uint8_t(40 + i), uint8_t(velocity(i))};
                if (!dsp.appendMidi(dsp.slot(send.port), {uint32_t(14 + i), 3, note}, frames))
                    expect(false, "append one note on each channel");
            }
            dsp.process(frames, position);
            position += frames;
        };
        QObject::connect(&sampleClock, &QTimer::timeout, &sampleClock, block);
        sampleClock.start(1000 / UI::ApplicationSettings::instance().frameRate());
        settle(175);
        for (int i = 0; i < 16; ++i)
        {
            const auto id = port(root, channels, true, i);
            auto *data = dsp.midi(dsp.slot(id));
            const auto *sample = session->reading(context, id);
            expect(data && data->eventCount == 1 && data->events[0].frame == 14 + i &&
                       data->events[0].data[2] == velocity(i),
                   "MIDI Split preserves frame and velocity");
            expect(sample && sample->active && qRound(sample->heldPeak * 127) == velocity(i),
                   "MIDI Split velocity and channel agree");
        }
        expect(session->reading(context, send.port)->active, "MIDI activity on the internal send");
        capture(rack, "51-midi-velocity");
        sampleClock.stop();
        auto *entry = rackControl(matrix, "rack.editor");
        expect(entry->isEnabled() && !rack->findChild<QWidget *>("route-0-0"),
               "matrix front has an editor entry without an embedded matrix");
        const auto before = session->wires();
        QTest::mouseClick(entry, Qt::LeftButton);
        settle(170);
        QWidget *editor{};
        for (auto *widget : QApplication::topLevelWidgets())
            if (widget->isVisible() && widget->findChild<QWidget *>("route-0-0"))
                editor = widget;
        expect(editor && editor->findChild<QWidget *>("route-15-15") && session->wires() == before &&
                   host.loadedModuleNodes_.size() == 2,
               "the original standalone MIDI matrix editor is active");
        editor->move(editor->screen()->availableGeometry().center() - editor->rect().center());
        capture(editor, "52-midi-matrix");
        expect(!session->reading(context, send.port)->active, "activity decays after the last note");
        report("PASS MIDI-only EXT, empty cabinet, keyboard patching, 16 velocity meters, Matrix editor");
    }
