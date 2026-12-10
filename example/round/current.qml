import QtQuick
import Demo

// The tile as the app uses it, fed from the scenario's data.
Item {
    property var scenario: ({})

    StatusTile {
        anchors.centerIn: parent
        title: parent.scenario.title || ""
        value: parent.scenario.value || ""
        unit: parent.scenario.unit || ""
        warning: !!parent.scenario.low
    }
}
