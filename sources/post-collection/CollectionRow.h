// SPDX-License-Identifier: MIT
#pragma once

#include <QFrame>
#include <functional>

class QAbstractButton;

namespace Mattermost {
class PostWidget;

// All anchors are owned by this materialized row.
struct CollectionRow final : QFrame {
    using QFrame::QFrame;
    QAbstractButton* title = nullptr;
    QAbstractButton* thread = nullptr;
    PostWidget* message = nullptr;
    std::function<void(bool)> jump;
};
} // namespace Mattermost
