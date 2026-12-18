pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls

// «Библиотека»: все плейлисты сеткой карточек.
// Клик по карточке — открыть, круглая ▶ на карточке (появляется при наведении) — сразу играть.
Item {
    id: page
    required property PlayerController player
    required property LibraryController library

    signal openPlaylist(int row)

    GridView {
        id: grid
        anchors.fill: parent
        anchors.leftMargin: Theme.padding
        anchors.rightMargin: 4
        clip: true
        model: page.library.playlists
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}

        // Сколько колонок помещается: карточка ~190 px, ширина ячейки делится поровну.
        readonly property int columns: Math.max(2, Math.floor((width - 16) / 190))
        cellWidth: (width - 16) / columns
        cellHeight: cellWidth + 64

        header: Column {
            width: grid.width
            topPadding: Theme.padding + 8
            bottomPadding: 16
            Text {
                text: "Библиотека"
                color: Theme.text
                font.pixelSize: 30
                font.bold: true
            }
            Text {
                text: page.library.loadingPlaylists ? "Загружаем…" : page.library.playlists.count + " плейлистов"
                color: Theme.textDim
                font.pixelSize: Theme.fontBody
            }
        }

        delegate: Item {
            id: cell
            required property int index
            required property string name
            required property string uri
            required property string ownerName
            required property int trackCount
            required property url imageUrl
            width: grid.cellWidth
            height: grid.cellHeight

            AbstractButton {
                id: card
                anchors.fill: parent
                anchors.margins: 6
                hoverEnabled: true

                // При наведении карточка чуть приподнимается.
                transform: Translate {
                    y: card.hovered ? -4 : 0
                    Behavior on y { NumberAnimation { duration: Theme.normal; easing.type: Easing.OutCubic } }
                }

                background: Rectangle {
                    radius: Theme.radiusLarge
                    color: card.hovered ? Theme.hover : Theme.surfaceHigh
                    Behavior on color { ColorAnimation { duration: Theme.normal } }
                }

                contentItem: Column {
                    padding: 12
                    spacing: 8

                    Item {
                        width: card.width - 24
                        height: width
                        CoverImage {
                            anchors.fill: parent
                            radius: Theme.radiusMedium
                            source: cell.imageUrl
                        }
                        // Кнопка ▶ выезжает снизу при наведении.
                        IconButton {
                            anchors.right: parent.right
                            anchors.bottom: parent.bottom
                            anchors.margins: 8
                            anchors.bottomMargin: card.hovered ? 8 : -2
                            opacity: card.hovered ? 1 : 0
                            iconName: "play"
                            accent: true
                            size: 44
                            iconSize: 24
                            tip: "Играть"
                            onClicked: page.player.playContext(cell.uri, "")
                            Behavior on opacity { NumberAnimation { duration: Theme.normal } }
                            Behavior on anchors.bottomMargin { NumberAnimation { duration: Theme.normal; easing.type: Easing.OutCubic } }
                        }
                    }
                    Text {
                        width: card.width - 24
                        text: cell.name
                        color: Theme.text
                        font.pixelSize: Theme.fontBody
                        font.bold: true
                        elide: Text.ElideRight
                    }
                    Text {
                        width: card.width - 24
                        text: (cell.ownerName ? cell.ownerName + " · " : "") + cell.trackCount + " тр."
                        color: Theme.textDim
                        font.pixelSize: Theme.fontSmall
                        elide: Text.ElideRight
                    }
                }
                onClicked: page.openPlaylist(cell.index)
            }
        }
    }
}
