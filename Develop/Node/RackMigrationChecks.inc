// SPDX-License-Identifier: AGPL-3.0-only
    static QJsonObject legacyFixture()
    {
        const QString outer = "main/subgraph-1", inner = outer + "/subgraph-1";
        auto port = [](const QString &context, const QString &type, int number) {
            return context + "/interface-" + type + "-" + QString::number(number);
        };
        auto interfaces = [&](const QString &context, int count) {
            QJsonArray result;
            for (const auto &kind : {QStringLiteral("audio"), QStringLiteral("midi")})
                for (bool input : {true, false})
                    for (int i = 1; i <= count; ++i)
                    {
                        const auto type = kind + (input ? "_in" : "_out");
                        const auto id = port(context, type, i);
                        result.append(QJsonObject{{"id", id},
                                                  {"name", type + " " + QString::number(i)},
                                                  {"port", id + ":old"},
                                                  {"externalPort", id + ":ext"},
                                                  {"type", type},
                                                  {"kind", kind},
                                                  {"direction", input ? "output" : "input"},
                                                  {"x", input ? 0 : 1120},
                                                  {"y", i * 92}});
                    }
            return result;
        };
        const auto large = interfaces(outer, 35), small = interfaces(inner, 2);
        const auto node = [](const QString &name, const QJsonArray &ports) {
            return QJsonObject{{"id", "subgraph-1"}, {"name", name}, {"interfaces", ports}};
        };
        QJsonArray top, child;
        auto route = [](QJsonArray &list, const QString &source, const QString &target, bool live = true) {
            list.append(QJsonObject{{"source", source}, {"destination", target}, {"alive", live}});
        };
        for (const auto &kind : {QStringLiteral("audio"), QStringLiteral("midi")})
        {
            auto from = [&](int n) {
                return port(outer, kind + "_in", n) + ":old";
            };
            auto to = [&](int n) {
                return port(outer, kind + "_out", n) + ":old";
            };
            auto nestedIn = [&](int n) {
                return port(inner, kind + "_in", n);
            };
            auto nestedOut = [&](int n) {
                return port(inner, kind + "_out", n);
            };
            // One edge conflicts at both ends. Reverse input order is intentional.
            for (int i = 1; i <= 33; ++i)
                route(top, from(1), to(i));
            for (int i = 33; i >= 2; --i)
                route(top, from(i), to(33));
            for (int i = 1; i <= 2; ++i)
            {
                route(top, from(i + 33), nestedIn(i) + ":ext");
                route(top, nestedOut(i) + ":ext", to(i + 33));
            }
            route(child, nestedIn(1) + ":old", nestedOut(1) + ":old");
            route(child, nestedIn(1) + ":port", nestedOut(1) + ":port");
            route(child, nestedIn(1) + ":old", nestedOut(2) + ":old");
            route(child, nestedIn(2) + ":old", nestedOut(2) + ":old");
            route(child, nestedIn(1) + ":old", "absent-" + kind + ":port-1", false);
        }
        return {{"version", 2},
                {"subgraphs",
                 QJsonArray{QJsonObject{{"context", "main"}, {"nodes", QJsonArray{node("Bus", large)}}},
                            QJsonObject{{"context", outer},
                                        {"title", "Bus"},
                                        {"interfaces", large},
                                        {"connections", top},
                                        {"nodes", QJsonArray{node("Nested", small)}}},
                            QJsonObject{{"context", inner},
                                        {"title", "Nested"},
                                        {"interfaces", small},
                                        {"connections", child}}}}};
    }

    void checkConvertedAudioAndMidi()
    {
        auto &dsp = graph();
        constexpr uint32_t frames = 64;
        expect(dsp.begin(frames), "converted project compiled");
        for (int i = 1; i <= 35; ++i)
        {
            auto *samples = dsp.audio(dsp.slot(boundary(root, "audio_in", i - 1)));
            expect(samples, "virtual input for migrated audio");
            samples[0] = float(i) / 1024;
            samples[i] = float(i) / 128;
            const uint8_t note[] = {0x90, uint8_t(i), 100};
            const uint8_t sysex[] = {0xf0, 0x7d, 0, uint8_t(i), 0xf7};
            const auto input = dsp.slot(boundary(root, "midi_in", i - 1));
            expect(dsp.appendMidi(input, {7, sizeof(note), note}, frames) &&
                       dsp.appendMidi(input, {7, sizeof(sysex), sysex}, frames),
                   "source MIDI and SysEx");
        }
        dsp.process(frames, 0);
        for (int n = 1; n <= 35; ++n)
        {
            std::vector<int> sources{n <= 33 ? 1 : 34};
            if (n == 33)
                for (int i = 33; i >= 2; --i)
                    sources.push_back(i);
            if (n == 35)
                sources.push_back(35);
            const auto *samples = dsp.audio(dsp.slot(boundary(root, "audio_out", n - 1)));
            const auto *messages = dsp.midi(dsp.slot(boundary(root, "midi_out", n - 1)));
            expect(samples && messages && !messages->dropped, "migrated destination is reachable");
            if (messages->eventCount != sources.size() * 2)
                report(QString("Output %1 has %2 events, expected %3")
                           .arg(n)
                           .arg(messages->eventCount)
                           .arg(sources.size() * 2));
            expect(messages->eventCount == sources.size() * 2, "no additional or missing MIDI events");
            std::array<float, frames> expected{};
            size_t cursor{};
            for (const int source : sources)
            {
                expected[0] += float(source) / 1024;
                expected[source] += float(source) / 128;
                const auto &a = messages->events[cursor++], &b = messages->events[cursor++];
                const uint8_t note[] = {0x90, uint8_t(source), 100};
                const uint8_t sysex[] = {0xf0, 0x7d, 0, uint8_t(source), 0xf7};
                expect(a.frame == 7 && b.frame == 7 && a.size == sizeof(note) && b.size == sizeof(sysex) &&
                           std::equal(std::begin(note), std::end(note), a.data) &&
                           std::equal(std::begin(sysex), std::end(sysex), b.data),
                       "exact MIDI times, stable tie order and bytes");
            }
            expect(std::equal(expected.begin(), expected.end(), samples),
                   "converted audio matches every frame");
        }
    }

    static QByteArray readFile(const QString &path)
    {
        QFile file(path);
        expect(file.open(QIODevice::ReadOnly), "read project");
        return file.readAll();
    }

    void openSaved(const QString &path)
    {
        auto *action = static_cast<QAction *>(nullptr);
        for (auto *item : window->findChildren<QAction *>())
            if (item->data().toString() == "action.openProject")
                action = item;
        expect(action, "real project open action");
        QTimer::singleShot(110, window, [path] {
            auto *picker = qobject_cast<QFileDialog *>(QApplication::activeModalWidget());
            expect(picker && picker->isVisible(), "visible project dialog");
            auto *name = picker->findChild<QLineEdit *>("fileNameEdit");
            expect(name, "project picker file name");
            name->setText(path);
            static_cast<QDialog *>(picker)->accept();
        });
        action->trigger();
    }

    void offlineDevice()
    {
        root = addCabinet(main, QStringLiteral("Studio"));
        const auto context = root->sceneContext().id;
        PatchbayProjectModule missing{"Unavailable.dll", 0, "Monitor FX", {}, context};
        auto &input = missing.ports.emplace_back();
        input.id = "Monitor FX:port-1";
        input.name = "In L";
        input.clientId = missing.clientId;
        input.kind = Patchbay::Core::PortKind::audio;
        input.direction = Patchbay::Core::Direction::input;
        host.unloadedModuleRecords_.push_back(missing);
        split = insert(root, "mod_signal_splitter");
        const auto output = port(root, split, true, 0);
        root->restoreLogicalConnections({{output, input.id}});
        settle();
        auto *node = static_cast<QGraphicsItem *>(nullptr);
        auto *line = static_cast<QGraphicsPathItem *>(nullptr);
        for (auto *item : root->scene()->items())
        {
            if (item->data(0).toString() == "Monitor FX")
                node = item;
            if (item->data(2).toString().toStdString() == input.id)
                line = dynamic_cast<QGraphicsPathItem *>(item);
        }
        expect(node && line && line->pen().style() == Qt::DashLine, "offline node and dashed route");
        auto positioned = root->snapshot();
        for (auto &client : positioned.clients)
            if (client.id == missing.clientId)
            {
                client.x = 440;
                client.y = 130;
            }
        root->setSnapshot(positioned);
        root->centerOn(320, 160);
        settle();
        capture(window, "offline-node");
        const auto menuAt = [&](QWidget *widget, QPoint at, int index, const QString &label) {
            QTimer::singleShot(130, widget, [=] {
                auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
                expect(menu && menu->actions().size() > index, "offline actions");
                auto *action = menu->actions().at(index);
                expect(menu->actions().first()->text() == QStringLiteral("重新检测"), "redetect action");
                report(action->text());
                expect(action->text() == label, "localized offline action");
                QTest::mouseClick(menu, Qt::LeftButton, {}, menu->actionGeometry(action).center());
            });
            QContextMenuEvent event(QContextMenuEvent::Mouse, at, widget->mapToGlobal(at));
            QApplication::sendEvent(widget, &event);
            settle();
        };
        menuAt(root->viewport(), root->mapFromScene(QPointF(530, 143)), 0, QStringLiteral("重新检测"));
        expect(host.unloadedModuleRecords_.size() == 1 && !root->projectConnections().empty(),
               "failed redetection preserves device and route");
        showRack(context, 740, 720);
        const auto target = endpoint(root, input.id);
        expect(session->connection(target) && !session->socket(target)->online, "offline saved rack socket");
        capture(rack, "offline-front");
        rack->setRear(true);
        settle();
        const auto point = center(target);
        capture(rack, "offline-rear");
        menuAt(rack, point + QPoint(232, -76), 1, QStringLiteral("删除设备"));
        session->refresh();
        expect(host.unloadedModuleRecords_.empty() && !session->device(context, missing.clientId) &&
                   root->projectConnections().empty(), "delete offline device and release saved lead");
        expect(!session->connection(endpoint(root, output)), "output is free again");
        rack->hide();
        showGraph(root);
        wire(root, boundary(root, "audio_in", 0), port(root, split, false, 0));
        root->selectNode(split);
        expect(root->removeSelectedNodes(), "delete connected module");
        session->refresh();
        expect(root->projectConnections().empty() && !session->device(context, split),
               "refresh cannot recreate explicitly deleted node or its cables");
    }

    // A supplied, cleaned legacy project is opened in an isolated offline
    // canvas. Exercise the real pin gestures without attaching a JACK client.
    void boundaryNames(const QString &path)
    {
        QTemporaryDir temp;
        const auto copy = temp.filePath("boundary.wjnproj");
        expect(temp.isValid() && QFile::copy(path, copy), "copy project for isolated loading");
        const auto bytes = readFile(copy);
        std::vector<PatchbayProjectModule> modules;
        std::vector<PatchbaySubGraphProject> graphs;
        expect(main->loadProject(copy, modules, graphs), "read project including migration checks");
        const auto parent = std::find_if(graphs.begin(), graphs.end(), [](const auto &graph) {
            return graph.context.id == "main";
        });
        expect(parent != graphs.end() && !parent->nodes.empty(), "saved root rack");
        auto saved = parent->nodes.front();
        const auto child = std::find_if(graphs.begin(), graphs.end(), [&](const auto &graph) {
            return graph.context.id == "main/" + saved.id;
        });
        expect(child != graphs.end(), "saved interface list");
        SubGraphPortSet boundary;
        std::unordered_set<std::string> names;
        int renamed = 0;
        for (const auto &info : child->interfaces)
        {
            const auto name = boundary.boundaryName(info.id, info.name, &saved);
            expect(names.insert(name).second, "unique JACK registration name");
            renamed += name != info.name.toStdString();
            auto &entry = boundary.interfaces.emplace_back();
            entry.info = info;
            entry.info.externalPortId = "rack:" + name;
            expect(boundary.boundaryName(info.id, info.name) == name, "rename excludes itself");
        }
        expect(renamed > 0, "fixture contains shared input and output labels");
        saved.interfaces = boundary.contextInterfaces(child->context.id);
        SubGraphPortSet restored;
        for (const auto &info : saved.interfaces)
            expect("rack:" + restored.boundaryName(info.id, info.name, &saved) == info.externalPortId,
                   "saved suffix follows its interface even if restored first");
        report(QString("BOUNDARY ports=%1 disambiguated=%2 routes=%3")
                   .arg(names.size()).arg(renamed).arg(child->connections.size()));
        main->restoreSubGraphNodes(parent->nodes);
        settle();
        capture(window, "boundary-project");
        expect(readFile(copy) == bytes, "source project unchanged");
    }

    void monitorReconnect(const QString &path, bool orphan = false)
    {
        QTemporaryDir temp;
        const auto copy = temp.filePath("monitor.wjnproj");
        expect(temp.isValid() && QFile::copy(path, copy), "copy monitor project");
        const auto bytes = readFile(copy);
        std::vector<PatchbayProjectModule> modules;
        std::vector<PatchbaySubGraphProject> graphs;
        expect(main->loadProject(copy, modules, graphs), "load monitor project");
        const Id mixer = "DigitalMixer";
        const Id monitor = QStringLiteral("监听").toStdString();
        if (orphan)
        {
            const auto saved = temp.filePath("cleaned.wjnproj");
            expect(main->isProjectDirty() && main->saveProject(saved, modules, graphs), "save cleaned copy");
            const auto clean = readFile(saved);
            const auto before = QJsonDocument::fromJson(bytes).object().value("connections").toArray();
            QJsonArray kept;
            for (const auto &value : before)
                if (!value.toObject().value("source").toString().startsWith("Signal_Splitter:") &&
                    !value.toObject().value("destination").toString().startsWith("Signal_Splitter:"))
                    kept.append(value);
            expect(before.size() == kept.size() + 16 && !clean.contains("Signal_Splitter") &&
                       clean.contains("Meter-7.1") &&
                       QJsonDocument::fromJson(clean).object().value("connections").toArray() == kept,
                   "only obsolete splitter and its sixteen connections removed, offline meter retained");
            // The supplied project has no monitor client. Publish only its eight test inputs.
            auto graph = main->snapshot();
            auto &listener = graph.clients.emplace_back();
            listener.id = listener.name = monitor;
            listener.x = -607;
            listener.y = -232;
            listener.alive = true;
            for (const auto *name : {"L", "R", "C", "LFE", "Ls", "Rs", "Lrb", "Rrb"})
            {
                auto &input = graph.ports.emplace_back();
                input.clientId = monitor;
                input.id = monitor + ":" + name;
                input.name = name;
                input.direction = Patchbay::Core::Direction::input;
                input.kind = Patchbay::Core::PortKind::audio;
                input.ordinal = std::uint32_t(graph.ports.size());
            }
            main->setSnapshot(graph);
        }
        const auto monitorPort = [](const Id &id) { return id.starts_with("DigitalMixer:MONITOR_"); };
        const auto edges = main->projectConnections();
        expect(std::none_of(edges.begin(), edges.end(),
                            [&](const auto &e) { return monitorPort(e.sourcePortId); }),
               "monitor outputs have no saved or pending cables");
        expect(main->migrationReport().value("nodes").toArray().isEmpty(),
               "cleaned monitoring routes require no automatic splitter");

        window->resize(
            QSize(1480, 840).boundedTo(window->screen()->availableGeometry().size() - QSize(80, 140)));
        window->move(window->screen()->availableGeometry().topLeft() + QPoint(20, 48));
        main->zoomReset();
        main->setConnectionConnectHandler({});
        main->setConnectionDisconnectHandler({});
        const auto pin = [&](const Id &client, const Id &id, bool output) {
            const auto &ports = main->snapshot().ports;
            const auto found =
                std::find_if(ports.begin(), ports.end(), [&](const auto &p) { return p.id == id; });
            expect(found != ports.end() && found->alive, "live monitor pin in project");
            const auto row = std::count_if(ports.begin(), ports.end(), [&](const auto &p) {
                return p.alive && p.clientId == client && p.direction == found->direction &&
                       p.ordinal < found->ordinal;
            });
            for (auto *item : main->scene()->items())
                if (item->data(0).toString().toStdString() == client)
                    return item->mapToScene(
                        QPointF(output ? item->boundingRect().width() - 4 : 4, 47 + 26 * row));
            expect(false, "monitor node visible");
            return QPointF{};
        };
        const auto drag = [&](const Id &suffix) {
            const auto out = "DigitalMixer:MONITOR_" + suffix;
            const auto in = monitor + ":" + suffix;
            expect(main->canConnectPorts(out, in), "free monitor pair");
            const auto a = pin(mixer, out, true), b = pin(monitor, in, false);
            main->centerOn((a + b) / 2);
            settle();
            const auto start = main->mapFromScene(a), end = main->mapFromScene(b);
            auto *view = main->viewport();
            expect(view->rect().contains(start) && view->rect().contains(end), "both pins in viewport");
            QTest::mousePress(view, Qt::LeftButton, {}, start);
            QTest::mouseMove(view, (start + end) / 2, 20);
            QTest::mouseMove(view, end, 20);
            QTest::mouseRelease(view, Qt::LeftButton, {}, end);
            settle();
            const auto &routes = main->snapshot().connections;
            expect(std::count_if(routes.begin(), routes.end(),
                                 [&](const auto &e) {
                                     return e.sourcePortId == out && e.destinationPortId == in;
                                 }) == 1 &&
                       !main->canConnectPorts(out, in),
                   "drag connected exactly once");
        };
        for (const auto *suffix : {"L", "R", "C", "LFE", "Ls", "Rs", "Lrb", "Rrb"})
            drag(suffix);
        const auto previous = main->snapshot();
        auto current = previous;
        std::erase_if(current.connections,
                      [](const auto &e) { return e.sourcePortId == "DigitalMixer:MONITOR_L"; });
        mergeReboundConnections(previous, current, {});
        expect(current.connections.size() + 1 == previous.connections.size(),
               "refresh must not restore a disconnected live cable");
        main->setSnapshot(current);
        settle();
        drag("L");
        expect(readFile(copy) == bytes, "no write to opened project");
        capture(window, "monitor-reconnected");
        report("PASS eight MONITOR drags, live disconnect snapshot, re-patch and occupied checks");
    }

    void migration()
    {
        QTemporaryDir area;
        expect(area.isValid(), "migration test directory");
        const auto localFile = [&](const QString &name, const QJsonObject &data) {
            const auto path = area.filePath(name + ".wjnproj");
            QFile file(path);
            const auto bytes = QJsonDocument(data).toJson();
            expect(file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size(),
                   "write offline fixture");
            return path;
        };
        auto fixture = legacyFixture();
        const bool partial = QCoreApplication::arguments().contains("--partial");
        if (partial)
        {
            const auto id = QStringLiteral("耳机");
            const QJsonObject module{{"client", id}, {"path", "a.dll"}};
            fixture.insert("modules", QJsonArray{module, module});
            fixture.insert("vsts", QJsonArray{QJsonObject{{"node", id}, {"modulePath", "b.dll"}}});
            fixture.insert("connections", QJsonArray{QJsonObject{{"source", id + ":out"},
                                                                 {"destination", "monitor:in"}}});
            auto pages = fixture.value("subgraphs").toArray();
            auto top = pages.first().toObject();
            auto cabinets = top.value("nodes").toArray();
            cabinets.append(cabinets.first().toObject());
            cabinets.append(QJsonObject{{"id", "dup"}, {"name", "A"}});
            cabinets.append(QJsonObject{{"id", "dup"}, {"name", "B"}});
            top.insert("nodes", cabinets);
            pages.replace(0, top);
            pages.append(QJsonObject{{"context", "main/dup"}});
            fixture.insert("subgraphs", pages);
        }
        const auto original = localFile("legacy", fixture);
        const auto saved = readFile(original);
        const auto generation = main->rackGeneration();
        bool found{};
        QTimer observer;
        QObject::connect(&observer, &QTimer::timeout, window, [&] {
            auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!dialog || dialog->objectName() != "patchbay.rackMigration")
                return;
            observer.stop();
            auto *details = dialog->findChild<QPushButton *>("rack.details");
            if (details)
            {
                QTest::mouseClick(details, Qt::LeftButton);
                found = true;
            }
            else
                report("Migration rejected: " + main->migrationError());
            if (partial)
                expect(dialog->windowTitle() == QStringLiteral("工程已部分恢复"), "partial recovery notice");
            capture(dialog, "31-conversion");
            dialog->reject();
        });
        observer.start(160);
        openSaved(original);
        settle(360);
        observer.stop();
        expect(found && main->rackGeneration() != generation && !main->migrationSource().isEmpty(),
               "converted project was published and flagged as a copy");
        root = canvas("main/subgraph-1");
        voice = canvas("main/subgraph-1/subgraph-1");
        expect(root && voice, "two restored cabinets");
        const auto audit = main->migrationReport();
        if (partial)
        {
            expect(audit.value("skipped").toArray().size() == 6 &&
                       main->subGraphNodes().size() == 1 && main->logicalConnections().empty(),
                   "duplicate clients and ambiguous subtree isolated without losing clean cabinet");
        }
        const auto nodes = audit.value("nodes").toArray();
        report(QString("MIGRATED generated=%1 loaded=%2 pending=%3 total rewrites=%4")
                   .arg(nodes.size())
                   .arg(host.loadedModuleNodes_.size())
                   .arg(host.unloadedModuleRecords_.size())
                   .arg(audit.value("routes").toArray().size()));
        expect(nodes.size() == 12 && host.loadedModuleNodes_.size() == 12 &&
                   host.unloadedModuleRecords_.empty(),
               "two-stage 33-way split and sum plus nested audio and MIDI splitters");
        expect(audit.value("routes").toArray().size() == 138, "one audit record per modified edge");
        std::vector<PatchbaySubGraphProject> graphs;
        for (auto *owner : {main, root, voice})
        {
            auto links = owner->savedLogicalConnections();
            std::set<Id> inputs, outputs;
            int offline{};
            for (const auto &edge : links)
            {
                expect(inputs.insert(edge.destinationPortId).second &&
                           outputs.insert(edge.sourcePortId).second,
                       "both ends have one cable");
                if (!edge.alive)
                    ++offline;
            }
            report(QString("GRAPH %1 edges=%2 live=%3 offline=%4")
                       .arg(QString::fromStdString(owner->sceneContext().id))
                       .arg(links.size())
                       .arg(owner->logicalConnections().size())
                       .arg(offline));
            expect(offline == (owner == voice ? 2 : 0) &&
                       owner->logicalConnections().size() + offline == links.size(),
                   "only the two offline destinations are pending");
            graphs.push_back({owner->sceneContext(), owner->subGraphNodes(), owner->interfaceNodes(), links});
        }
        checkConvertedAudioAndMidi();
        const auto copy = area.filePath("converted.wjnproj");
        expect(!main->saveProject(original, host.savedModuleRecords_, graphs) && readFile(original) == saved,
               "source remains byte-identical");
        expect(main->saveProject(copy, host.savedModuleRecords_, graphs), "save separate copy");
        const auto json = QJsonDocument::fromJson(readFile(copy)).object();
        expect(json.value("version").toInt() == 3 && json.value("rackMigration").toObject() == audit &&
                   json.value("modules").toArray().size() == nodes.size(),
               "copy records version, audit and every splitter");
        const auto bad = localFile(
            "unknown",
            {{"version", 2},
             {"connections", QJsonArray{QJsonObject{{"source", "missing:out"}, {"destination", "one:in"}},
                                        QJsonObject{{"source", "missing:out"}, {"destination", "two:in"}}}}});
        const auto current = main->rackGeneration();
        expect(!main->loadProject(bad) && main->rackGeneration() == current &&
                   !main->migrationError().isEmpty() && main->migrationReport() == audit &&
                   readFile(original) == saved,
               "unsafe conversion does not replace current project");
        report(
            "PASS saved copy, original bytes, offline links, stable MIDI and exact audio across nested conversion");
    }
