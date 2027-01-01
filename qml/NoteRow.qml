import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "Style.js" as Style

// One numbered note of a view: its badge, its text and a way to remove it. A click on the
// badge or into the text opens the note on the stage, whichever view is on it; on the badge
// again, closes it.
RowLayout {
    id: row

    // Its field took the keyboard, so it has to be in sight.
    signal entered()

    required property Review review
    required property string viewKey
    required property var note

    readonly property Store store: review.store
    readonly property bool shown: store.isShown(viewKey, note.n)
    // The data one on the reviewer's own scenario was made on, in a line.
    readonly property string madeOn: {
        if (!viewKey.endsWith("|" + review.customId))
            return ""
        const from = review.scenarios.find(s => s.id === note.from) || {}
        const values = note.adjusted
        const parts = Object.keys(values.properties).map(name => name + " " + JSON.stringify(values.properties[name]))
        for (const source in values.sources) {
            for (const name in values.sources[source])
                parts.push(name + " " + JSON.stringify(values.sources[source][name]))
        }
        return parts.length > 0 ? qsTr("%1, with %2").arg(from.label || note.from).arg(parts.join(", "))
                                : qsTr("%1 as it is").arg(from.label || note.from)
    }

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
        onClicked: row.shown ? row.review.hideNote() : row.review.showNote(row.viewKey, row.note.n)
        HoverHandler { cursorShape: Qt.PointingHandCursor }

        contentItem: NoteBadge {
            n: row.note.n
            pin: row.note.kind !== "drawing"
            color: row.note.color
            active: row.shown
        }
    }

    // Deferred: the Repeater puts a new row in the scene only after it is completed. The
    // request is taken only then, by a row still in it, so one that was rebuilt meanwhile leaves
    // the request to the row in its place.
    function takeFocus() {
        if (row.store.wantsFocus(row.viewKey, row.note.n))
            Qt.callLater(() => {
                if (field && row.parent && row.store.takeFocus(row.viewKey, row.note.n)) {
                    field.forceActiveFocus()
                    // A row built anew goes on where its text was being typed.
                    field.cursorPosition = field.length
                    row.entered()
                }
            })
    }
    Component.onCompleted: takeFocus()
    Connections {
        target: row.store
        function onFocusRequestChanged() { row.takeFocus() }
    }

    ColumnLayout {
        Layout.fillWidth: true
        spacing: 4

        NoteField {
            id: field
            Layout.fillWidth: true
            text: row.note.text
            placeholderText: row.note.kind === "pin" ? qsTr("What about this spot?")
                           : row.note.kind !== "element" ? qsTr("What does this drawing say?")
                           : row.note.elements.length > 1 ? qsTr("What about these elements?") : qsTr("What about this element?")
            onTextChanged: row.store.setText(row.viewKey, row.note.n, text)
            marked: row.shown
            onPressed: row.review.showNote(row.viewKey, row.note.n)
            onCommitted: if (row.shown) row.review.hideNote()
            onUndoPast: row.review.undo(true)
            onRedoPast: row.review.redo(true)
        }
        // The element it is of, and where that is written; of several, which they are.
        Text {
            Layout.fillWidth: true
            visible: text.length > 0
            text: {
                const elements = row.note.elements || []
                const names = elements.map(element => row.review.elementName(element)).join(", ")
                return elements.length > 1 ? qsTr("%1 elements · %2").arg(elements.length).arg(names)
                     : [names, elements.length > 0 && (elements[0].source || "").replace(/^.*\//, "")].filter(Boolean).join(" · ")
            }
            textFormat: Text.PlainText
            color: Style.dim
            font.pixelSize: Style.smallFont
            elide: Text.ElideRight
        }
        Text {
            Layout.fillWidth: true
            visible: text.length > 0
            text: row.madeOn
            color: Style.dim
            font.pixelSize: Style.smallFont
            wrapMode: Text.Wrap
        }
        // Only while it is on show: that is when the prototype was put back.
        Text {
            Layout.fillWidth: true
            visible: row.shown && row.review.session.notRestored.length > 0
            text: qsTr("The picture is as it was, but the prototype behind it could not be put back whole (%1). Using it goes on from there.")
                .arg(row.review.session.notRestored.map(path => row.review.isPage(row.review.proto)
                    ? path : path.replace(/^.*\//, "").replace(/^QQuick/, "").replace(/[#[].*$/, "")).join(", "))
            color: Style.warn
            font.pixelSize: Style.smallFont
            wrapMode: Text.Wrap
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
