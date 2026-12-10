import QtQuick

Window {
    width: 480
    height: 320
    visible: true
    color: "#101216"
    title: "protoboard example"

    StatusTile {
        anchors.centerIn: parent
        title: "Battery"
        value: "72"
        unit: "%"
    }
}
