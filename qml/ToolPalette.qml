import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "Style.js" as Style

// The drawing tools, in a column down the stage's edge: use / draw / pin / erase / pick, the
// pens, the pen width, undo and redo.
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
                { mode: "erase", tip: qsTr("Erase from the note on show (4)") },
                { mode: "pick", tip: qsTr("Pick an element of it, or drag over several (5)") }
            ]

            IconButton {
                required property var modelData
                iconName: modelData.mode
                // Dim while there is nothing it could erase from; the stage then says why.
                iconColor: checked ? Style.window
                         : modelData.mode === "erase" && !tools.review.store.shown ? Style.off : Style.text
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

                Layout.alignment: Qt.AlignHCenter
                implicitWidth: 30
                implicitHeight: 30
                focusPolicy: Qt.NoFocus
                hoverEnabled: true
                Accessible.name: [qsTr("Red pen"), qsTr("Amber pen"), qsTr("Blue pen"), qsTr("White pen")][index]
                Tip {
                    visible: swatch.hovered
                    text: swatch.Accessible.name
                }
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

            Layout.alignment: Qt.AlignHCenter
            implicitWidth: 30
            implicitHeight: 30
            focusPolicy: Qt.NoFocus
            hoverEnabled: true
            onClicked: tools.review.thick = !tools.review.thick
            Accessible.name: tools.review.thick ? qsTr("Thick pen") : qsTr("Thin pen")
            Tip {
                visible: widthButton.hovered
                text: widthButton.Accessible.name
            }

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
            tip: qsTr("Undo the last change to the notes (Ctrl+Z)")
            enabled: !tools.review.busy && tools.review.store.canUndo
            onClicked: tools.review.undo(false)
        }
        IconButton {
            iconName: "redo"
            tip: qsTr("Redo it (Ctrl+Shift+Z)")
            enabled: !tools.review.busy && tools.review.store.canRedo
            onClicked: tools.review.redo(false)
        }
    }
}
