#pragma once

#include "ui/BusyIndicator.h"

#include <algorithm>
#include <utility>

#include <QColor>
#include <QFontMetrics>
#include <QPainter>
#include <QPaintEvent>
#include <QPalette>
#include <QString>
#include <QWidget>

namespace Mattermost {

// Viewport child, never a row or a layout item. Its round frame, accent dots
// and subtle shadow deliberately distinguish typing from message bubbles.
class TypingIndicatorToast final : public QWidget
{
public:
    enum class Purpose { Typing, LoadingHistory };

    explicit TypingIndicatorToast(QWidget* viewport, Purpose purpose = Purpose::Typing)
        : QWidget(viewport), _purpose(purpose)
    {
        setObjectName(purpose == Purpose::Typing ? QStringLiteral("typingIndicatorToast")
                                                 : QStringLiteral("historyLoadingToast"));
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setAttribute(Qt::WA_TranslucentBackground);
        setFocusPolicy(Qt::NoFocus);
        hide();
    }

    void setMessage(QString message)
    {
        if (_message == message) {
            return;
        }
        _message = std::move(message);
        update();
    }

    int preferredWidth() const
    {
        return std::max(100, std::min(360,
            fontMetrics().horizontalAdvance(_message) + 60));
    }

protected:
    void showEvent(QShowEvent* event) override
    {
        QWidget::showEvent(event);
        if (_purpose == Purpose::LoadingHistory)
            BusyIndicator::Animation::instance().acquire(*this);
    }

    void hideEvent(QHideEvent* event) override
    {
        if (_purpose == Purpose::LoadingHistory)
            BusyIndicator::Animation::instance().release(*this);
        QWidget::hideEvent(event);
    }

    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);

        const QRectF panel(2, 2, width() - 6, height() - 8);
        if (panel.width() <= 0 || panel.height() <= 0) {
            return;
        }

        QColor shadow = palette().color(QPalette::Shadow);
        shadow.setAlpha(38);
        painter.setPen(Qt::NoPen);
        painter.setBrush(shadow);
        painter.drawRoundedRect(panel.translated(1, 3), 13, 13);

        QColor surface = palette().color(QPalette::Window);
        surface = surface.lightness() < 128
            ? surface.lighter(118) : surface.darker(103);
        surface.setAlpha(249);
        QColor border = palette().color(QPalette::Mid);
        border.setAlpha(160);
        painter.setPen(QPen(border, 1));
        painter.setBrush(surface);
        painter.drawRoundedRect(panel, 13, 13);

        painter.setPen(Qt::NoPen);
        const int active = _purpose == Purpose::LoadingHistory
            ? BusyIndicator::Animation::instance().phase() * 3 / BusyIndicator::AnimationSteps : -1;
        const qreal centerY = panel.center().y();
        for (int i = 0; i < 3; ++i) {
            QColor dot = palette().color(QPalette::Highlight);
            if (active >= 0 && active != i)
                dot.setAlphaF(0.35f);
            painter.setBrush(dot);
            painter.drawEllipse(QPointF(16 + i * 6, centerY), 1.6, 1.6);
        }

        painter.setPen(palette().color(QPalette::WindowText));
        const QRect textRect(41, 2, std::max(0, width() - 52), height() - 9);
        const QString text = fontMetrics().elidedText(
            _message, Qt::ElideRight, textRect.width());
        painter.drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft, text);
    }

private:
    const Purpose _purpose;
    QString _message;
};

} // namespace Mattermost
