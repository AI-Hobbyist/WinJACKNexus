// SPDX-License-Identifier: AGPL-3.0-only
// The original file remains the rollback copy. A converted project's first
// save must choose another path, including when the project was auto-opened.
bool showRackMigration(QWidget *owner, const QJsonObject &report, const QString &failure = {})
{
    using namespace WinJACKNexus::UI::Controls;
    QDialog dialog(owner);
    dialog.setObjectName("patchbay.rackMigration");
    const bool ok = failure.isEmpty();
    const auto skipped = report.value("skipped").toArray();
    const bool partial = ok && !skipped.isEmpty();
    dialog.setWindowTitle(partial ? patchText("rack.migrate.partial", "Project partially recovered")
                          : ok ? patchText("rack.migrate.title", "Connections converted")
                             : patchText("rack.migrate.failed", "Cannot safely convert connections"));
    auto *column = new QVBoxLayout(&dialog);
    const auto nodes = report.value("nodes").toArray();
    auto *summary = new TextLabel(&dialog);
    summary->setTextFormat(Qt::PlainText);
    summary->setWordWrap(true);
    summary->setText(
        partial ? patchText("rack.migrate.skipped",
                            "Skipped conflicting records and related connections ({count}). Save a copy to keep the original.",
                            {{"count", skipped.size()}})
        : ok ? patchText(
                 "rack.migrate.summary",
                 "Added {count} splitters. All branches are on. Audio gain is unchanged. Save a copy to keep the original.",
                 {{"count", nodes.size()}})
           : patchText("rack.migrate.kept", "The original file and current project are unchanged."));
    column->addWidget(summary);
    QStringList rows;
    if (!ok)
        rows.append(failure);
    for (const auto &entry : skipped)
    {
        const auto item = entry.toObject();
        rows.append(item.value("context").toString() + " / " + item.value("id").toString());
    }
    for (const auto &node : nodes)
    {
        const auto item = node.toObject();
        rows.append(item.value("context").toString() + "  /  " + item.value("node").toString() + "  ·  " +
                    item.value("endpoint").toString() + "  × " +
                    QString::number(item.value("groups").toInt()));
    }
    for (const auto &route : report.value("routes").toArray())
    {
        const auto item = route.toObject();
        rows.append(
            "\n" + item.value("context").toString() + "   " + item.value("from").toString() + " → " +
            item.value("to").toString() +
            (item.value("alive").toBool() ? QString{} : "   " + patchText("rack.offline", "Offline")));
        rows.append("    " + item.value("source").toString() + " → " + item.value("destination").toString());
    }
    auto *list = new LogField(&dialog);
    list->setReadOnly(true);
    list->setPlainText(rows.join('\n'));
    list->setVisible(!ok);
    column->addWidget(list, 1);
    auto *buttons = new DialogButtonBar(QDialogButtonBox::Close, &dialog);
    if (ok)
    {
        auto *expand = buttons->addButton(patchText("rack.migrate.list", "Conversion details"),
                                          QDialogButtonBox::ActionRole);
        expand->setObjectName("rack.details");
        expand->setCheckable(true);
        QObject::connect(expand, &QPushButton::toggled, list, [&dialog, list](bool visible) {
            list->setVisible(visible);
            dialog.resize(dialog.width(), visible ? 428 : dialog.minimumSizeHint().height());
        });
        buttons->addButton(patchText("rack.migrate.copy", "Save a copy"), QDialogButtonBox::AcceptRole);
    }
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    column->addWidget(buttons);
    dialog.resize(std::min(710, owner->screen()->availableGeometry().width() - 64), ok ? 152 : 260);
    return dialog.exec() == QDialog::Accepted;
}
