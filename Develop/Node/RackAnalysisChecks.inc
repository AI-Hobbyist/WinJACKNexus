// SPDX-License-Identifier: AGPL-3.0-only
    void analysisPanels()
    {
        root = addCabinet(main, QStringLiteral("时域"));
        voice = addCabinet(root, QStringLiteral("频域"));
        space = addCabinet(root, QStringLiteral("能量"));
        addInputs(root, 12);
        addInputs(voice, 4);
        addInputs(space, 4);
        const std::array<PatchbayCanvas *, 3> owners{root, voice, space};
        const QStringList modules{"oscilloscope",   "spectrogram", "spectrum_bars",
                                  "spectrum_curve", "polar",       "loudness"};
        std::vector<Id> clients;
        for (int index = 0; index < modules.size(); ++index)
        {
            auto *owner = owners[index / 2];
            auto client = insert(owner, "wjn_signal_switch_" + modules[index] + "_stereo");
            clients.push_back(client);
            for (int i = 0; i < 2; ++i)
            {
                auto source = boundary(root, "audio_in", index * 2 + i);
                if (owner != root)
                {
                    const auto inlet = boundary(owner, "audio_in", (index % 2) * 2 + i);
                    wire(root, source, inlet);
                    source = inlet;
                }
                wire(owner, source, port(owner, client, false, i));
            }
        }
        showRack(root->sceneContext().id, 1384, 924);
        auto plot = [&](int index) {
            auto *chart =
                dynamic_cast<UI::AudioAnalysisWidget *>(rackControl(clients[index], "rack.analysis"));
            expect(chart && chart->isVisible() && chart->width() > 500, "embedded real analysis widget");
            return chart;
        };
        auto &engine = graph();
        std::array<size_t, 12> inputs{};
        for (int i = 0; i < 12; ++i)
            inputs[i] = engine.slot(boundary(root, "audio_in", i));
        const auto signal = [&] {
            constexpr unsigned frames = 1024;
            if (!engine.begin(frames))
                expect(false, "analysis block available");
            for (int i = 0; i < 12; ++i)
            {
                float *samples = engine.audio(inputs[i]);
                for (unsigned frame = 0; frame < frames; ++frame)
                    samples[frame] = float((i % 2 ? 0.35 : 0.65) *
                                           std::sin((i % 2 ? 32 : 16) * 6.283185307179586 * frame / frames));
            }
            engine.process(frames, position);
            position += frames;
        };
        QObject::connect(&sampleClock, &QTimer::timeout, &sampleClock, signal);
        sampleClock.start(1000 / UI::ApplicationSettings::instance().frameRate());
        settle(700);
        const auto verify = [&](UI::AudioAnalysisWidget *chart, bool spectrum) {
            const auto rms = chart->rmsLevels();
            expect(nearValue(rms[0], 0.65 / std::sqrt(2.)) && nearValue(rms[1], 0.35 / std::sqrt(2.)),
                   "live analysis RMS agrees with both generated channels");
            if (spectrum)
                expect(nearValue(chart->dominantFrequency(0), 750) &&
                           nearValue(chart->dominantFrequency(1), 1500),
                       "FFT bins correspond to the correct input channels");
        };
        for (int i = 0; i < 4; ++i)
            verify(plot(i), i > 0);
        const auto checkLcd = [&](const QImage &image, int index) {
            auto *view = plot(index);
            const UI::Controls::RackStyle style(*view);
            const auto corner = view->mapTo(rack, QPoint());
            expect(view->property("wjn.rackDisplay").toBool() &&
                       image.pixelColor(corner + QPoint(2, 30)) == style.lcdFrame &&
                       image.pixelColor(corner + QPoint(6, 30)) == style.lcdSurface,
                   "analysis frame and screen match the color LCD tokens");
        };
        const auto frequency = capture(rack, "43-analysis-time-frequency");
        for (int i = 0; i < 4; ++i)
            checkLcd(frequency, i);
        rack->locate(space->sceneContext().id);
        settle(350);
        verify(plot(4), false);
        const auto *loudness = session->device(space->sceneContext().id, clients.back());
        auto captureSource = ControlDeck::Service::instance().analysis(loudness->deckId);
        expect(captureSource && captureSource->loudnessPreset == "ebu-r128",
               "node loudness preset preserved");
        auto *level = plot(5);
        expect(QTest::qWaitFor(
                   [&] {
                       const auto snapshot = level->loudnessSnapshot();
                       return snapshot.processedFrames >= 24000 && snapshot.momentaryLufs.valid &&
                              snapshot.samplePeakDbfs.valid &&
                              nearValue(snapshot.samplePeakDbfs.value, 20 * std::log10(0.65));
                   },
                   2500),
               "displayed loudness and sample peak use the real session");
        expect(captureSource->numeric.load() && level->property("wjn.inlineLoudness").toBool() &&
                   !level->findChild<QWidget *>("controlDeck.loudnessReadout.0")->isVisible(),
               "rack uses bar readouts without changing the node's numeric view");
        const auto energy = capture(rack, "44-analysis-energy");
        checkLcd(energy, 4);
        checkLcd(energy, 5);
        const auto count = host.loadedModuleNodes_.size();
        const auto before = session->wires();
        session->openWindow(voice->sceneContext().id, true);
        Rack::RackWindow *second{};
        for (auto *candidate : QApplication::topLevelWidgets())
            if (auto *view = dynamic_cast<Rack::RackWindow *>(candidate); view && view != rack)
                second = view;
        expect(second && QTest::qWaitForWindowExposed(second), "second visible view");
        second->resize(710, 912);
        second->move(18, 12);
        second->locate(voice->sceneContext().id);
        rack->resize(1376, 912);
        rack->locate(voice->sceneContext().id);
        settle(220);
        UI::AudioAnalysisWidget *other{};
        for (auto *widget : second->findChildren<QWidget *>("rack.analysis"))
            if (widget->isVisible() && widget->property("rack.client").toString().toStdString() == clients[2])
                other = dynamic_cast<UI::AudioAnalysisWidget *>(widget);
        expect(other && other != plot(2) && other->rmsLevels() == plot(2)->rmsLevels() &&
                   other->dominantFrequency(0) == 750,
               "two views share one signal history");
        expect(count == 6 && count == host.loadedModuleNodes_.size() && session->wires() == before,
               "secondary view creates no new nodes and changes no connections");
        sampleClock.stop();
        // Compare actual pixels with the same final captured block. Locating an
        // existing plot and switching the editor layout must not resize the LCD.
        rack->raise();
        rack->activateWindow();
        rack->locate(space->sceneContext().id);
        settle(180);
        const auto display = [&](const QString &name) {
            auto *lcd = plot(5);
            const QRect rect(lcd->mapTo(rack, QPoint()), lcd->size());
            expect(lcd->visibleRegion().boundingRect() == lcd->rect(), "complete LCD inside the rack");
            return capture(rack, name).copy(rect);
        };
        const auto fixed = display("57-lcd-preset");
        auto &service = ControlDeck::Service::instance();
        const auto endpointId = session->device(space->sceneContext().id, clients.back())->deckId;
        auto *editor = service.showEditor();
        expect(editor && QTest::qWaitForWindowExposed(editor), "visible Control Deck editor");
        editor->resize(1120, 826);
        editor->move(24, 32);
        service.state.cards[endpointId].geometry = QRect(12, 12, 770, 585);
        service.notify();
        settle(140);
        const auto usePanelMenu = [&](const auto &operation) {
            editor->raise();
            editor->activateWindow();
            settle();
            QWidget *panel{};
            for (auto *widget : editor->findChildren<QWidget *>("controlDeck.analysisPlot"))
                if (widget->isVisible() && widget->findChild<QWidget *>("controlDeck.loudnessReadout.0"))
                    panel = widget;
            expect(panel && !panel->property("wjn.rackDisplay").toBool(),
                   "Control Deck keeps its original display");
            bool used = false;
            QTimer::singleShot(150, editor, [&] {
                auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
                expect(menu && menu->isVisible(), "visible analysis context menu");
                operation(menu);
                used = true;
                menu->close();
            });
            expect(QMetaObject::invokeMethod(panel, "customContextMenuRequested", Qt::DirectConnection,
                                             Q_ARG(QPoint, QPoint(12, 12))) &&
                       used,
                   "Control Deck handled the command");
            rack->raise();
            rack->activateWindow();
            settle(180);
        };
        usePanelMenu([&](QMenu *menu) {
            auto *horizontal = menu->findChild<QAction *>("controlDeck.arrangement.1");
            auto *bars = menu->findChild<QAction *>("controlDeck.analysisMode.1");
            expect(horizontal && bars, "editor layout and readout mode");
            horizontal->trigger();
            bars->trigger();
        });
        expect(!captureSource->numeric.load() && !captureSource->verticalArrangement.load(),
               "the editor switches to horizontal bars");
        expect(display("58-lcd-layout") == fixed, "changing the editor leaves rack LCD pixels identical");
        captureSource->layoutRows.store(4);
        captureSource->layoutColumns.store(2);
        service.notify(true);
        settle(130);
        expect(display("59-lcd-grid") == fixed, "editor custom grid does not move rack metrics");
        usePanelMenu([&](QMenu *menu) {
            for (unsigned i = 5; i < 8; ++i)
            {
                auto *choice = menu->findChild<QAction *>(QStringLiteral("controlDeck.metric.%1").arg(i));
                expect(choice && !choice->isChecked(), "extra metric is available in the editor");
                choice->setChecked(true);
            }
        });
        expect(captureSource->metricMask.load() == 0xff, "all eight indicators selected in the editor");
        const auto expanded = display("60-lcd-eight");
        expect(expanded != fixed &&
                   expanded.copy(0, 0, expanded.width(), 28) == fixed.copy(0, 0, fixed.width(), 28),
               "additional meters occupy the same screen and preserve fixed reference numbers");
        usePanelMenu([&](QMenu *menu) {
            auto *presets = menu->findChild<QMenu *>("controlDeck.loudnessPresetMenu");
            expect(presets && presets->actions().size() > 1, "original loudness presets");
            for (auto *action : presets->actions())
                if (!action->isChecked() && action->text().contains("-14"))
                {
                    action->trigger();
                    return;
                }
            expect(false, "alternate loudness reference");
        });
        const auto revised = display("61-lcd-reference");
        expect(revised.copy(0, 0, revised.width(), 28) != expanded.copy(0, 0, expanded.width(), 28),
               "a preset change updates the LCD reference strip");
        expect(host.loadedModuleNodes_.size() == count && session->wires() == before,
               "presentation choices do not change audio instances or routes");
        report("PASS six analysis devices, 750/1500 Hz, EBU R128 and shared live data");
    }
