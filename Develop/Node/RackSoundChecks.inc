// SPDX-License-Identifier: AGPL-3.0-only
    // Observe only the test process's Windows render session. This does not
    // open a loopback stream or record audio from other applications.
    static float rackSoundPeak(IAudioSessionManager2 *manager, int duration)
    {
        using Microsoft::WRL::ComPtr;
        ComPtr<IAudioMeterInformation> meter;
        float peak = 0;
        QElapsedTimer timer;
        timer.start();
        while (timer.elapsed() < duration)
        {
            if (!meter)
            {
                ComPtr<IAudioSessionEnumerator> sessions;
                int count = 0;
                if (SUCCEEDED(manager->GetSessionEnumerator(&sessions)) &&
                    SUCCEEDED(sessions->GetCount(&count)))
                    for (int index = 0; index < count; ++index)
                    {
                        ComPtr<IAudioSessionControl> session;
                        ComPtr<IAudioSessionControl2> instance;
                        DWORD pid = 0;
                        if (SUCCEEDED(sessions->GetSession(index, &session)) &&
                            SUCCEEDED(session.As(&instance)) && instance->GetProcessId(&pid) == S_OK &&
                            pid == GetCurrentProcessId() && SUCCEEDED(session.As(&meter)))
                            break;
                    }
            }
            float sample = 0;
            if (meter && SUCCEEDED(meter->GetPeakValue(&sample)))
                peak = std::max(peak, sample);
            QTest::qWait(5);
        }
        return peak;
    }

    void rackSounds()
    {
        using Microsoft::WRL::ComPtr;
        auto &settings = UI::ApplicationSettings::instance();
        expect(!settings.rackSoundsEnabled() && settings.rackSoundDevice().isEmpty(),
               "rack sound default is off with Windows default output");
        root = addCabinet(main, QStringLiteral("机架操作音效"));
        const auto context = root->sceneContext().id;
        const auto gain = insert(root, "wjn_signal_switch_gain_stereo");
        split = insert(root, "mod_signal_splitter");
        showRack(context, 736, 800);
        const auto toggle = [&] {
            return static_cast<QToolButton *>(rackControl(gain, "rack.devicePower"));
        };
        expect(toggle()->isChecked(), "front power control");
        ComPtr<IMMDeviceEnumerator> endpoints;
        ComPtr<IMMDevice> device;
        ComPtr<IAudioSessionManager2> manager;
        expect(SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_INPROC_SERVER,
                                          IID_PPV_ARGS(&endpoints))),
               "Windows audio endpoint enumerator");
        if (FAILED(endpoints->GetDefaultAudioEndpoint(eRender, eConsole, &device)))
        {
            report("MANUAL/PENDING Windows default playback device unavailable");
            return;
        }
        expect(SUCCEEDED(device->Activate(__uuidof(IAudioSessionManager2), CLSCTX_INPROC_SERVER, nullptr,
                                          reinterpret_cast<void **>(manager.GetAddressOf()))),
               "render session manager");
        LPWSTR wide = nullptr;
        expect(SUCCEEDED(device->GetId(&wide)), "default device ID");
        const auto id = QString::fromWCharArray(wide);
        CoTaskMemFree(wide);
        const auto available = UI::rackSoundOutputs();
        expect(std::any_of(available.begin(), available.end(),
                           [&](const auto &item) { return item.id == id && !item.name.isEmpty(); }),
               "default render endpoint is selectable");

        static QMutex mutex;
        static QStringList messages;
        static QtMessageHandler old = nullptr;
        QLoggingCategory::setFilterRules(QStringLiteral("wjn.rack.sfx.debug=true"));
        old = qInstallMessageHandler(
            [](QtMsgType type, const QMessageLogContext &where, const QString &message) {
                if (qstrcmp(where.category, "wjn.rack.sfx") == 0)
                {
                    QMutexLocker lock(&mutex);
                    messages.append(message);
                }
                else if (old)
                    old(type, where, message);
            });
        auto takeLog = [] {
            QMutexLocker lock(&mutex);
            return std::exchange(messages, QStringList{});
        };
        QTest::mouseClick(toggle(), Qt::LeftButton);
        settle(120);
        expect(!toggle()->isChecked(), "front switch changes without a cue");
        expect(takeLog().isEmpty(), "disabled cue has no playback");
        auto listen = [&](const char *asset, int ms) {
            const float peak = rackSoundPeak(manager.Get(), ms);
            const auto events = takeLog();
            report(QString("SFX %1 peak %2").arg(events.join(" / ")).arg(peak, 0, 'f', 5));
            expect(events.size() == 1 && events.front().contains(asset) && events.front().contains("Playing"),
                   "exactly one correct WAV submitted");
            return peak;
        };
        settings.setRackSoundsEnabled(true);
        QTest::mouseClick(toggle(), Qt::LeftButton);
        float peak = listen("power-on.wav", 720);
        expect(toggle()->isChecked(), "enabled front button restores signal");
        settings.setRackSoundDevice(id);
        auto *branch = rackControl(split, "rack.branch.1");
        QTest::mouseClick(branch, Qt::LeftButton);
        const float fixedPeak = listen("power-off.wav", 520);
        rack->setRear(true);
        settle(160);
        auto drag = [this](QPoint a, QPoint b) {
            mouse(QEvent::MouseButtonPress, a);
            mouse(QEvent::MouseMove, (a + b) / 2);
            mouse(QEvent::MouseMove, b);
            mouse(QEvent::MouseButtonRelease, b);
        };
        const auto from = endpoint(root, port(root, gain, true, 0));
        const auto to = endpoint(root, port(root, split, false, 0));
        drag(center(from), center(endpoint(root, boundary(root, "midi_in", 0))));
        settle(90);
        expect(!session->connection(from) && takeLog().isEmpty(), "incompatible drag is silent");
        drag(center(from), center(to));
        peak = std::max(peak, listen("connect.wav", 510));
        expect(session->connection(from) && root->logicalConnections().size() == 1, "cable published");
        capture(rack, "84-sfx-cable");
        drag(center(to), QPoint(150, rack->height() - 110));
        peak = std::max(peak, listen("disconnect.wav", 420));
        expect(!session->connection(from) && root->logicalConnections().empty(), "cable removed");
        wire(root, from.port, to.port);
        settle(130);
        expect(session->connection(from) && takeLog().isEmpty(), "graph synchronization is silent");

        const QDir assets(QCoreApplication::applicationDirPath() + "/sfx");
        const auto path = assets.filePath("power-on.wav");
        auto read = [](const QString &fileName) {
            QFile file(fileName);
            return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
        };
        const QDir project(QCoreApplication::arguments().at(1));
        const auto original = read(path);
        const auto alternative = read(assets.filePath("power-off.wav"));
        expect(QFileInfo(assets.absolutePath())
                           .canonicalFilePath()
                           .compare(QFileInfo(project.filePath("build/release/bin/sfx")).canonicalFilePath(),
                                    Qt::CaseInsensitive) == 0 &&
                   !original.isEmpty() && original == read(project.filePath("sfx/power-on.wav")) &&
                   alternative.size() > 44 && alternative.size() != original.size(),
               "only touch the stock test copy in the existing build directory");
        const auto replace = [&](const QByteArray &bytes) {
            QSaveFile out(path);
            return out.open(QIODevice::WriteOnly) && out.write(bytes) == bytes.size() && out.commit();
        };
        expect(replace(alternative), "same-name test replacement");
        UI::playRackSound(UI::RackSound::powerOn);
        settle(340);
        const auto replaced = takeLog();
        const bool invalid = replace("RIFF1234WAVE");
        UI::playRackSound(UI::RackSound::powerOn);
        settle(150);
        const auto malformed = takeLog();
        expect(replace(original) && read(path) == original, "test audio restored byte for byte");
        expect(replaced.size() == 1 && replaced.front().contains(QString::number(alternative.size() - 44)),
               "next operation played the replaced WAV");
        expect(invalid && malformed.size() == 1 && malformed.front().contains("unsupported") &&
                   session->connection(from),
               "malformed file does not alter a connection");
        settings.setRackSoundDevice("absent-test-endpoint");
        UI::playRackSound(UI::RackSound::connectCable);
        settle(380);
        const auto absent = takeLog();
        qInstallMessageHandler(old);
        expect(absent.size() == 1 && absent.front().contains("unavailable"),
               "no rerouting when a selected endpoint is unavailable");
        report(QString("SFX hardware meter combined=%1 fixed=%2").arg(peak).arg(fixedPeak));
        if (peak <= 0 && fixedPeak <= 0)
            report("MANUAL/PENDING no per-process meter value on the selected endpoint");
    }
