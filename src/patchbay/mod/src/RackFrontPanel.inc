// SPDX-License-Identifier: AGPL-3.0-only
QWidget *RackWindow::Impl::parameterControl(const Key &key, Parameter *entry, const QString &type)
{
    const auto id = entry ? entry->id : QString{};
    if (type == "value")
    {
        auto *value = new C::TextLabel(q);
        usePanelBackground(value);
        value->setTextFormat(Qt::PlainText);
        value->setAlignment(Qt::AlignCenter);
        value->setFont(style.font(Face::readout));
        return value;
    }
    if (type == "meter")
    {
        auto *meter = new C::ProgressField(q);
        meter->setRange(0, 10000);
        meter->setFont(style.font(Face::readout));
        return meter;
    }
    if (type == "slider" || type == "fader")
    {
        auto *slider = new C::RangeSlider(type == "slider" ? Qt::Horizontal : Qt::Vertical, q);
        slider->setRange(0, entry->steps > 0 ? entry->steps : 10000);
        slider->setSingleStep(entry->steps > 0 ? 1 : 100);
        slider->setPageStep(std::max(1, slider->maximum() / 10));
        QObject::connect(slider, &QSlider::sliderPressed, q, [this, key, id] {
            endGesture();
            const auto model = models.find(key);
            if (model != models.end() && model->second.available)
            {
                gesture = std::make_pair(key, id);
                model->second.call({{"op", "begin"}, {"id", id}});
            }
        });
        QObject::connect(slider, &QSlider::sliderReleased, q, [this] { endGesture(); });
        QObject::connect(slider, &QSlider::valueChanged, q, [this, key, id, slider](int value) {
            setParameter(key, id, double(value) / slider->maximum());
        });
        return slider;
    }
    if (entry && entry->list && entry->steps > 0 && !entry->choices.isEmpty())
    {
        auto *choice = new C::ChoiceField(q);
        choice->addItems(entry->choices);
        QObject::connect(choice, &QComboBox::activated, q, [this, key, id, steps = entry->steps](int index) {
            setParameter(key, id, double(index) / steps);
        });
        return choice;
    }
    if (entry && entry->steps == 1)
    {
        auto *toggle = style.powerButton(q);
        toggle->setFixedSize(Style::actionSize, Style::actionSize);
        QObject::connect(toggle, &QToolButton::clicked, q,
                         [this, key, id, bypass = entry->bypass](bool state) {
                             if (setParameter(key, id, state != bypass ? 1 : 0))
                                 playPowerSound(state);
                         });
        return toggle;
    }
    auto *dial = new C::ConsoleKnob("patchbay", {0, 1, entry ? entry->value : 0.0, 4}, false, q);
    usePanelBackground(dial);
    dial->setFont(style.font(Face::readout));
    dial->setProperty("wjn.normalizedStep", entry && entry->steps ? 1.0 / entry->steps : 0.01);
    if (entry)
        dial->onChanged([this, key, id](double value) { setParameter(key, id, value); });
    else
    {
        dial->setProperty("wjn.formattedReadout", QStringLiteral("—"));
        dial->setToolTip(rackText("rack.missingPin", "Parameter unavailable. Rebind this mapping."));
    }
    return dial;
}

void RackWindow::Impl::placePanel(Strip &strip, PanelModel &model)
{
    const auto &panel = *model.panel;
    const auto &key = strip.key;
    const auto area = strip.parameterRect();
    const int width = std::max(area.width(), panel.columns * 86);
    auto *bar = scroll({key, 0, panelScrollRole}, Qt::Horizontal, width, area.width(), 86);
    bar->setAccessibleName(rackText("rack.parameters", "All parameters"));
    if (bar->maximum())
        place(bar, {area.x() + 7, area.bottom() - Style::bar - 9, area.width() - 14, Style::bar}, strip.clip);
    const auto clip = area.intersected(strip.clip);
    const auto x = [&](int column) { return area.left() + width * column / panel.columns - bar->value(); };
    const auto client = QString::fromStdString(key.device);
    for (int index = 0; index < int(panel.items.size()); ++index)
    {
        const auto &item = panel.items[index];
        const auto &cells = item.cells;
        const int left = x(cells.x());
        const QRect cell(left, area.y() + 60 + cells.y() * panelRowHeight, x(cells.right() + 1) - left,
                         cells.height() * panelRowHeight);
        if (!clip.intersects(cell))
            continue;
        auto *entry = item.type == "label" ? nullptr : model.find(item.parameter);
        const auto caption = item.label.isEmpty() ? entry->name : item.label;
        auto &title = controls[{key, index, panelCaptionRole}];
        if (!title)
        {
            auto *label = new C::TextLabel(q);
            usePanelBackground(label);
            label->setTextFormat(Qt::PlainText);
            label->setAlignment(Qt::AlignCenter);
            label->setFont(style.font(entry ? Face::label : Face::title, true));
            label->setObjectName("rack.panelLabel");
            label->setProperty("rack.client", client);
            label->setAccessibleName(caption);
            label->setToolTip(caption.toHtmlEscaped());
            title = label;
        }
        static_cast<C::TextLabel *>(title)->setText(
            title->fontMetrics().elidedText(caption.simplified(), Qt::ElideRight, cell.width() - 6));
        place(title, entry ? QRect(left, cell.top() + 4, cell.width(), 20) : cell, clip);
        if (!entry)
            continue;

        const auto bind = [&](int role, const QString &type) {
            auto &widget = controls[{key, index, role}];
            if (!widget)
            {
                widget = parameterControl(key, entry, type);
                widget->setObjectName(role == panelReadoutRole ? "rack.panelReadout" : "rack.parameter");
                widget->setProperty("rack.parameter", item.parameter);
                widget->setProperty("rack.client", client);
                widget->setAccessibleName(caption);
                if (!item.displayOnly() && role != panelReadoutRole)
                    widget->installEventFilter(q);
            }
            widget->setEnabled(model.available);
            return widget;
        };
        auto *control = bind(panelControlRole, item.type);
        auto body = cell.adjusted(3, 26, -3, -6);
        if (item.type == "slider" || item.type == "fader")
        {
            auto *readout = bind(panelReadoutRole, "value");
            place(readout, {body.x(), body.bottom() - 19, body.width(), 20}, clip);
            displayParameter(readout, *entry);
            body.adjust(0, 0, 0, -20);
        }
        QSize size(body.width(), 28);
        if (item.type == "fader")
            size = {28, body.height()};
        else if (dynamic_cast<C::ConsoleKnob *>(control) || qobject_cast<QToolButton *>(control))
            size = control->size();
        QRect bounds(QPoint{}, size);
        bounds.moveCenter(body.center());
        place(control, bounds, clip);
        displayParameter(control, *entry);
    }
}
