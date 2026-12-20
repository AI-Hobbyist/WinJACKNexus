// SPDX-License-Identifier: AGPL-3.0-only
    void graphRails()
    {
        root = addCabinet(main, QStringLiteral("录音"));
        for (int i = 2; i < 12; ++i)
        {
            expect(root->addInterfaceNode("audio_in", {}), "rack input");
            if (i < 10)
                expect(root->addInterfaceNode("audio_out", {}), "rack output");
        }
        split = insert(root, "mod_signal_splitter");
        wire(root, boundary(root, "audio_in", 0), port(root, split, false, 0));
        wire(root, port(root, split, true, 0), boundary(root, "audio_out", 0));
        auto snapshot = main->snapshot();
        auto &client = snapshot.clients.emplace_back();
        client.name = client.id = "Studio";
        client.alive = true;
        std::vector<Endpoint> left, right;
        for (const auto &io : root->interfaceNodes())
        {
            const bool send = io.direction == Patchbay::Core::Direction::output;
            auto &side = send ? left : right;
            auto &peer = snapshot.ports.emplace_back();
            peer.clientId = client.id;
            peer.name = (send ? "Send " : "Return ") + std::to_string(side.size() + 1);
            peer.id = client.id + ":" + peer.name;
            peer.direction = io.direction;
            peer.kind = io.kind;
            peer.ordinal = std::uint32_t(side.size());
            side.push_back(endpoint(main, peer.id));
            const auto &ext = io.externalPortId.empty() ? io.portId : io.externalPortId;
            if (side.size() == 1 || side.size() == (send ? 13 : 10))
                snapshot.connections.push_back({send ? peer.id : ext, send ? ext : peer.id, true});
        }
        main->setSnapshot(snapshot);
        main->setConnectionConnectHandler({});
        main->setConnectionDisconnectHandler({});
        showRack(root->sceneContext().id, 1720, 930);
        rack->setRear(true);
        settle(550);
        const auto first = center(left.front());
        const auto last = center(right.back());
        expect(first.x() < center(endpoint(main, boundary(root, "audio_in", 0))).x() &&
                   last.x() > center(endpoint(root, port(root, split, true, 0))).x(),
               "main graph jacks flank the rack group");
        expect(center(left.back()).x() == first.x() && center(right.front()).x() == last.x(),
               "one column per side at full height");
        capture(rack, "graph-rails");
        QHelpEvent tip(QEvent::ToolTip, first, rack->mapToGlobal(first));
        QApplication::sendEvent(rack, &tip);
        expect(QToolTip::text() == "Send 1", "external peer name only");
        QToolTip::hideText();
        rack->resize(rack->width(), 560);
        settle(450);
        expect(center(left.back()).x() < center(left.front()).x() &&
                   center(right.back()).x() > center(right.front()).x(),
               "extra columns grow outward");
        capture(rack, "graph-rails-short");
        const auto start = center(left.front());
        const auto other = center(left.back());
        const auto drop = QPoint(start.x() + 240, 475);
        mouse(QEvent::MouseButtonPress, start);
        mouse(QEvent::MouseMove, drop);
        mouse(QEvent::MouseButtonRelease, drop);
        settle();
        expect(!session->connection(left.front()) && session->connection(right.front()),
               "dragging a side plug disconnects only its own route");
        expect(center(left.back()) == other, "disconnect does not move the other jacks");
        QHelpEvent freeTip(QEvent::ToolTip, start, rack->mapToGlobal(start));
        QApplication::sendEvent(rack, &freeTip);
        expect(QToolTip::text() == "Sub Graph Audio In 1", "empty jack retains its local name");
        QToolTip::hideText();
        settle(350);
        capture(rack, "graph-rails-empty");
        QTimer::singleShot(160, rack, [&] {
            auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
            expect(menu && menu->isVisible(), "right click on empty jack opens a menu");
            auto *targets = menu->actions().last()->menu();
            expect(targets && targets->actions().size() == 1, "one compatible main device");
            auto *device = targets->actions().front()->menu();
            expect(device && device->title() == "Studio", "grouped by device");
            QAction *send{};
            for (auto *action : device->actions())
            {
                const auto name = action->text();
                expect(name.startsWith("Send ") && name != "Send 3" && name != "Send 13",
                       "skip wrong direction, MIDI and occupied outputs");
                if (name == "Send 2")
                    send = action;
            }
            expect(send, "free audio output available");
            targets->popup(menu->mapToGlobal(menu->actionGeometry(menu->actions().last()).topRight()));
            settle(90);
            device->popup(targets->mapToGlobal(targets->actionGeometry(targets->actions().front()).topRight()));
            settle(120);
            capture(device, "graph-rails-targets");
            QTest::mouseClick(device, Qt::LeftButton, {}, device->actionGeometry(send).center());
            // The test opened the two submenus independently with popup().
            targets->close();
            menu->close();
        });
        QContextMenuEvent context(QContextMenuEvent::Mouse, start, rack->mapToGlobal(start));
        QApplication::sendEvent(rack, &context);
        settle(300);
        const auto *edge = session->connection(left[1]);
        expect(edge && edge->target == endpoint(main, boundary(root, "audio_in", 0)) &&
                   center(left[1]) == start && center(left.back()) == other,
               "menu reconnects the same slot to the selected main graph port");
        capture(rack, "graph-rails-reconnected");
    }

    void numberedPorts()
    {
        root = addCabinet(main, QStringLiteral("7.1"));
        split = insert(root, "mod_signal_splitter");
        sum = insert(root, "mod_signal_sum");
        const auto context = root->sceneContext().id;
        for (bool merge : {false, true})
        {
            Common::SplitterConfig config;
            config.sum = merge;
            const auto stereo = config.ports();
            config.channels = 8;
            const auto expected = config.ports();
            Patchbay::Core::Snapshot snapshot;
            for (const auto &bank : {stereo, expected})
                for (const auto &pin : bank)
                {
                    if (std::any_of(snapshot.ports.begin(), snapshot.ports.end(),
                                    [&](const auto &p) { return p.name == pin.name; }))
                        continue;
                    auto &p = snapshot.ports.emplace_back();
                    p.clientId = "split";
                    p.id = std::to_string(pin.id);
                    p.name = pin.name;
                    p.ordinal = std::uint32_t(snapshot.ports.size() - 1);
                }
            orderSplitterPorts(snapshot, "split", config);
            for (const auto &p : snapshot.ports)
                expect(p.ordinal < expected.size() && expected[p.ordinal].name == p.name &&
                           std::to_string(expected[p.ordinal].id) == p.id,
                       "stereo expansion keeps port identity in branch and channel order");
            expect(session
                       ->request(context, merge ? sum : split,
                                 {{"op", "set"}, {"config", Common::splitterSettings(config)}})
                       .value("ok")
                       .toBool(),
                   "configure 7.1 banks");
        }
        showRack(context, 1408, 740);
        const QPoint meter(129, 190);
        QHelpEvent meterTip(QEvent::ToolTip, meter, rack->mapToGlobal(meter));
        QApplication::sendEvent(rack, &meterTip);
        expect(QToolTip::text() == "Sub Graph Audio In 1", "meter shows only its port name");
        QToolTip::hideText();
        settle(350);
        rack->setRear(true);
        settle();
        const auto point = center(endpoint(root, port(root, split, true, 10)));
        for (const auto pos : {point, point - QPoint(0, 25)})
        {
            QHelpEvent tip(QEvent::ToolTip, pos, rack->mapToGlobal(pos));
            QApplication::sendEvent(rack, &tip);
            expect(QToolTip::text() == "B02 Out C", "socket and number identify the same port");
            QToolTip::hideText();
            QTest::qWait(350);
        }
        capture(rack, "numbered-ports");
    }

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
