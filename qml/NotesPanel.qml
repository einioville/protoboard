import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "Style.js" as Style

// What the reviewer says about the prototype on the stage: keep it or not, an overall
// note, and its numbered notes, all of them, by scenario. A click on a scenario's title goes
// to it, and one on a note opens the note there.
ScrollView {
    id: panel

    required property Review review

    readonly property Store store: review.store

    // Scrolls so that `item`, a row of the list, is in sight.
    function reveal(item) {
        const flick = panel.contentItem
        const top = item.mapToItem(flick.contentItem, 0, 0).y
        const most = Math.max(0, flick.contentHeight - flick.height)
        if (top < flick.contentY)
            flick.contentY = Math.max(0, top - 30)
        else if (top + item.height > flick.contentY + flick.height)
            flick.contentY = Math.min(most, top + item.height - flick.height + 12)
    }

    contentWidth: availableWidth
    clip: true

    // A new row is laid out with the next frame.
    Timer {
        id: revealing
        property Item row
        interval: 50
        onTriggered: if (row) panel.reveal(row)
    }

    // The field being typed in stays in view, whichever way it got the keyboard: a new note's
    // is below the others, and is in its place only once the rows are laid out.
    readonly property Item typedIn: {
        const field = Window.activeFocusItem
        for (let item = field; item; item = item.parent) {
            if (item === column)
                return "cursorRectangle" in field ? field : null
        }
        return null
    }
    onTypedInChanged: Qt.callLater(revealTyped)
    function revealTyped() {
        if (!typedIn)
            return
        const view = contentItem
        let top = typedIn.mapToItem(column, 0, 0).y
        let height = typedIn.height
        if (height > view.height) {
            top += typedIn.cursorRectangle.y
            height = typedIn.cursorRectangle.height
        }
        const y = Math.max(top + height - view.height, Math.min(top, view.contentY))
        view.contentY = Math.max(0, Math.min(y, column.height - view.height))
    }
    Connections {
        target: panel.typedIn
        function onCursorRectangleChanged() { Qt.callLater(panel.revealTyped) }
        function onHeightChanged() { Qt.callLater(panel.revealTyped) }
    }
    Connections {
        target: panel.typedIn ? panel.typedIn.parent : null
        function onYChanged() { Qt.callLater(panel.revealTyped) }
    }

    ColumnLayout {
        id: column
        width: panel.availableWidth
        onHeightChanged: Qt.callLater(panel.revealTyped)
        spacing: Style.gap

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 4

            RowLayout {
                Layout.fillWidth: true
                Text {
                    Layout.fillWidth: true
                    text: panel.review.proto.label || panel.review.protoId
                    color: Style.text
                    font.pixelSize: Style.titleFont
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                }
                Tag {
                    visible: !!panel.review.proto.baseline
                    text: qsTr("current")
                }
            }
            Text {
                Layout.fillWidth: true
                visible: text.length > 0
                text: panel.review.proto.summary || ""
                color: Style.dim
                font.pixelSize: Style.font
                wrapMode: Text.Wrap
                lineHeight: 1.15
            }
        }

        KeepToggle {
            Layout.fillWidth: true
            review: panel.review
            protoId: panel.review.protoId
        }

        Text {
            text: qsTr("Overall")
            color: Style.dim
            font.pixelSize: Style.smallFont
            font.weight: Font.DemiBold
            font.capitalization: Font.AllUppercase
            font.letterSpacing: 0.6
        }
        NoteField {
            id: overall
            Layout.fillWidth: true
            Layout.minimumHeight: 64
            placeholderText: qsTr("What do you think of this one as a whole?")
            onTextChanged: panel.store.setProtoNote(panel.review.protoId, text)

            function reload() { text = panel.store.proto(panel.review.protoId).note }
            Connections {
                target: panel.review
                function onProtoIdChanged() { overall.reload() }
            }
            Connections {
                target: panel.store
                function onRestored() { overall.reload() }
            }
            Component.onCompleted: reload()
        }

        // Every scenario of the round, those without notes hidden but for the one on show: the
        // list then never changes with the scenario, so a click into another one's note goes
        // to that scenario without its field being built anew under the cursor.
        Repeater {
            model: panel.review.states

            ColumnLayout {
                id: group

                required property var modelData
                readonly property string viewKey: panel.store.key(panel.review.protoId, modelData.id)
                readonly property bool current: panel.review.scenarioId === modelData.id
                readonly property var notes: {
                    panel.store.rev
                    return panel.store.notes(viewKey)
                }

                Layout.fillWidth: true
                Layout.topMargin: 6
                visible: current || notes.length > 0
                spacing: Style.gap

                AbstractButton {
                    id: title
                    implicitHeight: 20
                    hoverEnabled: true
                    focusPolicy: Qt.NoFocus
                    enabled: !group.current
                    onClicked: panel.review.show(panel.review.protoId, group.modelData.id)
                    Tip {
                        visible: title.hovered
                        text: qsTr("Show this scenario")
                    }

                    contentItem: Text {
                        text: qsTr("Notes · %1").arg(group.modelData.label || group.modelData.id)
                        color: group.current || title.hovered ? Style.text : Style.dim
                        font.pixelSize: Style.smallFont
                        font.weight: Font.DemiBold
                        font.capitalization: Font.AllUppercase
                        font.letterSpacing: 0.6
                        verticalAlignment: Text.AlignVCenter
                    }
                }

                Text {
                    Layout.fillWidth: true
                    visible: group.notes.length === 0
                    text: qsTr("Draw on the component, drop a pin or pick an element, and a numbered note appears here. Click a note to see it on the component as it was then.")
                    color: Style.faint
                    font.pixelSize: Style.font
                    wrapMode: Text.Wrap
                }

                Repeater {
                    model: group.notes

                    NoteRow {
                        id: noteRow
                        required property var modelData
                        Layout.fillWidth: true
                        review: panel.review
                        viewKey: group.viewKey
                        note: modelData
                        onEntered: {
                            revealing.row = noteRow
                            revealing.restart()
                        }
                    }
                }
            }
        }

        Item { Layout.fillHeight: true }
    }
}
