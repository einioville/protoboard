import QtQuick
import QtQuick.Controls.Basic
import "Style.js" as Style

// A colour as "#rrggbb" (or "#aarrggbb"): its text, and a swatch that opens a picker, a
// square of saturation and value for the hue of the bar under it. Qt's own colour dialog is
// in a module a host may not ship.
Row {
    id: input

    property string name
    property string value
    signal picked(string text)

    // The picker's own hue, saturation and value: a grey has no hue to read back.
    property real h: 0
    property real s: 0
    property real v: 0

    function valid(text) { return /^#([0-9a-f]{6}|[0-9a-f]{8})$/i.test(text) }
    function read() {
        const c = Qt.color(value)
        if (c.hsvHue >= 0)
            h = c.hsvHue
        s = c.hsvSaturation
        v = c.hsvValue
    }
    function pick() {
        // The alpha of "#aarrggbb" stays as it is.
        const alpha = value.length === 9 ? value.slice(1, 3) : ""
        picked("#" + alpha + Qt.hsva(h, s, v, 1).toString().slice(-6))
    }

    spacing: 6

    AbstractButton {
        id: swatch
        implicitWidth: 30
        implicitHeight: 30
        focusPolicy: Qt.TabFocus
        hoverEnabled: true
        Accessible.name: qsTr("Pick %1").arg(input.name)
        onClicked: {
            input.read()
            popup.opened ? popup.close() : popup.open()
        }
        background: Rectangle {
            radius: Style.smallRadius
            color: input.valid(input.value) ? input.value : "transparent"
            border.color: swatch.visualFocus || swatch.hovered ? Style.text : Style.faint
        }

        Popup {
            id: popup
            // For Popups, as in Tip.
            readonly property point wanted: Qt.point(0, -implicitHeight - 6)
            padding: 12
            closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent
            background: Rectangle {
                radius: Style.radius
                color: Style.raised
                border.color: Style.faint
            }
            contentItem: Column {
                spacing: 10

                Rectangle {
                    id: square
                    width: 200
                    height: 130
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0; color: "white" }
                        GradientStop { position: 1; color: Qt.hsva(input.h, 1, 1, 1) }
                    }
                    Rectangle {
                        anchors.fill: parent
                        gradient: Gradient {
                            GradientStop { position: 0; color: "transparent" }
                            GradientStop { position: 1; color: "black" }
                        }
                    }
                    Rectangle {
                        x: input.s * parent.width - 6
                        y: (1 - input.v) * parent.height - 6
                        width: 12
                        height: 12
                        radius: 6
                        color: "transparent"
                        border.color: input.v > 0.6 && input.s < 0.6 ? "black" : "white"
                        border.width: 2
                    }
                    MouseArea {
                        function at(mouse) {
                            input.s = Math.max(0, Math.min(1, mouse.x / width))
                            input.v = 1 - Math.max(0, Math.min(1, mouse.y / height))
                            input.pick()
                        }
                        anchors.fill: parent
                        preventStealing: true
                        onPressed: mouse => at(mouse)
                        onPositionChanged: mouse => at(mouse)
                    }
                }
                Rectangle {
                    width: 200
                    height: 14
                    radius: 7
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0; color: "#ff0000" }
                        GradientStop { position: 1 / 6; color: "#ffff00" }
                        GradientStop { position: 2 / 6; color: "#00ff00" }
                        GradientStop { position: 3 / 6; color: "#00ffff" }
                        GradientStop { position: 4 / 6; color: "#0000ff" }
                        GradientStop { position: 5 / 6; color: "#ff00ff" }
                        GradientStop { position: 1; color: "#ff0000" }
                    }
                    Rectangle {
                        x: input.h * (parent.width - width)
                        anchors.verticalCenter: parent.verticalCenter
                        width: 8
                        height: 20
                        radius: 4
                        color: "white"
                        border.color: Style.window
                    }
                    MouseArea {
                        function at(mouse) {
                            input.h = Math.max(0, Math.min(1, mouse.x / width))
                            input.pick()
                        }
                        anchors.fill: parent
                        anchors.margins: -4
                        preventStealing: true
                        onPressed: mouse => at(mouse)
                        onPositionChanged: mouse => at(mouse)
                    }
                }
            }
        }
    }
    ValueInput {
        id: code
        width: input.width - swatch.width - input.spacing
        bad: !input.valid(code.text)
        Accessible.name: input.name
        onTextEdited: if (input.valid(code.text)) input.picked(code.text)
        onActiveFocusChanged: if (!activeFocus) code.text = input.value
        Component.onCompleted: code.text = input.value

        Connections {
            target: input
            function onValueChanged() { if (!code.activeFocus || popup.opened) code.text = input.value }
        }
    }
}
