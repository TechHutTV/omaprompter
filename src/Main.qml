import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 1240
    height: 820
    minimumWidth: 960
    minimumHeight: 600
    visible: true
    title: library.title ? library.title + " – Teleprompter" : "Teleprompter"
    color: theme.background
    font.family: "monospace"
    font.pixelSize: 13

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground

    readonly property bool rightToLeft: Qt.application.layoutDirection === Qt.RightToLeft
    // The prompter's single keys work when nothing else has the keyboard, so
    // a space typed into the script never starts it.
    readonly property bool commanding: !activeFocusItem || activeFocusItem === contentItem || preview.activeFocus
    property string notice: ""

    function clock(seconds) {
        const whole = Math.round(seconds)
        return Math.floor(whole / 60) + ":" + String(whole % 60).padStart(2, "0")
    }

    Component.onCompleted: {
        screens.setEditor(win)
        library.attach(editor.textDocument)
    }

    // Closing the editor while the script is up leaves it up; the editor is
    // back once it comes down.
    onClosing: close => {
        close.accepted = false
        if (prompter.shown && screens.connected)
            win.hide()
        else
            app.quit()
    }

    Connections {
        target: prompter
        function onShownChanged() {
            if (!prompter.shown)
                win.show()
            // The keys that a window on the prompter would have had.
            else if (screens.direct)
                preview.forceActiveFocus()
        }
    }
    Connections {
        target: library
        function onLeaving() { titleField.commit() }
        function onFileChanged() { if (!titleField.typing) titleField.follow() }
        function onOpened() {
            editor.text = library.text
            if (library.text === "")
                editor.forceActiveFocus()
            else if (!editor.activeFocus)
                preview.forceActiveFocus()
        }
        function onChangedOnDisk() {
            const cursor = editor.cursorPosition
            editor.text = library.text
            editor.cursorPosition = Math.min(cursor, editor.length)
        }
    }
    Connections {
        target: app
        function onNotice(message) { win.notice = message }
    }
    Connections {
        target: control
        function onOpenRequested() {
            win.show()
            win.raise()
            win.requestActivate()
        }
    }

    PromptKeys { active: win.commanding && !help.visible && !trashDialog.visible }
    Shortcut { sequence: "?"; enabled: win.commanding; onActivated: help.toggle() }
    // Without a window on the prompter, taking it off is up to this one.
    Shortcut {
        sequence: "Escape"
        enabled: win.commanding && prompter.shown && screens.direct !== "" && !help.visible && !trashDialog.visible
        autoRepeat: false
        onActivated: prompter.shown = false
    }
    Shortcut { sequence: "F1"; onActivated: help.toggle() }
    Shortcut { sequence: "Ctrl+?"; onActivated: help.toggle() }
    Shortcut { sequence: "F5"; autoRepeat: false; onActivated: prompter.shown = !prompter.shown }
    Shortcut { sequence: "Ctrl+P"; autoRepeat: false; onActivated: prompter.toggle() }
    Shortcut { sequence: "Ctrl+G"; onActivated: prompter.goToSource(editor.cursorPosition) }
    Shortcut { sequence: "Ctrl+N"; onActivated: library.create() }
    Shortcut { sequence: "Ctrl+O"; onActivated: picker.openScript() }
    Shortcut { sequence: "F2"; onActivated: { titleField.forceActiveFocus(); titleField.selectAll() } }
    Shortcut { sequence: "Ctrl+E"; onActivated: editor.forceActiveFocus() }
    // Held down, these would answer their own question about unsaved text.
    Shortcut { sequence: "Ctrl+W"; autoRepeat: false; onActivated: win.close() }
    Shortcut { sequence: "Ctrl+Q"; autoRepeat: false; onActivated: app.quit() }

    // Right-to-left languages mirror the window; the Translator sets the
    // application's layout direction.
    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true

        RowLayout {
            anchors.fill: parent
            spacing: 0

            ScriptList {
                Layout.preferredWidth: 220
                Layout.fillHeight: true
                onTrashWanted: (file, title) => trashDialog.ask(file, title)
            }

            // The script itself.
            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.margins: 16
                spacing: 10

                TextField {
                    id: titleField
                    objectName: "titleField"
                    Layout.fillWidth: true
                    implicitHeight: 40
                    topPadding: 0
                    bottomPadding: 0
                    leftPadding: 10
                    font.pixelSize: 20
                    font.bold: true
                    // A title being typed stays when the script is saved under
                    // a name of its own meanwhile, and names the script it was
                    // typed for even when another one is opened.
                    property bool typing: false
                    function follow() {
                        typing = false
                        text = library.title
                    }
                    function commit() {
                        if (typing)
                            library.rename(text)
                        follow()
                    }
                    Component.onCompleted: follow()
                    onTextEdited: typing = true
                    // Material floats a placeholder above the text as a label,
                    // so it is only there when there is no text.
                    placeholderText: text === "" && !activeFocus ? qsTr("Untitled") : ""
                    Accessible.name: qsTr("Title")
                    background: Rectangle {
                        radius: theme.radius
                        color: Qt.alpha(theme.foreground, titleField.activeFocus || titleField.hovered ? .06 : 0)
                    }
                    onAccepted: editor.forceActiveFocus()
                    onEditingFinished: commit()
                    Keys.onEscapePressed: {
                        follow()
                        preview.forceActiveFocus()
                    }
                }

                ScrollView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    contentWidth: availableWidth

                    TextArea {
                        id: editor
                        objectName: "editor"
                        wrapMode: TextArea.Wrap
                        textFormat: TextEdit.PlainText
                        font.pixelSize: 16
                        topInset: 0
                        bottomInset: 0
                        topPadding: 14
                        bottomPadding: 14
                        leftPadding: 14
                        rightPadding: 14
                        selectByMouse: true
                        placeholderText: ""
                        Accessible.name: qsTr("Script")
                        Keys.onEscapePressed: preview.forceActiveFocus()
                        background: Rectangle {
                            radius: theme.radius
                            color: Qt.alpha(theme.foreground, .035)
                            border.color: editor.activeFocus ? Qt.alpha(theme.accent, .7) : Qt.alpha(theme.foreground, .12)
                        }

                        Label {
                            objectName: "hint"
                            visible: editor.length === 0
                            x: editor.leftPadding
                            y: editor.topPadding
                            width: editor.width - 2 * x
                            wrapMode: Text.Wrap
                            lineHeight: 1.4
                            font: editor.font
                            color: Qt.alpha(theme.foreground, .5)
                            text: qsTr("Write or paste your script here.") + "\n\n"
                                  + qsTr("# starts a section to jump to") + "\n"
                                  + qsTr("[square brackets] are cues for you, not words to say")
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 16
                    Label {
                        objectName: "counts"
                        text: qsTr("%Ln words", "", prompter.words)
                    }
                    Label {
                        text: qsTr("%1 to read").arg(win.clock(prompter.seconds))
                        visible: prompter.words > 0
                    }
                    Item { Layout.fillWidth: true }
                    Label {
                        text: library.saved ? (library.file ? qsTr("Saved") : "") : qsTr("Saving…")
                        color: Qt.alpha(theme.foreground, .6)
                    }
                }
            }

            Rectangle {
                Layout.fillHeight: true
                Layout.preferredWidth: 1
                color: Qt.alpha(theme.foreground, .12)
            }

            // The prompter: what it shows, its controls, and its look.
            ColumnLayout {
                Layout.preferredWidth: 384
                Layout.maximumWidth: 384
                Layout.fillHeight: true
                Layout.topMargin: 16
                Layout.bottomMargin: 16
                spacing: 10

                Item {
                    Layout.fillWidth: true
                    Layout.leftMargin: 16
                    Layout.rightMargin: 16
                    Layout.preferredHeight: 214

                    FocusScope {
                        id: preview
                        objectName: "preview"
                        readonly property real aspect: prompter.stage.width / prompter.stage.height
                        anchors.centerIn: parent
                        width: Math.min(parent.width, parent.height * aspect)
                        height: width / aspect
                        activeFocusOnTab: true
                        Accessible.role: Accessible.Pane
                        Accessible.name: qsTr("Preview")

                        Item {
                            anchors.fill: parent
                            clip: true
                            PromptStage {
                                transformOrigin: Item.TopLeft
                                scale: preview.width / width
                            }
                        }
                        Rectangle {
                            anchors.fill: parent
                            anchors.margins: -2
                            color: "transparent"
                            border.width: win.commanding ? 2 : 1
                            border.color: win.commanding ? theme.accent : Qt.alpha(theme.foreground, .25)
                        }
                        TapHandler { onTapped: preview.forceActiveFocus() }
                        WheelHandler {
                            acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                            onWheel: event => prompter.nudge(-event.angleDelta.y / 120)
                        }
                        // The reading line can be taken to where the lens is.
                        Item {
                            objectName: "readingLineHandle"
                            visible: settings.values.showReadingLine
                            width: parent.width
                            height: Math.max(14, prompter.lineHeight * preview.width / prompter.stage.width)
                            y: parent.height * settings.values.readingLine / 100 - height / 2
                            HoverHandler { cursorShape: Qt.SizeVerCursor }
                            DragHandler {
                                property real from: 0
                                target: null
                                xAxis.enabled: false
                                cursorShape: Qt.SizeVerCursor
                                onActiveChanged: {
                                    from = settings.values.readingLine
                                    preview.forceActiveFocus()
                                }
                                onActiveTranslationChanged: if (active)
                                    settings.set("readingLine", Math.round(from + 100 * activeTranslation.y / preview.height))
                            }
                        }
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 16
                    Layout.rightMargin: 16
                    spacing: 8

                    Slider {
                        id: place
                        objectName: "place"
                        Layout.fillWidth: true
                        implicitHeight: 24
                        focusPolicy: Qt.TabFocus
                        enabled: prompter.words > 0
                        value: prompter.progress
                        onMoved: prompter.seek(value)
                        Accessible.name: qsTr("Place in the script")
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        Label {
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignLeft
                            elide: Text.ElideRight
                            color: Qt.alpha(theme.foreground, .65)
                            text: win.commanding ? qsTr("Space plays, ? shows all keys")
                                                 : qsTr("Esc hands the keys to the prompter")
                        }
                        Label {
                            objectName: "timeLeft"
                            text: qsTr("%1 left").arg(win.clock(prompter.secondsLeft))
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        ActionButton {
                            objectName: "playButton"
                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            enabled: prompter.words > 0
                            text: prompter.countdown > 0 ? qsTr("Cancel") : prompter.playing ? qsTr("Pause") : qsTr("Play")
                            onClicked: prompter.toggle()
                        }
                        ActionButton {
                            objectName: "showButton"
                            Layout.fillWidth: true
                            Layout.preferredWidth: 2
                            primary: true
                            text: prompter.shown ? qsTr("Take off the prompter") : qsTr("Show on the prompter")
                            onClicked: prompter.shown = !prompter.shown
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        ActionButton {
                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            text: qsTr("Restart")
                            onClicked: prompter.restart()
                        }
                        ActionButton {
                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            text: qsTr("Previous")
                            onClicked: prompter.previous()
                        }
                        ActionButton {
                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            text: qsTr("Next")
                            onClicked: prompter.next()
                        }
                    }
                    ChoiceBox {
                        objectName: "sectionBox"
                        Layout.fillWidth: true
                        visible: prompter.sections.length > 0
                        model: prompter.sections
                        currentIndex: prompter.section
                        displayText: currentIndex >= 0 ? currentText : qsTr("Before the first section")
                        onActivated: index => prompter.goToSection(index)
                        Accessible.name: qsTr("Section")
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    color: Qt.alpha(theme.foreground, .12)
                }

                ScrollView {
                    id: lookScroll
                    objectName: "lookScroll"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    contentWidth: availableWidth
                    clip: true

                    LookPanel {
                        x: 16
                        width: lookScroll.availableWidth - 32
                    }
                }
            }
        }

        // What went wrong, until it is read.
        Rectangle {
            objectName: "notice"
            visible: win.notice !== ""
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 20
            width: Math.min(parent.width - 80, noticeRow.implicitWidth + 24)
            height: noticeRow.implicitHeight + 16
            radius: theme.radius
            color: theme.background
            border.color: theme.colors.red

            RowLayout {
                id: noticeRow
                anchors.fill: parent
                anchors.margins: 8
                anchors.leftMargin: 16
                spacing: 12
                Label {
                    objectName: "noticeText"
                    Layout.fillWidth: true
                    text: win.notice
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                }
                ActionButton {
                    text: qsTr("OK")
                    onClicked: win.notice = ""
                }
            }
        }
    }

    PrompterWindow {
        id: prompterWindow
        // Its own window rather than one that belongs to the editor, which
        // would hide with it.
        transientParent: null
    }

    Dialog {
        id: trashDialog
        objectName: "trashDialog"
        property string file: ""
        property string scriptTitle: ""
        function ask(name, title) { file = name; scriptTitle = title; open() }

        anchors.centerIn: Overlay.overlay
        modal: true
        focus: true
        padding: 24
        // Material's own dims a dark window with a pale gray.
        Overlay.modal: Rectangle { color: Qt.alpha("black", .55) }
        background: Rectangle {
            color: theme.background
            border.color: theme.colors.selection
            radius: theme.radius
        }
        onAccepted: library.trash(file)

        ColumnLayout {
            spacing: 20
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true
            Label {
                Layout.preferredWidth: 340
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                text: qsTr("Move %1 to the trash?").arg(trashDialog.scriptTitle)
            }
            RowLayout {
                Layout.alignment: Qt.AlignRight
                spacing: 8
                ActionButton { text: qsTr("Cancel"); focus: true; onClicked: trashDialog.reject() }
                ActionButton { primary: true; text: qsTr("Move to the trash"); onClicked: trashDialog.accept() }
            }
        }
    }

    Popup {
        id: help
        objectName: "help"
        function toggle() { opened ? close() : open() }
        anchors.centerIn: Overlay.overlay
        modal: true
        focus: true
        padding: 24
        // Material's own dims a dark window with a pale gray.
        Overlay.modal: Rectangle { color: Qt.alpha("black", .55) }
        background: Rectangle {
            color: theme.background
            border.color: theme.colors.selection
            radius: theme.radius
        }

        component KeyGroup: ColumnLayout {
            id: group
            property string title
            property var rows: []
            spacing: 7
            Layout.alignment: Qt.AlignTop
            Label { text: group.title; font.bold: true; Layout.bottomMargin: 4 }
            Repeater {
                model: group.rows
                delegate: RowLayout {
                    id: line
                    required property var modelData
                    spacing: 16
                    Label {
                        Layout.preferredWidth: 118
                        text: line.modelData[0]
                        color: theme.accent
                        font.bold: true
                    }
                    Label { text: line.modelData[1] }
                }
            }
        }

        RowLayout {
            spacing: 40
            // A popup is not an Item and doesn't inherit the window's
            // mirroring, so its content opts in.
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            KeyGroup {
                title: qsTr("On the prompter, or after Esc here")
                rows: [
                    ["Space", qsTr("Play or pause")],
                    ["Up  Down", qsTr("Back or forward a line")],
                    ["Left  Right", voice.following ? qsTr("Text less or more ahead of your voice")
                                                    : qsTr("Slower or faster")],
                    ["PgUp  PgDn", settings.values.pageKeys === "play" ? qsTr("Step back, or play and pause")
                                                                       : qsTr("Previous or next section")],
                    ["Home", qsTr("Back to the top")],
                    ["Backspace", qsTr("Back to before the last jump")],
                    ["+  -", qsTr("Larger or smaller text")],
                    ["Shift+Up  Down", qsTr("Reading line up or down")],
                    ["M", qsTr("Mirror left to right")],
                    ["V", qsTr("Follow my voice")],
                    ["Esc", qsTr("Take off the prompter")]
                ]
            }
            KeyGroup {
                title: qsTr("Anywhere in this window")
                rows: [
                    ["F5", qsTr("Show on the prompter")],
                    ["Ctrl+P", qsTr("Play or pause")],
                    ["Ctrl+G", qsTr("Prompter to the cursor")],
                    ["Ctrl+E", qsTr("Edit the script")],
                    ["Ctrl+N", qsTr("New script")],
                    ["Ctrl+O", qsTr("Open a file")],
                    ["F2", qsTr("Rename")],
                    ["F1", qsTr("Show or hide the shortcuts")],
                    ["Ctrl+Q", qsTr("Quit")]
                ]
            }
        }
    }
}
