import QtQuick
import Demo

// Each phase's draw now as a bar against the fuse, instead of the hour's history.
Rectangle {
    id: root

    readonly property real limit: PowerHistory.fuseLimit > 0 ? PowerHistory.fuseLimit : 4000

    radius: 16
    color: "#1c2027"
    border.color: "#2c313a"

    Component.onCompleted: PowerHistory.request()

    Text {
        x: 18; y: 16
        text: "GRID POWER NOW"
        color: "#8d95a3"
        font.pixelSize: 13
        font.letterSpacing: 1
    }

    Column {
        anchors.fill: parent
        anchors.margins: 18
        anchors.topMargin: 56
        spacing: 22

        Repeater {
            model: PowerHistory.phases

            Item {
                id: row

                required property var modelData
                readonly property real now: modelData.points.length > 0 ? modelData.points[modelData.points.length - 1][1] : 0
                readonly property bool high: now > 0.8 * root.limit

                width: parent.width
                height: 42

                Text {
                    text: row.modelData.label
                    color: "white"
                    font.pixelSize: 15
                }
                Text {
                    anchors.right: parent.right
                    text: (row.now / 1000).toFixed(2) + " kW"
                    color: row.high ? "#ffb020" : "white"
                    font.pixelSize: 15
                }
                Rectangle {
                    anchors.bottom: parent.bottom
                    width: parent.width
                    height: 10
                    radius: 5
                    color: "#2c313a"
                    Rectangle {
                        width: parent.width * Math.min(1, row.now / root.limit)
                        height: parent.height
                        radius: 5
                        color: row.high ? "#ffb020" : "#35d0ff"
                    }
                }
            }
        }
    }

    Text {
        anchors.centerIn: parent
        visible: PowerHistory.phases.length === 0
        text: PowerHistory.loading ? "Loading…" : "No history yet"
        color: "#8d95a3"
        font.pixelSize: 15
    }
}
