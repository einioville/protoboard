import QtQuick
import QtQuick3D

Item {
    id: root

    property bool night: false
    property real yaw: 30
    property real zoom: 1
    property bool open: false

    // As a kiosk's would: left alone, it turns itself back.
    Timer {
        id: idle
        interval: 2500
        onTriggered: home.start()
    }
    ParallelAnimation {
        id: home
        NumberAnimation { target: root; property: "yaw"; to: 30; duration: 600; easing.type: Easing.InOutCubic }
        NumberAnimation { target: root; property: "zoom"; to: 1; duration: 600; easing.type: Easing.InOutCubic }
    }

    View3D {
        anchors.fill: parent
        environment: SceneEnvironment {
            backgroundMode: SceneEnvironment.Color
            clearColor: root.night ? "#0b0e16" : "#39424f"
            antialiasingMode: SceneEnvironment.MSAA
        }

        Node {
            eulerRotation: Qt.vector3d(-25, 0, 0)
            PerspectiveCamera { z: 420 / root.zoom }
        }
        DirectionalLight {
            eulerRotation: Qt.vector3d(-40, -30, 0)
            brightness: root.night ? 0.4 : 1
        }
        Node {
            eulerRotation.y: root.yaw

            Model {
                source: "#Cube"
                scale: Qt.vector3d(1.6, 0.8, 1)
                materials: PrincipledMaterial { baseColor: "#e8903a"; roughness: 0.5 }
            }
            Model {
                source: "#Cube"
                y: 45
                pivot: Qt.vector3d(-50, 0, 0)
                x: -80
                scale: Qt.vector3d(1.6, 0.08, 1)
                eulerRotation.z: root.open ? 50 : 0
                Behavior on eulerRotation.z { NumberAnimation { duration: 400 } }
                materials: PrincipledMaterial { baseColor: "#4aa3df"; roughness: 0.5 }
            }
        }
    }

    DragHandler {
        target: null
        property real from: 0
        onActiveChanged: {
            if (active) {
                idle.stop()
                home.stop()
                from = root.yaw
            } else {
                idle.restart()
            }
        }
        onActiveTranslationChanged: if (active) root.yaw = from + activeTranslation.x * 0.6
    }
    WheelHandler {
        target: null
        onWheel: event => {
            root.zoom = Math.max(0.6, Math.min(2.5, root.zoom * Math.pow(1.2, event.angleDelta.y / 120)))
            idle.restart()
        }
    }

    Rectangle {
        anchors.left: parent.left
        anchors.bottom: parent.bottom
        anchors.margins: 12
        width: label.implicitWidth + 24
        height: 32
        radius: 6
        color: "#262b33"

        Text {
            id: label
            anchors.centerIn: parent
            text: root.open ? qsTr("Close the lid") : qsTr("Open the lid")
            color: "white"
            font.pixelSize: 14
        }
        TapHandler { onTapped: root.open = !root.open }
    }
}
