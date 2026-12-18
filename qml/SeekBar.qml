import QtQuick
import QtQuick.Controls

// Тонкий слайдер для прогресса трека и громкости.
// В покое — тонкая белая полоска; при наведении она становится акцентной и появляется «ручка».
Slider {
    id: bar
    hoverEnabled: true
    focusPolicy: Qt.NoFocus
    implicitHeight: 16
    padding: 0

    readonly property bool active: hovered || pressed

    // Плавно довести ползунок до v. Плеер сообщает позицию раз в 250 мс; если просто
    // присваивать value, полоска двигается заметными шажками. Маленький шаг вперёд проходим
    // анимацией за то же время — движение выглядит непрерывным. Большой скачок (перемотка,
    // новый трек) — сразу, без анимации. Пока пользователь тянет ползунок — не трогаем.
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

        Rectangle {   // заполненная часть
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
