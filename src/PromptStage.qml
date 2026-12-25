import QtQuick
import Teleprompter

// What the prompter shows, in the prompter's own size. The preview scales it
// down; the prompter's window fills the monitor with it.
Rectangle {
    id: stage

    // The preview stays readable for whoever is at the desk.
    property bool mirrored: false
    readonly property var look: settings.values
    readonly property real unit: Math.min(width, height) / 100

    width: prompter.stage.width
    height: prompter.stage.height
    color: look.backgroundColor

    // The script decides its own direction, not the desktop's language.
    LayoutMirroring.enabled: false
    LayoutMirroring.childrenInherit: true

    transform: Scale {
        origin.x: stage.width / 2
        origin.y: stage.height / 2
        xScale: stage.mirrored && stage.look.mirrorHorizontal ? -1 : 1
        yScale: stage.mirrored && stage.look.mirrorVertical ? -1 : 1
    }

    // The reading line: a faint band behind the words, with a mark at each edge.
    Item {
        visible: stage.look.showReadingLine
        width: parent.width
        height: prompter.lineHeight
        y: parent.height * stage.look.readingLine / 100 - height / 2

        Rectangle {
            anchors.fill: parent
            color: stage.look.cueColor
            opacity: .1
        }
        Rectangle {
            width: stage.unit
            height: parent.height
            color: stage.look.cueColor
        }
        Rectangle {
            anchors.right: parent.right
            width: stage.unit
            height: parent.height
            color: stage.look.cueColor
        }
    }

    PromptText {
        objectName: "promptText"
        anchors.fill: parent
        prompter: prompterObject
        color: stage.look.textColor
    }
    readonly property var prompterObject: prompter

    Item {
        id: progress
        objectName: "progress"
        // Out of the way of the words being read, when those are at the bottom.
        readonly property bool above:
            stage.height * stage.look.readingLine / 100 + prompter.lineHeight / 2 > stage.height - height
        visible: stage.look.showProgress && prompter.words > 0
        y: above ? 0 : parent.height - height
        width: parent.width
        height: stage.unit * 16

        // The last line fades out under the time rather than being cut off.
        Rectangle {
            anchors.fill: parent
            rotation: progress.above ? 180 : 0
            gradient: Gradient {
                GradientStop { position: 0; color: Qt.alpha(stage.look.backgroundColor, 0) }
                GradientStop { position: .7; color: Qt.alpha(stage.look.backgroundColor, .92) }
                GradientStop { position: 1; color: stage.look.backgroundColor }
            }
        }

        Text {
            anchors.right: parent.right
            anchors.rightMargin: stage.unit * 2
            y: progress.above ? stage.unit * 1.8 : parent.height - height - stage.unit * 1.8
            text: {
                const seconds = Math.round(prompter.secondsLeft)
                return Math.floor(seconds / 60) + ":" + String(seconds % 60).padStart(2, "0")
            }
            color: stage.look.textColor
            opacity: .7
            font.pixelSize: Math.max(1, stage.unit * 4)
        }
        Rectangle {
            y: progress.above ? 0 : parent.height - height
            width: parent.width * prompter.progress
            height: stage.unit
            color: stage.look.cueColor
        }
    }

    Rectangle {
        visible: prompter.countdown > 0
        anchors.centerIn: parent
        width: stage.unit * 46
        height: width
        radius: width / 2
        color: Qt.alpha(stage.look.backgroundColor, .88)
        border.width: stage.unit
        border.color: stage.look.cueColor

        Text {
            objectName: "countdown"
            anchors.centerIn: parent
            text: prompter.countdown
            color: stage.look.textColor
            font.pixelSize: Math.max(1, stage.unit * 28)
            font.bold: true
        }
    }
}
