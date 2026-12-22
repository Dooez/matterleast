#pragma once

#include "options/MLOptions.h"

namespace Mattermost::ThreadNavigation {
inline constexpr auto currentTabKey = "navigation/openThreadsInCurrentTab";
inline constexpr auto middleClickKey = "navigation/middleClickThreadInNewTab";

inline bool currentTab()
{
    return MLOptions::instance()->value<bool>(currentTabKey, false);
}

inline bool middleClick()
{
    return MLOptions::instance()->value<bool>(middleClickKey, true);
}
}
