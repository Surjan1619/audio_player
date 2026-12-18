import QtQuick

// Обложка с плавной сменой: новая картинка грузится «за кадром» и, когда готова,
// проявляется поверх старой с лёгким «наездом» (scale 0.85 → 1), а старая гаснет.
// Без этого при смене трека обложка мигала бы заглушкой, пока грузится новая.
Item {
    id: root
    property url source
    property real radius: Theme.radiusSmall

    property int current: 0       // какая из двух картинок сейчас на виду: 0 = a, 1 = b
    property int pending: -1      // какая ждёт загрузки, чтобы проявиться

    function showWhenReady(index) {
        const img = index === 0 ? a : b
        // Пустой адрес (ничего не играет) не «загрузится» никогда — сразу показываем заглушку.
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
