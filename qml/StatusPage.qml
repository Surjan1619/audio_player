import QtQuick
import QtQuick.Controls

// «Состояние»: что работает (keyring, вход, источник звука) и кнопка выхода.
// Раньше эти строки были на главном экране; теперь они здесь — для диагностики.
Item {
    id: page
    required property SpotifyAuth auth
    required property LibrespotProcess librespot
    required property SpotifyClientProcess spotifyClient
    required property bool keyringAvailable
    required property string redirectUri

    // Одна строка статуса: зелёная точка — работает, серая — нет.
    component StatusRow: Row {
        id: statusRow
        property bool ok
        property string label
        property string hint
        spacing: 14
        Rectangle {
            width: 10; height: 10; radius: 5
            y: 5
            color: statusRow.ok ? Theme.ok : Theme.textFaint
        }
        Column {
            spacing: 2
            Text { text: statusRow.label; color: Theme.text; font.pixelSize: Theme.fontBody }
            Text {
                text: statusRow.hint
                visible: text.length > 0
                color: Theme.textDim
                font.pixelSize: Theme.fontSmall
                width: 560
                wrapMode: Text.WordWrap
            }
        }
    }

    Flickable {
        anchors.fill: parent
        contentHeight: col.implicitHeight + 60
        clip: true

        Column {
            id: col
            x: Theme.padding + 8
            y: Theme.padding + 8
            spacing: 18

            Text {
                text: "Состояние"
                color: Theme.text
                font.pixelSize: 30
                font.bold: true
            }

            StatusRow {
                ok: page.auth.state === SpotifyAuth.LoggedIn
                label: "Вход: " + (page.auth.userName || "—")
                hint: page.auth.errorString || ("Redirect URI: " + page.redirectUri)
            }
            StatusRow {
                ok: page.keyringAvailable
                label: page.keyringAvailable ? "Токен хранится в системном keyring"
                                             : "Keyring не подключён — токен только в памяти"
                hint: page.keyringAvailable ? "" : "sudo apt install qtkeychain-qt6-dev и пересобрать"
            }
            StatusRow {
                readonly property int st: page.librespot.state
                ok: st === LibrespotProcess.Running
                label: st === LibrespotProcess.Running      ? "librespot: «" + page.librespot.deviceName + "» готов"
                     : st === LibrespotProcess.Starting     ? "librespot: запускается…"
                     : st === LibrespotProcess.NotInstalled ? "librespot: не установлен"
                     : st === LibrespotProcess.Failed       ? "librespot: ошибка"
                     : st === LibrespotProcess.Disabled     ? "librespot: выключен (Spotify не выдаёт ключи)"
                                                            : "librespot: остановлен"
                hint: st === LibrespotProcess.NotInstalled ? "cargo install librespot --locked --features pulseaudio-backend"
                                                           : page.librespot.errorString
            }
            StatusRow {
                visible: page.spotifyClient.state !== SpotifyClientProcess.NotInstalled
                ok: page.spotifyClient.state === SpotifyClientProcess.Running
                label: page.spotifyClient.state === SpotifyClientProcess.Running
                       ? (page.spotifyClient.startedByUs ? "Официальный Spotify запущен в фоне"
                                                         : "Официальный Spotify (запущен вами)")
                       : "Официальный Spotify: не запущен"
                hint: "Запасной источник звука, если librespot не работает"
            }

            Button {
                id: logout
                text: "Выйти из аккаунта"
                onClicked: page.auth.logout()
                hoverEnabled: true
                contentItem: Text {
                    text: logout.text
                    color: Theme.text
                    font.pixelSize: Theme.fontBody
                    font.bold: true
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                background: Rectangle {
                    implicitWidth: 200
                    implicitHeight: 40
                    radius: height / 2
                    color: logout.hovered ? Theme.hover : "transparent"
                    border.color: Theme.textFaint
                }
            }
        }
    }
}
