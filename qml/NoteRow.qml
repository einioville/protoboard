import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "Style.js" as Style

// One numbered note of a view: its badge, its text and a way to remove it. A click on the
// badge or into the text opens the note on the stage; on the badge again, closes it.
RowLayout {
    id: row

    required property Review review
    required property string viewKey
    required property var note

    readonly property Store store: review.store
    readonly property bool shown: store.isShown(viewKey, note.n)

    spacing: 8

    AbstractButton {
        id: badge
        Layout.alignment: Qt.AlignTop
        Layout.topMargin: 6
        implicitWidth: 24
        implicitHeight: 24
        focusPolicy: Qt.NoFocus
        hoverEnabled: true
        enabled: !row.review.busy
        scale: hovered ? 1.12 : 1
        Accessible.name: row.shown ? qsTr("Close note %1").arg(row.note.n) : qsTr("Show note %1").arg(row.note.n)
        Tip {
            visible: badge.hovered && !row.shown
            text: qsTr("Show this note on the UI as it was then")
        }
        onClicked: row.shown ? row.review.hideNote() : row.review.showNote(row.note.n)
        HoverHandler { cursorShape: Qt.PointingHandCursor }

        contentItem: NoteBadge {
            n: row.note.n
            pin: row.note.kind === "pin"
            color: row.note.color
            active: row.shown
        }
    }

    NoteField {
        id: field
        Layout.fillWidth: true
        text: row.note.text
        placeholderText: row.note.kind === "pin" ? qsTr("What about this spot?") : qsTr("What does this drawing say?")
        onTextChanged: row.store.setText(row.viewKey, row.note.n, text)
        marked: row.shown
        onPressed: row.review.showNote(row.note.n)
        onCommitted: if (row.shown) row.review.hideNote()
        onUndoPassed: if (row.shown) row.review.undo(true)
        Component.onCompleted: {
            // Deferred: the Repeater puts the row in the scene only after this runs. The
            // request is taken only then, so a row rebuilt before still gets it.
            if (row.store.wantsFocus(row.viewKey, row.note.n))
                Qt.callLater(() => {
                    if (field && row.store.takeFocus(row.viewKey, row.note.n))
                        field.forceActiveFocus()
                })
        }
    }

    IconButton {
        Layout.alignment: Qt.AlignTop
        implicitWidth: 30
        implicitHeight: 34
        iconName: "close"
        iconColor: hovered ? Style.danger : Style.faint
        enabled: !row.review.busy
        tip: qsTr("Remove this note")
        onClicked: row.store.removeNote(row.viewKey, row.note.n)
    }
}
