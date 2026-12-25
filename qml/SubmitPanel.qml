import QtQuick
import QtQuick.Layouts
import "Style.js" as Style

// The way out of a round: a note for the whole round, then "another round" (the agent makes
// new prototypes from what was kept and said) or "build it" (the agent puts what was kept into
// the app). Under each button, what it would do with what was kept and said so far.
ColumnLayout {
    id: submit

    required property Review review

    readonly property var kept: review.kept
    // Kept prototypes the app does not have yet.
    readonly property var keptNew: kept.filter(p => !p.baseline)
    readonly property bool said: review.noteTotal > 0 || roundNote.text.trim().length > 0
    readonly property bool hasCurrent: review.prototypes.some(p => p.baseline)
    readonly property int dropped: review.prototypes.filter(p => !p.baseline && !kept.includes(p)).length

    // "A", "A and C", "A, B and C".
    function names(protos) {
        const all = protos.map(p => p.baseline ? qsTr("Current") : review.letter(p.id))
        return all.length < 2 ? all.join("") : qsTr("%1 and %2").arg(all.slice(0, -1).join(", ")).arg(all[all.length - 1])
    }

    readonly property bool nothingToGoOn: kept.length === 0 && !said
    readonly property string roundText: nothingToGoOn
        ? qsTr("Keep one or leave a note first: the agent would have nothing to go on.")
        : keptNew.length > 0
            ? (hasCurrent ? qsTr("New versions of %1, next to Current.") : qsTr("New versions of %1.")).arg(names(keptNew))
              + (dropped === 0 ? "" : " " + qsTr("The rest are dropped; their notes still go along."))
        : said ? qsTr("All-new prototypes, from your notes. Keep the ones that should come back.")
               : qsTr("All-new prototypes, next to Current. Keep the ones that should come back.")
    // The agent would put in the app what the app has.
    readonly property bool nothingToBuild: kept.length > 0 && keptNew.length === 0 && !said
    readonly property string buildText: kept.length === 0 ? qsTr("Keep the one to build first.")
        : nothingToBuild ? qsTr("Only Current is kept, and the app has that already.")
        : keptNew.length === 0 ? qsTr("Current stays, changed as your notes say.")
        : kept.length > 1 ? qsTr("%1 go into the app, combined.").arg(names(kept))
        : (said ? qsTr("%1 goes into the app, changed as your notes say.") : qsTr("%1 goes into the app as it is.")).arg(names(kept))

    spacing: 10

    Text {
        Layout.fillWidth: true
        text: (submit.kept.length > 0 ? qsTr("Keeping %1").arg(submit.kept.map(p => p.label || p.id).join(", "))
                                      : qsTr("Nothing kept yet"))
              + " · " + (submit.review.noteTotal === 1 ? qsTr("1 note") : qsTr("%1 notes").arg(submit.review.noteTotal))
        color: Style.dim
        font.pixelSize: Style.font
        wrapMode: Text.Wrap
        maximumLineCount: 2
        elide: Text.ElideRight
    }

    NoteField {
        id: roundNote
        Layout.fillWidth: true
        Layout.minimumHeight: 56
        placeholderText: qsTr("A note for the whole round (optional)")
        text: submit.review.store.roundNote
        onTextChanged: if (activeFocus) submit.review.store.setRoundNote(text)
    }

    GridLayout {
        Layout.fillWidth: true
        columns: 2
        columnSpacing: 10
        rowSpacing: 4
        uniformCellWidths: true

        ActionButton {
            Layout.fillWidth: true
            text: qsTr("Another round")
            enabled: !submit.review.busy
            Accessible.description: submit.roundText
            onClicked: submit.review.submit("another-round")
        }
        ActionButton {
            Layout.fillWidth: true
            primary: true
            tint: Style.keep
            text: qsTr("Build it")
            enabled: !submit.review.busy && submit.kept.length > 0
            Accessible.description: submit.buildText
            onClicked: submit.review.submit("build")
        }
        Text {
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignTop
            text: submit.roundText
            color: submit.nothingToGoOn ? Style.warn : Style.dim
            font.pixelSize: Style.smallFont
            wrapMode: Text.Wrap
        }
        Text {
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignTop
            text: submit.buildText
            color: submit.nothingToBuild ? Style.warn : Style.dim
            font.pixelSize: Style.smallFont
            wrapMode: Text.Wrap
        }
    }
}
