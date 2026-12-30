#pragma once
#include <QEvent>
#include <QLabel>
#include <QPainter>
#include "options/ConversationAliases.h"

namespace Mattermost {
inline void drawAliasLine(QPainter& painter, const QRect& rect, const QFontMetrics& metrics,
                          int width, bool hover)
{
    if (!MLOptions::instance()->value(Aliases::distinguish, true) || width <= 0) return;
    painter.save();
    auto pen = painter.pen();
    pen.setStyle(hover ? Qt::SolidLine : Qt::DotLine);
    painter.setPen(pen);
    // Leave one clear pixel below the full descent, including g, p and y.
    const int y = rect.top() + (rect.height() - metrics.height()) / 2 + metrics.height() + 1;
    painter.drawLine(rect.left(), y, rect.left() + qMin(rect.width(), width) - 1, y);
    painter.restore();
}

class AliasLabel final : public QLabel
{
public:
    using QLabel::QLabel;
    void setAlias(const QString& name)
    {
        alias = name;
        setContentsMargins(0, 0, 0, name.isEmpty() ? 0 : 2);
        update();
    }
    QString alias;
protected:
    bool event(QEvent* e) override
    {
        if (e->type() == QEvent::Enter || e->type() == QEvent::Leave) update();
        return QLabel::event(e);
    }
    void paintEvent(QPaintEvent* e) override
    {
        QLabel::paintEvent(e);
        if (alias.isEmpty()) return;
        QPainter painter(this);
        painter.setPen(palette().color(textFormat() == Qt::RichText ? QPalette::Link : foregroundRole()));
        drawAliasLine(painter, contentsRect(), fontMetrics(), fontMetrics().horizontalAdvance(alias), underMouse());
    }
};
}
