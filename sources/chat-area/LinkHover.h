// SPDX-License-Identifier: MIT
#pragma once

#include <QApplication>
#include <QScrollBar>
#include <functional>
#include <utility>
#include <QMouseEvent>
#include <QTextBlock>
#include <QTextBrowser>

namespace Mattermost {

// A label can span several formats (including emoji). Select only the
// contiguous occurrence under the pointer, even for repeated destinations.
inline QTextCursor hoveredAnchor(QTextDocument* document, int position, const QString& href)
{
    if (href.isEmpty() || position < 0) return {};
    const auto block = document->findBlock(position);
    int start = -1;
    int end = -1;
    for (auto it = block.begin(); !it.atEnd(); ++it) {
        const auto part = it.fragment();
        if (part.charFormat().anchorHref() != href) {
            if (end >= position) break;
            start = -1;
            continue;
        }
        if (start < 0) start = part.position();
        end = part.position() + part.length();
        if (start > position) return {};
    }
    if (start < 0 || end < position) return {};
    QTextCursor cursor(document);
    cursor.setPosition(start);
    cursor.setPosition(end, QTextCursor::KeepAnchor);
    return cursor;
}

class LinkHoverBrowser : public QTextBrowser {
public:
    explicit LinkHoverBrowser(QWidget* parent) : QTextBrowser(parent)
    {
        viewport()->setMouseTracking(true);
        connect(this, &QTextEdit::textChanged, this, [this] { showUnderline({}); });
    }

    void setLinkDragHandler(std::function<void(const QString&)> handler)
    {
        linkDragHandler = std::move(handler);
    }

protected:
    void wheelEvent(QWheelEvent* event) override
    {
        verticalScrollBar()->setValue(0);
        event->ignore();
    }

    void mousePressEvent(QMouseEvent* event) override
    {
        dragLink.clear();
        dragConsumed = false;
        if (event && event->button() == Qt::LeftButton) {
            const QString candidate = anchorAt(event->pos());
            if (linkDragHandler && isDraggableMessageLink(candidate)) {
                dragLink = candidate;
                dragStartPosition = event->pos();
            }
        }
        QTextBrowser::mousePressEvent(event);
    }

    void mouseMoveEvent(QMouseEvent* event) override
    {
        if (!dragLink.isEmpty() && event
            && (event->buttons() & Qt::LeftButton)
            && (event->pos() - dragStartPosition).manhattanLength()
                >= QApplication::startDragDistance()) {
            const QString link = std::exchange(dragLink, QString());
            dragConsumed = true;
            if (linkDragHandler) {
                linkDragHandler(link);
            }
            event->accept();
            return;
        }
        QTextBrowser::mouseMoveEvent(event);
    }

    void mouseReleaseEvent(QMouseEvent* event) override
    {
        dragLink.clear();
        if (dragConsumed && event && event->button() == Qt::LeftButton) {
            dragConsumed = false;
            event->accept();
            return;
        }
        dragConsumed = false;
        const bool plainClick = event && event->button() == Qt::LeftButton
            && anchorAt(event->pos()).isEmpty();
        QTextBrowser::mouseReleaseEvent(event);
        // QTextBrowser accepts even a plain click to place its text cursor.
        // Let only an unselected, non-link release reach the parent post.
        if (plainClick && textInteractionFlags().testFlag(Qt::TextSelectableByMouse) && !textCursor().hasSelection()) {
            event->ignore();
        }
    }

    bool viewportEvent(QEvent* event) override
    {
        if (event->type() == QEvent::MouseMove) {
            const auto pos = static_cast<QMouseEvent*>(event)->pos();
            const auto href = anchorAt(pos);
            showUnderline(href.isEmpty() ? QTextCursor()
                : hoveredAnchor(document(), cursorForPosition(pos).position(), href));
        } else if (event->type() == QEvent::Leave) {
            showUnderline({});
        }
        return QTextBrowser::viewportEvent(event);
    }

private:
    static bool isDraggableMessageLink(const QString& link)
    {
        if (link.isEmpty()) {
            return false;
        }

        const QUrl url(link);
        const QString scheme = url.scheme().toLower();
        return url.isValid() && !scheme.isEmpty()
            && scheme != QStringLiteral("mattermost-user")
            && scheme != QStringLiteral("mattermost-group")
            && scheme != QStringLiteral("mattermost-channel");
    }

    std::function<void(const QString&)> linkDragHandler;
    QString dragLink;
    QPoint dragStartPosition;
    bool dragConsumed = false;

    void showUnderline(const QTextCursor& cursor)
    {
        if (cursor == hovered_) return;
        hovered_ = cursor;
        if (cursor.isNull()) {
            setExtraSelections({});
            return;
        }
        QTextEdit::ExtraSelection selection;
        selection.cursor = cursor;
        selection.format.setFontUnderline(true);
        setExtraSelections({selection});
    }

    QTextCursor hovered_;
};

} // namespace Mattermost
