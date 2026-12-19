// SPDX-License-Identifier: AGPL-3.0-only
    void archiveMenu(PatchbayCanvas *owner, const Id &id, const QString &file, bool save, QPoint at = {})
    {
        showGraph(owner);
        if (!id.empty())
        {
            owner->selectNode(id);
            const auto selected = owner->scene()->selectedItems();
            expect(selected.size() == 1, "one subgraph selected for context menu");
            auto *item = selected.front();
            owner->centerOn(item);
            settle();
            at = owner->mapFromScene(item->sceneBoundingRect().center());
            expect(owner->itemAt(at) && owner->itemAt(at)->data(0).toString().toStdString() == id,
                   "pointer on existing subgraph");
        }
        bool invoked = false;
        QTimer::singleShot(250, owner, [&] {
            auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
            expect(menu && menu->isVisible(), "real graph context menu");
            QAction *saveAction{}, *importAction{};
            for (auto *action : menu->actions())
            {
                if (action->data() == "rack.archive.save")
                    saveAction = action;
                if (action->data() == "rack.archive.import")
                    importAction = action;
            }
            expect(importAction && importAction->text().contains(".wjnrack"), "import .wjnrack command");
            if (id.empty())
            {
                expect(!saveAction, "blank menu imports without a save target");
                capture(menu, owner == main ? "33-main-menu" : "34-child-menu");
            }
            else
                expect(saveAction && saveAction->text().contains(".wjnrack"), "save .wjnrack command");
            if (save)
                capture(menu, "31-rack-context");
            QTimer::singleShot(250, owner, [&] {
                auto *picker = qobject_cast<QFileDialog *>(QApplication::activeModalWidget());
                expect(picker && picker->isVisible() && picker->defaultSuffix() == "wjnrack" &&
                           picker->selectedNameFilter().contains("*.wjnrack"),
                       "rack-specific file dialog and suffix");
                auto *name = picker->findChild<QLineEdit *>("fileNameEdit");
                expect(name, "file name editor");
                name->setText(file);
                invoked = true;
                static_cast<QDialog *>(picker)->accept();
            });
            QTest::mouseClick(menu, Qt::LeftButton, {},
                              menu->actionGeometry(save ? saveAction : importAction).center());
        });
        QContextMenuEvent menu(QContextMenuEvent::Mouse, at, owner->viewport()->mapToGlobal(at));
        QApplication::sendEvent(owner->viewport(), &menu);
        settle();
        expect(invoked, "file action invoked in the current graph");
    }

    void blankArchive()
    {
        QTemporaryDir files;
        expect(files.isValid(), "temporary rack archive");
        root = addCabinet(main, QStringLiteral("现场"));
        const auto id = root->sceneContext().id;
        wire(root, boundary(root, "audio_in", 0), boundary(root, "audio_out", 0));
        const auto path = files.filePath(QStringLiteral("台口.wjnrack"));
        Rack::Archive source;
        source.graphs.push_back(
            {root->sceneContext(), {}, root->interfaceNodes(), root->savedLogicalConnections()});
        expect(Rack::saveArchive(path, id, QStringLiteral("台口"), source),
               "one valid rack with pass-through routing");

        const auto insertAt = [&](PatchbayCanvas *owner, QPoint pointer, const QString &image) {
            showGraph(owner);
            const auto expected = owner->mapToScene(pointer);
            const auto transform = owner->viewportTransform();
            const auto initial = owner->subGraphNodes().size();
            expect(!owner->itemAt(pointer), "right-click target is blank");
            archiveMenu(owner, {}, path, false, pointer);
            expect(tabs->currentWidget() == owner && owner->subGraphNodes().size() == initial + 1,
                   "import into the same graph level");
            const auto &added = owner->subGraphNodes().back();
            auto *child = canvas(owner->sceneContext().id + "/" + added.id);
            const auto selected = owner->scene()->selectedItems();
            expect(child && child->logicalConnections().size() == 1 && added.position == expected &&
                       selected.size() == 1 && selected.front()->pos() == expected &&
                       selected.front()->data(0).toString() == QString::fromStdString(added.id),
                   "selected root rack lies exactly at the original scene coordinate");
            expect(owner->viewportTransform() == transform && owner->mapFromScene(added.position) == pointer,
                   "dialog and insertion did not recenter or rescale the viewport");
            report(QString("PASS blank menu %1 pixel=(%2,%3) scene=(%4,%5) zoom=%6")
                       .arg(QString::fromStdString(owner->sceneContext().id))
                       .arg(pointer.x())
                       .arg(pointer.y())
                       .arg(expected.x())
                       .arg(expected.y())
                       .arg(transform.m11()));
            capture(window, image);
        };
        showGraph(main);
        main->scale(1.2, 1.2);
        main->centerOn(100, 0);
        main->scene()->clearSelection();
        insertAt(main, QPoint(116, 114), "33-main-at-pointer");
        showGraph(root);
        root->scale(0.75, 0.75);
        root->centerOn(-75, 60);
        root->selectNode(root->interfaceNodes().front().id);
        expect(!root->scene()->selectedItems().empty(), "selection on first audio input");
        insertAt(root, QPoint(418, 478), "34-child-at-pointer");
        expect(main->subGraphNodes().size() == 2 && root->logicalConnections().size() == 1,
               "both outer racks preserved and parent cable left alone");
    }

    void archive()
    {
        QTemporaryDir files;
        expect(files.isValid(), "temporary archive destination");
        root = addCabinet(main, QStringLiteral("演出"));
        voice = addCabinet(root, QStringLiteral("人声"));
        space = addCabinet(voice, QStringLiteral("空间"));
        expect(voice->addInterfaceNode("midi_out", {}), "outgoing MIDI boundary");
        split = insert(voice, "mod_signal_splitter");
        const auto midi = insert(voice, "mod_midi_splitter");
        eq = insert(space, "mod_parametric_eq");
        const auto original = voice->sceneContext().id;
        const auto child = space->sceneContext().id;
        const auto before = host.loadedModuleNodes_.front().get();
        auto state = session->request(original, split, {{"op", "state"}}).value("config").toObject();
        auto config = Common::readSplitterSettings(state).value();
        config.groups.back().enabled = false;
        expect(
            session->request(original, split, {{"op", "set"}, {"config", Common::splitterSettings(config)}})
                .value("ok")
                .toBool(),
            "change branch state");
        wire(root, boundary(root, "audio_in", 0), boundary(voice, "audio_in", 0));
        wire(root, boundary(voice, "audio_out", 0), boundary(root, "audio_out", 0));
        wire(voice, boundary(voice, "audio_in", 0), port(voice, split, false, 0));
        wire(voice, port(voice, split, true, 0), boundary(space, "audio_in", 0));
        wire(space, boundary(space, "audio_in", 0), port(space, eq, false, 0));
        wire(space, port(space, eq, true, 0), boundary(space, "audio_out", 0));
        wire(voice, boundary(space, "audio_out", 0), boundary(voice, "audio_out", 0));
        wire(voice, boundary(voice, "midi_in", 0), port(voice, midi, false, 0));
        wire(voice, port(voice, midi, true, 0), boundary(voice, "midi_out", 0));
        session->refresh();
        const auto caps = session->request(child, eq, {{"op", "caps"}});
        const auto parameter = QJsonObject{
            {"op", "set"}, {"id", "all/enabled"}, {"value", 1.}, {"generation", caps.value("generation")}};
        expect(session->request(child, eq, parameter).value("ok").toBool(), "save effect bypass state");
        Rack::DeviceLayout mapping;
        mapping.custom = true;
        mapping.knobs.push_back(
            {"source-knob", caps.value("plugin").toString(), "all/enabled", QStringLiteral("直通")});
        session->setLayout(child, eq, mapping);
        Rack::DeviceLayout cable;

        cable.plugAngles.emplace("local/" + QString::fromStdString(port(voice, split, true, 0)), 225);
        session->setLayout(original, split, cable);
        session->moveDevice(original, midi, 0);
        expect(session->setMuted(original, "@io", true), "save the cabinet I/O mute");
        const auto file = files.filePath(QStringLiteral("人声"));
        const auto path = file + ".wjnrack";
        const auto oldId = root->subGraphNodes().front().id;
        const auto oldRoutes = root->logicalConnections();
        archiveMenu(root, oldId, file, true);
        const auto bytes = readFile(path);
        const auto record = QJsonDocument::fromJson(bytes).object();
        expect(record.value("format") == "wjnrack" && record.value("version") == 1 &&
                   record.value("subgraphs").toArray().size() == 2 &&
                   record.value("modules").toArray().size() == 3 && !record.contains("connections") &&
                   !record.contains("signalSwitchStateBase64") && !record.contains("meters"),
               "subtree exported without outer wires or global settings");
        expect(!bytes.contains(QByteArray::fromStdString(boundary(root, "audio_in", 0))),
               "no references to the parent's input");
        auto broken = record;
        auto graphs = broken["subgraphs"].toArray();
        auto graph0 = graphs.at(0).toObject();
        auto edges = graph0["connections"].toArray();
        auto edge = edges.at(0).toObject();
        edge["destination"] = "main/foreign:port-1";
        edges[0] = edge;
        graph0["connections"] = edges;
        graphs[0] = graph0;
        broken["subgraphs"] = graphs;
        const auto invalid = files.filePath("broken.wjnrack");
        QFile bad(invalid);
        expect(bad.open(QIODevice::WriteOnly) && bad.write(QJsonDocument(broken).toJson()) > 0,
               "write invalid edge sample");
        bad.close();
        Rack::Archive rejected;
        QString error;
        expect(!Rack::readArchive(invalid, original + "-new", rejected, error) && rejected.graphs.empty(),
               "foreign endpoint rejected before insertion");
        Rack::Archive candidate;
        expect(Rack::readArchive(path, original + "-new", candidate, error), "pure .wjnrack decoder");
        candidate.modules.front().modulePath = files.filePath("not-a-library.dll");
        expect(!resolveRackModules(candidate, error) && !error.isEmpty(),
               "do not load DLLs selected by a file");
        archiveMenu(root, oldId, path, false);
        session->refresh();
        expect(root->subGraphNodes().size() == 2 && tabs->currentWidget() == root &&
                   root->subGraphNodes().front().id == oldId && host.loadedModuleNodes_.size() == 6 &&
                   host.loadedModuleNodes_.front().get() == before,
               "new sibling and independent instances");
        const auto &sibling = root->subGraphNodes().back();
        const auto copyId = root->sceneContext().id + "/" + sibling.id;
        auto *copy = canvas(copyId);
        expect(copy && copy->interfaceNodes().size() == voice->interfaceNodes().size() &&
                   copy->subGraphNodes().size() == 1 && sibling.id != oldId &&
                   sibling.name == voice->sceneContext().title,
               "preserve displayed name, nested rack and interfaces");
        const auto inner = copyId + "/" + copy->subGraphNodes().front().id;
        auto *nested = canvas(inner);
        expect(nested && copy->logicalConnections().size() == 5 && nested->logicalConnections().size() == 2 &&
                   session->wires().size() == 16,
               "audio, MIDI and nested connections restored");
        const auto &routes = root->logicalConnections();
        expect(routes.size() == 2 && routes[0].sourcePortId == oldRoutes[0].sourcePortId &&
                   routes[0].destinationPortId == oldRoutes[0].destinationPortId &&
                   routes[1].sourcePortId == oldRoutes[1].sourcePortId &&
                   routes[1].destinationPortId == oldRoutes[1].destinationPortId,
               "original external paths unchanged and new EXT left empty");
        const auto &layout = main->rackLayout().cabinets;
        expect(main->rackLayout().muted(copyId, "@io") &&
                   host.subGraphPorts_->at(copyId)->ioPower->muted.load() &&
                   !host.subGraphPorts_->at(inner)->ioPower->muted.load(),
               "imported cabinet restores only its own I/O mute");
        const auto &sequence = layout.at(copyId).order;
        expect(sequence.size() == 2 && sequence[0] != midi && sequence[1] != split &&
                   session->device(copyId, sequence[0]) &&
                   session->device(copyId, sequence[0])->plugin == "mod_midi_splitter",
               "copy keeps device order, fresh keys");
        const auto &angles = layout.at(copyId).devices.at(sequence[1]).plugAngles;
        expect(angles.at("local/" + QString::fromStdString(port(copy, sequence[1], true, 0))) == 225 &&
                   Common::readSplitterSettings(
                       session->request(copyId, sequence[1], {{"op", "state"}}).value("config").toObject())
                           .value() == config,
               "plug angles and disabled branch state follow new port identities");
        const auto &device = *layout.at(inner).devices.begin();
        const auto &knobs = device.second.knobs;
        const auto restoredCaps = session->request(inner, device.first, {{"op", "caps"}});
        const auto restored = session->request(inner, device.first,
                                               {{"op", "read"},
                                                {"ids", QJsonArray{"all/enabled"}},
                                                {"generation", restoredCaps.value("generation")}});
        expect(knobs.size() == 1 && knobs.front().id != "source-knob" &&
                   knobs.front().label == QStringLiteral("直通") &&
                   restored["items"].toArray().first().toObject()["value"].toDouble() == 1. &&
                   restoredCaps.value("generation") != caps.value("generation"),
               "effect state and independent mapping");
        expect(readFile(path) == bytes && main->isProjectDirty(), "import leaves source bytes unchanged");
        root->zoomFit();
        settle();
        capture(window, "32-imported-sibling");
        report(
            "PASS .wjnrack suffix, native menu, same-level insert, 2 cabinets, 3 devices, 7 internal wires, independent IDs and no external wiring");
    }
