pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// «Главная»: приветствие, большая карточка «Сейчас играет» и быстрый доступ к плейлистам.
Item {
    id: page
    required property PlayerController player
    required property LibraryController library
    required property string userName

    signal openPlaylist(int row)

    readonly property string greeting: {
        const h = new Date().getHours()
        return h < 5 ? "Доброй ночи" : h < 12 ? "Доброе утро" : h < 18 ? "Добрый день" : "Добрый вечер"
    }

    Flickable {
        id: flick
        anchors.fill: parent
        contentHeight: content.implicitHeight + 40
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}

        ColumnLayout {
            id: content
            x: Theme.padding + 8
            y: Theme.padding + 8
            width: flick.width - 2 * x
            spacing: 22

            Text {
                text: page.greeting + (page.userName ? ", " + page.userName : "")
                color: Theme.text
                font.pixelSize: 30
                font.bold: true
            }

            // ---------- Карточка «Сейчас играет» ----------
            Rectangle {
                id: hero
                Layout.fillWidth: true
                implicitHeight: 220
                radius: Theme.radiusLarge
                clip: true
                // Цвет фона — главный цвет обложки играющего трека; плавно перетекает при смене.
                // Пока цвет считается (или обложки нет) — запасной цвет по названию.
                property color mood: heroCover.ready ? heroCover.color : Theme.moodColor(page.player.title || "—")
                Behavior on mood { ColorAnimation { duration: Theme.slow } }
                CoverColor { id: heroCover; source: page.player.coverUrl }
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0; color: Qt.darker(hero.mood, 1.4) }
                    GradientStop { position: 1; color: Theme.surfaceHigh }
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.margins: 24
                    spacing: 24

                    CoverImage {
                        implicitWidth: 172
                        implicitHeight: 172
                        radius: Theme.radiusMedium
                        source: page.player.coverUrl
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 6
                        Row {
                            spacing: 8
                            Equalizer {
                                visible: page.player.isPlaying
                                playing: page.player.isPlaying
                                color: Theme.text
                                anchors.verticalCenter: parent.verticalCenter
                            }
                            Text {
                                text: page.player.isPlaying ? "СЕЙЧАС ИГРАЕТ" : (page.player.hasPlayback ? "НА ПАУЗЕ" : "ТИШИНА")
                                color: Qt.rgba(1, 1, 1, 0.75)
                                font.pixelSize: 11
                                font.letterSpacing: 1.5
                                font.bold: true
                            }
                        }
                        Text {
                            Layout.fillWidth: true
                            text: page.player.hasPlayback ? (page.player.title || "Реклама или подкаст")
                                                          : "Ничего не играет"
                            color: "white"
                            font.pixelSize: 32
                            font.bold: true
                            elide: Text.ElideRight
                        }
                        Text {
                            Layout.fillWidth: true
                            text: page.player.hasPlayback
                                  ? page.player.artists + (page.player.albumName ? "  ·  " + page.player.albumName : "")
                                  : "Откройте плейлист слева и дважды щёлкните по треку"
                            color: Qt.rgba(1, 1, 1, 0.75)
                            font.pixelSize: Theme.fontBody
                            elide: Text.ElideRight
                        }
                        Text {
                            visible: page.player.deviceName.length > 0
                            text: "на устройстве «" + page.player.deviceName + "»"
                            color: Qt.rgba(1, 1, 1, 0.55)
                            font.pixelSize: Theme.fontSmall
                        }
                        IconButton {
                            Layout.topMargin: 8
                            iconName: page.player.isPlaying ? "pause" : "play"
                            accent: true
                            size: 48
                            iconSize: 26
                            onClicked: page.player.togglePlay()
                        }
                    }
                }
            }

            // ---------- Быстрый доступ: первые 8 плейлистов плитками ----------
            Text {
                visible: page.library.playlists.count > 0
                text: "Ваши плейлисты"
                color: Theme.text
                font.pixelSize: Theme.fontH2 - 4
                font.bold: true
            }

            GridLayout {
                Layout.fillWidth: true
                columns: content.width > 900 ? 4 : 2
                columnSpacing: 12
                rowSpacing: 12

                Repeater {
                    model: page.library.playlists
                    delegate: AbstractButton {
                        id: tile
                        required property int index
                        required property string name
                        required property url imageUrl
                        visible: index < 8
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1   // все колонки одинаковой ширины
                        implicitHeight: 64
                        hoverEnabled: true

                        background: Rectangle {
                            radius: Theme.radiusMedium
                            color: tile.hovered ? Theme.hover : Theme.surfaceHigh
                            Behavior on color { ColorAnimation { duration: Theme.fast } }
                        }
                        contentItem: RowLayout {
                            spacing: 12
                            CoverImage {
                                implicitWidth: 64
                                implicitHeight: 64
                                radius: Theme.radiusMedium
                                source: tile.imageUrl
                            }
                            Text {
                                Layout.fillWidth: true
                                text: tile.name
                                color: Theme.text
                                font.pixelSize: Theme.fontBody
                                font.bold: true
                                elide: Text.ElideRight
                            }
                        }
                        onClicked: page.openPlaylist(tile.index)
                    }
                }
            }
        }
    }
}
