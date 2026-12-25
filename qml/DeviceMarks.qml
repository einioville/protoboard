import QtQuick

// What a phone draws over a page's safe area: the clock and the island at the top, the home
// indicator at the bottom. In every picture too, so nobody takes the room kept for them as empty.
Item {
    id: marks

    // {top, right, bottom, left}, in the page's pixels.
    property var safeArea: ({})
    property bool dark: false

    readonly property real headroom: safeArea.top || 0
    readonly property color ink: dark ? "#ffffff" : "#000000"

    Text {
        visible: marks.headroom >= 20
        // Beside the island, or, on a phone without one, in the middle.
        anchors.horizontalCenter: parent.left
        anchors.horizontalCenterOffset: marks.headroom >= 44 ? marks.width * 0.17 : marks.width / 2
        y: (marks.headroom >= 44 ? marks.headroom * 0.52 : marks.headroom / 2) - height / 2
        text: "9:41"
        color: marks.ink
        font.pixelSize: marks.headroom >= 44 ? 17 : 12
        font.weight: Font.DemiBold
    }
    Rectangle {
        visible: marks.headroom >= 44
        anchors.horizontalCenter: parent.horizontalCenter
        y: marks.headroom * 0.52 - height / 2
        width: 126
        height: 37
        radius: height / 2
        color: "#000000"
    }
    Rectangle {
        visible: (marks.safeArea.bottom || 0) >= 20
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 8
        width: 140
        height: 5
        radius: 2.5
        color: marks.ink
    }
}
