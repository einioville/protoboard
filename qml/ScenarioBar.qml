import QtQuick
import "Style.js" as Style

// The round's scenarios as chips, and apart from them the reviewer's own, which starts from any
// of those and takes other values. After them, the way to the data of the one on show, when it
// has any. Chips that do not fit on one line wrap onto the next.
Flow {
    id: bar

    required property Review review

    spacing: 6

    Repeater {
        model: bar.review.scenarios

        ScenarioChip {
            required property var modelData
            review: bar.review
            scenario: modelData
        }
    }

    Item {
        visible: bar.review.canCustomise
        width: 13
        height: 30
        Rectangle {
            anchors.centerIn: parent
            width: 1
            height: 20
            color: Style.faint
        }
    }
    ScenarioChip {
        visible: bar.review.canCustomise
        review: bar.review
        own: true
        scenario: ({ id: bar.review.customId, label: qsTr("Custom"),
                     description: qsTr("Your own data: starts from one of the others, and every value can be changed") })
    }

    DataButton { review: bar.review }
}
