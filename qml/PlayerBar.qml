pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Нижний плеер-бар: что играет (слева), управление и прогресс (по центру),
// устройства и громкость (справа).
Rectangle {
    id: bar
    required property PlayerController player

    implicitHeight: 88
    color: Theme.surface
    radius: Theme.radiusLarge

    // При смене трека информация слева «въезжает» заново.
    Connections {
        target: bar.player
        function onTrackChanged() { trackAnim.restart() }
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 14
        anchors.rightMargin: 18
        spacing: 16

        // ---------- Слева: обложка и название ----------
        RowLayout {
            id: info
            Layout.preferredWidth: bar.width * 0.28
            Layout.maximumWidth: bar.width * 0.28
            spacing: 12

            CoverImage {
                implicitWidth: 60
                implicitHeight: 60
                radius: Theme.radiusMedium
                source: bar.player.coverUrl
            }
            ColumnLayout {
                id: infoText
                Layout.fillWidth: true
                spacing: 2
                transform: Translate { id: infoShift }   // сдвиг для анимации «въезда»
                Text {
                    Layout.fillWidth: true
                    text: bar.player.hasPlayback ? (bar.player.title || "Реклама или подкаст")
                                                 : "Ничего не играет"
                    color: Theme.text
                    font.pixelSize: Theme.fontBody
                    font.bold: true
                    elide: Text.ElideRight
                }
                Text {
                    Layout.fillWidth: true
                    text: bar.player.hasPlayback ? bar.player.artists : "Выберите плейлист слева"
                    color: Theme.textDim
                    font.pixelSize: Theme.fontSmall
                    elide: Text.ElideRight
                }
            }

            ParallelAnimation {
                id: trackAnim
                NumberAnimation { target: infoText; property: "opacity"; from: 0; to: 1; duration: Theme.slow }
                NumberAnimation { target: infoShift; property: "x"; from: 14; to: 0
                                  duration: Theme.slow; easing.type: Easing.OutCubic }
            }
        }

        // ---------- Центр: кнопки и прогресс ----------
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 4

            Row {
                Layout.alignment: Qt.AlignHCenter
                spacing: 14
                IconButton {
                    anchors.verticalCenter: parent.verticalCenter
                    iconName: "shuffle"
                    iconSize: 18
                    active: bar.player.shuffle
                    enabled: bar.player.hasPlayback
                    tip: bar.player.shuffle ? "Перемешивание включено (Ctrl+S)" : "Перемешать (Ctrl+S)"
                    onClicked: bar.player.toggleShuffle()
                    ActiveDot { visible: bar.player.shuffle }
                }
                IconButton { iconName: "previous"; anchors.verticalCenter: parent.verticalCenter; tip: "Предыдущий (Ctrl+←)"; onClicked: bar.player.previous() }
                IconButton {
                    iconName: bar.player.isPlaying ? "pause" : "play"
                    accent: true
                    size: 40
                    iconSize: 22
                    tip: (bar.player.isPlaying ? "Пауза" : "Играть") + " (пробел)"
                    onClicked: bar.player.togglePlay()
                }
                IconButton { iconName: "next"; anchors.verticalCenter: parent.verticalCenter; tip: "Следующий (Ctrl+→)"; onClicked: bar.player.next() }
                IconButton {
                    anchors.verticalCenter: parent.verticalCenter
                    iconName: bar.player.repeatMode === "track" ? "repeatOne" : "repeat"
                    iconSize: 18
                    active: bar.player.repeatMode !== "off"
                    enabled: bar.player.hasPlayback
                    tip: ({ off: "Повтор выключен", context: "Повторять плейлист", track: "Повторять трек" })[bar.player.repeatMode]
                         + " (Ctrl+R)"
                    onClicked: bar.player.cycleRepeat()
                    ActiveDot { visible: bar.player.repeatMode !== "off" }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.maximumWidth: 620
                Layout.alignment: Qt.AlignHCenter
                spacing: 10
                opacity: bar.player.hasPlayback && bar.player.durationMs > 0 ? 1 : 0.35

                Text {
                    Layout.preferredWidth: 38
                    horizontalAlignment: Text.AlignRight
                    text: Theme.formatTime(progress.pressed ? progress.value : bar.player.progressMs)
                    color: Theme.textDim
                    font.pixelSize: 11
                    font.features: { "tnum": 1 }   // цифры одинаковой ширины — время не «дрожит»
                }
                SeekBar {
                    id: progress
                    Layout.fillWidth: true
                    enabled: bar.player.hasPlayback && bar.player.durationMs > 0
                    from: 0
                    to: Math.max(1, bar.player.durationMs)
                    // Пока пользователь тянет ползунок, не перебиваем его значением из Spotify,
                    // поэтому обновляем вручную, а не привязкой `value: …`.
                    Connections {
                        target: bar.player
                        function onProgressChanged() {
                            progress.glideTo(bar.player.progressMs)
                        }
                    }
                    onPressedChanged: if (!pressed) bar.player.seek(Math.round(value))
                }
                Text {
                    Layout.preferredWidth: 38
                    text: Theme.formatTime(bar.player.durationMs)
                    color: Theme.textDim
                    font.pixelSize: 11
                    font.features: { "tnum": 1 }
                }
            }
        }

        // ---------- Справа: устройства и громкость ----------
        RowLayout {
            Layout.preferredWidth: bar.width * 0.24
            Layout.maximumWidth: bar.width * 0.24
            Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
            spacing: 6

            Item { Layout.fillWidth: true }

            Text {
                visible: bar.player.deviceName.length > 0 && bar.width > 1100
                text: bar.player.deviceName
                color: Theme.accent
                font.pixelSize: Theme.fontSmall
                elide: Text.ElideRight
                Layout.maximumWidth: 120
            }
            IconButton {
                id: devicesButton
                iconName: "speaker"
                active: devicesPopup.opened
                tip: "Устройства"
                onClicked: devicesPopup.opened ? devicesPopup.close() : devicesPopup.open()
                DevicesPopup {
                    id: devicesPopup
                    player: bar.player
                    x: devicesButton.width - width
                    y: -height - 18
                }
            }
            Icon {
                visible: bar.player.volume >= 0
                name: "volume"
                size: 18
                color: Theme.textDim
            }
            SeekBar {
                id: volume
                visible: bar.player.volume >= 0
                Layout.preferredWidth: 110
                from: 0
                to: 100
                Connections {
                    target: bar.player
                    function onStateChanged() {
                        if (!volume.pressed && bar.player.volume >= 0)
                            volume.value = bar.player.volume
                    }
                }
                onPressedChanged: if (!pressed) bar.player.setVolume(Math.round(value))
            }
        }
    }

    // Всплывающий список устройств Spotify Connect.
    component DevicesPopup: Popup {
        id: popup
        required property PlayerController player
        width: 300
        padding: 12

        background: Rectangle {
            color: Theme.surfaceHigh
            radius: Theme.radiusLarge
            border.color: Theme.border
        }
        // Появление: из прозрачного и чуть уменьшенного.
        enter: Transition {
            ParallelAnimation {
                NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Theme.normal }
                NumberAnimation { property: "scale"; from: 0.94; to: 1; duration: Theme.normal; easing.type: Easing.OutCubic }
            }
        }
        exit: Transition { NumberAnimation { property: "opacity"; to: 0; duration: Theme.fast } }

        contentItem: Column {
            spacing: 4
            Text {
                text: "Где играть"
                color: Theme.text
                font.pixelSize: Theme.fontTitle
                font.bold: true
                bottomPadding: 6
            }
            Text {
                visible: popup.player.devices.length === 0
                width: parent.width
                text: "Нет устройств. Подождите, пока запустится Spotify в фоне, или откройте Spotify на телефоне."
                color: Theme.textDim
                font.pixelSize: Theme.fontSmall
                wrapMode: Text.WordWrap
            }
            Repeater {
                model: popup.player.devices
                delegate: AbstractButton {
                    id: deviceRow
                    required property var modelData
                    width: parent.width
                    height: 44
                    hoverEnabled: true
                    background: Rectangle {
                        radius: Theme.radiusMedium
                        color: deviceRow.hovered ? Theme.hover : "transparent"
                    }
                    contentItem: Row {
                        leftPadding: 8
                        spacing: 12
                        Icon {
                            anchors.verticalCenter: parent.verticalCenter
                            name: "speaker"
                            size: 20
                            color: deviceRow.modelData.isActive ? Theme.accent : Theme.textDim
                        }
                        Column {
                            anchors.verticalCenter: parent.verticalCenter
                            Text {
                                text: deviceRow.modelData.name
                                color: deviceRow.modelData.isActive ? Theme.accent : Theme.text
                                font.pixelSize: Theme.fontBody
                            }
                            Text {
                                text: deviceRow.modelData.isActive ? "Играет здесь" : deviceRow.modelData.type
                                color: Theme.textDim
                                font.pixelSize: 11
                            }
                        }
                    }
                    onClicked: {
                        if (!deviceRow.modelData.isActive)
                            popup.player.transferTo(deviceRow.modelData.id)
                        popup.close()
                    }
                }
            }
        }
    }

    // Точка под включённой кнопкой (перемешивание / повтор) — как индикатор «включено».
    component ActiveDot: Rectangle {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: -2
        width: 4
        height: 4
        radius: 2
        color: Theme.accent
    }
}
