// SPDX-License-Identifier: AGPL-3.0-only
    void stereoLab()
    {
        root = addCabinet(main, QStringLiteral("Stereo Lab"));
        const auto context = root->sceneContext().id;
        const auto client = insert(root, "mod_stereo_lab");
        auto *node = host.loadedModuleNodes_.back().get();
        for (int channel = 0; channel < 2; ++channel)
        {
            wire(root, boundary(root, "audio_in", channel), port(root, client, false, channel));
            wire(root, port(root, client, true, channel), boundary(root, "audio_out", channel));
        }
        const auto process = [&](float left, float right) {
            auto &dsp = graph();
            constexpr uint32_t frames = 256;
            expect(dsp.begin(frames), "stereo block accepted");
            std::fill_n(dsp.audio(dsp.slot(boundary(root, "audio_in", 0))), frames, 0.25f);
            std::fill_n(dsp.audio(dsp.slot(boundary(root, "audio_in", 1))), frames, 0.5f);
            dsp.process(frames, position);
            position += frames;
            const auto *l = dsp.audio(dsp.slot(boundary(root, "audio_out", 0)));
            const auto *r = dsp.audio(dsp.slot(boundary(root, "audio_out", 1)));
            expect(l && r && nearValue(l[frames - 1], left) && nearValue(r[frames - 1], right),
                   "real virtual graph has expected stereo outputs");
        };
        root->selectNode(client);
        settle();
        auto *sidebar = window->findChild<QWidget *>("stereoLab.sidebar");
        expect(sidebar && sidebar->isVisible(), "actual graph inspector hosts the demo settings");
        auto *sidebarGain = sidebar->findChild<QSlider *>("gain");
        auto *sidebarBypass = sidebar->findChild<QCheckBox *>("bypass");
        expect(sidebarGain && sidebarBypass && sidebarGain->value() == 120 && !sidebarBypass->isChecked(),
               "gain and bypass defaults in sidebar");
        window->move(window->screen()->availableGeometry().topLeft() + QPoint(12, 8));
        capture(window, "stereo-lab-sidebar");
        showRack(context, 1420, 720);
        const auto original = session->wires();
        auto model = parameterModel(root, client);
        expect(model.panel && model.panel->columns == 5 && model.panel->rows == 2 &&
                   model.panel->items.size() == 7 && model.mappings.size() == 5 && model.total == 8 &&
                   model.name.contains(QStringLiteral("立体声实验室")),
               "real demo negotiates a localized grid across two pages");
        const auto control = [&](const QString &id) { return rackControl(client, "rack.parameter", id); };
        auto *gain = qobject_cast<QSlider *>(control("gain"));
        auto *mix = qobject_cast<QSlider *>(control("mix"));
        auto *mode = qobject_cast<QComboBox *>(control("mode"));
        auto *invert = qobject_cast<QToolButton *>(control("invert"));
        auto *width = dial(client, "width");
        auto *input = qobject_cast<QLabel *>(control("inputPeak"));
        auto *output = qobject_cast<QProgressBar *>(control("outputPeak"));
        expect(gain && mix && mode && invert && input && output && gain->orientation() == Qt::Vertical &&
                   mix->orientation() == Qt::Horizontal && gain->height() > width->height() * 2 &&
                   mix->width() > width->width() * 2 && mode->count() == 3,
               "typed controls and both span directions materialized");
        const std::array<QWidget *, 7> widgets{gain, mix, mode, invert, width, input, output};
        for (auto *a : widgets)
        {
            expect(a->mask().isEmpty() && !a->accessibleName().isEmpty(), "full-size controls fit");
            for (auto *b : widgets)
                if (a != b)
                    expect(!a->geometry().intersects(b->geometry()), "grid controls do not overlap");
        }
        process(0.25f, 0.5f);
        settle(120);
        expect(input->text().contains("-6.0") && output->value() == 5000, "peak value and normalized meter");
        capture(rack, "stereo-lab-rack");

        const auto savedDefault = node->settingsJson();
        const auto rejected = [&](QJsonObject request) {
            expect(!node->rackRequest(request).value("ok").toBool() && node->settingsJson() == savedDefault,
                   "rejected request does not change state");
        };
        rejected({{"op", "set"}, {"id", "gain"}, {"value", 1}, {"generation", "stale"}});
        rejected({{"op", "set"}, {"id", "outputPeak"}, {"value", 1}, {"generation", model.generation}});
        rejected({{"op", "set"}, {"id", "gain"}, {"value", 1.1}, {"generation", model.generation}});
        rejected({{"op", "set"}, {"id", "unknown"}, {"value", 0}, {"generation", model.generation}});
        rejected({{"op", "panel.layout"}, {"version", 2}, {"generation", model.generation}});
        expect(!node->restoreSettingsJson(R"({"version":1,"gain":30,"width":500})") &&
                   node->settingsJson() == savedDefault,
               "invalid restore is atomic");

        QTest::mouseClick(rackControl(client, "rack.editor"), Qt::LeftButton);
        settle();
        QWidget *editor{};
        for (auto *candidate : QApplication::topLevelWidgets())
            if (candidate->objectName() == "stereoLab.editor")
                editor = candidate;
        expect(editor && editor->isWindow() && QTest::qWaitForWindowExposed(editor),
               "rack opens the standalone editor");
        auto *editorGain = dynamic_cast<Knob *>(editor->findChild<QWidget *>("gain"));
        auto *editorWidth = dynamic_cast<Knob *>(editor->findChild<QWidget *>("width"));
        auto *editorMix = dynamic_cast<Knob *>(editor->findChild<QWidget *>("mix"));
        auto *editorMode = editor->findChild<QComboBox *>("mode");
        auto *editorBypass = editor->findChild<QCheckBox *>("bypass");
        auto *editorInvert = editor->findChild<QCheckBox *>("invert");
        auto *reset = editor->findChild<QPushButton *>("reset");
        expect(editorGain && editorWidth && editorMix && editorMode && editorBypass && editorInvert && reset,
               "complete independent editor");
        QTest::keyClick(gain, Qt::Key_Up);
        expect(sidebarGain->value() == 121 && nearValue(editorGain->value(), 0.1),
               "rack gain updates inspector and editor");
        QTest::keyClick(sidebarGain, Qt::Key_Down);
        settle();
        expect(gain->value() == 120 && nearValue(editorGain->value(), 0),
               "inspector gain reaches both views");
        QTest::keyClick(editorWidth, Qt::Key_Up);
        settle();
        expect(nearValue(width->value(), 0.505), "editor width feeds normalized rack knob");
        QTest::keyClick(width, Qt::Key_Down);
        QTest::keyClick(mode, Qt::Key_End);
        QTest::mouseClick(invert, Qt::LeftButton);
        expect(nearValue(editorWidth->value(), 100) && editorMode->currentIndex() == 2 &&
                   editorInvert->isChecked(),
               "knob, enum and switch commit to the editor");
        process(0.5f, -0.25f);
        QTest::keyClick(mix, Qt::Key_Home);
        expect(nearValue(editorMix->value(), 0), "rack mix reaches editor");
        process(0.25f, 0.5f);
        QTest::keyClick(mix, Qt::Key_End);
        QTest::keyClick(sidebarBypass, Qt::Key_Space);
        settle();
        auto *power = qobject_cast<QToolButton *>(rackControl(client, "rack.effectPower"));
        expect(power && !power->isChecked() && editorBypass->isChecked(), "inverse power and bypass state");
        process(0.25f, 0.5f);
        QTest::mouseClick(power, Qt::LeftButton);
        expect(!sidebarBypass->isChecked() && !editorBypass->isChecked(), "power restores processing");
        process(0.5f, -0.25f);
        editor->raise();
        capture(editor, "stereo-lab-editor");

        QTemporaryDir project;
        const auto file = project.filePath("stereo-lab.wjnproj");
        const auto saved = node->settingsJson();
        PatchbayProjectModule record{node->modulePath(), node->index(), client, saved, context};
        Patchbay::Core::Snapshot snapshot;
        node->appendVirtualSnapshot(snapshot);
        record.ports = std::move(snapshot.ports);
        expect(project.isValid() &&
                   main->saveProject(
                       file, {record},
                       {{root->sceneContext(), {}, root->interfaceNodes(), root->savedLogicalConnections()}}),
               "save real project");
        const auto modules = QJsonDocument::fromJson(readFile(file)).object().value("modules").toArray();
        QJsonObject restored;
        expect(modules.size() == 1 &&
                   Patchbay::ProjectStateCodec::restoreModuleSettings(modules.first().toObject(), restored) &&
                   !restored.contains("generation") && !restored.contains("inputPeak"),
               "project excludes transient state");
        QTest::mouseClick(reset, Qt::LeftButton);
        settle();
        expect(node->settingsJson() == savedDefault && mode->currentIndex() == 0 && !invert->isChecked(),
               "reset synchronizes views");
        expect(node->restoreSettingsJson(QJsonDocument(restored).toJson().toStdString()) &&
                   node->settingsJson() == saved,
               "project settings round-trip");
        process(0.5f, -0.25f);

        rack->raise();
        rack->activateWindow();
        const auto toggleLayout = [&](const QString &caption) {
            const auto point = rackControl(client, "rack.editor")->geometry().center() - QPoint(74, 0);
            QTimer::singleShot(150, rack, [&] {
                auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
                expect(menu && menu->isVisible(), "device menu visible");
                for (auto *action : menu->actions())
                    if (action->text() == caption)
                    {
                        QTest::mouseClick(menu, Qt::LeftButton, {}, menu->actionGeometry(action).center());
                        return;
                    }
                expect(false, "localized panel action");
            });
            QContextMenuEvent event(QContextMenuEvent::Mouse, point, rack->mapToGlobal(point));
            QApplication::sendEvent(rack, &event);
            settle(130);
        };
        toggleLayout(QStringLiteral("使用手动映射"));
        const auto manual = session->device(context, client)->layout;
        expect(manual.custom && manual.knobs.size() == 5 && dial(client, "gain"),
               "switch to manual pins without meter and bypass");
        toggleLayout(QStringLiteral("使用节点布局"));
        const auto layout = session->device(context, client)->layout;
        expect(!layout.custom && layout.knobs == manual.knobs && qobject_cast<QSlider *>(control("gain")),
               "node layout restored without losing saved pins");
        rack->resize(530, 620);
        settle();
        auto *horizontal = rack->findChild<QScrollBar *>("rack.horizontal");
        expect(horizontal && horizontal->maximum() > 0, "narrow rack scrolls between columns");
        horizontal->setValue(horizontal->maximum());
        settle();
        QScrollBar *local{};
        for (auto *scroll : rack->findChildren<QScrollBar *>("rack.ports"))
            if (scroll->isVisible() && scroll->maximum() > 0)
                local = scroll;
        expect(local, "wide grid has a separate horizontal scrollbar");
        local->setValue(local->maximum());
        settle();
        expect(control("outputPeak")->mask().isEmpty() && node->settingsJson() == saved &&
                   session->wires() == original,
               "last column reachable with graph and parameters intact");
        capture(rack, "stereo-lab-narrow");
        report(
            "PASS Stereo Lab / real DLL / grid / editor / sidebar / DSP / saved project / mappings / scroll");
    }
