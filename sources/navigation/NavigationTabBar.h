// SPDX-License-Identifier: MIT
#pragma once
#include "ui/DocumentTabBar.h"

namespace Mattermost {
class ThemeToolButton;

class NavigationTabBar final : public DocumentTabBar
{
public:
    struct Decoration {
        bool aliased = false;
        bool marked = false;
    };

    explicit NavigationTabBar(QWidget* parent);
    static QString savedName(QString title, const QString& channelId, bool thread);
    static ThemeToolButton* makeCloseButton(QWidget* parent, const QString& label);
    Decoration decoration(int index) const;
    void present(int index, QString title, bool thread, bool threadSpecific, Decoration state);

protected:
    void paintEvent(QPaintEvent* event) override;
    void changeEvent(QEvent* event) override;
    void tabInserted(int tab) override;

private:
    void refreshCloseButtons();
    void sizeCloseButton(QWidget* close) const;
};
}

Q_DECLARE_METATYPE(Mattermost::NavigationTabBar::Decoration)
