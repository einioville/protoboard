import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "Style.js" as Style

// What the reviewer says about the prototype on the stage: keep it or not, an overall
// note, and the numbered notes of the scenario shown.
ScrollView {
    id: panel

    required property Review review

    readonly property Store store: review.store
    readonly property var notes: {
        store.rev
        return store.notes(review.viewKey)
    }

    contentWidth: availableWidth
    clip: true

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
    onTypedInChanged: Qt.callLater(reveal)
    function reveal() {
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
        function onCursorRectangleChanged() { Qt.callLater(panel.reveal) }
        function onHeightChanged() { Qt.callLater(panel.reveal) }
    }
    Connections {
        target: panel.typedIn ? panel.typedIn.parent : null
        function onYChanged() { Qt.callLater(panel.reveal) }
    }

    ColumnLayout {
        id: column
        width: panel.availableWidth
        onHeightChanged: Qt.callLater(panel.reveal)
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

        Text {
            Layout.topMargin: 6
            text: qsTr("Notes · %1").arg(panel.review.scenario.label || panel.review.scenarioId)
            color: Style.dim
            font.pixelSize: Style.smallFont
            font.weight: Font.DemiBold
            font.capitalization: Font.AllUppercase
            font.letterSpacing: 0.6
        }

        Text {
            Layout.fillWidth: true
            visible: panel.notes.length === 0
            text: qsTr("Draw on the component or drop a pin, and a numbered note appears here. Click a note to see it on the component as it was then.")
            color: Style.faint
            font.pixelSize: Style.font
            wrapMode: Text.Wrap
        }

        Repeater {
            model: panel.notes

            NoteRow {
                required property var modelData
                Layout.fillWidth: true
                review: panel.review
                viewKey: panel.review.viewKey
                note: modelData
            }
        }

        Item { Layout.fillHeight: true }
    }
}
