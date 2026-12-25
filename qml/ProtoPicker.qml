import QtQuick
import QtQuick.Controls.Basic
import "Style.js" as Style

// Picks the prototype a comparison stage shows, by letter.
Row {
    id: picker

    required property Review review
    property string current
    // The one on the stage itself, which it cannot be compared with.
    property string taken

    signal picked(string id)

    spacing: 4

    Text {
        anchors.verticalCenter: parent.verticalCenter
        rightPadding: 4
        text: qsTr("Compare with")
        Tip {
            visible: hoverArea.hovered
            text: qsTr("Shift+PgUp / Shift+PgDn step through them")
            delay: 0
        }
        HoverHandler { id: hoverArea }
        color: Style.dim
        font.pixelSize: Style.smallFont
    }

    Repeater {
        model: picker.review.prototypes

        AbstractButton {
            id: letter

            required property var modelData
            readonly property bool chosen: picker.current === modelData.id

            implicitWidth: Math.max(28, text.implicitWidth + 16)
            implicitHeight: 28
            hoverEnabled: true
            focusPolicy: Qt.NoFocus
            enabled: modelData.id !== picker.taken
            onClicked: picker.picked(modelData.id)

            Tip {
                visible: letter.hovered
                text: letter.modelData.label || letter.modelData.id
                delay: 300
            }

            background: Rectangle {
                radius: Style.smallRadius
                color: letter.chosen ? Style.text : (letter.hovered ? Style.hover : Style.raised)
                border.color: Style.line
            }
            contentItem: Text {
                id: text
                text: letter.modelData.baseline ? qsTr("Current") : picker.review.letter(letter.modelData.id)
                color: !letter.enabled ? Style.off : letter.chosen ? Style.window : Style.text
                font.pixelSize: Style.smallFont + 1
                font.weight: Font.DemiBold
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
        }
    }
}
