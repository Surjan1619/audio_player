import QtQuick
import QtQuick.Controls

// Главное окно. Пока пустое — на этапе 6 здесь появятся боковая панель,
// контент и плеер-бар. Логики здесь не будет: только внешний вид и анимации.
ApplicationWindow {
    id: root
    width: 1000
    height: 640
    minimumWidth: 640
    minimumHeight: 400
    visible: true
    title: "Audio Player"
    color: "#121212"

    // Крестик окна не завершает программу, а прячет окно в трей.
    onClosing: (close) => {
        close.accepted = false
        root.hide()
    }

    Column {
        anchors.centerIn: parent
        spacing: 8

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: "Audio Player"
            color: "#ffffff"
            font.pixelSize: 32
            font.bold: true
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: "этап 1: каркас работает"
            color: "#b3b3b3"
            font.pixelSize: 14
        }
    }
}
