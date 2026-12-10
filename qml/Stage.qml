import QtQuick
import "Style.js" as Style

// One prototype in the current scenario, at its real size or scaled down to fit, with
// the reviewer's notes over it. Each prototype is built the first time it is shown and
// then kept, so going back to one is instant and keeps its state.
Item {
    id: stage

    required property Review review
    property string protoId: review.protoId
    property bool annotatable: true
    // The one stage that loads the scenario's setup file; a second stage in a
    // comparison shares the data it sets.
    property bool ownsScenario: true

    readonly property var proto: review.prototypes.find(p => p.id === protoId) || {}
    readonly property real canvasWidth: proto.width || review.canvas.width || 400
    readonly property real canvasHeight: proto.height || review.canvas.height || 300
    readonly property real padding: 28
    readonly property real fitScale: Math.min(1, (width - 2 * padding) / canvasWidth,
                                              (height - 2 * padding - 22) / canvasHeight)
    readonly property real shownScale: review.fit ? Math.max(0.1, fitScale) : 1
    readonly property string viewKey: review.store.key(protoId, review.scenarioId)

    // Saves the component and the notes over it, at full size, as the PNG at `path`.
    function snapshot(path, done) {
        if (!frame.grabToImage(result => {
            result.saveToFile(path)
            done()
        })) {
            done()
        }
    }

    // A prototype given as a type of the host's own modules, "<module URI>.<Type>".
    function typeComponent(name) {
        const dot = name.lastIndexOf(".")
        return dot > 0 ? Qt.createComponent(name.slice(0, dot), name.slice(dot + 1), Component.PreferSynchronous, stage)
                       : null
    }

    // Why the prototype `id` did not load, or "" when it did (or was not built yet).
    function errorFor(id) {
        for (let i = 0; i < slots.count; ++i) {
            const slot = slots.itemAt(i)
            if (slot && slot.modelData.id === id)
                return slot.error
        }
        return ""
    }

    clip: true

    Rectangle {
        anchors.centerIn: frame
        width: frame.width * stage.shownScale + 2
        height: frame.height * stage.shownScale + 2
        color: "transparent"
        border.color: Style.line
        radius: 2
    }

    Item {
        id: frame

        anchors.centerIn: parent
        anchors.verticalCenterOffset: -11
        width: stage.canvasWidth
        height: stage.canvasHeight
        scale: stage.shownScale

        Rectangle {
            anchors.fill: parent
            color: stage.review.canvas.background || "transparent"
        }

        Loader {
            anchors.fill: parent
            active: !!stage.review.canvas.backdrop
            source: active ? stage.review.session.url(stage.review.canvas.backdrop) : ""
        }

        Loader {
            active: stage.ownsScenario && !!stage.review.scenario.setup
            source: active ? stage.review.session.url(stage.review.scenario.setup) : ""
        }

        Repeater {
            id: slots
            model: stage.review.prototypes

            Item {
                id: slot

                required property var modelData
                readonly property bool current: modelData.id === stage.protoId
                property bool built: current
                property string error: ""
                // A file of the round, or a type of the host's modules: made once, so the
                // Loader's sourceComponent never changes under a file it has loaded.
                readonly property string typeName: slot.modelData.type || ""
                readonly property Component typeComponent: slot.typeName ? stage.typeComponent(slot.typeName) : null
                // Whether the prototype declares `scenario`, read once it loads: a
                // binding testing it would read the property the Binding writes.
                property bool takesScenario: false

                anchors.fill: parent
                visible: current
                onCurrentChanged: if (current) built = true

                Loader {
                    id: loader
                    anchors.fill: parent
                    active: slot.built
                    source: loader.active && !slot.typeName ? stage.review.session.url(slot.modelData.file) : ""
                    sourceComponent: slot.typeComponent
                    onStatusChanged: {
                        if (status !== Loader.Error)
                            return
                        slot.error = slot.typeName
                            ? (slot.typeComponent ? slot.typeComponent.errorString()
                                                  : qsTr("\"%1\" is not <module>.<Type>").arg(slot.typeName))
                            : Qt.createComponent(source).errorString()
                    }
                    Component.onCompleted: {
                        if (slot.typeName && !slot.typeComponent)
                            slot.error = qsTr("\"%1\" is not <module>.<Type>").arg(slot.typeName)
                    }
                    onLoaded: slot.takesScenario = "scenario" in item
                }

                Binding {
                    target: loader.item
                    property: "scenario"
                    value: stage.review.scenario.data || ({})
                    when: slot.takesScenario && loader.status === Loader.Ready
                }

                Text {
                    anchors.fill: parent
                    anchors.margins: 16
                    visible: slot.error.length > 0
                    text: qsTr("%1 did not load:\n\n%2").arg(slot.modelData.file || slot.typeName).arg(slot.error)
                    color: Style.danger
                    font.pixelSize: Style.font
                    font.family: "monospace"
                    wrapMode: Text.Wrap
                }
            }
        }

        AnnotationLayer {
            anchors.fill: parent
            review: stage.review
            viewKey: stage.viewKey
            editable: stage.annotatable
        }
    }

    Text {
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 10
        text: qsTr("%1 × %2 · %3 %").arg(stage.canvasWidth).arg(stage.canvasHeight)
                  .arg(Math.round(stage.shownScale * 100))
        color: Style.faint
        font.pixelSize: Style.smallFont
    }
}
