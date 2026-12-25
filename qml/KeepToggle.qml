import QtQuick
import QtQuick.Controls.Basic
import "Style.js" as Style

// Keep this prototype or not: the selection that goes back to the agent. `compact`
// shows only the round check.
AbstractButton {
    id: toggle

    required property Review review
    required property string protoId
    property bool compact: false

    readonly property bool kept: {
        review.store.protoRev
        return review.store.proto(protoId).selected
    }

    implicitHeight: compact ? 28 : 40
    implicitWidth: compact ? 28 : row.implicitWidth + 28
    hoverEnabled: true
    focusPolicy: compact ? Qt.NoFocus : Qt.TabFocus
    onClicked: review.store.setSelected(protoId, !kept)

    Accessible.name: kept ? qsTr("Kept") : qsTr("Keep this one")
    Tip {
        visible: toggle.hovered
        text: (toggle.kept ? qsTr("Kept - click to drop") : qsTr("Keep this one"))
              + (toggle.protoId === toggle.review.protoId ? " (K)" : "")
        delay: 400
    }

    background: Rectangle {
        radius: toggle.compact ? width / 2 : Style.smallRadius
        color: toggle.kept ? Style.keep : (toggle.hovered ? Style.hover : (toggle.compact ? "transparent" : Style.raised))
        border.color: toggle.visualFocus ? Style.text : (toggle.kept ? Style.keep : (toggle.compact ? Style.faint : Style.line))
        border.width: toggle.compact ? 1.5 : (toggle.visualFocus ? 2 : 1)
    }
    contentItem: Item {
        Row {
            id: row
            anchors.centerIn: parent
            spacing: 8
            Icon {
                anchors.verticalCenter: parent.verticalCenter
                name: "check"
                size: toggle.compact ? 18 : 20
                visible: toggle.kept || !toggle.compact || toggle.hovered
                color: toggle.kept ? Style.window : Style.dim
            }
            Text {
                visible: !toggle.compact
                anchors.verticalCenter: parent.verticalCenter
                text: toggle.kept ? qsTr("Kept") : qsTr("Keep this one")
                color: toggle.kept ? Style.window : Style.text
                font.pixelSize: Style.font
                font.weight: Font.DemiBold
            }
        }
    }
}
