// SPDX-License-Identifier: AGPL-3.0-only
    void externalConnections()
    {
        root = addCabinet(main, QStringLiteral("录音"));
        expect(root->addInterfaceNode("midi_out", {}), "match the default MIDI input with an output");
        for (int i = 2; i < 12; ++i)
        {
            expect(root->addInterfaceNode("audio_in", {}), "rack input");
            if (i < 10)
                expect(root->addInterfaceNode("audio_out", {}), "rack output");
        }
        comp = insert(root, "mod_compressor");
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
        expect(!rack->socketCenter(left.front()) && !rack->socketCenter(right.front()),
               "external device ports do not create side rails");
        const auto internal = endpoint(root, boundary(root, "audio_in", 0));
        capture(rack, "stage-box-external");
        for (const bool input : {true, false})
        {
            const auto &peers = input ? left : right;
            const auto ext = endpoint(main, boundary(root, input ? "audio_in" : "audio_out", 0));
            const auto point = center(ext);
            const auto local = endpoint(root, boundary(root, input ? "audio_in" : "audio_out", 0));
            expect(center(local) == point && session->boundaryPeer(local) &&
                       *session->boundaryPeer(local) == ext && !session->connection(local),
                   "the same EXT jack exposes independent inside and outside endpoints");
            const auto peerName = input ? QStringLiteral("Send ") : QStringLiteral("Return ");
            QHelpEvent tip(QEvent::ToolTip, point, rack->mapToGlobal(point));
            QApplication::sendEvent(rack, &tip);
            expect(QToolTip::text().contains(peerName + "1"), "EXT tooltip identifies external peer");
            QToolTip::hideText();
            auto contextMenu = [&](auto select) {
                QTimer::singleShot(120, rack, [select] {
                    auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
                    expect(menu && menu->isVisible(), "right click on EXT opens a native menu");
                    select(menu);
                });
                QContextMenuEvent context(QContextMenuEvent::Mouse, point, rack->mapToGlobal(point));
                QApplication::sendEvent(rack, &context);
                settle(160);
            };
            contextMenu([&](QMenu *menu) {
                if (input)
                    capture(menu, "stage-box-ext-occupied");
                for (auto *action : menu->actions())
                    if (action->isEnabled() && action->text().startsWith(patchText("rack.disconnect", "Disconnect")))
                    {
                        QTest::mouseClick(menu, Qt::LeftButton, {}, menu->actionGeometry(action).center());
                        return;
                    }
                expect(false, "occupied EXT offers disconnect");
            });
            expect(!session->connection(peers.front()) && !session->connection(ext),
                   "occupied EXT can be disconnected from the stage box");
            contextMenu([&](QMenu *menu) {
                QMenu *targets = nullptr;
                QMenu *inside = nullptr;
                for (auto *action : menu->actions())
                {
                    if (action->text() == patchText("rack.connectTo", "Connect to"))
                        targets = action->menu();
                    if (action->text() == patchText("rack.inside", "Inside rack"))
                        inside = action->menu();
                }
                expect(targets && inside, "free EXT offers Connect to separately from local wiring");
                if (input)
                    capture(menu, "stage-box-ext-free");
                QMenu *device = nullptr;
                for (auto *action : targets->actions())
                    if (action->menu() && action->menu()->title() == "Studio")
                        device = action->menu();
                expect(device, "external ports grouped by client");
                QAction *choice = nullptr;
                for (auto *action : device->actions())
                {
                    const auto name = action->text();
                    expect(name.startsWith(peerName) && name != peerName + "3" &&
                               name != peerName + (input ? "13" : "10"),
                           "exclude MIDI, wrong direction and occupied ports");
                    if (name == peerName + "2")
                        choice = action;
                }
                expect(choice, "free external audio port available");
                targets->popup(menu->mapToGlobal(menu->actionGeometry(targets->menuAction()).topRight()));
                settle(90);
                device->popup(targets->mapToGlobal(targets->actionGeometry(device->menuAction()).topRight()));
                settle(120);
                capture(device, input ? "stage-box-sends" : "stage-box-returns");
                QTest::mouseClick(device, Qt::LeftButton, {}, device->actionGeometry(choice).center());
                targets->close();
                menu->close();
            });
            const auto *edge = session->connection(ext);
            expect(edge && edge->source == (input ? peers[1] : ext) &&
                       edge->target == (input ? ext : peers[1]) && center(ext) == point,
                   "right click connects the selected external port to the original EXT jack");
            expect(!session->connection(local), "externally connected jack remains free for a local cable");
        }
        capture(rack, "stage-box-exterior-only");
        for (const bool input : {true, false})
        {
            const auto effectPort = endpoint(root, port(root, comp, !input, 0));
            const auto inside = endpoint(root, boundary(root, input ? "audio_in" : "audio_out", 0));
            const auto outside = *session->boundaryPeer(inside);
            const auto start = center(effectPort);
            const auto end = center(outside);
            mouse(QEvent::MouseButtonPress, start);
            mouse(QEvent::MouseMove, (start + end) / 2);
            mouse(QEvent::MouseMove, end);
            mouse(QEvent::MouseButtonRelease, end);
            const auto *local = session->connection(effectPort);
            const auto *remote = session->connection(outside);
            expect(local && local->source == (input ? inside : effectPort) &&
                       local->target == (input ? effectPort : inside) && remote &&
                       remote->source == (input ? left[1] : outside) &&
                       remote->target == (input ? outside : right[1]),
                   "dragging a compressor port to the wired EXT jack preserves the external connection");
        }
        settle(400);
        capture(rack, "stage-box-reconnected");
        const auto input = endpoint(main, boundary(root, "audio_in", 0));
        const auto jack = center(input);
        expect(main->editConnection(left[1].port, input.port, false), "disconnect outside from main graph");
        settle();
        expect(!session->connection(input) && session->connection(internal) && center(input) == jack,
               "external disconnect frees only the exterior of the same EXT jack");
        expect(main->editConnection(left.front().port, input.port, true), "repatch directly on main graph");
        settle();
        const auto *external = session->connection(input);
        expect(external && external->source == left.front() && session->connection(internal),
               "external graph change reaches the rack without a manual refresh");
        QHelpEvent tip(QEvent::ToolTip, jack, rack->mapToGlobal(jack));
        QApplication::sendEvent(rack, &tip);
        expect(QToolTip::text().contains("Send 1") && !QToolTip::text().contains("Send 2"),
               "the EXT tooltip follows the live source");
        QToolTip::hideText();
        report("PASS external EXT-IN / EXT-OUT context menu and routing");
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
