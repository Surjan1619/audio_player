import QtQuick

// Cover with a smooth change: the new image loads "off screen" and, once ready,
// fades in over the old one with a slight "zoom" (scale 0.85 → 1), while the old one fades out.
// Without this the cover would flash a placeholder on every track change while the new one loads.
Item {
    id: root
    property url source
    property real radius: Theme.radiusSmall

    property int current: 0       // which of the two images is shown now: 0 = a, 1 = b
    property int pending: -1      // which one is waiting to load before it fades in

    function showWhenReady(index) {
        const img = index === 0 ? a : b
        // An empty URL (nothing playing) never "loads", so show the placeholder right away.
        if (img.ready || img.source.toString() === "")
            current = index
        else
            pending = index
    }

    onSourceChanged: {
        const next = current === 0 ? 1 : 0
        const img = next === 0 ? a : b
        if (img.source !== source)
            img.source = source
        showWhenReady(next)
    }

    CoverImage {
        id: a
        anchors.fill: parent
        radius: root.radius
        opacity: root.current === 0 ? 1 : 0
        scale: root.current === 0 ? 1 : 0.85
        Behavior on opacity { NumberAnimation { duration: 380 } }
        Behavior on scale { NumberAnimation { duration: 480; easing.type: Easing.OutBack } }
        onReadyChanged: if (ready && root.pending === 0) { root.pending = -1; root.current = 0 }
    }
    CoverImage {
        id: b
        anchors.fill: parent
        radius: root.radius
        opacity: root.current === 1 ? 1 : 0
        scale: root.current === 1 ? 1 : 0.85
        Behavior on opacity { NumberAnimation { duration: 380 } }
        Behavior on scale { NumberAnimation { duration: 480; easing.type: Easing.OutBack } }
        onReadyChanged: if (ready && root.pending === 1) { root.pending = -1; root.current = 1 }
    }
}
