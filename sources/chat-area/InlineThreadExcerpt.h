// SPDX-License-Identifier: MIT
#pragma once

#include <QCoreApplication>
#include <QPointer>
#include <QWidget>
#include <QTextCursor>

class QToolButton;
class QTextDocument;

namespace Mattermost {
class Account;
class BackendChannel;
class QuotedPostPreview;

enum class ThreadExcerptMode { Compact, Composer, Collection, Draft };

class InlineThreadExcerpt final : public QWidget {
    Q_DECLARE_TR_FUNCTIONS(Mattermost::InlineThreadExcerpt)
public:
    InlineThreadExcerpt(Account& account, BackendChannel& channel, const QString& root,
                        ThreadExcerptMode mode, QWidget* parent);
    QSize sizeHint() const override;

    // Collections supply viewport demand. Other callers load immediately.
    bool needsStarter() const { return missing_; }
    void refresh();

private:
    bool hasReplies();
    void refreshContext();
    void updateReplyLink();
    void positionLink();
    void resizeEvent(QResizeEvent*) override;
    void changeEvent(QEvent*) override;
    void paintEvent(QPaintEvent*) override;

    QPointer<BackendChannel> channel_;
    void rebuildDocument();
    void layoutExcerpt();
    QString anchorAt(QPoint point);
    void leaveEvent(QEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;

    QPointer<Account> account_;
    QTextDocument* document_ = nullptr;
    QString root_, text_, pressed_, knownReply_;
    QPoint origin_;
    QTextCursor hovered_;
    int visibleWidth_ = 0;
    bool elided_ = false;
    bool truncated_ = false;
    int labelWidth_ = -1;
    QToolButton* link_ = nullptr;
    bool existing_ = false;
    bool missing_ = false;
    QuotedPostPreview* draftPreview_ = nullptr;
};
}
