import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

// A compact button in the theme's colors, filled with the accent when it is
// the main thing to do.
Button {
    id: button

    property bool primary: false

    implicitHeight: 34
    topInset: 0
    bottomInset: 0
    topPadding: 0
    bottomPadding: 0
    leftPadding: 12
    rightPadding: 12
    // A click leaves the keyboard where it was; Tab still gets here.
    focusPolicy: Qt.TabFocus
    font.capitalization: Font.MixedCase
    Accessible.name: text

    contentItem: Label {
        text: button.text
        font: button.font
        color: button.primary ? theme.accentForeground : theme.foreground
        opacity: button.enabled ? 1 : .4
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
    background: Rectangle {
        radius: theme.radius
        color: button.primary ? theme.accent : Qt.alpha(theme.foreground, button.down ? .2 : button.hovered ? .12 : .05)
        opacity: button.enabled ? (button.primary && button.down ? .8 : 1) : .5
        border.width: button.visualFocus ? 2 : 1
        border.color: button.visualFocus ? (button.primary ? theme.foreground : theme.accent)
                                         : Qt.alpha(theme.foreground, button.primary ? 0 : .22)
    }
}
