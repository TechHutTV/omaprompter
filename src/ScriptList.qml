import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// The library, on the left.
Rectangle {
    id: pane

    signal trashWanted(string file, string title)

    color: theme.colors.lighter_background || Qt.alpha(theme.foreground, .04)

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 12
        spacing: 10

        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            ActionButton {
                objectName: "newButton"
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                text: qsTr("New")
                onClicked: library.create()
            }
            ActionButton {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                text: qsTr("Open…")
                onClicked: picker.openScript()
            }
        }

        ListView {
            id: list
            objectName: "scriptList"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: 2
            model: library.scripts
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}

            delegate: Rectangle {
                id: row
                required property var modelData
                readonly property bool current: modelData.file === library.file
                width: ListView.view.width
                height: 36
                radius: Math.min(4, theme.radius)
                color: current ? Qt.alpha(theme.accent, .22) : Qt.alpha(theme.foreground, over.hovered ? .08 : 0)

                HoverHandler { id: over }
                TapHandler { onTapped: library.open(row.modelData.file) }

                Rectangle {
                    visible: row.current
                    anchors.left: parent.left
                    width: 3
                    height: parent.height
                    color: theme.accent
                }
                Label {
                    anchors.left: parent.left
                    anchors.right: remove.visible ? remove.left : parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.leftMargin: 12
                    anchors.rightMargin: 8
                    text: row.modelData.title
                    textFormat: Text.PlainText
                    horizontalAlignment: Text.AlignLeft
                    elide: Text.ElideRight
                }
                AbstractButton {
                    id: remove
                    visible: over.hovered
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    width: 32
                    height: parent.height
                    focusPolicy: Qt.NoFocus
                    Accessible.name: qsTr("Move to the trash")
                    ToolTip.visible: hovered
                    ToolTip.delay: 500
                    ToolTip.text: qsTr("Move to the trash")
                    onClicked: pane.trashWanted(row.modelData.file, row.modelData.title)
                    contentItem: Label {
                        text: "×"
                        font.pixelSize: 18
                        opacity: remove.hovered ? 1 : .6
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                }
            }

            Label {
                anchors.centerIn: parent
                width: parent.width - 24
                visible: list.count === 0
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                color: Qt.alpha(theme.foreground, .6)
                text: qsTr("Your scripts are kept here as you write them")
            }
        }

        ActionButton {
            Layout.fillWidth: true
            text: qsTr("Show the folder")
            onClicked: library.openFolder()
        }
    }
}
