#pragma once

#include "options/MLOptions.h"

namespace Mattermost::ThreadNavigation {
inline constexpr auto messageClickKey = "navigation/openThreadOnMessageClick";
inline constexpr auto messageLinkKey = "navigation/openThreadsOnChannelMessageLinks";
inline constexpr auto currentTabKey = "navigation/openThreadsInCurrentTab";
inline constexpr auto middleClickKey = "navigation/middleClickThreadInNewTab";

inline bool messageClick()
{
    return MLOptions::instance()->value<bool>(messageClickKey, true);
}

inline bool currentTab()
{
    return MLOptions::instance()->value<bool>(currentTabKey, false);
}

inline bool middleClick()
{
    return MLOptions::instance()->value<bool>(middleClickKey, true);
}
}
