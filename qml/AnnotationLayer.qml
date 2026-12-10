import QtQuick
import QtQuick.Shapes

// The reviewer's drawings and pins over one view, in the component's own pixels so a
// snapshot carries them at full size. Takes input only while drawing, pinning or
// erasing; in "use" mode it lets every press through to the component.
Item {
    id: overlay

    required property Review review
    required property string viewKey
    property bool editable: true

    readonly property Store store: review.store
    readonly property var notes: {
        store.rev
        return store.notes(viewKey)
    }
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

    Repeater {
        model: overlay.notes

        Item {
            id: noteItem

            required property var modelData
            readonly property bool isPin: modelData.kind === "pin"
            // A pin's spot, or where its drawing's first stroke starts.
            readonly property point anchor: isPin ? Qt.point(modelData.x, modelData.y)
                                                  : Qt.point(modelData.strokes[0].points[0], modelData.strokes[0].points[1])

            anchors.fill: parent

            Repeater {
                model: noteItem.isPin ? [] : noteItem.modelData.strokes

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

            NoteBadge {
                n: noteItem.modelData.n
                pin: noteItem.isPin
                color: noteItem.modelData.color
                active: overlay.store.isOpen(overlay.viewKey, noteItem.modelData.n)
                        || (overlay.store.editingKey === overlay.viewKey && overlay.store.editingN === noteItem.modelData.n)
                x: noteItem.isPin ? noteItem.anchor.x : Math.min(overlay.width - width - 2, Math.max(2, noteItem.anchor.x - width - 2))
                y: noteItem.isPin ? noteItem.anchor.y - height : Math.min(overlay.height - height - 2, Math.max(2, noteItem.anchor.y - height - 2))
            }
        }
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

    MouseArea {
        anchors.fill: parent
        // Not while a snapshot of this view is being taken: it is of the notes as they were.
        enabled: overlay.editable && overlay.review.mode !== "use" && !overlay.review.busy
        preventStealing: true
        cursorShape: overlay.review.mode === "pin" ? Qt.PointingHandCursor : Qt.CrossCursor

        onPressed: mouse => {
            const mode = overlay.review.mode
            if (mode === "draw") {
                overlay.endLive()
                overlay.live = [mouse.x, mouse.y]
                overlay.liveTail = [Qt.point(mouse.x, mouse.y)]
            }
            else if (mode === "pin")
                overlay.store.addPin(overlay.viewKey, mouse.x, mouse.y, overlay.review.pen)
            else if (mode === "erase")
                overlay.store.eraseAt(overlay.viewKey, mouse.x, mouse.y, 10)
        }
        onPositionChanged: mouse => {
            const mode = overlay.review.mode
            if (mode === "draw" && overlay.live.length > 0) {
                const n = overlay.live.length
                const dx = mouse.x - overlay.live[n - 2], dy = mouse.y - overlay.live[n - 1]
                if (dx * dx + dy * dy >= 4) {
                    const point = Qt.point(mouse.x, mouse.y)
                    overlay.live.push(mouse.x, mouse.y)
                    if (overlay.liveTail.length >= 64) {
                        overlay.liveChunks.push(liveChunk.createObject(overlay, { points: overlay.liveTail }))
                        overlay.liveTail = [overlay.liveTail[overlay.liveTail.length - 1], point]
                    } else {
                        overlay.liveTail.push(point)
                        overlay.liveTailChanged()
                    }
                }
            } else if (mode === "erase") {
                overlay.store.eraseAt(overlay.viewKey, mouse.x, mouse.y, 10)
            }
        }
        onReleased: {
            if (overlay.live.length === 0)
                return
            // A tap leaves a dot.
            const points = overlay.live.length > 2 ? overlay.live : overlay.live.concat([overlay.live[0] + 0.5, overlay.live[1]])
            overlay.store.addStroke(overlay.viewKey, { color: overlay.review.pen.toString(), width: overlay.review.penWidth, points: points })
            overlay.endLive()
        }
        onCanceled: overlay.endLive()
    }
}
