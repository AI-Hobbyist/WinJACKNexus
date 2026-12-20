// SPDX-License-Identifier: AGPL-3.0-only
namespace
{
ControlDeck::Endpoint *deckSwitch(const Device &device)
{
    if (device.deckId.isEmpty())
        return nullptr;
    auto &deck = ControlDeck::Service::instance();
    auto *entry = deck.find(device.deckId);
    if (!entry || entry->peak || entry->sound || entry->gainLinear || deck.analysis(device.deckId))
        return nullptr;
    return entry;
}
}

const Parameter *RackWindow::Impl::bypass(const Key &key) const
{
    const auto model = models.find(key);
    return model == models.end() ? nullptr : model->second.powerParameter();
}

bool RackWindow::Impl::powered(const Strip &strip) const
{
    const auto &device = *strip.device;
    if (!device.online)
        return false;
    if (device.splitter)
    {
        const auto splitter = splitters.find(strip.key);
        return splitter != splitters.end() && splitter->second.enabledMask() != 0;
    }
    if (const auto *switchNode = deckSwitch(device))
        return switchNode->desired;
    if (const auto *power = bypass(strip.key))
        return power->value < 0.5;
    return !device.layout.muted;
}

void RackWindow::Impl::switchPower(const Key &key, bool on)
{
    if (!session || session->generation() != generation)
        return;
    const auto *device = session->device(key.context, key.device);
    if (!device || !device->online)
        return;
    if (device->splitter)
    {
        const auto found = splitters.find(key);
        if (found == splitters.end())
            return;
        auto config = found->second;
        for (auto &branch : config.groups)
            branch.enabled = on;
        if (!setSplitter(key, config))
            return;
    }
    else if (const auto *entry = deckSwitch(*device))
    {
        if (!ControlDeck::Service::instance().setEnabled({entry->id}, on))
        {
            notify(rackText("rack.switchRejected", "The switch group rejected this change."));
            return;
        }
    }
    else if (const auto *power = bypass(key))
    {
        if (!setParameter(key, power->id, on ? 0.0 : 1.0))
            return;
    }
    else if (!session->setMuted(key.context, key.device, !on))
    {
        notify(rackText("rack.powerRejected", "Could not change device power."));
        return;
    }
    playPowerSound(on);
    q->update();
}

void RackWindow::Impl::placePower(const Strip &strip, int right, int top)
{
    const auto &device = *strip.device;
    // Branch buttons and the existing signal switch already own their front controls.
    if (!rear && (device.splitter || deckSwitch(device)))
        return;
    const auto key = strip.key;
    const auto *parameter = bypass(key);
    auto *&view = controls[{key, 0, rear ? rearPowerRole : frontPowerRole}];
    if (!view)
    {
        auto *button = rear && physical ? style.rockerButton(q) : style.powerButton(q);
        view = button;
        button->setObjectName(rear             ? (physical ? "rack.rocker" : "rack.rearPower")
                              : strip.plugin() ? "rack.effectPower"
                                               : "rack.devicePower");
        button->setProperty("rack.context", QString::fromStdString(key.context));
        button->setProperty("rack.client", QString::fromStdString(key.device));
        const auto action = device.splitter ? rackText("rack.powerAll", "Switch all branches")
                            : !parameter && !deckSwitch(device)
                                ? rackText("rack.powerMute", "Mute or restore the device signal")
                                : rackText("rack.power", "Power");
        button->setAccessibleName(device.name + " · " + action);
        if (parameter)
            button->setProperty("rack.parameter", parameter->id);
        QObject::connect(button, &QToolButton::clicked, q, [this, key, identity = generation](bool on) {
            if (generation == identity)
                switchPower(key, on);
        });
    }
    auto *button = static_cast<C::IconActionButton *>(view);
    button->setEnabled(device.online && (!device.splitter || splitters.contains(key)) &&
                       (!parameter || models.at(key).available));
    if (parameter)
        displayParameter(button, *parameter);
    else
    {
        button->setChecked(powered(strip));
        button->setToolTip(button->accessibleName());
    }
    const int size = Style::actionSize;
    const QRect area =
        rear && physical ? QRect(right - 54, top - 1, 54, 32) : QRect(right - size, top, size, size);
    place(button, area, strip.clip);
}

void RackWindow::Impl::updateSupply(const Strip &strip)
{
    const auto found = controls.find({strip.key, 0, rearPowerRole});
    if (found == controls.end())
        return;
    auto *button = static_cast<C::IconActionButton *>(found->second);
    const bool enabled = powered(strip) && button->isEnabled();
    button->setChecked(enabled);
    if (!physical)
        return;
    QString worker;
    if (strip.device->plugin == "mod_vst_host")
        if (const auto model = models.find(strip.key); model != models.end() && model->second.available)
            worker = model->second.generation;
    const int milliamps = enabled ? session->estimatedCurrent(strip.key.context, *strip.device, worker) : 0;
    if (button->property("rack.milliamps").toInt() != milliamps ||
        !button->property("rack.milliamps").isValid())
    {
        button->setProperty("rack.milliamps", milliamps);
        const auto state = enabled ? rackText("rack.on", "On") : rackText("rack.off", "Off");
        button->setAccessibleDescription(state + " · " +
                                         rackText("rack.powerRating", "Estimated load at 12 V DC") + "   " +
                                         supplyCaption(milliamps));
    }
}

QString RackWindow::Impl::supplyCaption(int milliamps)
{
    return QStringLiteral("%1 mA   %2 W").arg(milliamps).arg(0.012 * milliamps, 0, 'f', 2);
}

int RackWindow::Impl::paintSupply(QPainter &p, const Strip &strip)
{
    const auto found = controls.find({strip.key, 0, rearPowerRole});
    if (strip.segment || found == controls.end())
        return strip.rect.right() - (strip.segment ? 14 : 52);
    const auto &button = *found->second;
    const auto position = button.geometry();
    if (!physical)
        return position.left() - 8;
    const int milliamps = button.property("rack.milliamps").toInt();
    const auto metrics = QFontMetrics(style.font(Face::readout));
    const int plateWidth = std::max(110, metrics.horizontalAdvance(supplyCaption(888)) + 14);
    const QRect plate(position.left() - plateWidth - 4, position.top(), plateWidth, 32);
    box(p, plate, style.plate, style.plateEdge);
    const auto top = QStringLiteral("DC 12 V   ") + rackText("rack.estimated", "Est.");
    label(p, plate.adjusted(3, 1, -3, -16), top, style.plateLabel, Face::readout, Qt::AlignCenter);
    label(p, plate.adjusted(3, 15, -3, -1), supplyCaption(milliamps), style.plateInk, Face::readout,
          Qt::AlignCenter);
    style.drawDcPlug(p, {qreal(strip.rect.right() - Style::dcWidth + 15), position.top() + 16.0});
    return plate.left() - 8;
}
