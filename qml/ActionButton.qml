import QtQuick
import QtQuick.Controls.Basic
import "Style.js" as Style

// A text button; `primary` fills it with the accent.
AbstractButton {
    id: button

    property bool primary: false
    property color tint: Style.accent

    implicitHeight: 38
    implicitWidth: Math.max(96, label.implicitWidth + 32)
    hoverEnabled: true
    focusPolicy: Qt.NoFocus

    background: Rectangle {
        radius: Style.smallRadius
        color: !button.enabled ? Style.raised
             : button.primary ? (button.down ? Qt.darker(button.tint, 1.2) : button.hovered ? Qt.lighter(button.tint, 1.08) : button.tint)
             : (button.down ? Style.line : button.hovered ? Style.hover : Style.raised)
        border.color: button.primary && button.enabled ? "transparent" : Style.line
    }
    contentItem: Text {
        id: label
        text: button.text
        color: !button.enabled ? Style.faint : button.primary ? Style.window : Style.text
        font.pixelSize: Style.font
        font.weight: Font.DemiBold
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
    }
}
