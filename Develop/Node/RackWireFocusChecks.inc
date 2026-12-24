// SPDX-License-Identifier: AGPL-3.0-only
    void wireFocus()
    {
        root = addCabinet(main, QStringLiteral("主总线"));
        voice = addCabinet(root, QStringLiteral("麦克风"));
        space = addCabinet(root, QStringLiteral("监听"));
        auto *room = addCabinet(space, QStringLiteral("乐器"));
        for (auto *graph : {root, voice, space})
        {
            addInputs(graph, 4);
            for (int i = 2; i < 4; ++i)
                expect(graph->addInterfaceNode("audio_out", {}), "four outputs");
            expect(graph->addInterfaceNode("midi_out", {}), "MIDI return");
        }
        comp = insert(voice, "mod_compressor");
        eq = insert(space, "mod_parametric_eq");
        const auto splitMidi = insert(room, "mod_midi_spilit");
        for (int i = 0; i < 4; ++i)
        {
            wire(root, boundary(root, "audio_in", i), boundary(voice, "audio_in", i));
            wire(voice, boundary(voice, "audio_in", i), port(voice, comp, false, i));
            wire(voice, port(voice, comp, true, i), boundary(voice, "audio_out", i));
            if (i)
                wire(root, boundary(voice, "audio_out", i), boundary(space, "audio_in", i));
            wire(space, boundary(space, "audio_in", i), port(space, eq, false, i));
            wire(space, port(space, eq, true, i), boundary(space, "audio_out", i));
            wire(root, boundary(space, "audio_out", i), boundary(root, "audio_out", i));
        }
        wire(root, boundary(root, "midi_in", 0), boundary(voice, "midi_in", 0));
        wire(voice, boundary(voice, "midi_in", 0), boundary(voice, "midi_out", 0));
        wire(root, boundary(voice, "midi_out", 0), boundary(space, "midi_in", 0));
        wire(room, boundary(room, "midi_in", 0), port(room, splitMidi, false, 0));
        const auto source = endpoint(root, boundary(voice, "audio_out", 0));
        const auto dest = endpoint(root, boundary(space, "audio_in", 0));
        showRack(root->sceneContext().id, 1400, 814);
        rack->setRear(true);
        settle(100);
        auto connectDrag = [&](const Endpoint &from, const Endpoint &to) {
            const auto a = center(from), b = center(to);
            mouse(QEvent::MouseButtonPress, a);
            mouse(QEvent::MouseMove, (a + b) / 2);
            mouse(QEvent::MouseMove, b);
            mouse(QEvent::MouseButtonRelease, b);
            expect(session->connection(from) && session->connection(from)->target == to,
                   "real EXT drag and commit");
        };
        connectDrag(source, dest);
        QTest::keyClick(rack, Qt::Key_Escape);
        settle(640);
        const auto all = session->wires();
        const auto normal = capture(rack, "53-sibling-wires");
        const UI::Controls::RackStyle style(*rack);
        // Use the true painted section in the gap between the two cabinets.
        QPoint cross;
        for (int x = 688; x < 699 && cross.isNull(); ++x)
            for (int y = 192; y < rack->height() - 90; ++y)
                if (normal.pixelColor(QPoint(x, y) * rack->devicePixelRatioF()).rgb() ==
                    style.cableAudio.rgb())
                {
                    cross = QPoint(x, y);
                    break;
                }
        expect(!cross.isNull(), "painted cross-cabinet audio lead");
        QTest::mouseClick(rack, Qt::LeftButton, {}, cross);
        settle();
        const auto isolated = capture(rack, "54-selected-wire");
        auto pixels = [&](const QImage &image, QColor color) {
            int count = 0;
            for (int y = 130; y < image.height() - 72; ++y)
                for (int x = 0; x < image.width(); ++x)
                    count += image.pixelColor(x, y).rgb() == color.rgb();
            return count;
        };
        const int original = pixels(normal, style.cableAudio);
        const int faded = pixels(isolated, style.cableAudio);
        const int focus = pixels(isolated, style.cableFocus);
        report(QString("Audio pixels %1 -> %2, selected %3").arg(original).arg(faded).arg(focus));
        expect(focus > 30 && original > 500 && faded < original / 2 && session->wires() == all,
               "selection isolates the cable and leaves the topology alone");
        QTest::keyClick(rack, Qt::Key_Escape);
        settle();
        const auto restored = capture(rack, "55-cleared-wire");
        expect(pixels(restored, style.cableAudio) > original * 9 / 10 && session->wires() == all,
               "escape restores the original cable colors");
        const auto to = center(dest);
        const QPoint blank(1160, rack->height() - 140);
        mouse(QEvent::MouseButtonPress, to);
        mouse(QEvent::MouseMove, blank);
        mouse(QEvent::MouseButtonRelease, blank);
        expect(!session->connection(source), "disconnect a direct sibling route");
        expect(session->undo() && session->connection(source) && session->undo(true) &&
                   !session->connection(source),
               "sibling undo and redo");
        wire(root, source.port, dest.port);
        settle(100);
        expect(session->wires().size() == all.size(), "restore from the shared parent graph");
        showRack(space->sceneContext().id, 1400, 814);
        rack->setRear(true);
        settle(180);
        const auto send = endpoint(space, boundary(space, "midi_in", 0));
        const auto receive = endpoint(space, boundary(room, "midi_in", 0));
        connectDrag(send, receive);
        constexpr unsigned frames = 128;
        auto &dsp = graph();
        expect(dsp.begin(frames), "MIDI block");
        const uint8_t note[] = {0x94, 60, 87};
        expect(dsp.appendMidi(dsp.slot(boundary(root, "midi_in", 0)), {37, 3, note}, frames),
               "MIDI from parent");
        dsp.process(frames, 0);
        const auto events = dsp.midi(dsp.slot(port(room, splitMidi, true, 4)));
        expect(events && events->eventCount == 1 && events->events[0].frame == 37 &&
                   events->events[0].data[2] == 87,
               "sibling and nested EXT delivery");
        capture(rack, "56-midi-focus");
        expect(space->editConnection(send.port, receive.port, false), "disconnect in nested graph");
        settle(80);
        expect(!session->connection(send) && session->undo() && session->connection(send),
               "nested link history is shared");
        const auto generation = session->generation();
        const auto start = center(send);
        mouse(QEvent::MouseButtonPress, start);
        mouse(QEvent::MouseMove, start + QPoint(50, 80));
        main->newProject();
        settle();
        mouse(QEvent::MouseButtonRelease, blank);
        expect(session->generation() != generation && session->wires().empty() && !session->undo() &&
                   !rack->socketCenter(send),
               "invalidated drag and history do not affect a new graph");
        report(
            "PASS selected cable opacity, siblings and third-level routing, history, stale gesture invalidation");
    }
