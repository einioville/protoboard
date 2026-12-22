import QtQuick
import QtQuick.Controls.Basic

// A device's row with what opens from it: a menu, a drop-down list and a modal dialog. A
// scenario's `shows` has one of them open from the start.
Rectangle {
    id: card

    property string shows: ""

    function open(name) {
        menu.close()
        mode.popup.close()
        confirm.close()
        const popup = { menu: menu, list: mode.popup, dialog: confirm }[name]
        if (popup)
            popup.open()
    }

    color: "#f2f3f5"
    onShowsChanged: open(shows)

    Label {
        x: 20
        y: 26
        text: qsTr("Living room heater")
        font.pixelSize: 18
    }
    ComboBox {
        id: mode
        anchors.right: more.left
        anchors.rightMargin: 8
        y: 18
        width: 120
        model: [qsTr("Comfort"), qsTr("Eco"), qsTr("Off")]
    }
    Button {
        id: more
        anchors.right: parent.right
        anchors.rightMargin: 20
        y: 18
        width: 40
        text: "⋯"
        onClicked: menu.open()

        Menu {
            id: menu
            x: more.width - width
            y: more.height + 4
            MenuItem { text: qsTr("Rename") }
            MenuItem { text: qsTr("Schedule") }
            MenuItem {
                text: qsTr("Remove…")
                onTriggered: confirm.open()
            }
        }
    }
    Dialog {
        id: confirm
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: 300
        title: qsTr("Remove the heater?")
        modal: true
        standardButtons: Dialog.Ok | Dialog.Cancel
        contentItem: Label {
            text: qsTr("Living room heater. Its schedule goes with it.")
            wrapMode: Text.Wrap
        }
    }
}
