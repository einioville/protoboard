import QtQuick
import QtQuick.Controls.Basic
import "Style.js" as Style

// A chip after the scenarios that opens what the scenario on show feeds the host's data
// sources: each source with its kind, where its data comes from and what it holds. Red
// when some of that data could not be read or applied. Hidden when the scenario feeds
// none.
AbstractButton {
    id: button

    required property Review review
    readonly property var entries: {
        review.session.sourcesRev
        return review.session.sources(review.scenarioId)
    }
    readonly property int errorCount: entries.filter(e => e.error.length > 0).length

    visible: entries.length > 0
    implicitHeight: 30
    implicitWidth: label.implicitWidth + 24
    hoverEnabled: true
    focusPolicy: Qt.NoFocus
    onClicked: review.toggleData()
    onVisibleChanged: if (!visible) review.dataOpen = false

    Accessible.name: label.text
    Tip {
        visible: button.hovered && !popup.opened
        text: qsTr("The data this scenario feeds the app (D)")
    }

    background: Rectangle {
        radius: height / 2
        color: popup.opened || button.hovered ? Style.hover : "transparent"
        border.color: button.errorCount > 0 ? Style.danger : Style.line
    }
    contentItem: Item {
        Text {
            id: label
            anchors.verticalCenter: parent.verticalCenter
            x: 12
            text: button.errorCount > 0
                  ? qsTr("Data · %1 of %2 bad").arg(button.errorCount).arg(button.entries.length)
                  : qsTr("Data · %1").arg(button.entries.length)
            color: button.errorCount > 0 ? Style.danger : Style.dim
            font.pixelSize: Style.font
        }
    }

    Popup {
        id: popup

        visible: button.review.dataOpen && button.visible
        // The chip itself closes it too, so a press on it is not one outside. Not on Esc here:
        // a popup that closes on Esc turns the window's shortcuts off, Esc's (Review.stepBack())
        // and D among them.
        closePolicy: Popup.CloseOnPressOutsideParent
        onAboutToHide: button.review.dataOpen = false

        // For Popups, as in Tip.
        readonly property point wanted: Qt.point(0, button.height + 6)
        width: 480
        // Within the window, scrolling when the sources and their errors do not fit.
        height: Math.min(implicitHeight, button.Window.height - 140)
        padding: 16
        background: Rectangle {
            radius: Style.radius
            color: Style.raised
            border.color: Style.line
        }
        contentItem: ScrollView {
            id: scroll
            clip: true
            contentWidth: availableWidth
            // The scroll bars'.
            palette { mid: Style.line; dark: Style.faint }

            Column {
                width: scroll.availableWidth
                spacing: 14

                Repeater {
                    model: button.entries

                    Column {
                        id: entry

                        required property var modelData

                        width: scroll.availableWidth
                        spacing: 4

                        Row {
                            spacing: 8
                            Text {
                                anchors.verticalCenter: parent.verticalCenter
                                text: entry.modelData.name
                                color: Style.text
                                font.pixelSize: Style.font
                                font.weight: Font.DemiBold
                            }
                            Tag {
                                anchors.verticalCenter: parent.verticalCenter
                                visible: entry.modelData.kind.length > 0
                                text: entry.modelData.kind
                            }
                            Tag {
                                anchors.verticalCenter: parent.verticalCenter
                                visible: entry.modelData.pulled
                                text: qsTr("pulled")
                            }
                        }
                        Text {
                            width: parent.width
                            visible: text.length > 0
                            text: entry.modelData.origin
                            color: Style.faint
                            font.pixelSize: Style.smallFont
                            elide: Text.ElideRight
                        }
                        Text {
                            width: parent.width
                            visible: text.length > 0
                            text: entry.modelData.summary
                            color: Style.dim
                            font.pixelSize: Style.smallFont
                            wrapMode: Text.Wrap
                        }
                        Text {
                            width: parent.width
                            visible: text.length > 0
                            // The diagnostic without the scenario and source it is already under.
                            text: entry.modelData.error.replace(/^scenario ".*?" source ".*?" /, "")
                            color: Style.danger
                            font.pixelSize: Style.smallFont
                            font.family: "monospace"
                            wrapMode: Text.Wrap
                        }
                    }
                }
            }
        }
    }
}
