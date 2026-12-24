// SPDX-License-Identifier: AGPL-3.0-only
    void navigation()
    {
        const auto area = window->screen()->availableGeometry();
        window->resize(QSize(1540, 830).boundedTo(area.size() - QSize(56, 154)));
        window->move(area.topLeft() + QPoint(15, 82));
        root = addCabinet(main, QStringLiteral("主总线"));
        voice = addCabinet(root, QStringLiteral("人声"));
        space = addCabinet(voice, QStringLiteral("空间"));
        auto *bus = addCabinet(main, QStringLiteral("伴奏"));
        auto *other = addCabinet(bus, QStringLiteral("空间"));
        const auto target = space->sceneContext().id;
        const auto neighbor = other->sceneContext().id;
        const auto idOf = [](PatchbayCanvas *graph) {
            const auto &id = graph->sceneContext().id;
            return id.substr(id.rfind('/') + 1);
        };
        reverb = insert(space, "mod_reverb");
        for (int i = 0; i < 2; ++i)
        {
            wire(space, boundary(space, "audio_in", i), port(space, reverb, false, i));
            wire(space, port(space, reverb, true, i), boundary(space, "audio_out", i));
        }
        space->zoomFit();
        const auto original = space->transform();
        showGraph(main);
        session->refresh();
        expect(session->cabinets().size() == 5, "all branches listed in DFS order");
        const auto originalHandle = window->winId();
        const auto instances = host.loadedModuleNodes_.size();
        UI::TrayController tray;
        tray.initializeFallback();
        settle();
        QToolButton *picker{};
        for (auto *widget : QApplication::topLevelWidgets())
            if (widget->objectName() == "quickAccessBar")
                picker = widget->findChild<QToolButton *>("quickAccessRackButton");
        expect(picker && picker->isVisible() && picker->menu() && picker->isEnabled(),
               "real quick bar owns an active cabinet button");
        auto *menu = picker->menu();
        menu->popup(picker->mapToGlobal(QPoint(0, picker->height())));
        settle(290);
        expect(menu->isVisible(), "native cabinet menu exposed");
        QAction *jump{}, *sibling{};
        for (auto *action : menu->actions())
        {
            const auto id = action->data().toString().toStdString();
            if (id == target)
                jump = action;
            if (id == neighbor)
                sibling = action;
        }
        expect(jump && sibling && jump->text() != sibling->text(), "same-name cabinets have distinct paths");
        // Native popup menus are layered windows. Capture their actual on-screen
        // rectangle rather than an empty redirected client DC.
        const auto menuOrigin = menu->mapToGlobal(QPoint{});
        const auto local = menuOrigin - menu->screen()->geometry().topLeft();
        const auto image = menu->screen()->grabWindow(0, local.x(), local.y(), menu->width(), menu->height());
        expect(!image.isNull() && image.save(images.absoluteFilePath("11-cabinet-menu.png")),
               "capture visible menu rectangle");
        QTest::mouseClick(menu, Qt::LeftButton, {}, menu->actionGeometry(jump).center());
        settle();
        const auto windows = [] {
            std::vector<Rack::RackWindow *> result;
            for (auto *widget : QApplication::topLevelWidgets())
                if (auto *found = dynamic_cast<Rack::RackWindow *>(widget))
                    result.push_back(found);
            return result;
        };
        const auto opened = windows();
        expect(opened.size() == 1 && opened.front()->target() == target, "native menu locates one cabinet");
        rack = opened.front();
        auto *back = rack->findChild<QAbstractButton *>("rack.graph");
        expect(back && back->isVisible(), "front action available");
        window->showMinimized();
        settle();
        DWORD beforePID = 0;
        GetWindowThreadProcessId(GetForegroundWindow(), &beforePID);
        QTest::mouseClick(back, Qt::LeftButton);
        settle(170);
        expect(window->winId() == originalHandle && !window->isMinimized() && window->isVisible() &&
                   tabs->currentWidget() == space && !tabs->tabBar()->isVisible(),
               "same node window restored at nested canvas");
        expect(space->transform() == original && host.loadedModuleNodes_.size() == instances,
               "navigation preserves graph transform and instance count");
        capture(window, "12-breadcrumbs");
        const auto patchbayHandle = reinterpret_cast<HWND>(originalHandle);
        const auto rackHandle = reinterpret_cast<HWND>(rack->winId());
        const auto foreground = GetForegroundWindow();
        DWORD afterPID = 0;
        GetWindowThreadProcessId(foreground, &afterPID);
        bool above = false;
        for (auto handle = GetTopWindow(nullptr); handle; handle = GetWindow(handle, GW_HWNDNEXT))
        {
            if (handle == rackHandle || handle == patchbayHandle)
            {
                above = handle == patchbayHandle;
                break;
            }
        }
        report(QString("Z-ORDER beforeInApp=%1 afterInApp=%2 graphForeground=%3 aboveRack=%4 graphFocused=%5")
                   .arg(beforePID == GetCurrentProcessId())
                   .arg(afterPID == GetCurrentProcessId())
                   .arg(foreground == patchbayHandle)
                   .arg(above)
                   .arg(window->focusWidget() == space));
        expect(above && window->focusWidget() == space,
               "restored node window is above rack with correct focus");
        if (beforePID == GetCurrentProcessId() || afterPID == GetCurrentProcessId())
            expect(foreground == patchbayHandle, "foreground transferred inside active application");
        else
            report("MANUAL/PENDING desktop foreground retained by an unrelated process");
        auto control = [&](const char *role, const Id &id) -> QAbstractButton * {
            for (auto *button : window->findChildren<QAbstractButton *>(role))
                if (button->isVisible() && button->property("graphContext").toString().toStdString() == id)
                    return button;
            return nullptr;
        };
        const auto rootId = root->sceneContext().id;
        const auto voiceId = voice->sceneContext().id;
        auto *ancestor = control("patchbay.crumb", rootId);
        expect(ancestor && control("patchbay.crumb", target), "visible ancestor path");
        const auto *bar = window->findChild<QWidget *>("patchbay.breadcrumbs");
        expect(bar && bar->accessibleName() == QStringLiteral("主图/主总线/人声/空间"),
               "slash-delimited path without a trailing separator");
        for (auto *part : bar->findChildren<QPushButton *>())
            if (part->isVisible())
                expect(part->isFlat() && (part->objectName() != "patchbay.children" || part->text() == "/"),
                       "plain inline links and slash separators");
        QTest::mouseClick(ancestor, Qt::LeftButton);
        settle();
        expect(tabs->currentWidget() == root, "breadcrumb returns directly to ancestor");
        auto *arrow = control("patchbay.crumb", rootId);
        expect(arrow, "current graph offers child selection without a trailing slash");
        QTimer::singleShot(45, window, [] {
            auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
            expect(menu && !menu->actions().isEmpty(), "child selection via native menu");
            QTest::mouseClick(menu, Qt::LeftButton, {},
                              menu->actionGeometry(menu->actions().front()).center());
        });
        QTest::mouseClick(arrow, Qt::LeftButton);
        settle();
        expect(tabs->currentWidget() == voice, "child navigation returns to the existing graph");
        expect(root->renameSubGraph(idOf(voice), QStringLiteral("主唱")), "rename graph");
        settle();
        auto *name = control("patchbay.crumb", voiceId);
        expect(name && name->accessibleName() == QStringLiteral("主唱"), "rename refreshes breadcrumb");
        session->showGraph(target, reverb);
        settle();
        expect(tabs->currentWidget() == space && space->selectedNodeId() == reverb,
               "device action selects node");
        auto *second = session->openWindow(neighbor);
        settle();
        const auto pair = windows();
        expect(pair.size() == 2 && second && second != rack, "one window per context");
        second->setRear(true);
        expect(session->openWindow(target) == rack, "reuse the first window by its full path");
        settle();
        expect(windows().size() == 2 && !rack->rear() && rack->target() == target && second->rear() &&
                   second->target() == neighbor,
               "independent positions and reuse by context");
        auto *masterScroll = rack->findChild<QScrollBar *>("rack.horizontal");
        auto *otherScroll = second->findChild<QScrollBar *>("rack.horizontal");
        second->resize(640, 640);
        settle();
        expect(masterScroll && otherScroll && otherScroll->maximum() > 0, "two independent scroll ranges");
        const int saved = masterScroll->value();
        otherScroll->setValue(otherScroll->maximum());
        expect(masterScroll->value() == saved, "two windows scroll separately");
        QPointer<Rack::RackWindow> removed(second);
        expect(host.loadedModuleNodes_.size() == instances, "two windows share original processors");
        main->selectNode(idOf(bus));
        expect(main->removeSelectedNodes(), "remove separate nested branch");
        settle();
        session->refresh();
        expect(session->cabinets().size() == 3 && !session->device(neighbor, "@io") &&
                   (!removed || !removed->isVisible()) && rack->target() == target &&
                   !session->openWindow(neighbor),
               "deleting a subtree closes only its own window");
        report("PASS breadcrumbs, window restore, quick menu, same names, rename, two windows, deletion");
    }
