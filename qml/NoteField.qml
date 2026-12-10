import QtQuick
import QtQuick.Controls.Basic
import "Style.js" as Style

// A text box for a note that grows with its text. Enter finishes it (`committed`);
// Shift+Enter starts a new line.
TextArea {
    id: field

    signal committed()

    wrapMode: TextEdit.Wrap
    color: Style.text
    placeholderTextColor: Style.faint
    selectionColor: Style.accent
    selectedTextColor: Style.window
    font.pixelSize: Style.font
    leftPadding: 10
    rightPadding: 10
    topPadding: 8
    bottomPadding: 8

    Keys.onReturnPressed: event => {
        if (event.modifiers & Qt.ShiftModifier) {
            event.accepted = false
            return
        }
        field.committed()
        field.focus = false
    }
    Keys.onEnterPressed: event => Keys.returnPressed(event)

    background: Rectangle {
        radius: Style.smallRadius
        color: Style.raised
        border.color: field.activeFocus ? Style.accent : Style.line
    }
}
