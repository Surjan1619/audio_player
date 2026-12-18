pragma ComponentBehavior: Bound
import QtQuick

// Три «прыгающие» полоски — значок «этот трек сейчас играет».
// Когда playing = false, полоски замирают.
Row {
    id: eq
    property bool playing: true
    property color color: Theme.accent

    spacing: 2
    height: 14
    width: 13

    Repeater {
        model: 3
        Rectangle {
            id: barItem
            required property int index
            width: 3
            radius: 1
            color: eq.color
            height: 5
            y: eq.height - height   // растём снизу вверх

            // У каждой полоски свой темп — так движение выглядит «живым».
            SequentialAnimation on height {
                running: eq.playing
                loops: Animation.Infinite
                NumberAnimation { to: 14; duration: 280 + barItem.index * 110; easing.type: Easing.InOutSine }
                NumberAnimation { to: 4; duration: 320 + barItem.index * 90; easing.type: Easing.InOutSine }
            }
        }
    }
}
