pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Главное окно.
//   Не вошли  → экран входа (LoginPage).
//   Вошли     → боковая панель слева, страница справа, плеер-бар внизу.
//
// Логики здесь нет: окно только решает, какую страницу показать, и передаёт страницам
// объекты из C++ (player, library, auth…). Вся работа — в C++-классах.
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

    // Эти значения передаёт main.cpp через engine.setInitialProperties(...).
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

    // Какая страница открыта: "home", "search", "library", "playlist", "liked", "status".
    property string page: "home"
    property int playlistRow: -1

    // Крестик окна не завершает программу, а прячет окно в трей.
    onClosing: (close) => {
        close.accepted = false
        root.hide()
    }

    // Свернули окно — тоже прячем в трей. Зачем: через XWayland свёрнутое окно GNOME формально
    // остаётся «видимым», Qt продолжает рисовать в него кадры, а GNOME их не показывает и
    // придерживает — из-за этого начинала тормозить и панель вверху. Спрятанное окно Qt не
    // рисует совсем. Вернуть: клик по обложке в панели вверху или пункт трея.
    // Но GNOME «сворачивает» окно и при переключении рабочего стола — тогда прятать не надо,
    // иначе окно пропадало бы с другого стола. Проверку делаем чуть позже: GNOME сначала
    // меняет состояние окна, а номер стола может прийти следом.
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

    // --- Навигация ---
    // StackView.replace меняет страницу с анимацией (см. replaceEnter/replaceExit ниже).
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
    // Альбом или плейлист из поиска уже загружается в library — просто показать страницу.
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

    // ---------- Горячие клавиши (работают, пока окно активно) ----------
    // Пробел не перехватывается, когда курсор в поле ввода: поле само забирает печатные клавиши.
    component Hotkey: Shortcut {
        enabled: root.loggedIn
        context: Qt.WindowShortcut
    }
    Hotkey { sequence: "Space"; onActivated: root.player.togglePlay() }
    Hotkey { sequence: "Ctrl+Right"; onActivated: root.player.next() }
    Hotkey { sequence: "Ctrl+Left"; onActivated: root.player.previous() }
    Hotkey { sequence: "Shift+Right"; onActivated: root.player.seekBy(10000) }   // +10 секунд
    Hotkey { sequence: "Shift+Left"; onActivated: root.player.seekBy(-10000) }
    Hotkey { sequence: "Ctrl+Up"; onActivated: root.player.changeVolumeBy(5) }
    Hotkey { sequence: "Ctrl+Down"; onActivated: root.player.changeVolumeBy(-5) }
    Hotkey { sequence: "Ctrl+S"; onActivated: root.player.toggleShuffle() }
    Hotkey { sequence: "Ctrl+R"; onActivated: root.player.cycleRepeat() }
    Hotkey {
        sequences: [StandardKey.Find]   // Ctrl+F (и другие системные сочетания «Найти»)
        onActivated: {
            root.navigate("search")
            // Страница поиска могла уже быть открыта — тогда просто вернуть фокус в поле.
            const searchView = stack.currentItem as SearchPage
            if (searchView)
                searchView.focusField()
        }
    }

    // Вышли из аккаунта — при следующем входе начнём с «Главной».
    onLoggedInChanged: if (!loggedIn) { page = "home"; playlistRow = -1; stack.replace(null, homePage) }

    // Страницы. Component — «чертёж»: страница создаётся, только когда её открывают.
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

    // ---------- Панель-«остров» вверху экрана (отдельное окно) ----------
    TopBar {
        player: root.player
        controller: root.topBar
        visible: root.loggedIn && root.topBar.enabled
        onOpenMainWindow: {
            root.showNormal()   // showNormal, а не show: снять «свёрнутое» состояние, если оно осталось
            root.raise()
            root.requestActivate()
        }
    }

    // ---------- Экран входа ----------
    LoginPage {
        anchors.fill: parent
        auth: root.auth
        clientIdSet: root.clientIdSet
        opacity: root.loggedIn ? 0 : 1
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: Theme.slow } }
    }

    // ---------- Основной интерфейс ----------
    Item {
        id: shell
        anchors.fill: parent
        anchors.margins: Theme.gap
        opacity: root.loggedIn ? 1 : 0
        visible: opacity > 0
        // При входе интерфейс проявляется и чуть «подъезжает» снизу.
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

                // Панель контента: страницы сменяют друг друга внутри неё.
                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    color: Theme.surface
                    radius: Theme.radiusLarge
                    clip: true   // градиенты страниц не вылезают за скруглённые углы

                    StackView {
                        id: stack
                        anchors.fill: parent
                        initialItem: homePage

                        // Смена страницы: новая проявляется и подъезжает снизу, старая тает.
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

        // ---------- Всплывающее сообщение об ошибке над плеер-баром ----------
        Rectangle {
            id: toast
            property string message
            property bool isError: true   // ошибка — красная рамка, подсказка — фиолетовая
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

            // Появиться → подождать 5 секунд → исчезнуть.
            SequentialAnimation {
                id: toastAnim
                NumberAnimation { target: toast; property: "opacity"; to: 1; duration: Theme.normal }
                PauseAnimation { duration: 5000 }
                NumberAnimation { target: toast; property: "opacity"; to: 0; duration: Theme.slow }
            }

            Connections {
                target: root.player
                function onErrorStringChanged() { toast.show(root.player.errorString) }
                // ▶ нажали, пока Spotify в фоне запускается: команда отложена, объясняем почему тихо.
                function onWaitingForDeviceChanged() {
                    if (root.player.waitingForDevice)
                        toast.show("Spotify в фоне запускается — заиграет, как только будет готов", false)
                }
            }
        }
    }
}
