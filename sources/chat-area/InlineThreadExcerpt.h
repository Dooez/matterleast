// SPDX-License-Identifier: MIT
#pragma once

#include <QCoreApplication>
#include <QPointer>
#include <QWidget>

class QToolButton;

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
    void positionLink();
    void resizeEvent(QResizeEvent*) override;
    void changeEvent(QEvent*) override;
    void paintEvent(QPaintEvent*) override;

    QPointer<BackendChannel> channel_;
    QString root_, text_, label_, knownReply_;
    int labelWidth_ = -1;
    QToolButton* link_ = nullptr;
    bool existing_ = false;
    bool missing_ = false;
    QuotedPostPreview* draftPreview_ = nullptr;
};
}
