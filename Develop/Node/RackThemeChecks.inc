// SPDX-License-Identifier: AGPL-3.0-only
    void themes()
    {
        const auto args = QApplication::arguments();
        expect(args.size() == 6, "original theme folder and private staging folder");
        const QDir originals(args.at(4)), staged(args.at(5));
        const auto names = staged.entryList({"*.wjnskin"}, QDir::Files, QDir::Name);
        expect(!names.empty(), "staged theme packages");
        QString error;
        auto require = [&](bool ok, const char *what) {
            if (!ok)
                report(error);
            expect(ok, what);
        };

        QLibrary module(QCoreApplication::applicationDirPath() + "/mod_patchbay.dll");
        expect(module.load(), "actual Patchbay descriptor DLL");
        auto &registry = UI::ThemeNamespaceRegistry::instance();
        UI::ThemeNamespaceRegistry::Lease lease;
        require(registry.registerNodeModule([&](const char *name) { return module.resolve(name); },
                                            module.fileName(), &lease, &error),
                "register rack namespace");
        const auto controls = registry.descriptor("winjacknexus-controls");
        expect(controls && controls->tokens.size() == 27, "shared UI material namespace");
        auto descriptor = registry.descriptor("module-winjacknexus-patchbay");
        expect(descriptor && descriptor->tokens.size() == 106,
               "rack roles, card color and offline opacity");
        const auto prefix = descriptor->namespacePrefix + "rack-";
        auto *core = UI::ThemeManager::installedThemeCore();
        require(core && core->refreshRegisteredNamespaces(&error), "refresh host resolution");
        auto validate = [&](UI::ThemeCore &resolver, bool hasLamps) {
            auto snapshot = resolver.snapshot();
            const bool hasRack = !resolver.declaredValue(prefix + "front").isEmpty();
            expect(!hasLamps || hasRack, "new theme declares the complete rack palette");
            int count = 0;
            for (const auto &item : descriptor->tokens)
            {
                if (!item.name.startsWith(prefix))
                    continue;
                const auto value = snapshot->value(item.name);
                if (value.isEmpty())
                    report("Missing " + item.name);
                expect(!value.isEmpty() && UI::ThemeRegistry::valueMatchesType(item.type, value),
                       "resolved typed rack property");
                const bool lamp =
                    item.name == prefix + "ext-connected" || item.name == prefix + "ext-disconnected";
                expect((lamp ? hasLamps : hasRack) == !resolver.declaredValue(item.name).isEmpty(),
                       "explicit versus inherited");
                ++count;
            }
            for (const auto &item : controls->tokens)
            {
                expect(!snapshot->value(item.name).isEmpty() &&
                           UI::ThemeRegistry::valueMatchesType(item.type, snapshot->value(item.name)),
                       "typed public material property");
                expect(hasRack == !resolver.declaredValue(item.name).isEmpty(),
                       "old skin defaults versus new CSS");
            }
            expect(snapshot->value("--wjn-theme-controls-dial-face") ==
                       snapshot->value("--wjn-theme-global-surface-raised"),
                   "hardware inherits the original skin");
            for (const auto &issue : snapshot->diagnostics())
                if (issue.token.startsWith(prefix) || issue.token.startsWith(controls->namespacePrefix))
                {
                    report(issue.token + " " + issue.message);
                    expect(false, "no ignored, duplicate, or invalid rack properties");
                }
            expect(count == 104 && snapshot->value(prefix + "front") ==
                                       snapshot->value("--wjn-theme-global-surface-panel"),
                   "complete bindings to the theme palette");
            expect(snapshot->value(prefix + "ext-connected") == snapshot->value(prefix + "success") &&
                       snapshot->value(prefix + "ext-disconnected") == snapshot->value(prefix + "danger"),
                   "old and updated themes inherit the same EXT lamp colors");
        };

        UI::ThemeCore validator;
        require(validator.refreshRegisteredNamespaces(&error), "theme validator has active node tokens");
        validate(validator, true);
        UI::ThemePackage current;
        for (const auto &name : names)
        {
            UI::ThemePackage package;
            require(UI::ThemePackage::loadFromFile(staged.filePath(name), &package, &error),
                    "read real packaged theme");
            require(validator.setFullTheme(package, &error), "validate CSS and namespaces");
            validate(validator, true);
            if (name == names.first())
                current = package;
            report("PASS 104 rack and 27 hardware properties in " + name);
        }
        for (const auto &folder : {"template", "template-simple-dev"})
        {
            UI::ThemePackage dev;
            const auto path = QDir(args[1]).filePath(QString("themes/") + folder);
            require(UI::ThemePackage::loadFromDirectory(path, &dev, &error), "read development template");
            require(validator.setFullTheme(dev, &error), "validate template CSS");
            validate(validator, true);
        }

        auto activate = [&](const UI::ThemePackage &package) {
            require(core->setFullTheme(package, &error), "apply theme");
            require(core->setOverride("--wjn-theme-global-font-source", "system", {}, &error), "system font");
            settle();
            expect(QApplication::font().family() ==
                       QFontDatabase::systemFont(QFontDatabase::GeneralFont).family(),
                   "native font in every theme");
        };
        UI::ThemePackage old;
        require(UI::ThemePackage::loadFromFile(originals.filePath(names.first()), &old, &error),
                "unmodified theme");
        activate(old);
        validate(*core, false);
        root = addCabinet(main, QStringLiteral("乐队"));
        voice = addCabinet(root, QStringLiteral("监听"));
        split = insert(root, "mod_signal_splitter");
        wire(root, boundary(root, "audio_in", 0), port(root, split, false, 0));
        wire(root, port(root, split, true, 0), boundary(voice, "audio_in", 0));
        wire(root, port(root, split, true, 2), boundary(root, "audio_out", 1));
        showRack(root->sceneContext().id, 1400, 864);
        rack->setRear(true);
        settle(460);
        const auto topology = session->wires();
        const auto previous = capture(rack, "69-inherited");
        const auto oldSurface = UI::Controls::RackStyle(*rack).rear;
        activate(current);
        validate(*core, true);
        expect(old.id() == current.id() && UI::Controls::RackStyle(*rack).rear == oldSurface,
               "the new package preserves its existing device finish");
        expect(core->snapshot()->resource("--wjn-theme-patchbay-background-image").isValid(),
               "original background still resolves");
        const auto overlay = capture(rack, "70-overlay-modified");
        require(core->setOverride("--wjn-theme-patchbay-background-overlay-enabled", "false", {}, &error),
                "paint background behind panels");
        const auto underlay = capture(rack, "71-backdrop-modified");
        expect(underlay != overlay && previous.size() == overlay.size(), "real background composition");
        require(core->setOverride("--wjn-theme-patchbay-background-image", "none", {}, &error),
                "disable image for comparison");
        const auto bare = capture(rack, "72-no-image-modified");
        const double scale = rack->devicePixelRatioF();
        const auto empty = QRect(qRound(755 * scale), qRound(270 * scale), qRound(500 * scale),
                                 qRound((rack->height() - 380) * scale));
        expect(underlay.copy(empty) != bare.copy(empty), "uncovered cabinet actually shows the background");
        auto meta = current.metadata();
        meta["id"] = "org.wjn.rack-light-test";
        meta["name"] = "Rack light test";
        const auto lightCss = QByteArrayLiteral(R"css(:root {
        --wjn-theme-global-surface-window: #eef1f1;
        --wjn-theme-global-surface-panel: #ffffff;
        --wjn-theme-global-surface-raised: #dae3e4;
        --wjn-theme-global-text-primary: #122f32;
        --wjn-theme-global-text-muted: #40565d;
        --wjn-theme-global-border-normal: #889d99;
        --wjn-theme-global-accent-primary: #006d59;
        --wjn-theme-patchbay-node-port-audio-input-color: #326599;
        --wjn-theme-patchbay-node-port-audio-output-color: #0c7143;
        --wjn-theme-patchbay-node-wire-midi-color: #9b2533;
        --wjn-theme-patchbay-node-card-selected-border: #155573;
        --wjn-theme-patchbay-surface-toolbar: #e0eaea;
        --wjn-theme-patchbay-overview-surface: #f8fbfb;
        --wjn-theme-module-winjacknexus-patchbay-rack-cable-unselected-opacity: 0.18;
        --wjn-theme-module-winjacknexus-patchbay-rack-fan-guard: #aac8d6;
        --wjn-theme-module-winjacknexus-patchbay-rack-dc-socket: #253949;
        --wjn-theme-module-winjacknexus-patchbay-rack-dc-socket-rim: #567c88;
    })css");
        UI::ThemePackage light;
        require(UI::ThemePackage::create(meta, lightCss, {}, &light, &error), "light fixture");
        activate(light);
        const UI::Controls::RackStyle style(*rack);
        expect(style.rear == QColor("#dae3e4") && style.fanGuard == QColor("#aac8d6") &&
                   style.dcSocket == QColor("#253949") && style.dcSocketRim == QColor("#567c88") &&
                   qAbs(style.cableUnselectedOpacity - 0.18) < 0.001,
               "runtime theme changes reach surfaces, fans and leads");
        const auto bright = capture(rack, "73-light-modified");
        expect(bright != bare && bright.pixelColor(QPoint(230, 125) * scale) == style.rear &&
                   session->wires() == topology,
               "theme changed in a live HWND without changing routes");
        report("PASS namespace, both templates, old and staged colors, light fixture and background layers");
    }
