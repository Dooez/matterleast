// SPDX-License-Identifier: MIT
#pragma once

#include "backend/Account.h"
#include "backend/PostRepository.h"
#include "backend/types/BackendChannel.h"
#include "backend/types/BackendPost.h"
#include "graphics/AppearancePalette.h"
#include "ui/IconUtils.h"
#include "navigation/AppNavigationService.h"
#include <QToolButton>
#include <QCoreApplication>
#include <QPainter>
#include <QPointer>
#include <QWidget>

namespace Mattermost {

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
        IconUtils::tintedSymbolicIcon(QStringLiteral(":/icons/message-balloon"),
                                      AppearancePalette::threadAccent(root_, palette()))
            .paint(&painter, width() - side, (height() - side) / 2, side, side);
    }

    QString root_;
};

class InlineThreadExcerpt final : public QWidget {
public:
    InlineThreadExcerpt(Account& account, BackendChannel& channel, QString root,
                        bool preview, QWidget* parent)
        : QWidget(parent), channel_(channel), root_(root)
    {
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        setAttribute(Qt::WA_TransparentForMouseEvents, !preview);
        if (preview) {
            setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
            link_ = new ThreadPreviewLink(root_, this);
            connect(link_, &QToolButton::clicked, this, [this, &account] {
                if (existing_)
                    account.navigation().openThread(channel_.id, root_, false);
                else
                    account.navigation().openThreadRootInChannel(channel_.id, root_, false);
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
        if (channel.postIdToPost.contains(root)) {
            refresh();
        } else {
            text_ = tr("Loading thread starter…");
            refreshContext();
            account.posts().loadPost(root, [guard = QPointer<InlineThreadExcerpt>(this)](const auto&) {
                if (guard) guard->refresh();
            });
        }
    }

    QSize sizeHint() const override { return {100, fontMetrics().lineSpacing() + 4}; }

private:
    void refresh()
    {
        const auto* post = channel_.postIdToPost.value(root_);
        text_ = !post ? tr("Thread starter unavailable")
            : post->isDeleted ? tr("Deleted message")
            : post->message.trimmed().isEmpty() ? tr("Attachment") : post->message.simplified();
        refreshContext();
        update();
    }

    void refreshContext()
    {
        if (!link_) {
            setAccessibleName(text_);
            return;
        }
        const auto* root = channel_.postIdToPost.value(root_);
        // A reply can be loaded before its starter or its server summary.
        existing_ = !root || root->reply_count > 0;
        if (!existing_ && root->has_thread) {
            for (const auto& post : channel_.posts) {
                if (post->root_id == root_ && !post->isDeleted) {
                    existing_ = true;
                    break;
                }
            }
        }
        link_->setText(existing_
            ? QCoreApplication::translate("InlineThreadExcerpt", "Replying in thread")
            : QCoreApplication::translate("InlineThreadExcerpt", "Starting a thread"));
        setAccessibleName(link_->text() + QLatin1Char(' ') + text_);
        positionLink();
    }

    void positionLink()
    {
        if (!link_) return;
        const auto hint = link_->sizeHint();
        const int available = qMax(0, width() - 4 - fontMetrics().horizontalAdvance(QStringLiteral("...")));
        link_->setGeometry(0, (height() - hint.height()) / 2, qMin(available, hint.width()), hint.height());
    }

    void resizeEvent(QResizeEvent*) override { positionLink(); }
    void changeEvent(QEvent* event) override
    {
        QWidget::changeEvent(event);
        if (event->type() == QEvent::FontChange) positionLink();
    }

    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        const auto metrics = fontMetrics();
        const QRect area = rect().adjusted(link_ ? link_->width() + 4 : 0, 0, 0, 0);
        if (area.isEmpty()) return;
        QString label = metrics.elidedText(text_, Qt::ElideRight, area.width());
        if (link_ && label != text_ && label.endsWith(QChar(0x2026))) {
            // Reserve the difference between Qt's ellipsis and three literal dots.
            const auto dots = QStringLiteral("...");
            const int extra = metrics.horizontalAdvance(dots) - metrics.horizontalAdvance(QChar(0x2026));
            label = metrics.elidedText(text_, Qt::ElideRight, area.width() - qMax(0, extra));
            if (label.endsWith(QChar(0x2026))) {
                label.chop(1);
                label += dots;
            }
        }
        painter.setPen(palette().color(QPalette::PlaceholderText));
        painter.drawText(area, Qt::AlignVCenter | Qt::TextSingleLine, label);
    }

    BackendChannel& channel_;
    QString root_, text_;
    ThreadPreviewLink* link_ = nullptr;
    bool existing_ = false;
};
}
