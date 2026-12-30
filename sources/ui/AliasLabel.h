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
    if (hover)
        pen.setStyle(Qt::SolidLine);
    else
        pen.setDashPattern({1.0, 3.0});
    painter.setPen(pen);
    // Leave one clear pixel below the full descent, including g, p and y.
    const int y = rect.top() + (rect.height() - metrics.height()) / 2 + metrics.height() + 1;
    painter.drawLine(rect.left(), y, rect.left() + qMin(rect.width(), width) - 1, y);
    painter.restore();
}

class AliasLabel final : public QLabel
{
public:
    explicit AliasLabel(QWidget* parent = nullptr) : QLabel(parent)
    {
        connect(MLOptions::instance()->optionObject(Aliases::distinguish, true),
                &MLOptionObject::changed, this, qOverload<>(&QWidget::update));
    }
    QSize minimumSizeHint() const override
    {
        auto size = QLabel::minimumSizeHint();
        if (!alias_.isEmpty()) size.setWidth(fontMetrics().horizontalAdvance(QStringLiteral("…")));
        return size;
    }
    const QString& alias() const { return alias_; }
    void setAlias(const QString& name)
    {
        if (alias_ == name) return;
        alias_ = name;
        setContentsMargins(0, 0, 0, name.isEmpty() ? 0 : 2);
        update();
    }
private:
    QString alias_;
protected:
    bool event(QEvent* e) override
    {
        if (e->type() == QEvent::Enter || e->type() == QEvent::Leave) update();
        return QLabel::event(e);
    }
    void paintEvent(QPaintEvent* e) override
    {
        QLabel::paintEvent(e);
        if (alias_.isEmpty()) return;
        QPainter painter(this);
        painter.setPen(palette().color(textFormat() == Qt::RichText ? QPalette::Link : foregroundRole()));
        drawAliasLine(painter, contentsRect(), fontMetrics(), fontMetrics().horizontalAdvance(alias_), underMouse());
    }
};
}
