import QtQuick

// The prompter's own keys, the same in both windows. Presenter remotes and
// foot pedals press these too: Page Up and Page Down, arrows, or Space.
Item {
    id: keys

    property bool active: true

    // A voice sets its own speed, and what is left is how far ahead of it to be.
    function pace(by) {
        if (voice.following)
            settings.set("voiceLead", settings.values.voiceLead + by * .25)
        else
            prompter.faster(by * 5)
    }
    function line(by) { settings.set("readingLine", settings.values.readingLine + by) }
    function size(by) { settings.set("textSize", settings.values.textSize + by) }

    Shortcut { sequence: "Space"; enabled: keys.active; autoRepeat: false; onActivated: prompter.toggle() }
    Shortcut { sequence: "Up"; enabled: keys.active; onActivated: prompter.nudge(-1) }
    Shortcut { sequence: "Down"; enabled: keys.active; onActivated: prompter.nudge(1) }
    Shortcut { sequence: "Shift+Up"; enabled: keys.active; onActivated: keys.line(-1) }
    Shortcut { sequence: "Shift+Down"; enabled: keys.active; onActivated: keys.line(1) }
    Shortcut { sequence: "Left"; enabled: keys.active; onActivated: keys.pace(-1) }
    Shortcut { sequence: "Right"; enabled: keys.active; onActivated: keys.pace(1) }
    Shortcut {
        sequence: "PgDown"
        enabled: keys.active
        autoRepeat: false
        onActivated: settings.values.pageKeys === "play" ? prompter.toggle() : prompter.next()
    }
    Shortcut {
        sequence: "PgUp"
        enabled: keys.active
        onActivated: settings.values.pageKeys === "play" ? prompter.nudge(-2) : prompter.previous()
    }
    Shortcut { sequence: "Home"; enabled: keys.active; onActivated: prompter.restart() }
    Shortcut { sequence: "Backspace"; enabled: keys.active; autoRepeat: false; onActivated: prompter.goBack() }
    Shortcut { sequences: ["+", "="]; enabled: keys.active; onActivated: keys.size(1) }
    Shortcut { sequence: "-"; enabled: keys.active; onActivated: keys.size(-1) }
    Shortcut { sequence: "M"; enabled: keys.active; autoRepeat: false; onActivated: settings.toggle("mirrorHorizontal") }
    Shortcut { sequence: "V"; enabled: keys.active; autoRepeat: false; onActivated: settings.toggle("followVoice") }
}
