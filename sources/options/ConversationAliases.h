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

inline MLOptionObject* entries()
{
    return MLOptions::instance()->optionObject(QStringLiteral("aliases/local"), QVariantMap{});
}

inline QString key(const QString& account, const QString& channel, const QString& root = {})
{
    return QString::number(account.size()) + QLatin1Char(':') + account + channel + QLatin1Char('/') + root;
}

inline QString lookup(const QString& id)
{
    return entries()->value().toMap().value(id).toString();
}

inline void save(const QString& id, const QString& text)
{
    auto values = entries()->value().toMap();
    const auto name = text.trimmed();
    if (name.isEmpty()) values.remove(id);
    else values.insert(id, name);
    entries()->setValue(values);
}

inline bool active(const QString& surface)
{
    auto* options = MLOptions::instance();
    return options->value(enabled, true) && options->value(surface, surface != header);
}

template<class Refresh>
void observe(QObject* owner, const QString& surface, Refresh refresh)
{
    QObject::connect(entries(), &MLOptionObject::changed, owner, refresh);
    for (const auto& option : {enabled, distinguish, surface})
        QObject::connect(MLOptions::instance()->optionObject(option, option != header),
                         &MLOptionObject::changed, owner, refresh);
}
}
