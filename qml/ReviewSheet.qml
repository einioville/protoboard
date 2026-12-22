import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "Style.js" as Style

// Everything said about the round, top to bottom: the agent's brief, the prototypes,
// the notes on the one on the stage, and the way out.
Rectangle {
    id: sheet

    required property Review review

    color: Style.panel
    // The scroll bars'.
    palette { mid: Style.line; dark: Style.faint }

    Rectangle { anchors.left: parent.left; height: parent.height; width: 1; color: Style.line }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 18
        spacing: 14

        RowLayout {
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
        Text {
            Layout.fillWidth: true
            visible: text.length > 0
            text: sheet.review.round.brief || ""
            color: Style.dim
            font.pixelSize: Style.font
            wrapMode: Text.Wrap
            maximumLineCount: 4
            elide: Text.ElideRight
        }

        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Style.line }

        // The prototypes, scrolling past six, so the notes and the way out keep their room.
        ScrollView {
            id: protoList
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(protoColumn.implicitHeight, 6.5 * 46)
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

        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Style.line }

        NotesPanel {
            Layout.fillWidth: true
            Layout.fillHeight: true
            review: sheet.review
        }

        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Style.line }

        SubmitPanel {
            Layout.fillWidth: true
            review: sheet.review
        }
    }
}
