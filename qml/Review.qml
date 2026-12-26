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
    readonly property string viewKey: store.key(protoId, scenarioId)

    // "use" passes input to the component; "draw", "pin", "pick" and "erase" annotate it.
    property string mode: "use"
    onModeChanged: {
        pointAt([])
        if (mode === "use")
            hideNote()
    }
    property int penIndex: 0
    readonly property color pen: Style.pens[penIndex]
    property bool thick: false
    readonly property real penWidth: thick ? Style.thickPen : Style.thinPen

    // With "pick", the element under the pointer and then what it is in, from the innermost out
    // (Session::elementsAt()), and which of them a press takes: the innermost, until the reviewer
    // steps out.
    property var under: []
    property int underAt: 0
    readonly property var pointed: under[underAt] || null
    // The path of the one stepped out to, null when it is none.
    readonly property var steppedTo: underAt > 0 && pointed ? pointed.path : null
    // The pointer is where `elements` are. The one stepped out to stays while it is over that.
    function pointAt(elements, held = steppedTo) {
        // Two of the same size look the same: the inner one is what is seen there.
        const next = elements.filter((e, i) => i === 0 || e.box.some((v, j) => Math.abs(v - elements[i - 1].box[j]) > 0.5))
        underAt = 0
        under = next
        if (held !== null)
            underAt = Math.max(0, next.findIndex(e => e.path === held))
    }
    function stepOut(by) { underAt = Math.max(0, Math.min(under.length - 1, underAt + by)) }
    // An element in words: "Text value “72”".
    function elementName(element) {
        return [element.type, element.id, element.text && "“" + element.text.slice(0, 40) + "”"].filter(Boolean).join(" ")
    }

    // How large the stage shows a prototype: this many times its real size, or 0 to fit it to
    // the stage, never larger than it is.
    property real zoom: 0
    readonly property real largestZoom: 4
    // The point of the canvas, from its middle, in the middle of the stage; a stage keeps it
    // within what there is to see.
    property point pan: Qt.point(0, 0)
    // Space is held: a drag moves the canvas, whatever the tool.
    property bool panning: false
    onZoomChanged: if (zoom === 0) pan = Qt.point(0, 0)
    // The prototype has the keyboard, so the window leaves it its plain keys.
    property bool keysInPrototype: false

    readonly property bool canCompare: prototypes.length > 1
    property bool comparing: false
    // Never the one on the stage (select() swaps the two).
    property string compareId: ""

    // The reviewer's own scenario, a state beside the round's, which stay as the agent wrote
    // them: {from, adjusted}, the scenario it started from ("" before its first use) and the
    // values given since, {properties: {<name>: value}, sources: {<source>: {<field>: value}}}.
    // There is one, for every prototype alike, when some scenario has a value to change.
    readonly property string customId: "custom"
    readonly property var custom: store.custom
    readonly property bool isCustom: scenarioId === customId
    readonly property int adjustedCount: countAdjusted(custom.adjusted)
    readonly property bool canCustomise: scenarios.some(s => Object.keys(s.properties || {}).length > 0
                                                            || session.sources(s.id).some(e => e.fields.length > 0))
    // The scenarios to look at: the round's, then that one.
    readonly property var states: canCustomise ? scenarios.concat([{ id: customId, label: qsTr("Custom") }]) : scenarios
    readonly property var scenario: states.find(s => s.id === scenarioId) || {}

    // The next three are of `scenarioId` and `custom` alone, not of each other, so a switch
    // works each out once, never from half of the one before.
    // The round's scenario on show, or the one the reviewer's own started from.
    readonly property var base: scenarios.find(s => s.id === (scenarioId === customId ? custom.from : scenarioId)) || {}
    // The scenario's `properties`, with the reviewer's values in their own.
    readonly property var properties: {
        const mine = scenarioId === customId
        const own = (scenarios.find(s => s.id === (mine ? custom.from : scenarioId)) || {}).properties || {}
        const values = Object.assign({}, own)
        for (const name in mine ? custom.adjusted.properties : {}) {
            if (name in own)
                values[name] = custom.adjusted.properties[name]
        }
        return values
    }
    // How the scenario's web pages are shown and answered: the round's `web`, with the
    // scenario's own over it. What each has of `responses` counts by source.
    readonly property var look: {
        const own = (scenarios.find(s => s.id === (scenarioId === customId ? custom.from : scenarioId)) || {}).web || {}
        const whole = round.web || {}
        return Object.assign({}, whole, own, { responses: Object.assign({}, whole.responses || {}, own.responses || {}) })
    }
    // Whether prototype `proto` is a web page.
    function isPage(proto) { return proto.url !== undefined || /\.html?([?#].*)?$/i.test(proto.file || "") }
    // Changes with whatever the stage shows other data for, "<scenario>|<the round's scenario>".
    readonly property string dataKey: scenarioId + "|" + (scenarioId === customId ? custom.from : scenarioId)

    // The panel under the stage with the data of the scenario on show: there to look at for the
    // round's, so folded until asked for, and what the reviewer's own is about.
    property bool dataOpen: false
    property bool customOpen: true
    readonly property bool hasData: Object.keys(base.properties || {}).length > 0
                                    || (base.id !== undefined && session.sources(base.id).length > 0)
    readonly property bool panelOpen: hasData && (isCustom ? customOpen : dataOpen)
    function togglePanel() {
        if (isCustom)
            customOpen = !customOpen
        else
            dataOpen = !dataOpen
    }

    // The prototypes kept, in round order, and how much was said about all of them.
    readonly property var kept: {
        store.protoRev
        return prototypes.filter(p => store.proto(p.id).selected)
    }
    readonly property int noteTotal: {
        store.rev
        store.protoRev
        return prototypes.reduce((sum, p) => sum + store.noteCount(p.id), 0)
    }
    // Asks whether a closed window is to end the review.
    property bool leaving: false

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
    // A web page is waited for until it has loaded, and settles from then on.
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

        // A page that has loaded has been drawn, and its last frames may be it.
        readonly property Connections load: Connections {
            target: review.stage
            enabled: settle.then !== null
            function onLoadingChanged() {
                if (!review.stage.loading) {
                    settle.drawn = true
                    settle.wait()
                }
            }
        }

        function start(fn, longestMs, leastMs) {
            then = fn
            drawn = false
            least.interval = Math.max(1, leastMs || 0)
            longest.interval = longestMs + (leastMs || 0)
            wait()
        }
        function wait() {
            least.restart()
            longest.restart()
            quiet.restart()
        }
        function done() {
            if (review.stage.loading)
                return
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
        comparing = !comparing && canCompare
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
        const i = states.findIndex(s => s.id === scenarioId)
        if (i >= 0)
            show(protoId, states[(i + by + states.length) % states.length].id)
    }
    // The prototype side by side, stepped like the one on the stage, which it passes over.
    function stepCompare(by) {
        if (!comparing)
            return
        const others = prototypes.filter(p => p.id !== protoId)
        const i = others.findIndex(p => p.id === compareId)
        compareId = others[(i + by + others.length) % others.length].id
    }

    // The value the scenario on show has for `name`: a field of `source`, or a property when that
    // is "". `own` is the round's.
    function valueOf(source, name, own) {
        const values = !isCustom ? {} : (source ? custom.adjusted.sources[source] : custom.adjusted.properties) || {}
        return name in values ? values[name] : own
    }
    // Gives the reviewer's own scenario another; the round's, or none, takes it back.
    function adjust(source, name, own, value) {
        if (busy || marking || !isCustom)
            return
        // A note on show is of the data as it was: from here on it is another.
        if (store.shown)
            useNote()
        const next = JSON.parse(JSON.stringify(custom.adjusted))
        const values = source ? (next.sources[source] = next.sources[source] || {}) : next.properties
        if (value === undefined || JSON.stringify(value) === JSON.stringify(own))
            delete values[name]
        else
            values[name] = value
        if (source && Object.keys(values).length === 0)
            delete next.sources[source]
        setCustom(custom.from, next)
    }
    // Makes the reviewer's own scenario that of `from` with the values `adjusted`, or with none.
    // Returns whether it was another.
    function setCustom(from, adjusted) {
        const next = JSON.parse(JSON.stringify({ from: from, adjusted: {
            properties: (adjusted || {}).properties || {}, sources: (adjusted || {}).sources || {} } }))
        if (JSON.stringify(next) === JSON.stringify(custom))
            return false
        session.customise(from, next.adjusted.sources)
        store.setCustom(next)
        return true
    }
    // Goes to it from one of the round's, starting anew from that one; when it had started from
    // there already, as it was left.
    function customiseFrom(from) {
        if (busy || marking)
            return
        if (custom.from !== from)
            setCustom(from)
        customOpen = true
        show(protoId, customId)
    }
    // Starts it from another of the round's, keeping the values given, but for those the other
    // has already, or has no place for.
    function startFrom(from) {
        if (busy || marking || from === custom.from)
            return
        if (store.shown)
            useNote()
        const kept = (values, theirs) => {
            const result = {}
            for (const name in values) {
                if (name in theirs && typeof values[name] === typeof theirs[name]
                    && JSON.stringify(values[name]) !== JSON.stringify(theirs[name]))
                    result[name] = values[name]
            }
            return result
        }
        const next = { properties: kept(custom.adjusted.properties, (scenarios.find(s => s.id === from) || {}).properties || {}),
                       sources: {} }
        for (const source of session.sources(from)) {
            const theirs = {}
            for (const field of source.fields)
                theirs[field.name] = field.value
            const fields = kept(custom.adjusted.sources[source.name] || {}, theirs)
            if (Object.keys(fields).length > 0)
                next.sources[source.name] = fields
        }
        setCustom(from, next)
    }
    function resetCustom() {
        if (busy || marking)
            return
        if (store.shown)
            useNote()
        setCustom(custom.from)
    }
    function countAdjusted(values) {
        return Object.keys(values.properties).length
            + Object.values(values.sources).reduce((sum, fields) => sum + Object.keys(fields).length, 0)
    }
    // Hands the data as it is now to the agent, as a scenario of the next round.
    function saveScenario(label) { store.addScenario(label, custom) }
    // Shows data saved so again.
    function showSaved(saved) {
        if (busy || marking)
            return
        hideNote()
        setCustom(saved.from, saved.adjusted)
        show(protoId, customId)
    }

    function toggleKeep() {
        if (protoId !== "")
            store.setSelected(protoId, !store.proto(protoId).selected)
    }

    // Where the app's window is, as the canvas of prototype `id` has it: the canvas itself when that
    // is the whole window, as it is for a web page, else one of a common size with the canvas in its
    // middle.
    function appWindow(id) {
        const own = canvasSize(id)
        const whole = canvas.window || isPage(prototypes[protoIndex(id)] || {})
        const width = whole ? own.width : Math.max(own.width, 1600)
        const height = whole ? own.height : Math.max(own.height, 980)
        return Qt.rect(-Math.round((width - own.width) / 2), -Math.round((height - own.height) / 2), width, height)
    }
    // The size prototype `id` is made at.
    function canvasSize(id) {
        const proto = prototypes[protoIndex(id)] || {}
        // One in the round may be none ("300px"), which a check tells.
        const size = (own, common, other) => own > 0 ? own : common > 0 ? common : other
        return Qt.size(size(proto.width, canvas.width, 400), size(proto.height, canvas.height, 300))
    }

    // What a new note is made on: what the stage shows at this moment. That is the picture of
    // the note on show if there is one, else the prototype, captured now. {capture} by name, and
    // on the reviewer's own scenario {from, adjusted}, its data then.
    function capture() {
        taking = pictured || stage.capture(store.imageName(viewKey))
        store.hide()
        return Object.assign({ capture: taking }, isCustom ? JSON.parse(JSON.stringify(custom)) : {})
    }
    // The note is made, or given up.
    function captured() {
        taking = ""
        session.keepCapture()
    }

    // Opens a note on the stage, going to its view first: its marks, over the prototype as it
    // was when they were made. The prototype itself is put back into that state behind its
    // picture, with the data the note was made on.
    function showNote(key, n) {
        const note = store.find(key, n)
        if (busy || marking || !note || store.isShown(key, n))
            return
        const view = key.split("|")
        if (view[1] === customId)
            setCustom(note.from, note.adjusted)
        if (key !== viewKey)
            select(view[0], view[1])
        store.show(key, n)
        stage.restoreCapture(pictured)
    }
    // Takes back the last change to the notes, or makes it again, and shows where it was.
    // `typing`: the note's field keeps the keyboard.
    function undo(typing) { if (!busy && !marking) follow(() => store.undo(), typing) }
    function redo(typing) { if (!busy && !marking) follow(() => store.redo(), typing) }
    function follow(change, typing) {
        const before = pictured
        const at = change()
        if (!at)
            return
        if (at.n === 0) {
            hideNote()
            if (at.key !== viewKey)
                show(at.key.split("|")[0], at.key.split("|")[1])
        } else if (at.key === viewKey && store.isShown(at.key, at.n) && pictured === before) {
            store.show(at.key, at.n)
        } else {
            store.hide()
            showNote(at.key, at.n)
        }
        if (typing && at.n > 0)
            store.requestFocus(at.key, at.n)
    }
    function hideNote() {
        taking = ""
        store.hide()
    }
    // The reviewer uses the prototype while a note is on show: it goes on from that state.
    function useNote() {
        stage.resumeCapture()
        hideNote()
    }

    // Puts a view on the stage. A new scenario's data goes into the host's sources first,
    // and the scenario changes before the prototype, so whatever the switch creates (a
    // prototype, the setup file) reads that scenario's data from its start.
    function select(nextProto, nextScenario) {
        hideNote()
        pointAt([])
        if (nextScenario === customId) {
            // Its first use starts from the scenario it was gone to from.
            if (custom.from === "")
                setCustom(scenarioId)
            session.customise(custom.from, custom.adjusted.sources)
        }
        if (nextScenario !== scenarioId)
            session.showScenario(nextScenario)
        scenarioId = nextScenario
        // The one side by side takes the place it leaves, so the two are never the same.
        if (nextProto === compareId)
            compareId = protoId
        protoId = nextProto
    }

    // Shows another view.
    function show(nextProto, nextScenario) {
        if (!busy && !marking && (nextProto !== protoId || nextScenario !== scenarioId))
            select(nextProto, nextScenario)
    }
    // One step back: out of the note and the tool.
    function stepBack() {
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
                stage.readPage(capture, () => stage.snapshot(session.picturePath(capture), ok => {
                    if (ok)
                        store.setCapture(k, capture)
                    picture()
                }))
            }
            const parts = k.split("|")
            // One on the reviewer's own scenario, with the data it was made on, too.
            const made = parts[1] === customId ? store.notes(k).find(note => !store.hasCapture(note)) : null
            const moved = made !== null && setCustom(made.from, made.adjusted)
            if (k === viewKey && !moved) {
                take()
            } else {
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
        leaving = false
        if (session.checking) {
            Qt.exit(1)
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
            session.showing(view[0], view[1])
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
