import QtQuick
import "Style.js" as Style

// A note's number, in its pen colour. A pin's badge points at its spot, down-left unless the
// canvas ends there (Style.pinBadge()).
Rectangle {
    id: badge

    property int n: 0
    property bool pin: false
    property bool tipRight: false
    property bool tipTop: false
    // The note on show.
    property bool active: false

    width: 24
    height: 24
    radius: 12
    topLeftRadius: pin && tipTop && !tipRight ? 2 : 12
    topRightRadius: pin && tipTop && tipRight ? 2 : 12
    bottomLeftRadius: pin && !tipTop && !tipRight ? 2 : 12
    bottomRightRadius: pin && !tipTop && tipRight ? 2 : 12
    border.width: active ? 2 : 1
    border.color: active ? "white" : Qt.rgba(0, 0, 0, 0.55)

    Text {
        anchors.centerIn: parent
        text: badge.n
        color: Qt.colorEqual(badge.color, "#ffffff") ? "#111111" : (badge.color.hslLightness > 0.6 ? "#111111" : "white")
        font.pixelSize: 13
        font.bold: true
    }
}
