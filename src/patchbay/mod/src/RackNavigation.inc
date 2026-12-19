// SPDX-License-Identifier: AGPL-3.0-only
// Use the existing TabField as a canvas registry so editors keep their scene,
// selection and zoom. Only the current ancestry is presented to the user.
class GraphBreadcrumbs final : public QObject
{
  public:
    GraphBreadcrumbs(QWidget *bar, QTabWidget *canvases)
        : QObject(bar), bar_(bar), pages_(canvases), row_(new QHBoxLayout(bar))
    {
        bar->setObjectName("patchbay.breadcrumbs");
        row_->setContentsMargins(6, 3, 6, 3);
        row_->setSpacing(0);
        bar->installEventFilter(this);
        connect(pages_, &QTabWidget::currentChanged, this, [this] { request(); });
        if (auto *language = WinJACKNexus::UI::I18nManager::installed())
            language->bind(this, [this] { request(); });
        if (auto *core = WinJACKNexus::UI::ThemeManager::installedThemeCore())
            connect(core, &WinJACKNexus::UI::ThemeCore::themeChanged, this, [this] { request(); });
        request();
    }

    void request()
    {
        if (pending_)
            return;
        pending_ = true;
        QTimer::singleShot(0, this, [this] {
            pending_ = false;
            refresh();
        });
    }

  private:
    bool eventFilter(QObject *object, QEvent *event) override
    {
        if (object == bar_ && (event->type() == QEvent::Resize || event->type() == QEvent::FontChange))
            request();
        return false;
    }

    using Pages = std::vector<QPointer<PatchbayCanvas>>;
    void select(PatchbayCanvas *graph)
    {
        if (!graph || pages_->indexOf(graph) < 0)
            return;
        pages_->setCurrentWidget(graph);
        graph->setFocus();
    }

    QString title(PatchbayCanvas *graph) const
    {
        return pages_->tabText(pages_->indexOf(graph));
    }

    void popup(QWidget *button, const Pages &choices, PatchbayCanvas *selected)
    {
        QMenu menu(bar_);
        for (const auto &graph : choices)
        {
            if (!graph || pages_->indexOf(graph) < 0)
                continue;
            auto *action = menu.addAction(title(graph).replace("&", "&&"));
            if (graph == selected)
            {
                action->setCheckable(true);
                action->setChecked(true);
            }
            connect(action, &QAction::triggered, this, [this, graph] { select(graph); });
        }
        if (!menu.isEmpty())
            menu.exec(button->mapToGlobal(QPoint(0, button->height())));
    }

    void refresh()
    {
        using namespace WinJACKNexus::UI::Controls;
        auto *current = dynamic_cast<PatchbayCanvas *>(pages_->currentWidget());
        if (!current)
            return;
        while (auto *item = row_->takeAt(0))
        {
            if (item->widget())
            {
                item->widget()->hide();
                item->widget()->deleteLater();
            }
            delete item;
        }
        std::map<std::string, QPointer<PatchbayCanvas>> graphs;
        for (int i = 0; i < pages_->count(); ++i)
            if (auto *graph = dynamic_cast<PatchbayCanvas *>(pages_->widget(i)))
                graphs.emplace(graph->sceneContext().id, graph);
        Pages path;
        auto context = current->sceneContext().id;
        while (graphs.contains(context))
        {
            path.push_back(graphs.at(context));
            const auto delimiter = context.rfind('/');
            if (delimiter == std::string::npos)
                break;
            context.resize(delimiter);
        }
        std::reverse(path.begin(), path.end());
        const RackStyle style(*bar_);
        const int available = std::max(100, bar_->width() - 12);
        const int capacity = std::max(2, available / 76);
        const int skipped = std::max(0, int(path.size()) - capacity);
        const int width = std::clamp(
            (available - (skipped ? 36 : 0)) / std::max(1, int(path.size()) - skipped) - 16, 24, 260);
        QStringList names;
        for (const auto &part : path)
            names.append(title(part));
        bar_->setAccessibleName(names.join('/'));
        auto make = [&](const QString &value, const char *name, bool isMenu) {
            auto *button = new ActionButton({}, bar_);
            button->setObjectName(name);
            style.apply(button);
            button->setFlat(true);
            button->setAttribute(Qt::WA_NoSystemBackground);
            const QFontMetrics metrics(button->font());
            const int w = std::min(isMenu ? 24 : width, metrics.horizontalAdvance(value) + 6);
            button->setFixedSize(w, RackStyle::actionSize);
            button->setText(isMenu ? value : metrics.elidedText(value, Qt::ElideMiddle, w - 4));
            button->setToolTip(value);
            button->setAccessibleName(value);
            row_->addWidget(button);
            return button;
        };
        for (int i = 0; i < int(path.size()); ++i)
        {
            if (i == 1 && skipped)
            {
                auto *overflow = make(QStringLiteral("…"), "patchbay.ancestors", true);
                overflow->setAccessibleName(patchText("graph.ancestors", "Parent graphs"));
                connect(overflow, &QAbstractButton::clicked, this,
                        [this, overflow, parents = Pages(path.begin() + 1, path.begin() + 1 + skipped)] {
                            popup(overflow, parents, nullptr);
                        });
                auto *slash = make(QStringLiteral("/"), "patchbay.skipped", true);
                slash->setFocusPolicy(Qt::NoFocus);
                connect(slash, &QAbstractButton::clicked, overflow, &QAbstractButton::click);
                i += skipped;
            }
            const auto graph = path[i];
            const auto &id = graph->sceneContext().id;
            auto *button = make(title(graph), "patchbay.crumb", false);
            button->setProperty("graphContext", QString::fromStdString(id));
            button->setCheckable(true);
            button->setChecked(graph == current);
            connect(button, &QAbstractButton::clicked, this, [this, graph, button] {
                button->setChecked(true);
                select(graph);
            });
            Pages children;
            for (const auto &child : graph->subGraphNodes())
            {
                const auto found = graphs.find(id + "/" + child.id);
                if (found != graphs.end())
                    children.push_back(found->second);
            }
            if (children.empty())
                continue;
            if (graph == current)
            {
                connect(button, &QAbstractButton::clicked, this,
                        [this, button, children] { popup(button, children, nullptr); });
                continue;
            }
            auto *arrow = make(QStringLiteral("/"), "patchbay.children", true);
            arrow->setProperty("textColor", style.muted);
            const auto hint = patchText("graph.children", "Child graphs of {name}", {{"name", title(graph)}});
            arrow->setToolTip(hint);
            arrow->setAccessibleName(hint);
            arrow->setProperty("graphContext", QString::fromStdString(id));
            const auto next = i + 1 < int(path.size()) ? path[i + 1] : QPointer<PatchbayCanvas>{};
            connect(arrow, &QAbstractButton::clicked, this,
                    [this, arrow, children, next] { popup(arrow, children, next); });
        }
        row_->addStretch(1);
    }
    QWidget *bar_;
    QTabWidget *pages_;
    QHBoxLayout *row_;
    bool pending_{};
};

void populateQuickRackMenu(QMenu *menu, Rack::Session *session)
{
    menu->clear();
    session->refresh();
    if (session->cabinets().empty())
    {
        auto *empty =
            menu->addAction(patchText("rack.empty", "Add a rack in the node graph to create a cabinet."));
        empty->setEnabled(false);
        return;
    }
    menu->addSection(patchText("rack.projectCabinets", "Project cabinets"));
    auto fill = [&](QMenu *group, bool separate) {
        int number = 0;
        for (const auto &cabinet : session->cabinets())
        {
            ++number;
            const auto label = QStringLiteral("R%1    ").arg(number, 2, 10, QLatin1Char('0')) +
                               QString(cabinet.depth * 2, ' ') +
                               (cabinet.depth ? QStringLiteral("└ ") : QString{}) +
                               QString(cabinet.path).replace("&", "&&");
            auto *entry = group->addAction(label);
            entry->setData(QString::fromStdString(cabinet.context));
            QObject::connect(entry, &QAction::triggered, session,
                             [session, id = cabinet.context, project = session->generation(), separate] {
                                 session->refresh();
                                 if (project == session->generation() && session->device(id, "@io") &&
                                     session->openWindow)
                                     session->openWindow(id, separate);
                             });
        }
    };
    fill(menu, false);
    menu->addSeparator();
    fill(menu->addMenu(patchText("rack.newWindow", "Open in new window")), true);
}
