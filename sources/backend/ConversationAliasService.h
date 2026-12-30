// SPDX-License-Identifier: MIT
#pragma once
#include "options/ConversationAliases.h"

namespace Mattermost {
class Account;
class BackendChannel;

class ConversationAliasService final : public QObject
{
    Q_OBJECT
public:
    explicit ConversationAliasService(Account& account);
    static QString serverName(const BackendChannel& channel);
    // Only the visible peer UI opts into refreshing a directory name.
    QString originalName(const BackendChannel& channel, bool requestDirectory = false) const;
    Aliases::Resolved resolve(const QString& channel, const QString& root, const QString& surface) const;
    QString exact(const QString& channel, const QString& root) const;
    void save(const QString& channel, const QString& root, const QString& text);

signals:
    void changed(const QString& channel, const QString& root);
private:
    Account& account_;
};
}
