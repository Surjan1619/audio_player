pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Main window.
//   Not logged in → the login screen (LoginPage).
//   Logged in     → sidebar on the left, page on the right, player bar at the bottom.
//
// No logic here: the window only decides which page to show and passes the C++ objects
// (player, library, auth…) to the pages. All the work happens in C++ classes.
ApplicationWindow {
    id: root
    width: 1280
    height: 820
    minimumWidth: 900
    minimumHeight: 600
    visible: true
    title: "Audio Player"
    color: Theme.bg
    font.pixelSize: Theme.fontBody

    // These values are passed by main.cpp via engine.setInitialProperties(...).
    required property bool clientIdSet
    required property bool keyringAvailable
    required property string redirectUri
    required property SpotifyAuth auth
    required property PlayerController player
    required property LibraryController library
    required property SearchController search
    required property LibrespotProcess librespot
    required property SpotifyClientProcess spotifyClient
    required property TopBarController topBar

    readonly property bool loggedIn: auth.state === SpotifyAuth.LoggedIn

    // Which page is open: "home", "search", "library", "playlist", "liked", "status".
    property string page: "home"
    property int playlistRow: -1

    // The window's close button does not quit the program, it hides the window to the tray.
    onClosing: (close) => {
        close.accepted = false
        root.hide()
    }

    // A minimized window is hidden to the tray too. Why: through XWayland a minimized GNOME window
    // formally stays "visible", Qt keeps rendering frames into it, while GNOME does not show them and
    // holds them back, which used to slow down the top bar as well. Qt does not render a hidden window
    // at all. To bring it back: click the cover in the top bar or use the tray menu.
    // But GNOME also "minimizes" a window when the workspace is switched; then it must not be hidden,
    // or the window would vanish from the other workspace. The check runs a bit later: GNOME first
    // changes the window state, and the workspace number may arrive right after.
    onVisibilityChanged: (visibility) => {
        if (visibility === Window.Minimized)
            minimizeCheck.restart()
    }
    Timer {
        id: minimizeCheck
        interval: 150
        onTriggered: {
            if (root.visibility === Window.Minimized && root.topBar.isOnCurrentWorkspace(root))
                root.hide()
        }
    }

    // --- Navigation ---
    // StackView.replace switches the page with an animation (see replaceEnter/replaceExit below).
    function navigate(name) {
        if (page === name)
            return
        page = name
        playlistRow = -1
        const pages = { home: homePage, search: searchPage, library: libraryPage, status: statusPage }
        stack.replace(null, pages[name])
    }
    function openPlaylist(row) {
        library.openPlaylist(row)
        page = "playlist"
        playlistRow = row
        stack.replace(null, playlistPage)
    }
    // An album or playlist from search is already loading into library: just show the page.
    function showCollection() {
        page = "playlist"
        playlistRow = -1
        stack.replace(null, playlistPage)
    }
    function openLiked() {
        library.openLikedSongs()
        page = "liked"
        playlistRow = -1
        stack.replace(null, playlistPage)
    }

    // ---------- Keyboard shortcuts (work while the window is active) ----------
    // Space is not intercepted while the cursor is in a text field: the field takes printable keys itself.
    component Hotkey: Shortcut {
        enabled: root.loggedIn
        context: Qt.WindowShortcut
    }
    Hotkey { sequence: "Space"; onActivated: root.player.togglePlay() }
    Hotkey { sequence: "Ctrl+Right"; onActivated: root.player.next() }
    Hotkey { sequence: "Ctrl+Left"; onActivated: root.player.previous() }
    Hotkey { sequence: "Shift+Right"; onActivated: root.player.seekBy(10000) }   // +10 seconds
    Hotkey { sequence: "Shift+Left"; onActivated: root.player.seekBy(-10000) }
    Hotkey { sequence: "Ctrl+Up"; onActivated: root.player.changeVolumeBy(5) }
    Hotkey { sequence: "Ctrl+Down"; onActivated: root.player.changeVolumeBy(-5) }
    Hotkey { sequence: "Ctrl+S"; onActivated: root.player.toggleShuffle() }
    Hotkey { sequence: "Ctrl+R"; onActivated: root.player.cycleRepeat() }
    Hotkey {
        sequences: [StandardKey.Find]   // Ctrl+F (and other system "Find" shortcuts)
        onActivated: {
            root.navigate("search")
            // The search page may already be open; then just return focus to the field.
            const searchView = stack.currentItem as SearchPage
            if (searchView)
                searchView.focusField()
        }
    }

    // Logged out: the next login starts from "Home".
    onLoggedInChanged: if (!loggedIn) { page = "home"; playlistRow = -1; stack.replace(null, homePage) }

    // Pages. A Component is a "blueprint": a page is created only when it is opened.
    Component { id: homePage; HomePage { player: root.player; library: root.library; userName: root.auth.userName
                                         onOpenPlaylist: (row) => root.openPlaylist(row) } }
    Component { id: libraryPage; LibraryPage { player: root.player; library: root.library
                                               onOpenPlaylist: (row) => root.openPlaylist(row) } }
    Component { id: playlistPage; PlaylistPage { player: root.player; library: root.library } }
    Component { id: searchPage; SearchPage { player: root.player; search: root.search
                                             onOpenCollection: root.showCollection() } }
    Component { id: statusPage; StatusPage { auth: root.auth; librespot: root.librespot
                                             spotifyClient: root.spotifyClient
                                             keyringAvailable: root.keyringAvailable
                                             redirectUri: root.redirectUri } }

    // ---------- The "island" bar at the top of the screen (a separate window) ----------
    TopBar {
        player: root.player
        controller: root.topBar
        visible: root.loggedIn && root.topBar.enabled
        onOpenMainWindow: {
            root.showNormal()   // showNormal, not show: clear the "minimized" state if it is left over
            root.raise()
            root.requestActivate()
        }
    }

    // ---------- Login screen ----------
    LoginPage {
        anchors.fill: parent
        auth: root.auth
        clientIdSet: root.clientIdSet
        opacity: root.loggedIn ? 0 : 1
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: Theme.slow } }
    }

    // ---------- Main interface ----------
    Item {
        id: shell
        anchors.fill: parent
        anchors.margins: Theme.gap
        opacity: root.loggedIn ? 1 : 0
        visible: opacity > 0
        // On login the interface fades in and slides up slightly.
        transform: Translate { y: root.loggedIn ? 0 : 24; Behavior on y { NumberAnimation { duration: Theme.slow; easing.type: Easing.OutCubic } } }
        Behavior on opacity { NumberAnimation { duration: Theme.slow } }

        ColumnLayout {
            anchors.fill: parent
            spacing: Theme.gap

            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: Theme.gap

                Sidebar {
                    Layout.preferredWidth: 290
                    Layout.fillHeight: true
                    library: root.library
                    currentPage: root.page
                    currentPlaylistRow: root.playlistRow
                    userName: root.auth.userName
                    onNavigate: (name) => root.navigate(name)
                    onOpenPlaylist: (row) => root.openPlaylist(row)
                    onOpenLiked: root.openLiked()
                }

                // Content panel: the pages replace each other inside it.
                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    color: Theme.surface
                    radius: Theme.radiusLarge
                    clip: true   // page gradients do not spill past the rounded corners

                    StackView {
                        id: stack
                        anchors.fill: parent
                        initialItem: homePage

                        // Page change: the new one fades in and slides up, the old one fades out.
                        replaceEnter: Transition {
                            ParallelAnimation {
                                NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Theme.normal }
                                NumberAnimation { property: "y"; from: 18; to: 0; duration: Theme.normal + 80; easing.type: Easing.OutCubic }
                            }
                        }
                        replaceExit: Transition {
                            NumberAnimation { property: "opacity"; from: 1; to: 0; duration: Theme.fast }
                        }
                    }
                }
            }

            PlayerBar {
                Layout.fillWidth: true
                player: root.player
            }
        }

        // ---------- Pop-up error message above the player bar ----------
        Rectangle {
            id: toast
            property string message
            property bool isError: true   // error: red border; hint: purple
            anchors.horizontalCenter: parent.horizontalCenter
            y: parent.height - 88 - Theme.gap - height - 12
            width: Math.min(toastText.implicitWidth + 40, parent.width * 0.6)
            height: toastText.implicitHeight + 20
            radius: height / 2
            color: Theme.surfaceHigh
            border.color: Qt.alpha(isError ? Theme.error : Theme.accent, 0.6)
            opacity: 0
            visible: opacity > 0

            Text {
                id: toastText
                anchors.centerIn: parent
                width: Math.min(implicitWidth, root.width * 0.6 - 40)
                text: toast.message
                color: Theme.text
                font.pixelSize: Theme.fontSmall
                wrapMode: Text.WordWrap
                horizontalAlignment: Text.AlignHCenter
            }

            function show(text, error) {
                if (text.length === 0)
                    return
                message = text
                isError = error !== false
                toastAnim.restart()
            }

            // Appear → wait 5 seconds → disappear.
            SequentialAnimation {
                id: toastAnim
                NumberAnimation { target: toast; property: "opacity"; to: 1; duration: Theme.normal }
                PauseAnimation { duration: 5000 }
                NumberAnimation { target: toast; property: "opacity"; to: 0; duration: Theme.slow }
            }

            Connections {
                target: root.player
                function onErrorStringChanged() { toast.show(root.player.errorString) }
                // ▶ was pressed while Spotify is starting in the background: the command is deferred, explain the silence.
                function onWaitingForDeviceChanged() {
                    if (root.player.waitingForDevice)
                        toast.show("Spotify is starting in the background; playback begins as soon as it is ready", false)
                }
            }
        }
    }
}
