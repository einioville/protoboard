import QtQuick
import QtQuick.Controls.Basic
import "Style.js" as Style

// One prototype in the current scenario, scaled down to fit or as large as the reviewer has
// zoomed, with the note on show over it: its marks, on the picture of what they were made on. Each prototype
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
    readonly property real shownScale: bare ? 1 : review.zoom > 0 ? review.zoom : Math.max(0.1, fitScale)
    // How far the canvas is off the middle of the stage: only while it does not all fit, and no
    // further than its edge.
    readonly property point offset: offsetFor(review.pan, shownScale)
    function offsetFor(pan, scale) {
        const reach = (canvas, room) => Math.max(0, (canvas * scale + 2 * padding - room) / 2)
        const within = (value, most) => Math.max(-most, Math.min(most, value))
        return Qt.point(within(-pan.x * scale, reach(canvasWidth, width)),
                        within(-pan.y * scale, reach(canvasHeight, height - 22)))
    }
    function panBy(dx, dy) {
        review.pan = Qt.point(-(offset.x + dx) / shownScale, -(offset.y + dy) / shownScale)
    }
    // Zooms by `factor`, keeping what is at (x, y) of the stage where it is.
    function zoomBy(factor, x, y) {
        const scale = Math.max(0.1, Math.min(review.largestZoom, shownScale * factor))
        const fromMiddle = Qt.point(x - width / 2, y - height / 2 + 11)
        const at = Qt.point((fromMiddle.x - offset.x) / shownScale, (fromMiddle.y - offset.y) / shownScale)
        review.zoom = scale
        review.pan = Qt.point(at.x - fromMiddle.x / scale, at.y - fromMiddle.y / scale)
    }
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
    // The root of the prototype on show, null when it did not load, or is a web page.
    readonly property Item element: currentSlot ? currentSlot.item : null
    // The web page on show (a WebPage), null when it is QML.
    readonly property Item page: currentSlot ? currentSlot.page : null
    // Whether it is still on its way; QML is there at once.
    readonly property bool loading: page !== null && page.loading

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
        readPage(name)
        taken = name
        takenUrl = ""
        // Zoomed in, as sharp as the prototype it covers, within some 8 million pixels.
        const sharp = Math.max(1, Math.min(shownScale, Math.sqrt(8e6 / (canvasWidth * canvasHeight))))
        content.grabToImage(result => {
            // The image itself, not `result` to save later: before Qt 6.10.1 that is
            // deleted once this returns, with the stroke still going.
            review.session.setPicture(name, result.image)
            if (taken === name) {
                takenResult = result
                takenUrl = result.url
            }
        }, Qt.size(Math.round(canvasWidth * sharp), Math.round(canvasHeight * sharp)))
        return name
    }
    // Has the page on show say what state it is in, for the capture `name`, then calls `then`;
    // at once when the prototype is QML, whose state the capture has.
    function readPage(name, then) {
        if (page)
            page.capture(state => {
                review.session.setCaptured(name, state)
                if (then)
                    then()
            })
        else if (then)
            then()
    }
    // Calls `done` with the elements at (x, y) of the canvas, from the innermost out, each
    // {path, id, type, text, box}: of the picture on show, but for a web page, which says what it
    // has there now. At once when the prototype is QML.
    function elementsAt(x, y, done) {
        if (page)
            page.elementsAt(x, y, done)
        else
            done(review.session.elementsAt(element, review.pictured, x, y))
    }
    // The same for those that `box` of the canvas touches, but for what all of it is in.
    function elementsWithin(box, done) {
        if (page)
            page.elementsWithin(box, done)
        else
            done(review.session.elementsWithin(element, review.pictured, box))
    }
    // Where such an element is written, "" for a web page's.
    function sourceOf(element) { return page ? "" : review.session.sourceOf(stage.element, element.path) }
    // Puts the prototype back into the state of the capture `name`.
    function restoreCapture(name) {
        review.session.restoreCapture(element, page ? "" : name)
        if (page)
            page.restore(review.session.capturedState(name), missing => review.session.setNotRestored(missing))
    }
    // That state once more, for the reviewer to go on from.
    function resumeCapture() {
        review.session.resumeCapture()
        if (page)
            page.again()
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
                errors.push(slot.error, slot.propertyError, slot.page ? slot.page.fault : "")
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
        anchors.horizontalCenterOffset: stage.offset.x
        anchors.verticalCenterOffset: stage.offset.y - 11
        x: -stage.appWindow.x
        y: -stage.appWindow.y
        width: stage.canvasWidth
        height: stage.canvasHeight
        scale: stage.shownScale

        // What a capture's picture is of: the prototype and what it sits on. Cut at the canvas,
        // as a picture is, so the reviewer sees no more of it than the agent will.
        Item {
            id: content
            anchors.fill: parent
            clip: true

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
                model: stage.ownsScenario ? [stage.review.dataKey] : []
                onItemAdded: (index, item) => stage.setup = item

                Loader {
                    required property string modelData
                    readonly property string file: (stage.review.scenarios.find(s => s.id === modelData.split("|")[1]) || {}).setup || ""
                    property string error: ""

                    // A script is for the web pages, which run it themselves.
                    active: file.length > 0 && !/\.m?js$/.test(file)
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
                    readonly property bool isPage: stage.review.isPage(modelData)
                    readonly property Item page: pageLoader.item
                    readonly property string fault: page ? page.fault : error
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

                    // Sets the scenario's `properties` (Review.properties) on the prototype's root, and puts back those an earlier scenario set and this one
                    // does not.
                    function applyProperties() {
                        const item = slot.item
                        if (!item)
                            return
                        // For a popup that one of them opens.
                        stage.review.session.seatOverlay(popups)
                        const properties = stage.review.properties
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

                    // How the session tells which prototype a warning came from, and the window
                    // that one has the keyboard.
                    objectName: "protoboard-prototype:" + modelData.id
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
                        function onPropertiesChanged() { slot.applyProperties() }
                    }

                    // Has the prototype alone in it, for Popups.
                    Item {
                        id: holder
                        width: slot.width
                        height: slot.height

                        Loader {
                            id: loader
                            anchors.fill: parent
                            active: slot.built && !slot.isPage && !slot.notAnItem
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

                        // By its file, since it imports Qt WebEngine: a host without it never loads it.
                        Loader {
                            id: pageLoader

                            readonly property bool wanted: slot.built && slot.isPage

                            anchors.fill: parent
                            onWantedChanged: open()
                            Component.onCompleted: open()
                            function open() {
                                if (wanted && status === Loader.Null)
                                    setSource("WebPage.qml", { review: stage.review, proto: slot.modelData })
                            }
                            onStatusChanged: if (status === Loader.Error) slot.error = stage.loadError(source)
                            onLoaded: {
                                // The browser's own popups: a select's list, an alert.
                                stage.review.session.hostPopups(item, holder, popups, popups.Overlay.overlay)
                                item.shown = Qt.binding(() => slot.current && stage.visible)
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
                        value: stage.review.base.data || ({})
                        when: slot.takesScenario && loader.status === Loader.Ready
                    }

                    Text {
                        anchors.fill: parent
                        anchors.margins: 16
                        visible: slot.fault.length > 0
                        text: qsTr("%1 did not load:\n\n%2").arg(slot.modelData.file || slot.modelData.url || slot.typeName).arg(slot.fault)
                        color: Style.danger
                        font.pixelSize: Style.font
                        font.family: "monospace"
                        wrapMode: Text.Wrap
                    }
                }
            }

            // What the phone draws over a page.
            DeviceMarks {
                anchors.fill: parent
                visible: stage.review.isPage(stage.proto)
                safeArea: stage.review.look.safeArea || ({})
                dark: stage.review.look.colorScheme === "dark"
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
            viewScale: stage.shownScale
            sight: Qt.rect((stage.canvasWidth - stage.width / stage.shownScale) / 2 - stage.offset.x / stage.shownScale,
                           (stage.canvasHeight - (stage.height - 22) / stage.shownScale) / 2 - stage.offset.y / stage.shownScale,
                           stage.width / stage.shownScale, stage.height / stage.shownScale)
        }
    }

    // Moving about, over everything: Ctrl and the wheel, the middle button, or Space and a drag.
    // Every other press goes through.
    Item {
        anchors.fill: parent

        WheelHandler {
            acceptedModifiers: Qt.ControlModifier
            acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
            onWheel: event => stage.zoomBy(Math.pow(2, event.angleDelta.y / 480), event.x, event.y)
        }
        HoverHandler {
            enabled: stage.review.panning
            cursorShape: mover.pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
        }
        MouseArea {
            id: mover

            property point last

            anchors.fill: parent
            acceptedButtons: stage.review.panning ? Qt.LeftButton | Qt.MiddleButton : Qt.MiddleButton
            preventStealing: true
            onPressed: mouse => last = Qt.point(mouse.x, mouse.y)
            onPositionChanged: mouse => {
                stage.panBy(mouse.x - last.x, mouse.y - last.y)
                last = Qt.point(mouse.x, mouse.y)
            }
        }
    }

    // What a press would not do, or why a key does nothing, while that is so.
    Rectangle {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        anchors.topMargin: 8
        visible: hint.text.length > 0
        width: Math.min(parent.width - 24, hint.implicitWidth + 24)
        height: hint.height + 14
        radius: Style.smallRadius
        color: Style.raised
        border.color: Style.line

        Text {
            id: hint
            anchors.centerIn: parent
            width: Math.min(implicitWidth, stage.width - 48)
            text: !stage.annotatable ? ""
                : stage.review.mode === "erase" && !stage.review.store.shown
                    ? qsTr("The eraser works on the note on show. Open a note from the list first.")
                : stage.review.under.length > 0 && stage.review.store.shown && stage.review.store.shown.kind === "element"
                    ? qsTr("Ctrl+click adds it to the note, or takes it out. A click starts another note.")
                : stage.review.under.length > 1
                    ? qsTr("Click to make a note on it. Up takes what it is in, Down goes back.")
                : stage.review.keysInPrototype
                    ? qsTr("The prototype has the keyboard. Esc takes it back.") : ""
            color: Style.text
            font.pixelSize: Style.smallFont + 1
            wrapMode: Text.Wrap
            horizontalAlignment: Text.AlignHCenter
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
