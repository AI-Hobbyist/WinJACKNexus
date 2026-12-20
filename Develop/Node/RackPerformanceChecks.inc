// SPDX-License-Identifier: AGPL-3.0-only
    struct ProcessCost
    {
        quint64 ticks;
        quint64 workingSet;
        static ProcessCost read()
        {
            FILETIME created{}, exited{}, kernel{}, user{};
            PROCESS_MEMORY_COUNTERS memory{};
            expect(GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user) &&
                       K32GetProcessMemoryInfo(GetCurrentProcess(), &memory, sizeof(memory)),
                   "process CPU and working set available");
            const auto ticks = [](FILETIME time) {
                return (quint64(time.dwHighDateTime) << 32) | time.dwLowDateTime;
            };
            return {ticks(kernel) + ticks(user), memory.WorkingSetSize};
        }
    };

    struct PaintTimes final : QObject
    {
        QElapsedTimer clock;
        std::vector<double> samples;
        qint64 previous = -1;
        bool eventFilter(QObject *, QEvent *event) override
        {
            if (event->type() == QEvent::Paint)
            {
                const auto now = clock.nsecsElapsed();
                if (previous >= 0)
                    samples.push_back((now - previous) / 1e6);
                previous = now;
            }
            return false;
        }
    };

    void performance()
    {
        constexpr int lanes = 8;
        constexpr int frames = 256;
        const auto screen = window->screen()->availableGeometry();
        window->resize(QSize(1450, 820).boundedTo(screen.size() - QSize(44, 112)));
        window->move(screen.topLeft() + QPoint(12, 42));
        root = addCabinet(main, QStringLiteral("主总线"));
        voice = addCabinet(root, QStringLiteral("人声"));
        space = addCabinet(voice, QStringLiteral("空间"));
        for (auto *canvas : {root, voice, space})
            for (int ch = 2; ch < lanes; ++ch)
            {
                expect(canvas->addInterfaceNode("audio_in", {-560.0, (ch - 4) * 94.0}),
                       "additional input lane");
                expect(canvas->addInterfaceNode("audio_out", {560.0, (ch - 4) * 94.0}),
                       "additional output lane");
            }
        comp = insert(root, "mod_compressor");
        eq = insert(voice, "mod_parametric_eq");
        reverb = insert(space, "mod_reverb");
        for (int ch = 0; ch < lanes; ++ch)
        {
            wire(root, boundary(root, "audio_in", ch), port(root, comp, false, ch));
            wire(root, port(root, comp, true, ch), boundary(voice, "audio_in", ch));
            wire(voice, boundary(voice, "audio_in", ch), port(voice, eq, false, ch));
            wire(voice, port(voice, eq, true, ch), boundary(space, "audio_in", ch));
            wire(space, boundary(space, "audio_in", ch), port(space, reverb, false, ch));
            wire(space, port(space, reverb, true, ch), boundary(space, "audio_out", ch));
            wire(voice, boundary(space, "audio_out", ch), boundary(voice, "audio_out", ch));
            wire(root, boundary(voice, "audio_out", ch), boundary(root, "audio_out", ch));
        }
        session->refresh();
        const auto context = root->sceneContext().id;
        const auto edges = session->wires();
        const auto &runtime = *host.subGraphPorts_->at(context);
        expect(edges.size() == 64 && runtime.processors.size() == 3 && runtime.sampleRate == 48000 &&
                   frames <= runtime.maxFrames,
               "fixed processing topology");
        showGraph(space);
        space->zoomFit();
        window->raise();
        window->activateWindow();
        settle(160);
        auto *crumbs = window->findChild<QWidget *>("patchbay.breadcrumbs");
        expect(crumbs && crumbs->isVisible() &&
                   crumbs->accessibleName() == QStringLiteral("主图/主总线/人声/空间"),
               "current graph has a complete three-level breadcrumb");
        capture(window, "85-graph-baseline");

        auto &dsp = graph();
        std::array<float *, lanes> inputs{}, outputs{};
        std::array<std::array<float, frames>, lanes> waveforms{};
        for (int ch = 0; ch < lanes; ++ch)
        {
            inputs[ch] = dsp.audio(dsp.slot(boundary(root, "audio_in", ch)));
            outputs[ch] = dsp.audio(dsp.slot(boundary(root, "audio_out", ch)));
            expect(inputs[ch] && outputs[ch], "all benchmark buffers are live");
            for (int sample = 0; sample < frames; ++sample)
                waveforms[ch][sample] =
                    float((0.72 - ch * 0.06) * std::sin(sample * (ch + 3) * 2.0 * std::numbers::pi / frames));
        }
        // One short, real-time-paced offline stream for all comparisons. The
        // DSP thread records durations only. It does not access Qt or the UI.
        std::vector<double> blockUs(8192);
        std::atomic<size_t> written{0};
        std::atomic_bool valid{true};
        std::jthread audioThread([&](std::stop_token stop) {
            using Clock = std::chrono::steady_clock;
            auto due = Clock::now();
            const auto period = std::chrono::nanoseconds(1000000000LL * frames / 48000);
            size_t count = 0;
            while (!stop.stop_requested() && count < blockUs.size())
            {
                const auto before = Clock::now();
                if (!dsp.begin(frames))
                {
                    valid.store(false);
                    break;
                }
                for (int ch = 0; ch < lanes; ++ch)
                    std::copy(waveforms[ch].begin(), waveforms[ch].end(), inputs[ch]);
                dsp.process(frames, count * frames);
                blockUs[count] = std::chrono::duration<double, std::micro>(Clock::now() - before).count();
                for (const auto *output : outputs)
                    if (!std::isfinite(output[frames - 1]))
                        valid.store(false);
                written.store(++count);
                due += period;
                if (due < Clock::now() - period)
                    due = Clock::now();
                std::this_thread::sleep_until(due);
            }
        });
        const int fps = UI::ApplicationSettings::instance().frameRate();
        report(QString("PERF Windows screen=%1x%2 fps=%3 rate=48000 block=256 graph=3 instances=3 wires=64")
                   .arg(screen.width())
                   .arg(screen.height())
                   .arg(fps));
        const auto quantile = [](std::vector<double> values, double q) {
            if (values.empty())
                return -1.0;
            std::sort(values.begin(), values.end());
            return values[size_t(std::ceil(values.size() * q)) - 1];
        };
        auto measure = [&](const QString &phase, QWidget *view, Knob *drag = nullptr) {
            PaintTimes paints;
            paints.clock.start();
            view->installEventFilter(&paints);
            std::vector<double> intervals;
            QElapsedTimer clock;
            QEventLoop observe;
            QTimer cadence;
            UI::bindRefreshTimer(cadence, &cadence);
            qint64 previous = 0;
            const QPoint center = drag ? drag->rect().center() : QPoint();
            if (drag)
                QTest::mousePress(drag, Qt::LeftButton, {}, center);
            QObject::connect(&cadence, &QTimer::timeout, &observe, [&] {
                const auto now = clock.nsecsElapsed();
                if (previous)
                    intervals.push_back((now - previous) / 1e6);
                previous = now;
                if (drag && intervals.size() <= 24)
                {
                    const auto point = center + QPoint(0, int(intervals.size()));
                    QMouseEvent move(QEvent::MouseMove, QPointF(point), QPointF(drag->mapToGlobal(point)),
                                     Qt::NoButton, Qt::LeftButton, {});
                    QApplication::sendEvent(drag, &move);
                }
            });
            const auto before = ProcessCost::read();
            const auto start = written.load();
            clock.start();
            cadence.start();
            QTimer::singleShot(1200, Qt::PreciseTimer, &observe, &QEventLoop::quit);
            observe.exec();
            cadence.stop();
            const double duration = clock.nsecsElapsed() / 1e6;
            const auto finish = written.load();
            const auto after = ProcessCost::read();
            view->removeEventFilter(&paints);
            if (drag)
                QTest::mouseRelease(drag, Qt::LeftButton, {}, center + QPoint(0, 24));
            const std::vector<double> times(blockUs.begin() + start, blockUs.begin() + finish);
            expect(valid.load() && times.size() >= 50 && intervals.size() >= 10,
                   "finite output and usable timing samples");
            expect(runtime.processors.size() == 3 && host.loadedModuleNodes_.size() == 3 &&
                       session->wires() == edges &&
                       dsp.audio(dsp.slot(boundary(root, "audio_in", 0))) == inputs[0],
                   "same processors, audio storage and routes across display modes");
            const double corePercent = (after.ticks - before.ticks) / (duration * 100.0);
            const double memory = after.workingSet / (1024.0 * 1024.0);
            const auto format = [](double n) {
                return QString::number(n, 'f', 2);
            };
            report(QString("PERF %1 CPU-core-pct=%2 WS-MiB=%3 timer-ms=%4/%5 paint-ms=%6/%7 "
                           "DSP-us=%8/%9 blocks=%10 paints=%11")
                       .arg(phase)
                       .arg(format(corePercent))
                       .arg(format(memory))
                       .arg(format(quantile(intervals, 0.5)))
                       .arg(format(quantile(intervals, 0.95)))
                       .arg(format(quantile(paints.samples, 0.5)))
                       .arg(format(quantile(paints.samples, 0.95)))
                       .arg(format(quantile(times, 0.5)))
                       .arg(format(quantile(times, 0.95)))
                       .arg(times.size())
                       .arg(paints.samples.size()));
        };
        settle(180);
        measure("graph-A", space->viewport());
        measure("graph-B", space->viewport());
        showRack(context, 2068, 842);
        settle(350);
        expect(rack->animationRunning() && rack->frameRate() == fps, "rack follows the application FPS");
        measure("front", rack);
        auto *control = dial(comp, "all/thresholdDb");
        const auto initial = control->value();
        measure("gesture", rack, control);
        expect(std::abs(control->value() - initial) > 0.05, "one continuous gesture reached the real effect");
        capture(rack, "86-performance-front");
        rack->setRear(true);
        settle(700);
        measure("dense", rack);
        capture(rack, "87-performance-rear");
        session->openWindow(context, true);
        Rack::RackWindow *other = nullptr;
        for (auto *widget : QApplication::topLevelWidgets())
            if (auto *candidate = dynamic_cast<Rack::RackWindow *>(widget); candidate && candidate != rack)
                other = candidate;
        expect(other && QTest::qWaitForWindowExposed(other), "second rack is visible");
        other->resize(QSize(700, rack->height()));
        other->move(screen.topRight() - QPoint(other->width() + 20, -14));
        other->setRear(false);
        settle(340);
        const auto index = other->frameNumber();
        measure("dual", rack);
        expect(other->frameNumber() > index && rack->animationRunning(), "both racks advanced");
        rack->hide();
        other->hide();
        settle(150);
        const auto a = rack->frameNumber(), b = other->frameNumber();
        measure("hidden", space->viewport());
        expect(!rack->animationRunning() && !other->animationRunning() && a == rack->frameNumber() &&
                   b == other->frameNumber(),
               "hidden rack windows did not tick");
        audioThread.request_stop();
        audioThread.join();
        report("PASS one continuous signal, six display cases, one gesture, zero hidden rack ticks");
    }
