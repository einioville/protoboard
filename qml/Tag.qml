import QtQuick
import "Style.js" as Style

// A small label in a pill, e.g. "current".
Rectangle {
    id: tag

    property alias text: label.text
    property color tint: Style.dim

    implicitWidth: label.implicitWidth + 12
    implicitHeight: 20
    radius: 10
    color: "transparent"
    border.color: tint

    Text {
        id: label
        anchors.centerIn: parent
        color: tag.tint
        font.pixelSize: 11
        font.weight: Font.DemiBold
        font.capitalization: Font.AllUppercase
        font.letterSpacing: 0.5
    }
}
