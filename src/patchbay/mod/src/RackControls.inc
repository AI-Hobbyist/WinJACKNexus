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
    if (!frontPanelTarget)
        setupToolbar();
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

void RackWindow::Impl::setupToolbar()
{
    horizontal = new C::ScrollBarField(Qt::Horizontal, q);
    horizontal->setObjectName("rack.horizontal");
    QObject::connect(horizontal, &QScrollBar::valueChanged, q, [this] { reflow(); });
    listButton = new C::IconActionButton(q);
    addButton = new C::IconActionButton(q);
    frontButton = new C::IconActionButton(q);
    rearButton = new C::IconActionButton(q);
    graphButton = new C::IconActionButton(q);
    for (auto *button : {listButton, addButton, frontButton, rearButton, graphButton})
    {
        button->setToolButtonStyle(Qt::ToolButtonIconOnly);
        button->setIconSize(QSize(20, 20));
    }
    listButton->setObjectName("rack.chooser");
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
    cableLayer = new CableLayer(this);
}

void RackWindow::Impl::localize()
{
    if (frontPanelTarget)
    {
        QString title = frontPanelDevice ? frontPanelDevice->name : QString{};
        if (title.isEmpty())
            if (const auto model = models.find(*frontPanelTarget); model != models.end())
                title = model->second.name;
        q->setWindowTitle(title.isEmpty() ? rackText("rack.front", "Front") : title);
        return;
    }
    const auto base = rackText("rack.title", "Rack");
    q->setWindowTitle(active() && !active()->path.isEmpty() ? base + QStringLiteral(" — ") + active()->path
                                                            : base);
    listButton->setToolTip(rackText("rack.locate", "Locate cabinet"));
    addButton->setToolTip(rackText("rack.addDevice", "Add device"));
    frontButton->setToolTip(rackText("rack.front", "Front"));
    rearButton->setToolTip(rackText("rack.rear", "Rear"));
    graphButton->setToolTip(rackText("rack.graph", "Node graph"));
    for (auto *button : {listButton, addButton, frontButton, rearButton, graphButton})
        button->setAccessibleName(button->toolTip());
    horizontal->setAccessibleName(rackText("rack.cabinets", "Cabinets"));
}

void RackWindow::Impl::applyStyle()
{
    extDisconnectedColor = C::themeTokenColor(QStringLiteral("module-winjacknexus-patchbay"),
                                              QStringLiteral("rack-ext-disconnected"), style.danger);
    extConnectedColor = C::themeTokenColor(QStringLiteral("module-winjacknexus-patchbay"),
                                           QStringLiteral("rack-ext-connected"), style.success);
    if (frontPanelTarget)
        return;
    for (auto *button : {listButton, addButton, frontButton, rearButton, graphButton})
        style.apply(button);
    addButton->setIcon(style.icon(Icon::addDevice));
    frontButton->setIcon(style.icon(Icon::front));
    rearButton->setIcon(style.icon(Icon::rear));
    graphButton->setIcon(style.icon(Icon::graph));
    listButton->setIcon(style.icon(Icon::rack));
}

void RackWindow::Impl::chooser()
{
    QMenu menu(q);
    for (int i = 0; i < int(cabinets.size()); ++i)
    {
        const auto &cabinet = cabinets[i];
        const auto label = rackNumber(i) + QStringLiteral("    ") + QString(cabinet.depth * 2, ' ') +
                           (cabinet.depth ? QStringLiteral("└ ") : QString{}) +
                           QString(cabinet.path).replace("&", "&&");
        auto *action = menu.addAction(label);
        action->setData(QString::fromStdString(cabinet.context));
        action->setCheckable(true);
        action->setChecked(current == cabinet.context);
        QObject::connect(action, &QAction::triggered, q, [this, context = cabinet.context] {
            if (session && session->openWindow)
                session->openWindow(context);
        });
    }
    if (!menu.isEmpty())
        menu.addSeparator();
    auto *openMode = menu.addMenu(rackText("rack.openMode", "Open racks in"));
    openMode->setObjectName("rack.openMode");
    auto *group = new QActionGroup(openMode);
    group->setExclusive(true);
    const bool inTabs = UI::ApplicationSettings::instance().rackOpenInTabs();
    auto *newTab = openMode->addAction(rackText("rack.newTab", "Open in new tab"));
    newTab->setObjectName("rack.newTab");
    newTab->setCheckable(true);
    newTab->setChecked(inTabs);
    group->addAction(newTab);
    QObject::connect(newTab, &QAction::triggered, q,
                     [] { UI::ApplicationSettings::instance().setRackOpenInTabs(true); });
    auto *newWindow = openMode->addAction(rackText("rack.newWindow", "Open in new window"));
    newWindow->setObjectName("rack.newWindow");
    newWindow->setCheckable(true);
    newWindow->setChecked(!inTabs);
    group->addAction(newWindow);
    QObject::connect(newWindow, &QAction::triggered, q,
                     [] { UI::ApplicationSettings::instance().setRackOpenInTabs(false); });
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
    if (frontPanelTarget)
    {
        synchronizeFrontPanel();
        return;
    }
    session->refresh();
    if (!dirty && revision == session->revision())
        return;
    const bool project = generation != session->generation();
    generation = session->generation();
    revision = session->revision();
    if (project)
        closeFrontPanels();
    else
        for (auto it = frontPanels.begin(); it != frontPanels.end();)
        {
            const auto *device = session->device(it->first.context, it->first.device);
            if (!it->second || !device || !device->online)
            {
                if (it->second)
                    it->second->close();
                it = frontPanels.erase(it);
            }
            else
                ++it;
        }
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
        if (project)
        {
            const QSignalBlocker block(horizontal);
            horizontal->setValue(0);
        }
        currentIndex = -1;
        select(current);
        discoverPanels();
        localize();
        graphButton->setEnabled(active() != nullptr);
        addButton->setEnabled(active() != nullptr);
        listButton->setEnabled(!cabinets.empty());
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

void RackWindow::Impl::synchronizeFrontPanel()
{
    session->refresh();
    if (!dirty && revision == session->revision())
        return;
    const bool project = generation != 0 && generation != session->generation();
    generation = session->generation();
    revision = session->revision();
    const auto closePanel = [&] {
        strips.clear();
        resetControls();
        frontPanelDevice.reset();
        dirty = false;
        q->close();
    };
    if (project)
    {
        closePanel();
        return;
    }
    const auto key = *frontPanelTarget;
    const auto *targetDevice = session->device(key.context, key.device);
    if (!targetDevice || !targetDevice->online)
    {
        closePanel();
        return;
    }
    if (!dirty && frontPanelDevice && *frontPanelDevice == *targetDevice)
        return;
    std::map<ControlKey, int> offsets;
    for (const auto &[control, widget] : controls)
        if (auto *bar = qobject_cast<QScrollBar *>(widget))
            offsets[control] = bar->value();
    strips.clear();
    resetControls();
    frontPanelDevice = *targetDevice;
    PanelModel model;
    if (!model.loadFrontPanel(session, key.context, *frontPanelDevice))
    {
        closePanel();
        return;
    }
    models.emplace(key, std::move(model));
    dirty = false;
    layoutFrontPanel();
    localize();
    if (!offsets.empty())
    {
        for (const auto &[control, value] : offsets)
            if (const auto found = controls.find(control); found != controls.end())
                if (auto *bar = qobject_cast<QScrollBar *>(found->second))
                {
                    const QSignalBlocker block(bar);
                    bar->setValue(value);
                }
        layoutFrontPanel();
    }
}

void RackWindow::Impl::layoutFrontPanel()
{
    if (layingOut || !frontPanelTarget || !frontPanelDevice)
        return;
    const auto key = *frontPanelTarget;
    const auto modelIt = models.find(key);
    if (modelIt == models.end() || !modelIt->second.panel)
        return;
    layingOut = true;
    placed.clear();
    strips.clear();
    geometryChanged = true;
    panels.dirty = true;
    const int margin = style.gap;
    const int panelHeight = Style::pluginHeight + (modelIt->second.panel->rows - 1) * panelRowHeight;
    const int contentHeight = std::max(1, q->height() - 2 * margin);
    auto *vbar = scroll({key, 0, 1}, Qt::Vertical, panelHeight, contentHeight, Style::pitch * 3);
    vbar->setAccessibleName(rackText("rack.front", "Front"));
    const int barSpace = vbar->maximum() ? Style::bar + 4 : 0;
    const int contentWidth = std::max(1, q->width() - 2 * margin - barSpace);
    const QRect clip(margin, margin, contentWidth, contentHeight);
    if (vbar->maximum())
        place(vbar, {clip.right() + 4, margin, Style::bar, contentHeight}, q->rect());
    auto [input, output] = banks(*frontPanelDevice, false);
    const auto nonAudio = [](const Socket *port) { return port->kind != Core::PortKind::audio; };
    std::erase_if(input.ports, nonAudio);
    std::erase_if(output.ports, nonAudio);
    const int railPad = physical ? style.railWidth : 0;
    const QRect rect(margin + railPad, margin - vbar->value(), std::max(1, contentWidth - 2 * railPad),
                     panelHeight);
    Strip strip{key, 0, 0, &*frontPanelDevice, 0, rect, clip, std::move(input), std::move(output)};
    strip.segments = 1;
    strip.panelDevice = true;
    strip.instrument = modelIt->second.instrument;
    placePanel(strip, modelIt->second);
    placePower(strip, rect.right() - 10, rect.y() + 10);
    strips.push_back(std::move(strip));
    for (const auto &[control, widget] : controls)
        if (!placed.contains(widget))
            widget->hide();
    layingOut = false;
}

void RackWindow::Impl::openEditor(const Key &key)
{
    if (!session)
        return;
    const auto *device = session->device(key.context, key.device);
    if (!device)
        return;
    auto target = ParameterModel::EditorTarget::unavailable;
    if (const auto model = models.find(key); model != models.end())
        target = model->second.editorTarget(*device);
    else if (device->online && device->editor)
        target = ParameterModel::EditorTarget::module;
    if (target == ParameterModel::EditorTarget::frontPanel)
    {
        openFrontPanel(key);
        return;
    }
    if (target == ParameterModel::EditorTarget::module && session->showEditor &&
        session->showEditor(key.context, key.device))
        return;
    notify(rackText("rack.noEditor", "Editor unavailable"));
}

void RackWindow::Impl::openFrontPanel(const Key &key)
{
    if (auto it = frontPanels.find(key); it != frontPanels.end() && it->second)
    {
        auto *window = it->second.data();
        if (window->isMinimized())
            window->showNormal();
        else
            window->show();
        window->raise();
        window->activateWindow();
        return;
    }
    auto *window = new RackWindow(session, key.context, key.device);
    if (!window->d->models.contains(key) || !window->d->models.at(key).panel)
    {
        delete window;
        notify(rackText("rack.noEditor", "Editor unavailable"));
        return;
    }
    frontPanels[key] = window;
    window->show();
    window->raise();
    window->activateWindow();
}

void RackWindow::Impl::closeFrontPanels()
{
    auto open = std::move(frontPanels);
    frontPanels.clear();
    for (auto &[key, window] : open)
        if (window)
            window->close();
}

void RackWindow::Impl::layout()
{
    if (frontPanelTarget)
    {
        layoutFrontPanel();
        return;
    }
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
    for (auto *button : {graphButton, rearButton, frontButton, addButton})
    {
        right -= 36;
        button->setGeometry(right, 8, 36, 32);
        right -= 6;
    }
    listButton->setGeometry(style.gap, 8, 36, 32);
    horizontal->setGeometry(style.gap, bottom() + 8, q->width() - 2 * style.gap, Style::bar);
    const int y = top() + Style::heading;
    const int height = std::max(1, bottom() - y);
    const int ioPitch = (rear ? Style::deviceHeight : Style::pluginHeight) + Style::gutter;
    const int stagePitch = Style::deviceHeight + Style::gutter;
    int extent = 0;
    columns.clear();
    if (const auto *cabinet = active())
    {
        const int group = currentIndex;
        const auto appendSegmented = [&](bool io, int deviceIndex, int count, auto segmentStep) {
            for (int first = 0; first < count;)
            {
                int end = first;
                int len = 0;
                while (end < count)
                {
                    const int step = segmentStep(end);
                    if (end > first && len + step > height + Style::gutter)
                        break;
                    len += step;
                    ++end;
                }
                Column col{group, io, first, end, len};
                col.deviceIndex = deviceIndex;
                columns.push_back(col);
                first = end;
            }
        };
        const int ioRows = int(deviceRows(cabinet->context, cabinet->boundary, true).size());
        appendSegmented(true, -1, ioRows, [ioPitch](int) { return ioPitch; });
        bool hasNormal = false;
        std::vector<int> children;
        for (int n = 0; n < int(cabinet->devices.size()); ++n)
        {
            const auto &device = cabinet->devices[n];
            if (!device.childContext.empty())
            {
                children.push_back(n);
                continue;
            }
            hasNormal = true;
            const int count = int(deviceRows(cabinet->context, device, false).size());
            const int size = deviceHeight(cabinet->context, device, count);
            if (count > 1 && size > height + Style::gutter)
            {
                const bool mixer = !rear && mixerDevice(device);
                const bool plugin = pluginDevice(device);
                appendSegmented(false, n, count, [mixer, plugin, stagePitch](int segment) {
                    if (mixer)
                        return 16 * Style::pitch;
                    if (segment == 0 && plugin)
                        return Style::pluginHeight + Style::gutter;
                    return stagePitch;
                });
                continue;
            }
            if (columns.empty() || columns.back().io || columns.back().deviceIndex >= 0 ||
                (columns.back().length && columns.back().length + size > height + Style::gutter))
                columns.push_back({group, false, n, n});
            columns.back().length += size;
            columns.back().end = n + 1;
        }
        if (!hasNormal && children.empty())
            columns.push_back({group, false});
        for (const int n : children)
        {
            const auto &device = cabinet->devices[n];
            const int childRows = int(deviceRows(cabinet->context, device, false).size());
            appendSegmented(true, n, childRows, [stagePitch](int) { return stagePitch; });
        }
        for (auto &column : columns)
        {
            column.offset = extent;
            extent += stride();
        }
    }
    const int position = horizontal->value();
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
        const int part = i;
        const int length = std::max(0, column.length - Style::gutter);
        column.vertical =
            scroll({key, part, column.io ? 1 : 2}, Qt::Vertical, length, height, Style::pitch * 3);
        auto *bar = column.vertical;
        bar->setAccessibleName(cabinet.path + " / " + QString::number(part + 1));
        if (bar->maximum())
            place(bar, {column.content.right() + 1, y, std::min(style.gap, Style::bar), height}, q->rect());
        int next = y - bar->value();
        if (column.io || column.deviceIndex >= 0)
        {
            if (column.deviceIndex >= 0)
                placeDevice(cabinet, cabinet.devices[column.deviceIndex], i, column.deviceIndex,
                            column.content, next);
            else
                placeDevice(cabinet, cabinet.boundary, i, -1, column.content, next);
        }
        else
            for (int n = column.first; n < column.end; ++n)
            {
                const auto &device = cabinet.devices[n];
                if (!device.childContext.empty())
                    continue;
                placeDevice(cabinet, device, i, n, column.content, next);
                next += deviceHeight(cabinet.context, device,
                                     int(deviceRows(cabinet.context, device, false).size()));
            }
        column.occupied = y - bar->value() + column.length;
    }
    if (rear)
    {
        // The keyboard order follows the graph, independent of scroll offsets.
        const auto append = [this](const Device &device) {
            for (const auto &socket : device.sockets)
                if (jacks.contains(socket.key))
                    socketOrder.push_back(socket.key);
        };
        if (const auto *cabinet = active())
        {
            append(cabinet->boundary);
            for (const auto &device : cabinet->devices)
                append(device);
        }
    }
    for (const auto &[key, widget] : controls)
        if (!placed.contains(widget))
            widget->hide();
    if (cableLayer)
    {
        const auto area = viewport();
        if (rear && !area.isEmpty())
        {
            if (cableLayer->geometry() != area)
                cableLayer->setGeometry(area);
            if (!cableLayer->isVisible())
                cableLayer->show();
            cableLayer->raise();
        }
        else if (cableLayer->isVisible())
        {
            cableLayer->hide();
        }
    }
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
    const auto *cabinet = active();
    if (!session->request || !cabinet)
        return;
    for (const auto &device : cabinet->devices)
    {
        if (!device.online || !device.childContext.empty() || pluginDevice(device) || device.splitter ||
            mixerDevice(device) || !device.deckId.isEmpty() || device.plugin == "mod_midi_matrix" ||
            device.plugin == "mod_midi_spilit")
            continue;
        const auto caps = session->request(cabinet->context, device.id, {{"op", "caps"}});
        if (caps.value("ok").toBool() && caps.value("protocol").toInt() == 1 &&
            caps.value("panelLayout").toInt() == 1)
            models[{cabinet->context, device.id}].load(session, cabinet->context, device, caps);
    }
}

int RackWindow::Impl::deviceHeight(const Id &context, const Device &device, int count) const
{
    if (!rear)
    {
        const auto model = models.find({context, device.id});
        if (model != models.end())
            return Style::pluginHeight + Style::gutter +
                   (usesNodePanel(model->second) ? (model->second.panel->rows - 1) * panelRowHeight : 0);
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
    int inputs = 0, outputs = 0, midiInputs = 0, midiOutputs = 0;
    for (size_t i = 0; i < device.sockets.size(); i += io ? 2 : 1)
    {
        const auto &port = device.sockets[i];
        if (port.kind == Core::PortKind::midi)
            port.output ? ++midiOutputs : ++midiInputs;
        else
            port.output ? ++outputs : ++inputs;
    }
    if (io)
    {
        if (rear)
        {
            result = PortRow::separate(panelWidth, inputs, outputs, 28, jackPitch, midiInputs, midiOutputs);
            return result;
        }
        // Front I/O: segment 0 is always the system load panel, followed by
        // sequential input banks and then sequential output banks.
        result.push_back({{}, {}, panelWidth / 2});
        if (inputs || outputs || midiInputs || midiOutputs)
        {
            const int pitch = std::max(
                26, QFontMetrics(style.font(Face::readout)).horizontalAdvance(QStringLiteral("-71.9")) + 2);
            const auto banks =
                PortRow::separate(panelWidth, inputs, outputs, 32, pitch, midiInputs, midiOutputs);
            result.insert(result.end(), banks.begin(), banks.end());
        }
        return result;
    }
    int controlWidth = 0;
    if (!rear && device.online && !device.deckId.isEmpty())
        if (const auto *entry = ControlDeck::Service::instance().find(device.deckId); entry && !entry->peak)
            controlWidth = entry->sound ? 0 : 94;
    const int pitch =
        rear ? jackPitch
             : std::max(26, QFontMetrics(style.font(Face::readout)).horizontalAdvance("-71.9") + 1);
    result =
        !device.childContext.empty()
            ? PortRow::separate(panelWidth, inputs, outputs, rear ? 28 : 64, pitch, midiInputs, midiOutputs)
            : PortRow::paired(panelWidth, inputs + midiInputs, outputs + midiOutputs, rear ? 28 : 64, pitch,
                              controlWidth);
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
    const bool segmented = column.io || column.deviceIndex >= 0;
    const int first = segmented ? column.first : 0;
    const int end = segmented ? column.end : count;
    const bool frontIo = io && !rear;
    for (int segment = first; segment < end; ++segment)
    {
        const int h = combined ? deviceHeight(cabinet.context, device, count) - Style::gutter
                      : frontIo                              ? Style::pluginHeight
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
                    if (usesNodePanel(model->second) && model->second.panel->rows > 1)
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
    if (strip.stageBox())
    {
        const auto child = strip.device->childContext;
        auto *enter = add(Icon::rack, rackText("rack.enterChild", "Open child rack"), [this, child] {
            if (session->openWindow)
                session->openWindow(child);
        });
        enter->setObjectName("rack.enterChild");
        enter->setProperty("rack.context", QString::fromStdString(child));
        auto *find = add(Icon::graph, rackText("rack.find", "Locate in graph"), [this, key] {
            if (session->showGraph)
                session->showGraph(key.context, key.device);
        });
        find->setObjectName("rack.findChild");
        find->setProperty("rack.context", QString::fromStdString(child));
        placePower(strip, right, top);
        return;
    }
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
    if (strip.plugin() && !usesNodePanel(models.at(key)))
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
        auto target = ParameterModel::EditorTarget::unavailable;
        if (strip.plugin())
        {
            if (const auto model = models.find(key); model != models.end())
                target = model->second.editorTarget(*strip.device);
        }
        else if (strip.device->online && strip.device->editor)
        {
            target = ParameterModel::EditorTarget::module;
        }
        const bool canOpen = target != ParameterModel::EditorTarget::unavailable;
        const QString caption = target == ParameterModel::EditorTarget::frontPanel
                                    ? rackText("rack.front", "Front")
                                : canOpen ? rackText("rack.editor", "Open editor")
                                          : rackText("rack.noEditor", "Editor unavailable");
        auto *editor = add(Icon::editor, caption, [this, key] { openEditor(key); });
        editor->setToolTip(caption);
        editor->setAccessibleName(caption);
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

void RackWindow::Impl::menu(Key key, const QPoint &point)
{
    const auto *device = session->device(key.context, key.device);
    if (!device)
        return;
    const auto childContext = device->childContext;
    QMenu menu(q);
    QAction *detect = nullptr;
    QAction *remove = nullptr;
    if (!device->online)
    {
        detect = menu.addAction(rackText("action.redetect", "Detect again"));
        remove = menu.addAction(rackText("rack.deleteDevice", "Delete device"));
        menu.addSeparator();
    }
    QAction *enterChild = nullptr;
    if (!device->childContext.empty())
        enterChild = menu.addAction(rackText("rack.enterChild", "Open child rack"));
    auto *graph = menu.addAction(rackText("rack.find", "Locate in graph"));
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
    if (choice == enterChild && session->openWindow)
        session->openWindow(childContext);
    if (choice == graph && session->showGraph)
        session->showGraph(key.context, key.device == "@io" ? Id{} : key.device);
}
