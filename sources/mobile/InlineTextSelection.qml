// SPDX-License-Identifier: MIT
import QtQuick

// The editor and both handles share the bubble's coordinate system. Never
// focus an Android input control or open the IME for a read-only selection.
Item {
    id: surface
    required property string html
    required property font textFont
    readonly property alias editor: text
    implicitHeight: Math.ceil(text.contentHeight) + 32

    TextEdit {
        id: text
        objectName: "messageSelectionText"
        width: parent.width
        y: 16
        height: contentHeight
        font: surface.textFont
        text: surface.html
        textFormat: TextEdit.RichText
        wrapMode: TextEdit.Wrap
        color: MobileTheme.primaryText
        selectionColor: MobileTheme.accent
        selectedTextColor: MobileTheme.accentText
        readOnly: true
        persistentSelection: true
        activeFocusOnPress: false
        selectByMouse: false
        enabled: false
        Component.onCompleted: selectAll()
    }

    // The timeline can still steal vertical flicks from the text. Only the
    // two grips own their drag exclusively, including for multi-line ranges.
    MouseArea {
        anchors.fill: text
        property int anchor: 0
        property bool dragged: false
        onPressed: function(mouse) {
            anchor = text.positionAt(mouse.x, mouse.y)
            dragged = false
        }
        onPositionChanged: function(mouse) {
            if (!pressed) return
            const end = text.positionAt(mouse.x, mouse.y)
            if (end !== anchor) {
                dragged = true
                text.select(anchor, end)
            }
        }
        onReleased: function(mouse) {
            if (dragged || !text.length) return
            text.cursorPosition = Math.min(anchor, text.length - 1)
            text.selectWord()
            if (!text.selectedText.length) text.selectAll()
        }
    }

    component Grip: Item {
        id: grip
        required property bool first
        readonly property int index: first ? text.selectionStart : text.selectionEnd
        readonly property rect caret: {
            // Recompute after wrapping as well as selection changes.
            const layoutWidth = text.width
            const layoutHeight = text.contentHeight
            return text.positionToRectangle(index)
        }
        readonly property real edge: text.y + caret.y + (first ? 0 : caret.height)
        width: 40
        height: 40
        x: caret.x - width / 2
        y: edge - height / 2 + (first ? -8 : 8)
        visible: text.selectionEnd > text.selectionStart
        DragHandler {
            objectName: grip.first ? "startGripDrag" : "endGripDrag"
            target: null
            dragThreshold: 0
            grabPermissions: PointerHandler.CanTakeOverFromAnything
            property point origin
            function updateRange() {
                if (!active) return
                // The grip itself moves with every change of selection. Use
                // the movement in scene coordinates relative to the press.
                const dx = centroid.scenePosition.x - centroid.scenePressPosition.x
                const dy = centroid.scenePosition.y - centroid.scenePressPosition.y
                const pos = text.positionAt(origin.x + dx, origin.y + dy)
                if (grip.first && pos < text.selectionEnd)
                    text.select(pos, text.selectionEnd)
                else if (!grip.first && pos > text.selectionStart)
                    text.select(text.selectionStart, pos)
            }
            onActiveChanged: if (active) {
                origin = Qt.point(grip.caret.x, grip.caret.y + grip.caret.height / 2)
                updateRange()
            }
            onCentroidChanged: updateRange()
        }
        Rectangle {
            anchors.centerIn: parent
            width: 16
            height: 16
            radius: 8
            color: MobileTheme.accent
            border.color: MobileTheme.surface
        }
        Rectangle {
            x: parent.width / 2 - 1
            y: parent.height / 2 + (grip.first ? 6 : -6 - height)
            width: 2
            height: grip.caret.height + 2
            color: MobileTheme.accent
        }
    }
    Grip { first: true; objectName: "messageSelectionStart" }
    Grip { first: false; objectName: "messageSelectionEnd" }
}
