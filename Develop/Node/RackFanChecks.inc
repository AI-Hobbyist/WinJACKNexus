// SPDX-License-Identifier: AGPL-3.0-only
    void fanChecks()
    {
        using Mode = UI::ApplicationSettings::RackFanMode;
        auto &settings = UI::ApplicationSettings::instance();
        expect(settings.rackFanMode() == Mode::signal && settings.rackFanWindowSeconds() == 2.0 &&
                   settings.rackFanSpeedPercent() == 50,
               "fan defaults");
        Rack::FanMotion rotor;
        rotor.advance(0, Mode::constant, 50, 2000, 0, false);
        expect(qAbs(rotor.advance(100, Mode::constant, 50, 2000, 0, false) - 36.0) < 0.001, "60 RPM");
        expect(qAbs(rotor.advance(200, Mode::constant, 100, 2000, 0, false) - 108.0) < 0.001, "120 RPM");
        expect(qAbs(rotor.advance(300, Mode::stationary, 100, 2000, 1, false) - 108.0) < 0.001,
               "static mode freezes at the last angle");
        Rack::FanMotion shortWindow, longWindow;
        for (auto *fan : {&shortWindow, &longWindow})
        {
            const int windowMs = fan == &shortWindow ? 100 : 2000;
            fan->advance(0, Mode::signal, 100, windowMs, 0, false);
            for (int t = 20; t <= 1200; t += 20)
                fan->advance(t, Mode::signal, 100, windowMs, t <= 400 ? 0.85 : 0.0, false);
        }
        expect(shortWindow.speed() < 0.1 && longWindow.speed() > 0.75,
               "window duration affects a real decay");
        for (int t = 1220; t <= 4600; t += 20)
            longWindow.advance(t, Mode::signal, 100, 2000, 0, false);
        expect(longWindow.speed() == 0, "silence coasts to rest");
        root = addCabinet(main, QStringLiteral("演出"));
        const auto context = root->sceneContext().id;
        split = insert(root, "mod_signal_splitter");
        const auto midi = insert(root, "mod_midi_splitter");
        const auto send = boundary(root, "audio_in", 1);
        const auto events = boundary(root, "midi_in", 0);
        wire(root, send, port(root, split, false, 1));
        wire(root, events, port(root, midi, false, 0));
        showRack(context, 708, 716);
        settings.setRackFanMode(Mode::stationary);
        rack->setRear(true);
        settle(410);
        const auto first = capture(rack, "74-fan-static");
        const QRect fan(546, 298, 100, 112);
        const auto chassis = first.pixel(540, 317);
        for (int x : {554, 634})
            for (int y : {313, 393})
                expect(first.pixel(x, y) == chassis, "round cutout exposes chassis in all four corners");
        expect(first.copy(fan) == capture(rack, "75-fan-still").copy(fan), "static blades hold their pixels");
        settings.setRackFanMode(Mode::constant);
        settings.setRackFanSpeedPercent(77);
        settle(61);
        const auto turned = capture(rack, "76-fan-turning");
        int changed = 0, other = 0;
        for (int y = fan.top(); y <= fan.bottom(); ++y)
            for (int x = fan.left(); x <= fan.right(); ++x)
                if (first.pixel(x, y) != turned.pixel(x, y))
                {
                    ++changed;
                    other += QLineF(QPoint(593, 353), QPoint(x, y)).length() > 44;
                }
        report(QString("Rotor pixels changed=%1 outside=%2").arg(changed).arg(other));
        expect(changed > 60 && !other, "only the blades move inside the stationary cage");
        settings.setRackFanWindowSeconds(0.1);
        settings.setRackFanMode(Mode::signal);
        const auto *audioDevice = session->device(context, split);
        const auto *midiDevice = session->device(context, midi);
        expect(audioDevice && midiDevice, "both fan sources are present");
        const auto audioIn = port(root, split, false, 1);
        const auto midiIn = port(root, midi, false, 0);
        auto &dsp = graph();
        float level = 0;
        uint8_t message[] = {0xb0, 1, 80};
        auto block = [&] {
            constexpr uint32_t frames = 256;
            expect(dsp.begin(frames), "sample block for real fan feed");
            std::fill_n(dsp.audio(dsp.slot(send)), frames, level);
            if (message[0])
                expect(dsp.appendMidi(dsp.slot(events), {19, 3, message}, frames), "MIDI fan event");
            dsp.process(frames, position);
            position += frames;
        };
        QObject::connect(&sampleClock, &QTimer::timeout, &sampleClock, block);
        UI::bindRefreshTimer(sampleClock, &sampleClock);
        sampleClock.start();
        auto speed = [&](const Rack::Device &device) {
            const auto angle = session->fanAngle(context, device);
            QElapsedTimer watch;
            watch.start();
            settle(168);
            const auto degrees = std::fmod(session->fanAngle(context, device) - angle + 360.0, 360.0);
            return degrees * 1000.0 / (720 * watch.elapsed());
        };
        settle(300);
        const double control = speed(*midiDevice);
        expect(control > 0.025 && control < 0.22, "control event drives only low speed");
        message[0] = 0x90;
        message[2] = 40;
        level = 0.002f;
        settle(350);
        const auto soft = speed(*midiDevice);
        const auto quiet = speed(*audioDevice);
        message[2] = 119;
        level = 0.92f;
        settle(420);
        const auto loud = speed(*audioDevice);
        const auto strong = speed(*midiDevice);
        report(QString("Speeds CC=%1 Note40=%2 Note119=%3 audio low=%4 high=%5")
                   .arg(control)
                   .arg(soft)
                   .arg(strong)
                   .arg(quiet)
                   .arg(loud));
        expect(soft > control && strong > soft + 0.23 && loud > quiet + 0.3,
               "level and note velocity control independent fans");
        const auto *reading = session->reading(context, midiIn);
        expect(reading && qRound(reading->heldPeak * 127) == 119, "velocity retained for the MIDI indicator");
        const auto *right = session->reading(context, audioIn);
        const auto *left = session->socket(endpoint(root, port(root, split, false, 0)));
        const auto *rightPort = session->socket(endpoint(root, audioIn));
        const std::array<const Rack::Socket *, 2> pair{left, rightPort};
        const auto *combined = session->reading(context, left->meterPort, pair);
        expect(right && combined && qAbs(combined->latestPeak - level) < 0.001 &&
                   qAbs(right->latestPeak - level) < 0.001,
               "fan and combined meter share the right-channel peak");
        level = 0;
        message[0] = 0;
        settle(200);
        const auto coasting = speed(*midiDevice);
        settle(1720);
        const auto idle = speed(*midiDevice);
        sampleClock.stop();
        expect(coasting > idle && idle < 0.001, "MIDI fan comes to rest gradually");
        expect(session->wires().size() == 2 && host.loadedModuleNodes_.size() == 2,
               "fan never changes routing");
        report("PASS shared peak readout, configured speed, rolling strength, MIDI velocity and coasting");
    }
