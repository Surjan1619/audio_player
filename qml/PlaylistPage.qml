pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Playlist screen (or "Liked Songs"): a large header with the cover and the track list.
// Double-click a track (or click ▶ on hover) to play from that track.
Item {
    id: page
    required property PlayerController player
    required property LibraryController library

    // The "Album" column: hidden in a narrow window and on an album's own page (it is the same everywhere there).
    readonly property bool wide: width > 760 && page.library.currentKind !== "album"
    // The header "glow" colour is the main colour of the playlist/album cover (fallback: based on the name).
    property color mood: page.library.currentIsLiked ? Theme.accent
                       : headerCover.ready ? headerCover.color
                       : Theme.moodColor(page.library.currentTitle)
    Behavior on mood { ColorAnimation { duration: Theme.slow } }
    CoverColor { id: headerCover; source: page.library.currentImageUrl }

    // The coloured "glow" at the top scrolls away together with the header.
    Rectangle {
        width: parent.width
        height: 360
        // Parallax: when scrolling, the background moves up 2 times slower than the list.
        // originY - contentY = 0 when the list is at the very top, and negative when scrolled down.
        y: Math.min(0, list.originY - list.contentY) * 0.5
        gradient: Gradient {
            GradientStop { position: 0; color: Qt.alpha(page.mood, 0.55) }
            GradientStop { position: 1; color: "transparent" }
        }
    }

    ListView {
        id: list
        anchors.fill: parent
        clip: true
        model: page.library.tracks
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}
        cacheBuffer: 600   // create rows slightly below the screen in advance: smoother scrolling

        header: ColumnLayout {
            width: list.width
            spacing: 0

            // ---------- Header ----------
            RowLayout {
                Layout.fillWidth: true
                Layout.margins: 28
                Layout.bottomMargin: 20
                spacing: 24

                Item {
                    implicitWidth: 196
                    implicitHeight: 196
                    CoverImage {
                        anchors.fill: parent
                        visible: !page.library.currentIsLiked
                        radius: Theme.radiusMedium
                        source: page.library.currentImageUrl
                    }
                    Rectangle {
                        anchors.fill: parent
                        visible: page.library.currentIsLiked
                        radius: Theme.radiusMedium
                        gradient: Gradient {
                            GradientStop { position: 0; color: Theme.accent }
                            GradientStop { position: 1; color: Theme.accent2 }
                        }
                        Icon { anchors.centerIn: parent; name: "heart"; size: 72; color: "white" }
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignBottom
                    spacing: 6
                    Text {
                        text: ({ liked: "COLLECTION", album: "ALBUM" })[page.library.currentKind] ?? "PLAYLIST"
                        color: Theme.textDim
                        font.pixelSize: 11
                        font.letterSpacing: 1.5
                        font.bold: true
                    }
                    Text {
                        Layout.fillWidth: true
                        text: page.library.currentTitle
                        color: Theme.text
                        font.pixelSize: page.wide ? Theme.fontH1 : 30
                        font.bold: true
                        elide: Text.ElideRight
                        maximumLineCount: 2
                        wrapMode: Text.Wrap
                    }
                    Text {
                        Layout.fillWidth: true
                        text: page.library.currentSubtitle
                        color: Theme.textDim
                        font.pixelSize: Theme.fontBody
                        elide: Text.ElideRight
                    }
                }
            }

            // ---------- "Play" button and loading status ----------
            RowLayout {
                Layout.leftMargin: 28
                Layout.bottomMargin: 16
                spacing: 16
                IconButton {
                    iconName: "play"
                    accent: true
                    size: 56
                    iconSize: 30
                    enabled: page.library.tracks.count > 0
                    tip: "Play from the start"
                    onClicked: page.library.playRow(0)
                }
                BusyIndicator {
                    visible: page.library.loadingTracks
                    running: visible
                    implicitWidth: 28
                    implicitHeight: 28
                }
                Text {
                    visible: page.library.loadingTracks
                    text: "Loading tracks… " + page.library.tracks.count
                          + (page.library.currentTotal > 0 ? " of " + page.library.currentTotal : "")
                    color: Theme.textDim
                    font.pixelSize: Theme.fontSmall
                }
            }

            Text {
                Layout.fillWidth: true
                Layout.leftMargin: 28
                Layout.rightMargin: 28
                Layout.bottomMargin: 12
                visible: page.library.errorString.length > 0
                text: page.library.errorString
                color: Theme.error
                font.pixelSize: Theme.fontSmall
                wrapMode: Text.WordWrap
            }

            // ---------- Column headers ----------
            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 20
                Layout.rightMargin: 28
                spacing: 16
                Text { Layout.preferredWidth: 28; horizontalAlignment: Text.AlignRight; text: "#"; color: Theme.textFaint; font.pixelSize: Theme.fontSmall }
                Text { Layout.fillWidth: true; text: "Title"; color: Theme.textFaint; font.pixelSize: Theme.fontSmall }
                Text { visible: page.wide; Layout.preferredWidth: list.width * 0.28; text: "Album"; color: Theme.textFaint; font.pixelSize: Theme.fontSmall }
                Item {
                    Layout.preferredWidth: 48
                    implicitHeight: 16
                    Icon { anchors.right: parent.right; name: "clock"; size: 16; color: Theme.textFaint }
                }
            }
            Rectangle {
                Layout.fillWidth: true
                Layout.leftMargin: 20
                Layout.rightMargin: 20
                Layout.topMargin: 8
                Layout.bottomMargin: 8
                implicitHeight: 1
                color: Theme.border
            }
        }

        // ---------- Track row ----------
        delegate: AbstractButton {
            id: row
            required property int index
            required property string name
            required property string artists
            required property string album
            required property int durationMs
            required property url imageUrl
            required property string uri

            readonly property bool isCurrent: uri.length > 0 && uri === page.player.trackUri

            x: 12
            width: list.width - 24
            height: 58
            hoverEnabled: true
            focusPolicy: Qt.NoFocus

            background: Rectangle {
                radius: Theme.radiusMedium
                color: row.hovered ? Qt.rgba(1, 1, 1, 0.06) : "transparent"
                Behavior on color { ColorAnimation { duration: Theme.fast } }
            }

            contentItem: RowLayout {
                spacing: 16

                // Number → ▶ on hover → an "equalizer" for the current track.
                Item {
                    Layout.leftMargin: 8
                    Layout.preferredWidth: 28
                    implicitHeight: 28
                    Text {
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        visible: !row.hovered && !row.isCurrent
                        text: row.index + 1
                        color: Theme.textDim
                        font.pixelSize: Theme.fontBody
                        font.features: { "tnum": 1 }
                    }
                    Equalizer {
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        visible: row.isCurrent && !row.hovered
                        playing: page.player.isPlaying
                    }
                    IconButton {
                        anchors.centerIn: parent
                        visible: row.hovered
                        iconName: row.isCurrent && page.player.isPlaying ? "pause" : "play"
                        size: 28
                        iconSize: 18
                        onClicked: row.isCurrent ? page.player.togglePlay() : page.library.playRow(row.index)
                    }
                }

                CoverImage {
                    implicitWidth: 40
                    implicitHeight: 40
                    radius: 4
                    source: row.imageUrl
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Text {
                        Layout.fillWidth: true
                        text: row.name
                        color: row.isCurrent ? Theme.accent : Theme.text
                        font.pixelSize: Theme.fontBody
                        elide: Text.ElideRight
                    }
                    Text {
                        Layout.fillWidth: true
                        text: row.artists
                        color: Theme.textDim
                        font.pixelSize: Theme.fontSmall
                        elide: Text.ElideRight
                    }
                }

                Text {
                    visible: page.wide
                    Layout.preferredWidth: list.width * 0.28
                    text: row.album
                    color: Theme.textDim
                    font.pixelSize: Theme.fontSmall
                    elide: Text.ElideRight
                }

                Text {
                    Layout.preferredWidth: 48
                    Layout.rightMargin: 8
                    horizontalAlignment: Text.AlignRight
                    text: Theme.formatTime(row.durationMs)
                    color: Theme.textDim
                    font.pixelSize: Theme.fontSmall
                    font.features: { "tnum": 1 }
                }
            }

            onDoubleClicked: page.library.playRow(row.index)
        }

        footer: Item { width: list.width; height: 24 }

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            y: list.headerItem ? list.headerItem.height + 40 + list.originY - list.contentY : 300
            visible: list.count === 0 && !page.library.loadingTracks && page.library.errorString.length === 0
            text: "Nothing here yet"
            color: Theme.textFaint
            font.pixelSize: Theme.fontBody
        }
    }
}
