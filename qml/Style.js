.pragma library

// The reviewer's own look: neutral and dark, so the component under review is the only
// thing in colour.
var window = "#0f1114"
var panel = "#171a1f"
var raised = "#1f232a"
var hover = "#262b33"
var line = "#2b3038"
var text = "#e7e9ee"
// Both are text too: 4.5 : 1 or more on every background above, `hover` aside.
var dim = "#a4abb9"
var faint = "#878e9c"
// What cannot be pressed now.
var off = "#5f6673"
var accent = "#7ea6ff"
var keep = "#43d08f"
var danger = "#ff6b6b"
var warn = "#ffc23d"

// Pens, in the order the palette shows them.
var pens = ["#ff4f5e", "#ffc23d", "#35d0ff", "#ffffff"]
var thinPen = 3
var thickPen = 8

var radius = 10
var smallRadius = 6
var gap = 12
var font = 14
var smallFont = 12
var titleFont = 17

// Where the badge of a pin at (x, y) goes: up and to the right of its spot, or to the left or
// down where the canvas, `width` wide, ends, so all of it is on the picture. As
// noteimage.cpp has it.
var pinSize = 24
function pinBadge(x, y, width) {
    var tipRight = x + pinSize > width && x >= pinSize
    var tipTop = y < pinSize
    return { x: tipRight ? x - pinSize : x, y: tipTop ? y : y - pinSize, tipRight: tipRight, tipTop: tipTop }
}

// The frame round an element whose box is [x, y, width, height]: outside it, so it covers nothing
// of it, but where the canvas ends. As noteimage.cpp has it, and the badge.
var elementLine = 2
function elementFrame(box, width, height) {
    var x = Math.max(0, box[0] - elementLine), y = Math.max(0, box[1] - elementLine)
    return { x: x, y: y, width: Math.min(width, box[0] + box[2] + elementLine) - x,
             height: Math.min(height, box[1] + box[3] + elementLine) - y }
}
// Where the badge of such a frame goes (a note's first), as pinBadge(): over its left end, or under it where the
// canvas ends, and in it only where that does too.
function elementBadge(frame, width, height) {
    var over = frame.y >= pinSize
    var under = !over && frame.y + frame.height + pinSize <= height
    var tipRight = frame.x + pinSize > width && frame.x >= pinSize
    return { x: tipRight ? frame.x - pinSize : frame.x, y: over ? frame.y - pinSize : under ? frame.y + frame.height : frame.y,
             tipRight: tipRight, tipTop: !over }
}
