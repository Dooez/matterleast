#pragma once
#include "options/MLOptions.h"

namespace Mattermost::Aliases {
inline const QString enabled = QStringLiteral("aliases/enabled");
inline const QString distinguish = QStringLiteral("aliases/distinguish");
inline const QString channels = QStringLiteral("aliases/channels");
inline const QString activity = QStringLiteral("aliases/activity");
inline const QString header = QStringLiteral("aliases/header");
inline const QString thread = QStringLiteral("aliases/thread");
inline const QString tabs = QStringLiteral("aliases/tabs");

struct Resolved {
    QString name;
    bool threadSpecific = false;
};

struct Target {
    QString account;
    QString channel;
    QString root;

    bool affects(const QString& accountId, const QString& channelId, const QString& rootId) const
    {
        return account == accountId && channel == channelId && (root.isEmpty() || root == rootId);
    }
};

inline Target key(const QString& account, const QString& channel, const QString& root = {})
{
    return {account, channel, root};
}

// One persistence owner for all profiles, including accounts not currently loaded.
// Only explicit bulk replacement invalidates every presentation.
class Store final : public QObject
{
    Q_OBJECT
public:
    static Store& instance();
    QVariantMap snapshot() const;
    void replace(const QVariantMap& values);
    void save(const Target& target, const QString& text);
signals:
    void changed(const Mattermost::Aliases::Target& target);
    void reset();
private:
    Store();
    MLOptionObject* const entries_;
};

QString lookup(const Target& target);
bool active(const QString& surface);
Resolved resolve(const QString& account, const QString& channel, const QString& root);

template<class Refresh>
void observe(QObject* owner, const QString& surface, Refresh refresh)
{
    QObject::connect(&Store::instance(), &Store::reset, owner, refresh);
    for (const auto& option : {enabled, surface})
        QObject::connect(MLOptions::instance()->optionObject(option, option != header),
                         &MLOptionObject::changed, owner, refresh);
}
}
