import QtQuick
import Demo

// The tile itself, filled amber when low: it takes the scenario's properties as its own.
StatusTile {
    color: warning ? "#5a3d00" : "#1c2027"
    border.color: warning ? "#ffb020" : "#2c313a"
}
