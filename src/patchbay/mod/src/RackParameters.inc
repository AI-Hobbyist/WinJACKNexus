// SPDX-License-Identifier: AGPL-3.0-only
void RackWindow::Impl::displayParameter(QWidget *widget, const Parameter &parameter)
{
    const auto text = parameter.formatted();
    if (auto *power = qobject_cast<QToolButton *>(widget))
    {
        const bool enabled = parameter.bypass ? parameter.value < 0.5 : parameter.value >= 0.5;
        power->setChecked(enabled);
        const auto state = enabled ? rackText("rack.on", "On") : rackText("rack.off", "Off");
        power->setAccessibleDescription(state);
        power->setToolTip(power->accessibleName() + "  /  " + state + "\nID " + parameter.id + "  " +
                          parameter.group);
        return;
    }
    const QSignalBlocker block(widget);
    if (auto *knob = dynamic_cast<C::ConsoleKnob *>(widget))
    {
        if (knob->value() != parameter.value || knob->property("wjn.formattedReadout").toString() != text)
        {
            knob->setProperty("wjn.formattedReadout", text);
            knob->setValue(parameter.value);
        }
    }
    else if (auto *choice = qobject_cast<C::ChoiceField *>(widget))
        choice->setCurrentIndex(qRound(parameter.value * parameter.steps));
    widget->setAccessibleDescription(text);
    widget->setToolTip(parameter.name + "  /  " + text + "\nID " + parameter.id + "  " + parameter.group +
                       "  " + parameter.range);
}

void RackWindow::Impl::endGesture()
{
    if (!gesture)
        return;
    const auto found = models.find(gesture->first);
    if (found != models.end())
        found->second.call({{"op", "end"}, {"id", gesture->second}});
    gesture.reset();
}

bool RackWindow::Impl::setParameter(const Key &key, const QString &id, double value)
{
    auto found = models.find(key);
    if (found == models.end() || !found->second.available)
        return false;
    auto &model = found->second;
    const bool discrete = !gesture || gesture->first != key || gesture->second != id;
    if (discrete)
        model.call({{"op", "begin"}, {"id", id}});
    const bool committed = model.change(id, value);
    if (discrete)
        model.call({{"op", "end"}, {"id", id}});
    if (!committed)
        notify(rackText("rack.paramRejected", "The plug-in rejected this edit. Current value restored."));
    if (auto *parameter = model.find(id))
        for (const auto &[control, widget] : controls)
            if (control.key == key &&
                (control.role == 51 || control.role == frontPowerRole || control.role == rearPowerRole) &&
                widget->property("rack.parameter").toString() == id)
                displayParameter(widget, *parameter);
    return committed;
}

void RackWindow::Impl::placeParameters(Strip &strip)
{
    const Key key = strip.key;
    auto &model = models.at(key);
    strip.instrument = model.instrument;
    const auto r = strip.rect;
    const auto count = int(model.mappings.size());
    const auto area = strip.parameterRect();
    const int capacity = std::max(1, area.width() / 82);
    auto *bar = scroll({key, 0, 52}, Qt::Horizontal, count, capacity, 1);
    bar->setAccessibleName(rackText("rack.parameters", "All parameters"));
    if (bar->maximum())
        place(bar, {area.x() + 7, r.bottom() - Style::bar - 9, area.width() - 14, Style::bar}, strip.clip);
    const int first = bar->value();
    const auto pitch = area.width() / capacity;
    for (int i = first; i < std::min(first + capacity, count); ++i)
    {
        const auto &knob = model.mappings[i];
        auto *entry = model.resolve(knob);
        auto caption = knob.label;
        if (caption.isEmpty())
            caption = entry ? entry->name : "ID " + knob.parameter;
        const auto center = area.left() + pitch * (i - first) + pitch / 2;
        const auto title = QRect(center - pitch / 2, r.top() + 69, pitch, 20);
        auto &label = controls[{key, i, 50}];
        if (!label)
        {
            const auto font = style.font(Face::label, true);
            const QFontMetrics metrics(font);
            auto visibleName = caption.simplified();
            if (knob.label.isEmpty() && strip.device->plugin.startsWith("native/") &&
                metrics.horizontalAdvance(visibleName) > pitch - 5)
                visibleName = visibleName.section(QStringLiteral(" ("), 0, 0);
            auto *titleWidget =
                new C::TextLabel(metrics.elidedText(visibleName, Qt::ElideRight, pitch - 5), q);
            usePanelBackground(titleWidget);
            titleWidget->setTextFormat(Qt::PlainText);
            titleWidget->setWordWrap(false);
            titleWidget->setObjectName("rack.mapping");
            titleWidget->setProperty("rack.client", QString::fromStdString(key.device));
            titleWidget->setProperty("rack.parameter", knob.parameter);
            titleWidget->setAlignment(Qt::AlignCenter);
            titleWidget->setFont(style.font(Face::label, true));
            titleWidget->setToolTip(
                caption + "\n" + rackText("rack.pinHint", "Drag to reorder. Right-click to edit or remove."));
            titleWidget->setAccessibleName(caption);
            titleWidget->setFocusPolicy(Qt::StrongFocus);
            titleWidget->setCursor(Qt::OpenHandCursor);
            titleWidget->installEventFilter(q);
            label = titleWidget;
        }
        place(label, title, strip.clip);
        auto &control = controls[{key, i, 51}];
        if (!control)
        {
            const auto id = knob.parameter;
            if (entry && entry->list && !entry->choices.isEmpty())
            {
                auto *choice = new C::ChoiceField(q);
                choice->addItems(entry->choices);
                choice->setFixedSize(pitch - 6, 28);
                QObject::connect(choice, &QComboBox::activated, q,
                                 [this, key, id, steps = entry->steps](int index) {
                                     setParameter(key, id, double(index) / steps);
                                 });
                control = choice;
            }
            else if (entry && entry->steps == 1)
            {
                auto *toggle = style.powerButton(q);
                toggle->setFixedSize(Style::actionSize, Style::actionSize);
                QObject::connect(toggle, &QToolButton::clicked, q,
                                 [this, key, id, bypass = entry->bypass](bool state) {
                                     if (setParameter(key, id, state != bypass ? 1 : 0))
                                         playPowerSound(state);
                                 });
                control = toggle;
            }
            else
            {
                auto *dial = new C::ConsoleKnob("patchbay", {0, 1, entry ? entry->value : 0.0, 4}, false, q);
                usePanelBackground(dial);
                dial->setFont(style.font(Face::readout));
                dial->setProperty("wjn.normalizedStep", entry && entry->steps ? 1.0 / entry->steps : 0.01);
                if (entry)
                    dial->onChanged([this, key, id](double value) { setParameter(key, id, value); });
                else
                {
                    dial->setProperty("wjn.formattedReadout", QStringLiteral("—"));
                    dial->setToolTip(
                        rackText("rack.missingPin", "Parameter unavailable. Rebind this mapping."));
                }
                control = dial;
            }
            control->setObjectName("rack.parameter");
            control->setProperty("rack.parameter", knob.parameter);
            control->setProperty("rack.client", QString::fromStdString(key.device));
            control->setAccessibleName(caption);
            control->installEventFilter(q);
        }
        control->setEnabled(entry && model.available);
        if (entry)
            displayParameter(control, *entry);
        place(control,
              {center - control->width() / 2, r.y() + 91 + (64 - control->height()) / 2, control->width(),
               control->height()},
              strip.clip);
    }
}

void RackWindow::Impl::updateParameters()
{
    for (auto &[key, model] : models)
    {
        if (!model.available)
        {
            // The editor and parameter reads share a dispatcher. Keep the last
            // display while it is busy, and never send edits via a stale model.
            if (!model.failure.isValid())
            {
                model.failure.start();
                model.retryAt = 200;
            }
            const auto elapsed = model.failure.elapsed();
            if (elapsed < model.retryAt)
                continue;
            const auto *device = session->device(key.context, key.device);
            if (!device || !device->online)
                continue;
            PanelModel fresh;
            if (fresh.load(session, key.context, *device))
            {
                const bool rebuild = model.failedRead.isEmpty() || model.generation != fresh.generation ||
                                     model.revision != fresh.revision || model.plugin != fresh.plugin;
                if (rebuild || fresh.refresh(model.failedRead))
                {
                    if (model.reported &&
                        status == rackText("rack.paramUnavailable", "Parameter controls unavailable"))
                        status.clear();
                    if (!rebuild)
                        fresh.mappings = model.mappings;
                    if (rebuild || model.reported)
                        dirty = true;
                    model = std::move(fresh);
                    continue;
                }
            }
            if (elapsed >= 1000 && !model.reported)
            {
                model.reported = true;
                for (const auto &[control, widget] : controls)
                    if (control.key == key && widget->property("rack.parameter").isValid())
                        widget->setEnabled(false);
                notify(rackText("rack.paramUnavailable", "Parameter controls unavailable"));
            }
            model.retryAt = model.failure.elapsed() + (model.reported ? 1000 : 250);
            continue;
        }
        QJsonArray ids;
        std::vector<QWidget *> visible;
        for (const auto &[control, widget] : controls)
            if (control.key == key &&
                (control.role == 51 || control.role == frontPowerRole || control.role == rearPowerRole) &&
                widget->isVisible() && widget->isEnabled() && widget->property("rack.parameter").isValid())
            {
                ids.append(widget->property("rack.parameter").toString());
                visible.push_back(widget);
            }
        if (ids.isEmpty())
            continue;
        if (!model.refresh(ids))
        {
            if (gesture && gesture->first == key)
                endGesture();
            model.failedRead = ids;
            model.failure.start();
            model.retryAt = 200;
            continue;
        }
        for (auto *widget : visible)
        {
            auto *entry = model.find(widget->property("rack.parameter").toString());
            if (entry)
                displayParameter(widget, *entry);
        }
    }
}

void RackWindow::Impl::applyMappings(const Key &key, const std::vector<Mapping> &knobs)
{
    if (!session || session->generation() != generation)
        return;
    auto *device = session->device(key.context, key.device);
    if (!device)
        return;
    auto layout = device->layout;
    layout.custom = true;
    layout.knobs = knobs;
    session->setLayout(key.context, key.device, layout);
}

void RackWindow::Impl::pinMenu(const Key &key, int index, QPoint point)
{
    QMenu menu(q);
    auto *edit = menu.addAction(rackText("rack.rebind", "Rename or rebind"));
    auto *remove = menu.addAction(rackText("rack.removeKnob", "Remove component"));
    const auto identity = generation;
    auto *chosen = menu.exec(point);
    if (!chosen || identity != generation || !models.contains(key))
        return;
    auto pins = models.at(key).mappings;
    if (index < 0 || index >= int(pins.size()))
        return;
    if (chosen == edit)
        parameters(key, true, index);
    else if (chosen == remove)
    {
        pins.erase(pins.begin() + index);
        applyMappings(key, pins);
    }
}

bool RackWindow::Impl::parameterEvent(QObject *object, QEvent *event)
{
    if (event->type() != QEvent::ContextMenu && event->type() != QEvent::MouseButtonPress &&
        event->type() != QEvent::MouseButtonRelease && event->type() != QEvent::FocusOut &&
        event->type() != QEvent::KeyPress)
        return false;
    const auto found = std::find_if(controls.begin(), controls.end(), [&](const auto &item) {
        return item.second == object && (item.first.role == 50 || item.first.role == 51);
    });
    if (found == controls.end())
        return false;
    const auto control = found->first;
    const auto key = control.key;
    const auto index = control.segment;
    auto *widget = found->second;
    if (event->type() == QEvent::ContextMenu)
    {
        pinMenu(key, index, static_cast<QContextMenuEvent *>(event)->globalPos());
        return true;
    }
    if (event->type() == QEvent::KeyPress && control.role == 50)
    {
        const int code = static_cast<QKeyEvent *>(event)->key();
        if (code == Qt::Key_Enter || code == Qt::Key_Return)
        {
            pinMenu(key, index, widget->mapToGlobal(widget->rect().center()));
            return true;
        }
    }
    if (event->type() == QEvent::MouseButtonPress)
    {
        auto *mouse = static_cast<QMouseEvent *>(event);
        if (mouse->button() != Qt::LeftButton)
            return false;
        if (control.role == 50)
        {
            draggingPin = control;
            pinStart = q->mapFromGlobal(mouse->globalPosition().toPoint());
            return true;
        }
        if (models.at(key).available && dynamic_cast<C::ConsoleKnob *>(widget) &&
            mouse->pos().y() < widget->height() - 20)
        {
            endGesture();
            const auto id = widget->property("rack.parameter").toString();
            gesture = std::make_pair(key, id);
            models.at(key).call({{"op", "begin"}, {"id", id}});
        }
    }
    else if (event->type() == QEvent::MouseButtonRelease || event->type() == QEvent::FocusOut)
    {
        endGesture();
        if (draggingPin && event->type() == QEvent::MouseButtonRelease)
        {
            const auto point =
                q->mapFromGlobal(static_cast<QMouseEvent *>(event)->globalPosition().toPoint());
            draggingPin.reset();
            if ((point - pinStart).manhattanLength() < QApplication::startDragDistance())
                return true;
            for (const auto &[target, item] : controls)
                if (target.key == key && target.role == 50 && item->isVisible() &&
                    item->geometry().contains(point))
                {
                    auto pins = models.at(key).mappings;
                    auto pin = pins[index];
                    pins.erase(pins.begin() + index);
                    pins.insert(pins.begin() + target.segment, pin);
                    applyMappings(key, pins);
                    return true;
                }
        }
    }
    return false;
}

void RackWindow::Impl::parameters(Key key, bool add, int replace)
{
    const auto *device = session->device(key.context, key.device);
    if (!device)
        return;
    ParameterModel model;
    if (!model.load(session, key.context, *device))
    {
        notify(rackText("rack.paramUnavailable", "Parameter controls unavailable"));
        return;
    }
    QDialog dialog(q);
    dialog.setObjectName("rack.parameterBrowser");
    dialog.setWindowTitle(
        (add ? rackText("rack.addKnob", "Add component") : rackText("rack.parameters", "All parameters")) +
        "   ·   " + model.name);
    dialog.resize(QSize(1060, 584).boundedTo(q->screen()->availableGeometry().size() - QSize(64, 84)));
    auto *root = new QVBoxLayout(&dialog);
    auto *group = new QHBoxLayout;
    const auto path = std::find_if(cabinets.begin(), cabinets.end(),
                                   [&](const auto &c) { return c.context == key.context; });
    group->addWidget(
        new C::TextLabel((path == cabinets.end() ? QString{} : path->path + "  /  ") + model.name, &dialog),
        1);
    auto *groups = new C::ChoiceField(&dialog);
    groups->addItem(rackText("rack.groups", "All groups"));
    groups->setMinimumWidth(std::max(148, groups->fontMetrics().horizontalAdvance(groups->itemText(0)) + 58));
    group->addWidget(groups);
    root->addLayout(group);
    auto *search = new C::SearchField(&dialog);
    search->setObjectName("rack.parameterSearch");
    search->setPlaceholderText(rackText("rack.search", "Search by parameter name, group or ID"));
    root->addWidget(search);
    auto *table = new C::TableField(&dialog);
    table->setObjectName("rack.parameterTable");
    table->setColumnCount(5);
    table->setHorizontalHeaderLabels({"ID", rackText("rack.parameter", "Parameter"),
                                      rackText("rack.value", "Current value"), rackText("rack.type", "Type"),
                                      rackText("rack.status", "Status")});
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    table->verticalHeader()->hide();
    table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    table->horizontalHeader()->setMinimumSectionSize(78);
    table->setColumnWidth(0, 136);
    table->setColumnWidth(4, 106);
    auto *body = new QHBoxLayout;
    body->addWidget(table, 1);
    root->addLayout(body, 1);

    auto *panel = new C::GroupPanel(rackText("rack.preview", "Mapping preview"), &dialog);
    panel->setFixedWidth(std::clamp(dialog.width() / 3, 220, 320));
    body->addWidget(panel);
    auto *details = new QVBoxLayout(panel);
    auto *caption = new C::TextLabel(panel);
    caption->setFont(style.font(Face::title, true));
    caption->setTextFormat(Qt::PlainText);
    caption->setWordWrap(true);
    usePanelBackground(caption);
    details->addWidget(caption);
    auto *dial = new C::ConsoleKnob("patchbay", {0, 1, 0, 4}, false, panel);
    dial->setObjectName("rack.previewDial");
    usePanelBackground(dial);
    auto *power = style.powerButton(panel);
    auto *choice = new C::ChoiceField(panel);
    choice->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    const std::array<QWidget *, 3> examples{dial, power, choice};
    for (auto *control : examples)
    {
        control->setFocusPolicy(Qt::NoFocus);
        control->setAttribute(Qt::WA_TransparentForMouseEvents);
        details->addWidget(control, 0, Qt::AlignHCenter);
        control->hide();
    }
    auto *preview = new C::TextLabel(panel);
    preview->setObjectName("rack.parameterDetails");
    preview->setTextFormat(Qt::PlainText);
    preview->setWordWrap(true);
    usePanelBackground(preview);
    details->addWidget(preview);
    auto *alias = new C::TextField(panel);
    alias->setObjectName("rack.parameterAlias");
    alias->setPlaceholderText(rackText("rack.alias", "Display name (optional)"));
    if (replace >= 0 && replace < int(model.mappings.size()))
        alias->setText(model.mappings[replace].label);
    details->addWidget(alias);
    details->addStretch(1);
    auto *hint = new C::TextLabel(
        rackText(
            "rack.previewHint",
            "Select a parameter to preview its current value. Adding or removing a mapping keeps the device settings unchanged."),
        panel);
    hint->setWordWrap(true);
    usePanelBackground(hint);
    details->addWidget(hint);
    auto *buttons = new C::DialogButtonBar(QDialogButtonBox::Cancel, &dialog);
    auto *apply = buttons->addButton(rackText("rack.addKnob", "Add component"), QDialogButtonBox::AcceptRole);
    apply->setEnabled(false);
    apply->setObjectName("rack.applyMapping");
    alias->setEnabled(false);
    root->addWidget(buttons);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);

    auto existing = [&](const Parameter &entry) {
        for (int i = 0; i < int(model.mappings.size()); ++i)
            if (model.resolve(model.mappings[i]) == &entry)
                return i;
        return -1;
    };
    const auto filter = [&] {
        const auto query = search->text().trimmed();
        for (int row = 0; row < table->rowCount(); ++row)
        {
            const auto &entry = model.entries[row];
            table->setRowHidden(
                row,
                (groups->currentIndex() > 0 && groups->currentText() != entry.group) ||
                    !(entry.name + " " + entry.group + " " + entry.id).contains(query, Qt::CaseInsensitive));
        }
        if (table->currentRow() >= 0 && table->isRowHidden(table->currentRow()))
        {
            table->setCurrentCell(-1, -1);
            apply->setEnabled(false);
        }
    };
    QObject::connect(search, &QLineEdit::textChanged, &dialog, filter);
    QObject::connect(groups, &QComboBox::currentIndexChanged, &dialog, filter);
    const auto append = [&] {
        const int start = table->rowCount();
        table->setRowCount(int(model.entries.size()));
        for (int row = start; row < table->rowCount(); ++row)
        {
            const auto &entry = model.entries[row];
            if (!entry.group.isEmpty() && groups->findText(entry.group) < 0)
                groups->addItem(entry.group);
            const QStringList cells{entry.id, entry.name, entry.formatted(), entry.kind(),
                                    !entry.writable        ? rackText("rack.readOnly", "Read only")
                                    : existing(entry) >= 0 ? rackText("rack.mapped", "Mapped")
                                                           : rackText("rack.available", "Available")};
            for (int col = 0; col < cells.size(); ++col)
            {
                auto *item = new QTableWidgetItem(cells[col]);
                item->setToolTip(cells[col].toHtmlEscaped());
                table->setItem(row, col, item);
            }
        }
        filter();
    };
    const auto previewCurrent = [&] {
        const int row = table->currentRow();
        if (row < 0 || row >= int(model.entries.size()) || table->isRowHidden(row))
        {
            caption->clear();
            preview->clear();
            alias->setEnabled(false);
            for (auto *example : examples)
                example->hide();
            apply->setEnabled(false);
            return;
        }
        const auto &entry = model.entries[row];
        const int match = existing(entry);
        apply->setEnabled(entry.writable && model.available);
        apply->setText(match >= 0 && match != replace ? rackText("rack.locateKnob", "Locate component")
                       : replace >= 0                 ? rackText("rack.updatePin", "Update mapping")
                                                      : rackText("rack.addKnob", "Add component"));
        const bool isList = entry.list && !entry.choices.isEmpty();
        const bool isSwitch = !isList && entry.steps == 1;
        const bool hasControl = entry.writable && model.available;
        caption->setText(entry.name);
        alias->setEnabled(hasControl && (match < 0 || match == replace));
        dial->setVisible(hasControl && !isList && !isSwitch);
        power->setVisible(hasControl && isSwitch);
        choice->setVisible(hasControl && isList);
        if (hasControl)
        {
            if (isList && choice->property("rack.parameter") != entry.id)
            {
                choice->clear();
                choice->addItems(entry.choices);
                choice->setProperty("rack.parameter", entry.id);
            }
            QWidget *example = isList     ? static_cast<QWidget *>(choice)
                               : isSwitch ? static_cast<QWidget *>(power)
                                          : dial;
            example->setAccessibleName(entry.name);
            displayParameter(example, entry);
        }
        QStringList rows{"ID    " + entry.id,
                         rackText("rack.value", "Current value") + "    " + entry.formatted()};
        if (!entry.range.isEmpty())
            rows.append(rackText("rack.range", "Range") + "    " + entry.range);
        if (!entry.group.isEmpty())
            rows.append(rackText("rack.group", "Group") + "    " + entry.group);
        rows.append(rackText("rack.type", "Type") + "    " + entry.kind());
        if (entry.steps > 1)
            rows.append(rackText("rack.positions", "{count} positions",
                                 {{"count", QString::number(qint64(entry.steps) + 1)}}));
        preview->setText(rows.join('\n'));
        table->item(row, 2)->setText(entry.formatted());
    };
    QObject::connect(table, &QTableWidget::itemSelectionChanged, &dialog, previewCurrent);
    QObject::connect(table, &QTableWidget::cellDoubleClicked, &dialog, [&] {
        if (apply->isEnabled())
            dialog.accept();
    });
    append();
    if (replace >= 0 && replace < int(model.mappings.size()))
        for (int i = 0; i < table->rowCount(); ++i)
            if (model.mappings[replace].parameter == model.entries[i].id)
                table->selectRow(i);
    QObject::connect(q, &UI::AnimatedWidget::animationFrameChanged, &dialog, [&] {
        if (generation != model.project || !session || !session->device(key.context, key.device))
        {
            dialog.reject();
            return;
        }
        if (int(model.entries.size()) < model.total)
        {
            if (!model.page())
            {
                dialog.reject();
                return;
            }
            append();
        }
        const int row = table->currentRow();
        if (row >= 0 && !table->isRowHidden(row))
        {
            if (!model.refresh({model.entries[row].id}))
                apply->setEnabled(false);
            previewCurrent();
        }
    });
    search->setFocus();
    if (dialog.exec() != QDialog::Accepted || model.project != generation || !model.available || !session ||
        !session->device(key.context, key.device))
        return;
    const int row = table->currentRow();
    if (row < 0 || row >= int(model.entries.size()) || !model.entries[row].writable)
        return;
    const auto &entry = model.entries[row];
    const int match = existing(entry);
    int index = match;
    if (match < 0 || match == replace)
    {
        auto pin = model.pin(entry, alias->text());
        if (replace >= 0 && replace < int(model.mappings.size()))
        {
            pin.id = model.mappings[replace].id;
            model.mappings[replace] = std::move(pin);
            index = replace;
        }
        else
        {
            index = int(model.mappings.size());
            model.mappings.push_back(std::move(pin));
        }
        applyMappings(key, model.mappings);
        synchronize();
    }
    if (auto bar = controls.find({key, 0, 52}); bar != controls.end())
        static_cast<QScrollBar *>(bar->second)->setValue(index);
    if (auto focus = controls.find({key, index, 51}); focus != controls.end())
        focus->second->setFocus(Qt::OtherFocusReason);
}
