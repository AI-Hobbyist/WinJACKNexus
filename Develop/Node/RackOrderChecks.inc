// SPDX-License-Identifier: AGPL-3.0-only
    void graphFocus()
    {
        root = addCabinet(main, QStringLiteral("录音"));
        split = insert(root, "mod_signal_splitter");
        sum = insert(root, "mod_signal_sum");
        wire(root, port(root, split, true, 0), port(root, sum, false, 0));
        settle();
        auto snapshot = root->snapshot();
        for (auto &client : snapshot.clients)
        {
            client.x = client.id == split ? 150 : client.id == sum ? 620 : -190;
            if (client.id == split || client.id == sum)
                client.y = 160;
        }
        root->setSnapshot(snapshot);
        root->centerOn(455, 255);
        settle();
        QGraphicsItem *start{}, *end{}, *other{}, *line{};
        for (auto *item : root->scene()->items())
        {
            const auto id = item->data(0).toString().toStdString();
            if (id == split)
                start = item;
            else if (id == sum)
                end = item;
            else if (!id.empty())
                other = item;
            else if (item->data(1).isValid())
                line = item;
        }
        expect(start && end && other && line, "graph focus fixture");
        const auto original = start->opacity();
        const auto a = root->mapFromScene(start->mapToScene(QPointF(start->boundingRect().width() - 4, 73)));
        const auto b = root->mapFromScene(end->mapToScene(QPointF(4, 73)));
        auto *view = root->viewport();
        expect(view->rect().contains(a) && view->rect().contains(b), "visible graph pins");
        QTest::mousePress(view, Qt::LeftButton, {}, a);
        QTest::mouseMove(view, (a + b) / 2, 20);
        expect(start->opacity() == original && end->opacity() < original && line->opacity() < original,
               "only source remains prominent");
        QTest::mouseMove(view, b, 20);
        capture(window, "graph-drag-focus");
        expect(end->opacity() == original && other->opacity() < original, "hovered target highlighted");
        QTest::mouseRelease(view, Qt::LeftButton, {}, b);
        settle();
        expect(root->snapshot().connections.size() == snapshot.connections.size() + 1, "connection accepted");
        for (auto *item : root->scene()->items())
            if (item->data(0).isValid() || item->data(1).isValid())
                expect(item->opacity() == original, "graph opacity restored");
    }

    void noCabinetScroll()
    {
        for (auto *bar : rack->findChildren<QScrollBar *>("rack.vertical"))
            expect(!bar->isVisible(), "complete rack panels need no vertical scrollbar");
    }

    QAbstractButton *visibleChildEntry(const Id &context)
    {
        for (auto *button : rack->findChildren<QAbstractButton *>("rack.enterChild"))
            if (button->isVisible() && button->property("rack.context").toString().toStdString() == context)
                return button;
        return nullptr;
    }

    void cableAboveControl(int stride)
    {
        auto *layer = rack->findChild<QWidget *>("rack.cables");
        auto *button = visibleChildEntry(voice->sceneContext().id);
        expect(layer && layer->isVisible() && layer->testAttribute(Qt::WA_TransparentForMouseEvents) &&
                   button && button->isVisible(),
               "rear cable layer passes input through to controls");
        const QPoint clear(240, 96);
        auto *window = rack->windowHandle();
        expect(window && window->isExposed(), "target the visible rack for native pointer routing");
        QTest::mouseMove(window, clear);
        settle();
        const auto original = capture(rack, "rack-group-wiring");
        const auto dpr = rack->devicePixelRatioF();
        const auto color = UI::Controls::RackStyle(*rack).cableAudio.rgb();
        const auto findWire = [&](int x) {
            for (int y = 172; y < rack->height() - 80; ++y)
                if (original.pixelColor(QPoint(x, y) * dpr).rgb() == color)
                    return QPoint(x, y);
            return QPoint();
        };
        // Put an existing rack button across the one lead spanning this gap, so its
        // intersection doesn't depend on a particular skin's button spacing.
        const auto crossing = findWire(stride + 5);
        const auto nearby = findWire(stride - 26);
        expect(!crossing.isNull() && !nearby.isNull(), "audio cable crosses the cabinet gap");
        const auto other = center(endpoint(root, port(root, split, true, 0)));
        const QRect otherPlug((other - QPoint(6, 6)) * dpr, QSize(12, 12) * dpr);
        const auto position = button->pos();
        button->move(crossing - button->rect().center());
        const auto covered = capture(rack, "rack-cable-over-control");
        expect(covered.pixelColor(crossing * dpr).rgb() == color && rack->childAt(crossing) == button,
               "cable painted above the button while the button receives input");
        QTest::mouseMove(window, crossing);
        settle();
        const auto hovered = capture(rack, "rack-cable-hover-control");
        const auto faded = hovered.pixelColor(nearby * dpr);
        report(QString("CABLE button=(%1,%2) lead=%3 hover=%4")
                   .arg(crossing.x())
                   .arg(crossing.y())
                   .arg(QColor(color).name(), faded.name()));
        expect(faded.rgb() != color && faded.rgb() != UI::Controls::RackStyle(*rack).cableHover.rgb(),
               "hovering the button fades the crossing cable instead of highlighting it");
        expect(hovered.copy(otherPlug) == covered.copy(otherPlug), "other connections retain their color");
        QTest::mousePress(window, Qt::LeftButton, {}, crossing);
        expect(button->isDown(), "mouse press reaches the button behind the cable");
        QTest::mouseRelease(window, Qt::LeftButton, {}, clear);
        QTest::mouseMove(window, clear);
        settle();
        const auto restored = capture(rack, "rack-cable-restored");
        expect(restored.pixelColor(nearby * dpr).rgb() == color, "leaving the control restores its cable");
        button->move(position);
        report("PASS foreground cables, control hit testing, selective hover transparency and restoration");
    }

    void rackGroup()
    {
        session->refresh();
        const auto existing = session->wires().size();
        root = addCabinet(main, QStringLiteral("舞台"));
        voice = addCabinet(root, QStringLiteral("录音"));
        auto *sibling = addCabinet(root, QStringLiteral("返送"));
        expect(sibling->addInterfaceNode("midi_out", {}), "single MIDI output on the return box");
        const auto context = root->sceneContext().id;
        sum = insert(root, "mod_signal_sum");
        split = insert(root, "mod_signal_splitter");
        wire(root, boundary(root, "audio_in", 0), port(root, split, false, 0));
        wire(root, port(root, split, true, 0), port(root, sum, false, 0));
        wire(root, port(root, sum, true, 0), boundary(voice, "audio_in", 0));
        wire(root, boundary(sibling, "midi_out", 0), boundary(voice, "midi_in", 0));
        for (int n = 2; n < 20; ++n)
            expect(voice->addInterfaceNode("audio_in", {}), "expand nested I/O");
        showRack(context, 1408, 440);
        const auto original = session->wires();
        auto *scroll = rack->findChild<QScrollBar *>("rack.horizontal");
        expect(scroll && scroll->maximum() && original.size() == existing + 4, "grouped rack wiring");
        const UI::Controls::RackStyle style(*rack);
        const int stride = style.normalWidth + style.gap;
        // At the minimum height, load, audio in, MIDI in and audio out each need a cabinet.
        scroll->setValue(4 * stride);
        settle();
        noCabinetScroll();
        auto handle = [&](const Id &id) -> QToolButton * {
            for (auto *button : rack->findChildren<QToolButton *>("rack.handle"))
                if (button->isVisible() && button->property("rack.client").toString().toStdString() == id)
                    return button;
            expect(false, "visible grouped drag handle");
            return nullptr;
        };
        const auto first = handle(sum)->geometry().center();
        expect(first.x() < handle(split)->x(), "short viewport continues devices horizontally");
        QTest::mousePress(handle(split), Qt::LeftButton);
        mouse(QEvent::MouseMove, first);
        QTest::mouseRelease(rack, Qt::LeftButton, {}, first);
        settle();
        expect(handle(split)->x() < handle(sum)->x() &&
                   main->rackLayout().cabinets.at(context).order == std::vector<Id>{split, sum} &&
                   session->wires() == original, "cross-column drag preserves wiring");
        capture(rack, "rack-group-drag");
        rack->resize(1408, 740);
        scroll->setValue(stride);
        settle();
        expect(handle(split)->x() > style.normalWidth && handle(split)->y() < handle(sum)->y(),
               "I/O stays separate after resizing");
        scroll->setValue(2 * stride);
        settle();
        capture(rack, "rack-group-child");
        auto *enter = visibleChildEntry(voice->sceneContext().id);
        expect(enter && enter->x() > style.normalWidth && handle(sum)->x() < style.normalWidth,
               "the child stage box gets a dedicated cabinet after the effects");
        noCabinetScroll();
        rack->setRear(true);
        scroll->setValue(stride);
        settle(420);
        const auto childFirst = endpoint(root, boundary(voice, "audio_in", 0));
        const auto childLast = endpoint(root, boundary(voice, "audio_out", 1));
        expect(center(childFirst).x() > style.normalWidth && !rack->socketCenter(childLast),
               "child EXT begins in its own cabinet and continues beyond the viewport");
        cableAboveControl(stride);
        expect(rack->reveal(childLast), "locate the continued child EXT by its original ID");
        scroll->setValue(2 * stride);
        settle();
        expect(center(childLast).x() > center(childFirst).x(), "the child box spans two cabinets");
        noCabinetScroll();
        capture(rack, "rack-group-child-rear");
        rack->resize(1408, 840);
        scroll->setValue(scroll->maximum());
        settle();
        const auto siblingFirst = endpoint(root, boundary(sibling, "audio_in", 0));
        expect(center(siblingFirst).x() > center(childFirst).x() + style.normalWidth &&
                   center(childFirst).y() == center(siblingFirst).y(),
               "two immediate children have distinct cabinets starting at the same height");
        const auto backs = capture(rack, "rack-group-siblings-rear");
        expectExtLamp(rack, backs, childFirst, style.success);
        expectExtLamp(rack, backs, siblingFirst, style.danger);
        expectExtLamp(rack, backs, endpoint(root, boundary(sibling, "midi_in", 0)), style.danger);
        expectExtLamp(rack, backs, endpoint(root, boundary(sibling, "midi_out", 0)), style.success);
        expectExtLamp(rack, backs, endpoint(root, boundary(voice, "midi_in", 0)), style.success);
        expectExtLamp(rack, backs, childLast, style.danger);
        rack->setRear(false);
        scroll->setValue(scroll->maximum());
        settle();
        std::set<Id> visibleChildren;
        for (auto *button : rack->findChildren<QAbstractButton *>("rack.enterChild"))
            if (button->isVisible())
                visibleChildren.insert(button->property("rack.context").toString().toStdString());
        expect(visibleChildren == std::set<Id>{voice->sceneContext().id, sibling->sceneContext().id},
               "each visible front box enters its own child");
        noCabinetScroll();
        capture(rack, "rack-group-siblings-front");
        showRack(voice->sceneContext().id, 1408, 440);
        rack->setRear(true);
        settle();
        const auto a = rack->socketCenter(endpoint(voice, boundary(voice, "audio_in", 0)));
        const auto b = rack->socketCenter(endpoint(voice, boundary(voice, "audio_in", 19)));
        capture(rack, "rack-io-continuation");
        expect(a && b && a->x() < style.normalWidth && b->x() > style.normalWidth,
               "I/O continues on another dedicated column");
        rack->setRear(false);
        settle();
        capture(rack, "rack-io-meters");
        settle();
        expect(rack->target() == voice->sceneContext().id && session->wires() == original,
               "nested group retains routing and identity");
        effectCabinets();
    }

    void effectCabinets()
    {
        const auto context = voice->sceneContext().id;
        const auto compressor = insert(voice, "mod_compressor");
        const auto lab = insert(voice, "mod_stereo_lab");
        wire(voice, boundary(voice, "audio_in", 0), port(voice, compressor, false, 0));
        wire(voice, port(voice, compressor, true, 0), port(voice, lab, false, 0));
        wire(voice, port(voice, lab, true, 0), boundary(voice, "audio_out", 0));
        session->refresh();
        const auto original = session->wires();
        const auto instances = host.loadedModuleNodes_.size();
        const auto saved = main->rackLayout().cabinets;
        auto *scroll = rack->findChild<QScrollBar *>("rack.horizontal");
        expect(scroll && rack->target() == context, "effect rack for the nested graph");
        const auto resizeTo = [&](int height) {
            rack->resize(1408, height);
            settle();
            scroll->setValue(scroll->maximum());
            settle();
            noCabinetScroll();
        };
        const auto gain = [&] {
            return qobject_cast<QSlider *>(rackControl(lab, "rack.parameter", "gain"));
        };
        // The node panel is 296 px high. It fits a fresh cabinet exactly,
        // even though the preceding compressor occupies the previous one.
        resizeTo(460);
        expect(gain() && gain()->mask().isEmpty() &&
                   rackControl(compressor, "rack.handle")->x() < rackControl(lab, "rack.handle")->x(),
               "an intact effect moves to a new cabinet before mapping is considered");
        const int before = gain()->value();
        const auto continued = capture(rack, "rack-effects-continued");
        const auto muted = UI::Controls::RackStyle(*rack).muted.rgb();
        const auto hasFreeCaption = [&](const Id &id) {
            const auto left = rackControl(id, "rack.handle")->x() + 12;
            const auto top = rack->height() - UI::Controls::RackStyle::status - 32 - 37;
            const auto ratio = rack->devicePixelRatioF();
            for (int y = top; y < top + 24; ++y)
                for (int x = left; x < left + 94; ++x)
                    if (continued.pixelColor(QPoint(x, y) * ratio).rgb() == muted)
                        return true;
            return false;
        };
        expect(hasFreeCaption(compressor) && !hasFreeCaption(lab),
               "free-space captions belong only to the unoccupied portion of each cabinet");
        resizeTo(459);
        auto *mapped = dial(lab, "gain");
        expect(mapped->mask().isEmpty() && rackControl(lab, "rack.mapping", "gain") &&
                   rackControl(lab, "rack.addKnob") && main->rackLayout().cabinets == saved,
               "one pixel below full height uses VST mappings without editing the project");
        QTest::keyClick(mapped, Qt::Key_Up);
        settle();
        capture(rack, "rack-effect-mapping");
        auto *editor = openRackEditor(lab, "stereoLab.editor");
        auto *editorGain = dynamic_cast<Knob *>(editor->findChild<QWidget *>("gain"));
        expect(editorGain && editorGain->value() > 0, "native GUI uses the value written by the mapping");
        capture(editor, "rack-effect-custom-gui");
        rack->raise();
        rack->activateWindow();
        resizeTo(660);
        expect(gain() && gain()->value() > before &&
                   rackControl(compressor, "rack.handle")->x() == rackControl(lab, "rack.handle")->x(),
               "the original fader shows the mapping edit when both effects fit together");
        expect(main->rackLayout().cabinets == saved && host.loadedModuleNodes_.size() == instances &&
                   session->wires() == original,
               "adaptive mappings preserve saved layouts, instances and connections");
        capture(rack, "rack-effect-restored");
        report("PASS independent stage boxes, whole-effect continuation, automatic VST mappings and gain");
        panelOnlyEditor();
    }

    QWidget *openRackEditor(const Id &client, const QString &name)
    {
        auto *button = rackControl(client, "rack.editor");
        expect(button->isEnabled(), "the device has an editor or a front panel");
        QTest::mouseClick(button, Qt::LeftButton);
        settle(150);
        for (auto *window : QApplication::topLevelWidgets())
            if (window->objectName() == name && window->isVisible())
            {
                expect(window->isWindow() && !window->isModal() && QTest::qWaitForWindowExposed(window),
                       "independent nonmodal device window");
                return window;
            }
        expect(false, "the expected device window opened");
        return nullptr;
    }

    void panelOnlyEditor()
    {
        // Real VIRT DLL with the Stereo Lab grid and processor, without a window hook.
        showGraph(voice);
        const auto count = host.loadedModuleNodes_.size();
        QTreeWidgetItem descriptor;
        descriptor.setData(0, Qt::UserRole,
                           QCoreApplication::applicationDirPath() +
                               "/tests/node-v4/wjn_rack_panel_fixture.dll");
        tree->itemDoubleClicked(&descriptor, 0);
        settle();
        expect(host.loadedModuleNodes_.size() == count + 1 &&
                   !host.loadedModuleNodes_.back()->hasCustomGui(),
               "panel-only module loaded without a GUI capability");
        const auto id = host.loadedModuleNodes_.back()->clientId();
        const auto context = voice->sceneContext().id;
        session->refresh();
        const auto model = parameterModel(voice, id);
        expect(model.panel && !model.editor && model.panel->rows == 2,
               "panel descriptor is independent of the node GUI flag");
        const auto saved = main->rackLayout().cabinets;
        const auto wires = session->wires();
        rack->resize(1408, 440);
        rack->raise();
        rack->activateWindow();
        settle();
        auto *scroll = rack->findChild<QScrollBar *>("rack.horizontal");
        scroll->setValue(scroll->maximum());
        settle();
        noCabinetScroll();
        auto *mapped = dial(id, "gain");
        auto *panel = openRackEditor(id, "rack.frontPanelWindow");
        QSlider *fader = nullptr;
        for (auto *slider : panel->findChildren<QSlider *>("rack.parameter"))
            if (slider->isVisible() && slider->property("rack.parameter").toString() == "gain")
                fader = slider;
        expect(
            mapped->isVisible() && fader && fader->orientation() == Qt::Vertical &&
                fader->mask().isEmpty() && panel->findChildren<QWidget *>("rack.parameter").size() == 7 &&
                !panel->findChild<QWidget *>("rack.editor") && !panel->findChild<QWidget *>("rack.chooser"),
            "original complete grid opens separately while the rack stays mapped");
        const auto value = mapped->value();
        QTest::keyClick(fader, Qt::Key_Up);
        expect(QTest::qWaitFor([&] { return mapped->value() > value; }, 1000),
               "standalone panel writes reach the rack mapping");
        const int edited = fader->value();
        QTest::keyClick(mapped, Qt::Key_Down);
        expect(QTest::qWaitFor([&] { return fader->value() < edited; }, 1000),
               "the rack mapping writes back to the same panel");
        capture(panel, "rack-effect-panel-only");
        expect(host.loadedModuleNodes_.size() == count + 1 && session->wires() == wires &&
                   main->rackLayout().cabinets == saved && !session->device(context, id)->layout.custom,
               "opening a full panel creates no audio instance, cable or manual mapping");
        report("PASS native GUI priority and detached full panel with two-way parameter feedback");
    }

    void deviceOrder()
    {
        root = addCabinet(main, QStringLiteral("舞台"));
        voice = addCabinet(root, QStringLiteral("录音"));
        const auto context = root->sceneContext().id;
        sum = insert(root, "mod_signal_sum");
        eq = insert(voice, "mod_parametric_eq");
        showRack(context, 1420, 940);
        auto tool = [&](const QString &name) {
            auto *button = rack->findChild<QToolButton *>("rack." + name);
            expect(button && button->isVisible() && !button->icon().isNull() &&
                       button->toolButtonStyle() == Qt::ToolButtonIconOnly &&
                       !button->accessibleName().isEmpty() && button->toolTip() == button->accessibleName(),
                   "named rack tool has a localized icon");
            return button;
        };
        auto *front = tool("front"), *rear = tool("rear"), *add = tool("addDevice");
        expect(!rack->findChild<QToolButton *>("rack.newWindow") && add->x() < front->x() &&
                   tool("graph")->x() > rear->x() && front->isChecked() && !rear->isChecked(),
               "four ordered toolbar icons without a duplicate-window action");
        const auto count = host.loadedModuleNodes_.size();
        QTimer::singleShot(120, rack, [&] {
            auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
            expect(menu && menu->objectName() == "rack.devices", "visible add device menu");
            QAction *selected{};
            const auto find = [&](auto &&self, QMenu *parent) -> void {
                for (auto *action : parent->actions())
                {
                    if (action->menu())
                        self(self, action->menu());
                    if (QFileInfo(action->data().toString()).completeBaseName() == "mod_signal_splitter")
                        selected = action;
                }
            };
            find(find, menu);
            expect(selected && selected->isEnabled(), "splitter offered in active virtual cabinet");
            capture(menu, "27-device-menu");
            selected->trigger();
            menu->close();
        });
        QTest::mouseClick(add, Qt::LeftButton);
        settle(120);
        expect(host.loadedModuleNodes_.size() == count + 1 &&
                   host.loadedModuleNodes_.back()->contextId() == context,
               "menu targets active cabinet, not active graph tab");
        split = host.loadedModuleNodes_.back()->clientId();
        for (int i = 0; i < 2; ++i)
        {
            wire(root, boundary(root, "audio_in", i), port(root, split, false, i));
            wire(root, port(root, split, true, i), port(root, sum, false, i));
            wire(root, port(root, split, true, i + 2), boundary(voice, "audio_in", i));
            wire(voice, boundary(voice, "audio_in", i), port(voice, eq, false, i));
            wire(root, port(root, sum, true, i), boundary(root, "audio_out", i));
        }
        settle(140);
        const auto initial = session->wires();
        const auto target = port(root, sum, false, 0);
        const auto location = graph().slot(target);
        auto *processor = graph().audio(location);
        const auto device = host.loadedModuleNodes_.back().get();
        expect(initial.size() == 10 && processor, "real DSP and ten connected paths");
        auto verify = [&] {
            expect(session->wires() == initial && host.loadedModuleNodes_.size() == count + 1 &&
                       host.loadedModuleNodes_.back().get() == device && graph().slot(target) == location &&
                       graph().audio(location) == processor,
                   "layout change preserves instances, edges and compiled buffers");
            auto &dsp = graph();
            expect(dsp.begin(64), "offline block");
            dsp.audio(dsp.slot(boundary(root, "audio_in", 0)))[8] = 0.25f;
            dsp.audio(dsp.slot(boundary(root, "audio_in", 1)))[9] = -0.5f;
            dsp.process(64, position);
            position += 64;
            const auto *left = dsp.audio(dsp.slot(boundary(root, "audio_out", 0)));
            const auto *right = dsp.audio(dsp.slot(boundary(root, "audio_out", 1)));
            for (int i = 0; i < 64; ++i)
                expect(left[i] == (i == 8 ? 0.25f : 0.f) && right[i] == (i == 9 ? -0.5f : 0.f),
                       "same channel impulses after visual order change");
        };
        auto handle = [&](const Id &id) -> QToolButton * {
            for (auto *button : rack->findChildren<QToolButton *>("rack.handle"))
                if (button->isVisible() && button->property("rack.client").toString().toStdString() == id)
                    return button;
            expect(false, "visible device drag handle");
            return nullptr;
        };
        verify();
        const auto first = handle(sum)->geometry().center();
        const auto second = handle(split)->geometry().center();
        expect(first.y() < second.y(), "initial insertion order");
        QTest::mousePress(handle(split), Qt::LeftButton);
        mouse(QEvent::MouseMove, first);
        capture(rack, "28-device-drag");
        mouse(QEvent::MouseButtonRelease, first);
        settle();
        expect(handle(split)->y() < handle(sum)->y() &&
                   main->rackLayout().cabinets.at(context).order == std::vector<Id>{split, sum},
               "dragged device moves as a whole and layout stores stable IDs");
        verify();
        const auto verifyEars = [&](const QImage &image, const QColor &face) {
            const UI::Controls::RackStyle style(*rack);
            const auto pixel = [&](int x, int y) {
                return image.pixelColor(QPoint(x, y) * rack->devicePixelRatioF());
            };
            const int left = style.gap + style.railWidth;
            const int right = style.gap + style.normalWidth - style.railWidth;
            const int top = handle(sum)->y() - 5;
            for (int y : {top + 10, top + 150})
                for (int x = -3; x <= 3; ++x)
                    expect(pixel(left + x, y) == face && pixel(right + x, y) == face,
                           "uninterrupted face color across both mounting ears");
            for (int y = top + 30; y < top + 150; y += style.pitch)
                expect(pixel(left - style.railWidth / 2, y) == style.slot,
                       "intermediate nut grid stays visible");
        };
        verifyEars(capture(rack, "29-ordered-front"), UI::Controls::RackStyle(*rack).front);
        QTest::mouseClick(rear, Qt::LeftButton);
        settle(340);
        expect(rack->rear() && rear->isChecked() && !front->isChecked(), "choose rear by icon");
        const auto oldJack = center(endpoint(root, target));
        const auto address = handle(sum)->geometry().center() + QPoint(74, 0);
        mouse(QEvent::MouseButtonPress, address);
        mouse(QEvent::MouseMove, first);
        QTest::keyClick(rack, Qt::Key_Escape);
        expect(handle(split)->y() < handle(sum)->y(), "cancel retains layout");
        QTest::mousePress(handle(sum), Qt::LeftButton);
        mouse(QEvent::MouseMove, first);
        mouse(QEvent::MouseButtonRelease, first);
        settle(520);
        expect(handle(sum)->y() < handle(split)->y() && center(endpoint(root, target)).y() < oldJack.y(),
               "rear socket anchors follow device movement");
        verify();
        verifyEars(capture(rack, "30-ordered-rear"), UI::Controls::RackStyle(*rack).rear);
        report(
            "PASS device menu, icon toolbar, visual sorting with unchanged graph, DSP, instances and audio");
    }
