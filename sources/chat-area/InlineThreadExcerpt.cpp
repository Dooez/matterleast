// SPDX-License-Identifier: MIT
#include "InlineThreadExcerpt.h"
#include "LinkHover.h"
#include "QuotedPostPreview.h"
#include <QVBoxLayout>
#include <QAbstractTextDocumentLayout>
#include <QMouseEvent>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextLayout>
#include "post/MessageFormatter.h"
#include "backend/emoji/EmojiRegistry.h"
#include "ui/EmojiPresentation.h"
#include <QEvent>
#include <QResizeEvent>

#include "backend/Account.h"
#include "backend/PostRepository.h"
#include "backend/types/BackendChannel.h"
#include "backend/types/BackendPost.h"
#include "ui/ApplicationAppearance.h"
#include "ui/IconUtils.h"
#include "navigation/AppNavigationService.h"
#include <QToolButton>
#include <QCoreApplication>
#include <QPainter>
#include <QPixmap>
#include <QPointer>
#include <QWidget>

namespace Mattermost {
namespace {

// Keep the text and trailing thread icon in one keyboard-accessible link.
class ThreadPreviewLink final : public QToolButton {
public:
    ThreadPreviewLink(const QString& root, QWidget* parent)
        : QToolButton(parent), root_(root)
    {
        setObjectName(QStringLiteral("threadPreviewLink"));
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::StrongFocus);
        setAttribute(Qt::WA_Hover);
        connect(&ThreadAppearance::instance(), &ThreadAppearance::changed, this, [this] { update(); });
    }

    QSize sizeHint() const override
    {
        return {fontMetrics().horizontalAdvance(text()) + 4 + fontMetrics().height(),
                fontMetrics().lineSpacing()};
    }

private:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        const int side = fontMetrics().height();
        const int space = qMax(0, width() - side - 4);
        auto labelFont = font();
        labelFont.setUnderline(underMouse() || hasFocus());
        painter.setFont(labelFont);
        painter.setPen(palette().color(QPalette::PlaceholderText));
        painter.drawText(QRect(0, 0, space, height()), Qt::AlignVCenter,
                         fontMetrics().elidedText(text(), Qt::ElideRight, space));
        const auto color = ThreadAppearance::instance().colors().accentFor(root_, palette());
        const auto balloon = IconUtils::tintedSymbolicPixmap(
            QStringLiteral(":/icons/message-balloon"), color, QSize(side, side), devicePixelRatioF());
        painter.drawPixmap(width() - side, (height() - side) / 2, balloon);
    }

    QString root_;
};

} // namespace

InlineThreadExcerpt::InlineThreadExcerpt(Account& account, BackendChannel& channel, const QString& root,
                                         ThreadExcerptMode mode, QWidget* parent)
    : QWidget(parent), channel_(&channel), account_(&account), root_(root)
{
    const bool preview = mode == ThreadExcerptMode::Composer;
    if (mode == ThreadExcerptMode::Draft) {
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        draftPreview_ = new QuotedPostPreview(this);
        layout->addWidget(draftPreview_);
        draftPreview_->setLinkActivatedCallback([&account](const QUrl& url) {
            account.navigation().openUrl(url);
        });
    } else {
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        document_ = new QTextDocument(this);
        document_->setDocumentMargin(0);
        document_->setUndoRedoEnabled(false);
        setMouseTracking(true);
    }
    connect(&account.emojiRegistry(), &EmojiRegistry::customEmojiAdded, this, [this](const QString& name) {
        if (text_.contains(QLatin1Char(':') + name + QLatin1Char(':')))
            refreshContext();
    });
    if (preview) {
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        link_ = new ThreadPreviewLink(root_, this);
        connect(link_, &QToolButton::clicked, this, [this, &account] {
            if (!channel_) return;
            if (existing_)
                account.navigation().openThread(channel_->id, root_, false);
            else
                account.navigation().openThreadRootInChannel(channel_->id, root_, false);
        });
        connect(&channel, &BackendChannel::onThreadSummaryChanged, this,
                [this](BackendPost& post) { if (post.id == root_) refresh(); });
    }
    connect(&channel, &BackendChannel::onPostEdited, this, [this](BackendPost& post) {
        if (post.id == root_) refresh();
    });
    connect(&channel, &BackendChannel::onPostDeleted, this, [this](const QString& id) {
        if (id == root_) refresh();
    });
    connect(&channel, &QObject::destroyed, this, [this] {
        channel_.clear();
        if (link_) link_->setEnabled(false);
        refresh();
    });
    if (channel.postIdToPost.contains(root)) {
        refresh();
    } else {
        text_ = tr("Loading thread starter…");
        refreshContext();
        missing_ = true;
        if (mode == ThreadExcerptMode::Collection || draftPreview_) return;
        account.posts().loadPost(root, [guard = QPointer<InlineThreadExcerpt>(this)](const auto&) {
            if (guard) guard->refresh();
        });
    }
}

QSize InlineThreadExcerpt::sizeHint() const
{
    return draftPreview_ ? QWidget::sizeHint() : QSize(100, fontMetrics().lineSpacing() + 4);
}

void InlineThreadExcerpt::refresh()
{
    const auto* post = channel_ ? channel_->postIdToPost.value(root_) : nullptr;
    missing_ = channel_ && !post;
    constexpr int limit = 256;
    QString snippet;
    if (post) snippet = draftPreview_ ? post->message : post->message.left(limit);
    const bool wasTruncated = truncated_;
    truncated_ = !draftPreview_ && post && !post->isDeleted && post->message.size() > limit;
    if (truncated_) {
        snippet.truncate(limit - 1);
        if (!snippet.isEmpty() && snippet.at(snippet.size() - 1).isHighSurrogate())
            snippet.chop(1);
        snippet += QChar(0x2026);
    }
    const QString next = !post ? tr("Thread starter unavailable")
        : post->isDeleted ? tr("Deleted message")
        : snippet.trimmed().isEmpty() ? tr("Attachment") : snippet;
    if (text_ != next || wasTruncated != truncated_ || draftPreview_) {
        text_ = next;
        refreshContext();
    } else if (link_) {
        updateReplyLink();
    }
}

bool InlineThreadExcerpt::hasReplies()
{
    if (!channel_) return false;
    const auto* root = channel_->postIdToPost.value(root_);
    if (!root || root->reply_count > 0) return true;
    if (!root->has_thread) return false;

    // A reply can be loaded before its starter or its server summary.
    const auto* known = channel_->postIdToPost.value(knownReply_);
    if (known && !known->isDeleted) return true;
    for (const auto& replyId : channel_->replyIds(root_)) {
        const auto* post = channel_->postIdToPost.value(replyId);
        if (post && !post->isDeleted) {
            knownReply_ = post->id;
            return true;
        }
    }
    return false;
}

void InlineThreadExcerpt::refreshContext()
{
    if (draftPreview_) {
        draftPreview_->setPreview(tr("Thread starter"), text_, false,
                                  account_ ? &account_->emojiRegistry() : nullptr);
        return;
    }
    rebuildDocument();
    if (!link_) {
        setAccessibleName(document_->toPlainText());
        return;
    }
    updateReplyLink();
}

void InlineThreadExcerpt::updateReplyLink()
{
    existing_ = hasReplies();
    link_->setText(existing_
        ? QCoreApplication::translate("InlineThreadExcerpt", "Replying in thread")
        : QCoreApplication::translate("InlineThreadExcerpt", "Starting a thread"));
    setAccessibleName(link_->text() + QLatin1Char(' ') + document_->toPlainText());
    positionLink();
}

void InlineThreadExcerpt::positionLink()
{
    if (!link_) return;
    const auto hint = link_->sizeHint();
    const int available = qMax(0, width() - 4 - fontMetrics().horizontalAdvance(QStringLiteral("...")));
    link_->setGeometry(0, (height() - hint.height()) / 2, qMin(available, hint.width()), hint.height());
}

void InlineThreadExcerpt::resizeEvent(QResizeEvent*) { positionLink(); }
void InlineThreadExcerpt::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (document_ && (event->type() == QEvent::FontChange || event->type() == QEvent::PaletteChange)) {
        rebuildDocument();
        positionLink();
    }
}

void InlineThreadExcerpt::rebuildDocument()
{
    auto* registry = account_ ? &account_->emojiRegistry() : nullptr;
    QTextDocument parsed;
    parsed.setDefaultFont(font());
#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
    MessageFormatter::buildMarkdownDocument(parsed, text_, registry, palette().color(QPalette::Text));
#else
    parsed.setHtml(MessageFormatter::formatMessageText(text_, registry));
#endif
    // Keep only inline text, anchors and trusted emoji. Never load embedded media here.
    document_->clear();
    document_->setDefaultFont(font());
    // A single URL may span multiple Markdown formats. Drop the whole
    // occurrence containing the synthetic ellipsis, including earlier runs.
    QTextCursor tail(&parsed);
    tail.movePosition(QTextCursor::End);
    const auto partial = truncated_
        ? hoveredAnchor(&parsed, tail.position() - 1, tail.charFormat().anchorHref())
        : QTextCursor();
    QTextCursor cursor(document_);
    for (auto block = parsed.begin(); block.isValid(); block = block.next()) {
        if (cursor.position() && !block.text().isEmpty())
            cursor.insertText(QStringLiteral(" "), QTextCharFormat());
        for (auto it = block.begin(); !it.atEnd(); ++it) {
            const auto fragment = it.fragment();
            const auto source = fragment.charFormat();
            QTextCharFormat format;
            if (source.isImageFormat()) {
                if (!source.hasProperty(MessageFormatter::RegistryEmojiSourceProperty)) continue;
                format = source;
            }
            // Never navigate to a partial URL at the source length limit.
            const bool cut = !partial.isNull() && fragment.position() >= partial.selectionStart();
            if (source.isAnchor() && !cut) {
                format.setAnchor(true);
                format.setAnchorHref(source.anchorHref());
                format.setForeground(palette().color(QPalette::Link));
                format.setFontUnderline(false);
            }
            if (cut && format.isAnchor()) {
                format.setAnchor(false);
                format.setAnchorHref(QString());
            }
            auto text = fragment.text();
            text.replace(QChar::LineSeparator, QLatin1Char(' '));
            cursor.insertText(text, format);
        }
    }
    if (document_->toPlainText().trimmed().isEmpty()) document_->setPlainText(tr("Attachment"));
    EmojiPresentation::applyUnicode(*document_, EmojiPresentation::Mode::Inline);
    EmojiPresentation::apply(*document_, EmojiPresentation::Mode::Inline, registry);
    labelWidth_ = -1;
    pressed_.clear();
    hovered_ = {};
    unsetCursor();
    update();
}

void InlineThreadExcerpt::layoutExcerpt()
{
    const int left = link_ ? link_->width() + 4 : 0;
    const int available = qMax(0, width() - left);
    origin_ = QPoint(left, (height() - qRound(document_->size().height())) / 2);
    if (available == labelWidth_) return;
    labelWidth_ = available;
    elided_ = document_->idealWidth() > available;
    visibleWidth_ = available;
    if (!elided_) return;
    const int limit = qMax(0, available - fontMetrics().horizontalAdvance(
        link_ ? QStringLiteral("...") : QString(QChar(0x2026))));
    const auto line = document_->begin().layout()->lineAt(0);
    const int pos = line.xToCursor(limit, QTextLine::CursorOnCharacter);
    visibleWidth_ = qBound(0, qRound(line.cursorToX(pos)), limit);
}

void InlineThreadExcerpt::paintEvent(QPaintEvent*)
{
    if (!document_) return;
    layoutExcerpt();
    QPainter painter(this);
    painter.translate(origin_);
    QAbstractTextDocumentLayout::PaintContext context;
    context.palette = palette();
    context.palette.setColor(QPalette::Text, palette().color(QPalette::PlaceholderText));
    if (!hovered_.isNull()) {
        QAbstractTextDocumentLayout::Selection selection;
        selection.cursor = hovered_;
        selection.format.setFontUnderline(true);
        context.selections.append(selection);
    }
    painter.save();
    painter.setClipRect(0, 0, visibleWidth_, height());
    document_->documentLayout()->draw(&painter, context);
    painter.restore();
    if (elided_) {
        painter.setPen(palette().color(QPalette::PlaceholderText));
        painter.drawText(QRect(visibleWidth_, -origin_.y(), labelWidth_ - visibleWidth_, height()),
                         Qt::AlignVCenter, link_ ? QStringLiteral("...") : QString(QChar(0x2026)));
    }
}

QString InlineThreadExcerpt::anchorAt(QPoint point)
{
    if (!document_) return {};
    layoutExcerpt();
    point -= origin_;
    if (point.x() < 0 || point.x() >= visibleWidth_) return {};
    return document_->documentLayout()->anchorAt(point);
}

void InlineThreadExcerpt::leaveEvent(QEvent*)
{
    if (hovered_.isNull()) return;
    unsetCursor();
    hovered_ = {};
    update();
}

void InlineThreadExcerpt::mouseMoveEvent(QMouseEvent* event)
{
    const auto href = anchorAt(event->pos());
    QTextCursor cursor;
    if (!href.isEmpty()) {
        const int pos = document_->documentLayout()->hitTest(event->pos() - origin_, Qt::ExactHit);
        cursor = hoveredAnchor(document_, pos, href);
    }
    if (cursor != hovered_) {
        hovered_ = cursor;
        if (cursor.isNull()) unsetCursor();
        else setCursor(Qt::PointingHandCursor);
        update();
    }
    if (pressed_.isEmpty()) event->ignore();
}

void InlineThreadExcerpt::mousePressEvent(QMouseEvent* event)
{
    pressed_ = event->button() == Qt::LeftButton ? anchorAt(event->pos()) : QString();
    if (pressed_.isEmpty()) event->ignore();
}

void InlineThreadExcerpt::mouseReleaseEvent(QMouseEvent* event)
{
    const auto href = pressed_;
    pressed_.clear();
    if (href.isEmpty()) event->ignore();
    else if (account_ && channel_ && event->button() == Qt::LeftButton && href == anchorAt(event->pos()))
        account_->navigation().openUrl(QUrl(href));
}
} // namespace Mattermost
