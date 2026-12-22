import QtQuick
import QtQuick.Controls.Basic
import "Style.js" as Style

// A tooltip in the review's colours. Not the attached one (`ToolTip.text`): there is one of
// those for the whole window, the prototypes' too.
ToolTip {
    delay: 500
    palette { toolTipBase: Style.raised; toolTipText: Style.text; dark: Style.faint }
}
