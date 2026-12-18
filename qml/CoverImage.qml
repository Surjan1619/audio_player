import QtQuick
import QtQuick.Effects

// Cover with rounded corners, a placeholder icon and a smooth fade-in.
//
// How the corners are rounded: the image itself is rectangular. MultiEffect with a mask takes
// the image and keeps only what falls under the mask, a rectangle with a radius.
// The image and the mask are invisible (visible: false); only the effect's result is on screen.
Item {
    id: cover
    property url source
    property real radius: Theme.radiusSmall
    property string placeholderIcon: "music"
    property color placeholderColor: Theme.surfaceHigh

    readonly property bool ready: image.status === Image.Ready

    Rectangle {
        anchors.fill: parent
        radius: cover.radius
        color: cover.placeholderColor
        visible: !cover.ready

        Icon {
            anchors.centerIn: parent
            name: cover.placeholderIcon
            size: Math.min(parent.width, parent.height) * 0.42
            color: Theme.textFaint
        }
    }

    Image {
        id: image
        anchors.fill: parent
        source: cover.source
        fillMode: Image.PreserveAspectCrop
        asynchronous: true     // load and decode in the background so the window does not freeze
        // Keep an image the size of the item in memory (×2 for sharpness), not 640×640.
        sourceSize: Qt.size(Math.max(64, cover.width * 2), Math.max(64, cover.height * 2))
        visible: false
    }

    MultiEffect {
        anchors.fill: parent
        source: image
        maskEnabled: true
        maskSource: mask
        // A soft mask edge gives smooth corners without jaggies.
        maskThresholdMin: 0.5
        maskSpreadAtMin: 1.0
        opacity: cover.ready ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: Theme.normal } }
    }

    Item {
        id: mask
        anchors.fill: parent
        layer.enabled: true
        visible: false
        Rectangle {
            anchors.fill: parent
            radius: cover.radius
        }
    }
}
