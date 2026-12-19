// SPDX-License-Identifier: AGPL-3.0-only
bool RackWindow::Impl::setSplitter(const Key &key, const Common::SplitterConfig &next)
{
    if (!session || !session->request || generation != session->generation())
        return false;
    const auto result = session->request(key.context, key.device,
                                         {{"op", "set"}, {"config", Common::splitterSettings(next)}});
    if (!result.value("ok").toBool())
    {
        QStringList details;
        for (const auto &failure : result.value("failed").toArray())
            details.append(failure.toString());
        notify(rackText("rack.splitRejected", "Could not change the splitter.") + " " + details.join(" / "));
        return false;
    }
    splitters[key] = next;
    q->update();
    return true;
}

void RackWindow::Impl::configureSplitter(const Key &key)
{
    const auto found = splitters.find(key);
    if (found == splitters.end())
        return;
    const auto identity = generation;
    const auto before = found->second;
    auto edges = [this, identity, key](uint32_t id) {
        QStringList peers;
        if (session && session->generation() == identity && session->request)
        {
            const auto links = session->request(key.context, key.device, {{"op", "links"}, {"id", int(id)}})
                                   .value("peers")
                                   .toArray();
            for (const auto &peer : links)
                peers.append(peer.toString());
        }
        return peers;
    };
    auto next = C::SplitterPanel::configure(q, before, edges);
    if (next && generation == identity && splitters.contains(key) && splitters.at(key) == before)
        setSplitter(key, *next);
}

void RackWindow::Impl::placeSplitter(Strip &strip)
{
    if (!session->request)
        return;
    const auto key = strip.key;
    const auto found = splitters.find(key);
    if (found == splitters.end())
        return;
    const auto *config = &found->second;
    const int channels = config->channels;
    const auto &range = config->sum ? strip.input.range : strip.output.range;
    const int first = range.first / channels;
    const int visible = range.count / channels;
    const int aggregate = strip.segment ? 0 : 1;
    const int widthAvailable = strip.rect.width() - 16;
    const int bottom = strip.rect.bottom() - 7;
    const int columnWidth = widthAvailable / std::max(1, visible + aggregate);
    const int groupWidth = rear ? std::min(columnWidth, std::max(86, channels * 44 + 24)) : columnWidth;
    auto group = [&](int index) {
        const int left = strip.rect.x() + 8 + int(strip.groups.size()) * groupWidth;
        const QRect rect(left, strip.rect.y() + 46, groupWidth, bottom - strip.rect.y() - 45);
        strip.groups.push_back({index, rect});
        if (rear || index < 0)
            return;
        const auto &branch = config->groups[index];
        QWidget *&control = controls[{key, 0, 100 + index}];
        if (!control)
        {
            control = C::SplitterPanel::groupSwitch(
                q, style, branch, [this, key, index, id = branch.id, identity = generation](bool checked) {
                    const auto found = splitters.find(key);
                    if (generation != identity || found == splitters.end() ||
                        index >= int(found->second.groups.size()))
                        return false;
                    auto next = found->second;
                    if (next.groups[index].id != id)
                        return false;
                    next.groups[index].enabled = checked;
                    if (!setSplitter(key, next))
                        return false;
                    playPowerSound(checked);
                    return true;
                });
        }
        control->setProperty("rack.client", QString::fromStdString(key.device));
        static_cast<C::IconActionButton *>(control)->setChecked(branch.enabled);
        place(control,
              QRect(rect.center().x() - 38, rect.bottom() - Style::actionSize + 1, 78, Style::actionSize),
              strip.clip);
    };
    if (aggregate && !config->sum)
        group(-1);
    for (int j = 0; j < visible; ++j)
    {
        group(first + j);
    }
    if (aggregate && config->sum)
        group(-1);
}

void RackWindow::Impl::paintSplitter(QPainter &p, const Strip &strip)
{
    auto it = splitters.find(strip.key);
    if (it == splitters.end())
        return;
    const auto &config = it->second;
    const auto r = strip.rect;
    const auto color = config.sum ? style.amber : style.accent;
    if (!strip.segment && r.width() > 520)
    {
        const auto mode = config.midi ? QStringLiteral("MIDI") : C::SplitterPanel::mode(config.channels);
        const auto info = QStringLiteral("%1 IN   /   %2 OUT     %3  ·  %4")
                              .arg(config.inputs())
                              .arg(config.outputs())
                              .arg(mode)
                              .arg(config.groups.size());
        label(p, QRect(r.right() - 372, r.top(), 205, 40), info, color, Face::readout);
    }
    for (const auto &group : strip.groups)
    {
        const bool bus = group.index < 0;
        const bool output = bus ? config.sum : !config.sum;
        const auto &bank = output ? strip.output : strip.input;
        const int offset = bus ? 0 : group.index * config.channels;
        const auto rect = group.area;
        const bool enabled = bus || config.groups[group.index].enabled;
        if (&group != &strip.groups.front())
            p.fillRect(rect.x(), rect.y() + 7, 1, rect.height() - 14, style.border);
        if (bus)
        {
            const auto name = output ? rackText("rack.busOut", "Aggregate output")
                                     : rackText("rack.busIn", "Aggregate input");
            label(p,
                  QRect(rect.left() + 4, rect.bottom() - Style::actionSize + 1, rect.width() - 8,
                        Style::actionSize),
                  name, enabled ? color : style.muted, Face::label, Qt::AlignCenter, true);
        }
        QString peer = output ? QStringLiteral("OUT") : QStringLiteral("IN");
        if (!enabled)
            peer = rackText("rack.muted", "Muted");
        else if (!bus && offset < int(bank.ports.size()))
        {
            const auto &key = bank.ports[offset]->key;
            if (const auto *edge = session->connection(key))
            {
                const auto &other = output ? edge->target : edge->source;
                peer = session->describe(other).section(" / ", -2, -2);
            }
        }
        const auto meters = rect.adjusted(5, 0, -5, -Style::actionSize - 4);
        if (offset + config.channels > int(bank.ports.size()))
            continue;
        const auto channels = std::span(bank.ports).subspan(offset, config.channels);
        const auto *sample = session->reading(strip.key.context, channels.front()->meterPort, channels);
        if (config.midi)
        {
            label(p, QRect(meters.x(), meters.y(), meters.width(), 16), peer,
                  enabled ? style.muted : style.amber, Face::readout, Qt::AlignCenter, true);
            C::drawMarker(p, meters.adjusted(0, 16, 0, 0).center(), 8,
                          sample && sample->active ? style.cableMidi : style.blank,
                          sample ? style.cableMidi : style.muted);
        }
        else
            C::SplitterPanel::drawChannel(p, style, meters, peer, sample ? &sample->meter : nullptr, true);
    }
}
