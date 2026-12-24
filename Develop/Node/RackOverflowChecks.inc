// SPDX-License-Identifier: AGPL-3.0-only
    void removeInterface(PatchbayCanvas *owner, const Id &portId)
    {
        const auto &ports = owner->interfaceNodes();
        const auto it =
            std::find_if(ports.begin(), ports.end(), [&](const auto &p) { return p.portId == portId; });
        expect(it != ports.end(), "present interface to remove");
        const auto id = it->id;
        owner->selectNode(id);
        expect(owner->removeSelectedNodes(), "remove a selected graph interface");
        session->refresh();
        expect(!session->socket(endpoint(owner, portId)), "removed socket absent from rack");
    }

    void renameInterface(PatchbayCanvas *owner, const Id &portId, const QString &label)
    {
        showGraph(owner);
        const auto &ports = owner->interfaceNodes();
        auto it = std::find_if(ports.begin(), ports.end(), [&](const auto &p) { return p.portId == portId; });
        expect(it != ports.end(), "interface to rename");
        owner->selectNode(it->id);
        auto selected = owner->scene()->selectedItems();
        expect(selected.size() == 1, "selected graph port");
        owner->centerOn(selected.front());
        settle(40);
        const auto pos = owner->mapFromScene(selected.front()->sceneBoundingRect().center());
        QTimer::singleShot(180, owner, [&] {
            auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
            expect(menu && menu->isVisible(), "node context menu");
            QAction *rename{};
            for (auto *action : menu->actions())
                if (action->data() == "action.rename")
                    rename = action;
            expect(rename, "rename interface action");
            QTimer::singleShot(180, owner, [&] {
                auto *dialog = qobject_cast<QInputDialog *>(QApplication::activeModalWidget());
                expect(dialog && dialog->isVisible(), "interface name dialog");
                dialog->setTextValue(label);
                dialog->accept();
            });
            QTest::mouseClick(menu, Qt::LeftButton, {}, menu->actionGeometry(rename).center());
        });
        QContextMenuEvent event(QContextMenuEvent::Mouse, pos, owner->viewport()->mapToGlobal(pos));
        QApplication::sendEvent(owner->viewport(), &event);
        settle();
        const auto *socket = session->socket(endpoint(owner, portId));
        expect(socket && socket->label == label && socket->shortLabel == label,
               "multiword user label preserved on the original endpoint");
    }

    static void ranges()
    {
        using Row = Rack::PortRow;
        for (const auto width : {392, 612})
            for (const auto left : {0, 1, 2, 6, 8, 16, 17, 32, 33})
                for (const auto right : {0, 1, 2, 6, 8, 16, 17, 32, 33})
                {
                    const auto rows = Row::paired(width, left, right, 84, 24);
                    int inputs = 0, outputs = 0;
                    for (const auto &row : rows)
                    {
                        expect(row.input.first == inputs && row.output.first == outputs &&
                                   row.input.count + row.output.count <= 16,
                               "adjacent I/O ranges with at most sixteen columns");
                        if (row.input.count)
                            expect(row.division >= 84 + 24 * row.input.count,
                                   "input jacks retain their spacing");
                        if (row.output.count)
                            expect(width - row.division >= 84 + 24 * row.output.count,
                                   "return jacks retain their spacing");
                        inputs += row.input.count;
                        outputs += row.output.count;
                    }
                    expect(!rows.empty() && inputs == left && outputs == right,
                           "complete input and output coverage");
                    if (left && left == right)
                        expect(rows.front().division == width / 2, "equal banks retain the centre");
                    if (width == 612)
                        expect(rows.size() == size_t(std::max(1, (left + right + 15) / 16)),
                               "minimum normal-width strip count");
                }
        const auto rows = Row::paired(612, 2, 33, 84, 24);
        expect(rows.size() == 3 && rows[0].input.count == 2 && rows[0].output.count == 14 &&
                   rows[1].output.count == 16 && rows[1].division == 0 && rows[2].output.first == 30 &&
                   rows[2].output.count == 3,
               "2/14, 0/16 and 0/3");
        for (int channels : {1, 2, 6, 8})
            for (bool sum : {false, true})
            {
                const auto groups = Row::branches(612, std::max(96, channels * 24 + 10), channels, 32, sum);
                int covered = 0;
                for (const auto &row : groups)
                {
                    const auto &branches = sum ? row.input : row.output;
                    const auto &bus = sum ? row.output : row.input;
                    expect(branches.first == covered && branches.count % channels == 0 &&
                               branches.count + bus.count <= 16 &&
                               bus.count == (&row == &groups.front() ? channels : 0),
                           "one aggregate bank and intact branches within sixteen ports");
                    covered += branches.count;
                }
                expect(covered == 32 * channels, "all splitter groups reachable");
            }
        expect(Row::title("FX", 0, 1) == "FX" && Row::title("FX", 0, 3) == "FX:A" &&
                   Row::title("FX", 1, 3) == "FX:B" && Row::title("FX", 2, 3) == "FX:C" &&
                   Row::title("FX", 26, 27) == "FX:AA",
               "continuation name belongs to the view");
    }

    void overflow()
    {
        ranges();
        root = addCabinet(main, QStringLiteral("环绕播放"));
        voice = addCabinet(root, QStringLiteral("监听"));
        const auto context = root->sceneContext().id;
        const auto nested = voice->sceneContext().id;
        removeInterface(root, boundary(root, "midi_in", 0));
        removeInterface(voice, boundary(voice, "midi_in", 0));
        addInputs(voice, 8);
        for (int i = 2; i < 8; ++i)
            for (auto *owner : {root, voice})
                expect(owner->addInterfaceNode("audio_out", {}), "eight outputs");
        split = insert(root, "mod_signal_splitter");
        Common::SplitterConfig config;
        expect(
            config.resize(4) &&
                session
                    ->request(context, split, {{"op", "set"}, {"config", Common::splitterSettings(config)}})
                    .value("ok")
                    .toBool(),
            "four stereo branches");
        std::array<Id, 4> gains;
        for (int pair = 0; pair < 4; ++pair)
        {
            gains[pair] = insert(voice, "wjn_signal_switch_gain_stereo");
            session->refresh();
            const auto *gain = session->device(nested, gains[pair]);
            expect(gain && ControlDeck::Service::instance().setGain(gain->deckId, -12 + 6 * pair),
                   "distinct per-pair reference gain");
        }
        for (int ch = 0; ch < 8; ++ch)
        {
            if (ch < 2)
                wire(root, boundary(root, "audio_in", ch), port(root, split, false, ch));
            wire(root, port(root, split, true, ch), boundary(voice, "audio_in", ch));
            wire(voice, boundary(voice, "audio_in", ch), port(voice, gains[ch / 2], false, ch % 2));
            wire(voice, port(voice, gains[ch / 2], true, ch % 2), boundary(voice, "audio_out", ch));
            wire(root, boundary(voice, "audio_out", ch), boundary(root, "audio_out", ch));
        }
        const auto first = boundary(voice, "audio_in", 0);
        showRack(context, 1420, 954);
        const auto before = session->wires();
        expect(before.size() == 34 && root->interfaceNodes().size() == 10 &&
                   voice->interfaceNodes().size() == 16,
               "real 2-in 8-out parent and 8-in 8-out child");
        const auto block = [this] {
            auto &dsp = graph();
            constexpr unsigned frames = 256;
            if (!dsp.begin(frames))
                expect(false, "eight-channel processing block");
            for (int ch = 0; ch < 2; ++ch)
                std::fill_n(dsp.audio(dsp.slot(boundary(root, "audio_in", ch))), frames, ch ? 0.77f : 0.25f);
            dsp.process(frames, position);
            position += frames;
        };
        const auto checkLevels = [&] {
            auto &dsp = graph();
            block();
            for (int ch = 0; ch < 8; ++ch)
            {
                const auto expected = (ch % 2 ? 0.77 : 0.25) * std::pow(10., (-12 + 6 * (ch / 2)) / 20.);
                const auto portId = boundary(root, "audio_out", ch);
                const auto innerId = boundary(voice, "audio_out", ch);
                const auto *out = session->reading(context, portId);
                const auto *inner = session->reading(nested, innerId);
                expect(out && inner && nearValue(dsp.audio(dsp.slot(portId))[255], expected) &&
                           nearValue(out->heldPeak, expected) && nearValue(inner->heldPeak, expected),
                       "output and nested readings refer to the exact matching buffer");
                expect((out->meter.peakDb() > 0) == (expected > 1.0), "only the overflowing output clips");
            }
        };
        QObject::connect(&sampleClock, &QTimer::timeout, &sampleClock, block);
        sampleClock.start(1000 / UI::ApplicationSettings::instance().frameRate());
        settle(180);
        checkLevels();
        renameInterface(voice, first, QStringLiteral("配音 L"));
        rack->raise();
        rack->activateWindow();
        session->moveDevice(nested, gains[1], 0);
        settle(150);
        expect(session->socket({context, first})->shortLabel == QStringLiteral("配音 L") &&
                   session->wires() == before,
               "both labels changed without reassigning the eight branch pairs");
        checkLevels();
        const auto noInnerScroll = [&] {
            for (auto *scroll : rack->findChildren<QScrollBar *>("rack.ports"))
                expect(!scroll->isVisible(), "no horizontal port scrollbar inside the rack hardware");
        };
        noInnerScroll();
        capture(rack, "45-surround-front");
        rack->setRear(true);
        settle(430);
        capture(rack, "46-surround-wiring");
        for (int count = 9; count <= 33; ++count)
        {
            expect(root->addInterfaceNode("audio_out", {}) && voice->addInterfaceNode("audio_in", {}),
                   "extend opposite banks through 16, 17, 32, 33");
            if (count == 16 || count == 17 || count == 32 || count == 33)
            {
                session->refresh();
                expect(session->device(context, "@io")->sockets.size() == size_t(2 * (count + 2)) &&
                           session->device(nested, "@io")->sockets.size() == size_t(2 * (count + 8)),
                       "both EXT and internal endpoint appear for each boundary");
            }
        }
        settle(100);
        const auto last = endpoint(root, boundary(root, "audio_out", 32));
        auto visible = [&](const Endpoint &key) {
            const bool found = rack->reveal(key);
            if (!found)
                report("Unreachable " + session->describe(key));
            expect(found && rack->socketCenter(key).has_value(), "reveal the real clipped socket");
        };
        const auto wide = rack->size();
        auto *childRack = session->openWindow(nested);
        expect(childRack && QTest::qWaitForWindowExposed(childRack), "nested rack owns its internal pins");
        childRack->setRear(true);
        rack->raise();
        rack->resize(580, 630);
        settle(180);
        expect(!rack->socketCenter(last), "clipped output is not a target");
        const auto verifyBanks = [&] {
            std::vector<Endpoint> keys;
            for (const auto &cab : session->cabinets())
                for (const auto &socket : cab.boundary.sockets)
                    keys.push_back(socket.key);
            expect(keys.size() == 152, "each side appears once without a proxy");
            childRack->resize(rack->size());
            for (const auto &key : keys)
                if (key.context == nested)
                    expect(childRack->reveal(key) && !rack->socketCenter(key), "child-only internal socket");
                else
                    visible(key);
            expect(before == session->wires() && host.loadedModuleNodes_.size() == 5,
                   "scrolling does not duplicate processors or wires");
        };
        verifyBanks();
        visible(last);
        const auto narrow = capture(rack, "47-last-output");
        const UI::Controls::RackStyle style(*rack);
        const int rail = rack->width() - style.gap - style.railWidth / 2;
        QPoint tag;
        for (int y = 100; y < rack->height() - 80 && tag.isNull(); ++y)
        {
            int filled = 0;
            for (int x = rail - 10; x <= rail + 10; ++x)
                if (narrow.pixelColor(QPoint(x, y) * rack->devicePixelRatioF()) == style.header)
                    ++filled;
            if (filled >= 19)
                tag = {rail, y};
        }
        expect(!tag.isNull(), "offscreen peer tag fits on the right mounting rail");
        QTest::mouseClick(rack, Qt::LeftButton, {}, tag);
        settle(90);
        expect(rack->target() == context && session->wires() == before,
               "rail tag reveals a child box inside its parent without connecting");
        noInnerScroll();
        rack->resize(wide);
        settle(130);
        verifyBanks();
        visible(last);
        noInnerScroll();
        expect(!QJsonDocument(main->rackLayout().save()).toJson().contains("segmented"),
               "port layout is derived from available space, not saved as a device option");
        capture(rack, "48-segments");
        rack->setRear(false);
        settle(130);
        noInnerScroll();
        capture(rack, "49-segmented-levels");
        rack->setRear(true);
        settle();
        const auto retired = boundary(voice, "audio_in", 31);
        removeInterface(voice, retired);
        settle(90);
        expect(!session->socket({context, retired}) && !rack->socketCenter({nested, retired}) &&
                   before == session->wires(),
               "removing an unused interface erases both jacks only");
        block();
        settle(75);
        checkLevels();
        sampleClock.stop();
        report(
            "PASS 2x8, 8x8, 2x33, 33x8, distinct samples, all 152 endpoints, clipping, name, order and deletion");
    }
