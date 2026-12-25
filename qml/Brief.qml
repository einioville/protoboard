import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "Style.js" as Style

// The agent's brief: its first lines, and the rest on a click, scrolling when it is long.
ColumnLayout {
    id: brief

    property string text
    // The most the whole of it may take.
    property real room: 300
    property bool whole: false
    readonly property int shortLines: 4
    readonly property bool cut: full.lineCount > shortLines

    visible: text.length > 0
    spacing: 4

    ScrollView {
        id: scroll
        Layout.fillWidth: true
        Layout.preferredHeight: brief.whole ? Math.min(full.implicitHeight, brief.room) : beginning.implicitHeight
        contentWidth: availableWidth
        contentHeight: brief.whole ? full.implicitHeight : beginning.implicitHeight
        clip: true

        Item {
            Text {
                id: beginning
                width: scroll.availableWidth
                visible: !brief.whole
                text: brief.text
                color: Style.dim
                font.pixelSize: Style.font
                wrapMode: Text.Wrap
                maximumLineCount: brief.shortLines
                elide: Text.ElideRight
            }
            Text {
                id: full
                width: scroll.availableWidth
                visible: brief.whole
                text: brief.text
                color: Style.dim
                font.pixelSize: Style.font
                wrapMode: Text.Wrap
            }
        }
    }
    AbstractButton {
        id: more
        visible: brief.cut
        implicitHeight: 20
        focusPolicy: Qt.TabFocus
        hoverEnabled: true
        onClicked: brief.whole = !brief.whole
        contentItem: Text {
            text: brief.whole ? qsTr("Show less") : qsTr("Show all of it")
            color: Style.accent
            font.pixelSize: Style.smallFont
            font.underline: more.hovered || more.visualFocus
            verticalAlignment: Text.AlignVCenter
        }
    }
}
