import QtQuick
import QtQuick.Controls

// Главное окно. Пока здесь только статус готовности — на этапе 6 появятся боковая панель,
// контент и плеер-бар. Логики здесь не будет: только внешний вид и анимации.
ApplicationWindow {
    id: root
    width: 1000
    height: 780
    minimumWidth: 640
    minimumHeight: 400
    visible: true
    title: "Audio Player"
    color: "#121212"

    // Эти значения передаёт main.cpp через engine.setInitialProperties(...).
    // `required` значит: без них окно не создастся — так не забудем их передать.
    required property bool clientIdSet
    required property bool keyringAvailable
    required property string redirectUri
    required property SpotifyAuth auth     // живой объект из C++: свойства обновляются сами
    required property PlayerController player
    required property LibrespotProcess librespot
    required property SpotifyClientProcess spotifyClient

    readonly property bool loggedIn: auth.state === SpotifyAuth.LoggedIn
    readonly property bool busy: auth.state === SpotifyAuth.LoggingIn

    // Крестик окна не завершает программу, а прячет окно в трей.
    onClosing: (close) => {
        close.accepted = false
        root.hide()
    }

    // Одна строка статуса: зелёная точка — готово, серая — ещё нет.
    component StatusRow: Row {
        property bool ok
        property string label
        property string hint
        spacing: 12

        Rectangle {
            width: 10; height: 10; radius: 5
            anchors.verticalCenter: parent.verticalCenter
            color: ok ? "#1ed760" : "#535353"
        }
        Column {
            Text { text: label; color: "#ffffff"; font.pixelSize: 15 }
            Text {
                text: hint
                visible: hint.length > 0
                color: "#b3b3b3"
                font.pixelSize: 12
            }
        }
    }

    // Слева — статус и кнопка входа, справа — карточка «Сейчас играет» (только после входа).
    Row {
        anchors.centerIn: parent
        spacing: 56

        Column {
            anchors.verticalCenter: parent.verticalCenter
            spacing: 28

            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: "Audio Player"
                color: "#ffffff"
                font.pixelSize: 32
                font.bold: true
            }

            Column {
                spacing: 14

                StatusRow {
                    ok: true
                    label: "Этап 1 — каркас: окно и трей"
                }
                StatusRow {
                    ok: root.keyringAvailable
                    label: root.keyringAvailable ? "Этап 2 — токены хранятся в системном keyring"
                                                 : "Этап 2 — keyring не подключён (токены только в памяти)"
                    hint: root.keyringAvailable ? "" : "sudo apt install qtkeychain-qt6-dev и пересобрать"
                }
                StatusRow {
                    ok: root.clientIdSet
                    label: root.clientIdSet ? "Client ID Spotify задан"
                                            : "Client ID Spotify не задан"
                    hint: root.clientIdSet ? "Redirect URI: " + root.redirectUri
                                           : "./build/audio_player --client-id <id>"
                }
                StatusRow {
                    ok: root.loggedIn
                    label: root.loggedIn ? "Этап 3 — вы вошли как " + root.auth.userName
                           : root.busy   ? "Этап 3 — входим… (подтвердите в браузере)"
                                         : "Этап 3 — вход через Spotify"
                    hint: root.auth.errorString
                }
                StatusRow {
                    readonly property int st: root.librespot.state
                    ok: st === LibrespotProcess.Running
                    label: st === LibrespotProcess.Running  ? "Свой звук: «" + root.librespot.deviceName + "» готов"
                         : st === LibrespotProcess.Starting ? "Свой звук: запускаем librespot…"
                         : st === LibrespotProcess.NotInstalled ? "Свой звук: librespot не установлен"
                         : st === LibrespotProcess.Failed   ? "Свой звук: ошибка librespot"
                         : st === LibrespotProcess.Disabled ? "Свой звук: выключен (Spotify не выдаёт ключи)"
                                                            : "Свой звук: выключен (нужен вход)"
                    hint: st === LibrespotProcess.NotInstalled ? "cargo install librespot --locked --features pulseaudio-backend"
                                                               : root.librespot.errorString
                }
                StatusRow {
                    visible: root.spotifyClient.state !== SpotifyClientProcess.NotInstalled
                    ok: root.spotifyClient.state === SpotifyClientProcess.Running
                    label: root.spotifyClient.state === SpotifyClientProcess.Running
                           ? (root.spotifyClient.startedByUs ? "Официальный Spotify запущен в фоне"
                                                             : "Официальный Spotify (запущен вами)")
                           : "Официальный Spotify: не запущен"
                    hint: root.spotifyClient.state === SpotifyClientProcess.Running
                          ? "Звук играет через него; закроется вместе с программой, если запускали мы"
                          : "Запустится сам, если librespot не работает"
                }
            }

            // Кнопка входа/выхода. Логики здесь нет — только вызов метода C++ (Q_INVOKABLE).
            Button {
                id: loginButton
                anchors.horizontalCenter: parent.horizontalCenter
                enabled: root.clientIdSet && !root.busy
                text: root.loggedIn ? "Выйти" : "Войти через Spotify"
                onClicked: root.loggedIn ? root.auth.logout() : root.auth.login()

                // Свой вид кнопки: зелёная «таблетка», чуть увеличивается при наведении.
                contentItem: Text {
                    text: loginButton.text
                    color: root.loggedIn ? "#ffffff" : "#121212"
                    font.pixelSize: 15
                    font.bold: true
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                background: Rectangle {
                    implicitWidth: 240
                    implicitHeight: 44
                    radius: height / 2
                    color: root.loggedIn ? "transparent" : "#1ed760"
                    border.color: root.loggedIn ? "#727272" : "transparent"
                    opacity: loginButton.enabled ? 1.0 : 0.4
                }
                scale: hovered ? 1.04 : 1.0
                Behavior on scale { NumberAnimation { duration: 120 } }   // первая анимация проекта
            }
        }

        NowPlayingCard {
            anchors.verticalCenter: parent.verticalCenter
            visible: root.loggedIn
            player: root.player
        }
    }
}
