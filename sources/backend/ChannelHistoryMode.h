// SPDX-License-Identifier: MIT
#pragma once

#include <cstdint>

namespace Mattermost {

class BackendChannel;

enum class ThreadDisplayMode { Default = -1, Classic, Inline, LatestResponse };
inline constexpr char ChannelModeKey[] = "threadDisplay/channels";
inline constexpr char DirectModeKey[] = "threadDisplay/direct";
inline constexpr char GroupModeKey[] = "threadDisplay/groups";
inline constexpr char ReorderKey[] = "threadDisplay/reorderMs";
inline constexpr int ClassicCacheWindowSize = 50;
inline constexpr int InlineCacheWindowSize = 50;
inline constexpr int LatestResponseCacheWindowSize = 20;
inline constexpr int ThreadCacheWindowSize = 50;

// Values also identify the persisted channel tail window.
enum class ChannelHistoryMode { Collapsed = 0, Inline = 1 };

std::uint64_t channelHistoryEdge(const BackendChannel& channel, ChannelHistoryMode mode);

constexpr ChannelHistoryMode channelHistoryMode(bool inlineThreads)
{
    return inlineThreads ? ChannelHistoryMode::Inline : ChannelHistoryMode::Collapsed;
}

}
