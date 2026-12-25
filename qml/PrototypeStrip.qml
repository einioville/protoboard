import QtQuick
import QtQuick.Controls.Basic
import "Style.js" as Style

// The prototypes as one row of letters, for a window too low for the list of them: a green
// edge on those kept, a dot on those with notes.
Flow {
    id: strip

    required property Review review

    spacing: 6

    Repeater {
        model: strip.review.prototypes

        AbstractButton {
            id: letter

            required property var modelData
            readonly property bool current: strip.review.protoId === modelData.id
            readonly property bool kept: {
                strip.review.store.protoRev
                return strip.review.store.proto(modelData.id).selected
            }
            readonly property int noteCount: {
                strip.review.store.rev
                strip.review.store.protoRev
                return strip.review.store.noteCount(modelData.id)
            }

            implicitWidth: 38
            implicitHeight: 34
            hoverEnabled: true
            focusPolicy: Qt.NoFocus
            onClicked: strip.review.show(modelData.id, strip.review.scenarioId)

            Accessible.name: (modelData.label || modelData.id) + (kept ? qsTr(", kept") : "") + (noteCount > 0 ? qsTr(", has notes") : "")
            Tip {
                visible: letter.hovered
                text: (letter.modelData.label || letter.modelData.id) + (letter.kept ? qsTr(" · kept") : "")
                      + (letter.noteCount > 0 ? " · " + (letter.noteCount === 1 ? qsTr("1 note") : qsTr("%1 notes").arg(letter.noteCount)) : "")
                delay: 300
            }

            background: Rectangle {
                radius: Style.smallRadius
                color: letter.current ? Style.accent : letter.hovered ? Style.hover : Style.raised
                border.width: letter.kept ? 2 : 1
                border.color: letter.kept ? Style.keep : Style.line
            }
            contentItem: Item {
                Text {
                    anchors.centerIn: parent
                    text: strip.review.letter(letter.modelData.id)
                    color: letter.current ? Style.window : Style.text
                    font.pixelSize: Style.font
                    font.bold: true
                }
                Rectangle {
                    visible: letter.noteCount > 0
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 5
                    width: 6
                    height: 6
                    radius: 3
                    color: letter.current ? Style.window : Style.accent
                }
            }
        }
    }
}
