// SPDX-License-Identifier: MIT
#include "ConversationAliasService.h"
#include "Account.h"
#include "Storage.h"
#include "types/BackendChannel.h"

namespace Mattermost {
ConversationAliasService::ConversationAliasService(Account& account) : account_(account)
{
    connect(&Aliases::Store::instance(), &Aliases::Store::changed, this,
            [this](const Aliases::Target& target) {
        if (target.account == account_.id()) emit changed(target.channel, target.root);
    });
}

QString ConversationAliasService::originalName(const BackendChannel& channel, bool requestDirectory) const
{
#ifdef MATTERLEAST_HAS_DIRECTORY
    if (channel.type == BackendChannel::directChannel) {
        if (auto* peer = account_.storage()->getUserById(channel.name)) {
            const auto local = account_.directoryName(*peer, requestDirectory);
            if (!local.isEmpty()) return local;
        }
    }
#else
    Q_UNUSED(requestDirectory);
#endif
    return serverName(channel);
}

QString ConversationAliasService::serverName(const BackendChannel& channel)
{
    auto name = channel.display_name.trimmed();
    if (name.isEmpty()) name = channel.name.trimmed();
    return name.isEmpty() ? channel.id : name;
}

Aliases::Resolved ConversationAliasService::resolve(
    const QString& channel, const QString& root, const QString& surface) const
{
    if (!Aliases::active(surface)) return {};
    return Aliases::resolve(account_.id(), channel, root);
}

QString ConversationAliasService::exact(const QString& channel, const QString& root) const
{
    return Aliases::lookup(Aliases::key(account_.id(), channel, root));
}

void ConversationAliasService::save(const QString& channel, const QString& root, const QString& text)
{
    Aliases::Store::instance().save(Aliases::key(account_.id(), channel, root), text);
}
}
