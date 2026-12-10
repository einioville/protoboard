import QtQuick

// What the reviewer has said so far: per prototype whether it is kept and its overall
// note, and per view (a prototype in a scenario) its numbered notes, each a pin or a
// drawing. Changes to the notes bump `rev`, which the views bind to; keeping a prototype,
// or its overall note going from empty to not, bumps `protoRev` instead, so no note row is
// rebuilt for it. Typing into a note bumps neither, so a field being typed in is never
// rebuilt under the cursor.
QtObject {
    id: store

    required property var session

    signal restored()

    property int rev: 0
    property int protoRev: 0
    property var protos: ({})
    property var views: ({})
    property string roundNote: ""

    // The note just added, whose field takes the keyboard once its row is built: asked
    // for once, and taken by that row (takeFocus()).
    property var focusRequest: null
    // The note whose field has the keyboard, so its badge on the stage lights up.
    property string editingKey: ""
    property int editingN: 0
    // Why the draft could not be saved, "" while it can.
    property string saveError: ""

    // The drawing that new strokes join, per view, until its note gets text.
    property var openDrawing: ({})
    property var undoStacks: ({})
    // Snapshots are retaken only for views changed since their last one.
    property var viewRevs: ({})
    property var snapRevs: ({})
    // What the draft on disk says of the snapshots: snapRevs as last saved.
    property var savedSnapRevs: ({})

    // The draft is saved once the reviewer pauses, and at least every few seconds while
    // they do not, so a crash during a long note loses little.
    readonly property Timer saveTimer: Timer {
        interval: 600
        onTriggered: store.save()
    }
    readonly property Timer saveDeadline: Timer {
        interval: 4000
        onTriggered: store.save()
    }

    function key(protoId, scenarioId) { return protoId + "|" + scenarioId }
    function snapshotName(viewKey) { return viewKey.replace(/[^A-Za-z0-9_-]+/g, "--") }

    // Own entries only: an id such as "constructor" must not find an inherited member.
    function proto(id) { return Object.prototype.hasOwnProperty.call(protos, id) ? protos[id] : { selected: false, note: "" } }
    function notes(viewKey) { return (views[viewKey] || []).slice() }
    function isOpen(viewKey, n) { return openDrawing[viewKey] === n }
    function canUndo(viewKey) { return (undoStacks[viewKey] || []).length > 0 }
    function isEditing(viewKey, n) { return editingKey === viewKey && editingN === n }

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
        protoRev++
        scheduleSave()
    }
    function setProtoNote(id, text) {
        const proto = ensureProto(id)
        const counted = proto.note.length > 0
        proto.note = text
        // It counts as a note once it has text: only then do the counts change.
        if (counted !== (text.length > 0))
            protoRev++
        scheduleSave()
    }
    function setRoundNote(text) {
        roundNote = text
        scheduleSave()
    }

    function setText(viewKey, n, text) {
        const note = find(viewKey, n)
        if (note) {
            note.text = text
            scheduleSave()
        }
    }

    // True once for the note that asked for the keyboard; the row that takes it ends
    // the request, so a row rebuilt later does not take it again.
    function takeFocus(viewKey, n) {
        if (!focusRequest || focusRequest.key !== viewKey || focusRequest.n !== n)
            return false
        focusRequest = null
        return true
    }
    function wantsFocus(viewKey, n) {
        return !!focusRequest && focusRequest.key === viewKey && focusRequest.n === n
    }
    function setEditing(viewKey, n) {
        editingKey = viewKey
        editingN = n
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

    // "#rrggbb" for a colour however it comes: a QML color would go into the draft as an
    // object of its parts.
    function colorText(color) {
        if (typeof color === "string")
            return color
        if (color && typeof color.r === "number" && color.toString === Object.prototype.toString)
            return Qt.rgba(color.r, color.g, color.b, color.a === undefined ? 1 : color.a).toString()
        return String(color)
    }

    function addPin(viewKey, x, y, color) {
        const list = ensureView(viewKey)
        delete openDrawing[viewKey]
        const note = { n: list.length + 1, kind: "pin", text: "", color: colorText(color), x: x, y: y }
        list.push(note)
        stack(viewKey).push(note.n)
        focusOn(viewKey, note.n)
        changed(viewKey)
    }

    // Ends the drawing new strokes join. Only its badge changes, not what the view
    // shows, so a snapshot taken before stays good.
    function closeDrawing(viewKey) {
        if (openDrawing[viewKey] !== undefined) {
            delete openDrawing[viewKey]
            rev++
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

    function isDirty(viewKey) { return snapRevs[viewKey] === undefined || viewRevs[viewKey] !== snapRevs[viewKey] }
    function viewRev(viewKey) { return viewRevs[viewKey] || 0 }
    // A snapshot of the view is about to replace the one on disk: the draft on disk stops
    // claiming the old one first, so a crash between the two writes never pairs notes with
    // the wrong image. False when that draft could not be saved: the image must then stay.
    function beginSnapshot(viewKey) {
        delete snapRevs[viewKey]
        if (savedSnapRevs[viewKey] !== undefined)
            save()
        return savedSnapRevs[viewKey] === undefined
    }
    // The snapshot on disk shows the view at revision `rev` (taken when the grab began; a
    // later change leaves the view dirty). Saved at once, so a restored draft knows which
    // snapshots still match its notes.
    function markSnapped(viewKey, rev) {
        snapRevs[viewKey] = rev
        save()
    }
    // No snapshot shows the view: feedback.json names no image for it.
    function markUnsnapped(viewKey) {
        delete snapRevs[viewKey]
        scheduleSave()
    }
    function dirtyViews() {
        return Object.keys(views).filter(k => views[k].length > 0 && isDirty(k))
    }

    function draft() {
        return { format: "protoboard-draft/1", roundNote: roundNote, protos: protos, views: views,
                 viewRevs: viewRevs, snapRevs: snapRevs }
    }

    function scheduleSave() {
        saveTimer.restart()
        if (!saveDeadline.running)
            saveDeadline.start()
    }
    function save() {
        saveTimer.stop()
        saveDeadline.stop()
        saveError = session.saveDraft(JSON.stringify(draft()))
        if (saveError.length === 0)
            savedSnapRevs = Object.assign({}, snapRevs)
    }

    // A view's snapshot is kept from the draft's review when it is still on disk and was
    // taken of the notes the draft has; any other view is snapshotted again.
    function restore(saved) {
        if (!saved || saved.format !== "protoboard-draft/1")
            return
        protos = saved.protos || {}
        views = saved.views || {}
        roundNote = saved.roundNote || ""
        const savedRevs = saved.viewRevs || {}
        const savedSnaps = saved.snapRevs || {}
        savedSnapRevs = Object.assign({}, savedSnaps)
        for (const k in views) {
            for (const note of views[k]) {
                note.color = colorText(note.color)
                if (note.kind === "drawing") {
                    for (const stroke of note.strokes)
                        stroke.color = colorText(stroke.color)
                }
            }
            viewRevs[k] = typeof savedRevs[k] === "number" ? savedRevs[k] : 1
            if (savedSnaps[k] === viewRevs[k] && session.hasSnapshot(snapshotName(k)))
                snapRevs[k] = savedSnaps[k]
        }
        rev++
        protoRev++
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
        if (!Object.prototype.hasOwnProperty.call(protos, id))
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
        focusRequest = { key: viewKey, n: n }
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
        viewRevs[viewKey] = (viewRevs[viewKey] || 0) + 1
        rev++
        scheduleSave()
    }

    Component.onCompleted: restore(session.draft)
}
