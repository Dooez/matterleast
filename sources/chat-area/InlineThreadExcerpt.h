// SPDX-License-Identifier: MIT
#pragma once

#include <QString>
class QWidget;

namespace Mattermost {
class Account;
class BackendChannel;

QWidget* createInlineThreadExcerpt(Account& account, BackendChannel& channel,
                                   const QString& root, bool preview, QWidget* parent);
}
