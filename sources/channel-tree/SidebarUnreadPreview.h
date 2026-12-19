#pragma once

#include <QCoreApplication>

#include "backend/Account.h"
#include "backend/ConversationsManager.h"
#include "backend/FollowingModel.h"
#include "backend/Storage.h"
#include "backend/types/BackendChannel.h"
#include "backend/types/BackendPost.h"

namespace Mattermost {

// Called only when painting an expanded conversation. Do not open a post
// source here since doing so could request history for every visible row.
inline QString sidebarUnreadPreview(Account* account, const QString& channelId,
                                    const QString& threadId = {})
{
    auto* storage = account ? account->storage() : nullptr;
    auto* channel = storage ? storage->getChannelById(channelId) : nullptr;
    if (!channel) return {};
    auto& conversations = account->conversations();
    const bool thread = !threadId.isEmpty();
    if (!thread && !conversations.isChannelUnread(*channel)) return {};
    const auto* entry = account->following().findEntry(channelId, threadId);
    if (thread && (!entry || entry->unreadReplies <= 0)) return {};
    const auto count = thread ? uint64_t(entry->unreadReplies)
                              : conversations.channelUnreadMessageCount(*channel, true);
    if (!count) return {};
    const auto fallback = QCoreApplication::translate("Mattermost::ChannelTree", "Unread: %1")
                              .arg(qulonglong(count));
    const auto visible = [&](const BackendPost* post) {
        return post && !post->isDeleted && !post->delete_at && post->root_id == threadId
            && (thread || !post->hidden);
    };
    const auto preview = [&](const BackendPost* post) {
        const auto line = post->message.left(256).simplified();
        return line.isEmpty() ? fallback : line;
    };
    // Prefer the same explicit resume point as ChatLogWidget. Never
    // substitute the latest post for a missing unread target.
    if (entry && !entry->firstUnreadPostId.isEmpty()) {
        const auto* post = channel->postIdToPost.value(entry->firstUnreadPostId);
        return visible(post) ? preview(post) : fallback;
    }
    constexpr int scanLimit = 100;
    if (count > scanLimit) return fallback;
    auto remaining = count;
    const auto viewed = thread ? entry->lastViewedAt : conversations.channelLastViewedTime(channelId);
    int budget = scanLimit;
    for (auto it = channel->posts.crbegin(); it != channel->posts.crend() && budget-- > 0; ++it) {
        const auto* post = it->get();
        if (!visible(post)) continue;
        if (post->create_at <= viewed) break;
        if (--remaining == 0) return preview(post);
    }
    return fallback;
}

} // namespace Mattermost
