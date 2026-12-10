import QtQuick

// What the reviewer has said so far: per prototype whether it is kept and its overall
// note, and per view (a prototype in a scenario) its numbered notes, each a pin or a
// drawing. Structural changes bump `rev`, which the views bind to; typing into a note
// does not, so a field being typed in is never rebuilt under the cursor.
QtObject {
    id: store

    required property var session

    signal restored()

    property int rev: 0
    property var protos: ({})
    property var views: ({})
    property string roundNote: ""

    // The note just added, so its field takes the keyboard.
    property string focusKey: ""
    property int focusN: 0

    // The drawing that new strokes join, per view, until its note gets text.
    property var openDrawing: ({})
    property var undoStacks: ({})
    // Snapshots are retaken only for views changed since their last one.
    property var viewRevs: ({})
    property var snapRevs: ({})

    readonly property Timer saveTimer: Timer {
        interval: 600
        onTriggered: store.session.saveDraft(store.draft())
    }

    function key(protoId, scenarioId) { return protoId + "|" + scenarioId }
    function snapshotName(viewKey) { return viewKey.replace(/[^A-Za-z0-9_-]+/g, "--") }

    function proto(id) { return protos[id] || { selected: false, note: "" } }
    function notes(viewKey) { return (views[viewKey] || []).slice() }
    function isOpen(viewKey, n) { return openDrawing[viewKey] === n }

    function noteCount(protoId) {
        let count = 0
        for (const k in views) {
            if (k.startsWith(protoId + "|"))
                count += views[k].length
        }
        return count + (proto(protoId).note.length > 0 ? 1 : 0)
    }

    function setSelected(id, selected) {
        ensureProto(id).selected = selected
        changed("")
    }
    function setProtoNote(id, text) {
        ensureProto(id).note = text
        saveTimer.restart()
    }
    function setRoundNote(text) {
        roundNote = text
        saveTimer.restart()
    }

    function setText(viewKey, n, text) {
        const note = find(viewKey, n)
        if (note) {
            note.text = text
            saveTimer.restart()
        }
    }

    function addStroke(viewKey, stroke) {
        const list = ensureView(viewKey)
        let note = find(viewKey, openDrawing[viewKey])
        if (!note || note.text.length > 0) {
            note = { n: list.length + 1, kind: "drawing", text: "", color: stroke.color, strokes: [] }
            list.push(note)
            openDrawing[viewKey] = note.n
            focusOn(viewKey, note.n)
        }
        note.strokes.push(stroke)
        stack(viewKey).push(note.n)
        changed(viewKey)
    }

    function addPin(viewKey, x, y, color) {
        const list = ensureView(viewKey)
        delete openDrawing[viewKey]
        const note = { n: list.length + 1, kind: "pin", text: "", color: color, x: x, y: y }
        list.push(note)
        stack(viewKey).push(note.n)
        focusOn(viewKey, note.n)
        changed(viewKey)
    }

    function closeDrawing(viewKey) {
        if (openDrawing[viewKey] !== undefined) {
            delete openDrawing[viewKey]
            changed(viewKey)
        }
    }

    function removeNote(viewKey, n) {
        views[viewKey] = (views[viewKey] || []).filter(note => note.n !== n)
        undoStacks[viewKey] = stack(viewKey).filter(m => m !== n)
        if (openDrawing[viewKey] === n)
            delete openDrawing[viewKey]
        renumber(viewKey)
        changed(viewKey)
    }

    function undo(viewKey) {
        const n = stack(viewKey).pop()
        const note = find(viewKey, n)
        if (!note)
            return
        if (note.kind === "drawing" && note.strokes.length > 1) {
            note.strokes.pop()
            changed(viewKey)
        } else {
            removeNote(viewKey, n)
        }
    }

    // Removes the strokes and pins within `radius` of (x, y).
    function eraseAt(viewKey, x, y, radius) {
        const near = (px, py) => (px - x) * (px - x) + (py - y) * (py - y) <= radius * radius
        let hit = false
        for (const note of ensureView(viewKey).slice()) {
            if (note.kind === "pin") {
                if (near(note.x, note.y)) {
                    removeNote(viewKey, note.n)
                    hit = true
                }
                continue
            }
            const kept = note.strokes.filter(s => {
                for (let i = 0; i + 1 < s.points.length; i += 2) {
                    if (near(s.points[i], s.points[i + 1]))
                        return false
                }
                return true
            })
            if (kept.length === note.strokes.length)
                continue
            hit = true
            if (kept.length === 0) {
                removeNote(viewKey, note.n)
            } else {
                note.strokes = kept
                changed(viewKey)
            }
        }
        return hit
    }

    // The box round a drawing's strokes, as [x, y, width, height].
    function bounds(note) {
        let x0 = Infinity, y0 = Infinity, x1 = -Infinity, y1 = -Infinity
        for (const s of note.strokes) {
            for (let i = 0; i + 1 < s.points.length; i += 2) {
                x0 = Math.min(x0, s.points[i]); x1 = Math.max(x1, s.points[i])
                y0 = Math.min(y0, s.points[i + 1]); y1 = Math.max(y1, s.points[i + 1])
            }
        }
        return [Math.round(x0), Math.round(y0), Math.round(x1 - x0), Math.round(y1 - y0)]
    }

    function isDirty(viewKey) { return (viewRevs[viewKey] || 0) !== (snapRevs[viewKey] || 0) }
    function markSnapped(viewKey) { snapRevs[viewKey] = viewRevs[viewKey] || 0 }
    function dirtyViews() {
        return Object.keys(views).filter(k => views[k].length > 0 && isDirty(k))
    }

    function draft() {
        return { format: "protoboard-draft/1", roundNote: roundNote, protos: protos, views: views }
    }

    function restore(saved) {
        if (!saved || saved.format !== "protoboard-draft/1")
            return
        protos = saved.protos || {}
        views = saved.views || {}
        roundNote = saved.roundNote || ""
        for (const k in views)
            viewRevs[k] = 1
        rev++
        restored()
    }

    // feedback.json: the round's prototypes in order, each with its views that have notes.
    function feedback(round, decision) {
        const result = {
            format: "protoboard-feedback/1",
            title: round.title || "",
            round: round.round || 1,
            decision: decision,
            roundNote: roundNote,
            prototypes: []
        }
        for (const p of round.prototypes || []) {
            const entry = { id: p.id, label: p.label || p.id, selected: proto(p.id).selected,
                            note: proto(p.id).note, views: [] }
            for (const s of scenarioIds(round)) {
                const k = key(p.id, s)
                const list = views[k] || []
                if (list.length === 0)
                    continue
                entry.views.push({
                    scenario: s,
                    image: snapRevs[k] !== undefined ? "feedback/" + snapshotName(k) + ".png" : "",
                    notes: list.map(note => note.kind === "pin"
                        ? { n: note.n, kind: "pin", text: note.text, at: [Math.round(note.x), Math.round(note.y)] }
                        : { n: note.n, kind: "drawing", text: note.text, box: bounds(note), color: note.color })
                })
            }
            result.prototypes.push(entry)
        }
        return result
    }

    function scenarioIds(round) {
        const list = round.scenarios || []
        return list.length > 0 ? list.map(s => s.id) : ["default"]
    }

    function ensureProto(id) {
        if (!protos[id])
            protos[id] = { selected: false, note: "" }
        return protos[id]
    }
    function ensureView(viewKey) {
        if (!views[viewKey])
            views[viewKey] = []
        return views[viewKey]
    }
    function stack(viewKey) {
        if (!undoStacks[viewKey])
            undoStacks[viewKey] = []
        return undoStacks[viewKey]
    }
    function find(viewKey, n) { return (views[viewKey] || []).find(note => note.n === n) }
    function focusOn(viewKey, n) {
        focusKey = viewKey
        focusN = n
    }

    // Keeps the numbers 1..n after a note goes, carrying the open drawing and undo along.
    function renumber(viewKey) {
        const map = {}
        views[viewKey].forEach((note, i) => { map[note.n] = i + 1; note.n = i + 1 })
        undoStacks[viewKey] = stack(viewKey).map(n => map[n])
        if (openDrawing[viewKey] !== undefined)
            openDrawing[viewKey] = map[openDrawing[viewKey]]
    }

    function changed(viewKey) {
        if (viewKey !== "")
            viewRevs[viewKey] = (viewRevs[viewKey] || 0) + 1
        rev++
        saveTimer.restart()
    }

    Component.onCompleted: restore(session.draft)
}
