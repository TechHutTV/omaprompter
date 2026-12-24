import QtQuick
import Teleprompter

// The script on the prompter's monitor, filling it. It is up while the script
// should be shown and the monitor is there, and comes back by itself when a
// monitor that was unplugged returns.
Window {
    id: view

    readonly property bool wanted: prompter.shown && screens.connected

    objectName: "prompterWindow"
    visible: false
    title: qsTr("Prompter")
    color: settings.values.backgroundColor

    function sync() {
        if (wanted)
            screens.present(view)
        else
            view.hide()
    }
    onWantedChanged: sync()
    Connections {
        target: screens
        function onChanged() { if (view.wanted) view.sync() }
    }
    // Closed by the desktop, such as with Super+W, is taken off the prompter.
    onClosing: prompter.shown = false

    // The same on a display the desktop doesn't use, which has no windows.
    DirectView {
        objectName: "directView"
        output: outputObject
        display: view.wanted ? screens.direct : ""
        stage: PromptStage { mirrored: true }
        onFailed: why => {
            prompter.shown = false
            app.notice(qsTr("Couldn't show the script on %1: %2").arg(screens.label).arg(why))
        }
    }
    readonly property var outputObject: output

    PromptKeys {}
    Shortcut { sequences: ["Escape", "F5"]; autoRepeat: false; onActivated: prompter.shown = false }

    PromptStage {
        // The monitor's own size, unless the desktop gives the window another.
        anchors.centerIn: parent
        scale: Math.min(view.width / width, view.height / height)
        mirrored: true
    }

    WheelHandler {
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        onWheel: event => prompter.nudge(-event.angleDelta.y / 120)
    }
    // No pointer over the words.
    HoverHandler { cursorShape: Qt.BlankCursor }
}
