import QtQuick
import QtQuick.Controls.Basic
import "Style.js" as Style

// Every key of the window, by what it is for. The keys themselves are ReviewWindow's.
Popup {
    id: help

    // The window's height; the overlay's is the canvas's (Popups).
    required property real room

    readonly property var groups: [
        { title: qsTr("Tools"), keys: [
            ["1", qsTr("Use the prototype")], ["2", qsTr("Draw")], ["3", qsTr("Drop a pin")], ["4", qsTr("Erase from the note on show")],
            ["5", qsTr("Pick an element, or drag a box over several")],
            ["Ctrl+click", qsTr("While picking: add an element to the note, or take it out; or drag to add more")],
            ["Up  Down", qsTr("While picking: what the element is in, and back; with Ctrl from the note's field too")],
            ["Ctrl+Z", qsTr("Undo the last change to the notes")], ["Ctrl+Shift+Z", qsTr("Redo it")],
            ["Enter", qsTr("Finish a note; Shift+Enter starts a new line")], ["Esc", qsTr("Leave a field, then the note, then the tool")] ] },
        { title: qsTr("Prototypes and scenarios"), keys: [
            ["PgUp  PgDn", qsTr("Step through the prototypes")], ["Ctrl+PgUp  Ctrl+PgDn", qsTr("Step through the scenarios")],
            ["K", qsTr("Keep the prototype, or not")], ["C", qsTr("Side by side with another")],
            ["Shift+PgUp  Shift+PgDn", qsTr("Step the one side by side")], ["D", qsTr("Open or fold the scenario's data")] ] },
        { title: qsTr("View"), keys: [
            ["Ctrl+0", qsTr("Fit to the window")], ["Ctrl+1", qsTr("Real size")], ["Ctrl++  Ctrl+-", qsTr("Zoom; or Ctrl and the wheel")],
            ["Space", qsTr("Hold and drag to move; or the middle button")], ["?  F1", qsTr("This list")] ] }
    ]

    anchors.centerIn: Overlay.overlay
    modal: true
    focus: true
    padding: 24
    width: 530 + 2 * padding
    height: Math.min(implicitHeight, room - 40)
    background: Rectangle {
        radius: Style.radius
        color: Style.raised
        border.color: Style.line
    }
    contentItem: ScrollView {
        id: scroll
        clip: true
        // The scroll bars'.
        palette { mid: Style.line; dark: Style.faint }
        contentWidth: availableWidth

        Column {
            spacing: 18

            Repeater {
                model: help.groups

                Column {
                    id: group
                    required property var modelData
                    spacing: 8

                    Text {
                        text: group.modelData.title
                        color: Style.text
                        font.pixelSize: Style.font + 1
                        font.weight: Font.DemiBold
                    }
                    Repeater {
                        model: group.modelData.keys

                        Row {
                            id: line
                            required property var modelData
                            Text {
                                width: 200
                                text: line.modelData[0]
                                color: Style.accent
                                font.pixelSize: Style.font
                            }
                            Text {
                                width: 330
                                text: line.modelData[1]
                                color: Style.text
                                font.pixelSize: Style.font
                                wrapMode: Text.Wrap
                            }
                        }
                    }
                }
            }
            Text {
                width: 530
                text: qsTr("While the prototype has the keyboard, the single keys go to it. Esc takes them back.")
                color: Style.dim
                font.pixelSize: Style.smallFont
                wrapMode: Text.Wrap
            }
        }
    }
}
