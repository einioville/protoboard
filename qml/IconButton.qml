import QtQuick
import QtQuick.Controls.Basic
import "Style.js" as Style

// A square icon button for the tool palette, optionally checkable, with a tooltip.
AbstractButton {
    id: button

    property string iconName
    property string tip
    property real iconSize: 20
    property color iconColor: checked ? Style.window : Style.text

    implicitWidth: 38
    implicitHeight: 38
    hoverEnabled: true
    focusPolicy: Qt.NoFocus

    Accessible.name: tip

    Tip {
        visible: button.hovered && button.tip.length > 0
        text: button.tip
    }

    background: Rectangle {
        radius: Style.smallRadius
        color: button.checked ? Style.accent : (button.hovered ? Style.hover : "transparent")
    }
    contentItem: Item {
        Icon {
            anchors.centerIn: parent
            name: button.iconName
            color: button.enabled ? button.iconColor : Style.off
            size: button.iconSize
        }
    }
}
