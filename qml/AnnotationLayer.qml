import QtQuick
import QtQuick.Shapes
import "Style.js" as Style

// The marks of the note on show over one view, in the component's own pixels: what a note's
// image has too (noteimage.cpp draws them the same), and the element pointed at. Takes input while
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
    // The frame round the element the note is of, null when it is of none.
    readonly property var framed: note !== null && note.kind === "element" ? Style.elementFrame(note.box, width, height) : null
    // Where the note's badge is, null for a drawing, which has none.
    readonly property var badge: framed ? Style.elementBadge(framed, width, height)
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

    // Makes a note on the element at (x, y), or on the one stepped out to from there.
    function pick(x, y) {
        const key = viewKey
        const held = review.steppedTo
        const made = review.capture()
        review.stage.elementsAt(x, y, elements => {
            // A web page answers a moment later, by when the reviewer may have gone on.
            if (viewKey !== key || review.taking !== made.capture || review.busy)
                return
            review.pointAt(elements, held)
            const element = review.pointed
            if (element)
                store.addElement(key, Object.assign({}, element, { source: review.stage.sourceOf(element) }), review.pen, made)
            review.captured()
            review.pointAt([])
        })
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

    Rectangle {
        readonly property var frame: overlay.framed || { x: 0, y: 0, width: 0, height: 0 }

        visible: overlay.framed !== null
        x: frame.x
        y: frame.y
        width: frame.width
        height: frame.height
        color: "transparent"
        border.width: Style.elementLine
        border.color: overlay.note ? overlay.note.color : "transparent"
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

    // The element a press would take, with its name: as thick and as large on the screen
    // however far the stage is zoomed.
    Item {
        id: aim

        readonly property var element: overlay.review.mode === "pick" ? overlay.review.pointed : null
        readonly property real unit: 1 / overlay.viewScale

        visible: element !== null
        x: element ? element.box[0] : 0
        y: element ? element.box[1] : 0
        width: element ? element.box[2] : 0
        height: element ? element.box[3] : 0

        Rectangle {
            anchors.fill: parent
            anchors.margins: -border.width
            color: Qt.alpha(Style.accent, 0.16)
            border.width: 1.5 * aim.unit
            border.color: Style.accent
        }
        Rectangle {
            readonly property real room: 4 * aim.unit
            readonly property real tall: height * aim.unit + room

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
                text: aim.element ? qsTr("%1 · %2 × %3").arg(overlay.review.elementName(aim.element))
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
        readonly property bool aiming: containsMouse && overlay.review.mode === "pick" && enabled && !picked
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

        onAimingChanged: if (!aiming) overlay.review.pointAt([])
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
                overlay.pick(mouse.x, mouse.y)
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
            } else if (mode === "pick" && !pressed) {
                picked = false
                look()
            } else if (mode === "erase") {
                overlay.store.eraseAt(mouse.x, mouse.y, 10 / overlay.viewScale, overlay.width, overlay.height)
            }
        }
        onReleased: {
            overlay.review.marking = false
            overlay.store.endErasing()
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
            overlay.review.captured()
        }
    }
}
