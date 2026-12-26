// SPDX-License-Identifier: MIT
#pragma once

#include <QString>
class QWidget;

namespace Mattermost {
class Account;
class BackendChannel;

enum class ThreadExcerptMode { Compact, Composer, Full };

QWidget* createInlineThreadExcerpt(Account& account, BackendChannel& channel,
                                   const QString& root, ThreadExcerptMode mode, QWidget* parent);
}
