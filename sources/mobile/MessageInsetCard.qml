// Copyright (c) 2026 Sergei Ilinykh
// SPDX-License-Identifier: MIT
import QtQuick

Rectangle {
    id: card
    default property alias content: body.data
    required property color accent
    readonly property bool rightToLeft: Qt.application.layoutDirection === Qt.RightToLeft

    implicitHeight: body.implicitHeight + 12
    radius: 6
    color: MobileTheme.surface

    Rectangle {
        x: card.rightToLeft ? card.width - width : 0
        width: 3
        height: card.height
        radius: 2
        color: card.accent
    }
    Column {
        id: body
        x: card.rightToLeft ? 6 : 10
        y: 6
        width: Math.max(0, card.width - 16)
        spacing: 4
    }
}
