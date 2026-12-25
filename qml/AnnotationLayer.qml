import QtQuick
import QtQuick.Shapes
import "Style.js" as Style

// The marks of the note on show over one view, in the component's own pixels: what a note's
// image has too (noteimage.cpp draws them the same). Takes input while drawing, pinning or
// erasing; in "use" mode every press goes through to the component.
Item {
    id: overlay

    required property Review review
    required property string viewKey
    // Screen pixels to one of the component's: what a hand can aim at stays the same.
    property real viewScale: 1

    readonly property Store store: review.store
    readonly property var note: store.shownKey === viewKey ? store.shown : null
    readonly property bool isPin: note !== null && note.kind === "pin"
    readonly property var strokes: {
        store.rev
        return note && !isPin ? note.strokes.slice() : []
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

    NoteBadge {
        visible: overlay.isPin
        n: overlay.isPin ? overlay.note.n : 0
        pin: true
        color: overlay.isPin ? overlay.note.color : "transparent"
        readonly property var place: overlay.isPin ? Style.pinBadge(overlay.note.x, overlay.note.y, overlay.width) : { x: 0, y: 0 }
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
        anchors.fill: parent
        // Not while the notes' images are being written: they are of the notes as they were.
        enabled: overlay.review.mode !== "use" && !overlay.review.busy
        preventStealing: true
        cursorShape: overlay.review.mode === "pin" ? Qt.PointingHandCursor
                   : overlay.review.mode === "erase" && !overlay.store.shown ? Qt.ForbiddenCursor : Qt.CrossCursor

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
            } else if (mode === "erase") {
                overlay.store.beginErasing()
                overlay.store.eraseAt(mouse.x, mouse.y, 10 / overlay.viewScale, overlay.width)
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
            } else if (mode === "erase") {
                overlay.store.eraseAt(mouse.x, mouse.y, 10 / overlay.viewScale, overlay.width)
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
