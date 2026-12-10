import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "Style.js" as Style

// The drawing tools, in a column down the stage's edge: use / draw / pin / erase, the
// pens, the pen width and undo.
Rectangle {
    id: tools

    required property Review review

    implicitWidth: flow.implicitWidth + 12
    implicitHeight: flow.implicitHeight + 12
    radius: Style.radius
    color: Style.panel
    border.color: Style.line

    ColumnLayout {
        id: flow

        anchors.centerIn: parent
        spacing: 4

        Repeater {
            model: [
                { mode: "use", tip: qsTr("Use the component (1)") },
                { mode: "draw", tip: qsTr("Draw on it (2)") },
                { mode: "pin", tip: qsTr("Drop a numbered pin (3)") },
                { mode: "erase", tip: qsTr("Erase strokes and pins (4)") }
            ]

            IconButton {
                required property var modelData
                iconName: modelData.mode
                tip: modelData.tip
                checkable: true
                checked: tools.review.mode === modelData.mode
                onClicked: tools.review.mode = modelData.mode
            }
        }

        Rectangle {
            Layout.preferredWidth: 26
            Layout.preferredHeight: 1
            Layout.alignment: Qt.AlignCenter
            color: Style.line
        }

        Repeater {
            model: Style.pens

            AbstractButton {
                id: swatch

                required property int index
                required property string modelData

                implicitWidth: 30
                implicitHeight: 30
                focusPolicy: Qt.NoFocus
                hoverEnabled: true
                onClicked: {
                    tools.review.penIndex = index
                    if (tools.review.mode === "use" || tools.review.mode === "erase")
                        tools.review.mode = "draw"
                }

                background: Item {
                    Rectangle {
                        anchors.centerIn: parent
                        width: tools.review.penIndex === swatch.index ? 24 : 18
                        height: width
                        radius: width / 2
                        color: swatch.modelData
                        border.width: tools.review.penIndex === swatch.index ? 2 : 0
                        border.color: Style.text
                        Behavior on width { NumberAnimation { duration: 90 } }
                    }
                }
            }
        }

        AbstractButton {
            id: widthButton

            implicitWidth: 30
            implicitHeight: 30
            focusPolicy: Qt.NoFocus
            hoverEnabled: true
            onClicked: tools.review.thick = !tools.review.thick
            ToolTip.visible: hovered
            ToolTip.text: tools.review.thick ? qsTr("Thick pen") : qsTr("Thin pen")
            ToolTip.delay: 500

            background: Rectangle {
                radius: Style.smallRadius
                color: widthButton.hovered ? Style.hover : "transparent"
                Rectangle {
                    anchors.centerIn: parent
                    width: 18
                    height: tools.review.penWidth
                    radius: height / 2
                    color: tools.review.pen
                }
            }
        }

        Rectangle {
            Layout.preferredWidth: 26
            Layout.preferredHeight: 1
            Layout.alignment: Qt.AlignCenter
            color: Style.line
        }

        IconButton {
            iconName: "undo"
            tip: qsTr("Undo (Ctrl+Z)")
            enabled: { tools.review.store.rev; return !tools.review.busy && tools.review.store.canUndo(tools.review.viewKey) }
            onClicked: tools.review.store.undo(tools.review.viewKey)
        }
    }
}
