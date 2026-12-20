// SPDX-License-Identifier: AGPL-3.0-only
    void csvLogs()
    {
        const QDir expected(QDir(QCoreApplication::applicationDirPath()).filePath("lufs_log"));
        QSettings settings(QSettings::defaultFormat(), QSettings::UserScope, "WinJACKNexus", "Meterbridge");
        const QString key = "logRootDirectory";
        expect(!settings.contains(key) && Common::meterLogDirectory() == expected.path(),
               "first run uses the directory beside the executable");
        settings.setValue(key, "   ");
        const auto unique = QUuid::createUuid().toString(QUuid::Id128);
        const QString bridge = "Bridge-" + unique;
        const QString deck = "Deck-" + unique;
        Common::MeterProbeDescriptor descriptor;
        descriptor.instanceId = descriptor.clientName = bridge.toStdString();
        descriptor.channelCount = 2;
        auto state = std::make_shared<Common::MeterProbeRealtimeState>();
        expect(Common::registerMeterProbe(descriptor, state), "isolated meter registration");
        state->setOnline(true);
        Meter::LiveMeterDataProvider provider;
        auto snapshot = [&] {
            auto views = provider.snapshots();
            expect(views.size() == 1, "only the isolated meter is present");
            return views.front();
        };
        expect(snapshot().globalSettings.logRootDirectory == expected.path(),
               "blank legacy preference resolves to lufs_log");
        Meter::MeterViewCommand command;
        command.type = Meter::MeterViewCommandType::setGlobalLogRootDirectory;
        command.textValue = images.filePath("自定义 CSV");
        expect(provider.dispatch(command) && settings.value(key) == command.textValue &&
                   snapshot().csvPreview.logRootDirectory == command.textValue,
               "a custom directory is preserved in the provider and settings");
        command.textValue.clear();
        expect(provider.dispatch(command) && !settings.contains(key) &&
                   snapshot().globalSettings.logRootDirectory == expected.path(),
               "empty command restores the portable default");
        command.type = Meter::MeterViewCommandType::setRecording;
        command.instanceId = bridge;
        command.enabled = true;
        expect(provider.dispatch(command) && !expected.exists(bridge),
               "start alone does not create a CSV session");
        Common::MeterSnapshot sample;
        sample.processedFrames = 4800;
        state->publish(sample);
        snapshot();

        auto verifyFile = [&](const QString &name) {
            const QDir folder(expected.filePath(name));
            QString path;
            expect(QTest::qWaitFor(
                       [&] {
                           const auto files = folder.entryList({"*.csv"}, QDir::Files);
                           if (files.size() != 1)
                               return false;
                           path = folder.filePath(files.first());
                           QFile csv(path);
                           return csv.open(QIODevice::ReadOnly) &&
                                  csv.readLine().startsWith("localTime,elapsedMilliseconds,peakDbfs,") &&
                                  csv.readLine().count(',') == 9;
                       },
                       2500),
                   "real CSV header and ten-column sample in lufs_log");
            report("CSV " + path);
        };
        verifyFile(bridge);
        Common::unregisterMeterProbe(descriptor.instanceId, state);

        root = addCabinet(main, QStringLiteral("响度记录"));
        addInputs(root, 2);
        const auto client = insert(root, "wjn_signal_switch_loudness_stereo");
        for (int channel = 0; channel < 2; ++channel)
            wire(root, boundary(root, "audio_in", channel), port(root, client, false, channel));
        showRack(root->sceneContext().id, 760, 620);
        auto &service = ControlDeck::Service::instance();
        const auto *device = session->device(root->sceneContext().id, client);
        expect(device, "rack loudness node present");
        auto source = service.analysis(device->deckId);
        expect(bool(source), "live loudness session");
        source->clientName = deck;
        source->csvUseGlobal = true;
        source->csvEnabled = true;
        service.notify();
        settle(80);
        auto &engine = graph();
        constexpr unsigned frames = 1024;
        for (unsigned position = 0; position < 12 * frames; position += frames)
        {
            expect(engine.begin(frames), "loudness CSV block");
            for (int channel = 0; channel < 2; ++channel)
            {
                auto *audio = engine.audio(engine.slot(boundary(root, "audio_in", channel)));
                for (unsigned frame = 0; frame < frames; ++frame)
                    audio[frame] = 0.42f * std::sin(0.09f * (position + frame));
            }
            engine.process(frames, position);
        }
        verifyFile(deck);
    }
