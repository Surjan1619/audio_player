import QtQuick
import QtQuick.Controls
import QtQuick.Effects

// Login screen: slowly floating coloured "blobs" in the background, the logo and a button.
Item {
    id: page
    required property SpotifyAuth auth
    required property bool clientIdSet

    readonly property bool busy: auth.state === SpotifyAuth.LoggingIn

    // A blob is a coloured circle heavily blurred by MultiEffect (blur) that endlessly
    // "drifts" back and forth. layer.enabled renders the circle into a separate texture, and
    // the blur is applied to it, giving a soft glow without hard edges.
    component Blob: Rectangle {
        id: blob
        property color tint
        property real dx: 80
        property real dy: 60
        property int period: 9000
        width: 380; height: 380; radius: width / 2
        color: Qt.alpha(blob.tint, 0.45)
        layer.enabled: true
        layer.effect: MultiEffect {
            blurEnabled: true
            blur: 1.0
            blurMax: 64
        }
        // Drift: move the blob back and forth with a Translate, endlessly.
        transform: Translate { id: drift }
        SequentialAnimation {
            running: true
            loops: Animation.Infinite
            ParallelAnimation {
                NumberAnimation { target: drift; property: "x"; from: 0; to: blob.dx; duration: blob.period; easing.type: Easing.InOutSine }
                NumberAnimation { target: drift; property: "y"; from: 0; to: blob.dy; duration: blob.period * 1.3; easing.type: Easing.InOutSine }
            }
            ParallelAnimation {
                NumberAnimation { target: drift; property: "x"; to: 0; duration: blob.period; easing.type: Easing.InOutSine }
                NumberAnimation { target: drift; property: "y"; to: 0; duration: blob.period * 1.3; easing.type: Easing.InOutSine }
            }
        }
    }

    Blob { tint: Theme.accent; x: page.width * 0.1; y: page.height * 0.05 }
    Blob { tint: Theme.accent2; x: page.width * 0.5; y: page.height * 0.4; dx: -90; period: 11000 }

    Column {
        anchors.centerIn: parent
        spacing: 18

        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            width: 84; height: 84; radius: 26
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: Theme.accent }
                GradientStop { position: 1; color: Theme.accent2 }
            }
            Icon { anchors.centerIn: parent; name: "music"; size: 46; color: "white" }

            // A light "pulse" of the logo while we wait for the browser.
            SequentialAnimation on scale {
                running: page.busy
                loops: Animation.Infinite
                NumberAnimation { to: 1.08; duration: 600; easing.type: Easing.InOutSine }
                NumberAnimation { to: 1.0; duration: 600; easing.type: Easing.InOutSine }
            }
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: "Audio Player"
            color: Theme.text
            font.pixelSize: 40
            font.bold: true
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: page.busy ? "Confirm the login in your browser…" : "Your Spotify, in its own window"
            color: Theme.textDim
            font.pixelSize: Theme.fontTitle
        }

        Button {
            id: loginButton
            anchors.horizontalCenter: parent.horizontalCenter
            enabled: page.clientIdSet && !page.busy
            text: "Log in with Spotify"
            hoverEnabled: true
            onClicked: page.auth.login()

            contentItem: Text {
                text: loginButton.text
                color: Theme.bg
                font.pixelSize: Theme.fontTitle
                font.bold: true
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
            background: Rectangle {
                implicitWidth: 260
                implicitHeight: 50
                radius: height / 2
                color: Theme.text
                opacity: loginButton.enabled ? 1 : 0.4
            }
            scale: pressed ? 0.96 : (hovered ? 1.04 : 1)
            Behavior on scale { NumberAnimation { duration: Theme.fast } }
        }

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            visible: !page.clientIdSet || page.auth.errorString.length > 0
            text: !page.clientIdSet ? "Client ID is not set: ./build/audio_player --client-id <id>"
                                    : page.auth.errorString
            color: Theme.error
            font.pixelSize: Theme.fontSmall
        }
    }
}
