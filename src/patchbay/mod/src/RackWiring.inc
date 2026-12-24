// SPDX-License-Identifier: AGPL-3.0-only
bool RackWindow::reveal(const Endpoint &endpoint)
{
    setRear(true);
    d->synchronize();
    const auto key = d->resolveJack(endpoint);
    auto found = d->jacks.find(key);
    if (found == d->jacks.end())
        return false;
    const auto jack = found->second;
    d->select(jack.owner.context);
    const int x = d->x(jack.column);
    if (x < 0 || x + d->width > width())
        d->horizontal->setValue(d->columns[jack.column].offset);
    found = d->jacks.find(key);
    if (found == d->jacks.end())
        return false;
    if (!found->second.visible)
    {
        const auto &column = d->columns.at(jack.column);
        auto *bar = column.vertical;
        const int target = column.content.center().y();
        bar->setValue(bar->value() + found->second.center.y() - target);
    }
    d->rebuildWires();
    update();
    return socketCenter(key).has_value();
}

void RackWindow::Impl::focusSocket(const Endpoint &endpoint)
{
    const auto key = endpoint;
    if (!q->reveal(key))
        return;
    q->setFocus(Qt::OtherFocusReason);
    focused = key;
    selected.reset();
    const auto text = explain(key);
    q->setAccessibleDescription(text);
    notify(text);
    if (drag && drag->keyboard)
    {
        pointer = jacks.at(key).center;
        updatePreview();
    }
}

void RackWindow::Impl::cancel()
{
    if (moving && QWidget::mouseGrabber() == q)
        q->releaseMouse();
    moving.reset();
    moveIndex = -1;
    insertion = {};
    drag.reset();
    panDistance = 0;
    over.reset();
    hot.reset();
    draggingPin.reset();
    endGesture();
    q->unsetCursor();
    geometryChanged = true;
    q->update();
}

std::optional<Endpoint> RackWindow::Impl::atSocket(QPoint pos, bool includeCaption) const
{
    if (!rear || !viewport().contains(pos))
        return {};
    if (std::any_of(markers.begin(), markers.end(),
                    [pos](const auto &marker) { return marker.rect.contains(pos); }))
        return {};
    double nearest = std::max(style.socketRadius + 2.0, style.hitWidth / 2.0);
    std::optional<Endpoint> result;
    for (const auto &[key, jack] : jacks)
    {
        if (!jack.visible || !jack.viewport.contains(pos))
            continue;
        if (includeCaption && jack.hasCaption && jack.captionRect().contains(pos))
            return key;
        const auto distance = QLineF(pos, jack.center).length();
        if (distance <= nearest)
        {
            nearest = distance;
            result = key;
        }
    }
    if (result)
        return result;
    // The flexible sleeve, not just the circular head, can be grabbed.
    for (const auto &[id, lead] : leads)
    {
        if (!lead.visible)
            continue;
        for (bool source : {true, false})
        {
            const auto &end = source ? lead.from : lead.to;
            if (!end.plugged)
                continue;
            const auto v = QPointF(pos) - end.center;
            const auto projection = QPointF::dotProduct(v, end.direction);
            if (projection >= 0 && projection <= style.bootLength + style.plugRadius * 0.5 &&
                Cable::length(v - end.direction * projection) < style.plugRadius * 0.8)
                return source ? id.first : id.second;
        }
    }
    return {};
}

std::optional<WireId> RackWindow::Impl::atWire(QPoint pos) const
{
    if (!rear || !viewport().contains(pos))
        return {};
    // A wider grab margin must never capture a neighbouring visible wire.
    // Resolve actual overlaps in the same order in which drawWires composites them.
    const QPointF cursor = QPointF(pos) + QPointF(0.5, 0.5);
    const auto body = style.cableWidth * style.cableWidth * 0.25;
    std::optional<WireId> candidate;
    qreal nearest = std::numeric_limits<qreal>::infinity();
    int layer = -1;
    for (const auto &[id, lead] : leads)
    {
        if (!lead.visible)
            continue;
        const qreal distance = lead.cable.hitDistanceSquared(cursor);
        if (!std::isfinite(distance))
            continue;
        const int order = selected == id ? 3 : hot == id ? 2 : lead.cable.moving() ? 1 : 0;
        if (distance <= body ? nearest > body || order >= layer : distance < nearest)
        {
            nearest = distance;
            layer = order;
            candidate = id;
        }
    }
    return candidate;
}

bool RackWindow::Impl::emptySpace(QPoint pos) const
{
    if (!viewport().contains(pos) || q->childAt(pos) || atSocket(pos) || atWire(pos))
        return false;
    for (const auto &marker : markers)
        if (marker.rect.contains(pos))
            return false;
    for (const auto &column : columns)
        if (column.content.adjusted(style.railWidth, 0, -style.railWidth, 0).contains(pos) &&
            pos.y() >= column.occupied)
            return true;
    return false;
}

std::optional<Wire> RackWindow::Impl::pair(const Endpoint &a, const Endpoint &b) const
{
    const auto *port = session->socket(a);
    if (!port || a == b)
        return {};
    const Wire edge = port->output ? Wire{a, b} : Wire{b, a};
    if (!session->canConnect(edge.source, edge.target))
        return {};
    return edge;
}

QString RackWindow::Impl::reject(const Endpoint &a, const Endpoint &b) const
{
    const auto *from = session->socket(a);
    const auto *to = session->socket(b);
    if (!from || !to || !from->online || !to->online)
        return rackText("rack.inactivePort", "Port unavailable");
    if (a.context != b.context)
        return rackText("rack.scope", "Use the matching EXT and internal ports at each cabinet boundary.");
    if (from->output == to->output || from->kind != to->kind)
        return rackText("rack.direction", "Choose an input and output of the same signal type.");
    if (session->connection(a) || session->connection(b))
        return rackText("rack.occupied", "Jack occupied. Disconnect it first or add a splitter.");
    return rackText("rack.feedback", "This route would create feedback or is unavailable.");
}

QString RackWindow::Impl::explain(const Endpoint &key) const
{
    const auto it = jacks.find(key);
    if (it != jacks.end() && it->second.owner.device == "@io")
    {
        if (const auto *exterior = session->boundaryPeer(key))
        {
            const auto *extSocket = session->socket(*exterior);
            auto text = session->describe(*exterior);
            if (extSocket)
            {
                if (!extSocket->portName.isEmpty() && extSocket->portName != extSocket->label)
                    text += "  ·  " + extSocket->portName;
                text += "  ·  " + QString(extSocket->output ? "EXT-OUT" : "EXT-IN");
                text += "  ·  " +
                        (extSocket->kind == Core::PortKind::midi ? QStringLiteral("MIDI ")
                                                                 : rackText("rack.audio", "Audio") + " ") +
                        directionLabel(extSocket->output);
                if (!extSocket->online)
                    text += "  ·  " + rackText("rack.inactivePort", "Port unavailable");
            }
            if (session->conflict(*exterior))
                text += "  ·  " + rackText("rack.conflict",
                                           "Multiple external connections. Choose one cable in the menu.");
            else if (const auto *extWire = session->connection(*exterior))
                text += extWire->source == *exterior ? "  →  " + session->describe(extWire->target)
                                                     : "  ←  " + session->describe(extWire->source);
            if (const auto *inWire = session->connection(key))
                text += "  ·  " + rackText("rack.inside", "Inside rack") +
                        (inWire->source == key ? "  →  " + session->describe(inWire->target)
                                               : "  ←  " + session->describe(inWire->source));
            return text;
        }
    }
    const auto *socket = session->socket(key);
    auto text = session->describe(key);
    if (socket)
    {
        if (!socket->portName.isEmpty() && socket->portName != socket->label)
            text += "  ·  " + socket->portName;
        text += "  ·  " +
                (socket->kind == Core::PortKind::midi ? QStringLiteral("MIDI ")
                                                      : rackText("rack.audio", "Audio") + " ") +
                directionLabel(socket->output);
        if (!socket->online)
            text += "  ·  " + rackText("rack.inactivePort", "Port unavailable");
        if (it != jacks.end() && it->second.muted)
            text += "  ·  " + rackText("rack.muted", "Muted");
    }
    if (session->conflict(key))
        text += "  ·  " +
                rackText("rack.conflict", "Multiple external connections. Choose one cable in the menu.");
    else if (const auto *wire = session->connection(key))
        text += wire->source == key ? "  →  " + session->describe(wire->target)
                                    : "  ←  " + session->describe(wire->source);
    return text;
}

void RackWindow::Impl::submit(const Wire &edge, bool connect)
{
    const auto wire = edge;
    const bool applied = session && session->patch(wire, connect);
    cancel();
    synchronize();
    if (!applied)
        notify(rackText("rack.patchRejected",
                        "The graph rejected the change. Connections have been refreshed."));
    else
    {
        selected = connect ? std::optional(identityOf(wire)) : std::nullopt;
        UI::playRackSound(connect ? UI::RackSound::connectCable : UI::RackSound::disconnectCable);
        notify(connect ? rackText("rack.patched", "Connected") : rackText("rack.unpatched", "Disconnected"));
    }
}

void RackWindow::Impl::history(bool redo)
{
    cancel();
    if (!session || !session->undo(redo))
        notify(rackText("rack.historyUnavailable", "No cable edit can be applied to the current ports."));
    else
    {
        synchronize();
        notify(redo ? rackText("rack.redone", "Cable edit redone")
                    : rackText("rack.undone", "Cable edit undone"));
    }
}

void RackWindow::Impl::rotate(const Endpoint &key, std::optional<int> angle)
{
    const auto it = jacks.find(key);
    if (it == jacks.end() || !session->connection(key))
        return;
    const auto owner = it->second.owner;
    const auto *device = session->device(owner.context, owner.device);
    if (!device)
        return;
    const bool box = !device->childContext.empty();
    const Id targetContext = box ? device->childContext : owner.context;
    const Id targetDevice = box ? Id("@io") : owner.device;
    const auto *storage = box ? session->device(targetContext, targetDevice) : device;
    if (!storage)
        return;
    auto layout = storage->layout;
    const auto id = plugKey(key, owner, box);
    if (angle)
        layout.plugAngles[id] = (*angle % 360 + 360) % 360;
    else
        layout.plugAngles.erase(id);
    session->setLayout(targetContext, targetDevice, layout);
    synchronize();
}

void RackWindow::Impl::updatePreview()
{
    if (!drag || !drag->moved)
        return;
    const auto it = jacks.find(drag->anchor);
    if (it == jacks.end())
    {
        cancel();
        return;
    }
    if (drag->angle)
    {
        drag->angle = plugAngle(pointer - it->second.center);
        geometryChanged = true;
        rebuildWires();
        return;
    }
    over = atSocket(pointer);
    drag->candidate.reset();
    drag->mayDisconnect = false;
    QPointF anchor = it->second.center;
    if (drag->existing)
    {
        const auto id = identityOf(*drag->existing);
        const auto original = leads.find(id);
        if (original == leads.end())
        {
            cancel();
            return;
        }
        const bool pullingSource = drag->anchor == id.first;
        drag->from = pullingSource ? original->second.to : original->second.from;
        drag->mayDisconnect = emptySpace(pointer);
        if (drag->mayDisconnect)
            notify(rackText("rack.releaseDisconnect", "Release to disconnect"));
        else
            notify(
                rackText("rack.keep", "Release on empty cabinet space to disconnect. Esc keeps the cable."));
    }
    else
    {
        if (drag->checkedRevision != revision)
        {
            drag->compatible.clear();
            for (const auto &end : socketOrder)
                if (pair(drag->anchor, end))
                    drag->compatible.insert(end);
            drag->checkedRevision = revision;
        }
        if (over && over != drag->anchor)
        {
            drag->candidate = pair(drag->anchor, *over);
            if (!drag->candidate)
                notify(reject(drag->anchor, *over));
            else
                notify(session->describe(drag->candidate->source) + "  →  " +
                       session->describe(drag->candidate->target));
        }
        else
            notify(rackText("rack.choosePort", "Choose a free compatible jack. Esc cancels."));
        if (!it->second.visible)
        {
            anchor.setX(std::clamp(anchor.x(), 0.0, double(q->width())));
            anchor.setY(std::clamp(anchor.y(), double(top()), double(bottom())));
        }
        drag->from = terminal(drag->anchor, anchor, pointer, it->second.visible);
    }
    const QPointF end = drag->candidate ? QPointF(jacks.at(*over).center) : QPointF(pointer);
    drag->to = terminal(drag->candidate ? *over : Endpoint{}, end, drag->from.center, true);
    drag->preview.attach(drag->from.sleeve, drag->to.sleeve, drag->from.direction, drag->to.direction,
                         it->second.index % 4, style.hitWidth, bottom());
    q->update();
}

void RackWindow::Impl::startMove(const Key &key, QPoint origin)
{
    cancel();
    q->setFocus(Qt::MouseFocusReason);
    moving = key;
    select(key.context);
    moveStart = pointer = origin;
    q->setCursor(Qt::ClosedHandCursor);
    q->grabMouse();
}

void RackWindow::Impl::updateMove(double seconds)
{
    insertion = {};
    moveIndex = -1;
    if ((pointer - moveStart).manhattanLength() < QApplication::startDragDistance())
        return;
    if (seconds > 0 && (pointer.x() < 28 || pointer.x() > q->width() - 28))
    {
        panDistance += seconds * 510;
        const int pixels = int(panDistance);
        panDistance -= pixels;
        horizontal->setValue(horizontal->value() + (pointer.x() < 28 ? -pixels : pixels));
    }
    const auto found = std::find_if(columns.begin(), columns.end(), [&](const Column &column) {
        return !column.io && cabinets[column.group].context == moving->context && column.content.contains(pointer);
    });
    if (found == columns.end())
        return;
    const int destination = int(found - columns.begin());
    const auto area = found->content;
    auto *bar = found->vertical;
    const int direction = pointer.y() < area.top() + 18 ? -1 : pointer.y() > area.bottom() - 18 ? 1 : 0;
    if (seconds > 0 && direction && bar->maximum())
    {
        panDistance += seconds * 510;
        const int pixels = int(panDistance);
        panDistance -= pixels;
        bar->setValue(bar->value() + direction * pixels);
    }
    // All continuation strips move with their device. The insertion index is
    // measured after removing that one device from the visible order.
    int index = 0;
    int line = area.top() - bar->value();
    for (const auto &strip : strips)
    {
        if (strip.key.context != moving->context || strip.io() || strip.stageBox() || strip.segment ||
            strip.key == *moving)
            continue;
        if (strip.cabinet < destination)
        {
            ++index;
            continue;
        }
        if (strip.cabinet > destination)
            break;
        const int height = found->deviceIndex >= 0
                               ? found->length
                               : deviceHeight(strip.key.context, *strip.device, strip.segments);
        line = strip.rect.top();
        if (pointer.y() < line + height / 2)
            break;
        line += height;
        ++index;
    }
    moveIndex = index;
    insertion = QRect(area.x() + style.railWidth, line - Style::gutter / 2,
                      area.width() - 2 * style.railWidth, Style::gutter)
                    .intersected(area);
}

bool RackWindow::Impl::press(QMouseEvent *event)
{
    if (!session || event->button() != Qt::LeftButton)
        return false;
    if (drag)
        cancel();
    synchronize();
    pointer = event->pos();
    if (rear)
    {
        rebuildWires();
        for (const auto &marker : markers)
        {
            if (!marker.rect.contains(pointer))
                continue;
            const auto key = marker.key;
            if (marker.graph && session->showGraph)
                session->showGraph(key.context, {});
            else
                focusSocket(key);
            return true;
        }
    }
    if (!rear || (!atSocket(pointer) && !atWire(pointer)))
        for (const auto &strip : strips)
            if (!strip.io() && !strip.stageBox() && !strip.segment && strip.clip.contains(pointer) &&
                QRect(strip.rect.x(), strip.rect.top(), strip.rect.width(), 40).contains(pointer))
            {
                startMove(strip.key, pointer);
                return true;
            }
    if (!rear)
        return false;
    q->setFocus(Qt::MouseFocusReason);
    focused = atSocket(pointer);
    selected.reset();
    if (focused)
    {
        const auto *port = session->socket(*focused);
        const auto *wire = session->connection(*focused);
        notify(explain(*focused));
        if (session->conflict(*focused) || (!wire && (!port || !port->online)))
            return true;
        if (wire)
        {
            selected = identityOf(*wire);
            if (const auto found = leads.find(*selected); found != leads.end())
            {
                drag.emplace();
                drag->anchor = *focused;
                drag->start = pointer;
                drag->existing = *wire;
                if (event->modifiers().testFlag(Qt::AltModifier))
                    drag->angle = plugAngle(
                        (wire->source == *focused ? found->second.from : found->second.to).direction);
                q->setCursor(Qt::ClosedHandCursor);
            }
        }
        else
        {
            drag.emplace();
            drag->anchor = *focused;
            drag->start = pointer;
            q->setCursor(Qt::ClosedHandCursor);
        }
    }
    else
    {
        selected = atWire(pointer);
        if (selected)
            notify(session->describe(selected->first) + "  →  " + session->describe(selected->second));
    }
    q->update();
    return selected.has_value() || focused.has_value();
}

bool RackWindow::Impl::move(QMouseEvent *event)
{
    pointer = event->pos();
    if (moving)
    {
        updateMove();
        q->update();
        return true;
    }
    if (!rear || !session)
        return false;
    rebuildWires();
    if (drag && !drag->keyboard)
    {
        if (!drag->moved && (pointer - drag->start).manhattanLength() < QApplication::startDragDistance())
            return true;
        drag->moved = true;
        updatePreview();
        return true;
    }
    if (!drag)
    {
        over = atSocket(pointer);
        hot = atWire(pointer);
        if (over)
            if (const auto *wire = session->connection(*over))
                hot = identityOf(*wire);
        if (over || hot)
            q->setCursor(over ? Qt::OpenHandCursor : Qt::PointingHandCursor);
        else
            q->unsetCursor();
        q->update();
    }
    return over.has_value() || hot.has_value();
}

bool RackWindow::Impl::release(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton || !session)
        return false;
    if (moving)
    {
        pointer = event->pos();
        updateMove();
        const auto key = *moving;
        const int target = moveIndex;
        cancel();
        if (target >= 0)
            session->moveDevice(key.context, key.device, target);
        return true;
    }
    if (!drag || drag->keyboard)
        return false;
    const bool hinted = drag->mayDisconnect;
    pointer = event->pos();
    updatePreview();
    if (!drag)
        return true;
    const auto key = drag->anchor;
    const auto angle = drag->angle;
    const auto previous = drag->existing;
    const auto next = drag->candidate;
    const bool moved = drag->moved && viewport().contains(pointer);
    const bool disconnect = moved && hinted && drag->mayDisconnect;
    cancel();
    if (moved && angle)
        rotate(key, angle);
    else if (disconnect && previous)
        submit(*previous, false);
    else if (moved && next && !previous)
        submit(*next, true);
    else if (moved && previous)
        notify(rackText("rack.kept", "Cable retained"));
    return true;
}

bool RackWindow::Impl::key(QKeyEvent *event)
{
    if (!session)
        return false;
    const auto code = event->key();
    if (code == Qt::Key_Escape && (moving || drag || focused || selected))
    {
        cancel();
        focused.reset();
        selected.reset();
        status.clear();
        return true;
    }
    if (event->matches(QKeySequence::Undo) || event->matches(QKeySequence::Redo))
    {
        history(event->matches(QKeySequence::Redo));
        return true;
    }
    if (!rear || socketOrder.empty())
        return false;
    if (code == Qt::Key_Tab || code == Qt::Key_Backtab || code == Qt::Key_Left || code == Qt::Key_Right ||
        code == Qt::Key_Down || code == Qt::Key_Up)
    {
        const bool previous = code == Qt::Key_Backtab || code == Qt::Key_Left || code == Qt::Key_Up ||
                              event->modifiers().testFlag(Qt::ShiftModifier);
        const auto found =
            focused ? std::find(socketOrder.begin(), socketOrder.end(), *focused) : socketOrder.end();
        const int count = int(socketOrder.size());
        int index = found == socketOrder.end()
                        ? (previous ? count - 1 : 0)
                        : (int(found - socketOrder.begin()) + (previous ? -1 : 1) + count) % count;
        auto port = socketOrder[index];
        if (drag && drag->keyboard)
        {
            for (int i = 0; i < count && !pair(drag->anchor, port); ++i)
            {
                index = (index + (previous ? -1 : 1) + count) % count;
                port = socketOrder[index];
            }
        }
        focusSocket(port);
        return true;
    }
    if (code == Qt::Key_Delete || code == Qt::Key_Backspace)
    {
        if (!drag && selected)
            submit(Wire{selected->first, selected->second}, false);
        else if (!drag && focused && !session->conflict(*focused))
            if (const auto *edge = session->connection(*focused))
                submit(*edge, false);
        return true;
    }
    if (!focused || !jacks.contains(*focused))
        return false;
    if (code == Qt::Key_Return || code == Qt::Key_Enter || code == Qt::Key_Space)
    {
        if (drag && drag->keyboard)
        {
            if (auto edge = pair(drag->anchor, *focused))
                submit(*edge, true);
            else
                notify(reject(drag->anchor, *focused));
        }
        else if (session->conflict(*focused))
            notify(explain(*focused));
        else if (const auto *edge = session->connection(*focused))
        {
            selected = identityOf(*edge);
            notify(explain(*focused));
        }
        else if (const auto *port = session->socket(*focused); port && port->online)
        {
            drag.emplace();
            drag->anchor = *focused;
            drag->keyboard = true;
            drag->moved = true;
            pointer = jacks.at(*focused).center;
            updatePreview();
        }
        return true;
    }
    return false;
}

void RackWindow::Impl::addGraphTargets(QMenu &menu, const Endpoint &key)
{
    const auto *graph = session->canvas("main");
    const auto *local = session->socket(key);
    if (!graph || !local)
        return;
    const auto &snapshot = graph->snapshot();
    std::map<Id, QMenu *> groups;
    for (const auto &port : snapshot.ports)
    {
        const Endpoint peer{"main", port.id};
        if (session->socket(peer) || port.kind != local->kind || !port.alive)
            continue;
        const Wire edge = local->output ? Wire{key, peer} : Wire{peer, key};
        if (!session->canConnect(edge.source, edge.target))
            continue;
        auto &group = groups[port.clientId];
        if (!group)
        {
            const auto client = std::find_if(snapshot.clients.begin(), snapshot.clients.end(),
                                             [&](const auto &item) { return item.id == port.clientId; });
            if (client == snapshot.clients.end() || !client->alive)
                continue;
            const auto &name = client->alias.empty() ? client->name : client->alias;
            group = menu.addMenu(QString::fromStdString(name).replace("&", "&&"));
        }
        const auto &label = port.alias.empty() ? port.name : port.alias;
        auto *action = group->addAction(QString::fromStdString(label).replace("&", "&&"));
        QObject::connect(action, &QAction::triggered, q, [this, identity = generation, edge] {
            if (session && identity == generation)
                submit(edge, true);
        });
    }
}

bool RackWindow::Impl::context(QContextMenuEvent *event)
{
    if (!session)
        return false;
    synchronize();
    rebuildWires();
    const auto position = event->pos();
    const bool keyboard = event->reason() == QContextMenuEvent::Keyboard;
    const auto socket = keyboard ? focused : atSocket(position);
    const auto cable = socket ? std::optional<WireId>{} : atWire(position);
    if (socket || cable)
    {
        const auto key = socket ? *socket : cable->first;
        const auto identity = generation;
        QMenu menu(q);
        menu.addAction(QString(explain(key)).replace("&", "&&"))->setEnabled(false);
        menu.addSeparator();
        const auto populateActions = [&](QMenu &targetMenu, const Endpoint &targetKey, bool allowRotate,
                                         std::optional<WireId> specificCable) {
            bool connected = false;
            for (const auto &wire : session->wires())
            {
                if (specificCable ? identityOf(wire) != *specificCable
                                  : wire.source != targetKey && wire.target != targetKey)
                    continue;
                connected = true;
                const auto peer = targetKey == wire.source ? wire.target : wire.source;
                auto *disconnect = targetMenu.addAction(rackText("rack.disconnect", "Disconnect") + "   " +
                                                        QString(session->describe(peer)).replace("&", "&&"));
                QObject::connect(disconnect, &QAction::triggered, q, [this, identity, wire] {
                    if (session && identity == generation)
                        submit(wire, false);
                });
                const auto remoteContext = jacks.contains(peer) ? Id{} : session->rackContext(peer);
                if (jacks.contains(peer) || (!remoteContext.empty() && session->openWindow) ||
                    (remoteContext.empty() && session->showGraph))
                {
                    auto *locate = targetMenu.addAction(rackText("rack.goPeer", "Go to the other end"));
                    QObject::connect(locate, &QAction::triggered, q, [this, identity, peer] {
                        if (!session || identity != generation)
                            return;
                        if (jacks.contains(peer))
                        {
                            focusSocket(peer);
                            return;
                        }
                        const auto targetContext = session->rackContext(peer);
                        if (!targetContext.empty())
                        {
                            if (session->openWindow)
                                if (auto *window = session->openWindow(targetContext))
                                    window->reveal(peer);
                        }
                        else if (session->showGraph)
                            session->showGraph(peer.context, {});
                    });
                }
            }
            if (!connected)
            {
                auto *connect = targetMenu.addMenu(rackText("rack.connectTo", "Connect to"));
                for (const auto &target : session->connectionTargets(targetKey))
                    if (auto edge = pair(targetKey, target))
                    {
                        auto *choice =
                            connect->addAction(QString(session->describe(target)).replace("&", "&&"));
                        QObject::connect(choice, &QAction::triggered, q, [this, identity, wire = *edge] {
                            if (session && identity == generation)
                                submit(wire, true);
                        });
                    }
                if (targetKey.context == "main")
                {
                    const int before = connect->actions().size();
                    QAction *separator = before ? connect->addSeparator() : nullptr;
                    addGraphTargets(*connect, targetKey);
                    if (separator && connect->actions().size() == before + 1)
                        connect->removeAction(separator);
                }
                connect->setEnabled(!connect->isEmpty());
            }
            else if (allowRotate)
            {
                if (const auto *edge = session->connection(targetKey))
                    if (const auto found = leads.find(identityOf(*edge)); found != leads.end())
                    {
                        auto *angles = targetMenu.addMenu(rackText("rack.rotate", "Rotate plug"));
                        const auto &lead = found->second;
                        const int angle =
                            plugAngle((targetKey == edge->source ? lead.from : lead.to).direction);
                        for (int delta : {-90, -45, 45, 90, 180, 0})
                        {
                            auto *choice = angles->addAction(
                                delta ? QStringLiteral("%1%2°").arg(delta > 0 ? "+" : "").arg(delta)
                                      : rackText("rack.autoAngle", "Follow cable"));
                            QObject::connect(choice, &QAction::triggered, q,
                                             [this, identity, targetKey, angle, delta] {
                                                 if (session && identity == generation)
                                                     rotate(targetKey, delta ? std::optional(angle + delta)
                                                                             : std::nullopt);
                                             });
                        }
                    }
            }
        };
        const auto jackIt = socket ? jacks.find(*socket) : jacks.end();
        const bool isIoJack = jackIt != jacks.end() && jackIt->second.owner.device == "@io";
        std::optional<Endpoint> exteriorKey;
        if (isIoJack)
            if (const auto *peer = session->boundaryPeer(*socket))
                exteriorKey = *peer;
        if (isIoJack && exteriorKey)
        {
            populateActions(menu, *exteriorKey, false, std::nullopt);
            menu.addSeparator();
            auto *insideMenu = menu.addMenu(rackText("rack.inside", "Inside rack"));
            populateActions(*insideMenu, *socket, true, std::nullopt);
        }
        else
            populateActions(menu, key, socket.has_value(), cable);
        menu.exec(event->reason() == QContextMenuEvent::Keyboard && jacks.contains(key)
                      ? q->mapToGlobal(jacks.at(key).center)
                      : event->globalPos());
        return true;
    }
    for (const auto &strip : strips)
    {
        if (!strip.rect.intersected(strip.clip).contains(position))
            continue;
        const auto key = strip.key;
        menu(key, event->globalPos());
        return true;
    }
    for (const auto &column : columns)
    {
        if (!column.heading.united(column.content).contains(position))
            continue;
        const auto context = cabinets[column.group].context;
        select(context);
        QMenu actions(q);
        session->populateDeviceMenu(actions, context);
        actions.addSeparator();
        const auto *locate = actions.addAction(rackText("rack.graph", "Node graph"));
        auto *undo = actions.addAction(style.icon(Icon::undo), rackText("rack.undo", "Undo cable edit"));
        auto *redo = actions.addAction(style.icon(Icon::redo), rackText("rack.redo", "Redo cable edit"));
        const auto identity = generation;
        const auto choice = actions.exec(event->globalPos());
        if (!choice || !session || identity != generation)
            return true;
        if (choice == locate && session->showGraph)
            session->showGraph(context, {});
        if (choice == undo || choice == redo)
            history(choice == redo);
        return true;
    }
    return false;
}

bool RackWindow::Impl::tooltip(QHelpEvent *event)
{
    if (!session || drag)
        return false;
    const auto portName = [this](const Endpoint &key) -> QString {
        if (const auto *port = session->socket(key))
            return port->portName.isEmpty() ? port->label : port->portName;
        if (auto *graph = session->canvas(key.context))
            for (const auto &port : graph->snapshot().ports)
                if (port.id == key.port)
                    return QString::fromStdString(port.name);
        return QString::fromStdString(key.port).section(':', -1);
    };
    QString text;
    if (!rear)
    {
        for (const auto &[rect, key] : ioMeters)
            if (rect.contains(event->pos()))
            {
                text = portName(key);
                break;
            }
    }
    else
    {
        for (const auto &marker : markers)
            if (marker.rect.contains(event->pos()))
                text = portName(marker.key);
        if (text.isEmpty())
        {
            if (auto port = atSocket(event->pos(), true))
            {
                const auto it = jacks.find(*port);
                const bool isIoJack = it != jacks.end() && it->second.owner.device == "@io";
                if (isIoJack)
                {
                    if (const auto *exterior = session->boundaryPeer(*port))
                    {
                        text = portName(*exterior);
                        if (const auto *extSocket = session->socket(*exterior))
                            text += QStringLiteral("  ·  ") + (extSocket->output ? QStringLiteral("EXT-OUT")
                                                                                 : QStringLiteral("EXT-IN"));
                        if (const auto *extWire = session->connection(*exterior))
                        {
                            const auto &peer =
                                extWire->source == *exterior ? extWire->target : extWire->source;
                            text += extWire->source == *exterior ? "\n→ " + session->describe(peer)
                                                                 : "\n← " + session->describe(peer);
                        }
                        if (const auto *inWire = session->connection(*port))
                        {
                            const auto &peer = inWire->source == *port ? inWire->target : inWire->source;
                            text += "\n" + rackText("rack.inside", "Inside rack") +
                                    (inWire->source == *port ? " → " : " ← ") + session->describe(peer);
                        }
                    }
                }
                if (text.isEmpty())
                {
                    text = portName(*port);
                    if (const auto *wire = session->connection(*port))
                    {
                        const auto &peer = wire->source == *port ? wire->target : wire->source;
                        if (!jacks.contains(peer))
                            text += wire->source == *port ? "\n→ " + session->describe(peer)
                                                          : "\n← " + session->describe(peer);
                    }
                }
            }
            else if (auto wire = atWire(event->pos()))
                text = session->describe(wire->first) + "\n→ " + session->describe(wire->second);
        }
    }
    if (text.isEmpty())
        return false;
    QToolTip::showText(event->globalPos(), text.toHtmlEscaped().replace("\n", "<br>"), q);
    return true;
}
