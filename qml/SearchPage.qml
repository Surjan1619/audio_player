pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// "Search": a text field at the top, results by section below.
//   Empty field → recent queries (click to repeat, × to remove).
//   Text entered → tracks as a list, artists / albums / playlists as card strips.
// Clicking an album or playlist card opens it; ▶ on a card plays right away.
Item {
    id: page
    required property PlayerController player
    required property SearchController search

    signal openCollection()   // an album/playlist is loaded into library: show the playlist page

    // Focus the field right when the page opens and on Ctrl+F (see Main.qml).
    function focusField() {
        field.forceActiveFocus()
        field.selectAll()
    }
    Component.onCompleted: focusField()

    readonly property bool hasQuery: search.query.trim().length > 0

    Flickable {
        id: flick
        anchors.fill: parent
        contentHeight: content.implicitHeight + 40
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}

        ColumnLayout {
            id: content
            x: Theme.padding + 8
            y: Theme.padding + 8
            width: flick.width - 2 * x
            spacing: 26

            // ---------- Search field ----------
            Rectangle {
                Layout.fillWidth: true
                Layout.maximumWidth: 560
                implicitHeight: 48
                radius: height / 2
                color: field.activeFocus ? Theme.hover : Theme.surfaceHigh
                border.width: field.activeFocus ? 2 : 1
                border.color: field.activeFocus ? Theme.accent : Theme.border
                Behavior on color { ColorAnimation { duration: Theme.fast } }
                Behavior on border.color { ColorAnimation { duration: Theme.fast } }

                Icon {
                    id: searchIcon
                    anchors.left: parent.left
                    anchors.leftMargin: 16
                    anchors.verticalCenter: parent.verticalCenter
                    name: "search"
                    size: 22
                    color: field.activeFocus ? Theme.text : Theme.textDim
                }

                TextField {
                    id: field
                    anchors.left: searchIcon.right
                    anchors.right: clearButton.left
                    anchors.leftMargin: 8
                    anchors.verticalCenter: parent.verticalCenter
                    placeholderText: "What do you want to listen to?"
                    placeholderTextColor: Theme.textFaint
                    color: Theme.text
                    font.pixelSize: Theme.fontTitle
                    background: null
                    selectByMouse: true
                    text: page.search.query
                    onTextEdited: page.search.query = text
                    onAccepted: page.search.searchNow()
                    Keys.onEscapePressed: page.search.query = ""
                }

                IconButton {
                    id: clearButton
                    anchors.right: parent.right
                    anchors.rightMargin: 8
                    anchors.verticalCenter: parent.verticalCenter
                    iconName: "close"
                    size: 32
                    iconSize: 18
                    opacity: page.hasQuery ? 1 : 0
                    enabled: page.hasQuery
                    tip: "Clear (Esc)"
                    onClicked: { page.search.query = ""; field.forceActiveFocus() }
                    Behavior on opacity { NumberAnimation { duration: Theme.fast } }
                }

                // A thin "running" bar at the bottom of the field while a request is in flight.
                Rectangle {
                    id: loadingBar
                    visible: page.search.loading
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: 3
                    height: 2
                    radius: 1
                    width: parent.width * 0.25
                    color: Theme.accent
                    NumberAnimation on x {
                        running: loadingBar.visible
                        loops: Animation.Infinite
                        from: 24
                        to: loadingBar.parent.width - loadingBar.width - 24
                        duration: 900
                        easing.type: Easing.InOutSine
                    }
                }
            }

            // ---------- Recent queries (empty field) ----------
            ColumnLayout {
                visible: !page.hasQuery
                Layout.fillWidth: true
                spacing: 12

                RowLayout {
                    visible: page.search.recentQueries.length > 0
                    spacing: 12
                    Text { text: "Recent"; color: Theme.text; font.pixelSize: Theme.fontH2; font.bold: true }
                    AbstractButton {
                        id: clearAll
                        hoverEnabled: true
                        contentItem: Text {
                            text: "clear"
                            color: clearAll.hovered ? Theme.text : Theme.textDim
                            font.pixelSize: Theme.fontSmall
                        }
                        onClicked: page.search.clearRecent()
                    }
                }

                Flow {
                    Layout.fillWidth: true
                    spacing: 8
                    Repeater {
                        model: page.search.recentQueries
                        delegate: AbstractButton {
                            id: chip
                            required property string modelData
                            hoverEnabled: true
                            implicitHeight: 36
                            implicitWidth: chipRow.implicitWidth + 28
                            background: Rectangle {
                                radius: height / 2
                                color: chip.hovered ? Theme.hover : Theme.surfaceHigh
                                Behavior on color { ColorAnimation { duration: Theme.fast } }
                            }
                            contentItem: Item {
                                RowLayout {
                                    id: chipRow
                                    anchors.centerIn: parent
                                    spacing: 6
                                    Icon { name: "clock"; size: 14; color: Theme.textFaint }
                                    Text { text: chip.modelData; color: Theme.text; font.pixelSize: Theme.fontBody }
                                    IconButton {
                                        iconName: "close"
                                        size: 20
                                        iconSize: 12
                                        tip: "Remove from recent"
                                        onClicked: page.search.removeRecent(chip.modelData)
                                    }
                                }
                            }
                            onClicked: { page.search.query = chip.modelData; page.search.searchNow() }
                        }
                    }
                }

                // A hint when there are no recent queries either.
                ColumnLayout {
                    visible: page.search.recentQueries.length === 0
                    Layout.topMargin: 60
                    Layout.alignment: Qt.AlignHCenter
                    spacing: 10
                    Icon { Layout.alignment: Qt.AlignHCenter; name: "search"; size: 64; color: Theme.textFaint }
                    Text {
                        Layout.alignment: Qt.AlignHCenter
                        text: "Search for tracks, artists, albums and playlists"
                        color: Theme.textDim
                        font.pixelSize: Theme.fontTitle
                    }
                    Text {
                        Layout.alignment: Qt.AlignHCenter
                        text: "Ctrl+F opens search from anywhere"
                        color: Theme.textFaint
                        font.pixelSize: Theme.fontSmall
                    }
                }
            }

            Text {
                visible: page.search.errorString.length > 0
                text: page.search.errorString
                color: Theme.error
                font.pixelSize: Theme.fontBody
            }

            Text {
                visible: page.hasQuery && !page.search.loading && !page.search.hasResults
                         && page.search.errorString.length === 0
                text: "Nothing found for \"" + page.search.query.trim() + "\""
                color: Theme.textDim
                font.pixelSize: Theme.fontTitle
            }

            // ---------- Tracks ----------
            ColumnLayout {
                id: trackSection
                // 5 tracks first, so artists and albums are visible without scrolling.
                property bool expanded: false
                readonly property int collapsedCount: 5
                visible: page.hasQuery && page.search.tracks.count > 0
                Layout.fillWidth: true
                spacing: 6
                Text { text: "Tracks"; color: Theme.text; font.pixelSize: Theme.fontH2; font.bold: true; Layout.bottomMargin: 6 }

                Repeater {
                    model: page.search.tracks
                    delegate: AbstractButton {
                        id: row
                        required property int index
                        required property string name
                        required property string artists
                        required property string album
                        required property int durationMs
                        required property url imageUrl
                        required property string uri
                        readonly property bool isCurrent: uri === page.player.trackUri

                        visible: trackSection.expanded || index < trackSection.collapsedCount
                        Layout.fillWidth: true
                        implicitHeight: 56
                        hoverEnabled: true
                        focusPolicy: Qt.NoFocus

                        // Rows appear in a "staircase": each one slightly after the previous.
                        opacity: 0
                        transform: Translate { id: rowShift; y: 10 }
                        Component.onCompleted: appear.start()
                        SequentialAnimation {
                            id: appear
                            PauseAnimation { duration: row.index * 30 }
                            ParallelAnimation {
                                NumberAnimation { target: row; property: "opacity"; to: 1; duration: Theme.normal }
                                NumberAnimation { target: rowShift; property: "y"; to: 0; duration: Theme.normal; easing.type: Easing.OutCubic }
                            }
                        }

                        background: Rectangle {
                            radius: Theme.radiusMedium
                            color: row.hovered ? Qt.rgba(1, 1, 1, 0.06) : "transparent"
                            Behavior on color { ColorAnimation { duration: Theme.fast } }
                        }

                        contentItem: RowLayout {
                            spacing: 14
                            Item {
                                Layout.leftMargin: 8
                                implicitWidth: 40
                                implicitHeight: 40
                                CoverImage { anchors.fill: parent; radius: 4; source: row.imageUrl }
                                // On hover, ▶ over the cover (or ⏸ for the playing track).
                                Rectangle {
                                    anchors.fill: parent
                                    radius: 4
                                    color: Qt.rgba(0, 0, 0, 0.55)
                                    visible: row.hovered
                                    Icon {
                                        anchors.centerIn: parent
                                        name: row.isCurrent && page.player.isPlaying ? "pause" : "play"
                                        size: 22
                                        color: "white"
                                    }
                                }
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
                                    text: row.artists + " · " + row.album
                                    color: Theme.textDim
                                    font.pixelSize: Theme.fontSmall
                                    elide: Text.ElideRight
                                }
                            }
                            Equalizer {
                                visible: row.isCurrent
                                playing: page.player.isPlaying
                            }
                            Text {
                                Layout.rightMargin: 12
                                text: Theme.formatTime(row.durationMs)
                                color: Theme.textDim
                                font.pixelSize: Theme.fontSmall
                                font.features: { "tnum": 1 }
                            }
                        }
                        onClicked: row.isCurrent ? page.player.togglePlay() : page.search.playTrack(row.index)
                    }
                }

                AbstractButton {
                    id: moreTracks
                    visible: page.search.tracks.count > trackSection.collapsedCount
                    Layout.leftMargin: 8
                    hoverEnabled: true
                    contentItem: Text {
                        text: trackSection.expanded ? "Show less"
                                                    : "Show all (" + page.search.tracks.count + ")"
                        color: moreTracks.hovered ? Theme.text : Theme.textDim
                        font.pixelSize: Theme.fontSmall
                        font.bold: true
                    }
                    onClicked: trackSection.expanded = !trackSection.expanded
                }
                // A new query collapses it again.
                Connections {
                    target: page.search
                    function onResultsChanged() { trackSection.expanded = false }
                }
            }

            // ---------- Card strips ----------
            CardShelf {
                title: "Artists"
                model: page.search.artists
                round: true
                placeholderIcon: "person"
                onPlay: (row) => page.search.playArtist(row)
                onOpen: (row) => page.search.playArtist(row)   // there is no artist page yet, so play
            }
            CardShelf {
                title: "Albums"
                model: page.search.albums
                onPlay: (row) => page.search.playAlbum(row)
                onOpen: (row) => { page.search.openAlbum(row); page.openCollection() }
            }
            CardShelf {
                title: "Playlists"
                model: page.search.playlists
                onPlay: (row) => page.search.playPlaylist(row)
                onOpen: (row) => { page.search.openPlaylist(row); page.openCollection() }
            }
        }
    }

    // Horizontal card strip with a heading. Defined right here: only search needs it.
    component CardShelf: ColumnLayout {
        id: shelf
        property string title
        property CardListModel model
        property bool round: false            // round photos, for artists
        property string placeholderIcon: "music"
        signal play(int row)
        signal open(int row)

        visible: page.hasQuery && model && model.count > 0
        Layout.fillWidth: true
        spacing: 10

        Text { text: shelf.title; color: Theme.text; font.pixelSize: Theme.fontH2; font.bold: true }

        ListView {
            id: strip
            Layout.fillWidth: true
            implicitHeight: 236
            orientation: ListView.Horizontal
            spacing: 4
            clip: true
            model: shelf.model
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.horizontal: ScrollBar { policy: ScrollBar.AsNeeded }

            delegate: AbstractButton {
                id: card
                required property int index
                required property string name
                required property string subtitle
                required property url imageUrl

                width: 176
                height: 228
                hoverEnabled: true
                focusPolicy: Qt.NoFocus
                transform: Translate {
                    y: card.hovered ? -4 : 0
                    Behavior on y { NumberAnimation { duration: Theme.normal; easing.type: Easing.OutCubic } }
                }

                background: Rectangle {
                    radius: Theme.radiusLarge
                    color: card.hovered ? Theme.hover : "transparent"
                    Behavior on color { ColorAnimation { duration: Theme.normal } }
                }

                contentItem: Column {
                    padding: 10
                    spacing: 8
                    Item {
                        width: card.width - 20
                        height: width
                        CoverImage {
                            anchors.fill: parent
                            radius: shelf.round ? width / 2 : Theme.radiusMedium
                            source: card.imageUrl
                            placeholderIcon: shelf.placeholderIcon
                        }
                        IconButton {
                            anchors.right: parent.right
                            anchors.bottom: parent.bottom
                            anchors.margins: 6
                            anchors.bottomMargin: card.hovered ? 6 : -4
                            opacity: card.hovered ? 1 : 0
                            iconName: "play"
                            accent: true
                            size: 44
                            iconSize: 24
                            tip: "Play"
                            onClicked: shelf.play(card.index)
                            Behavior on opacity { NumberAnimation { duration: Theme.normal } }
                            Behavior on anchors.bottomMargin { NumberAnimation { duration: Theme.normal; easing.type: Easing.OutCubic } }
                        }
                    }
                    Text {
                        width: card.width - 20
                        horizontalAlignment: shelf.round ? Text.AlignHCenter : Text.AlignLeft
                        text: card.name
                        color: Theme.text
                        font.pixelSize: Theme.fontBody
                        font.bold: true
                        elide: Text.ElideRight
                    }
                    Text {
                        width: card.width - 20
                        horizontalAlignment: shelf.round ? Text.AlignHCenter : Text.AlignLeft
                        text: card.subtitle
                        color: Theme.textDim
                        font.pixelSize: Theme.fontSmall
                        elide: Text.ElideRight
                    }
                }
                onClicked: shelf.open(card.index)
            }
        }
    }
}
