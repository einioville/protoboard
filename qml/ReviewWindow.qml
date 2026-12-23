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
    readonly property Review review: Review { session: win.session; window: win }
    // Into a field, unless it is in a prototype no longer on show, which leaves it the keyboard.
    readonly property bool typing: activeFocusItem !== null && activeFocusItem.visible && ("cursorPosition" in activeFocusItem)
    // Whether the keys are the review's: letters and arrows choose in a prototype's open list.
    readonly property bool free: !typing && !review.busy && !(review.mode === "use" && session.choosing)

    // A check has nothing but the prototype in it (Stage.bare): one that is the app's whole
    // window gets a window of its size.
    readonly property size bare: {
        const size = review.canvasSize(review.protoId)
        return review.canvas.window ? size : Qt.size(Math.max(size.width, 1600), Math.max(size.height, 980))
    }

    width: session.checking ? bare.width : 1600
    height: session.checking ? bare.height : 980
    minimumWidth: session.checking ? 0 : 1100
    minimumHeight: session.checking ? 0 : 700
    visible: true
    color: Style.window
    title: qsTr("protoboard · %1 · round %2").arg(review.round.title || "").arg(review.round.round || 1)

    // No palette here, or the prototypes' controls would have it: they inherit the window's,
    // and their popups take nothing nearer. The review's own parts set the colours they need.

    // The window stays until the review has written its answer (Review.cancel()), which
    // then ends the app.
    onClosing: close => {
        if (win.review.finished || win.session.checking) {
            if (win.session.checking)
                win.review.cancel()
            return
        }
        close.accepted = false
        win.review.cancel()
    }

    Component.onCompleted: {
        review.stage = stages.primary
        session.hostOwnPopups(ui, popups, popups.Overlay.overlay, other.Overlay.overlay)
        if (session.checking)
            review.check()
    }

    Shortcut {
        sequences: [StandardKey.Undo]
        enabled: !win.typing
        onActivated: win.review.undo()
    }
    Shortcut { sequence: "1"; enabled: win.free; onActivated: win.review.mode = "use" }
    Shortcut { sequence: "2"; enabled: win.free; onActivated: win.review.mode = "draw" }
    Shortcut { sequence: "3"; enabled: win.free; onActivated: win.review.mode = "pin" }
    Shortcut { sequence: "4"; enabled: win.free; onActivated: win.review.mode = "erase" }
    Shortcut { sequence: "PgDown"; enabled: win.free; onActivated: win.review.step(1) }
    Shortcut { sequence: "PgUp"; enabled: win.free; onActivated: win.review.step(-1) }
    Shortcut { sequence: "Ctrl+PgDown"; onActivated: win.review.stepScenario(1) }
    Shortcut { sequence: "Ctrl+PgUp"; onActivated: win.review.stepScenario(-1) }
    Shortcut { sequence: "K"; enabled: win.free; onActivated: win.review.toggleKeep() }
    Shortcut { sequence: "C"; enabled: win.free; onActivated: win.review.toggleCompare() }
    Shortcut { sequence: "Shift+PgDown"; enabled: win.free; onActivated: win.review.stepCompare(1) }
    Shortcut { sequence: "Shift+PgUp"; enabled: win.free; onActivated: win.review.stepCompare(-1) }
    Shortcut { sequence: "D"; enabled: win.free; onActivated: win.review.toggleData() }
    Shortcut {
        sequence: "Esc"
        enabled: !win.review.busy
        onActivated: {
            // Not forceActiveFocus() on the content item: up to Qt 6.8 that is a focus scope,
            // and gives the keyboard right back to the field.
            if (win.session.escapePopup())
                return
            if (win.typing)
                win.activeFocusItem.focus = false
            else
                win.review.stepBack()
        }
    }

    // All of the review but its open popups. Not anchored: Popups moves it for a moment to have Qt
    // place them.
    Item {
        id: ui
        width: win.contentItem.width
        height: win.contentItem.height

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
                    visible: !win.session.checking

                    ScenarioBar {
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignTop
                        review: win.review
                    }
                    IconButton {
                        Layout.alignment: Qt.AlignTop
                        iconName: "compare"
                        tip: qsTr("Side by side (C)")
                        checkable: true
                        checked: win.review.comparing
                        onClicked: win.review.toggleCompare()
                    }
                    IconButton {
                        Layout.alignment: Qt.AlignTop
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
                        visible: !win.session.checking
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

                // What went wrong that the reviewer should know, until dismissed.
                Rectangle {
                    readonly property string message: win.review.problem
                        || (win.review.store.saveError ? qsTr("The draft could not be saved (%1); closing the window may lose notes.").arg(win.review.store.saveError) : "")
                    Layout.fillWidth: true
                    Layout.margins: 14
                    Layout.topMargin: 0
                    visible: message.length > 0
                    implicitHeight: problemText.implicitHeight + 20
                    radius: Style.smallRadius
                    color: Style.raised
                    border.color: Style.danger

                    Text {
                        id: problemText
                        anchors.left: parent.left
                        anchors.right: dismiss.left
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.leftMargin: 12
                        text: parent.message
                        color: Style.danger
                        font.pixelSize: Style.font
                        wrapMode: Text.Wrap
                    }
                    IconButton {
                        id: dismiss
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        implicitWidth: 30
                        implicitHeight: 30
                        visible: win.review.problem.length > 0
                        iconName: "close"
                        tip: qsTr("Dismiss")
                        onClicked: win.review.problem = ""
                    }
                }
            }

            ReviewSheet {
                visible: !win.session.checking
                Layout.preferredWidth: 440
                Layout.fillHeight: true
                review: win.review
            }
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

    // Never shown: for the overlay it has (Popups).
    Window {
        visible: false
        Item { id: other }
    }

    // The review's own open popups, over all.
    Item {
        anchors.fill: parent
        z: 1
        Item {
            id: popups
            readonly property bool live: true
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
