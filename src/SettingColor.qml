import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// A color: the usual ones to click, and any other by its hex code.
ColumnLayout {
    id: setting

    property string label
    property string key
    property var swatches: []

    spacing: 6
    Layout.fillWidth: true

    Label { text: setting.label }
    RowLayout {
        Layout.fillWidth: true
        spacing: 6

        Repeater {
            model: setting.swatches
            delegate: AbstractButton {
                id: swatch
                required property string modelData
                readonly property bool chosen: Qt.colorEqual(settings.values[setting.key], modelData)
                implicitWidth: 28
                implicitHeight: 28
                focusPolicy: Qt.TabFocus
                Accessible.name: modelData
                onClicked: settings.set(setting.key, modelData)
                background: Rectangle {
                    radius: Math.min(4, theme.radius)
                    color: swatch.modelData
                    border.width: swatch.chosen || swatch.visualFocus ? 3 : 1
                    border.color: swatch.chosen || swatch.visualFocus ? theme.accent : Qt.alpha(theme.foreground, .35)
                }
            }
        }
        Item { Layout.fillWidth: true }
        TextField {
            id: code
            objectName: setting.key + "Field"
            implicitWidth: 92
            implicitHeight: 28
            topPadding: 0
            bottomPadding: 0
            leftPadding: 8
            rightPadding: 8
            horizontalAlignment: Text.AlignHCenter
            text: settings.values[setting.key]
            maximumLength: 20
            Accessible.name: setting.label
            background: Rectangle {
                radius: Math.min(4, theme.radius)
                color: Qt.alpha(theme.foreground, .05)
                border.color: code.activeFocus ? theme.accent : Qt.alpha(theme.foreground, .22)
            }
            // What isn't a color puts back the one there was.
            onEditingFinished: {
                settings.set(setting.key, text)
                text = Qt.binding(() => settings.values[setting.key])
            }
        }
    }
}
