import QtQuick

// The house's draw per grid phase over the last hour, with the main fuse's limit. It asks
// PowerHistory for the history each time it comes into view.
Rectangle {
    id: graph

    readonly property var colors: ["#35d0ff", "#ffc23d", "#ff6b9a"]
    readonly property var phases: PowerHistory.phases
    readonly property real fuse: PowerHistory.fuseLimit
    readonly property var range: {
        let t0 = Infinity, t1 = -Infinity, peak = 0
        for (const phase of phases) {
            for (const p of phase.points) {
                t0 = Math.min(t0, p[0])
                t1 = Math.max(t1, p[0])
                peak = Math.max(peak, p[1])
            }
        }
        return { t0: t0, t1: t1, peak: peak, hasData: t1 > t0 }
    }
    // The y axis: the peak with some air, in whole kilowatts.
    readonly property real yMax: Math.max(1000, Math.ceil(range.peak * 1.15 / 1000) * 1000)

    function watts(v) { return v >= 1000 ? (v / 1000).toFixed(1) + " kW" : Math.round(v) + " W" }

    implicitWidth: 560
    implicitHeight: 300
    radius: 16
    color: "#1c2027"
    border.color: "#2c313a"

    Component.onCompleted: PowerHistory.request()
    onVisibleChanged: if (visible) PowerHistory.request()
    onPhasesChanged: plot.requestPaint()
    onYMaxChanged: plot.requestPaint()
    onFuseChanged: plot.requestPaint()

    Text {
        x: 18; y: 16
        text: ("Grid power" + (PowerHistory.site ? " · " + PowerHistory.site : "")).toUpperCase()
        color: "#8d95a3"
        font.pixelSize: 13
        font.letterSpacing: 1
    }

    Row {
        anchors.right: parent.right
        anchors.rightMargin: 18
        y: 14
        spacing: 16
        Repeater {
            model: graph.phases
            Row {
                required property var modelData
                required property int index
                spacing: 6
                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    width: 8; height: 8; radius: 4
                    color: graph.colors[index % graph.colors.length]
                }
                Text {
                    readonly property var last: modelData.points.length > 0 ? modelData.points[modelData.points.length - 1] : null
                    text: modelData.label + "  " + (last ? graph.watts(last[1]) : "–")
                    color: "white"
                    font.pixelSize: 13
                }
            }
        }
    }

    Item {
        id: area
        anchors.fill: parent
        anchors.leftMargin: 64
        anchors.rightMargin: 18
        anchors.topMargin: 50
        anchors.bottomMargin: 34

        Repeater {
            model: 3
            Text {
                required property int index
                anchors.right: parent.left
                anchors.rightMargin: 10
                y: area.height * (1 - index / 2) - height / 2
                text: graph.watts(graph.yMax * index / 2)
                color: "#5f6673"
                font.pixelSize: 11
            }
        }

        Canvas {
            id: plot
            anchors.fill: parent
            onPaint: {
                const ctx = getContext("2d")
                ctx.reset()
                ctx.lineWidth = 1
                ctx.strokeStyle = "#2c313a"
                for (let k = 0; k <= 2; ++k) {
                    const gy = Math.round(height * k / 2) + 0.5
                    ctx.beginPath(); ctx.moveTo(0, gy); ctx.lineTo(width, gy); ctx.stroke()
                }
                const r = graph.range
                if (!r.hasData)
                    return
                const px = t => (t - r.t0) / (r.t1 - r.t0) * width
                const py = v => height - Math.max(0, v) / graph.yMax * height
                if (graph.fuse > 0 && graph.fuse <= graph.yMax) {
                    ctx.strokeStyle = "#ff4f5e"
                    ctx.beginPath()
                    for (let dx = 0; dx < width; dx += 10) {
                        ctx.moveTo(dx, py(graph.fuse)); ctx.lineTo(Math.min(width, dx + 6), py(graph.fuse))
                    }
                    ctx.stroke()
                }
                ctx.lineWidth = 2
                ctx.lineJoin = "round"
                graph.phases.forEach((phase, i) => {
                    ctx.strokeStyle = graph.colors[i % graph.colors.length]
                    ctx.beginPath()
                    phase.points.forEach((p, j) => j === 0 ? ctx.moveTo(px(p[0]), py(p[1])) : ctx.lineTo(px(p[0]), py(p[1])))
                    ctx.stroke()
                })
            }
        }

        Text {
            visible: graph.fuse > 0 && graph.fuse <= graph.yMax && graph.range.hasData
            anchors.right: parent.right
            y: parent.height - graph.fuse / graph.yMax * parent.height - height - 2
            text: "fuse " + graph.watts(graph.fuse)
            color: "#ff4f5e"
            font.pixelSize: 11
        }
        Text {
            visible: graph.range.hasData
            anchors.top: parent.bottom
            anchors.topMargin: 8
            text: "−" + Math.round((graph.range.t1 - graph.range.t0) / 60000) + " min"
            color: "#5f6673"
            font.pixelSize: 11
        }
        Text {
            visible: graph.range.hasData
            anchors.top: parent.bottom
            anchors.topMargin: 8
            anchors.right: parent.right
            text: "now"
            color: "#5f6673"
            font.pixelSize: 11
        }
        Text {
            anchors.centerIn: parent
            visible: !graph.range.hasData
            text: PowerHistory.loading ? "Loading…" : "No history yet"
            color: "#8d95a3"
            font.pixelSize: 15
        }
    }
}
