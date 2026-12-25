import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// Everything about how the prompter looks and moves.
ColumnLayout {
    id: panel

    spacing: 14

    function number(value, digits) {
        translator.language // Digits follow the language.
        return Number(value).toLocaleString(Qt.locale(), "f", digits || 0)
    }

    component Heading: Label {
        Layout.fillWidth: true
        Layout.topMargin: 6
        horizontalAlignment: Text.AlignLeft
        font.bold: true
        color: theme.accent
    }

    Heading { text: qsTr("Monitor"); Layout.topMargin: 0 }
    ChoiceBox {
        objectName: "monitorBox"
        Layout.fillWidth: true
        model: screens.list
        currentIndex: screens.index
        displayText: currentIndex >= 0 ? panel.monitor(screens.list[currentIndex]) : qsTr("No monitor")
        onActivated: index => screens.choose(index)
        delegate: ItemDelegate {
            required property var modelData
            width: ListView.view.width
            enabled: modelData.connected
            text: panel.monitor(modelData)
        }
        Accessible.name: qsTr("Monitor")
    }
    function monitor(entry) {
        if (!entry)
            return ""
        // Some monitors have no name but their port's.
        return entry.label === entry.name ? qsTr("%1 (%2 × %3)").arg(entry.name).arg(entry.width).arg(entry.height)
             : qsTr("%1 (%2, %3 × %4)").arg(entry.label).arg(entry.name).arg(entry.width).arg(entry.height)
    }
    Label {
        objectName: "waiting"
        Layout.fillWidth: true
        visible: !screens.connected
        wrapMode: Text.Wrap
        color: theme.colors.red
        text: qsTr("%1 isn't connected. The script appears there as soon as it is.").arg(screens.label)
    }
    SettingSwitch { label: qsTr("Mirror left to right"); key: "mirrorHorizontal" }
    SettingSwitch { label: qsTr("Mirror top to bottom"); key: "mirrorVertical" }

    Heading { text: qsTr("On the prompter") }
    SettingSlider {
        label: qsTr("Reading line height")
        key: "readingLine"
        from: 5; to: 95
        shown: panel.number(settings.values.readingLine) + "%"
    }
    Label {
        Layout.fillWidth: true
        Layout.topMargin: -8
        wrapMode: Text.Wrap
        color: Qt.alpha(theme.foreground, .65)
        text: qsTr("The words you say pass here, so put it level with the camera's lens. You can also drag it in the preview.")
    }
    SettingSwitch { label: qsTr("Show the reading line"); key: "showReadingLine" }
    SettingSwitch { label: qsTr("Progress and time left"); key: "showProgress" }

    Heading { text: qsTr("Scrolling") }
    SettingSwitch { label: qsTr("Follow my voice"); key: "followVoice" }
    Label {
        objectName: "voiceHint"
        Layout.fillWidth: true
        Layout.topMargin: -8
        visible: settings.values.followVoice
        wrapMode: Text.Wrap
        color: Qt.alpha(theme.foreground, .65)
        text: voice.microphone !== "" ? qsTr("Listening to %1").arg(voice.microphone)
            : voiceModel.ready ? qsTr("The text moves as you read aloud, in English. The microphone is on while the script plays, and what you say stays on this computer.")
            : qsTr("This needs a speech model, which comes from huggingface.co. Until it is here, the script scrolls at the set speed.")
    }
    ChoiceBox {
        objectName: "voiceModelBox"
        Layout.fillWidth: true
        visible: settings.values.followVoice
        enabled: !voiceModel.downloading
        model: voiceModel.list
        currentIndex: voiceModel.index
        displayText: panel.speechModel(voiceModel.list[currentIndex])
        onActivated: index => settings.set("voiceModel", voiceModel.list[index].id)
        delegate: ItemDelegate {
            required property var modelData
            width: ListView.view.width
            text: panel.speechModel(modelData)
        }
        Accessible.name: qsTr("Speech model")
    }
    function speechModel(entry) {
        if (!entry)
            return ""
        return entry.recommended ? qsTr("%1 (recommended)").arg(entry.name) : entry.name
    }
    Label {
        Layout.fillWidth: true
        Layout.topMargin: -8
        visible: settings.values.followVoice
        wrapMode: Text.Wrap
        color: Qt.alpha(theme.foreground, .65)
        text: (settings.values.voiceModel === "nemotron" ? qsTr("Hears words more accurately, but needs a fast computer.")
                                                         : qsTr("Quick, and light enough for any computer."))
              + " " + qsTr("It runs on the processor, so the graphics card doesn't matter.")
    }
    RowLayout {
        Layout.fillWidth: true
        visible: settings.values.followVoice && !voiceModel.ready
        spacing: 12
        ProgressBar {
            Layout.fillWidth: true
            visible: voiceModel.downloading
            value: voiceModel.progress
            Accessible.name: qsTr("Download")
        }
        ActionButton {
            objectName: "voiceButton"
            Layout.fillWidth: !voiceModel.downloading
            text: voiceModel.downloading ? qsTr("Cancel") : qsTr("Download %1, %2 MB").arg(voiceModel.name).arg(panel.number(voiceModel.megabytes))
            onClicked: voiceModel.downloading ? voiceModel.cancel() : voiceModel.download()
        }
    }
    SettingSlider {
        visible: settings.values.followVoice
        label: qsTr("Text ahead of your voice")
        key: "voiceLead"
        from: -1; to: 2; step: .25
        shown: qsTr("%1 lines").arg(panel.number(settings.values.voiceLead, 2))
    }
    SettingSlider {
        label: qsTr("Speed")
        key: "speed"
        from: 40; to: 400; step: 5
        enabled: !voice.following
        shown: enabled ? qsTr("%Ln words a minute", "", settings.values.speed) : qsTr("Set by your voice")
    }
    SettingSlider {
        label: qsTr("Countdown")
        key: "countdown"
        from: 0; to: 15
        shown: settings.values.countdown > 0 ? qsTr("%Ln seconds", "", settings.values.countdown) : qsTr("Off")
    }
    Label { text: qsTr("Page Up and Page Down, for remotes and pedals"); Layout.fillWidth: true; wrapMode: Text.Wrap }
    ChoiceBox {
        Layout.fillWidth: true
        Layout.topMargin: -6
        readonly property var keys: ["sections", "play"]
        model: [qsTr("Jump between sections"), qsTr("Play or pause, and step back")]
        currentIndex: keys.indexOf(settings.values.pageKeys)
        onActivated: index => settings.set("pageKeys", keys[index])
        Accessible.name: qsTr("Page Up and Page Down, for remotes and pedals")
    }

    Heading { text: qsTr("Text") }
    SettingSlider {
        label: qsTr("Size")
        key: "textSize"
        from: 4; to: 30
        shown: panel.number(settings.values.textSize)
    }
    SettingSlider {
        label: qsTr("Line spacing")
        key: "lineSpacing"
        from: .9; to: 2.5; step: .05
        shown: panel.number(settings.values.lineSpacing, 2)
    }
    SettingSlider {
        label: qsTr("Margins")
        key: "margin"
        from: 0; to: 35
        shown: panel.number(settings.values.margin) + "%"
    }
    RowLayout {
        Layout.fillWidth: true
        spacing: 8
        ChoiceBox {
            objectName: "fontBox"
            Layout.fillWidth: true
            Layout.preferredWidth: 3
            model: [qsTr("Default font")].concat(Qt.fontFamilies())
            currentIndex: settings.values.font === "" ? 0 : model.indexOf(settings.values.font, 1)
            displayText: currentIndex > 0 ? currentText : settings.values.font || qsTr("Default font")
            onActivated: index => settings.set("font", index === 0 ? "" : model[index])
            popup.height: 320
            Accessible.name: qsTr("Font")
        }
        ChoiceBox {
            Layout.fillWidth: true
            Layout.preferredWidth: 2
            readonly property var keys: ["left", "center"]
            model: [qsTr("Left"), qsTr("Centered")]
            currentIndex: keys.indexOf(settings.values.align)
            onActivated: index => settings.set("align", keys[index])
            Accessible.name: qsTr("Alignment")
        }
    }
    SettingColor { label: qsTr("Words"); key: "textColor"; swatches: ["#ffffff", "#ffe066", "#9be88f", "#8fd3ff"] }
    SettingColor { label: qsTr("Cues and sections"); key: "cueColor"; swatches: ["#ffd60a", "#ff9f43", "#ff7eb6", "#5ad1e6"] }
    SettingColor { label: qsTr("Background"); key: "backgroundColor"; swatches: ["#000000", "#10151f", "#2b2b2b", "#ffffff"] }

    ActionButton {
        Layout.fillWidth: true
        Layout.topMargin: 6
        text: qsTr("Back to the standard look")
        onClicked: settings.reset()
    }
}
