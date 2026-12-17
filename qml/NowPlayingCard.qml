import QtQuick
import QtQuick.Controls

// Карточка «Сейчас играет»: обложка, название, исполнитель, устройство и список устройств.
// Отдельный файл = отдельный QML-тип: в Main.qml он используется как NowPlayingCard { … }.
Rectangle {
    id: card
    required property PlayerController player

    width: 340
    implicitHeight: content.implicitHeight + 40
    radius: 16
    color: "#181818"
    border.color: "#282828"

    // Мягкое появление карточки: при visible = true прозрачность плавно идёт 0 → 1.
    opacity: visible ? 1 : 0
    Behavior on opacity { NumberAnimation { duration: 250 } }

    // Время в формате 3:07
    function formatTime(ms) {
        const totalSec = Math.floor(ms / 1000)
        const sec = totalSec % 60
        return Math.floor(totalSec / 60) + ":" + (sec < 10 ? "0" : "") + sec
    }

    Column {
        id: content
        anchors { left: parent.left; right: parent.right; top: parent.top; margins: 20 }
        spacing: 12

        Text {
            text: "Сейчас играет"
            color: "#b3b3b3"
            font.pixelSize: 12
            font.capitalization: Font.AllUppercase
            font.letterSpacing: 1.2
        }

        // Обложка. Image сам скачивает картинку по https-адресу из Spotify.
        Rectangle {
            width: parent.width
            height: width
            radius: 8
            color: "#282828"
            clip: true

            Image {
                id: cover
                anchors.fill: parent
                source: card.player.coverUrl
                fillMode: Image.PreserveAspectCrop
                asynchronous: true
                // Плавное проявление новой обложки, когда она загрузилась
                opacity: status === Image.Ready ? 1 : 0
                Behavior on opacity { NumberAnimation { duration: 300 } }
            }
            Text {
                anchors.centerIn: parent
                visible: cover.status !== Image.Ready
                text: "♪"
                color: "#535353"
                font.pixelSize: 64
            }
        }

        Text {
            width: parent.width
            text: card.player.hasPlayback ? (card.player.title || "Реклама или подкаст")
                                          : "Ничего не играет"
            color: "#ffffff"
            font.pixelSize: 18
            font.bold: true
            elide: Text.ElideRight
        }
        Text {
            width: parent.width
            visible: card.player.artists.length > 0
            text: card.player.artists
            color: "#b3b3b3"
            font.pixelSize: 14
            elide: Text.ElideRight
        }
        Text {
            visible: card.player.hasPlayback && card.player.durationMs > 0
            text: (card.player.isPlaying ? "▶  " : "⏸  ")
                  + card.formatTime(card.player.progressMs) + " / "
                  + card.formatTime(card.player.durationMs)
            color: "#b3b3b3"
            font.pixelSize: 13
        }
        Text {
            width: parent.width
            visible: card.player.hasPlayback
            text: "Устройство: " + card.player.deviceName
            color: "#1ed760"
            font.pixelSize: 13
            elide: Text.ElideRight
        }
        Text {
            width: parent.width
            text: card.player.deviceNames.length > 0
                  ? "Доступные устройства:\n  • " + card.player.deviceNames.join("\n  • ")
                  : "Нет устройств Spotify Connect. Открой Spotify на телефоне или компьютере."
            color: "#727272"
            font.pixelSize: 12
            wrapMode: Text.WordWrap
        }
        Text {
            width: parent.width
            visible: card.player.errorString.length > 0
            text: card.player.errorString
            color: "#f15e6c"
            font.pixelSize: 12
            wrapMode: Text.WordWrap
        }

        // Пока обновляем вручную; на этапе 5 будет автоматический опрос раз в секунду.
        Button {
            text: "Обновить"
            flat: true
            onClicked: card.player.refresh()
        }
    }
}
