#include "SidebarTeamProjection.h"

#include <algorithm>
#include <utility>

namespace Mattermost {

SidebarTeamProjection projectSidebarTeam(
    const SidebarTeamState& state, bool merged, bool searching,
    const QString& personalChannelId, const SidebarVisibleChannels& visibleChannels,
    const std::function<bool(const QString&)>& isDirectConversation)
{
    SidebarTeamProjection result;
    QSet<QString> seen;
    for (const QString& categoryId : state.order) {
        const auto* category = state.category(categoryId);
        if (!category || seen.contains(categoryId))
            continue;
        seen.insert(categoryId);

        const bool directs = category->type == QLatin1String("direct_messages");
        QStringList ids = visibleChannels(*category, true);
        if (merged && directs) {
            // The shared branch replaces only the default DM/GM category.
            // Favorites and custom categories retain their server membership.
            ids.erase(std::remove_if(ids.begin(), ids.end(), isDirectConversation), ids.end());
        }
        if (searching && directs) {
            // Keep the unfiltered occurrences alive; the view hides nonmatches.
            const QSet<QString> matches(ids.cbegin(), ids.cend());
            result.searchMatches.insert(categoryId, matches);
            for (const QString& id : visibleChannels(*category, false)) {
                if (!matches.contains(id))
                    ids.append(id);
            }
        }
        if (category->type == QLatin1String("favorites") && !personalChannelId.isEmpty())
            ids.removeAll(personalChannelId);

        // Keep the desired membership for suppressed categories as well:
        // legacy reconciliation uses it when identifying movable rows.
        result.channelIds.insert(categoryId, std::move(ids));
        if (!merged || !directs)
            result.categoryOrder.append(categoryId);
    }
    // A snapshot can contain the same DM in Favorites and Direct Messages.
    // Deduplicate only rendered rows, independently of category order.
    if (!merged && !searching) {
        const auto* favorites = state.categoryByType(QStringLiteral("favorites"));
        const auto* direct = state.categoryByType(QStringLiteral("direct_messages"));
        if (favorites && direct && result.channelIds.contains(direct->id)) {
            const auto ids = result.channelIds.value(favorites->id);
            const QSet<QString> pinned(ids.cbegin(), ids.cend());
            auto& rows = result.channelIds[direct->id];
            rows.erase(std::remove_if(rows.begin(), rows.end(), [&](const QString& id) {
                return pinned.contains(id) && isDirectConversation(id);
            }), rows.end());
        }
    }
    return result;
}

} // namespace Mattermost
