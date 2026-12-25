import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "Style.js" as Style

// Everything said about the round, top to bottom: the agent's brief, its answers to the notes
// of the round before, the prototypes, the notes on the one on the stage, and the way out.
Rectangle {
    id: sheet

    required property Review review

    // The notes' share of a low window: what the rest leaves, with the prototypes as a list.
    // When that is too little for Keep and the overall note, the prototypes are a row of
    // letters instead.
    readonly property real leftWithList: height - 2 * 18 - head.implicitHeight - (brief.visible ? brief.implicitHeight + 14 : 0)
        - (answers.visible ? answers.implicitHeight + 14 : 0) - protoList.wanted - submit.implicitHeight - 6 * 14 - 3
    readonly property bool compact: leftWithList < 240

    color: Style.panel
    // The scroll bars'.
    palette { mid: Style.line; dark: Style.faint }

    Rectangle { anchors.left: parent.left; height: parent.height; width: 1; color: Style.line }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 18
        spacing: 14

        RowLayout {
            id: head
            Layout.fillWidth: true
            Text {
                Layout.fillWidth: true
                text: sheet.review.round.title || ""
                color: Style.text
                font.pixelSize: Style.titleFont + 2
                font.weight: Font.DemiBold
                elide: Text.ElideRight
            }
            Tag { text: qsTr("round %1").arg(sheet.review.round.round || 1) }
        }
        Brief {
            id: brief
            Layout.fillWidth: true
            text: sheet.review.round.brief || ""
            room: sheet.height * 0.3
        }

        AnswersPanel {
            id: answers
            Layout.fillWidth: true
            review: sheet.review
            roomy: sheet.height >= 850
        }

        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Style.line }

        // The prototypes, scrolling past six, so the notes and the way out keep their room.
        ScrollView {
            id: protoList

            readonly property real wanted: Math.min(sheet.review.prototypes.length, 6.5) * 46 - 2

            Layout.fillWidth: true
            Layout.preferredHeight: wanted
            visible: !sheet.compact
            contentWidth: availableWidth
            clip: true

            Column {
                id: protoColumn
                width: protoList.availableWidth
                spacing: 2

                Repeater {
                    model: sheet.review.prototypes

                    PrototypeRow {
                        required property var modelData
                        width: protoColumn.width
                        review: sheet.review
                        proto: modelData
                    }
                }
            }
        }
        PrototypeStrip {
            Layout.fillWidth: true
            visible: sheet.compact
            review: sheet.review
        }

        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Style.line }

        NotesPanel {
            Layout.fillWidth: true
            Layout.fillHeight: true
            review: sheet.review
        }

        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Style.line }

        SubmitPanel {
            id: submit
            Layout.fillWidth: true
            review: sheet.review
        }
    }
}
