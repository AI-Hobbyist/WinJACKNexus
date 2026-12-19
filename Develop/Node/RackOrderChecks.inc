// SPDX-License-Identifier: AGPL-3.0-only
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
        expect(tool("newWindow")->x() < add->x() && tool("graph")->x() > rear->x() && front->isChecked() &&
                   !rear->isChecked(),
               "five ordered toolbar icons");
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
