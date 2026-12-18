import QtQuick
import QtQuick.Controls

// Thin slider for track progress and volume.
// At rest it is a thin white line; on hover it takes the accent colour and a "handle" appears.
Slider {
    id: bar
    hoverEnabled: true
    focusPolicy: Qt.NoFocus
    implicitHeight: 16
    padding: 0

    readonly property bool active: hovered || pressed

    // Smoothly move the slider to v. The player reports the position every 250 ms; simply
    // assigning value would make the bar move in visible steps. A small step forward is covered
    // by an animation of the same length, so the motion looks continuous. A big jump (seek,
    // new track) happens at once, without animation. While the user drags the slider, leave it alone.
    function glideTo(v) {
        if (pressed)
            return
        const step = v - value
        if (step > 0 && step < (to - from) * 0.05 + 1500) {
            glide.stop()
            glide.from = value
            glide.to = v
            glide.start()
        } else {
            glide.stop()
            value = v
        }
    }
    NumberAnimation { id: glide; target: bar; property: "value"; duration: 260 }
    onPressedChanged: if (pressed) glide.stop()

    background: Rectangle {
        x: bar.leftPadding
        y: bar.topPadding + bar.availableHeight / 2 - height / 2
        width: bar.availableWidth
        height: bar.active ? 5 : 4
        radius: height / 2
        color: Theme.hover

        Rectangle {   // the filled part
            width: bar.visualPosition * parent.width
            height: parent.height
            radius: height / 2
            color: bar.active ? Theme.accent : Theme.text
            Behavior on color { ColorAnimation { duration: Theme.fast } }
        }
    }

    handle: Rectangle {
        x: bar.leftPadding + bar.visualPosition * (bar.availableWidth - width)
        y: bar.topPadding + bar.availableHeight / 2 - height / 2
        width: 13
        height: 13
        radius: width / 2
        color: Theme.text
        opacity: bar.active ? 1 : 0
        scale: bar.pressed ? 1.15 : 1
        Behavior on opacity { NumberAnimation { duration: Theme.fast } }
        Behavior on scale { NumberAnimation { duration: Theme.fast } }
    }
}
