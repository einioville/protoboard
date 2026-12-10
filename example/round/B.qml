import QtQuick
import Demo

Item {
    property var scenario: ({})

    StatusTile {
        id: tile
        anchors.centerIn: parent
        title: parent.scenario.title || ""
        value: parent.scenario.value || ""
        unit: parent.scenario.unit || ""
        clip: true

        Rectangle {
            anchors.bottom: parent.bottom
            height: 6
            width: parent.width * Number(tile.value) / 100
            color: Number(tile.value) < 10 ? "#ff4f5e" : "#43d08f"
        }
    }
}
