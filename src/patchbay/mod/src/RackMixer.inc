// SPDX-License-Identifier: AGPL-3.0-only
void RackWindow::Impl::setMixer(const Key &key, int index, const QString &field, const QJsonValue &value)
{
    if (!session || !session->request || generation != session->generation())
        return;
    auto result = session->request(key.context, key.device,
                                   {{"op", "mix.set"}, {"index", index}, {"field", field}, {"value", value}});
    if (!result.value("ok").toBool())
        notify(rackText("rack.mixerRejected", "Mixer setting could not be applied."));
}

void RackWindow::Impl::placeMixer(Strip &strip)
{
    if (!session->request)
        return;
    const auto key = strip.key;
    auto channels =
        session->request(key.context, key.device, {{"op", "mix.read"}}).value("channels").toArray();
    const int total = int(channels.size());
    if (!total)
        return;
    const int visible = std::min(strip.input.range.count, total - strip.input.range.first);
    if (visible <= 0)
        return;
    const int pitch = (strip.rect.width() - 16) / visible;
    for (int j = 0; j < visible; ++j)
    {
        const int i = strip.input.range.first + j;
        const auto channel = channels.at(i).toObject();
        const int center = strip.rect.left() + 8 + pitch * j + pitch / 2;
        const int top = strip.rect.top() + 42;
        const auto role = channel.value("role").toString();
        const QString prefix = "rack.mix." + QString::number(i) + ".";
        const int base = 200 + i * 4;
        auto *&name = controls[{key, 0, base}];
        if (!name)
        {
            auto *caption = new C::TextLabel(q);
            usePanelBackground(caption);
            caption->setAlignment(Qt::AlignCenter);
            caption->setFont(style.font(Face::label, true));
            name = caption;
        }
        place(name, {center - pitch / 2 + 3, top, pitch - 6, 22}, strip.clip);
        auto *&fader = controls[{key, 0, base + 1}];
        if (!fader)
        {
            auto *slider = new C::ConsoleFader("module-winjacknexus-classic-mixer", role,
                                               channel.value("stereo").toBool() ? 2 : 1, q);
            slider->setObjectName(prefix + "fader");
            slider->setProperty("rack.client", QString::fromStdString(key.device));
            slider->setProperty("wjn.hideMeterScale", true);
            slider->setMinimumWidth(96);
            usePanelBackground(slider);
            slider->onChanged([this, key, i, identity = generation](double value) {
                if (identity == generation)
                    setMixer(key, i, "fader", value);
            });
            fader = slider;
        }
        place(fader, {center - 48, top + 22, 96, 196}, strip.clip);
        for (int b = 0; b < 2; ++b)
        {
            const QString field = b ? "solo" : "mute";
            if (!channel.contains(field))
                continue;
            auto *&control = controls[{key, 0, base + 2 + b}];
            if (!control)
            {
                auto *button = new C::ActionButton(b ? "S" : "M", q);
                button->setCheckable(true);
                button->setObjectName(prefix + field);
                button->setProperty("rack.client", QString::fromStdString(key.device));
                style.apply(button);
                button->setToolTip(b ? rackText("rack.solo", "Solo") : rackText("rack.mute", "Mute"));
                QObject::connect(button, &QPushButton::clicked, q,
                                 [this, key, i, field, identity = generation](bool on) {
                                     if (identity == generation)
                                         setMixer(key, i, field, on);
                                 });
                control = button;
            }
            const int left = channel.contains("solo") ? (b ? 3 : -49) : -23;
            place(control, {center + left, top + 223, 46, 28}, strip.clip);
        }
    }
    updateMixer(strip, 0);
}

void RackWindow::Impl::updateMixer(const Strip &strip, double elapsed)
{
    if (!session->request || !strip.input.range.count)
        return;
    const auto key = strip.key;
    auto channels =
        session->request(key.context, key.device, {{"op", "mix.read"}}).value("channels").toArray();
    for (int j = 0; j < strip.input.range.count; ++j)
    {
        const int index = strip.input.range.first + j;
        if (index >= channels.size())
            return;
        const auto channel = channels.at(index).toObject();
        auto control = [&](int role) {
            const auto it = controls.find({key, 0, 200 + index * 4 + role});
            return it == controls.end() ? nullptr : it->second;
        };
        auto *name = static_cast<C::TextLabel *>(control(0));
        auto *fader = static_cast<C::ConsoleFader *>(control(1));
        if (!name || !fader)
            continue;
        auto title = channel.value("name").toString();
        const auto role = channel.value("role").toString();
        if (role == "master")
            title = rackText("rack.master", "Master");
        else if (role == "monitor")
            title = rackText("rack.monitor", "Monitor");
        else if (title.startsWith("Mono ") || title.startsWith("Stereo "))
        {
            bool numeric = false;
            title.section(' ', 1).toInt(&numeric);
            if (numeric)
                title = C::SplitterPanel::mode(channel.value("stereo").toBool() ? 2 : 1) + " " +
                        title.section(' ', 1);
        }
        if (name->toolTip() != title)
        {
            name->setToolTip(title);
            name->setText(name->fontMetrics().elidedText(title, Qt::ElideRight, name->width()));
            fader->setAccessibleName(title + " / " + rackText("rack.fader", "Fader"));
        }
        const auto db = channel.value("fader").toDouble();
        if (db != fader->value())
            fader->setValue(db);
        fader->setLevels({float(channel.value("l").toDouble()), float(channel.value("r").toDouble())},
                         elapsed, 1);
        for (int b = 0; b < 2; ++b)
            if (auto *button = static_cast<C::ActionButton *>(control(2 + b)))
            {
                const QSignalBlocker block(button);
                button->setChecked(channel.value(b ? "solo" : "mute").toBool());
                button->setAccessibleName(title + " / " + button->toolTip());
            }
    }
}
