#pragma once

#include "ButtonFeedback.h"

#include <QPushButton>
#include <QStyleOptionButton>

namespace Mattermost {

class CompactPushButton final : public QPushButton
{
public:
    using QPushButton::QPushButton;

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        paintButtonFeedback(painter, *this);
        QStyleOptionButton option;
        initStyleOption(&option);
        option.state &= ~(QStyle::State_MouseOver | QStyle::State_Sunken | QStyle::State_Raised);
        style()->drawControl(QStyle::CE_PushButtonLabel, &option, &painter, this);
    }
};

} // namespace Mattermost
