// SPDX-License-Identifier: AGPL-3.0-only
void RackWindow::Impl::setup()
{
    using Settings = UI::ApplicationSettings;
    const auto changeAppearance = [this](Settings::RackAppearance mode) {
        physical = mode == Settings::RackAppearance::hardware;
        C::setAppearance(q, physical ? C::Appearance::hardware : C::Appearance::digital);
        dirty = true;
        q->update();
    };
    changeAppearance(Settings::instance().rackAppearance());
    QObject::connect(&Settings::instance(), &Settings::rackAppearanceChanged, q, changeAppearance);
    horizontal = new C::ScrollBarField(Qt::Horizontal, q);
    horizontal->setObjectName("rack.horizontal");
    QObject::connect(horizontal, &QScrollBar::valueChanged, q, [this] {
        if (!layingOut && !columns.empty())
        {
            const auto groupAt = [&](int x) {
                const auto it = std::upper_bound(groupOffsets.begin(), groupOffsets.end(), x);
                return std::max(0, int(it - groupOffsets.begin()) - 1);
            };
            const int first = groupAt(horizontal->value());
            if (currentIndex < first || currentIndex > groupAt(horizontal->value() + q->width() - 1))
                select(cabinets[first].context);
        }
        reflow();
    });
    listButton = new C::IconActionButton(q);
    windowButton = new C::IconActionButton(q);
    addButton = new C::IconActionButton(q);
    frontButton = new C::IconActionButton(q);
    rearButton = new C::IconActionButton(q);
    graphButton = new C::IconActionButton(q);
    for (auto *button : {listButton, windowButton, addButton, frontButton, rearButton, graphButton})
    {
        button->setToolButtonStyle(Qt::ToolButtonIconOnly);
        button->setIconSize(QSize(20, 20));
    }
    windowButton->setObjectName("rack.newWindow");
    addButton->setObjectName("rack.addDevice");
    frontButton->setObjectName("rack.front");
    rearButton->setObjectName("rack.rear");
    graphButton->setObjectName("rack.graph");
    frontButton->setCheckable(true);
    rearButton->setCheckable(true);
    frontButton->setChecked(true);
    QObject::connect(frontButton, &QAbstractButton::clicked, q, [this] {
        q->setRear(false);
        frontButton->setChecked(true);
    });
    QObject::connect(rearButton, &QAbstractButton::clicked, q, [this] {
        q->setRear(true);
        rearButton->setChecked(true);
    });
    QObject::connect(graphButton, &QAbstractButton::clicked, q, [this] {
        if (session && session->showGraph)
            session->showGraph(current, {});
    });
    QObject::connect(addButton, &QAbstractButton::clicked, q, [this] {
        synchronize();
        if (!session || !active())
            return;
        QMenu menu(q);
        menu.setObjectName("rack.devices");
        session->populateDeviceMenu(menu, current);
        if (!menu.isEmpty())
            menu.exec(addButton->mapToGlobal(QPoint(0, addButton->height())));
    });
    QObject::connect(listButton, &QAbstractButton::clicked, q, [this] { chooser(); });
    QObject::connect(windowButton, &QAbstractButton::clicked, q, [this] {
        if (session && session->openWindow)
            session->openWindow(current, true);
    });
    localize();
    applyStyle();
    if (auto *core = UI::ThemeManager::installedThemeCore())
        QObject::connect(core, &UI::ThemeCore::themeChanged, q, [this] {
            style = Style(*q);
            leads.clear();
            applyStyle();
            dirty = true;
            q->update();
        });
    if (auto *i18n = UI::I18nManager::installed())
        i18n->bind(q, [this] {
            localize();
            dirty = true;
            q->update();
        });
    elapsed.start();
}

void RackWindow::Impl::localize()
{
    q->setWindowTitle(rackText("rack.title", "Rack"));
    listButton->setToolTip(rackText("rack.locate", "Locate cabinet"));
    windowButton->setToolTip(rackText("rack.newWindow", "Open in new window"));
    addButton->setToolTip(rackText("rack.addDevice", "Add device"));
    frontButton->setToolTip(rackText("rack.front", "Front"));
    rearButton->setToolTip(rackText("rack.rear", "Rear"));
    graphButton->setToolTip(rackText("rack.graph", "Node graph"));
    for (auto *button : {listButton, windowButton, addButton, frontButton, rearButton, graphButton})
        button->setAccessibleName(button->toolTip());
    horizontal->setAccessibleName(rackText("rack.cabinets", "Cabinets"));
}

void RackWindow::Impl::applyStyle()
{
    for (auto *button : {listButton, windowButton, addButton, frontButton, rearButton, graphButton})
        style.apply(button);
    addButton->setIcon(style.icon(Icon::addDevice));
    frontButton->setIcon(style.icon(Icon::front));
    rearButton->setIcon(style.icon(Icon::rear));
    graphButton->setIcon(style.icon(Icon::graph));
    listButton->setIcon(style.icon(Icon::rack));
    windowButton->setIcon(style.icon(Icon::window));
}

void RackWindow::Impl::chooser()
{
    QMenu menu(q);
    for (int i = 0; i < int(cabinets.size()); ++i)
    {
        const auto &cabinet = cabinets[i];
        auto *action = menu.addAction(rackNumber(i) + "   " + QString(cabinet.path).replace("&", "&&"));
        action->setCheckable(true);
        action->setChecked(current == cabinet.context);
        QObject::connect(action, &QAction::triggered, q,
                         [this, context = cabinet.context] { q->locate(context); });
    }
    menu.exec(listButton->mapToGlobal(QPoint{0, listButton->height()}));
}

void RackWindow::Impl::resetControls()
{
    endGesture();
    draggingPin.reset();
    models.clear();
    splitters.clear();
    for (const auto &[key, widget] : controls)
    {
        widget->hide();
        widget->deleteLater();
    }
    controls.clear();
    rows.clear();
    columns.clear();
    placed.clear();
}

void RackWindow::Impl::synchronize()
{
    if (!session)
        return;
    session->refresh();
    if (!dirty && revision == session->revision())
        return;
    const bool project = generation != session->generation();
    generation = session->generation();
    revision = session->revision();
    if (project || dirty || cabinets != session->cabinets())
    {
        cancel();
        if (project)
        {
            selected.reset();
            focused.reset();
            leads.clear();
        }
        hot.reset();
        over.reset();
        std::map<ControlKey, int> offsets;
        if (!project)
            for (const auto &[key, widget] : controls)
                if (auto *bar = qobject_cast<QScrollBar *>(widget))
                    offsets[key] = bar->value();
        resetControls();
        strips.clear();
        cabinets = session->cabinets();
        discoverPanels();
        if (project)
        {
            current.clear();
            currentIndex = 0;
            const QSignalBlocker block(horizontal);
            horizontal->setValue(0);
        }
        currentIndex = std::clamp(currentIndex, 0, std::max(0, int(cabinets.size()) - 1));
        select(current);
        current = active() ? active()->context : Id{};
        graphButton->setEnabled(active() != nullptr);
        addButton->setEnabled(active() != nullptr);
        listButton->setEnabled(active() != nullptr);
        dirty = false;
        layout();
        if (!offsets.empty())
        {
            for (const auto &[key, value] : offsets)
                if (const auto found = controls.find(key); found != controls.end())
                    if (auto *bar = qobject_cast<QScrollBar *>(found->second))
                    {
                        const QSignalBlocker block(bar);
                        bar->setValue(value);
                    }
            layout();
        }
    }
    else
    {
        // Standalone branch switches change the module state without
        // changing the port list. Refresh each affected device once.
        for (const auto &[key, config] : splitters)
            rows.erase(key);
        layout();
    }
}

void RackWindow::Impl::place(QWidget *widget, const QRect &area, const QRect &clip)
{
    const auto visible = area.intersected(clip).intersected(q->rect());
    if (visible.isEmpty())
        return;
    placed.insert(widget);
    widget->setGeometry(area);
    if (visible == area)
        widget->clearMask();
    else
        widget->setMask(QRegion(visible.translated(-area.topLeft())));
    widget->show();
}

C::ScrollBarField *RackWindow::Impl::scroll(const ControlKey &key, Qt::Orientation orientation, int length,
                                            int page, int step)
{
    auto &entry = controls[key];
    if (!entry)
    {
        auto *bar = new C::ScrollBarField(orientation, q);
        entry = bar;
        bar->setObjectName(orientation == Qt::Vertical ? "rack.vertical" : "rack.ports");
        QObject::connect(bar, &QScrollBar::valueChanged, q, [this] { reflow(); });
    }
    auto *bar = static_cast<C::ScrollBarField *>(entry);
    const QSignalBlocker block(bar);
    bar->setRange(0, std::max(0, length - page));
    bar->setPageStep(std::max(1, page));
    bar->setSingleStep(step);
    return bar;
}

C::IconActionButton *RackWindow::Impl::action(const ControlKey &key, Icon icon, const QString &text,
                                              std::function<void()> callback)
{
    auto &entry = controls[key];
    if (!entry)
    {
        auto *button = new C::IconActionButton(q);
        entry = button;
        style.apply(button);
        button->setToolButtonStyle(Qt::ToolButtonIconOnly);
        button->setIcon(style.icon(icon));
        button->setIconSize(QSize(18, 18));
        button->setToolTip(text);
        button->setAccessibleName(text);
        const auto identity = generation;
        QObject::connect(button, &QAbstractButton::clicked, q,
                         [this, identity, callback = std::move(callback)] {
                             if (session && identity == session->generation() && callback)
                                 callback();
                         });
        if (icon == Icon::handle)
        {
            button->setObjectName("rack.handle");
            button->setProperty("rack.client", QString::fromStdString(key.key.device));
            button->setCursor(Qt::OpenHandCursor);
            button->installEventFilter(q);
        }
    }
    return static_cast<C::IconActionButton *>(entry);
}

void RackWindow::Impl::layout()
{
    if (layingOut || !horizontal)
        return;
    layingOut = true;
    placed.clear();
    strips.clear();
    jacks.clear();
    geometryChanged = true;
    panels.dirty = true;
    markers.clear();
    socketOrder.clear();
    const int nextWidth = std::clamp(q->width() - 2 * style.gap, 448, Style::normalWidth);
    if (nextWidth != width)
        rows.clear();
    width = nextWidth;
    int right = q->width() - style.gap;
    for (auto *button : {graphButton, rearButton, frontButton, addButton, windowButton})
    {
        right -= 36;
        button->setGeometry(right, 8, 36, 32);
        right -= 6;
    }
    listButton->setGeometry(style.gap, 8, 36, 32);
    horizontal->setGeometry(style.gap, bottom() + 8, q->width() - 2 * style.gap, Style::bar);
    const int y = top() + Style::heading;
    const int height = std::max(1, bottom() - y);
    const int pitch = Style::deviceHeight + Style::gutter;
    const int capacity = std::max(1, (height + Style::gutter) / pitch);
    const auto previous = std::move(groupOffsets);
    groupOffsets.clear();
    graphRails.clear();
    const int rowHeight = std::max(52, qCeil(style.socketRadius * 2) + 34);
    const int railWidth = std::max(64, qCeil(style.bootLength + style.plugRadius * 2) + 24);
    const int rowsPerRail = std::max(1, height / rowHeight);
    int extent = 0;
    groupStarts.clear();
    columns.clear();
    for (int group = 0; group < int(cabinets.size()); ++group)
    {
        const auto &cabinet = cabinets[group];
        groupStarts.push_back(int(columns.size()));
        groupOffsets.push_back(extent);
        const auto addRails = [&](bool left, int column) {
            if (!rear)
                return;
            std::vector<Endpoint> ports;
            for (const auto &socket : cabinet.boundary.sockets)
                if (socket.key.context == "main" && socket.output != left)
                    ports.push_back(socket.key);
            const int count = (int(ports.size()) + rowsPerRail - 1) / rowsPerRail;
            for (int i = 0; i < count; ++i)
            {
                const int pos = extent + (left ? count - i - 1 : i) * railWidth;
                const int first = i * rowsPerRail;
                const int end = std::min(first + rowsPerRail, int(ports.size()));
                graphRails.push_back({column, pos, left, {}, {ports.begin() + first, ports.begin() + end},
                                      rowHeight});
            }
            extent += count * railWidth;
        };
        addRails(true, int(columns.size()));
        const int rows = int(deviceRows(cabinet.context, cabinet.boundary, true).size());
        for (int first = 0; first < rows; first += capacity)
        {
            const int end = std::min(first + capacity, rows);
            columns.push_back({group, true, first, end, (end - first) * pitch});
        }
        columns.push_back({group, false});
        for (int n = 0; n < int(cabinet.devices.size()); ++n)
        {
            const auto &device = cabinet.devices[n];
            const int size =
                deviceHeight(cabinet.context, device, int(deviceRows(cabinet.context, device, false).size()));
            if (columns.back().length && columns.back().length + size > height + Style::gutter)
                columns.push_back({group, false, n, n});
            columns.back().length += size;
            columns.back().end = n + 1;
        }
        for (int i = groupStarts.back(); i < int(columns.size()); ++i)
        {
            columns[i].offset = extent;
            extent += stride();
        }
        addRails(false, int(columns.size()) - 1);
    }
    const int offset = currentIndex < int(previous.size()) && currentIndex < int(groupStarts.size())
                           ? groupOffsets[currentIndex] - previous[currentIndex]
                           : 0;
    const int position = horizontal->value() + offset;
    horizontal->setRange(0, std::max(0, extent + style.gap - q->width()));
    horizontal->setValue(position);
    horizontal->setPageStep(q->width());
    horizontal->setSingleStep(96);
    for (int i = 0; i < int(columns.size()); ++i)
    {
        auto &column = columns[i];
        const auto &cabinet = cabinets[column.group];
        column.heading = {x(i), top(), width, Style::heading};
        column.content = {x(i), y, width, height};
        const Key key{cabinet.context, {}};
        const int part = i - groupStarts[column.group];
        // Leave a disconnect target reachable even when the rear fills the column.
        const int extra = rear && column.length >= height ? 3 * Style::pitch : 0;
        const int length = std::max(0, column.length - Style::gutter + extra);
        column.vertical = scroll({key, part, column.io ? 1 : 2}, Qt::Vertical, length, height, Style::pitch * 3);
        auto *bar = column.vertical;
        bar->setAccessibleName(cabinet.path + " / " + QString::number(part + 1));
        if (bar->maximum())
            place(bar, {column.content.right() + 1, y, std::min(style.gap, Style::bar), height}, q->rect());
        int next = y - bar->value();
        if (column.io)
            placeDevice(cabinet, cabinet.boundary, i, -1, column.content, next);
        else
            for (int n = column.first; n < column.end; ++n)
            {
                const auto &device = cabinet.devices[n];
                placeDevice(cabinet, device, i, n, column.content, next);
                next += deviceHeight(cabinet.context, device,
                                     int(deviceRows(cabinet.context, device, false).size()));
            }
        column.occupied = y - bar->value() + column.length;
    }
    if (rear)
    {
        for (auto &rail : graphRails)
        {
            const int left = style.gap + rail.offset - horizontal->value();
            rail.rect = {left, y, railWidth - 6, height};
            const auto &cabinet = cabinets[columns[rail.column].group];
            for (int row = 0; row < int(rail.ports.size()); ++row)
            {
                const auto &key = rail.ports[row];
                const auto *wire = session->connection(key);
                if (!wire)
                    continue;
                const auto &peer = rail.left ? wire->source : wire->target;
                const auto local = jacks.find(key);
                if (local == jacks.end() || session->socket(peer))
                    continue;
                const QPoint center = rail.center(row);
                const int radius = qCeil(style.socketRadius);
                const bool visible = viewport().contains(QRect(center - QPoint(radius, radius),
                                                               QSize(2 * radius + 1, 2 * radius + 1)));
                jacks[peer] = {center, rail.rect, {cabinet.context, "@io"}, local->second.index, 0, rail.left,
                               visible, !wire->alive, rail.rect.width(), true, rail.column, true};
                socketOrder.push_back(peer);
            }
        }
        // The keyboard order follows the graph, independent of scroll offsets.
        const auto append = [this](const Device &device) {
            for (const auto &socket : device.sockets)
                if (jacks.contains(socket.key))
                    socketOrder.push_back(socket.key);
        };
        for (const auto &cabinet : cabinets)
        {
            append(cabinet.boundary);
            for (const auto &device : cabinet.devices)
                append(device);
        }
    }
    for (const auto &[key, widget] : controls)
        if (!placed.contains(widget))
            widget->hide();
    layingOut = false;
    // Existing plug-in hosts still load lazily when first visible.
    if (panelSizeChanged)
    {
        panelSizeChanged = false;
        layout();
    }
}

void RackWindow::Impl::discoverPanels()
{
    if (!session->request)
        return;
    for (const auto &cabinet : cabinets)
        for (const auto &device : cabinet.devices)
        {
            if (!device.online || pluginDevice(device) || device.splitter || mixerDevice(device) ||
                !device.deckId.isEmpty() || device.plugin == "mod_midi_matrix" ||
                device.plugin == "mod_midi_spilit")
                continue;
            const auto caps = session->request(cabinet.context, device.id, {{"op", "caps"}});
            if (caps.value("ok").toBool() && caps.value("protocol").toInt() == 1 &&
                caps.value("panelLayout").toInt() == 1)
                models[{cabinet.context, device.id}].load(session, cabinet.context, device, caps);
        }
}

int RackWindow::Impl::deviceHeight(const Id &context, const Device &device, int count) const
{
    if (!rear)
    {
        const auto model = models.find({context, device.id});
        if (model != models.end())
        {
            const auto &panel = model->second.panel;
            return Style::pluginHeight + Style::gutter + (panel ? (panel->rows - 1) * panelRowHeight : 0);
        }
    }
    return standardHeight(device, count, rear);
}

const std::vector<PortRow> &RackWindow::Impl::deviceRows(const Id &context, const Device &device, bool io)
{
    const Key key{context, device.id};
    auto [it, inserted] = rows.try_emplace(key);
    auto &result = it->second;
    if (!inserted)
        return result;

    const int panelWidth = width - 2 * style.railWidth;
    const int jackPitch = std::max(24, qCeil(style.socketRadius * 2) + 3);
    if (!rear && (pluginDevice(device) || models.contains(key) || deckPlot(device) ||
                  device.plugin == "mod_midi_matrix" || device.plugin == "mod_midi_spilit"))
    {
        result.push_back({{}, {}, panelWidth / 2});
        return result;
    }
    if (!rear && mixerDevice(device) && session->request)
    {
        // The editor owns the mapping from mono / stereo strips to faders.
        const auto state = session->request(context, device.id, {{"op", "mix.read"}});
        const int channels = int(state.value("channels").toArray().size());
        const int capacity = std::max(1, (panelWidth - 16) / 110);
        for (int first = 0; first < std::max(1, channels); first += capacity)
            result.push_back({{first, std::min(capacity, channels - first)}, {}, panelWidth / 2});
        return result;
    }
    if (device.splitter && device.online && session->request)
    {
        const auto data = session->request(context, device.id, {{"op", "state"}});
        if (const auto config = Common::readSplitterSettings(data.value("config").toObject()))
        {
            splitters[key] = *config;
            const int groupWidth = std::max(96, config->channels * jackPitch + 10);
            result = PortRow::branches(panelWidth, groupWidth, config->channels, int(config->groups.size()),
                                       config->sum);
            return result;
        }
    }
    int inputs = 0, outputs = 0;
    for (size_t i = 0; i < device.sockets.size(); i += io ? 2 : 1)
        device.sockets[i].output ? ++outputs : ++inputs;
    if (io)
    {
        // Both faces have the same ranges, including the last single-sided row.
        result = PortRow::paired(panelWidth, inputs, outputs, 84, jackPitch);
        return result;
    }
    int controlWidth = 0;
    if (!rear && device.online && !device.deckId.isEmpty())
        if (const auto *entry = ControlDeck::Service::instance().find(device.deckId); entry && !entry->peak)
            controlWidth = entry->sound ? 0 : 94;
    const int pitch =
        rear ? jackPitch
             : std::max(26, QFontMetrics(style.font(Face::readout)).horizontalAdvance("-71.9") + 1);
    result = PortRow::paired(panelWidth, inputs, outputs, rear ? 28 : 64, pitch, controlWidth);
    return result;
}

void RackWindow::Impl::placeDevice(const Cabinet &cabinet, const Device &device, int cabinetIndex, int index,
                                   const QRect &container, int y)
{
    const bool io = index < 0;
    const bool mixer = !rear && mixerDevice(device);
    const bool deck = !rear && device.online && !device.deckId.isEmpty();
    const bool matrix = !rear && device.plugin == "mod_midi_matrix";
    const bool combined = !rear && (pluginDevice(device) || models.contains({cabinet.context, device.id}));
    const auto &parts = deviceRows(cabinet.context, device, io);
    const int count = int(parts.size());
    auto [input, output] = banks(device, io);
    if (combined)
    {
        const auto nonAudio = [](const Socket *port) {
            return port->kind != Core::PortKind::audio;
        };
        std::erase_if(input.ports, nonAudio);
        std::erase_if(output.ports, nonAudio);
    }
    const auto &column = columns[cabinetIndex];
    const int end = io ? column.end : count;
    for (int segment = io ? column.first : 0; segment < end; ++segment)
    {
        const int h = combined ? deviceHeight(cabinet.context, device, count) - Style::gutter
                      : deck && deckPlot(device)             ? 14 * Style::pitch - Style::gutter
                      : mixer                                ? 16 * Style::pitch - Style::gutter
                      : matrix                               ? 3 * Style::pitch - Style::gutter
                      : segment == 0 && pluginDevice(device) ? Style::pluginHeight
                                                             : Style::deviceHeight;
        Strip strip{{cabinet.context, device.id},
                    cabinetIndex,
                    index,
                    &device,
                    segment,
                    {container.x() + style.railWidth, y, container.width() - 2 * style.railWidth, h},
                    container.intersected(viewport()),
                    input,
                    output};
        strip.segments = count;
        strip.panelDevice = combined;
        const int division = parts[segment].division;
        strip.input.range = parts[segment].input;
        strip.output.range = parts[segment].output;
        strip.input.area = {strip.rect.x() + 8, y + 48, division - 16, h - 53};
        strip.output.area = {strip.rect.x() + division + 8, y + 48, strip.rect.width() - division - 16,
                             h - 53};
        if (deck && segment == 0 && strip.rect.intersects(strip.clip))
            placeDeck(strip);
        if (device.splitter && device.online && (rear || strip.rect.intersects(strip.clip)))
            placeSplitter(strip);
        if (segment == 0 && strip.rect.intersects(strip.clip))
        {
            if (strip.plugin() && device.online)
            {
                auto [model, inserted] = models.try_emplace(strip.key);
                if (inserted)
                {
                    model->second.load(session, strip.key.context, device);
                    if (!rear && model->second.panel && model->second.panel->rows > 1)
                        panelSizeChanged = true;
                }
                if (!rear)
                    placeParameters(strip);
            }
            placeActions(strip);
        }
        if (mixer && strip.rect.intersects(strip.clip))
            placeMixer(strip);
        if (rear)
            positionRear(strip);
        strips.push_back(std::move(strip));
        y += h + Style::gutter;
    }
}

void RackWindow::Impl::placeActions(Strip &strip)
{
    const auto key = strip.key;
    const auto rect = strip.rect;
    const int top = rect.y() + (strip.device->plugin == "mod_midi_matrix" && !rear ? 13
                                : strip.plugin()                                   ? 10
                                                                                   : 5);
    int right = rect.right() - 10 - (rear && physical && strip.device->online ? Style::dcWidth : 0);
    auto add = [&](Icon icon, const QString &caption, std::function<void()> callback) {
        auto *button = action({key, 0, 10 + int(icon)}, icon, caption, std::move(callback));
        right -= Style::actionSize;
        if (!strip.device->online)
        {
            auto *effect = qobject_cast<QGraphicsOpacityEffect *>(button->graphicsEffect());
            if (!effect)
            {
                effect = new QGraphicsOpacityEffect(button);
                button->setGraphicsEffect(effect);
            }
            effect->setOpacity(PatchbayCanvas::offlineNodeOpacity());
        }
        else if (button->graphicsEffect())
            button->setGraphicsEffect(nullptr);
        place(button, {right, top, Style::actionSize, Style::actionSize}, strip.clip);
        right -= 5;
        return button;
    };
    add(Icon::more, rackText("rack.more", "More actions"), [this, key] {
        const auto *button = controls.at({key, 0, 10 + int(Icon::more)});
        menu(key, button->mapToGlobal(QPoint{0, button->height()}));
    });
    if (!strip.device->online)
        return;
    if (strip.io() || rear)
        placePower(strip, right, top);
    if (strip.io())
        return;
    auto *handle = action({key, 0, 10 + int(Icon::handle)}, Icon::handle,
                          rackText("rack.move", "Drag to reorder in this cabinet"), {});
    place(handle, {rect.x() + 5, top, Style::actionSize, Style::actionSize}, strip.clip);
    if (rear)
        return;
    if (strip.device->splitter && strip.device->online)
        add(Icon::configure, rackText("rack.configure", "Configure"),
            [this, key] { configureSplitter(key); });
    if (strip.plugin() && !models.at(key).panel)
    {
        auto *all = add(Icon::parameters, rackText("rack.parameters", "All parameters"),
                        [this, key] { parameters(key, false); });
        auto *pin =
            add(Icon::addKnob, rackText("rack.addKnob", "Add component"), [this, key] { parameters(key, true); });
        all->setEnabled(strip.device->online);
        pin->setEnabled(strip.device->online);
        pin->setObjectName("rack.addKnob");
        pin->setProperty("rack.client", QString::fromStdString(key.device));
    }
    if (strip.device->deckId.isEmpty())
    {
        const bool canOpen =
            strip.device->online && strip.device->editor &&
            (!strip.plugin() || (models.contains(key) && models.at(key).editor && models.at(key).available));
        auto *editor = add(Icon::editor,
                           canOpen ? rackText("rack.editor", "Open editor")
                                   : rackText("rack.noEditor", "Editor unavailable"),
                           [this, key] {
                               if (!session->showEditor || !session->showEditor(key.context, key.device))
                                   notify(rackText("rack.noEditor", "Editor unavailable"));
                           });
        editor->setEnabled(canOpen);
        editor->setObjectName("rack.editor");
        editor->setProperty("rack.client", QString::fromStdString(key.device));
    }
    add(Icon::graph, rackText("rack.find", "Locate in graph"), [this, key] {
        if (session->showGraph)
            session->showGraph(key.context, key.device);
    });
    placePower(strip, right, top);
}

void RackWindow::Impl::menu(const Key &key, const QPoint &point)
{
    const auto *device = session->device(key.context, key.device);
    if (!device)
        return;
    QMenu menu(q);
    QAction *detect = nullptr;
    QAction *remove = nullptr;
    if (!device->online)
    {
        detect = menu.addAction(rackText("action.redetect", "Detect again"));
        remove = menu.addAction(rackText("rack.deleteDevice", "Delete device"));
        menu.addSeparator();
    }
    auto *graph = menu.addAction(rackText("rack.find", "Locate in graph"));
    auto *duplicate = menu.addAction(rackText("rack.newWindow", "Open in new window"));
    QAction *changePanel = nullptr;
    if (const auto model = models.find(key);
        model != models.end() && model->second.available &&
        (model->second.panel || (model->second.supportsPanel && device->layout.custom)))
        changePanel =
            menu.addAction(device->layout.custom ? rackText("rack.nodePanel", "Use node layout")
                                                 : rackText("rack.manualPanel", "Use manual mappings"));
    if (key.device == "@io")
    {
        menu.addSeparator();
        session->populateDeviceMenu(menu, key.context);
    }
    const auto identity = generation;
    const auto *choice = menu.exec(point);
    if (!choice || identity != generation || !session)
        return;
    if (choice == changePanel)
    {
        const auto *currentDevice = session->device(key.context, key.device);
        const auto model = models.find(key);
        if (!currentDevice || model == models.end() || !model->second.available ||
            session->generation() != identity)
            return;
        auto layout = currentDevice->layout;
        layout.custom = !layout.custom;
        if (layout.custom && layout.knobs.empty())
            layout.knobs = model->second.mappings;
        session->setLayout(key.context, key.device, layout);
        return;
    }
    if (choice == detect || choice == remove)
    {
        if (auto *owner = session->canvas(key.context))
            owner->offlineNodeAction(key.device, choice == remove);
        return;
    }
    if (choice == graph && session->showGraph)
        session->showGraph(key.context, key.device == "@io" ? Id{} : key.device);
    if (choice == duplicate && session->openWindow)
        session->openWindow(key.context, true);
}
