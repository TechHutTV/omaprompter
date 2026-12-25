import QtQuick
import Quickshell
import Quickshell.Io
import qs.Commons
import qs.Ui
import "Model.js" as Model

// The script on the bar: whether it plays, the time left, and a microphone while
// the app listens. A click plays and pauses; a right click opens the rest.
BarWidget {
  id: root
  moduleName: "techhuttv.omaprompter"
  implicitWidth: button.implicitWidth
  implicitHeight: button.implicitHeight

  // The app went away without taking its status file with it.
  property bool lost: false
  property var status: lost ? Model.closed : Model.status(statusFile.text)
  property var scripts: []
  property string problem: ""
  property bool popupOpen: false

  function close() { popupOpen = false }

  function send(command) {
    if (control.running) return
    problem = ""
    control.command = ["omaprompter", "--json"].concat(command)
    control.running = true
  }

  function openApp() {
    close()
    Util.execArgv(["uwsm-app", "--", "omaprompter"])
  }

  function openMenu() {
    problem = ""
    popupOpen = true
    if (!list.running) list.running = true
  }

  onStatusChanged: if (!status.running) close()

  Translations { id: strings; directory: Qt.resolvedUrl("i18n") }

  WatchedFile {
    id: statusFile
    path: Quickshell.env("XDG_RUNTIME_DIR") + "/omaprompter.json"
    onTextChanged: {
      root.lost = false
      if (alive.running) alive.restart()
    }
  }

  // While the script plays, the app writes every second.
  Timer {
    id: alive
    interval: 5000
    running: root.status.playing
    onTriggered: root.lost = true
  }

  Process {
    id: control
    stdout: StdioCollector {
      onStreamFinished: {
        const answer = Model.object(text)
        if (!answer || answer.ok === true) return
        if (answer.running === false) {
          root.lost = true
          root.openApp()
        } else {
          root.openMenu()
          root.problem = Model.line(answer.error)
        }
      }
    }
  }

  Process {
    id: list
    command: ["omaprompter", "--json", "list"]
    stdout: StdioCollector { onStreamFinished: root.scripts = Model.scripts(text) }
  }

  BarIconButton {
    id: button
    anchors.fill: parent
    bar: root.bar
    // A bar at the side has room for one mark, and the microphone matters most.
    text: !root.status.running ? "󰯃" : root.vertical && root.status.listening ? "󰍬"
      : root.status.playing ? "󰐊" : "󰏤"
    dimmed: !root.status.running
    labelText: !root.status.running || root.vertical ? ""
      : (root.status.listening ? "󰍬 " : "") + Model.clock(root.status.secondsLeft)
    tooltipText: strings.t(!root.status.running ? "bar.open" : root.status.playing ? "bar.pause" : "bar.play")
    onPressed: function(mouseButton) {
      if (!root.status.running) root.openApp()
      else if (mouseButton !== Qt.RightButton) root.send(["toggle"])
      else if (root.popupOpen) root.close()
      else root.openMenu()
    }
  }

  PopupCard {
    id: popup
    anchorItem: root
    bar: root.bar
    owner: root
    open: root.popupOpen
    contentWidth: popup.fittedContentWidth(Style.space(280))
    contentHeight: popup.fittedContentHeight(menu.implicitHeight)

    Menu {
      id: menu
      width: parent.width
      status: root.status
      scripts: root.scripts
      problem: root.problem
      strings: strings
      onSend: function(command) { root.send(command) }
      onOpenApp: root.openApp()
    }
  }
}
