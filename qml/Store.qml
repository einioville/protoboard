import QtQuick
import "Style.js" as Style

// What the reviewer has said so far: per prototype whether it is kept and its overall
// note, and per view (a prototype in a scenario) its numbered notes, each a pin, elements or
// a drawing, with the capture it was made on (Session::capture()). The stage shows one note at
// a time, or none.
//
// Changes to the notes bump `rev`, which the views bind to; keeping a prototype, or its
// overall note going from empty to not, bumps `protoRev` instead, so no note row is rebuilt
// for it. Typing into a note bumps neither, so a field being typed in is never rebuilt under
// the cursor.
//
// Every change to the notes can be undone and redone, whichever view it was in: `past` and
// `future` hold, for each, the notes of its view as they were before it.
QtObject {
    id: store

    required property var session

    signal restored()

    property int rev: 0
    property int protoRev: 0
    property var protos: ({})
    property var views: ({})
    property string roundNote: ""
    // The reviewer's own scenario, {from, adjusted} (see Review.custom), and data of it they
    // want shown in the next round, each {label, from, adjusted}.
    property var custom: ({ from: "", adjusted: { properties: {}, sources: {} } })
    property var scenarios: []

    // Changes to take back and to make again, the latest last: {key, notes, n, then, typed}:
    // the view's notes on the other side of the change, the note it is about there and here
    // (0 when there is none), and whether it is only the note's text.
    property var past: []
    property var future: []
    readonly property bool canUndo: past.length > 0
    readonly property bool canRedo: future.length > 0
    // The note whose text is being typed: all of one visit to its field is one change.
    property var typing: null
    // A press of the eraser with its drag is one change too: null, else {kept} once it has one.
    property var gesture: null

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
    function setCustom(data) {
        custom = data
        scheduleSave()
    }
    function addScenario(label, data) {
        scenarios = scenarios.concat([Object.assign({ label: label }, JSON.parse(JSON.stringify(data)))])
        scheduleSave()
    }
    function removeScenario(index) {
        scenarios = scenarios.filter((_, i) => i !== index)
        scheduleSave()
    }

    // The view's notes as they are now, apart from what later changes do to them. A stroke
    // never changes once it is drawn, so its points are shared.
    function snapshot(viewKey) {
        return notes(viewKey).map(note => Object.assign({}, note, note.strokes ? { strokes: note.strokes.slice() } : {}))
    }
    // Called before each change to a view's notes: it is about note `n` before and `then` after.
    function remember(viewKey, n, then, typed) {
        typing = typed ? { key: viewKey, n: n } : null
        if (gesture && gesture.kept) {
            past[past.length - 1].then = then
            return
        }
        past = past.slice(-199).concat([{ key: viewKey, notes: snapshot(viewKey), n: n, then: then, typed: !!typed }])
        future = []
        if (gesture)
            gesture.kept = true
    }
    // Puts back the notes a change left behind. Returns {key, n}: the view it was in and the
    // note to show for it, 0 for none; null when there was no change.
    function undo() {
        // Text typed and then taken back in the field itself left nothing to undo.
        while (past.length > 0) {
            const last = past[past.length - 1]
            const then = last.typed ? last.notes.find(note => note.n === last.n) : null
            if (!then || (find(last.key, last.n) || {}).text !== then.text)
                break
            past = past.slice(0, -1)
        }
        if (past.length === 0)
            return null
        const change = past[past.length - 1]
        past = past.slice(0, -1)
        future = future.concat([swap(change)])
        return { key: change.key, n: change.n }
    }
    function redo() {
        if (future.length === 0)
            return null
        const change = future[future.length - 1]
        future = future.slice(0, -1)
        past = past.concat([swap(change)])
        return { key: change.key, n: change.n }
    }
    function swap(change) {
        const back = { key: change.key, notes: snapshot(change.key), n: change.then, then: change.n, typed: change.typed }
        views[change.key] = change.notes
        typing = null
        joining = false
        changed()
        return back
    }

    function setText(viewKey, n, text) {
        const note = find(viewKey, n)
        if (!note || note.text === text)
            return
        if (!typing || typing.key !== viewKey || typing.n !== n)
            remember(viewKey, n, n, true)
        // The drawing has said what it says: the next stroke starts another.
        if (note.text.length === 0 && text.length > 0 && isShown(viewKey, n))
            joining = false
        note.text = text
        scheduleSave()
    }

    // Asks for the keyboard for a note's field, whose row is about to be built anew.
    function requestFocus(viewKey, n) { focusRequest = { key: viewKey, n: n } }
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
        typing = null
        joining = !!note && note.kind === "drawing"
    }
    function hide() { show("", 0) }

    // Whether a stroke on the view joins the drawing on show; else it starts one.
    function joins(viewKey) { return joining && shownKey === viewKey }

    // `made` is what a drawing the stroke starts is made on (Review.capture()).
    function addStroke(viewKey, stroke, made) {
        if (joins(viewKey)) {
            remember(viewKey, shownN, shownN)
            shown.strokes.push(stroke)
            // Its row is built anew: the keyboard goes back into its field.
            requestFocus(viewKey, shownN)
        } else {
            add(viewKey, Object.assign({ kind: "drawing", text: "", color: stroke.color, strokes: [stroke] }, made))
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

    function addPin(viewKey, x, y, color, made) {
        add(viewKey, Object.assign({ kind: "pin", text: "", color: colorText(color), x: x, y: y }, made))
        changed()
    }

    // A note on `elements`, each {path, id, type, text, source, box} (Session::elementsAt()).
    function addElements(viewKey, elements, color, made) {
        add(viewKey, Object.assign({ kind: "element", text: "", color: colorText(color), elements: elements.map(described) }, made))
        changed()
    }
    // Adds `elements` to those of the note on show. With `toggle`, one it has goes instead.
    function joinElements(elements, toggle) {
        const key = shownKey, n = shownN
        const has = element => shown.elements.some(e => e.path === element.path)
        const kept = toggle ? shown.elements.filter(e => !elements.some(element => element.path === e.path)) : shown.elements
        const added = elements.filter(element => !has(element)).map(described)
        if (kept.length < shown.elements.length || added.length > 0)
            keepElements(kept.concat(added))
        // Its row is built anew: the keyboard goes back into its field.
        if (isShown(key, n))
            requestFocus(key, n)
    }
    // Leaves the note on show these elements; without any it goes.
    function keepElements(elements) {
        if (elements.length === 0) {
            removeNote(shownKey, shownN)
            return
        }
        remember(shownKey, shownN, shownN)
        shown.elements = elements
        changed()
    }

    // A new note, put on show with the keyboard in its field.
    function add(viewKey, note) {
        const list = ensureView(viewKey)
        note.n = list.length + 1
        remember(viewKey, 0, note.n)
        list.push(note)
        show(viewKey, note.n)
        requestFocus(viewKey, note.n)
    }

    // Removes a note; the others keep the numbers 1..n.
    function removeNote(viewKey, n) {
        remember(viewKey, n, 0)
        views[viewKey] = (views[viewKey] || []).filter(note => note.n !== n)
        views[viewKey].forEach((note, i) => note.n = i + 1)
        if (isShown(viewKey, n))
            hide()
        else if (shownKey === viewKey && shownN > n)
            shownN--
        changed()
    }

    function beginErasing() { gesture = { kept: false } }
    function endErasing() { gesture = null }

    // How far (x, y) is from the line from (ax, ay) to (bx, by).
    function distance(x, y, ax, ay, bx, by) {
        const dx = bx - ax, dy = by - ay
        const length = dx * dx + dy * dy
        const t = length > 0 ? Math.max(0, Math.min(1, ((x - ax) * dx + (y - ay) * dy) / length)) : 0
        return Math.hypot(x - ax - t * dx, y - ay - t * dy)
    }

    // Removes the strokes of the drawing on show, its elements by their frames, or the pin, within
    // `radius` of (x, y), on a canvas of `width` by `height`. The badge is the first element's.
    function eraseAt(x, y, radius, width, height) {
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
        const half = Style.pinSize / 2
        const pinHit = pin => {
            const badge = Style.pinBadge(pin.x, pin.y, width)
            return distance(x, y, pin.x, pin.y, badge.x + half, badge.y + half) <= half
        }
        const frameHit = (element, i) => {
            const f = Style.elementFrame(element.box, width, height)
            const badge = Style.elementBadge(f, width, height)
            return (i === 0 && Math.hypot(x - badge.x - half, y - badge.y - half) <= half)
                || hit({ width: Style.elementLine, points: [f.x, f.y, f.x + f.width, f.y, f.x + f.width, f.y + f.height,
                                                            f.x, f.y + f.height, f.x, f.y] })
        }
        if (shown.kind === "element") {
            const left = shown.elements.filter((element, i) => !frameHit(element, i))
            if (left.length < shown.elements.length)
                keepElements(left)
            return
        }
        const kept = shown.kind === "drawing" ? shown.strokes.filter(s => !hit(s)) : pinHit(shown) ? [] : [shown]
        if (kept.length === 0) {
            removeNote(shownKey, shownN)
        } else if (shown.kind === "drawing" && kept.length < shown.strokes.length) {
            remember(shownKey, shownN, shownN)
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
        return Object.assign({ format: "protoboard-draft/1", roundNote: roundNote, protos: protos, views: views,
                               scenarios: scenarios }, custom.from !== "" ? { custom: custom } : {})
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
        // Before any row is made of them.
        for (const k in saved.views) {
            for (const note of saved.views[k]) {
                note.color = colorText(note.color)
                // From before a note had more than one.
                if (note.kind === "element" && !note.elements) {
                    note.elements = [Object.assign({}, note.element, { box: note.box })]
                    delete note.element
                    delete note.box
                }
                if (note.kind === "drawing") {
                    for (const stroke of note.strokes)
                        stroke.color = colorText(stroke.color)
                }
            }
        }
        protos = saved.protos || {}
        views = saved.views || {}
        roundNote = saved.roundNote || ""
        scenarios = saved.scenarios || []
        if (saved.custom)
            custom = { from: saved.custom.from, adjusted: Object.assign({ properties: {}, sources: {} }, saved.custom.adjusted) }
        past = []
        future = []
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
        if (scenarios.length > 0)
            result.scenarios = scenarios.map(s => Object.assign({ label: s.label }, given(s)))
        for (const p of round.prototypes || []) {
            const entry = { id: p.id, label: p.label || p.id, selected: proto(p.id).selected,
                            note: proto(p.id).note, views: [] }
            for (const s of scenarioIds(round).concat(["custom"])) {
                const k = key(p.id, s)
                const list = views[k] || []
                if (list.length === 0)
                    continue
                entry.views.push({ scenario: s, notes: list.map(note => {
                    const name = imageName(k) + "--" + note.n
                    const said = { n: note.n, kind: note.kind, text: note.text,
                                   image: images.includes(name) ? "feedback/" + name + ".png" : "",
                                   state: note.capture ? "captures/" + note.capture + ".json" : "" }
                    if (s === "custom")
                        Object.assign(said, given(note))
                    if (note.kind === "pin")
                        return Object.assign(said, { at: [Math.round(note.x), Math.round(note.y)] })
                    if (note.kind === "element")
                        return Object.assign(said, { elements: note.elements.map(e => Object.assign({}, e, { box: e.box.map(Math.round) })),
                                                     color: note.color })
                    return Object.assign(said, { box: bounds(note), color: note.color })
                }) })
            }
            result.prototypes.push(entry)
        }
        return result
    }

    // An element without what there is nothing to say of.
    function described(element) {
        const said = { path: element.path, box: element.box }
        for (const name of ["id", "type", "text", "source"]) {
            if (element[name])
                said[name] = element[name]
        }
        return said
    }

    // The data of the reviewer's own scenario in `made`, {from, adjusted}, without what is empty.
    function given(made) {
        const parts = {}
        for (const part of ["properties", "sources"]) {
            if (Object.keys(made.adjusted[part] || {}).length > 0)
                parts[part] = made.adjusted[part]
        }
        return Object.assign({ from: made.from }, Object.keys(parts).length > 0 ? { adjusted: parts } : {})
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
