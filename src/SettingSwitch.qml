import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

RowLayout {
    id: setting

    property string label
    property string key

    Layout.fillWidth: true

    Label {
        Layout.fillWidth: true
        horizontalAlignment: Text.AlignLeft
        text: setting.label
        wrapMode: Text.Wrap
        TapHandler { onTapped: settings.toggle(setting.key) }
    }
    Switch {
        objectName: setting.key + "Switch"
        implicitHeight: 32
        focusPolicy: Qt.TabFocus
        checked: settings.values[setting.key]
        onToggled: settings.set(setting.key, checked)
        Accessible.name: setting.label
    }
}
