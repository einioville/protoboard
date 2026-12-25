import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "Style.js" as Style

// What became of each note of the round before, as the agent answered it: a tick where it was
// taken up, with the prototypes to see it in, a dash where the agent says why not, and a
// question mark on a note it left out. The title folds the list away.
ColumnLayout {
    id: panel

    required property Review review
    // Whether it starts unfolded, until the reviewer says otherwise.
    property bool roomy: true
    property bool toggled: false
    readonly property bool open: toggled !== roomy

    readonly property var answers: review.session.answers
    readonly property int unanswered: answers.filter(a => !a.answered).length

    visible: answers.length > 0
    spacing: 6

    AbstractButton {
        id: fold
        Layout.fillWidth: true
        implicitHeight: 24
        focusPolicy: Qt.TabFocus
        hoverEnabled: true
        onClicked: panel.toggled = !panel.toggled
        Accessible.name: title.text

        contentItem: RowLayout {
            spacing: 4
            Icon {
                name: panel.open ? "down" : "right"
                size: 18
                color: Style.dim
            }
            Text {
                id: title
                Layout.fillWidth: true
                text: qsTr("Your notes, answered · %1").arg(panel.answers.length)
                color: fold.hovered || fold.visualFocus ? Style.text : Style.dim
                font.pixelSize: Style.font
                font.weight: Font.DemiBold
            }
            Text {
                visible: panel.unanswered > 0
                text: qsTr("%1 without an answer").arg(panel.unanswered)
                color: Style.warn
                font.pixelSize: Style.smallFont
            }
        }
    }

    ScrollView {
        id: scroll
        Layout.fillWidth: true
        Layout.preferredHeight: Math.min(list.implicitHeight, 150)
        visible: panel.open
        contentWidth: availableWidth
        clip: true

        Column {
            id: list
            width: scroll.availableWidth
            spacing: 10

            Repeater {
                model: panel.answers

                RowLayout {
                    id: answer

                    required property var modelData
                    readonly property bool taken: modelData.in.length > 0

                    width: list.width - 8
                    spacing: 8

                    Icon {
                        Layout.alignment: Qt.AlignTop
                        name: !answer.modelData.answered ? "help" : answer.taken ? "check" : "dash"
                        size: 18
                        color: !answer.modelData.answered ? Style.warn : answer.taken ? Style.keep : Style.dim
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2

                        Text {
                            Layout.fillWidth: true
                            text: answer.modelData.label + (answer.modelData.said ? "  “" + answer.modelData.said + "”" : "")
                            color: Style.dim
                            font.pixelSize: Style.smallFont
                            wrapMode: Text.Wrap
                            maximumLineCount: 2
                            elide: Text.ElideRight
                        }
                        Text {
                            Layout.fillWidth: true
                            text: answer.modelData.answered ? answer.modelData.text : qsTr("The agent gave no answer to this one.")
                            color: answer.modelData.answered ? Style.text : Style.warn
                            font.pixelSize: Style.font
                            wrapMode: Text.Wrap
                        }
                        Flow {
                            Layout.fillWidth: true
                            visible: answer.taken
                            spacing: 4

                            Repeater {
                                model: answer.modelData.in

                                AbstractButton {
                                    id: where

                                    required property string modelData
                                    readonly property var proto: panel.review.prototypes[panel.review.protoIndex(modelData)] || {}

                                    implicitHeight: 24
                                    implicitWidth: whereText.implicitWidth + 16
                                    hoverEnabled: true
                                    focusPolicy: Qt.NoFocus
                                    onClicked: panel.review.show(modelData, panel.review.scenarioId)
                                    Tip {
                                        visible: where.hovered
                                        text: qsTr("See it in %1").arg(where.proto.label || where.modelData)
                                        delay: 400
                                    }

                                    background: Rectangle {
                                        radius: Style.smallRadius
                                        color: where.hovered ? Style.hover : Style.raised
                                        border.color: panel.review.protoId === where.modelData ? Style.accent : Style.line
                                    }
                                    contentItem: Text {
                                        id: whereText
                                        text: where.proto.baseline ? qsTr("Current") : panel.review.letter(where.modelData)
                                        color: Style.text
                                        font.pixelSize: Style.smallFont
                                        font.weight: Font.DemiBold
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                }
                            }
                        }
                    }
                    // The note's image: a drawing may have said it all without a word.
                    Image {
                        Layout.alignment: Qt.AlignTop
                        Layout.preferredWidth: 64
                        Layout.preferredHeight: 44
                        visible: status === Image.Ready
                        source: answer.modelData.image
                        asynchronous: true
                        fillMode: Image.PreserveAspectFit
                        mipmap: true

                        HoverHandler { id: over }
                        Tip {
                            visible: over.hovered
                            delay: 200
                            padding: 6
                            contentItem: Image {
                                source: over.hovered ? answer.modelData.image : ""
                                fillMode: Image.PreserveAspectFit
                                sourceSize: Qt.size(560, 420)
                            }
                        }
                    }
                }
            }
        }
    }
}
