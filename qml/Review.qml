import QtQuick
import "Style.js" as Style

// The review's state that every layout shares: the round, which prototype and scenario
// the stage shows, the drawing tool, and the way out (a submit, or a closed window).
QtObject {
    id: review

    required property var session
    // The review window, whose frames tell when the stage has settled.
    property var window

    readonly property var round: session.round
    readonly property var prototypes: round.prototypes || []
    readonly property var scenarios: (round.scenarios || []).length > 0
        ? round.scenarios : [{ id: "default", label: qsTr("Default") }]
    readonly property var canvas: round.canvas || {}

    property string protoId: prototypes.length > 0 ? prototypes[0].id : ""
    property string scenarioId: scenarios[0].id
    readonly property var proto: prototypes.find(p => p.id === protoId) || {}
    readonly property var scenario: scenarios.find(s => s.id === scenarioId) || {}
    readonly property string viewKey: store.key(protoId, scenarioId)

    // "use" passes input to the component; "draw", "pin" and "erase" annotate it.
    property string mode: "use"
    onModeChanged: if (mode === "use") hideNote()
    property int penIndex: 0
    readonly property color pen: Style.pens[penIndex]
    property bool thick: false
    readonly property real penWidth: thick ? Style.thickPen : Style.thinPen
    property bool fit: true

    property bool comparing: false
    property string compareId: ""

    // The stage the notes are made on; the layout sets it.
    property Item stage
    // The capture of the note being made, until it is one.
    property string taking: ""
    // The capture whose picture covers the prototype: what the note on show was made on, so
    // its marks are over what they were drawn over, whatever the prototype does meanwhile.
    readonly property string pictured: taking || (store.shown ? store.shown.capture || "" : "")
    property bool busy: false
    property string busyText: ""
    // The pen is down: the stroke is the view's and the note's it began on, so neither
    // changes until it is up.
    property bool marking: false
    // Whether the list of what the scenario feeds the app is open (SourcesButton).
    property bool dataOpen: false
    property bool finished: false
    // The window was closed: the review ends as soon as what it is busy with is done.
    property bool closing: false
    // What went wrong that the reviewer should know: a submit that could not be written,
    // a note's image that could not. "" when nothing did.
    property string problem: ""

    readonly property Store store: Store { session: review.session }

    Component.onCompleted: problem = session.draftNotice

    // Calls `then` once the stage has settled after a switch: once a frame has been drawn
    // and none followed for a moment (pulled sources answered, animations ended), at least
    // `least` ms after the switch, or after `least` + `longest` ms, whichever comes first.
    // A heuristic: a view that never stops moving waits the longest, and content that
    // comes after a quiet pause needs its prototype's `settle`.
    readonly property QtObject settle: QtObject {
        id: settle

        property var then: null
        property bool drawn: false

        readonly property Timer quiet: Timer {
            interval: 250
            onTriggered: if (settle.drawn && !settle.least.running) settle.done()
        }
        // The round's or prototype's `settle`: content that arrives after a pause (a
        // timer, a slow reply) gets this long before quiet frames count.
        readonly property Timer least: Timer {
            onTriggered: if (settle.drawn && !settle.quiet.running) settle.done()
        }
        readonly property Timer longest: Timer {
            onTriggered: settle.done()
        }
        readonly property Connections frames: Connections {
            target: review.window
            enabled: settle.then !== null
            function onFrameSwapped() {
                settle.drawn = true
                settle.quiet.restart()
            }
        }

        function start(fn, longestMs, leastMs) {
            then = fn
            drawn = false
            least.interval = Math.max(1, leastMs || 0)
            longest.interval = longestMs + (leastMs || 0)
            least.restart()
            longest.restart()
            quiet.restart()
        }
        function done() {
            quiet.stop()
            least.stop()
            longest.stop()
            const fn = then
            then = null
            if (fn)
                fn()
        }
    }

    // Side by side with the current version, or with the next prototype when the
    // current version is the one on the stage.
    function toggleCompare() {
        comparing = !comparing
        if (comparing && (compareId === "" || compareId === protoId)) {
            const baseline = prototypes.find(p => p.baseline && p.id !== protoId)
            compareId = baseline ? baseline.id
                                 : prototypes[(protoIndex(protoId) + 1) % prototypes.length].id
        }
    }

    function protoIndex(id) { return prototypes.findIndex(p => p.id === id) }
    // A, B, C… in round order, skipping the current version, which gets a dot.
    function letter(id) {
        const proto = prototypes[protoIndex(id)]
        if (!proto)
            return ""
        if (proto.baseline)
            return "•"
        return String.fromCharCode(65 + prototypes.slice(0, protoIndex(id)).filter(p => !p.baseline).length)
    }
    function step(by) {
        const i = protoIndex(protoId)
        if (i >= 0 && prototypes.length > 0)
            show(prototypes[(i + by + prototypes.length) % prototypes.length].id, scenarioId)
    }
    function stepScenario(by) {
        const i = scenarios.findIndex(s => s.id === scenarioId)
        if (i >= 0)
            show(protoId, scenarios[(i + by + scenarios.length) % scenarios.length].id)
    }
    // The prototype side by side, stepped like the one on the stage.
    function stepCompare(by) {
        if (!comparing || prototypes.length === 0)
            return
        const i = Math.max(0, protoIndex(compareId))
        compareId = prototypes[(i + by + prototypes.length) % prototypes.length].id
    }
    function toggleKeep() {
        if (protoId !== "")
            store.setSelected(protoId, !store.proto(protoId).selected)
    }

    // Where the app's window is, as the canvas of prototype `id` has it: the canvas itself when that
    // is the whole window, else one of a common size with the canvas in its middle.
    function appWindow(id) {
        const size = canvasSize(id)
        // A round's size may be none ("300px"), which a check tells.
        const own = Qt.size(size.width > 0 ? size.width : 400, size.height > 0 ? size.height : 300)
        const width = canvas.window ? own.width : Math.max(own.width, 1600)
        const height = canvas.window ? own.height : Math.max(own.height, 980)
        return Qt.rect(-Math.round((width - own.width) / 2), -Math.round((height - own.height) / 2), width, height)
    }
    // The size prototype `id` is made at.
    function canvasSize(id) {
        const proto = prototypes[protoIndex(id)] || {}
        return Qt.size(proto.width || canvas.width || 400, proto.height || canvas.height || 300)
    }

    // What a new note is made on, by name: what the stage shows at this moment. That is the
    // picture of the note on show if there is one, else the prototype, captured now.
    function capture() {
        taking = pictured || stage.capture(store.imageName(viewKey))
        store.hide()
        return taking
    }
    // The note is made, or given up.
    function captured() {
        taking = ""
        session.keepCapture()
    }

    // Opens a note of the view on the stage: its marks, over the prototype as it was when
    // they were made. The prototype itself is put back into that state behind its picture.
    function showNote(n) {
        if (busy || marking || store.isShown(viewKey, n))
            return
        store.show(viewKey, n)
        session.restoreCapture(stage.element, pictured)
    }
    function hideNote() {
        taking = ""
        store.hide()
    }
    // The reviewer uses the prototype while a note is on show: it goes on from that state.
    function useNote() {
        session.resumeCapture()
        hideNote()
    }

    // Puts a view on the stage. A new scenario's data goes into the host's sources first,
    // and the scenario changes before the prototype, so whatever the switch creates (a
    // prototype, the setup file) reads that scenario's data from its start.
    function select(nextProto, nextScenario) {
        hideNote()
        if (nextScenario !== scenarioId)
            session.showScenario(nextScenario)
        scenarioId = nextScenario
        protoId = nextProto
    }

    // Shows another view.
    function show(nextProto, nextScenario) {
        if (!busy && !marking && (nextProto !== protoId || nextScenario !== scenarioId))
            select(nextProto, nextScenario)
    }
    // `typing`: from the note's own field, which keeps the keyboard.
    function undo(typing) {
        if (!busy && !marking)
            store.undo(!!typing)
    }
    function toggleData() { dataOpen = !dataOpen && session.sources(scenarioId).length > 0 }
    // One step back: out of the open data list, else out of the note and the tool.
    function stepBack() {
        if (dataOpen) {
            dataOpen = false
            return
        }
        hideNote()
        mode = "use"
    }

    // The least time a view of prototype `id` takes to settle, in ms: its own `settle`,
    // else the round's, else none.
    function settleFor(id) {
        const proto = prototypes[protoIndex(id)] || {}
        return proto.settle !== undefined ? proto.settle : (round.settle || 0)
    }

    // Writes each note's image, then feedback.json, and ends the review with `exitCode`. A
    // view with notes that have no capture is shown again and captured as it is then. When an
    // image could not be written, a submit stops once to say so, and goes on without it when
    // asked again; when feedback.json cannot be written, the review stays open to try again.
    property string missingAccepted: ""
    function conclude(decision, exitCode) {
        if (busy)
            return
        busy = true
        problem = ""
        const views = store.uncaptured().sort((a, b) => (b === viewKey) - (a === viewKey))
        const picture = () => {
            if (views.length === 0) {
                writeNotes(decision, exitCode)
                return
            }
            const k = views.shift()
            busyText = qsTr("Taking the pictures of %1").arg(k.replace("|", " / "))
            const take = () => {
                const capture = session.capture(stage.element, store.imageName(k))
                if (capture === "") {
                    picture()
                    return
                }
                session.keepCapture()
                stage.snapshot(session.picturePath(capture), ok => {
                    if (ok)
                        store.setCapture(k, capture)
                    picture()
                })
            }
            if (k === viewKey) {
                take()
            } else {
                const parts = k.split("|")
                select(parts[0], parts[1])
                settle.start(take, 1000, settleFor(parts[0]))
            }
        }
        picture()
    }
    function writeNotes(decision, exitCode) {
        const queue = store.allNotes()
        const total = queue.length
        const images = [], missing = []
        // One to a pass of the event loop, so the window stays alive.
        const next = () => {
            if (queue.length === 0) {
                busyText = ""
                answer(decision, exitCode, images, missing)
                return
            }
            const { key, note, name } = queue.shift()
            busyText = qsTr("Saving notes %1 / %2").arg(total - queue.length).arg(total)
            const failure = session.writeNote(name, note.capture || "", JSON.stringify(note), canvasSize(key.split("|")[0]))
            if (failure === "")
                images.push(name)
            else
                missing.push(name)
            Qt.callLater(next)
        }
        next()
    }
    function answer(decision, exitCode, images, missing) {
        // A close while this ran wins: the window is going, the answer is cancelled.
        if (closing) {
            decision = "cancelled"
            exitCode = 2
        }
        if (exitCode === 0 && missing.length > 0 && missingAccepted !== missing.join(",")) {
            missingAccepted = missing.join(",")
            problem = qsTr("The images of %1 could not be saved. Submit again to send those notes without images.")
                .arg(missing.join(", "))
            busy = false
            return
        }
        store.save()
        const failure = session.finish(store.feedback(round, decision, images), exitCode)
        if (failure.length > 0) {
            problem = qsTr("feedback.json could not be written (%1). Your notes are kept; try again.").arg(failure)
            busy = false
            return
        }
        finished = true
    }
    function submit(decision) { conclude(decision, 0) }

    // A closed window: what was said so far reaches the agent, marked cancelled, with an
    // image of each note. The window stays until then (ReviewWindow defers the close).
    function cancel() {
        if (session.checking) {
            Qt.exit(1)
            return
        }
        if (session.error.length > 0) {
            session.finish({}, 1)
            return
        }
        closing = true
        if (!finished && !busy)
            conclude("cancelled", 2)
    }

    // Renders every prototype in every scenario into check/, so the agent can look at
    // each before a review, then reports which did not load or had bad data, and ends
    // the app. Scenario by scenario, so each scenario's data is fed once; each view is
    // rendered once it has settled.
    function check() {
        busy = true
        const queue = []
        for (const s of scenarios) {
            for (const p of prototypes)
                queue.push([p.id, s.id])
        }
        if (session.error.length > 0)
            queue.length = 0
        const total = queue.length
        const views = []
        const next = () => {
            if (queue.length === 0) {
                busyText = ""
                finished = true
                session.finishCheck(views)
                return
            }
            const view = queue.shift()
            busyText = qsTr("Checking %1 / %2").arg(total - queue.length).arg(total)
            select(view[0], view[1])
            settle.start(() => {
                const path = session.checkPath(store.imageName(store.key(view[0], view[1])))
                const errors = [stage.errorFor(view[0]), session.sourceErrors(view[1])]
                stage.snapshot(path, ok => {
                    if (!ok)
                        errors.push(qsTr("the render could not be saved to %1").arg(path))
                    views.push({ prototype: view[0], scenario: view[1], image: ok ? path : "",
                                 error: errors.filter(e => e.length > 0).join("\n") })
                    next()
                })
            }, 1500, settleFor(view[0]))
        }
        next()
    }
}
