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

MLOptionObject* entries();
QString key(const QString& account, const QString& channel, const QString& root = {});
QString lookup(const QString& id);
void save(const QString& id, const QString& text);
bool active(const QString& surface);
Resolved resolve(const QString& account, const QString& channel, const QString& root);

template<class Refresh>
void observe(QObject* owner, const QString& surface, Refresh refresh)
{
    QObject::connect(entries(), &MLOptionObject::changed, owner, refresh);
    for (const auto& option : {enabled, surface})
        QObject::connect(MLOptions::instance()->optionObject(option, option != header),
                         &MLOptionObject::changed, owner, refresh);
}
}
