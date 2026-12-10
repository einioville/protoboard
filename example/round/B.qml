import QtQuick
import Demo

// The tile's properties on a root of its own, since this one shows `warning` its own way:
// a level bar along the bottom edge instead of the amber value.
Item {
    property string title
    property string value
    property string unit
    property bool warning

    StatusTile {
        id: tile
        anchors.fill: parent
        title: parent.title
        value: parent.value
        unit: parent.unit
        clip: true

        Rectangle {
            anchors.bottom: parent.bottom
            height: 6
            width: parent.width * Number(tile.value) / 100
            color: Number(tile.value) < 10 ? "#ff4f5e" : "#43d08f"
        }
    }
}
