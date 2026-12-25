import QtQuick
import QtQuick.Controls.Basic
import "Style.js" as Style

// A one-line field for a value of the scenario's data. `bad` marks text that is none.
TextField {
    id: input

    property bool bad: false

    implicitHeight: 30
    topPadding: 0
    bottomPadding: 0
    leftPadding: 8
    rightPadding: 8
    color: bad ? Style.danger : Style.text
    selectionColor: Style.accent
    selectedTextColor: Style.window
    font.pixelSize: Style.font
    verticalAlignment: TextInput.AlignVCenter
    selectByMouse: true
    onAccepted: focus = false

    background: Rectangle {
        radius: Style.smallRadius
        color: Style.raised
        border.color: input.bad ? Style.danger : input.activeFocus ? Style.accent : Style.line
    }
}
