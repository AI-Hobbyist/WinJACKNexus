// SPDX-License-Identifier: AGPL-3.0-only
    void languages()
    {
        root = addCabinet(main, QStringLiteral("Choir 人声"));
        split = insert(root, "mod_signal_splitter");
        const auto scope = insert(root, "wjn_signal_switch_oscilloscope_stereo");
        const auto id = root->sceneContext().id;
        wire(root, boundary(root, "audio_in", 0), port(root, split, false, 0));
        wire(root, port(root, split, true, 0), port(root, scope, false, 0));
        showRack(id);
        auto *language = UI::I18nManager::installed();
        auto *add = rack->findChild<QWidget *>("rack.addDevice");
        expect(language && add && language->effectiveLanguage() == "zh-CN",
               "initial language and live toolbar");
        struct Labels
        {
            QString locale, title, button, port, category, splitter, mixer, oscilloscope;
        };
        const Labels languages[] = {{"zh-CN", "机架", "添加设备", "子图音频输入 1", "信号分析",
                                     "分配型分线器", "经典调音台", "示波器 立体声"},
                                    {"ja-JP", "ラック", "機器を追加", "サブグラフのオーディオ入力 1",
                                     "信号解析", "オーディオ分配器", "クラシックミキサー",
                                     "オシロスコープ ステレオ"},
                                    {"ko-KR", "랙", "장치 추가", "하위 그래프 오디오 입력 1", "신호 분석",
                                     "오디오 분배기", "클래식 믹서", "오실로스코프 스테레오"},
                                    {"en-US", "Rack", "Add device", "Sub Graph Audio In 1", "Analysis",
                                     "Signal distribution splitter", "Classic Mixer", "Oscilloscope Stereo"}};
        for (const auto &labels : languages)
        {
            QString error;
            if (language->effectiveLanguage() != labels.locale &&
                !language->setLanguage(labels.locale, &error))
            {
                report(error);
                expect(false, "catalog hot switch");
            }
            settle(125);
            session->refresh();
            report(labels.locale + " | " + rack->windowTitle() + " | " + add->toolTip() + " | " +
                   session->device(id, split)->name + " | " + session->device(id, scope)->name);
            expect(rack->windowTitle() == labels.title && add->toolTip() == labels.button &&
                       add->accessibleName() == labels.button,
                   "live toolbar, title and accessibility");
            expect(session->device(id, split)->name == labels.splitter &&
                       session->device(id, scope)->name == labels.oscilloscope,
                   "new and existing rack device labels");
            const auto first = boundary(root, "audio_in", 0);
            const auto &ports = root->snapshot().ports;
            const auto item =
                std::find_if(ports.begin(), ports.end(), [&](const auto &p) { return p.id == first; });
            expect(item != ports.end() && QString::fromStdString(item->alias) == labels.port &&
                       item->name == "Sub Graph Audio In 1" &&
                       root->sceneContext().title == QStringLiteral("Choir 人声"),
                   "translated interface label retains original port and custom names");
            bool analysis = false, mixer = false;
            std::set<QString> domains;
            for (QTreeWidgetItemIterator it(tree); *it; ++it)
            {
                const auto identity = libraryItemIdentity(*it);
                if (identity == "Analysis")
                    analysis = (*it)->text(0) == labels.category;
                if (identity == "Classic Mixer")
                    mixer = (*it)->text(0) == labels.mixer;
                const auto path = (*it)->data(0, Qt::UserRole).toString();
                if (!QFileInfo(path).baseName().startsWith("wjn_signal_switch_"))
                    continue;
                const auto domain = (*it)->data(0, Qt::UserRole + 21).toMap().value("domain").toString();
                if (!domain.startsWith("signalSwitch."))
                    report("Missing lease: " + path);
                expect(domain.startsWith("signalSwitch."), "each Control Deck device owns its translation");
                domains.insert(domain);
                const auto name = (*it)->text(0);
                expect(labels.locale == "en-US" || !(name.startsWith("Signal Switch") ||
                                                     name.endsWith(" stereo") || name.endsWith(" mono")),
                       "localized model and layout");
            }
            expect(analysis && mixer && domains.size() == 38,
                   "localized categories and all 38 device catalogs");
            expect(host.loadedModuleNodes_.size() == 2 && session->wires().size() == 2,
                   "language change preserves live devices and wiring");
            capture(rack, "35-language-" + labels.locale);
        }
        report("PASS live Chinese, Japanese, Korean and English rack, graph, device library and aliases");
    }
