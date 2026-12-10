import QtQuick
import "Style.js" as Style

// The review's state that every layout shares: the round, which prototype and scenario
// the stage shows, the drawing tool, and the way out (a submit, or a closed window).
QtObject {
    id: review

    required property var session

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

    readonly property Store store: Store { session: review.session }

    readonly property Timer settle: Timer {
        property var then
        interval: 450
        onTriggered: then()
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

    // Puts a view on the stage. A new scenario's data goes into the host's sources first,
    // so whatever the switch creates (a prototype, the setup file) reads that data.
    function select(nextProto, nextScenario) {
        if (nextScenario !== scenarioId)
            session.showScenario(nextScenario)
        protoId = nextProto
        scenarioId = nextScenario
    }

    // Shows another view, snapshotting the one left first if its notes changed.
    function show(nextProto, nextScenario) {
        if (busy || (nextProto === protoId && nextScenario === scenarioId))
            return
        const leaving = viewKey
        const go = () => {
            store.closeDrawing(leaving)
            select(nextProto, nextScenario)
        }
        if (stage && store.views[leaving] && store.views[leaving].length > 0 && store.isDirty(leaving)) {
            busy = true
            stage.snapshot(session.snapshotPath(store.snapshotName(leaving)), () => {
                store.markSnapped(leaving)
                busy = false
                go()
            })
        } else {
            go()
        }
    }

    // Snapshots every view whose notes changed since its last snapshot, one at a time
    // on the stage, then writes feedback.json and ends the review.
    function submit(decision) {
        if (busy)
            return
        busy = true
        const queue = store.dirtyViews()
        const total = queue.length
        const next = () => {
            if (queue.length === 0) {
                busyText = ""
                finished = true
                session.finish(store.feedback(round, decision), 0)
                return
            }
            const k = queue.shift()
            busyText = qsTr("Saving snapshots %1 / %2").arg(total - queue.length).arg(total)
            const parts = k.split("|")
            select(parts[0], parts[1])
            settle.then = () => stage.snapshot(session.snapshotPath(store.snapshotName(k)), () => {
                store.markSnapped(k)
                next()
            })
            settle.restart()
        }
        next()
    }

    // Renders every prototype in every scenario into check/, so the agent can look at
    // each before a review, then reports which did not load or had bad data, and ends
    // the app.
    function check() {
        busy = true
        const queue = []
        for (const p of prototypes) {
            for (const s of scenarios)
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
            select(view[0], view[1])
            settle.interval = 1500
            settle.then = () => {
                const path = session.checkPath(store.snapshotName(store.key(view[0], view[1])))
                const error = [stage.errorFor(view[0]), session.sourceErrors(view[1])]
                    .filter(e => e.length > 0).join("\n")
                stage.snapshot(path, () => {
                    views.push({ prototype: view[0], scenario: view[1], image: path, error: error })
                    next()
                })
            }
            settle.restart()
        }
        next()
    }

    // A closed window: what was said so far reaches the agent, marked cancelled.
    function cancel() {
        if (session.checking) {
            Qt.exit(1)
            return
        }
        if (finished)
            return
        finished = true
        session.saveDraft(store.draft())
        session.finish(store.feedback(round, "cancelled"), 2)
    }
}
