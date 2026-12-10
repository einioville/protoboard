import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "Style.js" as Style

// The review window: the stage on the left with its tools down its edge, and one sheet
// on the right for everything said about the round. A closed window counts as a
// cancelled review. Started for a check (`session.checking`), it renders every
// prototype in every scenario by itself and exits.
ApplicationWindow {
    id: win

    required property var session
    readonly property Review review: Review { session: win.session }
    readonly property bool typing: activeFocusItem !== null && ("cursorPosition" in activeFocusItem)

    width: 1600
    height: 980
    minimumWidth: 1100
    minimumHeight: 700
    visible: true
    color: Style.window
    title: qsTr("protoboard · %1 · round %2").arg(review.round.title || "").arg(review.round.round || 1)

    palette {
        window: Style.window
        windowText: Style.text
        base: Style.raised
        text: Style.text
        button: Style.raised
        buttonText: Style.text
        highlight: Style.accent
        highlightedText: Style.window
        toolTipBase: Style.raised
        toolTipText: Style.text
        placeholderText: Style.faint
        mid: Style.line
        dark: Style.faint
        light: Style.hover
    }

    onClosing: review.cancel()

    Component.onCompleted: {
        review.stage = stages.primary
        if (session.checking)
            review.check()
    }

    Shortcut {
        sequences: [StandardKey.Undo]
        enabled: !win.typing
        onActivated: win.review.store.undo(win.review.viewKey)
    }
    Shortcut { sequence: "1"; enabled: !win.typing; onActivated: win.review.mode = "use" }
    Shortcut { sequence: "2"; enabled: !win.typing; onActivated: win.review.mode = "draw" }
    Shortcut { sequence: "3"; enabled: !win.typing; onActivated: win.review.mode = "pin" }
    Shortcut { sequence: "4"; enabled: !win.typing; onActivated: win.review.mode = "erase" }
    Shortcut { sequence: "PgDown"; enabled: !win.typing; onActivated: win.review.step(1) }
    Shortcut { sequence: "PgUp"; enabled: !win.typing; onActivated: win.review.step(-1) }
    Shortcut {
        sequence: "Esc"
        onActivated: win.typing ? win.contentItem.forceActiveFocus() : win.review.mode = "use"
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            RowLayout {
                Layout.fillWidth: true
                Layout.margins: 14
                spacing: 10

                ScenarioBar { review: win.review }
                Item { Layout.fillWidth: true }
                IconButton {
                    iconName: "compare"
                    tip: qsTr("Side by side")
                    checkable: true
                    checked: win.review.comparing
                    onClicked: win.review.toggleCompare()
                }
                IconButton {
                    iconName: "fit"
                    tip: win.review.fit ? qsTr("Show at 100 %") : qsTr("Fit to the window")
                    checkable: true
                    checked: !win.review.fit
                    onClicked: win.review.fit = !win.review.fit
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 1

                ToolPalette {
                    Layout.alignment: Qt.AlignTop
                    Layout.leftMargin: 14
                    Layout.topMargin: 4
                    review: win.review
                }
                StageArea {
                    id: stages
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    review: win.review
                }
            }
        }

        ReviewSheet {
            Layout.preferredWidth: 440
            Layout.fillHeight: true
            review: win.review
        }
    }

    Popup {
        anchors.centerIn: Overlay.overlay
        visible: win.review.busyText.length > 0
        modal: true
        closePolicy: Popup.NoPolicy
        padding: 20
        background: Rectangle {
            radius: Style.radius
            color: Style.raised
            border.color: Style.line
        }
        contentItem: Text {
            text: win.review.busyText
            color: Style.text
            font.pixelSize: Style.font
        }
    }

    Rectangle {
        anchors.fill: parent
        visible: win.session.error.length > 0
        color: Style.window
        Text {
            anchors.centerIn: parent
            width: parent.width * 0.6
            text: qsTr("This round could not be opened.\n\n%1").arg(win.session.error)
            color: Style.danger
            font.pixelSize: Style.titleFont
            wrapMode: Text.Wrap
        }
    }
}
