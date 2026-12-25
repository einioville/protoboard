import QtQuick
import QtQuick.Controls.Basic
import "Style.js" as Style

// A chip after the scenarios that opens and folds the panel with the data of the scenario on
// show (DataPanel). Red when some of that data could not be read or applied. Hidden when there
// is none.
AbstractButton {
    id: button

    required property Review review
    readonly property var entries: {
        review.session.sourcesRev
        return review.session.sources(review.scenarioId)
    }
    readonly property int errorCount: entries.filter(e => e.error.length > 0).length

    visible: review.hasData
    implicitHeight: 30
    implicitWidth: label.implicitWidth + 24
    hoverEnabled: true
    focusPolicy: Qt.NoFocus
    onClicked: review.togglePanel()

    Accessible.name: label.text
    ToolTip.visible: hovered
    ToolTip.text: review.panelOpen ? qsTr("Fold the data away (D)") : qsTr("See the data of this scenario (D)")
    ToolTip.delay: 500

    background: Rectangle {
        radius: height / 2
        color: button.review.panelOpen || button.hovered ? Style.hover : "transparent"
        border.color: button.errorCount > 0 ? Style.danger : Style.line
    }
    contentItem: Item {
        Text {
            id: label
            anchors.verticalCenter: parent.verticalCenter
            x: 12
            text: button.errorCount > 0 ? qsTr("Data · %1 of %2 bad").arg(button.errorCount).arg(button.entries.length)
                : qsTr("Data")
            color: button.errorCount > 0 ? Style.danger : Style.dim
            font.pixelSize: Style.font
        }
    }
}
