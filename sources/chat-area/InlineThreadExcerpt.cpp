// SPDX-License-Identifier: MIT
#include "InlineThreadExcerpt.h"
#include "QuotedPostPreview.h"
#include <QVBoxLayout>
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
    : QWidget(parent), channel_(&channel), root_(root)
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
        setAttribute(Qt::WA_TransparentForMouseEvents, !preview);
    }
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
    if (post) snippet = draftPreview_ ? post->message : post->message.left(limit).simplified();
    if (!draftPreview_ && post && post->message.size() > limit) {
        snippet.truncate(limit - 1);
        if (!snippet.isEmpty() && snippet.at(snippet.size() - 1).isHighSurrogate())
            snippet.chop(1);
        snippet += QChar(0x2026);
    }
    labelWidth_ = -1;
    text_ = !post ? tr("Thread starter unavailable")
        : post->isDeleted ? tr("Deleted message")
        : snippet.isEmpty() ? tr("Attachment") : snippet;
    refreshContext();
    update();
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
        draftPreview_->setPreview(tr("Thread starter"), text_);
        return;
    }
    if (!link_) {
        setAccessibleName(text_);
        return;
    }
    existing_ = hasReplies();
    link_->setText(existing_
        ? QCoreApplication::translate("InlineThreadExcerpt", "Replying in thread")
        : QCoreApplication::translate("InlineThreadExcerpt", "Starting a thread"));
    setAccessibleName(link_->text() + QLatin1Char(' ') + text_);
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
    if (event->type() == QEvent::FontChange) {
        labelWidth_ = -1;
        positionLink();
    }
}

void InlineThreadExcerpt::paintEvent(QPaintEvent*)
{
    if (draftPreview_) return;
    QPainter painter(this);
    const auto metrics = fontMetrics();
    const QRect area = rect().adjusted(link_ ? link_->width() + 4 : 0, 0, 0, 0);
    if (area.isEmpty()) return;
    painter.setPen(palette().color(QPalette::PlaceholderText));
    if (area.width() != labelWidth_) {
        labelWidth_ = area.width();
        label_ = metrics.elidedText(text_, Qt::ElideRight, area.width());
        if (link_ && label_ != text_ && label_.endsWith(QChar(0x2026))) {
            // Reserve the difference between Qt's ellipsis and three literal dots.
            const auto dots = QStringLiteral("...");
            const int extra = metrics.horizontalAdvance(dots) - metrics.horizontalAdvance(QChar(0x2026));
            label_ = metrics.elidedText(text_, Qt::ElideRight, area.width() - qMax(0, extra));
            if (label_.endsWith(QChar(0x2026))) {
                label_.chop(1);
                label_ += dots;
            }
        }
    }
    painter.drawText(area, Qt::AlignVCenter | Qt::TextSingleLine, label_);
}
} // namespace Mattermost
