// SPDX-License-Identifier: AGPL-3.0-only
    void stageBox(const QString &themeFile, bool externalOnly)
    {
        auto &settings = UI::ApplicationSettings::instance();
        QLibrary module(QCoreApplication::applicationDirPath() + "/mod_patchbay.dll");
        UI::ThemeNamespaceRegistry::Lease lease;
        if (!themeFile.isEmpty())
        {
            QString error;
            auto *core = UI::ThemeManager::installedThemeCore();
            UI::ThemePackage package;
            const bool loaded = core && module.load() &&
                                UI::ThemeNamespaceRegistry::instance().registerNodeModule(
                                    [&](const char *name) { return module.resolve(name); }, module.fileName(),
                                    &lease, &error) &&
                                core->refreshRegisteredNamespaces(&error) &&
                                UI::ThemePackage::loadFromFile(themeFile, &package, &error) &&
                                core->setFullTheme(package, &error) &&
                                core->setOverride("--wjn-theme-global-font-source", "system", {}, &error);
            if (!loaded)
                report(error);
            expect(loaded, "installed skin and registered rack theme namespace");
            settle();
            expect(QApplication::font().family() ==
                       QFontDatabase::systemFont(QFontDatabase::GeneralFont).family(),
                   "installed skin uses Windows system font");
            report("THEME " + themeFile);
        }

        if (QApplication::arguments().contains("--rack-group"))
        {
            settings.setRackOpenInTabs(false);
            settings.setRackAppearance(UI::ApplicationSettings::RackAppearance::digital);
            rackGroup();
            return;
        }
        const auto channels = Rack::PortRow::separate(612, 2, 33, 84, 24);
        expect(channels.size() == 4 && channels[0].input.count == 2 && !channels[0].output.count &&
                   channels[1].output.first == 0 && channels[1].output.count == 16 &&
                   channels[2].output.first == 16 && channels[2].output.count == 16 &&
                   channels[3].output.first == 32 && channels[3].output.count == 1,
               "outputs start a separate continuation even with room beside the two inputs");
        const auto mixed = Rack::PortRow::separate(612, 2, 3, 28, 24, 1, 2);
        expect(mixed.size() == 4 && mixed[0].input.count == 2 && mixed[1].input.first == 2 &&
                   mixed[1].input.count == 1 && mixed[2].output.count == 3 && mixed[3].output.first == 3 &&
                   mixed[3].output.count == 2,
               "audio and MIDI have separate input and output banks with stable offsets");
        for (const int width : {392, 612})
            for (const int ins : {0, 1, 16, 17, 32})
                for (const int outs : {0, 1, 16, 17, 33})
                {
                    const auto rows = Rack::PortRow::separate(width, ins, outs, 84, 24);
                    int input = 0, output = 0;
                    for (const auto &row : rows)
                    {
                        const int count = row.input.count + row.output.count;
                        expect((count || !(ins || outs)) && count <= 16 && count * 24 + 84 <= width &&
                                   !(row.input.count && row.output.count),
                               "a stage-box bank contains one direction and fits the width");
                        if (row.input.count)
                            expect(!output && row.input.first == input, "contiguous input banks first");
                        if (row.output.count)
                            expect(input == ins && row.output.first == output,
                                   "contiguous output banks last");
                        input += row.input.count;
                        output += row.output.count;
                    }
                    expect(input == ins && output == outs, "every interface appears exactly once");
                }
        if (!externalOnly)
        {
            expect(settings.rackOpenInTabs(), "fresh profile defaults to a tab for each rack");
            stageBoxTabs();
        }
        stageBoxPorts();
        if (!externalOnly)
            rackGroup();
    }

    void expectExtLamp(Rack::RackWindow *page, const QImage &frame, const Endpoint &pin,
                       const QColor &expected)
    {
        const auto jack = page->socketCenter(pin);
        expect(page->rear() && jack, "visible EXT socket for rear indicator");
        const auto point = page->mapTo(page->window(), *jack - QPoint(0, 19)) * page->devicePixelRatioF();
        // The shared hardware lens shades the center. Its clear band is just
        // above that center. The digital marker has an unshaded solid fill.
        const bool lens = UI::ApplicationSettings::instance().rackAppearance() ==
                          UI::ApplicationSettings::RackAppearance::hardware;
        const auto actual = frame.pixelColor(point - QPoint(0, lens ? 1 : 0));
        const int error =
            std::max({qAbs(actual.red() - expected.red()), qAbs(actual.green() - expected.green()),
                      qAbs(actual.blue() - expected.blue())});
        const bool matches = error <= (lens ? 3 : 0);
        if (!matches)
            report(QString("EXT (%1,%2) expected %3 got %4")
                       .arg(point.x())
                       .arg(point.y())
                       .arg(expected.name(), actual.name()));
        expect(matches, "external connection indicator centered above its jack");
    }

    void connectFromChild(Rack::RackWindow *child)
    {
        const auto source = endpoint(root, port(root, split, true, 2));
        const auto outside = endpoint(root, boundary(voice, "audio_in", 0));
        const auto inside = endpoint(voice, outside.port);
        const auto original = *session->connection(inside);
        expect(child->reveal(outside) && child->socketCenter(inside) == child->socketCenter(outside),
               "the child exposes its parent port on its own EXT jack");
        const auto point = *child->socketCenter(outside);
        const auto next = endpoint(root, boundary(voice, "audio_in", 1));
        const UI::Controls::RackStyle style(*child);
        const auto initial = capture(child->window(), "stage-box-parent-free");
        expectExtLamp(child, initial, outside, style.danger);
        expectExtLamp(child, initial, next, style.success);
        QTimer::singleShot(140, child, [&] {
            auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
            expect(menu && menu->isVisible(), "child EXT opens native connection menu");
            QMenu *targets = nullptr;
            for (auto *action : menu->actions())
                if (action->text() == patchText("rack.connectTo", "Connect to"))
                    targets = action->menu();
            expect(targets, "child can choose a parent graph peer");
            const auto label = session->describe(source).replace("&", "&&");
            for (auto *candidate : targets->actions())
                if (candidate->text() == label)
                {
                    targets->popup(menu->mapToGlobal(menu->actionGeometry(targets->menuAction()).topRight()));
                    settle(160);
                    capture(targets, "stage-box-parent-targets");
                    QTest::mouseClick(targets, Qt::LeftButton, {},
                                      targets->actionGeometry(candidate).center());
                    menu->close();
                    return;
                }
            expect(false, "the available parent splitter output is selectable");
        });
        QContextMenuEvent event(QContextMenuEvent::Mouse, point, child->mapToGlobal(point));
        QApplication::sendEvent(child, &event);
        settle(180);
        const auto edges = root->logicalConnections();
        expect(std::any_of(edges.begin(), edges.end(),
                           [&](const auto &edge) {
                               return edge.sourcePortId == source.port &&
                                      edge.destinationPortId == outside.port;
                           }),
               "child EXT selection writes the actual edge on its immediate parent canvas");
        expect(session->connection(inside) && *session->connection(inside) == original,
               "parent change leaves the child processor connected");
        expectExtLamp(child, capture(child->window(), "stage-box-parent-connected"), outside,
                      style.success);
        expect(root->editConnection(source.port, outside.port, false), "disconnect from the parent graph");
        settle();
        expect(!session->connection(outside) && session->connection(inside) &&
                   *session->connection(inside) == original,
               "parent edit frees only the outside of EXT");
        const auto disconnected = capture(child->window(), "stage-box-parent-disconnected");
        expectExtLamp(child, disconnected, outside, style.danger);
        expectExtLamp(child, disconnected, next, style.success);
        report("PASS child EXT lamps follow parent edits independently of the inside lead");
        auto *core = UI::ThemeManager::installedThemeCore();
        const QString prefix = "--wjn-theme-module-winjacknexus-patchbay-rack-ext-";
        if (!core->snapshot()->value(prefix + "connected").isEmpty())
        {
            QString error;
            expect(core->setOverride(prefix + "connected", style.accent.name(), {}, &error) &&
                       core->setOverride(prefix + "disconnected", style.amber.name(), {}, &error),
                   "independent EXT lamp color overrides");
            settle();
            const auto custom = capture(child->window(), "stage-box-lamps-theme-test");
            expectExtLamp(child, custom, outside, style.amber);
            expectExtLamp(child, custom, next, style.accent);
            const UI::Controls::RackStyle current(*child);
            expect(current.danger == style.danger && current.success == style.success &&
                       core->removeOverride(prefix + "connected") &&
                       core->removeOverride(prefix + "disconnected"),
                   "custom lamp colors leave the rest of the rack unchanged");
            report("PASS live theme overrides on the open child rack");
        }
        child->setRear(false);
        settle();
        report("PASS child EXT selection writes directly into the parent node graph");
    }

    void stageBoxTabs()
    {
        auto &settings = UI::ApplicationSettings::instance();
        Patchbay::SubgraphTiming parent, child;
        child.parent = &parent;
        expect(parent.published.load().averageMs < 0, "no timing until a block is processed");
        parent.blockTicks = 4;
        child.blockTicks = 6;
        child.finishBlock(0.1, false);
        parent.finishBlock(0.1, false);
        parent.blockTicks = 10;
        child.blockTicks = 10;
        child.finishBlock(0.1, true);
        parent.finishBlock(0.1, true);
        const auto total = parent.published.load();
        const auto part = child.published.load();
        expect(total.averageMs == 1.5f && total.peakMs == 2 && part.averageMs == 0.8f && part.peakMs == 1,
               "average and peak include each descendant once per block");
        prepare();
        auto *pages = dynamic_cast<UI::Controls::TabField *>(rack->window());
        expect(pages && pages->count() == 1 && pages->currentWidget() == rack && pages->tabsClosable(),
               "first rack uses a closable shared TabField");
        const auto rootId = root->sceneContext().id;
        const auto voiceId = voice->sceneContext().id;
        const auto spaceId = space->sceneContext().id;
        const auto leaf = [](const Id &id) { return id.substr(id.rfind('/') + 1); };
        const auto checkBox = [&](const Id &owner, const Id &childId) {
            const auto *box = session->device(owner, leaf(childId));
            const auto *io = session->device(childId, "@io");
            expect(box && io && box->childContext == childId && !box->sockets.empty() &&
                       box->sockets.size() * 2 == io->sockets.size(),
                   "child stage box exposes one side of its boundary");
            for (const auto &pin : box->sockets)
                expect(pin.key.context == owner && session->socket(pin.key), "parent graph owns EXT socket");
        };
        checkBox(rootId, voiceId);
        checkBox(voiceId, spaceId);
        for (const auto &[owner, box] : {std::pair{main, root}, std::pair{root, voice}})
        {
            const auto first = endpoint(owner, boundary(box, "audio_in", 0));
            expect(rack->reveal(first), "reveal the corresponding stage box");
            const auto input = center(first);
            const auto midi = center(endpoint(owner, boundary(box, "midi_in", 0)));
            const auto output = center(endpoint(owner, boundary(box, "audio_out", 0)));
            expect(midi.y() > input.y() + 100 && output.y() > midi.y() + 100,
                   "audio input, MIDI input and output groups occupy separate rear panels");
            if (owner == main)
                expect(input == center(endpoint(root, first.port)),
                       "one jack for both sides of the boundary");
            else
                expect(!rack->socketCenter(endpoint(voice, first.port)), "child internals stay in the child");
        }
        expect(!rack->socketCenter(endpoint(voice, boundary(space, "audio_in", 0))),
               "grandchild sockets are absent from parent rack");
        const auto click = [&](QWidget *page, const char *buttonName, const Id &childId) {
            for (auto *button : page->findChildren<QAbstractButton *>(buttonName))
                if (button->isVisible() &&
                    button->property("rack.context").toString().toStdString() == childId)
                {
                    QTest::mouseClick(button, Qt::LeftButton);
                    settle(150);
                    return;
                }
            expect(false, buttonName);
        };
        click(rack, "rack.findChild", voiceId);
        expect(tabs->currentWidget() == root && root->selectedNodeId() == leaf(voiceId),
               "locate selects the child node on its parent graph");
        expect(session->openWindow(rootId) == rack && rack->rear(), "return to existing rear view");
        click(rack, "rack.enterChild", voiceId);
        auto *second = dynamic_cast<Rack::RackWindow *>(pages->currentWidget());
        expect(second && second->target() == voiceId && pages->count() == 2 && !second->rear(),
               "rear stage box opens the direct child in its own tab");
        capture(pages, "stage-box-nested");
        connectFromChild(second);
        auto *childScroll = second->findChild<QScrollBar *>("rack.horizontal");
        expect(childScroll, "horizontal navigation to the dedicated child cabinet");
        childScroll->setValue(childScroll->maximum());
        settle();
        click(second, "rack.enterChild", spaceId);
        auto *third = dynamic_cast<Rack::RackWindow *>(pages->currentWidget());
        expect(third && third->target() == spaceId && pages->count() == 3 &&
                   pages->tabToolTip(2) == session->cabinets()[2].path,
               "front stage box opens grandchild with full path");
        QMenu quick;
        populateQuickRackMenu(&quick, session);
        std::vector<Id> paths;
        for (auto *action : quick.actions())
            if (action->data().isValid())
                paths.push_back(action->data().toString().toStdString());
        expect(paths == std::vector<Id>{rootId, voiceId, spaceId}, "quick rack menu follows hierarchy");
        quick.actions().at(1)->trigger();
        settle();
        expect(pages->currentWidget() == rack && rack->rear() && pages->count() == 3,
               "quick access selects the existing rack");
        expect(rack->reveal(endpoint(root, boundary(root, "audio_in", 0))), "reveal current I/O");
        rack->setRear(false);
        settle(1100);
        const auto &history = session->loadHistory();
        expect(history.size() >= 2 && history.back().percent[2] < 0, "offline DSP is unavailable");
        for (int i : {0, 1})
            expect(history.back().percent[i] >= 0 && history.back().percent[i] <= 100,
                   "system CPU and memory percentages");
        float previous = std::numeric_limits<float>::max();
        for (const auto &id : paths)
        {
            const auto stats = session->processingTime(id);
            report(QString("BLOCK %1 avg=%2 ms peak=%3 ms")
                       .arg(QString::fromStdString(id))
                       .arg(stats.averageMs)
                       .arg(stats.peakMs));
            expect(stats.averageMs > 0 && stats.peakMs >= stats.averageMs && stats.averageMs <= previous,
                   "nested processing times in the actual offline DSP schedule");
            previous = stats.averageMs;
        }
        capture(pages, "stage-box-tabs-hardware");
        settings.setRackAppearance(UI::ApplicationSettings::RackAppearance::digital);
        settle(350);
        capture(pages, "stage-box-tabs-digital");
        QTimer::singleShot(150, rack, [&] {
            auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
            expect(menu && menu->isVisible(), "native rack chooser");
            auto *mode = menu->findChild<QMenu *>("rack.openMode");
            expect(mode && mode->actions().size() == 2 && mode->actions().first()->isChecked(),
                   "opening preference defaults to new tab");
            for (int i = 0; i < int(paths.size()); ++i)
                expect(menu->actions().at(i)->data().toString().toStdString() == paths[i] &&
                           menu->actions().at(i)->text().contains(session->cabinets()[i].path),
                       "chooser keeps parent and child paths");
            capture(menu, "stage-box-chooser");
            mode->popup(menu->mapToGlobal(menu->actionGeometry(mode->menuAction()).topRight()));
            settle(140);
            capture(mode, "stage-box-opening");
            auto *option = mode->findChild<QAction *>("rack.newWindow");
            expect(option && !option->isChecked(), "independent window option");
            QTest::mouseClick(mode, Qt::LeftButton, {}, mode->actionGeometry(option).center());
            menu->close();
        });
        auto *chooser = rack->findChild<QAbstractButton *>("rack.chooser");
        expect(chooser && chooser->isVisible(), "rack list button");
        QTest::mouseClick(chooser, Qt::LeftButton);
        QSettings saved(QSettings::defaultFormat(), QSettings::UserScope, "WinJACKNexus", "Application");
        expect(!settings.rackOpenInTabs() && saved.value("rackOpenMode").toString() == "window",
               "native menu persists one preference for every subgraph");
        settings.setRackAppearance(UI::ApplicationSettings::RackAppearance::hardware);
        rack->setRear(true);
        settle(200);
        exerciseWires();
        sampleClock.stop();
        expect(pages->currentWidget() == third && pages->count() == 3,
               "changing the preference preserves existing views");
        report("PASS nested stage boxes, tab reuse, child navigation, load, timing and wiring");
    }

    void stageBoxPorts()
    {
        auto &settings = UI::ApplicationSettings::instance();
        externalConnections();
        expect(rack->isWindow() && session->openWindow(rack->target()) == rack,
               "new independent rack window reused by context");

        // 32 x 16 audio plus one independent MIDI input and output.
        for (int i = 12; i < 32; ++i)
            expect(root->addInterfaceNode("audio_in", {}), "add input for continuation bank");
        for (int i = 10; i < 16; ++i)
            expect(root->addInterfaceNode("audio_out", {}), "add output for continuation bank");
        session->refresh();
        expect(session->device(root->sceneContext().id, "@io")->sockets.size() == 100,
               "32 x 16 audio plus MIDI each have independent EXT and interior endpoints");
        for (const auto type : {"audio_in", "audio_out", "midi_in", "midi_out"})
            expect(session->socket(endpoint(root, boundary(root, type, 0)))->groupIndex == 0,
                   "numbering starts at one in each signal group");
        rack->setRear(false);
        rack->resize(700, std::min(1020, rack->screen()->availableGeometry().height() - 74));
        QTimer feed;
        UI::bindRefreshTimer(feed, &feed);
        QObject::connect(&feed, &QTimer::timeout, &feed, [this] { audio(); });
        feed.start();
        for (const auto appearance : {UI::ApplicationSettings::RackAppearance::hardware,
                                      UI::ApplicationSettings::RackAppearance::digital})
        {
            const bool digital = appearance == UI::ApplicationSettings::RackAppearance::digital;
            settings.setRackAppearance(appearance);
            settle(digital ? 5500 : 1100);
            capture(rack, digital ? "stage-box-32x16-digital" : "stage-box-32x16-hardware");
        }
        const UI::Controls::RackStyle style(*rack);
        const int stride = style.normalWidth + style.gap;
        auto *scroll = rack->findChild<QScrollBar *>("rack.horizontal");
        expect(scroll && scroll->maximum() >= 2 * stride,
               "separate I/O continuations before the compressor");
        scroll->setValue(stride);
        settle();
        noCabinetScroll();
        capture(rack, "stage-box-outputs");

        // At 596 available pixels the last 196 px face fits without a trailing gutter.
        const auto wires = session->wires();
        rack->resize(1408, 760);
        scroll->setValue(0);
        settle();
        const auto expectColumns = [&](int columns) {
            expect(scroll->maximum() == columns * stride + style.gap - rack->width(),
                   "exact cabinet count for the available height");
            noCabinetScroll();
        };
        expectColumns(3);
        capture(rack, "stage-box-front-cabinets");
        rack->resize(1408, 759);
        settle();
        expectColumns(4);
        rack->setRear(true);
        rack->resize(1408, 480);
        settle();
        expectColumns(4);
        const auto first = center(endpoint(root, boundary(root, "audio_in", 0)));
        const auto last = center(endpoint(root, boundary(root, "audio_in", 31)));
        const auto midi = center(endpoint(root, boundary(root, "midi_in", 0)));
        expect(last.y() > first.y() && midi.x() > first.x() + style.normalWidth && midi.y() == first.y(),
               "rear banks continue at the top of the adjacent cabinet");
        capture(rack, "stage-box-rear-cabinets");
        const auto lastOut = endpoint(root, boundary(root, "midi_out", 0));
        expect(rack->reveal(lastOut) && rack->socketCenter(lastOut), "last MIDI output remains reachable");
        rack->setRear(false);
        rack->resize(480, 520);
        scroll->setValue(0);
        settle();
        noCabinetScroll();
        capture(rack, "stage-box-small");
        expect(session->wires() == wires, "resizing and flipping leave the actual graph untouched");
        report("PASS 32x16 I/O cabinets, exact fit and one-pixel overflow, front and rear");
    }
