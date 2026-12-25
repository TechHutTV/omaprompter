import QtQuick
import qs.Commons
import qs.Commons as Commons
import qs.Ui
import "Model.js" as Model

// What the popup shows.
Column {
  id: menu

  property var status: Model.closed
  property var scripts: []
  property string problem: ""
  property var strings

  signal send(var command)
  signal openApp()

  spacing: Style.space(8)

  component Words: Text {
    width: parent.width
    textFormat: Text.PlainText
    elide: Text.ElideRight
    color: Commons.Color.popups.text
    font.family: Style.font.family
    font.pixelSize: Style.font.body
  }

  component Act: PanelActionButton {
    foreground: Commons.Color.popups.text
    size: Style.space(32)
  }

  Words {
    text: menu.status.script || menu.strings.t("menu.newScript")
    font.pixelSize: Style.font.subtitle
    font.bold: true
  }

  Words { text: menu.strings.t("menu.left").arg(Model.clock(menu.status.secondsLeft)) }

  Words {
    visible: menu.status.listening
    text: "󰍬 " + menu.strings.t("menu.microphone")
  }

  Words {
    visible: text !== ""
    text: menu.problem
    wrapMode: Text.Wrap
    maximumLineCount: 4
    color: Commons.Color.urgent
  }

  Row {
    anchors.horizontalCenter: parent.horizontalCenter
    spacing: Style.space(8)

    Act {
      iconText: "󰑙"
      tooltipText: menu.strings.t("menu.restart")
      onClicked: menu.send(["restart"])
    }
    Act {
      iconText: Commons.I18n.rightToLeft ? "󰒭" : "󰒮"
      tooltipText: menu.strings.t("menu.previous")
      onClicked: menu.send(["previous"])
    }
    Act {
      iconText: menu.status.playing ? "󰏤" : "󰐊"
      tooltipText: menu.strings.t(menu.status.playing ? "menu.pause" : "menu.play")
      onClicked: menu.send(["toggle"])
    }
    Act {
      iconText: Commons.I18n.rightToLeft ? "󰒮" : "󰒭"
      tooltipText: menu.strings.t("menu.next")
      onClicked: menu.send(["next"])
    }
  }

  PopupMenuRow {
    text: menu.strings.t("menu.shown")
    checked: menu.status.shown
    onTriggered: menu.send([menu.status.shown ? "hide" : "show"])
  }

  PanelSeparator { foreground: Commons.Color.popups.text }

  ListView {
    width: parent.width
    height: Math.min(contentHeight, Style.spacing.popupRowHeight * 6)
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    model: menu.scripts

    delegate: Button {
      required property var modelData
      width: ListView.view.width
      leftAlign: true
      foreground: Commons.Color.popups.text
      text: modelData.title
      selected: modelData.file === menu.status.file
      onClicked: menu.send(["script", "--", modelData.file])
    }
  }

  PanelSeparator { foreground: Commons.Color.popups.text }

  PopupMenuRow {
    text: menu.strings.t("menu.open")
    onTriggered: menu.openApp()
  }
}
