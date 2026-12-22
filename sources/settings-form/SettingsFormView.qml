// Copyright (c) 2026 Sergei Ilinykh
// SPDX-License-Identifier: MIT
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtQuick.Dialogs

GridLayout {
    id: view
    columns: 1
    required property var form
    // Optional QtGui bridge, supplied only by hosts exposing font fields.
    property var fontCodec: null
    property string page: ""
    readonly property var fields: form.fields.filter(field => !field.hidden && (!page.length || field.page === page))
    rowSpacing: 8
    Repeater {
        model: view.fields
        delegate: ColumnLayout {
            id: row
            required property var modelData
            required property int index
            readonly property var field: modelData
            readonly property bool paired: field.presentation === "pairedCheck"
            readonly property var placement: paired ? view.form.pairedRows[field.key] : undefined
            Layout.row: placement ? index + placement.offset : index
            Layout.column: 0
            readonly property var values: view.form.values
            readonly property var currentValue: values[field.key]
            readonly property string section: String(field.group || (!view.page.length ? field.pageTitle : "") || "")
            readonly property var previous: index > 0 ? view.fields[index - 1] : ({})
            Layout.fillWidth: true
            spacing: 4
            Label {
                Layout.fillWidth: true
                visible: row.section.length > 0 && (row.placement ? row.placement.position === 0
                    : row.field.page !== row.previous.page || row.field.group !== row.previous.group)
                text: row.section
                font.bold: true
                textFormat: Text.PlainText
                wrapMode: Text.WordWrap
            }
            Label {
                Layout.fillWidth: true
                visible: !row.paired && row.field.type !== "boolean"
                text: row.field.title + (row.field.suffix ? " (" + String(row.field.suffix).trim() + ")" : "")
                textFormat: Text.PlainText
                wrapMode: Text.WordWrap
            }
            Loader {
                Layout.fillWidth: true
                visible: !row.paired
                active: visible
                enabled: row.values ? view.form.enabled(row.field.key) : false
                sourceComponent: row.field.type === "boolean" ? toggle
                    : row.field.type === "integer" ? numeric
                    : row.field.type === "choice" ? choice
                    : row.field.type === "font" || row.field.type === "fontFamily"
                        ? fontField : textField
            }
            ToolSeparator {
                Layout.fillWidth: true
                orientation: Qt.Horizontal
                visible: !!row.placement && row.placement.separator
            }
            Loader {
                Layout.fillWidth: true
                active: row.paired
                visible: active
                sourceComponent: GridLayout {
                    columns: 3
                    columnSpacing: 4
                    Repeater {
                        model: row.placement && row.placement.position === 0 ? row.field.headings : []
                        Label {
                            required property string modelData
                            required property int index
                            text: modelData
                            Layout.preferredWidth: index === 0 ? 112 : index === 1 ? 56 : -1
                            Layout.fillWidth: index === 2
                            wrapMode: Text.Wrap
                        }
                    }
                    Loader {
                        sourceComponent: numeric
                        enabled: row.values ? view.form.enabled(row.field.key) : false
                        Layout.preferredWidth: 112
                    }
                    CheckBox {
                        objectName: row.field.checkKey
                        Accessible.name: row.field.title
                        Layout.preferredWidth: 56
                        Layout.minimumHeight: 48
                        checked: !!row.values[row.field.checkKey]
                        onToggled: {
                            if (view.form.setValue(row.field.checkKey, checked))
                                view.form.sortPairedRows()
                            else
                                checked = Qt.binding(function() { return !!row.values[row.field.checkKey] })
                        }
                    }
                    Label {
                        text: row.field.title
                        textFormat: Text.PlainText
                        wrapMode: Text.Wrap
                        Layout.fillWidth: true
                    }
                }
            }
            Component {
                id: toggle
                Switch {
                    objectName: String(row.field.objectName || row.field.key)
                    text: row.field.title
                    checked: !!row.currentValue
                    onToggled: if (!view.form.setValue(row.field.key, checked))
                        checked = Qt.binding(function() { return !!row.currentValue })
                }
            }
            Component {
                id: numeric
                SpinBox {
                    Accessible.name: row.field.title
                    objectName: String(row.field.objectName || row.field.key)
                    from: Number(row.field.minimum)
                    to: row.values ? view.form.maximum(row.field.key) : from
                    stepSize: Math.max(1, Number(row.field.step || 1))
                    value: Number(row.currentValue)
                    editable: true
                    onActiveFocusChanged: if (row.paired && !activeFocus)
                        Qt.callLater(view.form.sortPairedRows)
                    Keys.onReleased: event => {
                        if (row.paired && (event.key === Qt.Key_Return || event.key === Qt.Key_Enter))
                            Qt.callLater(view.form.sortPairedRows)
                    }
                    onValueModified: {
                        view.form.setValue(row.field.key, value)
                        value = Qt.binding(function() { return Number(row.currentValue) })
                    }
                }
            }
            Component {
                id: choice
                ColumnLayout {
                    ButtonGroup { id: choices }
                    Repeater {
                        model: row.field.choices
                        RadioButton {
                            required property var modelData
                            Layout.fillWidth: true
                            text: modelData.title
                            ButtonGroup.group: choices
                            checked: row.currentValue === modelData.value
                            onClicked: if (!view.form.setValue(row.field.key, modelData.value))
                                checked = Qt.binding(function() { return row.currentValue === modelData.value })
                        }
                    }
                }
            }
            Component {
                id: fontField
                Button {
                    id: fontButton
                    objectName: String(row.field.objectName || row.field.key) + "FontButton"
                    readonly property bool familyOnly: row.field.type === "fontFamily"
                    readonly property font currentFont: view.fontCodec
                        ? view.fontCodec.decode(String(row.currentValue || ""), familyOnly)
                        : Qt.font({pointSize: 11})
                    text: currentFont.family + (familyOnly ? "" : " · " + currentFont.pointSize + " pt")
                    font.family: currentFont.family
                    enabled: !!view.fontCodec
                    onClicked: {
                        fontDialog.selectedFont = currentFont
                        fontDialog.open()
                    }
                    FontDialog {
                        id: fontDialog
                        title: row.field.title
                        options: row.field.monospaced ? FontDialog.MonospacedFonts : 0
                        onAccepted: view.form.setValue(row.field.key,
                            view.fontCodec.encode(selectedFont, fontButton.familyOnly))
                    }
                }
            }
            Component {
                id: textField
                RowLayout {
                    TextField {
                        Layout.fillWidth: true
                        objectName: String(row.field.objectName || row.field.key)
                        text: String(row.currentValue || "")
                        onTextEdited: if (!view.form.setValue(row.field.key, text))
                            text = Qt.binding(function() { return String(row.currentValue || "") })
                    }
                    Button {
                        visible: row.field.browse === "file" || row.field.browse === "directory"
                        text: qsTr("Browse…")
                        onClicked: {
                            if (row.field.browse === "directory")
                                folderDialog.open()
                            else
                                fileDialog.open()
                        }
                    }
                    FileDialog {
                        id: fileDialog
                        title: row.field.title
                        onAccepted: view.form.setValue(row.field.key, selectedFile)
                    }
                    FolderDialog {
                        id: folderDialog
                        title: row.field.title
                        onAccepted: view.form.setValue(row.field.key, selectedFolder)
                    }
                }
            }
            Label {
                Layout.fillWidth: true
                visible: text.length > 0
                text: String(row.field.description || "")
                textFormat: Text.PlainText
                wrapMode: Text.WordWrap
                opacity: 0.8
            }
        }
    }
}
