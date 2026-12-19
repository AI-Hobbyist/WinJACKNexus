// SPDX-License-Identifier: AGPL-3.0-only
    Id fixture(PatchbayCanvas *owner, int format, int bits, bool instrument)
    {
        showGraph(owner);
        const auto runtime = QCoreApplication::applicationDirPath();
        const auto plugin = runtime + QString("/tests/vst-s5/Vst%1BlockFixture%2.%3")
                                          .arg(format)
                                          .arg(bits)
                                          .arg(format == 2 ? "dll" : "vst3");
        const auto module = runtime + "/nodes/vst/mod_vst_host.dll";
        expect(QFileInfo::exists(plugin) && QFileInfo::exists(module), "real VST module and test plug-in");
        const auto name = QString("VST%1%2  /  %3-bit").arg(format).arg(instrument ? "i" : "").arg(bits);
        const auto json =
            QJsonDocument(
                QJsonObject{{"path", plugin}, {"clientName", name}, {"bits", QString::number(bits)}})
                .toJson(QJsonDocument::Compact);
        QTreeWidgetItem descriptor;
        descriptor.setData(0, Qt::UserRole, module);
        descriptor.setData(0, Qt::UserRole + 4, QString::fromUtf8(json));
        const auto old = host.loadedModuleNodes_.size();
        if (instrument)
            qputenv("WJN_RACK_FIXTURE_INSTRUMENT", "1");
        tree->itemDoubleClicked(&descriptor, 0);
        qunsetenv("WJN_RACK_FIXTURE_INSTRUMENT");
        settle(70);
        expect(host.loadedModuleNodes_.size() == old + 1 && host.loadedModuleNodes_.back()->isVirtual(),
               "VST fixture running in its virtual worker");
        const auto id = host.loadedModuleNodes_.back()->clientId();
        session->refresh();
        const auto *device = session->device(owner->sceneContext().id, id);
        expect(device && device->name == name && device->sockets.size() == 5,
               "instance name, stereo input and output, and MIDI are independent of the front meter count");
        return id;
    }

    static std::set<DWORD> fixtureWorkers()
    {
        std::set<DWORD> workers;
        const auto processes = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        PROCESSENTRY32W entry{};
        entry.dwSize = sizeof(entry);
        for (BOOL ok = Process32FirstW(processes, &entry); ok; ok = Process32NextW(processes, &entry))
            if (entry.th32ParentProcessID == GetCurrentProcessId() &&
                (!_wcsicmp(entry.szExeFile, L"VSTProcess32.exe") ||
                 !_wcsicmp(entry.szExeFile, L"VSTProcess64.exe")))
                workers.insert(entry.th32ProcessID);
        CloseHandle(processes);
        return workers;
    }

    HWND checkFixtureEditor(const Id &client, const QString &parameter, std::set<DWORD> &eligible,
                            const QString &image)
    {
        QTest::mouseClick(rackControl(client, "rack.editor"), Qt::LeftButton);
        HWND editor{}, button{};
        DWORD pid{};
        expect(QTest::qWaitFor(
                   [&] {
                       HWND handle{};
                       while ((handle = FindWindowExW(nullptr, handle, L"WinJACKNexusVstEditor", nullptr)))
                       {
                           GetWindowThreadProcessId(handle, &pid);
                           if (!eligible.contains(pid) || !IsWindowVisible(handle))
                               continue;
                           button = FindWindowExW(handle, nullptr, L"BUTTON", L"Set gain to 75%");
                           if (button && IsWindowVisible(button))
                           {
                               editor = handle;
                               return true;
                           }
                       }
                       return false;
                   },
                   3000),
               "fixture editor belongs to this test's VSTProcess child");
        eligible.erase(pid);
        settle(70);
        auto shot = rack->screen()->grabWindow(reinterpret_cast<WId>(editor));
        expect(!shot.isNull() && shot.save(images.filePath(image + ".png")), "visible native plug-in editor");
        DWORD_PTR response{};
        expect(SendMessageTimeoutW(button, BM_CLICK, 0, 0, SMTO_ABORTIFHUNG, 1000, &response) != 0,
               "editor gain gesture");
        expect(QTest::qWaitFor([&] { return nearValue(dial(client, parameter)->value(), 0.75); }, 2000),
               "external editor gesture reached the existing rack control");
        return editor;
    }

    void rackRecovery()
    {
        root = addCabinet(main, QStringLiteral("Studio"));
        const auto context = root->sceneContext().id;
        const auto vst2 = fixture(root, 2, 32, false);
        const auto vst3 = fixture(root, 3, 64, false);
        wire(root, boundary(root, "audio_in", 0), port(root, vst2, false, 0));
        wire(root, boundary(root, "audio_in", 1), port(root, vst3, false, 0));
        wire(root, port(root, vst2, true, 0), boundary(root, "audio_out", 0));
        wire(root, port(root, vst3, true, 0), boundary(root, "audio_out", 1));
        auto &dsp = graph();
        QObject::connect(&sampleClock, &QTimer::timeout, &sampleClock, [&] {
            constexpr uint32_t frames = 128;
            if (!dsp.begin(frames))
                expect(false, "real VST audio block");
            for (int i = 0; i < 2; ++i)
                std::fill_n(dsp.audio(dsp.slot(boundary(root, "audio_in", i))), frames, 0.5f);
            dsp.process(frames, position);
            position += frames;
        });
        UI::bindRefreshTimer(sampleClock, &sampleClock);
        sampleClock.start();
        showRack(context, 1408, 740);
        const auto original = session->wires();
        const auto workers = fixtureWorkers();
        auto eligible = workers;
        const auto closeEditor = [&](const Id &id, const QString &param, const QString &shot) {
            const auto editor = checkFixtureEditor(id, param, eligible, shot);
            expect(PostMessageW(editor, WM_CLOSE, 0, 0) &&
                       QTest::qWaitFor([&] { return !IsWindow(editor); }, 2000),
                   "only the visible plug-in editor closed");
            settle(400);
            expect(nearValue(dial(id, param)->value(), 0.75), "editor close keeps mapped level");
        };
        closeEditor(vst2, "0", "editor-vst2");
        closeEditor(vst3, "100", "editor-vst3");
        // Drop control replies only. The worker, DSP, editor and widgets are real.
        auto request = session->request;
        int dropped = 0;
        bool interrupt = true;
        session->request = [&](const Id &graphId, const Id &id, const QJsonObject &data) {
            auto reply = request(graphId, id, data);
            if (id == vst3 && interrupt && data.value("op") == "read")
            {
                ++dropped;
                return QJsonObject{};
            }
            return reply;
        };
        QPointer<Knob> knob = dial(vst3, "100");
        const bool interrupted = QTest::qWaitFor([&] { return dropped > 0; }, 500);
        interrupt = false;
        settle(450);
        expect(interrupted && knob && knob == dial(vst3, "100") && nearValue(knob->value(), 0.75),
               "one lost read preserves the widget and last gain");
        interrupt = true;
        expect(QTest::qWaitFor([&] { return knob && !knob->isEnabled(); }, 2500),
               "sustained read failure disables the stale mapping");
        interrupt = false;
        expect(QTest::qWaitFor([&] {
                   for (auto *widget : rack->findChildren<QWidget *>("rack.parameter"))
                       if (widget->isVisible() && widget->isEnabled() &&
                           widget->property("rack.client").toString().toStdString() == vst3 &&
                           widget->property("rack.parameter").toString() == "100")
                           return true;
                   return false;
               }, 3000), "readback resumes without reopening the rack");
        session->request = request;
        auto model = parameterModel(root, vst3);
        expect(model.change("100", 0.625), "write after recovery");
        settle(250);
        expect(nearValue(dial(vst3, "100")->value(), 0.625) && workers == fixtureWorkers() &&
                   original == session->wires(), "same workers and routing, restored parameter feedback");
        for (int ch = 0; ch < 2; ++ch)
            expect(dsp.audio(dsp.slot(boundary(root, "audio_out", ch)))[0] > 0, "continuous DSP output");
        capture(rack, "rack-recovered");
        const auto tooltip = [&](QPoint at, const QString &name) {
            QHelpEvent tip(QEvent::ToolTip, at, rack->mapToGlobal(at));
            QApplication::sendEvent(rack, &tip);
            const auto text = QToolTip::text();
            report(text);
            expect(text == name, "only the rack I/O port name");
            QToolTip::hideText();
            settle(320);
        };
        tooltip({129, 154}, "Sub Graph Audio In 1");
        tooltip({129, 190}, "Sub Graph Audio In 1");
        tooltip({237, 195}, "Sub Graph MIDI In 1");
        tooltip({477, 234}, "Sub Graph Audio Out 1");
        sampleClock.stop();

        UI::TrayController tray;
        tray.initializeFallback();
        auto *settings = tray.addMenuAction(QStringLiteral("Settings"));
        tray.setQuickAccessSettingsAction(settings);
        settle();
        auto *bar = quickBar();
        auto *entry = bar->findChild<QToolButton *>("quickAccessSettingsButton");
        expect(entry && entry->isVisible() && entry->isEnabled() && entry->defaultAction() == settings,
               "fallback bar retains settings");
        expect(!vstVisible(bar), "subgraph VST2 and VST3 do not create an empty category");
        captureQuickBar(bar, "quick-fallback");
    }

    void captureQuickBar(QWidget *bar, const QString &name)
    {
        const auto previous = QCursor::pos();
        const auto screen = bar->screen()->geometry();
        QCursor::setPos(screen.left() + 30, screen.top());
        const bool expanded = QTest::qWaitFor([&] { return bar->geometry().top() == screen.top(); }, 1500);
        if (expanded)
            capture(bar, name);
        QCursor::setPos(previous);
        expect(expanded, "quick bar expanded at the top of the screen");
    }

    QWidget *quickBar()
    {
        for (auto *widget : QApplication::topLevelWidgets())
            if (widget->objectName() == "quickAccessBar" && widget->isVisible())
                return widget;
        expect(false, "visible quick bar");
        return nullptr;
    }

    bool vstVisible(QWidget *bar)
    {
        for (auto *tool : bar->findChildren<QToolButton *>())
            if (tool->text() == "VST" && tool->isVisible())
                return true;
        return false;
    }

    void quickVisibility()
    {
        UI::TrayController tray;
        expect(tray.initialize(), "Windows tray available");
        auto *settings = tray.addMenuAction(QStringLiteral("Settings"));
        tray.setQuickAccessSettingsAction(settings);
        settle();
        auto *bar = quickBar();
        auto *entry = bar->findChild<QToolButton *>("quickAccessSettingsButton");
        auto *picker = bar->findChild<QToolButton *>("quickAccessRackButton");
        auto *devices = bar->findChild<QToolButton *>("quickAccessDevicesButton");
        expect(entry && !entry->isVisible() && tray.contextMenu()->actions().contains(settings),
               "normal mode keeps settings in tray only");
        expect(picker && devices && !picker->isVisible() && !devices->isVisible() && !vstVisible(bar),
               "empty categories hidden");
        captureQuickBar(bar, "quick-empty");
        root = addCabinet(main, QStringLiteral("Studio"));
        const auto id = main->subGraphNodes().front().id;
        UI::TrayController::setNodeGuiEntries({
            {"test-vst", "VST3", "Studio FX", "Test FX", [] { return true; }},
            {"test-audio", "Windows Native Driver", "Studio In", "WASAPI In", [] { return true; }}});
        settle();
        expect(picker->isVisible() && devices->isVisible() && vstVisible(bar),
               "first entries show all categories");
        const auto protocols = devices->menu()->actions();
        expect(protocols.size() == 1 && protocols.first()->text() == "WASAPI" &&
                   protocols.first()->menu()->actions().size() == 1,
               "empty protocols and directions hidden");
        captureQuickBar(bar, "quick-populated");
        UI::TrayController::clearNodeGuiEntries();
        showGraph(main);
        main->selectNode(id);
        expect(main->removeSelectedNodes(), "remove last rack");
        settle();
        expect(!picker->isVisible() && !devices->isVisible() && !vstVisible(bar),
               "last entries removed hide categories");
    }

    void vst()
    {
        root = addCabinet(main, QStringLiteral("插件效果"));
        const auto context = root->sceneContext().id;
        const auto vst2 = fixture(root, 2, 32, false);
        const auto vst3 = fixture(root, 3, 64, false);
        voice = addCabinet(root, QStringLiteral("乐器"));
        const auto synth2 = fixture(voice, 2, 64, true);
        const auto synth3 = fixture(voice, 3, 32, true);
        wire(root, boundary(root, "audio_in", 0), port(root, vst2, false, 0));
        wire(root, boundary(root, "audio_in", 1), port(root, vst3, false, 0));
        wire(root, port(root, vst2, true, 0), boundary(root, "audio_out", 0));
        wire(root, port(root, vst3, true, 0), boundary(root, "audio_out", 1));
        showRack(context, 1420, 800);
        const auto original = session->wires();
        auto vst2Model = parameterModel(root, vst2);
        auto vst3Model = parameterModel(root, vst3);
        auto synth2Model = parameterModel(voice, synth2);
        auto synth3Model = parameterModel(voice, synth3);
        expect(vst2Model.total == 1 && vst3Model.total == 6 && !vst2Model.instrument &&
                   !vst3Model.instrument && vst2Model.editor && vst3Model.editor,
               "two effect types with editors");
        expect(synth2Model.instrument && synth3Model.instrument && !synth2Model.editor &&
                   synth2Model.total == 0 && !rackControl(synth2, "rack.editor")->isEnabled(),
               "VSTi flags, no-parameter and no-editor states");
        expect(!vst3Model.find("104")->writable && !vst3Model.change("104", 0.5) &&
                   vst3Model.find("103")->steps == 4 &&
                   vst3Model.find("102")->choices == QStringList{"A", "B", "C"} &&
                   vst3Model.find("101")->steps == 1 && vst3Model.find("105")->bypass,
               "VST3 metadata and write protection");
        expect(vst3Model.masterBypass && vst3Model.masterBypass->id == "105" && !vst2Model.powerParameter(),
               "controller advertises its writable bypass independently of the current page");
        for (auto *model : {&vst2Model, &vst3Model, &synth2Model, &synth3Model})
        {
            const auto resources = model->call({{"op", "resources"}});
            expect(resources.value("ok").toBool() && resources.value("workingSetMiB").toDouble() > 0 &&
                       resources.value("cpuMs").toDouble(-1) >= 0 &&
                       resources.value("elapsedMs").toDouble() > 0 &&
                       resources.value("generation").toString() == model->generation,
                   "current worker CPU time and working set from its own process");
        }
        const auto workers = fixtureWorkers();
        expect(workers.size() == 4, "one worker per plug-in");
        auto eligible = workers;
        auto &dsp = graph();
        const auto block = [&] {
            constexpr uint32_t frames = 128;
            if (!dsp.begin(frames))
                expect(false, "VST graph block");
            for (int i = 0; i < 2; ++i)
                std::fill_n(dsp.audio(dsp.slot(boundary(root, "audio_in", i))), frames, 2.0f);
            dsp.process(frames, position);
            position += frames;
        };
        const auto samples = [&](float left, float right) {
            const auto output = [&](int ch) {
                return dsp.audio(dsp.slot(boundary(root, "audio_out", ch)))[0];
            };
            const bool ok = QTest::qWaitFor(
                [&] {
                    block();
                    return nearValue(output(0), left) && nearValue(output(1), right);
                },
                2000);
            report(QString("DSP channels %1 / %2 expected %3 / %4")
                       .arg(output(0))
                       .arg(output(1))
                       .arg(left)
                       .arg(right));
            expect(ok, "audio round-trip through both external workers");
        };
        samples(1.048f, 1.048f);
        QObject::connect(&sampleClock, &QTimer::timeout, &sampleClock, block);
        sampleClock.start(1000 / UI::ApplicationSettings::instance().frameRate());
        const auto writes = [](const Rack::ParameterModel &model) {
            return model.call({{"op", "caps"}}).value("writes").toInt(-1);
        };
        expect(writes(vst2Model) == 0 && writes(vst3Model) == 0, "enumeration did not change state");
        mappingAction(vst3, "100", 1);
        QTimer::singleShot(270, rack,
                           [&] { chooseMapping("100", QStringLiteral("电平"), "38-vst-preview", "104"); });
        QTest::mouseClick(rackControl(vst3, "rack.addKnob"), Qt::LeftButton);
        settle(110);
        expect(writes(vst3Model) == 0 && nearValue(dial(vst3, "100")->value(), 0.5),
               "pinning uses the current value");
        QTest::keyClick(dial(vst2, "0"), Qt::Key_Up);
        QTest::keyClick(dial(vst3, "100"), Qt::Key_Up);
        samples(1.068f, 1.068f);
        settle(100);
        expect(writes(vst2Model) == 1 && writes(vst3Model) == 1 && vst3Model.refresh({"104"}) &&
                   nearValue(vst3Model.find("104")->value, 0.51),
               "one write per key press and processor output feeds read-only parameter");
        QTest::keyClick(dial(vst3, "103"), Qt::Key_Up);
        auto *choice = qobject_cast<QComboBox *>(rackControl(vst3, "rack.parameter", "102"));
        expect(choice && choice->count() == 3, "host list appears as a selection");
        QTest::keyClick(choice, Qt::Key_Down);
        settle(70);
        expect(vst3Model.refresh({"102", "103"}) && nearValue(vst3Model.find("103")->value, 0.25) &&
                   nearValue(vst3Model.find("102")->value, 0.5),
               "stepped and enumerated controls use declared intervals");
        QTest::mouseClick(rackControl(vst3, "rack.parameter", "101"), Qt::LeftButton);
        samples(1.068f, 0);
        QTest::mouseClick(rackControl(vst3, "rack.effectPower"), Qt::LeftButton);
        samples(1.068f, 2);
        QTest::mouseClick(rackControl(vst3, "rack.parameter", "101"), Qt::LeftButton);
        QTest::mouseClick(rackControl(vst3, "rack.effectPower"), Qt::LeftButton);
        samples(1.068f, 1.068f);
        const int count = writes(vst3Model);
        const auto front = capture(rack, "39-vst-effects-instruments");
        // Both devices are known stereo fixtures with a MIDI input. Only an
        // instrument's input bar is omitted. Compare the lit centers in the
        // upper and lower units without relying on a specific theme color.
        const auto hasBar = [&](int x, int top) {
            int distinct = 0;
            for (int y = top + 80; y < top + 164; ++y)
                if (front.pixelColor(x, y) != front.pixelColor(x - 12, y))
                    ++distinct;
            return distinct > 60;
        };
        for (int top : {256, 456})
            expect(hasBar(578, top) && hasBar(626, top) && !hasBar(1262, top) && hasBar(1310, top),
                   "two effect meters and a single instrument output at the right edge");
        checkFixtureEditor(vst2, "0", eligible, "40-vst2-editor");
        checkFixtureEditor(vst3, "100", eligible, "41-vst3-editor");
        samples(1.548f, 1.548f);
        settle(100);
        expect(vst2Model.refresh({"0"}) && vst3Model.refresh({"100", "104"}) &&
                   nearValue(vst2Model.find("0")->value, 0.75) &&
                   nearValue(vst3Model.find("100")->value, 0.75) &&
                   nearValue(vst3Model.find("104")->value, 0.75) && writes(vst2Model) == 1 &&
                   writes(vst3Model) == count,
               "VST2 automate and VST3 performEdit, DSP, editor, and rack agree without echo");
        rack->setRear(true);
        rack->raise();
        rack->activateWindow();
        settle(340);
        const auto rocker = [&](const Id &id) {
            return static_cast<QToolButton *>(rackControl(id, "rack.rocker"));
        };
        capture(rack, "82-vst-load");
        expect(rocker(vst2)->property("rack.milliamps").toInt() > 0 &&
                   rocker(vst3)->property("rack.milliamps").toInt() > 0,
               "estimated VST worker load");
        QTest::mouseClick(rocker(vst2), Qt::LeftButton);
        settle(100);
        samples(0, 1.548f);
        expect(writes(vst2Model) == 1 && main->rackLayout().muted(context, vst2),
               "VST2 mute does not change plug-in parameters");
        QTest::mouseClick(rocker(vst3), Qt::LeftButton);
        settle(100);
        samples(0, 2);
        expect(writes(vst3Model) == count + 1 && !main->rackLayout().muted(context, vst3),
               "VST3 rocker writes bypass once");
        rack->setRear(false);
        settle(120);
        for (const auto &id : {vst2, vst3})
            expect(!static_cast<QToolButton *>(rackControl(id, "rack.effectPower"))->isChecked(),
                   "effect state matches its rear rocker");
        expect(fixtureWorkers() == workers && session->wires() == original,
               "same workers and cables after edits");
        sampleClock.stop();
        QTemporaryDir files;
        const auto path = files.filePath("synth.wjnrack");
        const auto folder = voice->sceneContext().id;
        Rack::Archive source;
        source.graphs.push_back(
            {voice->sceneContext(), {}, voice->interfaceNodes(), voice->savedLogicalConnections()});
        std::set<QString> originalIds;
        for (const auto &node : host.loadedModuleNodes_)
        {
            if (node->contextId() != folder)
                continue;
            source.modules.push_back({node->modulePath(), node->index(), node->clientId(),
                                      node->settingsJson(), node->contextId()});
            auto &module = source.modules.back();
            WinJACKNexus::Patchbay::Core::Snapshot snapshot;
            node->appendVirtualSnapshot(snapshot);
            module.ports = std::move(snapshot.ports);
            originalIds.insert(QJsonDocument::fromJson(QByteArray::fromStdString(module.settingsJson))
                                   .object()
                                   .value("instanceId")
                                   .toString());
        }
        expect(files.isValid() && originalIds.size() == 2 && !originalIds.contains(QString{}) &&
                   Rack::saveArchive(path, folder, "VSTi", source),
               "export independent instrument identities");
        Rack::Archive restored;
        QString error;
        expect(Rack::readArchive(path, folder + "-copy", restored, error) && restored.modules.size() == 2,
               "decode the saved instrument rack");
        for (const auto &module : restored.modules)
        {
            const auto saved =
                QJsonDocument::fromJson(QByteArray::fromStdString(module.settingsJson)).object();
            expect(!saved.value("instanceId").toString().isEmpty() &&
                       originalIds.insert(saved.value("instanceId").toString()).second &&
                       !saved.value("presetData").toString().isEmpty(),
                   "fresh instance retains the plug-in preset");
        }
        expect(fixtureWorkers() == workers && session->wires() == original &&
                   host.loadedModuleNodes_.size() == 4,
               "editor and rack share the existing processor set and routing");
        report(
            "PASS VST2 and VST3 effects, instruments, editor feedback, processor feedback, no echo and archive IDs");
    }
