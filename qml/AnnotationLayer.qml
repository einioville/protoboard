import QtQuick
import QtQuick.Shapes
import "Style.js" as Style

// The marks of the note on show over one view, in the component's own pixels: what a note's
// image has too (noteimage.cpp draws them the same), and what a pick would take. Takes input while
// drawing, pinning, picking or erasing; in "use" mode every press goes through to the component.
Item {
    id: overlay

    required property Review review
    required property string viewKey
    // Screen pixels to one of the component's: what a hand can aim at stays the same.
    property real viewScale: 1
    // What the stage shows of the canvas and round it, as the canvas has it.
    property rect sight

    readonly property Store store: review.store
    readonly property var note: store.shownKey === viewKey ? store.shown : null
    readonly property bool isDrawing: note !== null && note.kind === "drawing"
    // The frames round the elements the note is of, none when it is of none.
    readonly property var frames: {
        store.rev
        return note !== null && note.kind === "element" ? note.elements.map(e => Style.elementFrame(e.box, width, height)) : []
    }
    // Where the note's badge is, at the first of them; null for a drawing, which has none.
    readonly property var badge: frames.length > 0 ? Style.elementBadge(frames[0], width, height)
                               : note !== null && note.kind === "pin" ? Style.pinBadge(note.x, note.y, width) : null
    readonly property var strokes: {
        store.rev
        return isDrawing ? note.strokes.slice() : []
    }
    // What the drawing under way is made on (Review.capture()).
    property var made: null
    // The stroke under the pointer, as flat x, y pairs, growing in place. It is drawn in
    // chunks: every 64 points the chunk drawn so far becomes a Shape of its own, so a move
    // redraws only the last chunk, however long the stroke.
    property var live: []
    property var liveTail: []
    property var liveChunks: []
    // The pick under way, from the press until the note has what it took: {key, x, y}, `onto`, the
    // number of the note it adds to, or what a new one is `made` on, `found`, null until it is
    // known, `boxed`, when it is a drag, and `over`, once the button is up.
    property var picking: null
    // The box that drag has made, null when there is none, and the elements it takes so far.
    property var box: null
    property var swept: []

    function endLive() {
        for (const chunk of liveChunks)
            chunk.destroy()
        liveChunks = []
        live = []
        liveTail = []
    }

    function polyline(points) {
        const out = []
        for (let i = 0; i + 1 < points.length; i += 2)
            out.push(Qt.point(points[i], points[i + 1]))
        return out
    }

    // A press at (x, y) to pick the element there, or the one stepped out to from there, or with
    // a drag those a box touches. `adding`: to the note on show, if that is of elements.
    function beginPick(x, y, adding) {
        const held = review.steppedTo
        const onto = adding && frames.length > 0 ? note.n : 0
        const pick = { key: viewKey, x: x, y: y, onto: onto, made: onto > 0 ? null : review.capture(), found: null, boxed: false, over: false }
        picking = pick
        review.stage.elementsAt(x, y, elements => {
            // A web page answers a moment later, by when it may be a drag, or given up.
            if (picking !== pick || pick.boxed)
                return
            review.pointAt(elements, held)
            pick.found = review.pointed ? [review.pointed] : []
            finishPick()
        })
    }
    // The pointer went to (x, y) with the button down.
    function dragPick(x, y) {
        const pick = picking
        if (!pick || (!pick.boxed && Math.hypot(x - pick.x, y - pick.y) * viewScale < 6))
            return
        if (!pick.boxed) {
            pick.boxed = true
            review.pointAt([])
        }
        const left = Math.max(0, Math.min(x, pick.x)), top = Math.max(0, Math.min(y, pick.y))
        box = Qt.rect(left, top, Math.max(1, Math.min(width, Math.max(x, pick.x)) - left), Math.max(1, Math.min(height, Math.max(y, pick.y)) - top))
        pick.found = null
        sweep(pick)
    }
    // Asks what the box takes: once more when it has changed by the time a web page answers.
    function sweep(pick) {
        pick.changed = true
        if (pick.asked)
            return
        pick.changed = false
        pick.asked = true
        review.stage.elementsWithin(box, elements => {
            if (picking !== pick)
                return
            pick.asked = false
            swept = elements
            if (pick.changed) {
                sweep(pick)
                return
            }
            pick.found = elements
            finishPick()
        })
    }
    // Once the button is up and what was picked is known, makes the note, or adds to the one on show.
    function finishPick() {
        const pick = picking
        if (!pick || !pick.over || pick.found === null)
            return
        endPick()
        // The reviewer may have gone on before a web page answered.
        if (viewKey !== pick.key || review.busy || (pick.onto > 0 ? !store.isShown(pick.key, pick.onto) : review.taking !== pick.made.capture))
            return
        const elements = pick.found.map(e => Object.assign({}, e, { source: review.stage.sourceOf(e) }))
        if (pick.onto > 0)
            store.joinElements(elements, !pick.boxed)
        else if (elements.length > 0)
            store.addElements(pick.key, elements, review.pen, pick.made)
        if (pick.onto === 0)
            review.captured()
    }
    function endPick() {
        picking = null
        box = null
        swept = []
        review.pointAt([])
    }

    // The component may move under a pointer that does not.
    Timer {
        running: hand.aiming
        interval: 250
        repeat: true
        onTriggered: hand.look()
    }

    // Cut at the canvas, as they are in the note's image.
    Item {
        id: ink
        anchors.fill: parent
        clip: true

        Repeater {
            model: overlay.strokes

            Shape {
                required property var modelData
                anchors.fill: parent
                preferredRendererType: Shape.CurveRenderer

                ShapePath {
                    strokeColor: modelData.color
                    strokeWidth: modelData.width
                    fillColor: "transparent"
                    capStyle: ShapePath.RoundCap
                    joinStyle: ShapePath.RoundJoin
                    PathPolyline { path: overlay.polyline(modelData.points) }
                }
            }
        }

        Shape {
            anchors.fill: parent
            visible: overlay.liveTail.length > 0
            preferredRendererType: Shape.CurveRenderer

            ShapePath {
                strokeColor: overlay.review.pen
                strokeWidth: overlay.review.penWidth
                fillColor: "transparent"
                capStyle: ShapePath.RoundCap
                joinStyle: ShapePath.RoundJoin
                PathPolyline { path: overlay.liveTail }
            }
        }
    }

    Repeater {
        model: overlay.frames

        Rectangle {
            required property var modelData
            x: modelData.x
            y: modelData.y
            width: modelData.width
            height: modelData.height
            color: "transparent"
            border.width: Style.elementLine
            border.color: overlay.note ? overlay.note.color : "transparent"
        }
    }

    NoteBadge {
        visible: overlay.badge !== null
        n: overlay.note ? overlay.note.n : 0
        pin: true
        color: overlay.note ? overlay.note.color : "transparent"
        readonly property var place: overlay.badge || { x: 0, y: 0 }
        x: place.x
        y: place.y
        tipRight: !!place.tipRight
        tipTop: !!place.tipTop
    }

    Component {
        id: liveChunk
        Shape {
            id: chunk
            property var points: []
            anchors.fill: parent
            preferredRendererType: Shape.CurveRenderer

            ShapePath {
                strokeColor: overlay.review.pen
                strokeWidth: overlay.review.penWidth
                fillColor: "transparent"
                capStyle: ShapePath.RoundCap
                joinStyle: ShapePath.RoundJoin
                PathPolyline { path: chunk.points }
            }
        }
    }

    // What the box takes so far.
    Repeater {
        model: overlay.swept

        Rectangle {
            required property var modelData
            x: modelData.box[0] - border.width
            y: modelData.box[1] - border.width
            width: modelData.box[2] + 2 * border.width
            height: modelData.box[3] + 2 * border.width
            color: Qt.alpha(Style.accent, 0.16)
            border.width: 1.5 * aim.unit
            border.color: Style.accent
        }
    }

    // The element a press would take, with its name, or the box of a drag, with what it takes: as
    // thick and as large on the screen however far the stage is zoomed.
    Item {
        id: aim

        readonly property var element: overlay.review.mode === "pick" ? overlay.review.pointed : null
        readonly property rect place: overlay.box !== null ? overlay.box
            : element ? Qt.rect(element.box[0], element.box[1], element.box[2], element.box[3]) : Qt.rect(0, 0, 0, 0)
        readonly property real unit: 1 / overlay.viewScale

        visible: overlay.box !== null || element !== null
        x: place.x
        y: place.y
        width: place.width
        height: place.height

        Rectangle {
            anchors.fill: parent
            anchors.margins: overlay.box !== null ? 0 : -border.width
            color: Qt.alpha(Style.accent, overlay.box !== null ? 0.06 : 0.16)
            border.width: (overlay.box !== null ? 1 : 1.5) * aim.unit
            border.color: Style.accent
        }
        Rectangle {
            readonly property real room: 4 * aim.unit
            readonly property real tall: height * aim.unit + room

            visible: aimText.text.length > 0
            // Over it, else under it, else in it, wherever the stage has room.
            x: Math.max(overlay.sight.left, Math.min(aim.x, overlay.sight.right - width * aim.unit)) - aim.x
            y: aim.y - overlay.sight.top >= tall ? -tall
             : overlay.sight.bottom - aim.y - aim.height >= tall ? aim.height + room : overlay.sight.top - aim.y + room
            width: aimText.implicitWidth + 12
            height: aimText.implicitHeight + 6
            scale: aim.unit
            transformOrigin: Item.TopLeft
            radius: 4
            color: Style.accent

            Text {
                id: aimText
                anchors.centerIn: parent
                text: overlay.swept.length > 1 ? qsTr("%1 elements").arg(overlay.swept.length)
                    : overlay.swept.length > 0 ? overlay.review.elementName(overlay.swept[0])
                    : aim.element ? qsTr("%1 · %2 × %3").arg(overlay.review.elementName(aim.element))
                                        .arg(Math.round(aim.element.box[2])).arg(Math.round(aim.element.box[3])) : ""
                textFormat: Text.PlainText
                color: Style.window
                font.pixelSize: Style.smallFont
                font.weight: Font.DemiBold
            }
        }
    }

    // Looking at a note ends with the first press or turn of the wheel, which goes on to the
    // component, in the state the note shows.
    MouseArea {
        anchors.fill: parent
        enabled: overlay.review.mode === "use" && overlay.note !== null && !overlay.review.busy
        acceptedButtons: Qt.AllButtons
        onPressed: mouse => {
            mouse.accepted = false
            overlay.review.useNote()
        }
        onWheel: wheel => {
            wheel.accepted = false
            overlay.review.useNote()
        }
    }

    MouseArea {
        id: hand

        // The pointer is over the canvas to pick an element. One just picked is left to be seen
        // until the pointer moves on.
        readonly property bool aiming: containsMouse && overlay.review.mode === "pick" && enabled && !pressed && !picked
        property bool picked: false
        function look() {
            overlay.review.stage.elementsAt(mouseX, mouseY, elements => {
                if (hand.aiming)
                    overlay.review.pointAt(elements)
            })
        }

        anchors.fill: parent
        // Not while the notes' images are being written: they are of the notes as they were.
        enabled: overlay.review.mode !== "use" && !overlay.review.busy
        hoverEnabled: overlay.review.mode === "pick"
        preventStealing: true
        cursorShape: overlay.review.mode === "pin" || overlay.review.mode === "pick" ? Qt.PointingHandCursor
                   : overlay.review.mode === "erase" && !overlay.store.shown ? Qt.ForbiddenCursor : Qt.CrossCursor

        onAimingChanged: if (!aiming && overlay.picking === null) overlay.review.pointAt([])
        // Turned, it scrolls the component: no longer under the picture of a note then.
        onWheel: wheel => {
            wheel.accepted = false
            picked = false
            if (overlay.review.mode === "pick" && overlay.note !== null)
                overlay.review.useNote()
        }

        onPressed: mouse => {
            const mode = overlay.review.mode
            overlay.review.marking = true
            if (mode === "draw") {
                overlay.endLive()
                overlay.made = overlay.store.joins(overlay.viewKey) ? null : overlay.review.capture()
                overlay.live = [mouse.x, mouse.y]
                overlay.liveTail = [Qt.point(mouse.x, mouse.y)]
            } else if (mode === "pin") {
                overlay.store.addPin(overlay.viewKey, mouse.x, mouse.y, overlay.review.pen, overlay.review.capture())
                overlay.review.captured()
            } else if (mode === "pick") {
                overlay.beginPick(mouse.x, mouse.y, mouse.modifiers & Qt.ControlModifier)
                picked = true
            } else if (mode === "erase") {
                overlay.store.beginErasing()
                overlay.store.eraseAt(mouse.x, mouse.y, 10 / overlay.viewScale, overlay.width, overlay.height)
            }
        }
        onPositionChanged: mouse => {
            const mode = overlay.review.mode
            if (mode === "draw" && overlay.live.length > 0) {
                const n = overlay.live.length
                const dx = mouse.x - overlay.live[n - 2], dy = mouse.y - overlay.live[n - 1]
                if (dx * dx + dy * dy >= 4 / (overlay.viewScale * overlay.viewScale)) {
                    const point = Qt.point(mouse.x, mouse.y)
                    overlay.live.push(mouse.x, mouse.y)
                    if (overlay.liveTail.length >= 64) {
                        overlay.liveChunks.push(liveChunk.createObject(ink, { points: overlay.liveTail }))
                        overlay.liveTail = [overlay.liveTail[overlay.liveTail.length - 1], point]
                    } else {
                        overlay.liveTail.push(point)
                        overlay.liveTailChanged()
                    }
                }
            } else if (mode === "pick" && pressed) {
                overlay.dragPick(mouse.x, mouse.y)
            } else if (mode === "pick") {
                picked = false
                look()
            } else if (mode === "erase") {
                overlay.store.eraseAt(mouse.x, mouse.y, 10 / overlay.viewScale, overlay.width, overlay.height)
            }
        }
        onReleased: {
            overlay.review.marking = false
            overlay.store.endErasing()
            if (overlay.picking) {
                overlay.picking.over = true
                overlay.finishPick()
            }
            if (overlay.live.length === 0)
                return
            // A tap leaves a dot.
            const points = overlay.live.length > 2 ? overlay.live : overlay.live.concat([overlay.live[0] + 0.5, overlay.live[1]])
            overlay.store.addStroke(overlay.viewKey, { color: overlay.review.pen.toString(), width: overlay.review.penWidth, points: points },
                                    overlay.made)
            overlay.endLive()
            overlay.review.captured()
        }
        onCanceled: {
            overlay.review.marking = false
            overlay.store.endErasing()
            overlay.endLive()
            overlay.endPick()
            overlay.review.captured()
        }
    }
}
