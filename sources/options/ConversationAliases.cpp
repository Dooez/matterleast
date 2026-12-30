#include "ConversationAliases.h"

namespace Mattermost::Aliases {
Store& Store::instance()
{
    static Store store;
    return store;
}

Store::Store()
    : entries_(MLOptions::instance()->optionObject(QStringLiteral("aliases/local"), QVariantMap{}))
{
}

QVariantMap Store::snapshot() const
{
    return entries_->value().toMap();
}

void Store::replace(const QVariantMap& values)
{
    if (values == snapshot()) return;
    entries_->setValue(values);
    emit reset();
}

static QString storageKey(const Target& target)
{
    return QString::number(target.account.size()) + QLatin1Char(':') + target.account
        + target.channel + QLatin1Char('/') + target.root;
}

QString lookup(const Target& target)
{
    return Store::instance().snapshot().value(storageKey(target)).toString();
}

void Store::save(const Target& target, const QString& text)
{
    if (target.account.isEmpty() || target.channel.isEmpty()) return;
    auto values = snapshot();
    const auto id = storageKey(target);
    const auto name = text.trimmed();
    if (values.value(id).toString() == name) return;
    if (name.isEmpty()) values.remove(id);
    else values.insert(id, name);
    entries_->setValue(values);
    emit changed(target);
}

bool active(const QString& surface)
{
    auto* options = MLOptions::instance();
    return options->value(enabled, true) && options->value(surface, surface != header);
}

Resolved resolve(const QString& account, const QString& channel, const QString& root)
{
    if (!root.isEmpty()) {
        const auto name = lookup(key(account, channel, root));
        if (!name.isEmpty()) return {name, true};
    }
    return {lookup(key(account, channel)), false};
}
}
