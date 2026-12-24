import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

// A drop-down as tall as the buttons next to it.
ComboBox {
    id: box

    implicitHeight: 34
    topInset: 0
    bottomInset: 0
    topPadding: 0
    bottomPadding: 0
    focusPolicy: Qt.TabFocus

    contentItem: Label {
        leftPadding: 12
        rightPadding: 4
        text: box.displayText
        textFormat: Text.PlainText
        font: box.font
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
    background: Rectangle {
        radius: theme.radius
        color: Qt.alpha(theme.foreground, box.hovered ? .12 : .05)
        border.width: box.visualFocus ? 2 : 1
        border.color: box.visualFocus ? theme.accent : Qt.alpha(theme.foreground, .22)
    }
}
