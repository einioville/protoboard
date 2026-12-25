import QtQuick
import QtQuick.Controls.Basic
import "Style.js" as Style

// A tooltip in the review's colours. Not the attached one (`ToolTip.text`): there is one of
// those for the whole window, the prototypes' too.
ToolTip {
    // For Popups: Qt's own place for it goes by the overlay, which is on the canvas.
    readonly property point wanted: Qt.point(parent ? (parent.width - implicitWidth) / 2 : 0, -implicitHeight - 3)
    delay: 500
    palette { toolTipBase: Style.raised; toolTipText: Style.text; dark: Style.faint }
}
