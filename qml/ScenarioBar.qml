import QtQuick
import QtQuick.Controls.Basic
import "Style.js" as Style

// The round's scenarios as chips; a dot marks those this prototype has notes in. After
// them, the data the scenario on show feeds the app, when it feeds any. Chips that do not
// fit on one line wrap onto the next.
Flow {
    id: bar

    required property Review review

    spacing: 6

    Repeater {
        model: bar.review.scenarios

        AbstractButton {
            id: chip

            required property var modelData
            readonly property bool current: bar.review.scenarioId === modelData.id
            readonly property int noteCount: {
                bar.review.store.rev
                return bar.review.store.notes(bar.review.store.key(bar.review.protoId, modelData.id)).length
            }

            implicitHeight: 30
            implicitWidth: label.implicitWidth + (noteCount > 0 ? 34 : 24)
            hoverEnabled: true
            focusPolicy: Qt.NoFocus
            onClicked: bar.review.show(bar.review.protoId, modelData.id)

            Accessible.name: label.text + (noteCount > 0 ? qsTr(", has notes") : "")
            Tip {
                visible: chip.hovered
                text: (chip.modelData.description ? chip.modelData.description + "\n" : "")
                      + qsTr("Ctrl+PgUp / Ctrl+PgDn step through the scenarios")
            }

            background: Rectangle {
                radius: height / 2
                color: chip.current ? Style.text : (chip.hovered ? Style.hover : Style.raised)
                border.color: chip.current ? Style.text : Style.line
            }
            contentItem: Item {
                Text {
                    id: label
                    anchors.verticalCenter: parent.verticalCenter
                    x: 12
                    text: chip.modelData.label || chip.modelData.id
                    color: chip.current ? Style.window : Style.text
                    font.pixelSize: Style.font
                    font.weight: chip.current ? Font.DemiBold : Font.Normal
                }
                Rectangle {
                    visible: chip.noteCount > 0
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.left: label.right
                    anchors.leftMargin: 6
                    width: 6
                    height: 6
                    radius: 3
                    color: chip.current ? Style.window : Style.accent
                }
            }
        }
    }

    SourcesButton { review: bar.review }
}
