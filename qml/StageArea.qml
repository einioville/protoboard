import QtQuick
import QtQuick.Layouts
import "Style.js" as Style

// The stage, or, while comparing, two stages side by side in the same scenario: the one
// being reviewed on the left, and on the right any prototype picked by letter, shown
// without its notes' tools.
RowLayout {
    id: area

    required property Review review
    readonly property alias primary: primaryStage

    spacing: 1

    ColumnLayout {
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.preferredWidth: 100
        spacing: 0

        Text {
            Layout.alignment: Qt.AlignHCenter
            Layout.preferredHeight: 28
            visible: area.review.comparing
            text: area.review.proto.label || area.review.protoId
            color: Style.text
            font.pixelSize: Style.font
            font.weight: Font.DemiBold
            verticalAlignment: Text.AlignVCenter
        }
        Stage {
            id: primaryStage
            Layout.fillWidth: true
            Layout.fillHeight: true
            review: area.review
        }
    }

    Rectangle {
        visible: area.review.comparing
        Layout.fillHeight: true
        Layout.preferredWidth: 1
        color: Style.line
    }

    ColumnLayout {
        visible: area.review.comparing
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.preferredWidth: 100
        spacing: 0

        ProtoPicker {
            Layout.alignment: Qt.AlignHCenter
            Layout.preferredHeight: 28
            review: area.review
            current: area.review.compareId
            onPicked: id => area.review.compareId = id
        }
        Stage {
            Layout.fillWidth: true
            Layout.fillHeight: true
            review: area.review
            protoId: area.review.compareId
            annotatable: false
            ownsScenario: false
        }
    }
}
