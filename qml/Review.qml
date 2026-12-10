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
    property int penIndex: 0
    readonly property color pen: Style.pens[penIndex]
    property bool thick: false
    readonly property real penWidth: thick ? Style.thickPen : Style.thinPen
    property bool fit: true

    property bool comparing: false
    property string compareId: ""

    // The stage whose view is snapshotted; the layout sets it.
    property Item stage
    property bool busy: false
    property string busyText: ""
    property bool finished: false
    // The window was closed: the review ends as soon as what it is busy with is done.
    property bool closing: false
    // What went wrong that the reviewer should know: a submit that could not be written,
    // a snapshot that could not be saved. "" when nothing did.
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
    signal dataToggled()
    function toggleKeep() {
        if (protoId !== "")
            store.setSelected(protoId, !store.proto(protoId).selected)
    }

    // Puts a view on the stage. A new scenario's data goes into the host's sources first,
    // and the scenario changes before the prototype, so whatever the switch creates (a
    // prototype, the setup file) reads that scenario's data from its start.
    function select(nextProto, nextScenario) {
        if (nextScenario !== scenarioId)
            session.showScenario(nextScenario)
        scenarioId = nextScenario
        protoId = nextProto
    }

    // Snapshots the view `k` as the stage shows it into feedback/, then calls `done` with
    // whether it was saved. The notes cannot change meanwhile (`busy` locks them), and the
    // snapshot counts for the revision it began at.
    function snap(k, done) {
        store.closeDrawing(k)
        if (!store.beginSnapshot(k)) {
            // The draft still names the old image and could not be told otherwise.
            done(false)
            return
        }
        const rev = store.viewRev(k)
        stage.snapshot(session.snapshotPath(store.snapshotName(k)), ok => {
            if (ok)
                store.markSnapped(k, rev)
            else
                store.markUnsnapped(k)
            done(ok)
        })
    }
    function viewName(k) { return k.replace("|", " / ") }

    // Shows another view, snapshotting the one left first if its notes changed.
    function show(nextProto, nextScenario) {
        if (busy || (nextProto === protoId && nextScenario === scenarioId))
            return
        const leaving = viewKey
        if (stage && store.views[leaving] && store.views[leaving].length > 0 && store.isDirty(leaving)) {
            busy = true
            snap(leaving, ok => {
                busy = false
                if (!ok)
                    problem = qsTr("The snapshot of %1 could not be saved; it is taken again when you submit.").arg(viewName(leaving))
                if (closing)
                    cancel()
                else
                    select(nextProto, nextScenario)
            })
        } else {
            store.closeDrawing(leaving)
            select(nextProto, nextScenario)
        }
    }

    // The least time a view of prototype `id` takes to settle, in ms: its own `settle`,
    // else the round's, else none.
    function settleFor(id) {
        const proto = prototypes[protoIndex(id)] || {}
        return proto.settle !== undefined ? proto.settle : (round.settle || 0)
    }

    // Snapshots every view whose notes changed since its last snapshot, one at a time on
    // the stage (the one on show first, as the reviewer left it), then writes feedback.json
    // and ends the review with `exitCode`. When a snapshot could not be saved, a submit
    // stops once to say so, and goes on without it when asked again; when feedback.json
    // cannot be written, the review stays open to try again.
    property string missingAccepted: ""
    function conclude(decision, exitCode) {
        if (busy)
            return
        busy = true
        problem = ""
        const queue = store.dirtyViews().sort((a, b) => (b === viewKey) - (a === viewKey))
        const total = queue.length
        const missing = []
        const next = () => {
            if (queue.length === 0) {
                busyText = ""
                // A close while this ran wins: the window is going, the answer is cancelled.
                if (closing) {
                    decision = "cancelled"
                    exitCode = 2
                }
                const unsaved = store.dirtyViews()
                if (exitCode === 0 && unsaved.length > 0 && missingAccepted !== unsaved.join(",")) {
                    missingAccepted = unsaved.join(",")
                    problem = qsTr("The snapshots of %1 could not be saved. Submit again to send their notes without images.")
                        .arg(unsaved.map(viewName).join(", "))
                    busy = false
                    return
                }
                store.save()
                const failure = session.finish(store.feedback(round, decision), exitCode)
                if (failure.length > 0) {
                    problem = qsTr("feedback.json could not be written (%1). Your notes are kept; try again.").arg(failure)
                    busy = false
                    return
                }
                finished = true
                return
            }
            const k = queue.shift()
            busyText = qsTr("Saving snapshots %1 / %2").arg(total - queue.length).arg(total)
            const parts = k.split("|")
            if (k === viewKey) {
                snap(k, next)
                return
            }
            select(parts[0], parts[1])
            settle.start(() => snap(k, next), 1000, settleFor(parts[0]))
        }
        next()
    }
    function submit(decision) { conclude(decision, 0) }

    // A closed window: what was said so far reaches the agent, marked cancelled, with a
    // snapshot of each view whose notes changed since its last one. The window stays
    // until then (ReviewWindow defers the close).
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
                const path = session.checkPath(store.snapshotName(store.key(view[0], view[1])))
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
