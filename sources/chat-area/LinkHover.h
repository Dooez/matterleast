// SPDX-License-Identifier: MIT
#pragma once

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

protected:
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
