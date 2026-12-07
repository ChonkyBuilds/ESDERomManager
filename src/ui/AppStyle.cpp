#include "ui/AppStyle.hpp"

#include <QHeaderView>
#include <QPainter>
#include <QStyleOptionViewItem>
#include <QTableView>
#include <QTreeView>

#include <cstdlib>

namespace
{

const QHeaderView* columnHeader(const QWidget* widget)
{
    if (const auto* tree = qobject_cast<const QTreeView*>(widget))
        return tree->header();
    if (const auto* table = qobject_cast<const QTableView*>(widget))
        return table->horizontalHeader();
    return nullptr;
}

// Single-column lists (the sidebar) get no lines.
bool hasSeveralColumns(const QHeaderView* header)
{
    return header->count() - header->hiddenSectionCount() > 1;
}

} // namespace

AppStyle::AppStyle()
    : QProxyStyle(QStringLiteral("Fusion"))
{
}

void AppStyle::drawPrimitive(PrimitiveElement element, const QStyleOption* option, QPainter* painter, const QWidget* widget) const
{
    QProxyStyle::drawPrimitive(element, option, painter, widget);
    if (element != PE_PanelItemViewItem)
        return;
    const auto* item = qstyleoption_cast<const QStyleOptionViewItem*>(option);
    const QHeaderView* header = columnHeader(widget);
    if (!item || !header || !item->index.isValid() || !hasSeveralColumns(header))
        return;
    // The line goes at the cell's right edge when that is a column edge; a row
    // spanning all columns ends at the last one.
    const QRect& r = item->rect;
    const int section = header->logicalIndexAt(r.right());
    if (section < 0)
        return;
    const int sectionEnd = header->sectionViewportPosition(section) + header->sectionSize(section) - 1;
    if (std::abs(r.right() - sectionEnd) > 1)
        return;

    // Light gray on a light palette, a muted gray on a dark one; dark enough to
    // still show on alternate rows.
    const QColor base = item->palette.color(QPalette::Base);
    const QColor text = item->palette.color(QPalette::Text);
    const qreal mix = 0.22;
    const QColor line = QColor::fromRgbF(static_cast<float>(base.redF() + (text.redF() - base.redF()) * mix),
                                         static_cast<float>(base.greenF() + (text.greenF() - base.greenF()) * mix),
                                         static_cast<float>(base.blueF() + (text.blueF() - base.blueF()) * mix));
    painter->save();
    painter->setPen(line);
    painter->drawLine(r.right(), r.top(), r.right(), r.bottom());
    painter->restore();
}
