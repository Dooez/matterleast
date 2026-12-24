#pragma once
#include "options/MLOptions.h"
#include <QKeySequence>
#include <QCoreApplication>

namespace Mattermost::VimOptions {
inline QString reference()
{
    return QCoreApplication::translate("Mattermost::SettingsWindow", "Ctrl+O / Ctrl+I — back / forward\nG — newest message\ngt / gT — next / previous tab\ngc / ga / gs — Channels / Activity / sidebar\ngm / gh / gl — main / left / right\ngi — focus composer • i / I — type • Esc — cancel or leave\n/ — Find • f / F — follow / new tab\nMessage headers open the menu.\nShift reverses tab choice. Ctrl opens the context menu.");
}
inline constexpr const char* defaults[] = {"J", "K", "Ctrl+D", "Ctrl+U"};
inline MLOptionObject* enabled()
{
    return MLOptions::instance()->optionObject<bool>(QStringLiteral("navigation/vimEnabled"), false);
}
inline MLOptionObject* motion(int i)
{
    static constexpr const char* names[] = {"down", "up", "halfDown", "halfUp"};
    return MLOptions::instance()->optionObject<QString>(
        QStringLiteral("navigation/vim/") + QString::fromLatin1(names[i]), QString::fromLatin1(defaults[i]));
}
inline QKeySequence binding(int i)
{
    return QKeySequence::fromString(motion(i)->value().toString(), QKeySequence::PortableText);
}
}
