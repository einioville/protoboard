import QtQuick
import QtQuick.Layouts
import "Style.js" as Style

// One numbered note of a view: its badge, its text and a way to remove it.
RowLayout {
    id: row

    required property Review review
    required property string viewKey
    required property var note

    readonly property Store store: review.store

    spacing: 8

    NoteBadge {
        Layout.alignment: Qt.AlignTop
        Layout.topMargin: 6
        n: row.note.n
        pin: row.note.kind === "pin"
        color: row.note.color
        active: field.activeFocus || row.store.isOpen(row.viewKey, row.note.n)
    }

    NoteField {
        id: field
        Layout.fillWidth: true
        text: row.note.text
        placeholderText: row.note.kind === "pin" ? qsTr("What about this spot?") : qsTr("What does this drawing say?")
        onTextChanged: if (activeFocus) row.store.setText(row.viewKey, row.note.n, text)
        onCommitted: row.store.closeDrawing(row.viewKey)
        onActiveFocusChanged: {
            if (activeFocus)
                row.store.setEditing(row.viewKey, row.note.n)
            else if (row.store.isEditing(row.viewKey, row.note.n))
                row.store.setEditing("", 0)
        }
        Component.onCompleted: {
            // Deferred: the Repeater puts the row in the scene only after this runs. The
            // request is taken only then, so a row rebuilt before still gets it.
            if (row.store.wantsFocus(row.viewKey, row.note.n))
                Qt.callLater(() => {
                    if (field && row.store.takeFocus(row.viewKey, row.note.n))
                        field.forceActiveFocus()
                })
        }
        Component.onDestruction: {
            if (activeFocus && row.store.isEditing(row.viewKey, row.note.n))
                row.store.setEditing("", 0)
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
