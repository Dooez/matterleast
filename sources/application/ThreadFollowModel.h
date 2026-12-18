// SPDX-License-Identifier: MIT
#pragma once

#include <QObject>
#include <QPointer>
#include <QString>

namespace Mattermost {
class Account;
class Backend;
class BackendChannel;

// View-local command state, not a second Following queue or membership cache.
class ThreadFollowModel final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool following READ following NOTIFY changed)
    Q_PROPERTY(bool canToggle READ canToggle NOTIFY changed)
    Q_PROPERTY(bool loading READ loading NOTIFY changed)
    Q_PROPERTY(bool known READ known NOTIFY changed)
public:
    static QString teamFor(Account& account, const BackendChannel& channel,
                           const QString& root, const QString& teamContext);
    void bind(Backend* session, const QString& team, const QString& root);
    void clear() { bind(nullptr, {}, {}); }
    bool loading() const { return _loading; }
    bool known() const { return _known; }
    bool following() const { return _following; }
    bool canToggle() const;
    void toggle();
signals:
    void changed();
    void failed();
private:
    QPointer<Backend> _session;
    QObject* _scope = nullptr;
    QString _team, _root;
    bool _known = false, _following = false, _loading = false;
};
}
