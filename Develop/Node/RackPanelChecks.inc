// SPDX-License-Identifier: AGPL-3.0-only
    static void addInputs(PatchbayCanvas *owner, int total)
    {
        for (int i = 2; i < total; ++i)
            expect(owner->addInterfaceNode("audio_in", {}), "add audio boundary");
    }

    static void createStereoFile(const QString &path)
    {
        QFile output(path);
        expect(output.open(QIODevice::WriteOnly), "open test WAV");
        QDataStream stream(&output);
        stream.setByteOrder(QDataStream::LittleEndian);
        constexpr quint32 rate = 48000, frames = rate * 2, bytes = frames * 4;
        stream.writeRawData("RIFF", 4);
        stream << quint32(bytes + 36);
        stream.writeRawData("WAVEfmt ", 8);
        stream << quint32(16) << quint16(1) << quint16(2) << quint32(rate) << quint32(rate * 4) << quint16(4)
               << quint16(16);
        stream.writeRawData("data", 4);
        stream << quint32(bytes);
        for (quint32 i = 0; i < frames; ++i)
            stream << qint16(std::sin(0.06544984695 * i) * 12000)
                   << qint16(std::sin(0.13089969390 * i) * 22000);
        expect(stream.status() == QDataStream::Ok && output.flush(), "valid stereo PCM test signal");
    }

    void panels()
    {
        root = addCabinet(main, QStringLiteral("信号处理"));
        const auto context = root->sceneContext().id;
        addInputs(root, 8);
        expect(root->addInterfaceNode("midi_out", {}), "MIDI return");
        auto audioSwitch = insert(root, "wjn_signal_switch_stereo");
        auto gain = insert(root, "wjn_signal_switch_gain_stereo");
        auto player = insert(root, "wjn_signal_switch_sound");
        auto midiSwitch = insert(root, "wjn_signal_switch_midi");
        voice = addCabinet(root, QStringLiteral("监听"));
        const auto child = voice->sceneContext().id;
        addInputs(voice, 10);
        auto peak = insert(voice, "wjn_signal_switch_peak_7_1");
        auto classic = insert(voice, "mod_classic_mixer_8");
        auto medium = insert(voice, "mod_classic_mixer_16");
        auto large = insert(voice, "mod_classic_mixer_24");
        for (int i = 0; i < 8; ++i)
        {
            auto source = boundary(root, "audio_in", i);
            if (i < 2)
            {
                wire(root, source, port(root, audioSwitch, false, i));
                wire(root, port(root, audioSwitch, true, i), port(root, gain, false, i));
                source = port(root, gain, true, i);
                wire(root, port(root, player, true, i), boundary(voice, "audio_in", 8 + i));
                wire(voice, boundary(voice, "audio_in", 8 + i), port(voice, classic, false, i));
                wire(voice, port(voice, classic, true, i), boundary(voice, "audio_out", i));
                wire(root, boundary(voice, "audio_out", i), boundary(root, "audio_out", i));
            }
            wire(root, source, boundary(voice, "audio_in", i));
            wire(voice, boundary(voice, "audio_in", i), port(voice, peak, false, i));
        }
        wire(root, boundary(root, "midi_in", 0), port(root, midiSwitch, false, 0));
        wire(root, port(root, midiSwitch, true, 0), boundary(root, "midi_out", 0));
        showRack(context, 1420, 968);
        const auto before = session->wires();
        auto &service = ControlDeck::Service::instance();
        auto deck = [&](const Id &client) {
            const auto *device = session->device(context, client);
            auto *entry = device ? service.find(device->deckId) : nullptr;
            expect(entry, "real Control Deck endpoint");
            return entry;
        };
        const auto gainId = deck(gain)->id;
        const auto switchId = deck(audioSwitch)->id;
        const auto midiId = deck(midiSwitch)->id;
        auto *sound = deck(player)->sound;
        expect(sound && service.setGainRange(gainId, -24, 12) && service.setGain(gainId, -6),
               "use the gain node's current range");
        settle();
        auto *knob = dynamic_cast<Knob *>(rackControl(gain, "rack.gain"));
        expect(knob && nearValue(knob->value(), -6) && knob->property("rack.minimum").toInt() == -24 &&
                   knob->property("rack.maximum").toInt() == 12,
               "gain range and readback in rack");
        QTest::keyClick(knob, Qt::Key_Up);
        expect(nearValue(service.find(gainId)->gainDb, -5.64), "one linked control updates gain");
        auto &dsp = graph();
        const auto audio = [&](const Id &p) {
            return dsp.audio(dsp.slot(p));
        };
        const auto process = [&](bool notes) {
            constexpr unsigned frames = 512;
            if (!dsp.begin(frames))
                expect(false, "Control Deck input block");
            for (int i = 0; i < 8; ++i)
                std::fill_n(audio(boundary(root, "audio_in", i)), frames, i == 7 ? 1.25f : (i + 1) * 0.1f);
            const uint8_t note[] = {0x93, 59, 101};
            if (notes)
                expect(dsp.appendMidi(dsp.slot(boundary(root, "midi_in", 0)), {31, 3, note}, frames),
                       "MIDI switch input");
            dsp.process(frames, position);
            position += frames;
        };
        const auto *events = dsp.midi(dsp.slot(boundary(root, "midi_out", 0)));
        process(true);
        expect(events && events->eventCount == 1 && events->events[0].frame == 31 &&
                   events->events[0].data[2] == 101,
               "MIDI switch sends exact frame and velocity");
        const double factor = std::pow(10., -5.64 / 20);
        for (int i = 0; i < 2; ++i)
            expect(nearValue(audio(port(root, gain, true, i))[511], factor * (i + 1) * 0.1),
                   "linked gain applies to the correct stereo samples");
        for (int i = 0; i < 8; ++i)
            expect(nearValue(audio(port(voice, peak, false, i))[511], i < 2    ? factor * (i + 1) * 0.1
                                                                      : i == 7 ? 1.25
                                                                               : (i + 1) * 0.1),
                   "eight distinct inputs, including a clipped last channel");
        auto *audioPower = dynamic_cast<UI::Controls::PowerButton *>(rackControl(audioSwitch, "rack.switch"));
        auto *midiPower = dynamic_cast<UI::Controls::PowerButton *>(rackControl(midiSwitch, "rack.switch"));
        expect(audioPower && midiPower && audioPower->isChecked() && midiPower->isChecked() &&
                   !audioPower->icon().isNull() && !midiPower->icon().isNull(),
               "shared rack signal power buttons");
        const auto onIcon = audioPower->icon().cacheKey();
        const auto onHint = audioPower->toolTip();
        QTest::mouseClick(audioPower, Qt::LeftButton);
        QTest::keyClick(midiPower, Qt::Key_Space);
        settle(70);
        expect(!audioPower->isChecked() && !midiPower->isChecked() &&
                   onIcon != audioPower->icon().cacheKey() && onHint != audioPower->toolTip(),
               "click and keyboard both change icon and accessible state");
        process(false);
        process(true);
        expect(!service.find(switchId)->desired && !service.find(midiId)->desired &&
                   events->eventCount == 0 && audio(port(root, gain, true, 0))[511] == 0,
               "audio and MIDI switches cut their respective signals");
        expect(service.setEnabled({switchId, midiId}, true), "restore both switches from Control Deck");
        settle(80);
        for (auto client : {audioSwitch, midiSwitch})
            expect(qobject_cast<QAbstractButton *>(rackControl(client, "rack.switch"))->isChecked(),
                   "active switch confirmed in rack");
        expect(onIcon == audioPower->icon().cacheKey() && onHint == audioPower->toolTip(),
               "restoring from Control Deck updates the rack symbol and hint");
        const auto channels = [&](const Id &client) {
            return session->request(child, client, {{"op", "mix.read"}}).value("channels").toArray();
        };
        auto strips = channels(classic);
        expect(strips.size() == 9 && channels(medium).size() == 14 && channels(large).size() == 22 &&
                   strips[6].toObject().value("stereo").toBool() && !strips[7].toObject().contains("solo") &&
                   !strips[8].toObject().contains("mute"),
               "classic mixer maps actual mono, stereo, master and monitor capabilities");
        using Fader = UI::Controls::ConsoleFader;
        auto *fader = dynamic_cast<Fader *>(rackControl(classic, "rack.mix.0.fader"));
        expect(fader && fader->property("wjn.hideMeterScale").toBool() && fader->value() == 0,
               "rack keeps fader value without meter scale");
        QTest::keyClick(fader, Qt::Key_Down);
        QTest::mouseClick(rackControl(classic, "rack.mix.0.mute"), Qt::LeftButton);
        QTest::mouseClick(rackControl(classic, "rack.mix.1.solo"), Qt::LeftButton);
        strips = channels(classic);
        expect(nearValue(strips[0].toObject().value("fader").toDouble(), -0.5) &&
                   strips[0].toObject().value("mute").toBool() && strips[1].toObject().value("solo").toBool(),
               "rack fader, M and S reach the actual mixer");
        QTemporaryDir files;
        const auto wave = files.filePath(QStringLiteral("双声道 500+1000 Hz.wav"));
        createStereoFile(wave);
        // Use the Windows Qt dialog to select a real file from this isolated run.
        QApplication::setAttribute(Qt::AA_DontUseNativeDialogs, true);
        QTimer::singleShot(250, rack, [&] {
            auto *dialog = qobject_cast<QFileDialog *>(QApplication::activeModalWidget());
            expect(dialog && dialog->isVisible(), "visible file chooser");
            QTimer::singleShot(3500, dialog, &QDialog::reject);
            auto *filename = dialog->findChild<QLineEdit *>("fileNameEdit");
            expect(filename, "WAV file name field");
            filename->setText(wave);
            expect(dialog->selectedFiles().value(0) == wave, "dialog has selected the signal file");
            static_cast<QDialog *>(dialog)->accept();
        });
        QTest::mouseClick(rackControl(player, "rack.soundFile"), Qt::LeftButton);
        const auto decoded =
            QTest::qWaitFor([&] { return sound->ready() || !sound->error().isEmpty(); }, 4000);
        if (!sound->ready())
            report(QString("AUDIO DECODE pending=%1 path=%2 message=%3")
                       .arg(sound->loading())
                       .arg(sound->path(), sound->error()));
        expect(decoded && sound->ready() && sound->path() == wave, "BASS decodes selected stereo WAV");
        settle();
        QTest::mouseClick(rackControl(player, "rack.play"), Qt::LeftButton);
        QObject::connect(&sampleClock, &QTimer::timeout, &sampleClock, [&] { process(true); });
        sampleClock.start(1000 / UI::ApplicationSettings::instance().frameRate());
        settle(235);
        expect(sound->playing() && rackControl(player, "rack.stop")->isEnabled() &&
                   rackControl(player, "rack.soundName")->toolTip() == wave,
               "file, playing status and stop enabled");
        for (int i = 0; i < 2; ++i)
        {
            const auto *samples = audio(port(root, player, true, i));
            expect(*std::max_element(samples, samples + 512) > (i ? 0.6f : 0.3f),
                   "decoded left and right audio");
        }
        auto *meter = dynamic_cast<Fader *>(rackControl(classic, "rack.mix.1.fader"));
        expect(meter && meter->displayedLevelDb(0) > -24, "mapped mixer meter receives playback");
        capture(rack, "42-control-deck");
        QTest::mouseClick(rackControl(player, "rack.stop"), Qt::LeftButton);
        settle(100);
        expect(!sound->playing() && !rackControl(player, "rack.stop")->isEnabled(),
               "stop feeds back to front");
        QTest::mouseClick(rackControl(classic, "rack.editor"), Qt::LeftButton);
        settle(160);
        QWidget *editor{};
        for (auto *candidate : QApplication::topLevelWidgets())
            if (candidate->objectName() == "classicMixer.window" && candidate->isVisible())
                editor = candidate;
        expect(editor && QTest::qWaitForWindowExposed(editor), "visible classic console");
        auto *channel = dynamic_cast<Fader *>(editor->findChild<QWidget *>("classicMixer.strip.0.fader"));
        auto *muted = editor->findChild<QAbstractButton *>("classicMixer.strip.0.mute");
        auto *solo = editor->findChild<QAbstractButton *>("classicMixer.strip.1.solo");
        expect(channel && muted && solo && !channel->property("wjn.hideMeterScale").toBool() &&
                   nearValue(channel->value(), -0.5) && muted->isChecked() && solo->isChecked(),
               "standalone mixer retains its scale and matches the rack");
        if (auto *scroll = editor->findChild<QScrollArea *>("classicMixer.verticalScroll"))
            scroll->ensureWidgetVisible(muted);
        QTest::keyClick(channel, Qt::Key_Down);
        QTest::keyClick(muted, Qt::Key_Space);
        QTest::keyClick(solo, Qt::Key_Space);
        settle(115);
        expect(nearValue(dynamic_cast<Fader *>(rackControl(classic, "rack.mix.0.fader"))->value(), -1) &&
                   !qobject_cast<QAbstractButton *>(rackControl(classic, "rack.mix.0.mute"))->isChecked() &&
                   !qobject_cast<QAbstractButton *>(rackControl(classic, "rack.mix.1.solo"))->isChecked() &&
                   before == session->wires(),
               "editor changes fader and M/S without repatching");
        sampleClock.stop();
        report("PASS 8/16/24 mixer strip coverage, M/S, gate, linked gain, MIDI, 7.1 peak, WAV playback");
    }
