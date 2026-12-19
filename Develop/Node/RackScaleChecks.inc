// SPDX-License-Identifier: AGPL-3.0-only
    void rearHardware()
    {
        root = addCabinet(main, QStringLiteral("舞台"));
        voice = addCabinet(root, QStringLiteral("录音"));
        split = insert(root, "mod_signal_splitter");
        sum = insert(root, "mod_signal_sum");
        const auto gain = insert(root, "wjn_signal_switch_gain_stereo");
        const auto midi = insert(root, "mod_midi_splitter");
        const auto channels = insert(voice, "mod_midi_spilit");
        const auto matrix = insert(voice, "mod_midi_matrix");
        showRack(root->sceneContext().id, 1400, 1016);
        rack->setRear(true);
        settle();
        auto jack = [&](PatchbayCanvas *owner, const Id &id, bool output, int n) {
            return endpoint(owner, port(owner, id, output, n));
        };
        const auto input = jack(root, gain, false, 0);
        const auto output = jack(root, gain, true, 1);
        const auto source = jack(root, sum, true, 0);
        const auto first = center(input);
        const auto last = center(output);
        expect(first.x() < 100 && last.x() - first.x() < 185 && first.y() == last.y(),
               "stereo input and output packed against the left ear");
        expect(center(jack(root, split, false, 0)).x() < 105 &&
                   center(jack(root, split, true, 3)).x() < 390 &&
                   center(jack(root, sum, false, 0)).x() < 105 && center(jack(root, sum, true, 1)).x() < 390,
               "split and merge align their short banks to the left");
        const auto tail = jack(voice, channels, true, 15);
        const auto head = jack(voice, channels, false, 0);
        expect(std::abs(center(tail).x() - center(head).x()) <= 5 && center(tail).y() > center(head).y(),
               "the single-port continuation begins at the same left margin");
        const auto blank = capture(rack, "62-hardware");
        auto pixel = [&](QPoint point) {
            return blank.pixelColor(point * rack->devicePixelRatioF());
        };
        const UI::Controls::RackStyle style(*rack);
        expect(pixel(first + QPoint(-15, 13)) == style.rear, "socket surround uses device finish");
        int holes = 0, blades = 0;
        for (int y = first.y() - 45; y <= first.y() + 20; ++y)
            for (int x = 330; x < 640; ++x)
            {
                const auto color = pixel({x, y});
                holes += color == style.ventRecess;
                blades += color == style.fanRim;
            }
        expect(holes > 600 && blades > 35, "empty right side contains recessed vents and a guarded fan");
        const auto before = session->wires();
        const QPoint vent{580, first.y() - 18};
        mouse(QEvent::MouseButtonPress, vent);
        mouse(QEvent::MouseMove, first);
        mouse(QEvent::MouseButtonRelease, first);
        expect(session->wires() == before, "decoration cannot initiate a connection");
        const auto end = center(source);
        mouse(QEvent::MouseButtonPress, end);
        mouse(QEvent::MouseMove, (first + end) / 2);
        mouse(QEvent::MouseMove, first);
        mouse(QEvent::MouseButtonRelease, first);
        expect(session->connection(input) && session->connection(input)->source == source,
               "the moved real sockets still support drag to connect");
        wire(root, boundary(root, "audio_in", 0), port(root, split, false, 0));
        for (int ch = 0; ch < 4; ++ch)
            wire(root, port(root, split, true, ch), port(root, sum, false, ch));
        wire(root, output.port, boundary(voice, "audio_in", 1));
        wire(root, boundary(root, "midi_in", 0), port(root, midi, false, 0));
        wire(root, port(root, midi, true, 0), boundary(voice, "midi_in", 0));
        wire(voice, boundary(voice, "midi_in", 0), head.port);
        wire(voice, tail.port, port(voice, matrix, false, 0));
        settle(300);
        expect(session->wires().size() == 11, "eleven real audio and MIDI cables");
        capture(rack, "63-hardware-wired");
        report("PASS short rows, left-aligned continuation, device finish, passive ventilation and drag");
    }

    void scaleChecks()
    {
        root = addCabinet(main, QStringLiteral("乐器"));
        const auto channels = insert(root, "mod_midi_spilit");
        const auto matrix = insert(root, "mod_midi_matrix");
        wire(root, boundary(root, "midi_in", 0), port(root, channels, false, 0));
        wire(root, port(root, channels, true, 15), port(root, matrix, false, 15));
        showRack(root->sceneContext().id, 712, 848);
        rack->setRear(true);
        const auto dpr = rack->devicePixelRatioF();
        expect(dpr >= 1.5, "real high DPI desktop surface");
        const auto routes = session->wires();
        const auto begin = endpoint(root, port(root, channels, true, 0));
        const auto final = endpoint(root, port(root, channels, true, 15));
        const auto ret = endpoint(root, port(root, matrix, true, 15));
        expect(rack->reveal(begin), "first MIDI Split outlet visible");
        settle();
        capture(rack, "64-hidpi-split");
        expect(rack->reveal(final), "last MIDI Split outlet visible");
        settle();
        expect(center(final).x() <= 100, "one channel on a continuation starts at the left");
        capture(rack, "65-hidpi-continuation");
        rack->resize(484, rack->height());
        settle();
        QTest::keyClick(rack, Qt::Key_Backtab, Qt::ShiftModifier);
        settle();
        expect(rack->socketCenter(ret).has_value(), "Backtab brings the final output into a narrow viewport");
        const auto image = capture(rack, "66-hidpi-matrix");
        expect(image.width() == qRound(rack->width() * dpr) && session->wires() == routes,
               "native pixel width and no topology changes after reflow");
        for (const auto &client : {channels, matrix})
            for (bool output : {false, true})
                for (int i = 0; i < (client == channels && !output ? 1 : 16); ++i)
                {
                    const auto key = endpoint(root, port(root, client, output, i));
                    expect(rack->reveal(key) && rack->socketCenter(key).has_value(),
                           "every MIDI socket can be revealed at native scale");
                }
        report("PASS high DPI labels, narrow keyboard reveal and all 49 MIDI sockets");
    }
