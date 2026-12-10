import QtQuick
import QtQuick.Layouts
import "Style.js" as Style

// The way out of a round: a note for the whole round, then "another round" (the agent
// makes new prototypes from what was kept and said) or "build it" (the agent puts the
// kept prototype into the app).
ColumnLayout {
    id: submit

    required property Review review

    readonly property var keptLabels: {
        review.store.protoRev
        return review.prototypes.filter(p => review.store.proto(p.id).selected).map(p => p.label || p.id)
    }
    readonly property int noteTotal: {
        review.store.rev
        review.store.protoRev
        return review.prototypes.reduce((sum, p) => sum + review.store.noteCount(p.id), 0)
    }

    spacing: 10

    Text {
        Layout.fillWidth: true
        text: (submit.keptLabels.length > 0 ? qsTr("Keeping %1").arg(submit.keptLabels.join(", "))
                                            : qsTr("Nothing kept yet"))
              + " · " + (submit.noteTotal === 1 ? qsTr("1 note") : qsTr("%1 notes").arg(submit.noteTotal))
        color: Style.dim
        font.pixelSize: Style.font
        wrapMode: Text.Wrap
    }

    NoteField {
        Layout.fillWidth: true
        Layout.minimumHeight: 56
        placeholderText: qsTr("A note for the whole round (optional)")
        text: submit.review.store.roundNote
        onTextChanged: if (activeFocus) submit.review.store.setRoundNote(text)
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: 10

        ActionButton {
            Layout.fillWidth: true
            text: qsTr("Another round")
            enabled: !submit.review.busy
            onClicked: submit.review.submit("another-round")
        }
        ActionButton {
            Layout.fillWidth: true
            primary: true
            tint: Style.keep
            text: qsTr("Build it")
            enabled: !submit.review.busy && submit.keptLabels.length > 0
            onClicked: submit.review.submit("build")
        }
    }
}
