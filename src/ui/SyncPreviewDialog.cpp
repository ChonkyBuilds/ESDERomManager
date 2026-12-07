#include "ui/SyncPreviewDialog.hpp"

#include "util/Format.hpp"

#include <QDialogButtonBox>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

SyncPreviewDialog::SyncPreviewDialog(const SyncPlan& plan, const Library& library, const DeviceState& state,
                                     const SyncOptions& options, const QStringList& collections,
                                     const QStringList& editedCollections, QWidget* parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("Sync preview"));
    resize(720, 560);
    auto* layout = new QVBoxLayout(this);

    QStringList lines;
    if (!plan.pushes.isEmpty() || plan.deleteFiles.isEmpty())
        lines << QStringLiteral("<b>Copy:</b> %1 new, %2 updated &mdash; %3 ROM data + %4 media in %5")
                     .arg(Format::count(plan.copyGames.size(), QStringLiteral("game")))
                     .arg(plan.updateGames.size())
                     .arg(Format::size(plan.romBytes), Format::size(plan.mediaBytes))
                     .arg(Format::count(plan.pushes.size(), QStringLiteral("file")));
    if (!plan.deleteGames.isEmpty() || plan.freedBytes > 0)
        lines << QStringLiteral("<b>Delete:</b> %1 &mdash; frees %2").arg(Format::count(plan.deleteGames.size(), QStringLiteral("game"))).arg(Format::size(plan.freedBytes));
    QStringList meta;
    if (options.syncGamelists)
        meta << QStringLiteral("gamelists");
    lines << QStringLiteral("<b>Metadata:</b> %1").arg(meta.isEmpty() ? QStringLiteral("not synced") : meta.join(QStringLiteral(" and ")) + QStringLiteral(" are rewritten for the synced games"));
    if (!collections.isEmpty())
    {
        QStringList names;
        for (const QString& name : collections)
            names << (editedCollections.contains(name) ? QStringLiteral("<b>%1</b> (edited)") : QStringLiteral("%1")).arg(name.toHtmlEscaped());
        lines << QStringLiteral("<b>Custom collections:</b> %1 &mdash; merged from the computer and the device and saved on both "
                                "(on the device they list only the games that are on it)")
                     .arg(names.join(QStringLiteral(", ")));
    }

    const qint64 needed = plan.pushBytes() - plan.freedBytes;
    if (state.freeBytes >= 0)
    {
        const bool tooBig = needed > state.freeBytes;
        lines << QStringLiteral("<b>Device storage:</b> %1 free%2")
                     .arg(Format::size(state.freeBytes),
                          tooBig ? QStringLiteral(" &mdash; <span style='color:#d83b3b'><b>not enough space (%1 more needed)</b></span>")
                                       .arg(Format::size(needed - state.freeBytes))
                                 : QStringLiteral(", %1 after sync").arg(Format::size(state.freeBytes - needed)));
    }
    if (options.restartEsde)
        lines << QStringLiteral("If ES-DE is running on the device, it will be restarted after the sync.");
    auto* summary = new QLabel(lines.join(QStringLiteral("<br>")), this);
    summary->setWordWrap(true);
    layout->addWidget(summary);

    auto* tree = new QTreeWidget(this);
    tree->setHeaderLabels({QStringLiteral("Game"), QStringLiteral("System"), QStringLiteral("Size")});
    tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    tree->setRootIsDecorated(true);
    tree->setUniformRowHeights(true);

    QHash<QString, qint64> pushBytesByGame;
    for (const PushOp& op : plan.pushes)
        pushBytesByGame[op.gameKey] += op.size;

    auto addGroup = [&](const QString& title, const QStringList& keys, const QColor& color, bool showPushSize) {
        if (keys.isEmpty())
            return;
        auto* root = new QTreeWidgetItem(tree, {QStringLiteral("%1 (%2)").arg(title).arg(keys.size())});
        root->setForeground(0, color);
        QFont f = root->font(0);
        f.setBold(true);
        root->setFont(0, f);
        for (const QString& key : keys)
        {
            const Game* g = library.game(key);
            const QString system = key.section(QLatin1Char('/'), 0, 0);
            const QString name = g ? g->name : key.section(QLatin1Char('/'), 1);
            qint64 size = showPushSize ? pushBytesByGame.value(key) : (g ? g->totalSize : 0);
            auto* item = new QTreeWidgetItem(root, {name, system, size > 0 ? Format::size(size) : QString()});
            item->setToolTip(0, key);
        }
        root->setExpanded(keys.size() <= 200);
    };
    addGroup(QStringLiteral("Copy to device"), plan.copyGames, QColor(0x2e, 0x9d, 0x4f), true);
    addGroup(QStringLiteral("Update (missing files or media)"), plan.updateGames, QColor(0x2f, 0x7f, 0xd8), true);
    addGroup(QStringLiteral("Delete from device"), plan.deleteGames, QColor(0xd8, 0x3b, 0x3b), false);
    if (tree->topLevelItemCount() == 0)
        new QTreeWidgetItem(tree, {QStringLiteral("No game changes; only metadata will be refreshed.")});
    layout->addWidget(tree, 1);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
    auto* start = buttons->addButton(QStringLiteral("Start sync"), QDialogButtonBox::AcceptRole);
    start->setDefault(true);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
}
