import QtQuick
import Demo

Item {
    property var scenario: ({})

    StatusTile {
        anchors.centerIn: parent
        title: parent.scenario.title || ""
        value: parent.scenario.value || ""
        unit: parent.scenario.unit || ""
        color: parent.scenario.low ? "#5a3d00" : "#1c2027"
        border.color: parent.scenario.low ? "#ffb020" : "#2c313a"
    }
}
