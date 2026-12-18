pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Боковая панель: логотип, разделы (Главная / Поиск / Библиотека), список плейлистов, профиль.
// Сама ничего не открывает — только сообщает окну сигналами, куда перейти.
Rectangle {
    id: side
    required property LibraryController library
    required property string currentPage       // "home", "search", "library", "playlist", "liked", "status"
    required property int currentPlaylistRow   // какой плейлист открыт (-1 — никакой)
    required property string userName

    signal navigate(string page)
    signal openPlaylist(int row)
    signal openLiked()

    color: Theme.surface
    radius: Theme.radiusLarge

    // Пункт меню: иконка + текст. Активный — белый текст и акцентная полоска слева.
    component NavItem: AbstractButton {
        id: nav
        property string iconName
        property bool current: false
        Layout.fillWidth: true
        implicitHeight: 42
        hoverEnabled: true
        focusPolicy: Qt.NoFocus

        background: Rectangle {
            radius: Theme.radiusMedium
            color: nav.current ? Theme.surfaceHigh : (nav.hovered ? Qt.rgba(1, 1, 1, 0.04) : "transparent")
            Behavior on color { ColorAnimation { duration: Theme.fast } }

            Rectangle {   // полоска-индикатор
                width: 3
                radius: 2
                height: nav.current ? parent.height * 0.5 : 0
                anchors.verticalCenter: parent.verticalCenter
                color: Theme.accent
                Behavior on height { NumberAnimation { duration: Theme.normal; easing.type: Easing.OutBack } }
            }
        }
        contentItem: Row {
            leftPadding: 14
            spacing: 14
            Icon {
                anchors.verticalCenter: parent.verticalCenter
                name: nav.iconName
                size: 22
                color: nav.current || nav.hovered ? Theme.text : Theme.textDim
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: nav.text
                color: nav.current || nav.hovered ? Theme.text : Theme.textDim
                font.pixelSize: Theme.fontBody
                font.bold: nav.current
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 12
        spacing: 4

        // --- Логотип ---
        Row {
            Layout.leftMargin: 8
            Layout.topMargin: 6
            Layout.bottomMargin: 14
            spacing: 10
            Rectangle {
                width: 32; height: 32; radius: 10
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0; color: Theme.accent }
                    GradientStop { position: 1; color: Theme.accent2 }
                }
                Icon { anchors.centerIn: parent; name: "music"; size: 18; color: "white" }
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: "Audio Player"
                color: Theme.text
                font.pixelSize: 18
                font.bold: true
            }
        }

        NavItem { text: "Главная"; iconName: "home"; current: side.currentPage === "home"; onClicked: side.navigate("home") }
        NavItem { text: "Поиск"; iconName: "search"; current: side.currentPage === "search"; onClicked: side.navigate("search") }
        NavItem { text: "Библиотека"; iconName: "library"; current: side.currentPage === "library"; onClicked: side.navigate("library") }

        Rectangle { Layout.fillWidth: true; Layout.topMargin: 10; Layout.bottomMargin: 6; implicitHeight: 1; color: Theme.border }

        // --- Заголовок «Плейлисты» + кнопка обновить ---
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 8
            Text {
                Layout.fillWidth: true
                text: "ПЛЕЙЛИСТЫ"
                color: Theme.textFaint
                font.pixelSize: 11
                font.letterSpacing: 1.4
                font.bold: true
            }
            IconButton {
                id: refreshButton
                iconName: "refresh"
                size: 28
                iconSize: 16
                tip: "Обновить список"
                onClicked: side.library.refresh()
                // Пока грузится — иконка крутится.
                RotationAnimation on rotation {
                    running: side.library.loadingPlaylists
                    from: 0; to: 360; duration: 900
                    loops: Animation.Infinite
                    onStopped: refreshButton.rotation = 0
                }
            }
        }

        // «Любимые треки» — отдельной строкой над плейлистами.
        PlaylistRow {
            Layout.fillWidth: true
            title: "Любимые треки"
            subtitle: "Ваши ♥"
            liked: true
            current: side.currentPage === "liked"
            onClicked: side.openLiked()
        }

        ListView {
            id: playlistList
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: side.library.playlists
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

            delegate: PlaylistRow {
                required property int index
                required property string name
                required property string ownerName
                required property url imageUrl
                width: playlistList.width - 6
                title: name
                subtitle: ownerName
                source: imageUrl
                current: side.currentPage === "playlist" && side.currentPlaylistRow === index
                onClicked: side.openPlaylist(index)
            }

            // Пока список пуст — подсказка.
            Text {
                anchors.centerIn: parent
                visible: playlistList.count === 0
                text: side.library.loadingPlaylists ? "Загружаем…" : "Плейлистов нет"
                color: Theme.textFaint
                font.pixelSize: Theme.fontSmall
            }
        }

        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.border }

        // --- Профиль внизу: аватар-буква, имя, кнопка «Состояние» ---
        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 6
            spacing: 10
            Rectangle {
                implicitWidth: 32; implicitHeight: 32; radius: 16
                color: Theme.moodColor(side.userName)
                Text {
                    anchors.centerIn: parent
                    text: side.userName.length > 0 ? side.userName.charAt(0).toUpperCase() : "?"
                    color: "white"
                    font.bold: true
                }
            }
            Text {
                Layout.fillWidth: true
                text: side.userName
                color: Theme.text
                font.pixelSize: Theme.fontBody
                elide: Text.ElideRight
            }
            IconButton {
                iconName: "settings"
                size: 32
                iconSize: 18
                active: side.currentPage === "status"
                tip: "Состояние и выход"
                onClicked: side.navigate("status")
            }
        }
    }

    // Строка плейлиста: обложка 40×40 + название + владелец.
    component PlaylistRow: AbstractButton {
        id: row
        property string title
        property string subtitle
        property url source
        property bool liked: false
        property bool current: false
        implicitHeight: 54
        hoverEnabled: true
        focusPolicy: Qt.NoFocus

        background: Rectangle {
            radius: Theme.radiusMedium
            color: row.current ? Theme.surfaceHigh : (row.hovered ? Qt.rgba(1, 1, 1, 0.04) : "transparent")
            Behavior on color { ColorAnimation { duration: Theme.fast } }
        }
        contentItem: RowLayout {
            spacing: 12
            Item {
                Layout.leftMargin: 6
                implicitWidth: 40
                implicitHeight: 40
                CoverImage {
                    anchors.fill: parent
                    visible: !row.liked
                    source: row.source
                }
                Rectangle {   // у «Любимых» — градиент с сердцем
                    anchors.fill: parent
                    visible: row.liked
                    radius: Theme.radiusSmall
                    gradient: Gradient {
                        GradientStop { position: 0; color: Theme.accent }
                        GradientStop { position: 1; color: Theme.accent2 }
                    }
                    Icon { anchors.centerIn: parent; name: "heart"; size: 18; color: "white" }
                }
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 1
                Text {
                    Layout.fillWidth: true
                    text: row.title
                    color: row.current ? Theme.accent : Theme.text
                    font.pixelSize: Theme.fontBody
                    elide: Text.ElideRight
                }
                Text {
                    Layout.fillWidth: true
                    visible: text.length > 0
                    text: row.subtitle
                    color: Theme.textDim
                    font.pixelSize: Theme.fontSmall
                    elide: Text.ElideRight
                }
            }
        }
    }
}
