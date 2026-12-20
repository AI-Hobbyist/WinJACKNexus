// SPDX-License-Identifier: AGPL-3.0-only
    void sharedFinish()
    {
        namespace C = UI::Controls;
        using View = UI::ApplicationSettings::RackAppearance;
        using Mode = C::Appearance;
        using Meter = C::MeterDisplay;
        auto &settings = UI::ApplicationSettings::instance();
        expect(settings.rackAppearance() == View::hardware, "hardware rack default");
        prepare();
        const auto routes = session->wires();
        const auto instances = host.loadedModuleNodes_.size();
        const auto context = root->sceneContext().id;
        const auto out = endpoint(root, port(root, split, true, 2));
        const auto originalPoint = center(out);
        auto *rocker = rack->findChild<QToolButton *>("rack.rocker");
        expect(rocker && rocker->isVisible() && rocker->property("rack.milliamps").isValid(),
               "hardware rear contains real load displays");
        expect(C::appearance(rocker) == Mode::hardware && C::meterDisplay(rack) == Meter::segmented,
               "hardware inherited by child controls and meters");
        const auto hardware = capture(rack, "89-hardware-rear");
        settings.setRackAppearance(View::digital);
        settle(160);
        const auto flat = capture(rack, "90-digital-rear");
        expect(C::appearance(rack) == Mode::digital && C::meterDisplay(rack) == Meter::continuous &&
                   rack->findChildren<QToolButton *>("rack.rocker").isEmpty(),
               "digital switches remove rocker widgets");
        expect(center(out) == originalPoint && session->wires() == routes &&
                   instances == host.loadedModuleNodes_.size(),
               "switching finish preserves jacks, routes and instances");
        QToolButton *power = nullptr;
        for (auto *item : rack->findChildren<QToolButton *>("rack.rearPower"))
            if (item->isVisible() &&
                item->property("rack.client").toString() == QString::fromStdString(split))
                power = item;
        expect(power && dynamic_cast<C::PowerButton *>(power) && power->isChecked() &&
                   !power->property("rack.milliamps").isValid(),
               "flat rear uses the public power icon only");
        const auto compare = [&](const QRect &area) {
            const auto dpr = rack->devicePixelRatioF();
            const QRect physical(area.topLeft() * dpr, area.size() * dpr);
            return hardware.copy(physical) != flat.copy(physical);
        };
        expect(compare({395, 100, 200, 34}) && compare({16, 105, 25, 170}) &&
                   compare(QRect(originalPoint - QPoint(10, 10), QSize(20, 38))),
               "supply, mounting rail and plugs change in the actual window");
        QTest::mouseClick(power, Qt::LeftButton);
        settle(90);
        rack->setRear(false);
        settle();
        expect(!static_cast<QToolButton *>(rackControl(split, "rack.branch.1"))->isChecked() &&
                   !static_cast<QToolButton *>(rackControl(split, "rack.branch.2"))->isChecked(),
               "digital rear power switched both real branches");
        QTest::mouseClick(rackControl(split, "rack.branch.1"), Qt::LeftButton);
        settle(120);
        expect(C::appearance(rackControl(split, "rack.branch.1")) == Mode::digital,
               "front controls inherit global digital selection");
        capture(rack, "91-digital-front");
        rack->setRear(true);
        settle();
        exerciseWires();
        sampleClock.stop();
        expect(session->device(context, split) != nullptr, "signal splitter retained");

        class MeterView final : public QWidget
        {
          public:
            using QWidget::QWidget;
            void paintEvent(QPaintEvent *) override
            {
                QPainter p(this);
                C::MeterStyle style;
                style.minimumDb = -60;
                style.maximumDb = 12;
                C::drawMeter(p, {8, 8, 260, 18}, 2.0, 4.0, style);
                style.fillOriginDb = 0.0;
                C::drawMeter(p, {8, 34, 260, 18}, -21.0, std::nullopt, style);
                style.vertical = true;
                style.fillOriginDb.reset();
                C::drawMeter(p, {279, 8, 16, 88}, -9.0, -4.0, style);
                C::drawKnob(p, {34, 84}, 0.68, 20, C::paletteFor(*this));
                C::drawPanKnob(p, {99, 84}, -0.3, 20, C::paletteFor(*this));
                C::drawToggle(p, {142, 73, 42, 22}, true, palette().highlight().color(),
                              palette().mid().color());
                C::drawSlider(p, {204, 80, 58, 8}, 0.4, false, C::paletteFor(*this));
                const auto initial = C::PaintAppearance::appearanceFor(p);
                {
                    C::PaintAppearance override(p, Mode::digital, Meter::segmented);
                    expect(C::PaintAppearance::appearanceFor(p) == Mode::digital &&
                               C::PaintAppearance::meterDisplayFor(p) == Meter::segmented,
                           "local painter overrides");
                }
                expect(C::PaintAppearance::appearanceFor(p) == initial, "painter style restored");
            }
        };

        QWidget gallery;
        gallery.setWindowTitle(QStringLiteral("WinJACKNexus"));
        gallery.resize(1048, 330);
        gallery.move(rack->screen()->availableGeometry().topLeft() + QPoint(86, 90));
        const auto row = [&](int x, const QString &title) {
            auto *panel = new C::GroupPanel(title, &gallery);
            panel->setGeometry(x, 12, 332, 302);
            auto *meter = new MeterView(panel);
            meter->setGeometry(12, 32, 306, 108);
            auto *button = new C::ActionButton("AUX 1", panel);
            button->setGeometry(20, 152, 86, 30);
            auto *toggle = new C::ToggleField("MIDI", panel);
            toggle->setGeometry(121, 152, 88, 30);
            toggle->setChecked(true);
            auto *choice = new C::ChoiceField(panel);
            choice->addItem("1 / 2");
            choice->setGeometry(216, 152, 88, 30);
            auto *gain = new C::DecimalField(panel);
            gain->setRange(-60.0, 12.0);
            gain->setValue(-7.5);
            gain->setSuffix(" dB");
            gain->setGeometry(20, 195, 112, 30);
            auto *slider = new C::RangeSlider(Qt::Horizontal, panel);
            slider->setValue(62);
            slider->setGeometry(148, 195, 156, 30);
            auto *progress = new C::ProgressField(panel);
            progress->setValue(73);
            progress->setGeometry(20, 242, 284, 25);
            return meter;
        };
        auto *plain = row(12, QStringLiteral("默认"));
        auto *digital = row(358, QStringLiteral("数字扁平"));
        auto *physical = row(704, QStringLiteral("拟物"));
        C::setAppearance(digital->parentWidget(), Mode::digital);
        C::setAppearance(physical->parentWidget(), Mode::hardware);
        expect(C::appearance(plain) == Mode::digital && C::meterDisplay(plain) == Meter::continuous &&
                   C::meterDisplay(physical) == Meter::segmented && C::appearance(physical) == Mode::hardware,
               "unconfigured controls stay digital, only explicit subtree opts in");
        gallery.show();
        gallery.raise();
        gallery.activateWindow();
        expect(QTest::qWaitForWindowExposed(&gallery), "shared control comparison exposed");
        const auto image = capture(&gallery, "92-shared-controls");
        const auto crop = [&](const QImage &shot, QWidget *widget) {
            const auto scale = gallery.devicePixelRatioF();
            return shot.copy(QRect(widget->mapTo(&gallery, QPoint()) * scale, widget->size() * scale));
        };
        const auto original = crop(image, plain);
        const auto lit = crop(image, physical);
        expect(original == crop(image, digital) && original != lit,
               "default and explicit digital render identically, hardware is distinct");
        const auto countGaps = [](const QImage &pixels) {
            int runs = 0;
            for (int x = 12; x < 160; ++x)
                runs += pixels.pixelColor(x, 16) != pixels.pixelColor(x - 1, 16);
            return runs;
        };
        expect(countGaps(lit) > 40 && countGaps(original) < 5,
               "visible segmented LED lenses and continuous default");
        C::setMeterDisplay(physical, Meter::continuous);
        C::setMeterDisplay(digital, Meter::segmented);
        const auto overrides = capture(&gallery, "93-meter-overrides");
        expect(countGaps(crop(overrides, digital)) > 40 && countGaps(crop(overrides, physical)) < 5 &&
                   C::appearance(physical) == Mode::hardware,
               "independent per-widget meter override");
        C::setMeterDisplay(physical, Meter::inherit);
        C::setAppearance(physical, Mode::digital);
        expect(C::appearance(physical) == Mode::digital && C::meterDisplay(physical) == Meter::continuous,
               "explicit child opts out of inherited hardware");
        C::setAppearance(physical, Mode::inherit);
        QString error;
        auto *core = UI::ThemeManager::installedThemeCore();
        expect(core && core->setOverride("--wjn-theme-controls-led-length", "7px", {}, &error) &&
                   core->setOverride("--wjn-theme-controls-dial-face", "#94412a", {}, &error),
               "custom finish tokens accepted");
        gallery.update();
        const auto modified = capture(&gallery, "94-controls-modified");
        const auto variant = crop(modified, physical);
        expect(countGaps(variant) < countGaps(lit) &&
                   variant.copy(16, 65, 36, 36) != lit.copy(16, 65, 36, 36) &&
                   crop(modified, plain) == original,
               "live token changes affect the opt-in dial and LED only");
        report("PASS digital and physical controls, hardware defaults, inheritance and live style changes");
    }
