// SPDX-License-Identifier: MIT
#pragma once

#include <QCoreApplication>
#include <QPointer>
#include <QWidget>

class QToolButton;

namespace Mattermost {
class Account;
class BackendChannel;

enum class ThreadExcerptMode { Compact, Composer, Collection, Full };

class InlineThreadExcerpt final : public QWidget {
    Q_DECLARE_TR_FUNCTIONS(Mattermost::InlineThreadExcerpt)
public:
    InlineThreadExcerpt(Account& account, BackendChannel& channel, const QString& root,
                        ThreadExcerptMode mode, QWidget* parent);
    QSize sizeHint() const override;
    int heightForWidth(int width) const override;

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
    mutable int labelWidth_ = -1;
    mutable int wrappedHeight_ = 0;
    QToolButton* link_ = nullptr;
    bool existing_ = false;
    bool missing_ = false;
    const bool full_;
};
}
