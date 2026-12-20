// SPDX-License-Identifier: AGPL-3.0-only
void RackWindow::Impl::placeDeck(Strip &strip)
{
    auto &service = ControlDeck::Service::instance();
    const auto id = strip.device->deckId;
    const auto *entry = service.find(id);
    if (!entry)
        return;
    const auto key = strip.key;
    const auto rect = strip.rect;
    if (auto analysis = service.analysis(id))
    {
        auto *&view = controls[{key, 0, 310}];
        if (!view)
        {
            view = new UI::AudioAnalysisWidget(analysis, q, entry->domain);
            view->setObjectName("rack.analysis");
            view->setProperty("wjn.rackDisplay", true);
            view->setProperty("rack.client", QString::fromStdString(key.device));
            view->setAccessibleName(strip.device->name);
        }
        if (analysis->kind == Common::AnalysisKind::loudness)
            view->setProperty("wjn.inlineLoudness", true);
        place(view, rect.adjusted(12, 46, -12, -10), strip.clip);
        return;
    }
    if (entry->peak)
    {
        strip.input.area.setRight(rect.right() - 16);
        return;
    }
    if (entry->sound)
    {
        strip.output.area.setLeft(rect.center().x() + 8);
        const int left = rect.left() + 14;
        const int available = rect.width() / 2 - 25;
        for (int i = 0; i < 2; ++i)
        {
            auto *&view = controls[{key, 0, 311 + i}];
            if (!view)
            {
                view = new C::TextLabel(q);
                view->setObjectName(i ? "rack.soundStatus" : "rack.soundName");
                usePanelBackground(view);
                view->setProperty("rack.client", QString::fromStdString(key.device));
                view->setFont(style.font(Face::label, i == 0));
            }
            place(view, {left, rect.y() + 45 + 24 * i, available, 23}, strip.clip);
        }
        auto *file =
            action({key, 0, 313}, Icon::file, rackText("rack.soundFile", "Choose audio file"), [this, id] {
                const auto identity = generation;
                const auto path =
                    QFileDialog::getOpenFileName(q, rackText("rack.soundFile", "Choose audio file"));
                if (path.isEmpty() || !session || generation != identity ||
                    generation != session->generation())
                    return;
                auto &service = ControlDeck::Service::instance();
                if (auto *endpoint = service.find(id); endpoint && endpoint->sound)
                {
                    if (endpoint->sound->load(path))
                        service.notify(true);
                    else
                        notify(endpoint->sound->error());
                }
            });
        auto *play = action({key, 0, 314}, Icon::play, rackText("rack.play", "Play"),
                            [id] { ControlDeck::Service::instance().activate(id); });
        auto *stop = action({key, 0, 315}, Icon::stop, rackText("rack.stop", "Stop"), [id] {
            if (auto *endpoint = ControlDeck::Service::instance().find(id); endpoint && endpoint->sound)
                endpoint->sound->stop();
        });
        file->setObjectName("rack.soundFile");
        play->setObjectName("rack.play");
        stop->setObjectName("rack.stop");
        int offset = left;
        for (auto *button : {file, play, stop})
        {
            button->setProperty("rack.client", QString::fromStdString(key.device));
            place(button, {offset, rect.y() + 105, Style::actionSize, Style::actionSize}, strip.clip);
            offset += Style::actionSize + 8;
        }
    }
    else
    {
        auto *&view = controls[{key, 0, 316}];
        if (entry->gainLinear)
        {
            if (!view)
            {
                auto *knob = new C::ConsoleKnob("signal-switch",
                                                {entry->gainMinimum, entry->gainMaximum, 0, 2}, false, q);
                knob->setObjectName("rack.gain");
                knob->setProperty("rack.client", QString::fromStdString(key.device));
                usePanelBackground(knob);
                knob->setUnit("dB");
                knob->setMinimumIsSilence(false);
                knob->setAccessibleName(rackText("rack.gain", "Gain"));
                knob->onChanged([this, id, identity = generation](double db) {
                    if (session && session->generation() == identity &&
                        !ControlDeck::Service::instance().setGain(id, db))
                        notify(rackText("rack.gainRejected", "Gain is outside the current range."));
                });
                view = knob;
            }
            place(view, {rect.center().x() - 41, rect.y() + 65, 82, 64}, strip.clip);
        }
        else
        {
            if (!view)
            {
                auto *toggle = style.powerButton(q);
                toggle->setObjectName("rack.switch");
                toggle->setProperty("rack.client", QString::fromStdString(key.device));
                toggle->setAccessibleName(strip.device->name);
                QObject::connect(toggle, &QToolButton::clicked, q,
                                 [this, key, identity = generation](bool checked) {
                                     if (generation == identity)
                                         switchPower(key, checked);
                                 });
                view = toggle;
            }
            place(view,
                  {rect.center().x() - Style::actionSize / 2, rect.y() + 79, Style::actionSize,
                   Style::actionSize},
                  strip.clip);
        }
        strip.input.area.adjust(0, 0, -47, 0);
        strip.output.area.adjust(47, 0, 0, 0);
    }
    updateDeck(strip);
}

void RackWindow::Impl::updateDeck(const Strip &strip)
{
    const auto *entry = ControlDeck::Service::instance().find(strip.device->deckId);
    if (!entry)
        return;
    auto lookup = [&](int role) -> QWidget * {
        const auto found = controls.find({strip.key, 0, role});
        return found == controls.end() ? nullptr : found->second;
    };
    if (lookup(310))
        return;
    if (entry->sound)
    {
        const auto &sound = *entry->sound;
        const auto path = sound.path();
        const auto name =
            path.isEmpty() ? rackText("rack.noSound", "No audio file selected") : QFileInfo(path).fileName();
        const auto state = sound.loading()   ? rackText("rack.loading", "Loading…")
                           : sound.playing() ? rackText("rack.playing", "Playing")
                           : sound.ready()   ? rackText("rack.ready", "Ready")
                                             : sound.error();
        for (int i = 0; i < 2; ++i)
        {
            auto *label = static_cast<C::TextLabel *>(lookup(311 + i));
            if (!label)
                return;
            const auto text = i ? state : name;
            const auto caption = label->fontMetrics().elidedText(text, Qt::ElideMiddle, label->width());
            if (caption != label->text())
            {
                label->setText(caption);
                label->setToolTip(i ? state : path);
            }
        }
        lookup(314)->setEnabled(sound.ready());
        lookup(315)->setEnabled(sound.playing());
    }
    else if (auto *view = lookup(316))
    {
        if (entry->gainLinear)
        {
            auto *knob = static_cast<C::ConsoleKnob *>(view);
            if (knob->property("rack.minimum") != entry->gainMinimum ||
                knob->property("rack.maximum") != entry->gainMaximum)
            {
                knob->setProperty("rack.minimum", entry->gainMinimum);
                knob->setProperty("rack.maximum", entry->gainMaximum);
                knob->setRange(entry->gainMinimum, entry->gainMaximum);
            }
            if (knob->value() != entry->gainDb)
                knob->setValue(entry->gainDb);
        }
        else
        {
            auto *toggle = static_cast<C::PowerButton *>(view);
            const QSignalBlocker block(toggle);
            toggle->setChecked(entry->desired);
            const auto state = entry->desired ? rackText("rack.on", "On") : rackText("rack.off", "Off");
            if (toggle->accessibleDescription() != state)
            {
                toggle->setAccessibleDescription(state);
                toggle->setToolTip(strip.device->name + "  /  " + state);
            }
        }
    }
}
