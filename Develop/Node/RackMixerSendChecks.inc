// SPDX-License-Identifier: AGPL-3.0-only
    void mixerSends()
    {
        using namespace WinJACKNexus::Common;
        DigitalMixerState model;
        const auto input = model.inputs().empty() ? model.add(MixerStripKind::input, MixerLayout::stereo)
                                                  : model.inputs().front().id;
        const auto auxId = model.add(MixerStripKind::aux, MixerLayout::stereo);
        const auto subId = model.add(MixerStripKind::subMix, MixerLayout::stereo);
        expect(input && auxId && subId, "digital mixer has input, AUX and Submix");
        model.add(MixerStripKind::aux, MixerLayout::mono);
        model.add(MixerStripKind::subMix, MixerLayout::stereo);
        auto *channel = model.strip(input);
        channel->auxSendsEnabled = false;
        channel->fxChainEnabled = true;
        channel->effects.push_back({"compressor", true});
        int edits{};
        UI::MixerWindow mixer(&model, [&](const DigitalMixerState &next, QString *) {
            model = next;
            ++edits;
            return true;
        });
        auto *detail = mixer.openView(UI::MixerWindow::View::channelDetails);
        expect(detail && QTest::qWaitForWindowExposed(detail), "real channel details window");
        detail->resize(
            QSize(1770, 948).boundedTo(detail->screen()->availableGeometry().size() - QSize(44, 76)));
        detail->move(detail->screen()->availableGeometry().center() - detail->rect().center());
        auto page = [&](const QString &name) {
            auto *tab = detail->findChild<QPushButton *>("selTab" + name);
            expect(tab && tab->isVisible() && tab->isEnabled(), "details tab");
            QTest::mouseClick(tab, Qt::LeftButton);
            settle(140);
        };
        auto routes = [&]() -> UI::AuxSettingsWindow * {
            for (auto *widget : detail->findChildren<QWidget *>())
                if (auto *view = dynamic_cast<UI::AuxSettingsWindow *>(widget); view && view->isVisible())
                    return view;
            expect(false, "routing page visible");
            return nullptr;
        };
        const auto click = [&](int x, int y) {
            auto *surface = routes();
            const qreal scale = std::min(surface->width() / 1360., surface->height() / 813.);
            const QPointF start((surface->width() - 1360 * scale) / 2, (surface->height() - 813 * scale) / 2);
            QTest::mouseClick(surface, Qt::LeftButton, {}, (start + QPointF(x, y) * scale).toPoint());
            settle();
        };
        const auto send = [&](uint64_t id) {
            for (const auto &entry : model.strip(input)->sends)
                if (entry.targetId == id)
                    return entry;
            return MixerAuxSend{};
        };
        page("AUX");
        expect(!routes()->chainEnabled(), "AUX starts disabled");
        click(222, 31);
        expect(routes()->chainEnabled() && model.strip(input)->auxSendsEnabled, "master enables AUX sends");
        const auto first = model.auxiliaries().front().id;
        const auto before = send(first);
        click(48, 98);
        const auto after = send(first);
        expect(after.targetId && after.enabled != before.enabled, "AUX power controls its send");
        if (!after.enabled)
            click(48, 98);
        expect(!send(model.auxiliaries().back().id).enabled, "second AUX remains off");
        capture(detail, "24-mixer-aux");
        page("Sub Mix");
        const auto sub = model.subMixes().front().id;
        const auto prior = send(sub);
        click(48, 98);
        expect(send(sub).targetId && send(sub).enabled != prior.enabled && send(first).enabled &&
                   !send(sub).preFader,
               "Submix toggles a post-fader send independently");
        expect(!send(model.subMixes().back().id).enabled, "second Submix remains off");
        capture(detail, "25-mixer-submix");
        page("FX");
        auto *master = detail->findChild<UI::Controls::PowerButton *>("fxChainToggle");
        auto *effect = detail->findChild<UI::Controls::PowerButton *>("fxModulePower");
        expect(master && master->isVisible() && master->isChecked() && effect && effect->isVisible() &&
                   effect->isEnabled() && effect->isChecked(),
               "chain and module use shared power controls");
        const auto on = effect->icon().cacheKey();
        QTest::keyClick(master, Qt::Key_Space);
        expect(!model.strip(input)->fxChainEnabled && !effect->isEnabled() && !effect->isChecked() &&
                   effect->icon().cacheKey() != on,
               "blocked module signals still update the power icon");
        QTest::mouseClick(master, Qt::LeftButton);
        expect(effect->isEnabled() && effect->isChecked() && effect->icon().cacheKey() == on,
               "restoring chain restores the saved module state");
        QTest::mouseClick(effect, Qt::LeftButton);
        expect(!model.strip(input)->effects.front().enabled && model.strip(input)->fxChainEnabled,
               "module power preserves the enabled chain");
        capture(detail, "26-mixer-fx");
        report(QString("PASS digital mixer AUX, Submix and FX power, committed edits=%1").arg(edits));
    }
