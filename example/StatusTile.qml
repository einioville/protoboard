import QtQuick

// A value with its unit under a small title; `warning` turns it amber.
Rectangle {
    id: tile

    property string title
    property string value
    property string unit
    property bool warning: false

    implicitWidth: 240
    implicitHeight: 140
    radius: 16
    color: "#1c2027"
    border.color: warning ? "#ffb020" : "#2c313a"

    Text {
        x: 18; y: 16
        text: tile.title.toUpperCase()
        color: "#8d95a3"
        font.pixelSize: 13
        font.letterSpacing: 1
    }
    Row {
        x: 18
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 16
        spacing: 6
        Text {
            text: tile.value
            color: tile.warning ? "#ffb020" : "white"
            font.pixelSize: 54
        }
        Text {
            anchors.baseline: parent.children[0].baseline
            text: tile.unit
            color: "#8d95a3"
            font.pixelSize: 20
        }
    }
}
