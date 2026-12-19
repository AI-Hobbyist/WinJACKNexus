// SPDX-License-Identifier: AGPL-3.0-only
    void showRack(const Id &context, int width = 736, int height = 960)
    {
        session->refresh();
        session->openWindow(context, false);
        for (auto *widget : QApplication::topLevelWidgets())
            if (auto *view = dynamic_cast<Rack::RackWindow *>(widget))
                rack = view;
        expect(rack, "active rack");
        auto area = rack->screen()->availableGeometry();
        rack->resize(QSize(width, height).boundedTo(area.size() - QSize(36, 74)));
        rack->move(area.topLeft() + QPoint(12, 8));
        rack->raise();
        rack->activateWindow();
        expect(QTest::qWaitForWindowExposed(rack), "visible rack window");
        settle();
    }

    void splitters()
    {
        root = addCabinet(main, QStringLiteral("分线与汇合"));
        const auto context = root->sceneContext().id;
        expect(root->addInterfaceNode("midi_out", {}), "MIDI output pair");
        split = insert(root, "mod_signal_splitter");
        sum = insert(root, "mod_signal_sum");
        const auto distributor = insert(root, "mod_midi_splitter");
        const auto merger = insert(root, "mod_midi_sum");
        for (int i = 0; i < 2; ++i)
        {
            wire(root, boundary(root, "audio_in", i), port(root, split, false, i));
            wire(root, port(root, split, true, i), port(root, sum, false, i));
            wire(root, port(root, split, true, i + 2), port(root, sum, false, i + 2));
            wire(root, port(root, sum, true, i), boundary(root, "audio_out", i));
            wire(root, port(root, distributor, true, i), port(root, merger, false, i));
        }
        wire(root, boundary(root, "midi_in", 0), port(root, distributor, false, 0));
        wire(root, port(root, merger, true, 0), boundary(root, "midi_out", 0));
        voice = addCabinet(root, QStringLiteral("效果器"));
        eq = insert(voice, "mod_parametric_eq");
        showRack(context, 1420, 960);
        const auto connections = session->wires();
        expect(connections.size() == 12, "split and sum routes include all audio and MIDI endpoints");
        const auto block = [this] {
            auto &dsp = graph();
            constexpr uint32_t frames = 256;
            expect(dsp.begin(frames), "splitter block");
            for (int i = 0; i < 2; ++i)
            {
                auto *buffer = dsp.audio(dsp.slot(boundary(root, "audio_in", i)));
                std::fill_n(buffer, frames, i == 0 ? 0.2f : 0.6f);
            }
            const uint8_t note[] = {0x91, 64, 71};
            const uint8_t extra[] = {0xf0, 0x7d, 42, 0x00, 0xf7};
            const auto from = dsp.slot(boundary(root, "midi_in", 0));
            expect(dsp.appendMidi(from, {13, sizeof(note), note}, frames) &&
                       dsp.appendMidi(from, {13, sizeof(extra), extra}, frames),
                   "input events");
            dsp.process(frames, position);
            position += frames;
        };
        auto received = [&](int copies, float factor, int released = 0) {
            auto &dsp = graph();
            block();
            const auto *events = dsp.midi(dsp.slot(boundary(root, "midi_out", 0)));
            expect(events && events->eventCount == copies * 2 + released && !events->dropped,
                   "MIDI branch count");
            for (int i = 0; i < released; ++i)
            {
                const auto &event = events->events[i];
                expect(event.frame == 0 && event.size == 3 && event.data[0] == 0x81 && event.data[1] == 64 &&
                           event.data[2] == 0,
                       "held notes released before forwarding");
            }
            for (int i = 0; i < copies; ++i)
            {
                const auto &a = events->events[released + i * 2], &b = events->events[released + i * 2 + 1];
                expect(a.frame == 13 && b.frame == 13 && a.size == 3 && a.data[0] == 0x91 &&
                           a.data[2] == 71 && b.size == 5 && b.data[0] == 0xf0 && b.data[2] == 42 &&
                           b.data[4] == 0xf7,
                       "same-frame event order and full SysEx payload");
            }
            for (int i = 0; i < 2; ++i)
            {
                const auto samples = dsp.audio(dsp.slot(boundary(root, "audio_out", i)));
                expect(samples && std::abs(samples[255] - (i == 0 ? 0.2f : 0.6f) * factor) < 1e-6f,
                       "settled output sums per channel");
            }
        };
        received(2, 2);
        const auto power = [&](const Id &client, int id) {
            for (auto *item : rack->findChildren<QToolButton *>("rack.branch." + QString::number(id)))
                if (item->isVisible() && item->property("rack.client").toString().toStdString() == client)
                    return item;
            return static_cast<QToolButton *>(nullptr);
        };
        for (const auto &client : {split, sum, distributor, merger})
        {
            auto *button = power(client, 1);
            expect(button && button->isCheckable() && button->isChecked() && !button->icon().isNull() &&
                       button->text() == "B01",
                   "real splitter power icon and branch number");
            auto *second = power(client, 2);
            expect(second && second->geometry().top() == button->geometry().top() &&
                       button->geometry().center().x() < second->geometry().center().x(),
                   "one aligned bottom row of switches per device");
            const auto delta = second->geometry().center().x() - button->geometry().center().x();
            const auto mid = client == split || client == distributor ? button : second;
            const UI::Controls::RackStyle style(*rack);
            const int center = style.gap + style.normalWidth / 2;
            expect(delta > 100 && std::abs(mid->geometry().center().x() - center) < 3,
                   "middle branch centered under its meter or activity light");
        }
        auto *mute = power(split, 2);
        expect(mute, "audio branch two");
        const auto on = mute->icon().cacheKey();
        QTest::mouseClick(mute, Qt::LeftButton);
        received(2, 1);
        expect(!mute->isChecked() && mute->icon().cacheKey() != on, "audio power state changed");
        auto *midi = power(merger, 2);
        expect(midi, "MIDI branch two");
        QTest::keyClick(midi, Qt::Key_Space);
        received(1, 1, 2);
        QObject::connect(&sampleClock, &QTimer::timeout, &sampleClock, block);
        sampleClock.start(1000 / UI::ApplicationSettings::instance().frameRate());
        settle(180);
        auto *effect = rack->findChild<QToolButton *>("rack.effectPower");
        expect(effect && effect->isVisible() && !effect->icon().isNull() && effect->isCheckable(),
               "Native Fx has a real power control");
        const auto bypass = [&] {
            const auto id = voice->sceneContext().id;
            const auto caps = session->request(id, eq, {{"op", "caps"}});
            const auto state = session->request(id, eq,
                                                {{"op", "read"},
                                                 {"ids", QJsonArray{"all/enabled"}},
                                                 {"generation", caps.value("generation")}});
            const auto items = state.value("items").toArray();
            expect(state.value("ok").toBool() && items.size() == 1, "read effect bypass parameter");
            return items.first().toObject().value("value").toDouble() >= 0.5;
        };
        const auto original = bypass();
        const auto icon = effect->icon().cacheKey();
        expect(effect->isChecked() != original, "power means effect enabled");
        QTest::mouseClick(effect, Qt::LeftButton);
        settle();
        expect(bypass() != original && effect->isChecked() == original && effect->icon().cacheKey() != icon,
               "bypass is inverted for the power button");
        QTest::keyClick(effect, Qt::Key_Space);
        expect(bypass() == original && effect->isChecked() != original, "keyboard restores effect state");
        settle();
        capture(rack, "21-branch-power");
        expect(session->wires() == connections, "muting retains all wires");
        expect(session->showEditor(context, merger), "standalone MIDI sum panel");
        QWidget *panel{};
        for (auto *widget : QApplication::topLevelWidgets())
            if (widget->objectName() == "rack.splitterPanel")
                panel = widget;
        expect(panel, "standalone panel visible");
        panel->move(window->screen()->availableGeometry().center() - panel->rect().center());
        settle(170);
        auto *linked = panel->findChild<QToolButton *>("rack.branch.2");
        expect(linked && !linked->isChecked(), "standalone displays rack state");
        expect(linked->y() > panel->height() / 2 &&
                   std::abs(linked->geometry().center().x() - panel->rect().center().x()) < 3,
               "standalone MIDI switch is centered below its indicator");
        capture(panel, "22-midi-power");
        QTest::mouseClick(linked, Qt::LeftButton);
        settle();
        expect(power(merger, 2)->isChecked(), "standalone change visible on rack");
        received(2, 1);
        expect(session->showEditor(context, split), "standalone audio splitter panel");
        QWidget *stereo{};
        for (auto *widget : QApplication::topLevelWidgets())
            if (widget != panel && widget->objectName() == "rack.splitterPanel")
                stereo = widget;
        expect(stereo, "audio panel opened");
        stereo->move(panel->pos() + QPoint(18, 32));
        settle(180);
        auto *first = stereo->findChild<QToolButton *>("rack.branch.1");
        expect(first && first->y() > stereo->height() / 2 &&
                   std::abs(first->geometry().center().x() - stereo->rect().center().x()) < 3,
               "one switch under a stereo pair");
        capture(stereo, "23-audio-power");
        sampleClock.stop();
        const auto read = [&](const Id &client) {
            const auto state = session->request(context, client, {{"op", "state"}});
            return Common::readSplitterSettings(state.value("config").toObject()).value();
        };
        const auto set = [&](const Id &client, const Common::SplitterConfig &config) {
            return session
                ->request(context, client, {{"op", "set"}, {"config", Common::splitterSettings(config)}})
                .value("ok")
                .toBool();
        };
        const auto before = read(split);
        auto extended = before;
        expect(extended.resize(3) && set(split, extended), "append a stereo group");
        settle();
        expect(read(split) == extended && session->wires() == connections,
               "addition keeps original IDs and edges");
        const auto stablePort = port(root, split, true, 4);
        expect(set(split, before), "remove unconnected group");
        settle();
        expect(read(split) == before && session->wires() == connections &&
                   graph().slot(stablePort) == Graph::invalidSlot,
               "removed channel unregistered");
        extended.channels = 3;
        expect(!set(split, extended) && read(split) == before && session->wires() == connections,
               "invalid edit leaves original graph intact");
        report("PASS all four power controls, audio summing, MIDI order, standalone sync and dynamic ports");
    }
