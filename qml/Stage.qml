import QtQuick
import QtQuick.Controls.Basic
import "Style.js" as Style

// One prototype in the current scenario, at its real size or scaled down to fit, with the
// note on show over it: its marks, on the picture of what they were made on. Each prototype
// is built the first time it is shown and then kept, so going back to one is instant and
// keeps its state.
Item {
    id: stage

    required property Review review
    property string protoId: review.protoId
    property bool annotatable: true
    // The one stage that loads the scenario's setup file; a second stage in a
    // comparison shares the data it sets.
    property bool ownsScenario: true

    readonly property var proto: review.prototypes.find(p => p.id === protoId) || {}
    readonly property real canvasWidth: review.canvasSize(protoId).width
    readonly property real canvasHeight: review.canvasSize(protoId).height
    readonly property real padding: 28
    readonly property real fitScale: Math.min(1, (width - 2 * padding) / canvasWidth,
                                              (height - 2 * padding - 22) / canvasHeight)
    readonly property rect appWindow: review.appWindow(protoId)
    // A check has the window to itself: the prototype is where the app's has it, at 100 %.
    readonly property bool bare: review.session.checking
    readonly property real shownScale: bare || !review.fit ? 1 : Math.max(0.1, fitScale)
    readonly property string viewKey: review.store.key(protoId, review.scenarioId)

    // Why the backdrop and the scenario's setup file did not load, "" when they did.
    property string backdropError: ""
    property Item setup: null
    readonly property string setupError: setup ? setup.error : ""
    // What is wrong with the view on show besides the prototype not loading: shown
    // under the stage, so the reviewer is not left guessing at a blank or default view.
    readonly property string issues: [backdropError, setupError, currentSlot ? currentSlot.propertyError : ""]
        .filter(e => e.length > 0).join("\n")
    property Item currentSlot: null
    // The root of the prototype on show, null when it did not load.
    readonly property Item element: currentSlot ? currentSlot.item : null

    // The capture last taken, and its picture in memory once it is grabbed: what is shown
    // until another note is, by when the picture is on disk. `takenResult` keeps it there.
    property string taken: ""
    property url takenUrl
    property var takenResult: null

    // Captures the prototype as it is now, for a note on it: its state at once, its picture
    // with the next frame. Returns the capture's name, "" when there is none.
    function capture(view) {
        const name = review.session.capture(element, view)
        if (name === "")
            return ""
        taken = name
        takenUrl = ""
        content.grabToImage(result => {
            // The image itself, not `result` to save later: before Qt 6.10.1 that is
            // deleted once this returns, with the stroke still going.
            review.session.setPicture(name, result.image)
            if (taken === name) {
                takenResult = result
                takenUrl = result.url
            }
        })
        return name
    }
    Connections {
        target: stage.review
        function onPicturedChanged() {
            if (stage.review.pictured !== stage.taken) {
                stage.taken = ""
                stage.takenUrl = ""
                stage.takenResult = null
            }
        }
    }

    // Saves the component, without the notes, at full size as the PNG at `path`, then calls
    // `done` with whether it was saved.
    function snapshot(path, done) {
        let called = false
        const finish = ok => {
            if (called)
                return
            called = true
            grabTimeout.stop()
            done(ok)
        }
        grabTimeout.fail = () => finish(false)
        grabTimeout.restart()
        // A grab that comes back after its timeout writes nothing: a newer one may have
        // saved the same file since.
        if (!content.grabToImage(result => {
            if (!called)
                finish(result.saveToFile(path))
        }))
            finish(false)
    }

    // A prototype given as a type of the host's own modules, "<module URI>.<Type>".
    function typeComponent(name) {
        const dot = name.lastIndexOf(".")
        return dot > 0 ? Qt.createComponent(name.slice(0, dot), name.slice(dot + 1), Component.PreferSynchronous, stage)
                       : null
    }

    // Why the QML file at `url` did not load. A file that compiled but whose object
    // could not be created has no compile error to show.
    function loadError(url) {
        const component = Qt.createComponent(url)
        return (component ? component.errorString().trim() : "")
            || qsTr("%1: its object could not be created; the app's warnings say why").arg(url)
    }

    // Everything wrong with prototype `id` in the scenario on show, one per line, or ""
    // when it loaded and took the scenario's data (or was not built yet).
    function errorFor(id) {
        const errors = [backdropError, setupError]
        for (let i = 0; i < slots.count; ++i) {
            const slot = slots.itemAt(i)
            if (slot && slot.modelData.id === id)
                errors.push(slot.error, slot.propertyError)
        }
        return errors.filter(e => e.length > 0).join("\n")
    }

    clip: true

    // A scenario's property on a prototype's root, while that scenario is on show: when a
    // scenario does not set it, the Binding is turned off and puts back what the prototype
    // had, its own binding included, so a view looks the same whatever was shown before it.
    Component {
        id: propertyBinding
        Binding {}
    }

    Timer {
        id: grabTimeout
        property var fail
        interval: 3000
        onTriggered: fail()
    }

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

        anchors.centerIn: stage.bare ? undefined : parent
        anchors.verticalCenterOffset: -11
        x: -stage.appWindow.x
        y: -stage.appWindow.y
        width: stage.canvasWidth
        height: stage.canvasHeight
        scale: stage.shownScale

        // What a capture's picture is of: the prototype and what it sits on.
        Item {
            id: content
            anchors.fill: parent

            Rectangle {
                anchors.fill: parent
                color: stage.review.canvas.background || "transparent"
            }

            Loader {
                anchors.fill: parent
                active: !!stage.review.canvas.backdrop
                source: active ? stage.review.session.url(stage.review.canvas.backdrop) : ""
                onStatusChanged: stage.backdropError = status === Loader.Error
                    ? qsTr("The backdrop %1 did not load: %2").arg(stage.review.canvas.backdrop).arg(stage.loadError(source))
                    : ""
            }

            // The scenario's setup file, made anew on every switch of scenario (after the
            // session has fed the new scenario's sources), even when two scenarios share it.
            Repeater {
                model: stage.ownsScenario ? [stage.review.scenarioId] : []
                onItemAdded: (index, item) => stage.setup = item

                Loader {
                    required property string modelData
                    readonly property string file: (stage.review.scenarios.find(s => s.id === modelData) || {}).setup || ""
                    property string error: ""

                    active: file.length > 0
                    source: active ? stage.review.session.url(file) : ""
                    onStatusChanged: error = status === Loader.Error
                        ? qsTr("The setup %1 did not load: %2").arg(file).arg(stage.loadError(source))
                        : ""
                }
            }

            Repeater {
                id: slots
                model: stage.review.prototypes

                Item {
                    id: slot

                    required property var modelData
                    readonly property bool current: modelData.id === stage.protoId
                    readonly property Item item: loader.item as Item
                    readonly property alias popups: popups
                    property bool built: current
                    property string error: ""
                    // Which of the scenario's `properties` the prototype has no property for.
                    property string propertyError: ""
                    property bool notAnItem: false
                    // A type of the host's modules, made once, when the slot is first built:
                    // the Loader's sourceComponent then never changes under what it loaded.
                    readonly property string typeName: slot.modelData.type || ""
                    readonly property Component typeComponent: slot.built && slot.typeName ? stage.typeComponent(slot.typeName) : null
                    // Whether the prototype declares `scenario`, read once it loads: a
                    // binding testing it would read the property the Binding writes.
                    property bool takesScenario: false
                    // A Binding per property any scenario set on this prototype, by name.
                    property var overrides: new Map()

                    // Sets the scenario's `properties` on the prototype's root, and puts back
                    // those an earlier scenario set and this one does not.
                    function applyProperties() {
                        const item = slot.item
                        if (!item)
                            return
                        // For a popup that one of them opens.
                        stage.review.session.seatOverlay(popups)
                        const properties = stage.review.scenario.properties || {}
                        const names = Object.keys(properties)
                        for (const [name, binding] of overrides) {
                            if (!names.includes(name))
                                binding.when = false
                        }
                        const problems = []
                        for (const name of names) {
                            const value = properties[name]
                            // Checked against the property itself (it exists, is writable, and
                            // the value converts to its type): a Binding would drop a value it
                            // cannot write without a word.
                            // The value goes in as checkProperty() converted it, so the prototype
                            // shows what the check passed ("false" as false, not as true).
                            const checked = stage.review.session.checkProperty(item, name, value)
                            if (checked.error.length > 0) {
                                problems.push(slot.modelData.id + " " + checked.error)
                                const stale = overrides.get(name)
                                if (stale)
                                    stale.when = false
                                continue
                            }
                            let binding = overrides.get(name)
                            if (binding) {
                                binding.value = checked.value
                                binding.when = true
                            } else {
                                overrides.set(name, propertyBinding.createObject(slot, { target: item, property: name, value: checked.value, when: true }))
                            }
                        }
                        propertyError = problems.map(p => qsTr("scenario \"%1\" properties: %2").arg(stage.review.scenarioId).arg(p)).join("\n")
                        if (stage !== stage.review.stage && stage.review.stage && stage.review.stage.currentSlot)
                            stage.review.session.seatOverlay(stage.review.stage.currentSlot.popups)
                    }

                    // Its own size also while another is on show, for a scenario to be applied at.
                    readonly property size canvas: stage.review.canvasSize(modelData.id)
                    width: canvas.width
                    height: canvas.height
                    visible: current
                    onCurrentChanged: {
                        if (current) {
                            built = true
                            stage.currentSlot = slot
                        }
                    }
                    Component.onCompleted: if (current) stage.currentSlot = slot

                    Connections {
                        target: stage.review
                        function onScenarioChanged() { slot.applyProperties() }
                    }

                    // Has the prototype alone in it, for Popups.
                    Item {
                        id: holder
                        width: slot.width
                        height: slot.height

                        Loader {
                            id: loader
                            anchors.fill: parent
                            active: slot.built && !slot.notAnItem
                            source: loader.active && !slot.typeName ? stage.review.session.url(slot.modelData.file) : ""
                            sourceComponent: slot.typeComponent
                            onStatusChanged: {
                                if (status !== Loader.Error)
                                    return
                                slot.error = slot.typeName
                                    ? (slot.typeComponent.errorString().trim()
                                       || qsTr("%1: its object could not be created; the app's warnings say why").arg(slot.typeName))
                                    : stage.loadError(source)
                            }
                            onLoaded: {
                                // A Window, a Popup or a QtObject loads too, with nothing on the
                                // canvas to show for it.
                                if (!(item instanceof Item)) {
                                    slot.error = qsTr("its root is not an Item, so there is nothing to show; put it inside one")
                                    Qt.callLater(() => slot.notAnItem = true)
                                    return
                                }
                                stage.review.session.hostPopups(item, holder, popups, popups.Overlay.overlay)
                                slot.takesScenario = "scenario" in item
                                slot.applyProperties()
                            }
                        }
                    }

                    // The prototype's open popups, which Popups gives its place.
                    Item {
                        id: popups
                        readonly property bool live: !stage.annotatable || stage.review.mode === "use"
                        readonly property rect appWindow: stage.review.appWindow(slot.modelData.id)
                    }

                    Binding {
                        target: slot.item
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
        }

        // The picture of the note on show. On the window's own colour, as the prototype is,
        // so one with see-through parts does not show the prototype behind it.
        Rectangle {
            anchors.fill: parent
            visible: stage.annotatable && picture.status === Image.Ready
            color: Style.window

            Image {
                id: picture

                readonly property string name: stage.annotatable ? stage.review.pictured : ""

                anchors.fill: parent
                mipmap: true
                source: name === "" ? ""
                    : stage.taken === name ? stage.takenUrl
                    : stage.review.session.hasCapture(name) ? stage.review.session.pictureUrl(name) : ""
            }
        }

        AnnotationLayer {
            anchors.fill: parent
            visible: stage.annotatable
            review: stage.review
            viewKey: stage.viewKey
        }
    }

    Text {
        anchors.left: parent.left
        anchors.right: sizeText.left
        anchors.bottom: parent.bottom
        anchors.margins: 10
        visible: stage.issues.length > 0
        text: stage.issues
        color: Style.danger
        font.pixelSize: Style.smallFont
        font.family: "monospace"
        wrapMode: Text.Wrap
        maximumLineCount: 4
        elide: Text.ElideRight
    }

    Text {
        id: sizeText
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 10
        text: (picture.name !== "" && stage.review.store.shown ? qsTr("note %1, as it was then · ").arg(stage.review.store.shownN) : "")
              + qsTr("%1 × %2 · %3 %").arg(stage.canvasWidth).arg(stage.canvasHeight).arg(Math.round(stage.shownScale * 100))
        color: Style.faint
        font.pixelSize: Style.smallFont
    }
}
