import QtQuick
import QtQuick.Controls.Basic
import "Style.js" as Style

// Asks before a closed window ends the review, which wakes the agent: closing it may have
// been a slip.
Popup {
    id: dialog

    required property Review review

    anchors.centerIn: Overlay.overlay
    visible: review.leaving
    modal: true
    focus: true
    padding: 24
    closePolicy: Popup.CloseOnEscape
    onClosed: review.leaving = false
    onOpened: stay.forceActiveFocus(Qt.TabFocusReason)

    background: Rectangle {
        radius: Style.radius
        color: Style.raised
        border.color: Style.line
    }
    contentItem: Column {
        spacing: 16

        Text {
            text: qsTr("End the review?")
            color: Style.text
            font.pixelSize: Style.titleFont
            font.weight: Font.DemiBold
        }
        Text {
            width: 400
            text: dialog.review.noteTotal === 0
                ? qsTr("The agent is told that you closed it without an answer.")
                : dialog.review.noteTotal === 1
                ? qsTr("Your note so far goes to the agent, without a decision. It stays with the round too, so opening the round again brings it back.")
                : qsTr("Your %1 notes so far go to the agent, without a decision. They stay with the round too, so opening it again brings them back.")
                      .arg(dialog.review.noteTotal)
            color: Style.dim
            font.pixelSize: Style.font
            wrapMode: Text.Wrap
        }
        Row {
            anchors.right: parent.right
            spacing: 10
            ActionButton {
                text: qsTr("End")
                onClicked: dialog.review.cancel()
            }
            ActionButton {
                id: stay
                primary: true
                text: qsTr("Keep reviewing")
                onClicked: dialog.review.leaving = false
            }
        }
    }
}
