import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// A number from the settings, with its name and value above the slider.
ColumnLayout {
    id: setting

    property string label
    property string key
    property real from
    property real to
    property real step: 1
    property string shown: ""

    spacing: 0
    Layout.fillWidth: true

    RowLayout {
        Layout.fillWidth: true
        Label {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignLeft
            text: setting.label
            opacity: setting.enabled ? 1 : .5
            elide: Text.ElideRight
        }
        Label {
            text: setting.shown
            color: Qt.alpha(theme.foreground, .65)
        }
    }
    Slider {
        objectName: setting.key + "Slider"
        Layout.fillWidth: true
        implicitHeight: 30
        focusPolicy: Qt.TabFocus
        from: setting.from
        to: setting.to
        stepSize: setting.step
        value: settings.values[setting.key]
        onMoved: settings.set(setting.key, value)
        Accessible.name: setting.label
    }
}
