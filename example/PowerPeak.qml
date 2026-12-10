import QtQuick

// The highest draw on any phase in the last hour, amber when it came near the main fuse.
// Reads the same PowerHistory as the graph, and asks for it the same way.
StatusTile {
    readonly property real peak: {
        let max = 0
        for (const phase of PowerHistory.phases) {
            for (const p of phase.points)
                max = Math.max(max, p[1])
        }
        return max
    }

    title: "Peak, last hour"
    value: PowerHistory.phases.length > 0 ? (peak / 1000).toFixed(1) : "–"
    unit: "kW"
    warning: PowerHistory.fuseLimit > 0 && peak > 0.8 * PowerHistory.fuseLimit

    Component.onCompleted: PowerHistory.request()
}
