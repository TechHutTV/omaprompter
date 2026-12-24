import QtQuick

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
