import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "Style.js" as Style

// One value of the scenario on show, by name. On the reviewer's own scenario with what changes
// it: a switch, a number or a text field, a slider where the round gives a range, a colour, a
// time from now; marked while it is not the round's, with a way back to that. A value of
// another shape is only shown, as every value of the round's own scenarios is.
Column {
    id: field

    required property Review review
    // The panel it is in, whose refreshed() says that values changed other than here.
    required property var owner
    // The source it is a field of; "" for one of the scenario's `properties`.
    property string source: ""
    required property string name
    // The value as the round has it.
    required property var own

    readonly property var value: review.valueOf(source, name, own)
    readonly property bool changed: JSON.stringify(value) !== JSON.stringify(own)
    // {min, max, step} from the round, or null.
    readonly property var range: {
        const ranges = review.round.ranges || {}
        const named = source ? (ranges.sources || {})[source] || {} : ranges.properties || {}
        return named[name] || null
    }
    readonly property bool isTime: own !== null && typeof own === "object" && "$time" in own
    readonly property bool isNumber: typeof own === "number" || (range !== null && String(own).trim() !== "" && isFinite(Number(own)))
    readonly property string kind: !review.isCustom ? "other"
        : typeof own === "boolean" ? "switch"
        : isNumber ? (range ? "slider" : "number")
        : isTime ? "time"
        : typeof own === "string" ? (/^#([0-9a-f]{6}|[0-9a-f]{8})$/i.test(own) ? "color" : "text")
        : "other"

    function set(next) { review.adjust(source, name, own, next) }
    // A number goes back in as the round gave it: as a number, or as text that reads as one.
    function setNumber(number) { set(typeof own === "string" ? String(number) : number) }
    function reset() {
        review.adjust(source, name, own, undefined)
        owner.refreshed()
    }

    spacing: 4
    width: kind === "slider" ? 280 : kind === "switch" ? Math.max(90, title.implicitWidth)
         : kind === "other" ? Math.max(title.implicitWidth, Math.min(280, Math.ceil(measured.advanceWidth) + 2)) : 180

    Row {
        id: title
        spacing: 4
        height: 20

        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: field.name
            color: field.changed ? Style.accent : Style.dim
            font.pixelSize: Style.smallFont
            font.weight: field.changed ? Font.DemiBold : Font.Normal
        }
        IconButton {
            anchors.verticalCenter: parent.verticalCenter
            visible: field.changed
            implicitWidth: 20
            implicitHeight: 20
            iconSize: 14
            iconName: "undo"
            iconColor: Style.accent
            tip: field.kind === "other" ? "" : qsTr("Back to %1").arg(field.isTime ? field.own["$time"] : String(field.own))
            onClicked: field.reset()
        }
    }

    // A value only shown, as text: the text itself gets its width from this, not this from it.
    readonly property string asText: isTime ? String(value["$time"]) : typeof value === "string" ? value : JSON.stringify(value)
    TextMetrics {
        id: measured
        font.pixelSize: Style.font
        text: field.asText
    }

    Loader {
        width: parent.width
        sourceComponent: field.kind === "switch" ? switchKind
                       : field.kind === "slider" ? sliderKind
                       : field.kind === "color" ? colorKind
                       : field.kind === "other" ? otherKind : textKind
    }

    Component {
        id: switchKind

        AbstractButton {
            id: button
            implicitHeight: 30
            hoverEnabled: true
            focusPolicy: Qt.TabFocus
            Accessible.role: Accessible.CheckBox
            Accessible.name: field.name
            Accessible.checked: field.value === true
            onClicked: field.set(!field.value)

            contentItem: Item {
                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    width: 40
                    height: 22
                    radius: 11
                    color: field.value ? Style.accent : Style.raised
                    border.color: button.visualFocus ? Style.text : field.value ? Style.accent : Style.faint
                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        x: field.value ? 21 : 3
                        width: 16
                        height: 16
                        radius: 8
                        color: field.value ? Style.window : Style.dim
                        Behavior on x { NumberAnimation { duration: 90 } }
                    }
                }
            }
        }
    }

    // Text, a number or a time: taken as it is typed, once it reads as one.
    Component {
        id: textKind

        ValueInput {
            function shownText() { return field.isTime ? String(field.value["$time"]) : String(field.value) }
            // The value `text` gives, undefined while it is none.
            function parse(text) {
                if (field.isTime)
                    return /^\s*[+-]?\d+(\.\d+)?\s*(ms|s|m|h|d)\s*$/.test(text) ? { "$time": text.trim() } : undefined
                if (field.isNumber)
                    return text.trim() !== "" && isFinite(Number(text)) ? Number(text) : undefined
                return text
            }
            // What the prototypes show is then still the last that was one.
            bad: parse(text) === undefined
            width: parent ? parent.width : 0
            Accessible.name: field.name
            inputMethodHints: field.isNumber ? Qt.ImhFormattedNumbersOnly : Qt.ImhNoPredictiveText
            onTextEdited: {
                const value = parse(text)
                if (value !== undefined)
                    field.set(value)
            }
            onActiveFocusChanged: if (!activeFocus) text = shownText()
            Component.onCompleted: text = shownText()

            Connections {
                target: field
                function onValueChanged() { if (!activeFocus) text = shownText() }
            }
            Connections {
                target: field.owner
                function onRefreshed() { text = shownText() }
            }
        }
    }

    Component {
        id: sliderKind

        RowLayout {
            id: ranged

            readonly property real number: Number(field.value)
            readonly property bool whole: [number, field.range.min, field.range.max].every(Number.isInteger)

            width: parent ? parent.width : 0
            spacing: 8

            Slider {
                id: bar
                Layout.fillWidth: true
                implicitHeight: 30
                from: field.range.min
                to: field.range.max
                stepSize: field.range.step || (Number.isInteger(from) && Number.isInteger(to) && to - from >= 10 ? 1 : (to - from) / 100)
                snapMode: Slider.SnapAlways
                value: ranged.number
                Accessible.name: field.name
                // Rounded: steps of 0.1 add up to 0.30000000000000004.
                onMoved: field.setNumber(Number(value.toPrecision(10)))

                background: Rectangle {
                    x: bar.leftPadding
                    y: bar.topPadding + bar.availableHeight / 2 - height / 2
                    width: bar.availableWidth
                    height: 4
                    radius: 2
                    color: Style.line
                    Rectangle {
                        width: bar.visualPosition * parent.width
                        height: parent.height
                        radius: 2
                        color: Style.accent
                    }
                }
                handle: Rectangle {
                    x: bar.leftPadding + bar.visualPosition * (bar.availableWidth - width)
                    y: bar.topPadding + bar.availableHeight / 2 - height / 2
                    implicitWidth: 16
                    implicitHeight: 16
                    radius: 8
                    color: bar.pressed ? Style.accent : Style.text
                    border.color: bar.visualFocus ? Style.accent : Style.window
                    border.width: 2
                }
            }
            // Any number at all: one out of the range may be the very thing to try.
            ValueInput {
                id: exact
                Layout.preferredWidth: 72
                bad: text.trim() === "" || !isFinite(Number(text))
                Accessible.name: field.name
                // Read here again: `bad` may not have followed the text yet.
                onTextEdited: if (text.trim() !== "" && isFinite(Number(text))) field.setNumber(Number(text))
                onActiveFocusChanged: if (!activeFocus) text = String(field.value)
                Component.onCompleted: text = String(field.value)

                Connections {
                    target: field
                    function onValueChanged() { if (!exact.activeFocus || bar.pressed) exact.text = String(field.value) }
                }
                Connections {
                    target: field.owner
                    function onRefreshed() { exact.text = String(field.value) }
                }
            }
        }
    }

    Component {
        id: colorKind

        ColorInput {
            width: parent ? parent.width : 0
            name: field.name
            value: field.value
            onPicked: text => field.set(text)
        }
    }

    Component {
        id: otherKind

        Text {
            width: parent ? parent.width : 0
            text: field.asText
            color: Style.text
            font.pixelSize: Style.font
            elide: Text.ElideRight
            maximumLineCount: 2
            wrapMode: Text.WrapAnywhere
        }
    }
}
