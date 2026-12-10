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
    readonly property bool kept: {
        store.rev
        return store.proto(review.protoId).selected
    }

    contentWidth: availableWidth
    clip: true

    ColumnLayout {
        width: panel.availableWidth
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
            onTextChanged: if (activeFocus) panel.store.setProtoNote(panel.review.protoId, text)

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
            text: qsTr("Draw on the component or drop a pin, and a numbered note appears here.")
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
