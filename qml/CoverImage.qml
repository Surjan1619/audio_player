import QtQuick
import QtQuick.Effects

// Обложка со скруглёнными углами, заглушкой-иконкой и плавным появлением.
//
// Как скругляются углы: картинка сама по себе прямоугольная. MultiEffect с маской берёт
// картинку и оставляет только то, что попадает под маску — прямоугольник с radius.
// Картинка и маска невидимы (visible: false), на экране — только результат эффекта.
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
        asynchronous: true     // грузить и декодировать в фоне, окно не подвисает
        // Хранить в памяти картинку размером с элемент (×2 для чёткости), а не 640×640.
        sourceSize: Qt.size(Math.max(64, cover.width * 2), Math.max(64, cover.height * 2))
        visible: false
    }

    MultiEffect {
        anchors.fill: parent
        source: image
        maskEnabled: true
        maskSource: mask
        // Мягкий край маски — сглаженные скругления без «лесенки».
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
