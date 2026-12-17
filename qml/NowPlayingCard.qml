import QtQuick
import QtQuick.Controls

// Карточка «Сейчас играет»: обложка, название, кнопки ⏮ ⏯ ⏭, прогресс, громкость, устройства.
// Отдельный файл = отдельный QML-тип: в Main.qml он используется как NowPlayingCard { … }.
// Логики здесь нет: только показываем свойства player и вызываем его методы.
Rectangle {
    id: card
    required property PlayerController player

    width: 360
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

    // Круглая кнопка с символом. `component` — маленький тип, объявленный прямо в этом файле.
    component RoundButton: AbstractButton {
        id: btn
        property int size: 40
        property bool accent: false
        implicitWidth: size
        implicitHeight: size

        contentItem: Text {
            text: btn.text
            color: btn.accent ? "#121212" : (btn.enabled ? "#ffffff" : "#535353")
            font.pixelSize: btn.size * 0.42
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
        background: Rectangle {
            radius: width / 2
            color: btn.accent ? "#ffffff" : (btn.hovered ? "#2a2a2a" : "transparent")
            Behavior on color { ColorAnimation { duration: 120 } }
        }
        // Нажатие — кнопка чуть «проседает», наведение — чуть растёт.
        scale: pressed ? 0.92 : (hovered ? 1.06 : 1.0)
        Behavior on scale { NumberAnimation { duration: 100 } }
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
            height: 220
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

        Column {
            width: parent.width
            spacing: 2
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
        }

        // --- Прогресс трека ---
        Column {
            width: parent.width
            visible: card.player.hasPlayback && card.player.durationMs > 0

            Slider {
                id: progress
                width: parent.width
                from: 0
                to: Math.max(1, card.player.durationMs)
                // Пока пользователь тянет ползунок, не перебиваем его значением из Spotify.
                // Обычная привязка `value: …` сломалась бы после первого перетаскивания,
                // поэтому обновляем значение вручную через Connections.
                Connections {
                    target: card.player
                    function onProgressChanged() {
                        if (!progress.pressed)
                            progress.value = card.player.progressMs
                    }
                }
                // Отпустили ползунок — перематываем.
                onPressedChanged: if (!pressed) card.player.seek(Math.round(value))
            }
            Row {
                width: parent.width
                Text {
                    width: parent.width / 2
                    text: card.formatTime(progress.pressed ? progress.value : card.player.progressMs)
                    color: "#b3b3b3"; font.pixelSize: 11
                }
                Text {
                    width: parent.width / 2
                    horizontalAlignment: Text.AlignRight
                    text: card.formatTime(card.player.durationMs)
                    color: "#b3b3b3"; font.pixelSize: 11
                }
            }
        }

        // --- Кнопки управления ---
        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 18

            RoundButton { text: "⏮"; onClicked: card.player.previous() }
            RoundButton {
                size: 52
                accent: true
                text: card.player.isPlaying ? "⏸" : "▶"
                onClicked: card.player.togglePlay()
            }
            RoundButton { text: "⏭"; onClicked: card.player.next() }
        }

        // --- Громкость (если устройство позволяет) ---
        Row {
            width: parent.width
            spacing: 8
            visible: card.player.volume >= 0

            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: "🔊"
                font.pixelSize: 14
            }
            Slider {
                id: volume
                width: parent.width - 30
                from: 0
                to: 100
                Connections {
                    target: card.player
                    function onStateChanged() {
                        if (!volume.pressed && card.player.volume >= 0)
                            volume.value = card.player.volume
                    }
                }
                onPressedChanged: if (!pressed) card.player.setVolume(Math.round(value))
            }
        }

        // --- Устройства Spotify Connect: клик — перенести воспроизведение туда ---
        Text {
            text: card.player.devices.length > 0 ? "Устройства" : "Нет устройств Spotify Connect.\nОткройте Spotify на телефоне или компьютере."
            color: "#727272"
            font.pixelSize: 12
        }
        Repeater {
            model: card.player.devices
            delegate: ItemDelegate {
                required property var modelData
                width: content.width
                height: 34
                contentItem: Text {
                    text: (modelData.isActive ? "▶  " : "     ") + modelData.name
                          + "  ·  " + modelData.type
                    color: modelData.isActive ? "#1ed760" : "#ffffff"
                    font.pixelSize: 13
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                }
                background: Rectangle {
                    radius: 6
                    color: parent.hovered ? "#2a2a2a" : "transparent"
                }
                onClicked: if (!modelData.isActive) card.player.transferTo(modelData.id)
            }
        }

        Text {
            width: parent.width
            visible: card.player.errorString.length > 0
            text: card.player.errorString
            color: "#f15e6c"
            font.pixelSize: 12
            wrapMode: Text.WordWrap
        }
    }
}
