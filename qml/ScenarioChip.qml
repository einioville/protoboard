import QtQuick
import QtQuick.Controls.Basic
import "Style.js" as Style

// A scenario in the bar; a dot marks one the prototype on the stage has notes in. The
// reviewer's own (`own`) has a mark of its own, and the accent while it is on show.
AbstractButton {
    id: chip

    required property Review review
    // {id, label, description}
    required property var scenario
    property bool own: false

    readonly property bool current: review.scenarioId === scenario.id
    readonly property int noteCount: {
        review.store.rev
        return review.store.notes(review.store.key(review.protoId, scenario.id)).length
    }
    readonly property color ink: current ? Style.window : Style.text

    implicitHeight: 30
    implicitWidth: row.implicitWidth + 24
    hoverEnabled: true
    focusPolicy: Qt.NoFocus
    onClicked: review.show(review.protoId, scenario.id)

    Accessible.name: label.text + (noteCount > 0 ? qsTr(", has notes") : "")
    ToolTip.visible: hovered
    ToolTip.text: (scenario.description ? scenario.description + "\n" : "")
                  + qsTr("Ctrl+PgUp / Ctrl+PgDn step through the scenarios")
    ToolTip.delay: 500

    background: Rectangle {
        radius: height / 2
        color: chip.current ? (chip.own ? Style.accent : Style.text) : chip.hovered ? Style.hover : Style.raised
        border.color: chip.current ? color : chip.own ? Style.accent : Style.line
    }
    contentItem: Item {
        Row {
            id: row
            anchors.centerIn: parent
            spacing: 6

            Icon {
                anchors.verticalCenter: parent.verticalCenter
                visible: chip.own
                name: "tune"
                size: 16
                color: chip.current ? chip.ink : Style.accent
            }
            Text {
                id: label
                anchors.verticalCenter: parent.verticalCenter
                text: chip.scenario.label || chip.scenario.id
                color: chip.ink
                font.pixelSize: Style.font
                font.weight: chip.current ? Font.DemiBold : Font.Normal
            }
            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                visible: chip.noteCount > 0
                width: 6
                height: 6
                radius: 3
                color: chip.current ? chip.ink : Style.accent
            }
        }
    }
}
