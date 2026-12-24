#include "ChannelTree.h"
#include "ChannelItemDelegate.h"

#include <QAbstractItemModel>
#include <QItemSelectionModel>
#include <QPainter>
#include <QStyle>
#include <QStyleOption>

namespace Mattermost {

void ChannelTree::drawRow(QPainter* painter, const QStyleOptionViewItem& row,
                               const QModelIndex& index) const
{
    // Paint the expander after the delegate fills the entire row.
    SidebarTreeView::drawRow(painter, row, index);
    // Two-line mode draws the expander inside the header, without a tree gutter.
    if (!_channelDelegate->compact || !painter || !index.isValid() || !model()->hasChildren(index)) {
        return;
    }

    const auto geometry = _channelDelegate->dragGeometry(index);
    if (geometry.collapse >= 1.0)
        return;
    QRect contentRect = visualRect(index);
    const int left = layoutDirection() == Qt::LeftToRight
        ? contentRect.left() - indentation() : contentRect.right() + 1;
    contentRect.setRect(left, contentRect.top(), indentation(), contentRect.height());
    contentRect.adjust(0, geometry.before, 0, -geometry.after);
    if (contentRect.height() <= 0) {
        return;
    }

    QStyleOption option;
    option.initFrom(this);
    const int kind = index.data(SidebarItem::KindRole).toInt();
    const bool selectedCategory = (kind == SidebarItem::Category
        || kind == SidebarItem::SharedConversations) && selectionModel()->isSelected(index);

    const int extent = qMin(indentation(), contentRect.height());
    option.rect = QRect(0, 0, extent, extent);
    option.rect.moveCenter(contentRect.center());
    if (layoutDirection() == Qt::LeftToRight) {
        option.rect.moveLeft(contentRect.right() - extent + 1);
    } else {
        option.rect.moveRight(contentRect.left() + extent - 1);
    }

    const qreal collapse = geometry.collapse;
    painter->save();
    painter->setOpacity(painter->opacity() * (1.0 - collapse));
    if (selectedCategory) {
        const QColor foreground = option.palette.color(QPalette::HighlightedText);
        option.palette.setColor(QPalette::WindowText, foreground);
        option.palette.setColor(QPalette::Text, foreground);
        option.palette.setColor(QPalette::ButtonText, foreground);
    }
    style()->drawPrimitive(_channelDelegate->branchOpen(index)
                               ? QStyle::PE_IndicatorArrowDown
                               : QStyle::PE_IndicatorArrowRight,
                           &option, painter, this);
    painter->restore();
}

} // namespace Mattermost
