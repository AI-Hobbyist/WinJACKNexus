// SPDX-License-Identifier: AGPL-3.0-only
    void supplyControls()
    {
        root = addCabinet(main, QStringLiteral("演出机架"));
        voice = addCabinet(root, QStringLiteral("人声"));
        const auto context = root->sceneContext().id;
        const auto sub = voice->sceneContext().id;
        const auto gain = insert(root, "wjn_signal_switch_gain_stereo");
        split = insert(root, "mod_signal_splitter");
        eq = insert(root, "mod_parametric_eq");
        const auto deck = insert(voice, "wjn_signal_switch_stereo");
        const auto midi = insert(voice, "mod_midi_splitter");
        const auto mixer = insert(voice, "mod_classic_mixer_8");
        for (int ch = 0; ch < 2; ++ch)
        {
            wire(root, boundary(root, "audio_in", ch), port(root, gain, false, ch));
            wire(root, port(root, gain, true, ch), port(root, split, false, ch));
            wire(root, port(root, split, true, ch), port(root, eq, false, ch));
            wire(root, port(root, split, true, ch + 2), boundary(voice, "audio_in", ch));
            wire(voice, boundary(voice, "audio_in", ch), port(voice, deck, false, ch));
            wire(voice, port(voice, deck, true, ch), port(voice, mixer, false, ch));
            wire(root, port(root, eq, true, ch), boundary(root, "audio_out", ch));
        }
        wire(root, boundary(root, "midi_in", 0), boundary(voice, "midi_in", 0));
        wire(voice, boundary(voice, "midi_in", 0), port(voice, midi, false, 0));
        showRack(context, 1408, 980);
        const auto cables = session->wires();
        expect(cables.size() == 16, "six devices with cross-cabinet audio and MIDI");
        auto *back = session->openWindow(context);
        expect(back == rack, "front and rear share one window per rack");
        back->setRear(true);
        back->raise();
        back->activateWindow();
        settle(480);
        auto rearSwitch = [&](const Id &owner, const Id &id) {
            if (back->target() != owner)
                back = session->openWindow(owner);
            if (!back->rear())
            {
                back->setRear(true);
                settle();
            }
            for (auto *button : back->findChildren<QToolButton *>("rack.rocker"))
                if (button->isVisible() &&
                    button->property("rack.context").toString().toStdString() == owner &&
                    button->property("rack.client").toString().toStdString() == id)
                    return button;
            expect(false, "visible rocker on first panel");
            return static_cast<QToolButton *>(nullptr);
        };
        auto front = [&](const Id &id, const char *name) {
            const auto &owner = (id == deck || id == midi || id == mixer) ? sub : context;
            if (rack->target() != owner)
                rack = session->openWindow(owner);
            if (rack->rear())
            {
                rack->setRear(false);
                settle();
            }
            if (id == mixer)
            {
                auto *scroll = rack->findChild<QScrollBar *>("rack.horizontal");
                scroll->setValue(scroll->maximum());
            }
            return static_cast<QToolButton *>(rackControl(id, name));
        };
        auto press = [&](QToolButton *button) {
            expect(button && button->isVisible() && button->isEnabled() && button->isCheckable(),
                   "real enabled and checkable power control");
            QTest::mouseClick(button, Qt::LeftButton);
            settle(120);
        };
        auto current = [&](const Id &client) {
            return rearSwitch(context, client)->property("rack.milliamps").toInt();
        };
        auto &dsp = graph();
        float level = 0;
        const auto feed = [&] {
            constexpr uint32_t frames = 512;
            if (!dsp.begin(frames))
                expect(false, "supply signal block");
            for (int i = 0; i < 2; ++i)
                std::fill_n(dsp.audio(dsp.slot(boundary(root, "audio_in", i))), frames, level);
            dsp.process(frames, position);
            position += frames;
        };
        QObject::connect(&sampleClock, &QTimer::timeout, &sampleClock, feed);
        UI::bindRefreshTimer(sampleClock, &sampleClock);
        sampleClock.start();
        settle(260);
        const auto idle = current(gain);
        auto &settings = UI::ApplicationSettings::instance();
        settings.setRackFanMode(UI::ApplicationSettings::RackFanMode::stationary);
        level = 0.01f;
        settle(530);
        const int quiet = current(gain);
        expect(quiet > idle + 2, "low-level audio affects estimated current with static fan");
        settings.setRackFanMode(UI::ApplicationSettings::RackFanMode::constant);
        level = 0;
        settle(280);
        expect(current(gain) > idle, "power follows the signal window in fixed fan mode");
        settings.setRackFanWindowSeconds(0.1);
        expect(QTest::qWaitFor([&] { return current(gain) == idle; }, 1200), "short window clears old energy");
        settings.setRackFanWindowSeconds(2.0);
        settings.setRackFanMode(UI::ApplicationSettings::RackFanMode::signal);
        level = 0.83f;
        const bool responded = QTest::qWaitFor([&] { return current(gain) > idle; }, 1000);
        settle(230);
        const auto active = current(gain);
        report(QString("POWER gain %1 -> %2 mA, effect %3 mA").arg(idle).arg(active).arg(current(eq)));
        expect(responded && active > idle && idle > 0 && current(eq) != current(gain),
               "12 V load varies with processing class and actual signal levels");
        const auto on = capture(back, "78-supply-live");
        const auto origin = rearSwitch(context, "@io")->geometry().topLeft() + QPoint(114, 16);
        const auto pixel = [&](QPoint delta) {
            return on.pixelColor((origin + delta) * back->devicePixelRatioF());
        };
        const auto surface = pixel({31, -10});
        expect(pixel({-11, -8}) != surface && pixel({18, 0}) != surface && pixel({33, 5}) != surface &&
                   pixel({48, 9}) != surface && pixel({63, -4}) == surface,
               "rightmost DC inlet and horizontal cable sag and fade before the rail");
        press(rearSwitch(context, split));
        expect(!front(split, "rack.branch.1")->isChecked() && !front(split, "rack.branch.2")->isChecked() &&
                   current(split) == 0,
               "one rear action powers down the entire splitter");
        press(front(split, "rack.branch.1"));
        expect(rearSwitch(context, split)->isChecked() && !front(split, "rack.branch.2")->isChecked(),
               "single enabled branch lights the rear indicator");
        press(rearSwitch(sub, midi));
        expect(!front(midi, "rack.branch.1")->isChecked() && !front(midi, "rack.branch.2")->isChecked(),
               "MIDI branches share the rocker");
        press(rearSwitch(context, gain));
        feed();
        expect(!front(gain, "rack.devicePower")->isChecked() &&
                   dsp.audio(dsp.slot(port(root, gain, true, 0)))[511] == 0.0f && current(gain) == 0,
               "gain signal muted and front and rear agree");
        const auto rocker = rearSwitch(context, gain)->geometry();
        const auto off = capture(back, "79-supply-muted");
        expect(on.copy(rocker) != off.copy(rocker), "switch tilt and pilot lamp respond on the real display");
        press(front(gain, "rack.devicePower"));
        feed();
        expect(rearSwitch(context, gain)->isChecked() &&
                   nearValue(dsp.audio(dsp.slot(port(root, gain, true, 0)))[511], level),
               "gain signal restored without changing the parameter");
        const auto effectOn = front(eq, "rack.effectPower")->isChecked();
        press(rearSwitch(context, eq));
        expect(front(eq, "rack.effectPower")->isChecked() != effectOn &&
                   !main->rackLayout().muted(context, eq),
               "effect uses the native bypass");
        press(front(eq, "rack.effectPower"));
        expect(rearSwitch(context, eq)->isChecked() == effectOn, "native bypass read back on rear");
        const auto desired = front(deck, "rack.switch")->isChecked();
        press(rearSwitch(sub, deck));
        expect(front(deck, "rack.switch")->isChecked() != desired && !main->rackLayout().muted(sub, deck),
               "Control Deck switch uses its existing group command");
        press(rearSwitch(sub, mixer));
        expect(!front(mixer, "rack.devicePower")->isChecked(),
               "classic mixer has a synchronized master control");
        QTest::keyClick(rearSwitch(sub, "@io"), Qt::Key_Space);
        settle(160);
        expect(!rearSwitch(sub, "@io")->isChecked() && rearSwitch(context, "@io")->isChecked(),
               "keyboard toggle changes only the selected cabinet");
        expect(session->wires() == cables && host.loadedModuleNodes_.size() == 6,
               "all cables and instances preserved");
        rack = session->openWindow(context);
        rack->setRear(false);
        rack->raise();
        rack->activateWindow();
        settle(260);
        const auto *distribution = session->device(context, split);
        expect(distribution && distribution->sockets.size() == 6, "two stereo splitter branches");
        for (int base : {0, 2, 4})
        {
            const std::array<const Rack::Socket *, 2> group{&distribution->sockets[base],
                                                            &distribution->sockets[base + 1]};
            const auto *value = session->reading(context, group[0]->meterPort, group);
            report(QString("SPLITTER %1 online=%2 level=%3")
                       .arg(base)
                       .arg(group[0]->online)
                       .arg(value ? value->meter.levelDb() : -999));
            expect(value && (base == 4 ? value->meter.levelDb() < -50 : value->meter.levelDb() > -12),
                   "two windows share the active input and branch levels, muted branch is quiet");
        }
        capture(rack, "80-supply-front");
        back = session->openWindow(context);
        back->resize(480, 776);
        back->setRear(true);
        back->raise();
        back->activateWindow();
        settle(280);
        capture(back, "81-supply-narrow");
        sampleClock.stop();
        feed();
        settle(100);
        const auto monitored = port(root, gain, true, 0);
        const auto *recent = session->reading(context, monitored);
        expect(recent && nearValue(recent->latestPeak, level),
               "an empty display sample preserves the last real block");
        settle(560);
        expect(!session->reading(context, monitored), "a stopped stream expires");
        level = 0;
        feed();
        settle(90);
        const auto *silent = session->reading(context, monitored);
        expect(silent && silent->latestPeak == 0.0f, "an actual silent block is available");
    }
