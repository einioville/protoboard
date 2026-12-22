import QtQuick
import "Style.js" as Style

// What the reviewer has said so far: per prototype whether it is kept and its overall
// note, and per view (a prototype in a scenario) its numbered notes, each a pin or a
// drawing, with the capture it was made on (Session::capture()). The stage shows one note at
// a time, or none.
//
// Changes to the notes bump `rev`, which the views bind to; keeping a prototype, or its
// overall note going from empty to not, bumps `protoRev` instead, so no note row is rebuilt
// for it. Typing into a note bumps neither, so a field being typed in is never rebuilt under
// the cursor.
QtObject {
    id: store

    required property var session

    signal restored()

    property int rev: 0
    property int protoRev: 0
    property var protos: ({})
    property var views: ({})
    property string roundNote: ""

    // The note just added or drawn on, whose field takes the keyboard once its row is built: asked
    // for once, and taken by that row (takeFocus()).
    property var focusRequest: null
    // The note on show, on the stage and lit in its row; none while shownKey is "".
    property string shownKey: ""
    property int shownN: 0
    readonly property var shown: {
        rev
        return find(shownKey, shownN) || null
    }
    // Whether new strokes join the drawing on show: a new one until its note gets text, and
    // one the reviewer opened again.
    property bool joining: false
    // Why the draft could not be saved, "" while it can.
    property string saveError: ""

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
    function imageName(viewKey) { return viewKey.replace(/[^A-Za-z0-9_-]+/g, "--") }

    // Own entries only: an id such as "constructor" must not find an inherited member.
    function proto(id) { return Object.prototype.hasOwnProperty.call(protos, id) ? protos[id] : { selected: false, note: "" } }
    function notes(viewKey) { return (views[viewKey] || []).slice() }
    function isShown(viewKey, n) { return shownKey === viewKey && shownN === n }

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
        if (proto(id).note === text)
            return
        const said = ensureProto(id)
        const counted = said.note.length > 0
        said.note = text
        // It counts as a note once it has text: only then do the counts change.
        if (counted !== (text.length > 0))
            protoRev++
        scheduleSave()
    }
    function setRoundNote(text) {
        if (roundNote === text)
            return
        roundNote = text
        scheduleSave()
    }

    function setText(viewKey, n, text) {
        const note = find(viewKey, n)
        if (!note || note.text === text)
            return
        // The drawing has said what it says: the next stroke starts another.
        if (note.text.length === 0 && text.length > 0 && isShown(viewKey, n))
            joining = false
        note.text = text
        scheduleSave()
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

    function show(viewKey, n) {
        const note = find(viewKey, n)
        shownKey = note ? viewKey : ""
        shownN = note ? n : 0
        joining = !!note && note.kind === "drawing"
    }
    function hide() { show("", 0) }

    // Whether a stroke on the view joins the drawing on show; else it starts one.
    function joins(viewKey) { return joining && shownKey === viewKey }

    // `capture` is what a drawing the stroke starts is made on.
    function addStroke(viewKey, stroke, capture) {
        if (joins(viewKey)) {
            shown.strokes.push(stroke)
            // Its row is built anew: the keyboard goes back into its field.
            focusRequest = { key: viewKey, n: shownN }
        } else {
            add(viewKey, { kind: "drawing", text: "", color: stroke.color, strokes: [stroke], capture: capture })
        }
        changed()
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

    function addPin(viewKey, x, y, color, capture) {
        add(viewKey, { kind: "pin", text: "", color: colorText(color), x: x, y: y, capture: capture })
        changed()
    }

    // A new note, put on show with the keyboard in its field.
    function add(viewKey, note) {
        const list = ensureView(viewKey)
        note.n = list.length + 1
        list.push(note)
        show(viewKey, note.n)
        focusRequest = { key: viewKey, n: note.n }
    }

    // Removes a note; the others keep the numbers 1..n.
    function removeNote(viewKey, n) {
        views[viewKey] = (views[viewKey] || []).filter(note => note.n !== n)
        views[viewKey].forEach((note, i) => note.n = i + 1)
        if (isShown(viewKey, n))
            hide()
        else if (shownKey === viewKey && shownN > n)
            shownN--
        changed()
    }

    // Takes back the last stroke of the drawing on show, or the note with its only one; not a
    // note with text, which would go with it for good. `typing`: in the note's field.
    function undo(typing) {
        if (!shown)
            return
        if (shown.kind === "drawing" && shown.strokes.length > 1) {
            shown.strokes.pop()
            if (typing)
                focusRequest = { key: shownKey, n: shownN }
            changed()
        } else if (shown.text.length === 0) {
            removeNote(shownKey, shownN)
        }
    }

    // How far (x, y) is from the line from (ax, ay) to (bx, by).
    function distance(x, y, ax, ay, bx, by) {
        const dx = bx - ax, dy = by - ay
        const length = dx * dx + dy * dy
        const t = length > 0 ? Math.max(0, Math.min(1, ((x - ax) * dx + (y - ay) * dy) / length)) : 0
        return Math.hypot(x - ax - t * dx, y - ay - t * dy)
    }

    // Removes the strokes of the drawing on show, or the pin, within `radius` of (x, y), on a
    // canvas `width` wide.
    function eraseAt(x, y, radius, width) {
        if (!shown)
            return
        const hit = stroke => {
            const p = stroke.points
            const reach = radius + stroke.width / 2
            for (let i = 0; i + 1 < p.length; i += 2) {
                const j = Math.min(i + 2, p.length - 2)
                if (distance(x, y, p[i], p[i + 1], p[j], p[j + 1]) <= reach)
                    return true
            }
            return false
        }
        const pinHit = pin => {
            const badge = Style.pinBadge(pin.x, pin.y, width)
            const half = Style.pinSize / 2
            return distance(x, y, pin.x, pin.y, badge.x + half, badge.y + half) <= half
        }
        const kept = shown.kind === "pin" ? (pinHit(shown) ? [] : [shown]) : shown.strokes.filter(s => !hit(s))
        if (kept.length === 0) {
            removeNote(shownKey, shownN)
        } else if (shown.kind === "drawing" && kept.length < shown.strokes.length) {
            shown.strokes = kept
            changed()
        }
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

    // The views with a note whose capture is not on disk: it could not be written when the
    // note was made, or the note is from before there were captures.
    function uncaptured() {
        return Object.keys(views).filter(k => views[k].some(note => !hasCapture(note)))
    }
    function hasCapture(note) { return !!note.capture && session.hasCapture(note.capture) }
    // Gives the view's notes without a capture this one.
    function setCapture(viewKey, capture) {
        for (const note of views[viewKey].filter(note => !hasCapture(note)))
            note.capture = capture
        changed()
    }

    function draft() {
        return { format: "protoboard-draft/1", roundNote: roundNote, protos: protos, views: views }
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
    }

    function restore(draft) {
        if (!draft || draft.format !== "protoboard-draft/1")
            return
        // Objects of its own: a list in one that came from C++ is a copy each time it is
        // read, and a stroke added to it would be lost.
        const saved = JSON.parse(JSON.stringify(draft))
        protos = saved.protos || {}
        views = saved.views || {}
        roundNote = saved.roundNote || ""
        for (const k in views) {
            for (const note of views[k]) {
                note.color = colorText(note.color)
                if (note.kind === "drawing") {
                    for (const stroke of note.strokes)
                        stroke.color = colorText(stroke.color)
                }
            }
        }
        rev++
        protoRev++
        restored()
    }

    // Every note, as {key, note, name}, `name` its image's: "<prototype>--<scenario>--<n>".
    function allNotes() {
        const all = []
        for (const k in views) {
            for (const note of views[k])
                all.push({ key: k, note: note, name: imageName(k) + "--" + note.n })
        }
        return all
    }

    // feedback.json: the round's prototypes in order, each with its views that have notes.
    // `images` has the names of the images written.
    function feedback(round, decision, images) {
        const result = {
            format: "protoboard-feedback/2",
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
                entry.views.push({ scenario: s, notes: list.map(note => {
                    const name = imageName(k) + "--" + note.n
                    const said = { n: note.n, kind: note.kind, text: note.text,
                                   image: images.includes(name) ? "feedback/" + name + ".png" : "",
                                   state: note.capture ? "captures/" + note.capture + ".json" : "" }
                    return Object.assign(said, note.kind === "pin" ? { at: [Math.round(note.x), Math.round(note.y)] }
                                                                   : { box: bounds(note), color: note.color })
                }) })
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
    function find(viewKey, n) { return (views[viewKey] || []).find(note => note.n === n) }

    function changed() {
        rev++
        scheduleSave()
    }

    Component.onCompleted: restore(session.draft)
}
