import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "Style.js" as Style

// A prototype in the sheet: its letter (a dot for the current version) and name, how
// many notes it has, and whether it is kept. A click puts it on the stage.
AbstractButton {
    id: row

    required property Review review
    required property var proto

    readonly property bool current: review.protoId === proto.id
    readonly property int noteCount: {
        review.store.rev
        review.store.protoRev
        return review.store.noteCount(proto.id)
    }

    implicitHeight: 44
    hoverEnabled: true
    focusPolicy: Qt.NoFocus
    onClicked: review.show(proto.id, review.scenarioId)

    Accessible.name: (proto.label || proto.id) + (noteCount > 0 ? ", " + noteText.text : "")
    Tip {
        // The button in it has its own.
        visible: row.hovered && !keep.hovered
        text: (row.proto.summary ? row.proto.summary + "\n" : "") + qsTr("PgUp / PgDn step through the prototypes")
        delay: 600
    }

    background: Rectangle {
        radius: Style.smallRadius
        color: row.current ? Style.raised : (row.hovered ? Style.hover : "transparent")
        border.color: row.current ? Style.accent : "transparent"
    }
    contentItem: RowLayout {
        spacing: 10

        Rectangle {
            Layout.leftMargin: 4
            implicitWidth: 24
            implicitHeight: 24
            radius: 6
            color: row.current ? Style.accent : Style.hover
            Text {
                anchors.centerIn: parent
                text: row.review.letter(row.proto.id)
                color: row.current ? Style.window : Style.text
                font.pixelSize: 13
                font.bold: true
            }
        }
        Text {
            Layout.fillWidth: true
            text: row.proto.label || row.proto.id
            color: Style.text
            font.pixelSize: Style.font + 1
            font.weight: row.current ? Font.DemiBold : Font.Normal
            elide: Text.ElideRight
        }
        Text {
            id: noteText
            visible: row.noteCount > 0
            text: row.noteCount === 1 ? qsTr("1 note") : qsTr("%1 notes").arg(row.noteCount)
            color: Style.accent
            font.pixelSize: Style.smallFont
        }
        KeepToggle {
            id: keep
            Layout.rightMargin: 6
            compact: true
            review: row.review
            protoId: row.proto.id
        }
    }
}
