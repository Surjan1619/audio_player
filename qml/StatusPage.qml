import QtQuick
import QtQuick.Controls

// "Status": what works (keyring, login, audio source) and the logout button.
// These lines used to be on the home screen; now they live here, for diagnostics.
Item {
    id: page
    required property SpotifyAuth auth
    required property LibrespotProcess librespot
    required property SpotifyClientProcess spotifyClient
    required property bool keyringAvailable
    required property string redirectUri

    // One status line: a green dot means it works, a grey one means it does not.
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
                text: "Status"
                color: Theme.text
                font.pixelSize: 30
                font.bold: true
            }

            StatusRow {
                ok: page.auth.state === SpotifyAuth.LoggedIn
                label: "Logged in: " + (page.auth.userName || "—")
                hint: page.auth.errorString || ("Redirect URI: " + page.redirectUri)
            }
            StatusRow {
                ok: page.keyringAvailable
                label: page.keyringAvailable ? "The token is stored in the system keyring"
                                             : "Keyring not available: the token is kept in memory only"
                hint: page.keyringAvailable ? "" : "sudo apt install qtkeychain-qt6-dev and rebuild"
            }
            StatusRow {
                readonly property int st: page.librespot.state
                ok: st === LibrespotProcess.Running
                label: st === LibrespotProcess.Running      ? "librespot: \"" + page.librespot.deviceName + "\" ready"
                     : st === LibrespotProcess.Starting     ? "librespot: starting…"
                     : st === LibrespotProcess.NotInstalled ? "librespot: not installed"
                     : st === LibrespotProcess.Failed       ? "librespot: error"
                     : st === LibrespotProcess.Disabled     ? "librespot: disabled (Spotify does not give it keys)"
                                                            : "librespot: stopped"
                hint: st === LibrespotProcess.NotInstalled ? "cargo install librespot --locked --features pulseaudio-backend"
                                                           : page.librespot.errorString
            }
            StatusRow {
                visible: page.spotifyClient.state !== SpotifyClientProcess.NotInstalled
                ok: page.spotifyClient.state === SpotifyClientProcess.Running
                label: page.spotifyClient.state === SpotifyClientProcess.Running
                       ? (page.spotifyClient.startedByUs ? "Official Spotify running in the background"
                                                         : "Official Spotify (started by you)")
                       : "Official Spotify: not running"
                hint: "Fallback audio source if librespot does not work"
            }

            Button {
                id: logout
                text: "Log out"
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
