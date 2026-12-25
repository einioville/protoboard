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
    readonly property Review review: Review { session: win.session; window: win; keysInPrototype: win.inPrototype }
    // The web page with the keyboard in it, null when none has it. It gets the window's keys only
    // while a field of its own has it.
    readonly property Item focusedPage: pageOf(activeFocusItem)
    readonly property bool typing: focusedPage !== null ? focusedPage.pageTyping
                                                        : activeFocusItem !== null && ("cursorPosition" in activeFocusItem)
    // A part of the prototype that is no text field but takes keys has the keyboard: a list with
    // type-ahead, a keypad.
    readonly property bool inPrototype: !typing && focusedPage === null && session.takesKeys(activeFocusItem)
    // Keys that would be typed are the window's only while nothing else could want them.
    readonly property bool plainKeys: !typing && !inPrototype
    readonly property size opening: session.windowSize(Qt.size(1600, 980))

    function pageOf(item) {
        while (item && !("pageTyping" in item))
            item = item.parent
        return item || null
    }

    width: opening.width
    height: opening.height
    minimumWidth: Math.min(1100, opening.width)
    minimumHeight: Math.min(700, opening.height)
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

    // The window stays until the reviewer says to end the review and it has written its answer
    // (Review.cancel()), which then ends the app. One closed while it writes its answer to a
    // submit has said so.
    onClosing: close => {
        if (win.review.finished || win.session.checking) {
            if (win.session.checking)
                win.review.cancel()
            return
        }
        close.accepted = false
        if (win.review.busy)
            win.review.cancel()
        else
            win.review.leaving = true
    }
    Connections {
        target: win.review
        // The prototype is done with for now, and with the keys.
        function onModeChanged() { if (win.review.mode !== "use" && !win.typing) keys.forceActiveFocus() }
        function onFinishedChanged() {
            if (win.visibility === Window.Windowed)
                win.session.keepWindowSize(Qt.size(win.width, win.height))
        }
    }
    // What had the keyboard is gone (a note's row, built anew): the window takes it, for Space.
    onActiveFocusItemChanged: if (active && (activeFocusItem === null || activeFocusItem === contentItem)) keys.forceActiveFocus()
    onActiveChanged: if (!active) review.panning = false

    Component.onCompleted: {
        review.stage = stages.primary
        if (session.checking)
            review.check()
    }

    Shortcut {
        sequences: [StandardKey.Undo]
        enabled: !win.typing && !win.review.busy
        onActivated: win.review.undo(false)
    }
    // Not StandardKey.Redo, which on some platforms is one of these two and on others the other.
    Shortcut {
        sequences: ["Ctrl+Shift+Z", "Ctrl+Y"]
        enabled: !win.typing && !win.review.busy
        onActivated: win.review.redo(false)
    }
    // ShortcutsHelp lists them all.
    Shortcut { sequence: "1"; enabled: win.plainKeys; onActivated: win.review.mode = "use" }
    Shortcut { sequence: "2"; enabled: win.plainKeys; onActivated: win.review.mode = "draw" }
    Shortcut { sequence: "3"; enabled: win.plainKeys; onActivated: win.review.mode = "pin" }
    Shortcut { sequence: "4"; enabled: win.plainKeys; onActivated: win.review.mode = "erase" }
    Shortcut { sequence: "PgDown"; enabled: !win.typing; onActivated: win.review.step(1) }
    Shortcut { sequence: "PgUp"; enabled: !win.typing; onActivated: win.review.step(-1) }
    Shortcut { sequence: "Ctrl+PgDown"; onActivated: win.review.stepScenario(1) }
    Shortcut { sequence: "Ctrl+PgUp"; onActivated: win.review.stepScenario(-1) }
    Shortcut { sequence: "K"; enabled: win.plainKeys; onActivated: win.review.toggleKeep() }
    Shortcut { sequence: "C"; enabled: win.plainKeys; onActivated: win.review.toggleCompare() }
    Shortcut { sequence: "Shift+PgDown"; enabled: !win.typing; onActivated: win.review.stepCompare(1) }
    Shortcut { sequence: "Shift+PgUp"; enabled: !win.typing; onActivated: win.review.stepCompare(-1) }
    Shortcut { sequence: "D"; enabled: win.plainKeys; onActivated: win.review.togglePanel() }
    Shortcut { sequence: "Ctrl+0"; onActivated: win.review.zoom = 0 }
    Shortcut { sequence: "Ctrl+1"; onActivated: win.review.zoom = 1 }
    Shortcut { sequences: ["Ctrl++", "Ctrl+="]; onActivated: win.zoomBy(1.25) }
    Shortcut { sequence: "Ctrl+-"; onActivated: win.zoomBy(0.8) }
    Shortcut { sequence: "?"; enabled: win.plainKeys; onActivated: help.open() }
    Shortcut { sequence: "F1"; onActivated: help.open() }
    Shortcut {
        sequence: "Esc"
        enabled: !help.visible && !win.review.leaving
        onActivated: {
            if (!win.plainKeys) {
                keys.forceActiveFocus()
            } else {
                win.review.hideNote()
                win.review.mode = "use"
            }
        }
    }

    function zoomBy(factor) { stages.primary.zoomBy(factor, stages.primary.width / 2, stages.primary.height / 2) }

    // Has the keyboard while nothing in it does, for a key that is held, which a Shortcut
    // cannot be.
    Item {
        id: keys
        focus: true
        anchors.fill: parent
        Keys.onPressed: event => {
            event.accepted = event.key === Qt.Key_Space
            if (event.accepted)
                win.review.panning = true
        }
        Keys.onReleased: event => {
            event.accepted = event.key === Qt.Key_Space
            if (event.accepted && !event.isAutoRepeat)
                win.review.panning = false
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

                    ScenarioBar {
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignTop
                        review: win.review
                    }
                    IconButton {
                        Layout.alignment: Qt.AlignTop
                        iconName: "compare"
                        tip: qsTr("Side by side (C)")
                        visible: win.review.canCompare
                        checkable: true
                        checked: win.review.comparing
                        onClicked: win.review.toggleCompare()
                    }
                    IconButton {
                        Layout.alignment: Qt.AlignTop
                        iconName: "fit"
                        tip: win.review.zoom === 0 ? qsTr("Show at 100 % (Ctrl+1). Ctrl and the wheel zoom.")
                                                   : qsTr("Fit to the window (Ctrl+0)")
                        checkable: true
                        checked: win.review.zoom !== 0
                        onClicked: win.review.zoom = win.review.zoom === 0 ? 1 : 0
                    }
                    IconButton {
                        Layout.alignment: Qt.AlignTop
                        iconName: "help"
                        tip: qsTr("Every key (?)")
                        onClicked: help.open()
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

                DataPanel {
                    Layout.fillWidth: true
                    visible: win.review.panelOpen
                    room: win.height * 0.4
                    review: win.review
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
                Layout.preferredWidth: 440
                Layout.fillHeight: true
                review: win.review
            }
        }
    }

    ShortcutsHelp { id: help }
    EndDialog { review: win.review }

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
}
