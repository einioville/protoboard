import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "Style.js" as Style

// The data of the scenario on show, under the stage: its `properties`, the fields of its record
// sources, and what its other sources hold. For one of the round's it is there to read, with a
// way to try other values, which goes to the reviewer's own scenario. There each value can be
// changed, for every prototype at once; it can start again from any of the round's; and data
// worth another look can be saved, for the agent to make a scenario of in the next round.
Rectangle {
    id: panel

    required property Review review
    // The most it may take of the stage's height.
    property real room: 300

    // What the scenario gives, which stays as it is while values change, so that no field is
    // rebuilt while it is used.
    readonly property var properties: review.base.properties || {}
    readonly property var entries: review.base.id === undefined ? [] : review.session.sources(review.base.id)
    readonly property bool mine: review.isCustom

    implicitHeight: Math.min(room, column.implicitHeight + 24)
    color: Style.panel
    // The scroll bars'.
    palette { mid: Style.line; dark: Style.faint }

    Rectangle { width: parent.width; height: 1; color: Style.line }

    ScrollView {
        id: scroll
        anchors.fill: parent
        anchors.margins: 12
        anchors.leftMargin: 16
        contentWidth: availableWidth
        clip: true

        ColumnLayout {
            id: column
            width: scroll.availableWidth
            spacing: 12

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Text {
                    text: panel.mine ? qsTr("Your own data, starting from") : qsTr("The data of %1").arg(panel.review.scenario.label || panel.review.scenarioId)
                    color: Style.text
                    font.pixelSize: Style.font
                    font.weight: Font.DemiBold
                }
                // The round's scenarios: the values are the chosen one's, but for those changed.
                Flow {
                    Layout.fillWidth: true
                    spacing: 4

                    Repeater {
                        model: panel.mine ? panel.review.scenarios : []

                        AbstractButton {
                            id: start

                            required property var modelData
                            readonly property bool chosen: panel.review.custom.from === modelData.id

                            implicitHeight: 26
                            implicitWidth: startText.implicitWidth + 20
                            hoverEnabled: true
                            focusPolicy: Qt.NoFocus
                            Tip {
                                visible: start.hovered
                                text: qsTr("Take the values of %1; those you changed stay").arg(startText.text)
                            }
                            onClicked: {
                                panel.review.startFrom(modelData.id)
                                panel.refreshed()
                            }
                            background: Rectangle {
                                radius: Style.smallRadius
                                color: start.chosen ? Style.hover : start.hovered ? Style.raised : "transparent"
                                border.color: start.chosen ? Style.accent : Style.line
                            }
                            contentItem: Text {
                                id: startText
                                text: start.modelData.label || start.modelData.id
                                color: start.chosen ? Style.text : Style.dim
                                font.pixelSize: Style.smallFont
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                        }
                    }
                }
                ActionButton {
                    visible: !panel.mine && panel.review.canCustomise
                    implicitHeight: 30
                    text: qsTr("Try other values")
                    onClicked: panel.review.customiseFrom(panel.review.scenarioId)
                }
                ActionButton {
                    visible: panel.mine && panel.review.adjustedCount > 0
                    implicitHeight: 30
                    text: qsTr("Reset")
                    onClicked: {
                        panel.review.resetCustom()
                        panel.refreshed()
                    }
                }
                ActionButton {
                    visible: panel.mine && panel.review.adjustedCount > 0 && !naming.visible
                    implicitHeight: 30
                    text: qsTr("Save for the next round")
                    onClicked: {
                        naming.visible = true
                        naming.forceActiveFocus()
                    }
                }
                TextField {
                    id: naming

                    function done() {
                        visible = false
                        text = ""
                    }
                    visible: false
                    Layout.preferredWidth: 230
                    implicitHeight: 30
                    topPadding: 0
                    bottomPadding: 0
                    placeholderText: qsTr("Its name, then Enter")
                    placeholderTextColor: Style.faint
                    color: Style.text
                    font.pixelSize: Style.font
                    maximumLength: 60
                    background: Rectangle {
                        radius: Style.smallRadius
                        color: Style.raised
                        border.color: naming.activeFocus ? Style.accent : Style.line
                    }
                    onAccepted: {
                        if (text.trim().length === 0 || panel.review.adjustedCount === 0)
                            return
                        panel.review.saveScenario(text.trim())
                        done()
                    }
                    onActiveFocusChanged: if (!activeFocus && text.trim().length === 0) done()
                }
                IconButton {
                    implicitWidth: 30
                    implicitHeight: 30
                    iconName: "down"
                    tip: qsTr("Fold the data away (D)")
                    onClicked: panel.review.togglePanel()
                }
            }

            Flow {
                Layout.fillWidth: true
                visible: panel.mine && panel.review.store.scenarios.length > 0
                spacing: 6

                Text {
                    height: 26
                    text: qsTr("For the next round:")
                    color: Style.dim
                    font.pixelSize: Style.smallFont
                    verticalAlignment: Text.AlignVCenter
                }
                Repeater {
                    model: panel.review.store.scenarios

                    Row {
                        id: saved
                        required property var modelData
                        required property int index
                        spacing: 0

                        AbstractButton {
                            id: again
                            implicitHeight: 26
                            implicitWidth: name.implicitWidth + 20
                            hoverEnabled: true
                            focusPolicy: Qt.NoFocus
                            Tip {
                                visible: again.hovered
                                text: qsTr("Show this data again")
                            }
                            onClicked: {
                                panel.review.showSaved(saved.modelData)
                                panel.refreshed()
                            }
                            background: Rectangle {
                                radius: height / 2
                                color: again.hovered ? Style.hover : Style.raised
                                border.color: Style.line
                            }
                            contentItem: Text {
                                id: name
                                text: saved.modelData.label
                                color: Style.text
                                font.pixelSize: Style.smallFont
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                        }
                        IconButton {
                            implicitWidth: 26
                            implicitHeight: 26
                            iconName: "close"
                            iconColor: hovered ? Style.danger : Style.faint
                            tip: qsTr("Do not send it")
                            onClicked: panel.review.store.removeScenario(saved.index)
                        }
                    }
                }
            }

            Flow {
                Layout.fillWidth: true
                visible: propertyFields.count > 0
                spacing: 16

                Repeater {
                    id: propertyFields
                    model: Object.keys(panel.properties)

                    DataField {
                        required property string modelData
                        review: panel.review
                        owner: panel
                        name: modelData
                        own: panel.properties[modelData]
                    }
                }
            }

            Repeater {
                model: panel.entries

                ColumnLayout {
                    id: entry

                    required property var modelData
                    required property int index
                    // What the source holds now, with the reviewer's values.
                    readonly property var now: {
                        panel.review.session.sourcesRev
                        return panel.review.session.sources(panel.review.scenarioId)[index] || modelData
                    }

                    Layout.fillWidth: true
                    spacing: 6

                    RowLayout {
                        spacing: 8
                        Text {
                            text: entry.modelData.name
                            color: Style.text
                            font.pixelSize: Style.font
                            font.weight: Font.DemiBold
                        }
                        Tag { visible: text.length > 0; text: entry.modelData.kind }
                        Tag { visible: entry.modelData.pulled; text: qsTr("pulled") }
                        Text {
                            text: entry.modelData.origin
                            color: Style.faint
                            font.pixelSize: Style.smallFont
                        }
                    }
                    Flow {
                        Layout.fillWidth: true
                        visible: entry.modelData.fields.length > 0
                        spacing: 16

                        Repeater {
                            model: entry.modelData.fields

                            DataField {
                                required property var modelData
                                review: panel.review
                                owner: panel
                                source: entry.modelData.name
                                name: modelData.name
                                own: modelData.value
                            }
                        }
                    }
                    Text {
                        Layout.fillWidth: true
                        visible: entry.modelData.fields.length === 0 && text.length > 0
                        text: entry.now.summary
                        color: Style.dim
                        font.pixelSize: Style.smallFont
                        wrapMode: Text.Wrap
                    }
                    Text {
                        Layout.fillWidth: true
                        visible: text.length > 0
                        // The diagnostic without the scenario and source it is already under.
                        text: entry.now.error.replace(/^scenario ".*?" source ".*?" /, "")
                        color: Style.danger
                        font.pixelSize: Style.smallFont
                        font.family: "monospace"
                        wrapMode: Text.Wrap
                    }
                }
            }
        }
    }

    // Values changed from outside the fields: one with the keyboard shows them too.
    signal refreshed()
}
