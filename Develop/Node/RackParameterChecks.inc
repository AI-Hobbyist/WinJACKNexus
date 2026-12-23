// SPDX-License-Identifier: AGPL-3.0-only
    using Knob = UI::Controls::ConsoleKnob;
    static bool nearValue(double actual, double expected)
    {
        return std::abs(actual - expected) < 0.0001;
    }

    QWidget *rackControl(const Id &client, const QString &name, const QString &parameter = {})
    {
        for (auto *widget : rack->findChildren<QWidget *>(name, Qt::FindDirectChildrenOnly))
            if (widget->isVisible() && widget->property("rack.client").toString().toStdString() == client &&
                (parameter.isEmpty() || widget->property("rack.parameter").toString() == parameter))
                return widget;
        report("Missing visible control " + name + " / " + parameter + " / " +
               QString::fromStdString(client));
        expect(false, "visible device control");
        return nullptr;
    }

    Knob *dial(const Id &client, const QString &parameter)
    {
        auto *knob = dynamic_cast<Knob *>(rackControl(client, "rack.parameter", parameter));
        expect(knob && knob->isEnabled(), "enabled mapped knob");
        return knob;
    }

    Rack::ParameterModel parameterModel(PatchbayCanvas *owner, const Id &client)
    {
        const auto &context = owner->sceneContext().id;
        auto *device = session->device(context, client);
        Rack::ParameterModel model;
        expect(device && model.load(session, context, *device), "query the live parameter bridge");
        while (int(model.entries.size()) < model.total)
            expect(model.page(), "complete parameter pages");
        std::set<QString> ids;
        for (const auto &entry : model.entries)
            expect(!entry.id.isEmpty() && ids.insert(entry.id).second && entry.value >= 0 && entry.value <= 1,
                   "unique IDs and normalized current values");
        report("PARAMETERS " + model.name + " / " + model.format + " / " + QString::number(model.total) +
               " editor=" + QString::number(model.editor) +
               " instrument=" + QString::number(model.instrument));
        return model;
    }

    void chooseMapping(const QString &id, const QString &alias, const QString &captureName = {},
                       const QString &readOnly = {})
    {
        auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        expect(dialog && dialog->objectName() == "rack.parameterBrowser", "mapping dialog active");
        auto *search = dialog->findChild<QLineEdit *>("rack.parameterSearch");
        auto *label = dialog->findChild<QLineEdit *>("rack.parameterAlias");
        auto *table = dialog->findChild<QTableWidget *>("rack.parameterTable");
        auto *apply = dialog->findChild<QAbstractButton *>("rack.applyMapping");
        auto *details = dialog->findChild<QLabel *>("rack.parameterDetails");
        expect(search && label && table && apply && details, "shared parameter controls");
        const auto select = [&](const QString &wanted) {
            search->setText(wanted);
            int row = -1;
            for (int i = 0; i < table->rowCount(); ++i)
                if (!table->isRowHidden(i) && table->item(i, 0)->text() == wanted)
                    row = i;
            expect(row >= 0, "find an ID by search");
            table->setCurrentCell(row, 0);
            table->selectRow(row);
            settle(65);
            expect(details->text().contains(wanted), "preview uses the selected parameter ID");
        };
        if (!readOnly.isEmpty())
        {
            select(readOnly);
            expect(!apply->isEnabled() && !label->isEnabled(), "read-only value cannot be mapped");
        }
        select(id);
        auto *preview = dynamic_cast<Knob *>(dialog->findChild<QWidget *>("rack.previewDial"));
        expect(preview && preview->isVisible() && preview->testAttribute(Qt::WA_TransparentForMouseEvents) &&
                   preview->focusPolicy() == Qt::NoFocus && apply->isEnabled() && label->isEnabled(),
               "real value preview does not start a gesture");
        label->setText(alias);
        if (!captureName.isEmpty())
            capture(dialog, captureName);
        QTest::mouseClick(apply, Qt::LeftButton);
    }

    void mappingAction(const Id &client, const QString &id, int index, const QString &rebind = {},
                       const QString &name = {})
    {
        auto *title = rackControl(client, "rack.mapping", id);
        bool selected = false;
        QTimer::singleShot(180, rack, [&] {
            auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
            expect(menu && menu->isVisible() && menu->actions().size() == 2, "rebind/remove mapping menu");
            if (!rebind.isEmpty())
                QTimer::singleShot(220, rack, [&] { chooseMapping(rebind, name); });
            selected = true;
            QTest::mouseClick(menu, Qt::LeftButton, {},
                              menu->actionGeometry(menu->actions().at(index)).center());
        });
        QTest::keyClick(title, Qt::Key_Return);
        settle();
        expect(selected, "mapping action invoked");
    }

    void panelContract()
    {
        const QJsonObject knob{{"type", "knob"}, {"parameter", "gain"}, {"row", 0}, {"column", 0},
                               {"columnSpan", 2}};
        const QJsonObject readout{{"type", "value"}, {"parameter", "peak"}, {"row", 0}, {"column", 2},
                                  {"rowSpan", 2}};
        const auto parse = [&](QJsonObject second) {
            return Rack::FrontPanel::parse({{"columns", 3}, {"rows", 2}, {"items", QJsonArray{knob, second}}});
        };
        const auto panel = parse(readout);
        expect(panel && panel->items.size() == 2 && panel->items[1].cells == QRect(2, 0, 1, 2),
               "panel accepts disjoint row and column spans");
        const auto reject = [&](const QString &field, QJsonValue value) {
            auto invalid = readout;
            invalid.insert(field, value);
            expect(!parse(invalid), "invalid descriptors are rejected as a unit");
        };
        reject("column", 1);
        reject("row", -1);
        reject("columnSpan", 0);
        reject("rowSpan", 3);
        reject("rowSpan", 1.5);
        reject("column", 2147483647);
        reject("type", "customWidget");
        reject("parameter", "gain");
        reject("parameter", "");
        reject("label", QString(129, 'X'));
        expect(!Rack::FrontPanel::parse({{"columns", 17}, {"rows", 2}, {"items", QJsonArray{knob}}}),
               "reject unbounded panel geometry");
        Rack::Parameter parameter(QJsonObject{{"id", "peak"}, {"writable", false}});
        expect(parameter.accepts(panel->items[1]) && !parameter.accepts(panel->items[0]),
               "read-only bindings cannot create editors");
        parameter.writable = true;
        parameter.steps = 1;
        auto control = panel->items[0];
        expect(!parameter.accepts(control), "boolean cannot bind to a knob");
        control.type = "switch";
        expect(parameter.accepts(control), "boolean switch binding");
        parameter.list = true;
        control.type = "choice";
        expect(!parameter.accepts(control), "empty enumeration rejected");
        parameter.choices = {"A", "B"};
        expect(parameter.accepts(control), "exact enumeration binding");
        parameter.bypass = true;
        expect(!parameter.accepts(control), "power belongs to the host");
        report("PASS front panel descriptor / spans / binding restrictions");
    }

    void parameters()
    {
        panelContract();
        root = addCabinet(main, QStringLiteral("效果器"));
        const auto context = root->sceneContext().id;
        comp = insert(root, "mod_compressor");
        eq = insert(root, "mod_parametric_eq");
        reverb = insert(root, "mod_reverb");
        voice = addCabinet(root, QStringLiteral("声道参数"));
        std::vector<Id> more;
        for (auto type : {"mod_gate", "mod_limiter", "mod_deesser", "mod_delay", "mod_graphic_eq"})
            more.push_back(insert(voice, type));
        for (int i = 0; i < 2; ++i)
        {
            wire(root, boundary(root, "audio_in", i), port(root, comp, false, i == 0 ? 0 : 7));
            wire(root, port(root, comp, true, i == 0 ? 0 : 7), port(root, eq, false, i));
            wire(root, port(root, eq, true, i), port(root, reverb, false, i));
            wire(root, port(root, reverb, true, i), boundary(root, "audio_out", i));
        }
        showRack(context, 1420, 960);
        const auto original = session->wires();
        auto model = parameterModel(root, comp);
        expect(!model.supportsPanel && !model.panel && model.editor && model.mappings.size() == 6 &&
                   model.total == 108 && !model.instrument,
               "six default controls in a native device");
        for (auto id : {eq, reverb})
            parameterModel(root, id);
        for (const auto &id : more)
            parameterModel(voice, id);
        const auto sendAudio = [this] {
            auto &dsp = graph();
            constexpr uint32_t frames = 256;
            if (!dsp.begin(frames))
                expect(false, "native audio block");
            std::fill_n(dsp.audio(dsp.slot(boundary(root, "audio_in", 0))), frames, 0.125f);
            std::fill_n(dsp.audio(dsp.slot(boundary(root, "audio_in", 1))), frames, 0.75f);
            dsp.process(frames, position);
            position += frames;
        };
        QObject::connect(&sampleClock, &QTimer::timeout, &sampleClock, sendAudio);
        sampleClock.start(1000 / UI::ApplicationSettings::instance().frameRate());
        settle(260);
        const auto *device = session->device(context, comp);
        std::vector<const Rack::Socket *> inputs, outputs;
        for (const auto &socket : device->sockets)
            (socket.output ? outputs : inputs).push_back(&socket);
        expect(inputs.size() == 8 && outputs.size() == 8, "all 16 native sockets remain available");
        sendAudio();
        const auto *input = session->reading(context, inputs.front()->meterPort, inputs);
        const auto *output = session->reading(context, outputs.front()->meterPort, outputs);
        expect(input && nearValue(input->heldPeak, 0.75) && output && output->heldPeak > 0,
               "both aggregate meters include the eighth channel");
        const QString all = "all/thresholdDb", left = "L/thresholdDb", right = "R/thresholdDb";
        auto *knob = dial(comp, all);
        const auto initial = knob->value();
        QTest::keyClick(knob, Qt::Key_Up);
        settle();
        expect(model.refresh({all, left, right}) && nearValue(model.find(all)->value, initial + 0.01) &&
                   nearValue(model.find(left)->value, initial + 0.01) &&
                   nearValue(model.find(right)->value, initial + 0.01),
               "all-channel gesture writes one absolute value");
        const double start = model.find(left)->value;
        QTimer::singleShot(250, rack,
                           [&] { chooseMapping(left, QStringLiteral("左阈值"), "36-parameter-preview"); });
        auto *addComponent = rackControl(comp, "rack.addKnob");
        expect(addComponent->toolTip() == QStringLiteral("添加组件"), "generic component action");
        QTest::mouseClick(addComponent, Qt::LeftButton);
        settle(120);
        auto layout = session->device(context, comp)->layout;
        expect(layout.custom && layout.knobs.size() == 7 && layout.knobs.back().parameter == left &&
                   layout.knobs.back().label == QStringLiteral("左阈值") &&
                   nearValue(dial(comp, left)->value(), start),
               "add a seventh mapped knob without changing the selected value");
        const auto restored = Rack::Layout::read(main->rackLayout().save());
        expect(restored.cabinets.at(context).devices.at(comp) == layout,
               "mapping round-trip preserves ID, alias and order");
        QTest::keyClick(dial(comp, left), Qt::Key_Down);
        settle();
        expect(model.refresh({all, left, right}) && nearValue(model.find(left)->value, start - 0.01) &&
                   nearValue(model.find(right)->value, start) &&
                   nearValue(model.find(all)->value, start - 0.01 / 8),
               "single-channel edit preserves the seven other channels");
        capture(rack, "37-native-levels");
        const auto placement = layout.knobs.back().id;
        layout.knobs.back().plugin += "/different-version";
        session->setLayout(context, comp, layout);
        settle(125);
        expect(!rackControl(comp, "rack.parameter", left)->isEnabled(), "stale identity cannot write");
        mappingAction(comp, left, 0, right, QStringLiteral("右阈值"));
        layout = session->device(context, comp)->layout;
        expect(layout.knobs.back().id == placement && layout.knobs.back().parameter == right &&
                   nearValue(dial(comp, right)->value(), start),
               "rebind in the same control slot");
        mappingAction(comp, right, 1);
        expect(session->device(context, comp)->layout.knobs.size() == 6 && model.refresh({left, right}) &&
                   nearValue(model.find(left)->value, start - 0.01) &&
                   nearValue(model.find(right)->value, start),
               "unpinning does not edit sound");
        QTest::mouseClick(rackControl(comp, "rack.editor"), Qt::LeftButton);
        settle(150);
        QWidget *editor{};
        for (auto *candidate : QApplication::topLevelWidgets())
            if (candidate->size() == QSize(770, 665) && candidate->isVisible())
                editor = candidate;
        expect(editor && QTest::qWaitForWindowExposed(editor), "native standalone editor");
        const auto old = dial(comp, all)->value();
        const QPoint center(454, 288);
        QTest::mousePress(editor, Qt::LeftButton, {}, center);
        QTest::mouseMove(editor, center - QPoint(0, 10), 50);
        QTest::mouseRelease(editor, Qt::LeftButton, {}, center - QPoint(0, 10));
        settle(150);
        expect(model.refresh({all, left, right}) && nearValue(model.find(all)->value, old + 0.05) &&
                   nearValue(dial(comp, all)->value(), old + 0.05) &&
                   nearValue(model.find(left)->value, model.find(right)->value),
               "editor changes converge on the rack and all underlying channel settings");
        expect(host.loadedModuleNodes_.size() == 8 && original == session->wires(),
               "the parameter browser does not create DSP instances or change patching");
        sampleClock.stop();
        report(
            "PASS native controls / per-channel and All / mapping preview / add, restore, rebind, remove / editor feedback");
    }
