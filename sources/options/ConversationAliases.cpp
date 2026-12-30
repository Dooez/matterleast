#include "ConversationAliases.h"

namespace Mattermost::Aliases {
MLOptionObject* entries()
{
    return MLOptions::instance()->optionObject(QStringLiteral("aliases/local"), QVariantMap{});
}

QString key(const QString& account, const QString& channel, const QString& root)
{
    return QString::number(account.size()) + QLatin1Char(':') + account + channel + QLatin1Char('/') + root;
}

QString lookup(const QString& id)
{
    return entries()->value().toMap().value(id).toString();
}

void save(const QString& id, const QString& text)
{
    auto values = entries()->value().toMap();
    const auto name = text.trimmed();
    if (values.value(id).toString() == name) return;
    if (name.isEmpty()) values.remove(id);
    else values.insert(id, name);
    entries()->setValue(values);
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
