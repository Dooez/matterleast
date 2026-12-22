// SPDX-License-Identifier: MIT
#pragma once

#include <cstdint>

namespace Mattermost {

class BackendChannel;

// Values also identify the persisted channel tail window.
enum class ChannelHistoryMode { Collapsed = 0, Inline = 1 };

std::uint64_t channelHistoryEdge(const BackendChannel& channel, ChannelHistoryMode mode);

constexpr ChannelHistoryMode channelHistoryMode(bool inlineThreads)
{
    return inlineThreads ? ChannelHistoryMode::Inline : ChannelHistoryMode::Collapsed;
}

}
