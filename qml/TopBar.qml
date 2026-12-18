pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Effects
import QtQuick.Window

// Панель-«остров» вверху по центру экрана.
//
//   Свёрнута:  капсула с крутящейся обложкой («пластинка»), бегущим названием и «эквалайзером».
//   Наведение: капсула пружинисто раскрывается в мини-плеер — обложка, название, прогресс, ⏮ ▶ ⏭.
//   Новый трек: капсула коротко «вздрагивает», вокруг пробегает цветное свечение.
//
// Окно больше капсулы (запас под раскрытие и тень) и прозрачное. Чтобы прозрачные края
// не мешали кликать по окнам под ними, задаём маску окна (controller.setMask).
Window {
    id: bar
    required property PlayerController player
    required property TopBarController controller
    signal openMainWindow()

    // Tool — нет на панели задач и в Alt+Tab; без рамки; поверх всех окон; не забирает фокус.
    // На X11/XWayland ещё и BypassWindowManagerHint: оконный менеджер GNOME окном не управляет
    // (как всплывающими меню) — оно стоит ровно там, где мы сказали, на всех рабочих столах,
    // и GNOME не показывает уведомление «Audio Player готов».
    flags: Qt.Tool | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.WindowDoesNotAcceptFocus
           | (controller.canPlaceWindows ? Qt.BypassWindowManagerHint : 0)
    color: "transparent"
    transientParent: null   // самостоятельное окно: не прячется вместе с главным
    width: 560
    height: 210
    title: "Audio Player — панель"

    // --- Размеры капсулы ---
    readonly property int shadowMargin: 28
    readonly property bool hasTrack: player.hasPlayback && player.title.length > 0
    property bool expanded: false
    readonly property size collapsedSize: Qt.size(hasTrack ? 320 : 210, 42)
    readonly property size expandedSize: Qt.size(470, 150)
    readonly property size targetSize: expanded ? expandedSize : collapsedSize

    Component.onCompleted: controller.attach(bar)

    // --- Маска окна: «осязаема» только капсула (с запасом под тень) ---
    function maskFor(size) {
        const m = shadowMargin
        return Qt.rect((width - size.width) / 2 - m, 0, size.width + 2 * m, island.y + size.height + m)
    }
    function updateMask() { controller.setMask(maskFor(targetSize)) }
    onVisibleChanged: if (visible) updateMask()
    onCollapsedSizeChanged: if (!expanded) updateMask()
    onExpandedChanged: {
        if (expanded)
            updateMask()          // раскрываемся — сразу даём место
        else
            shrinkMask.restart()  // сворачиваемся — уменьшаем маску после анимации
    }
    Timer { id: shrinkMask; interval: 650; onTriggered: if (!bar.expanded) bar.updateMask() }

    // Раскрыть чуть с задержкой (не реагировать на случайный пролёт мыши), свернуть — с запасом.
    Timer { id: expandTimer; interval: 120; onTriggered: bar.expanded = true }
    Timer { id: collapseTimer; interval: 450; onTriggered: bar.expanded = false }

    // ---------- Свечение вокруг капсулы ----------
    // Мягкое цветное сияние: «дышит», пока играет музыка, и вспыхивает при смене трека.
    RectangularShadow {
        id: glow
        // Яркость = основа (играет / не играет) × «дыхание» + вспышка при смене трека.
        // Три отдельных свойства, чтобы анимации не мешали друг другу.
        property real base: bar.player.isPlaying ? 0.35 : 0
        property real pulse: 1
        property real boost: 0
        Behavior on base { NumberAnimation { duration: Theme.slow } }
        SequentialAnimation on pulse {
            running: bar.player.isPlaying
            loops: Animation.Infinite
            NumberAnimation { to: 1.45; duration: 1600; easing.type: Easing.InOutSine }
            NumberAnimation { to: 0.6; duration: 1600; easing.type: Easing.InOutSine }
        }

        anchors.fill: island
        radius: island.radius
        blur: 26
        spread: 2
        color: Theme.accent
        opacity: Math.min(1, base * pulse + boost)
        scale: island.scale
    }
    // Обычная тёмная тень — капсула «парит» над рабочим столом.
    RectangularShadow {
        anchors.fill: island
        radius: island.radius
        blur: 20
        offset.y: 6
        color: "#a0000000"
        scale: island.scale
    }

    // ---------- Сама капсула ----------
    Rectangle {
        id: island
        anchors.horizontalCenter: parent.horizontalCenter
        y: 4
        width: bar.targetSize.width
        height: bar.targetSize.height
        radius: Math.min(height / 2, 30)
        color: "#0a0a0f"
        border.color: Qt.rgba(1, 1, 1, 0.08)
        clip: true

        // Пружина: размер «проскакивает» цель и мягко возвращается — как у живого предмета.
        Behavior on width { SpringAnimation { spring: 4; damping: 0.32; epsilon: 0.4 } }
        Behavior on height { SpringAnimation { spring: 4; damping: 0.34; epsilon: 0.4 } }

        HoverHandler {
            id: hover
            onHoveredChanged: {
                if (hovered) {
                    collapseTimer.stop()
                    expandTimer.restart()
                } else {
                    expandTimer.stop()
                    collapseTimer.restart()
                }
            }
        }

        // ================= Свёрнутый вид =================
        Item {
            id: compact
            anchors.fill: parent
            anchors.leftMargin: 7
            anchors.rightMargin: 16
            opacity: bar.expanded ? 0 : 1
            visible: opacity > 0
            Behavior on opacity { NumberAnimation { duration: Theme.fast } }

            // Обложка-«пластинка»: круглая и крутится, пока играет.
            CoverImage {
                id: disc
                width: 28
                height: 28
                anchors.verticalCenter: parent.verticalCenter
                radius: 14
                source: bar.player.coverUrl
                RotationAnimator on rotation {
                    from: 0; to: 360
                    duration: 9000
                    loops: Animation.Infinite
                    running: bar.player.isPlaying
                }
            }

            // Бегущая строка: если название не помещается, оно медленно проезжает туда-обратно.
            Item {
                id: marqueeBox
                anchors.left: disc.right
                anchors.leftMargin: 10
                anchors.right: compactEq.left
                anchors.rightMargin: 10
                anchors.verticalCenter: parent.verticalCenter
                height: marquee.implicitHeight
                clip: true

                Text {
                    id: marquee
                    text: bar.hasTrack ? bar.player.title + "  ·  " + bar.player.artists : "Audio Player"
                    color: Theme.text
                    font.pixelSize: 13
                    font.bold: true
                    readonly property real overflow: Math.max(0, implicitWidth - marqueeBox.width)

                    SequentialAnimation on x {
                        running: marquee.overflow > 0 && !bar.expanded
                        loops: Animation.Infinite
                        PauseAnimation { duration: 1800 }
                        NumberAnimation { to: -marquee.overflow; duration: marquee.overflow * 28; easing.type: Easing.InOutQuad }
                        PauseAnimation { duration: 1200 }
                        NumberAnimation { to: 0; duration: marquee.overflow * 28; easing.type: Easing.InOutQuad }
                        onStopped: marquee.x = 0
                    }
                }
            }

            Equalizer {
                id: compactEq
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                playing: bar.player.isPlaying
                opacity: bar.player.isPlaying ? 1 : 0.35
            }
        }

        // ================= Раскрытый вид =================
        Item {
            id: full
            anchors.fill: parent
            anchors.margins: 16
            opacity: bar.expanded ? 1 : 0
            visible: opacity > 0
            // Содержимое проявляется чуть позже, чем начинает расти капсула, и «подъезжает».
            Behavior on opacity {
                SequentialAnimation {
                    PauseAnimation { duration: bar.expanded ? 110 : 0 }
                    NumberAnimation { duration: Theme.normal }
                }
            }
            transform: Translate {
                y: bar.expanded ? 0 : -10
                Behavior on y { NumberAnimation { duration: Theme.slow; easing.type: Easing.OutCubic } }
            }

            // Обложка: клик — открыть главное окно.
            CoverImage {
                id: bigCover
                width: 92
                height: 92
                anchors.top: parent.top
                anchors.topMargin: 6
                radius: 18
                source: bar.player.coverUrl
                scale: coverMouse.containsMouse ? 1.05 : 1
                Behavior on scale { NumberAnimation { duration: Theme.normal; easing.type: Easing.OutBack } }
                MouseArea {
                    id: coverMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: bar.openMainWindow()
                }
            }

            Column {
                anchors.left: bigCover.right
                anchors.leftMargin: 16
                anchors.right: parent.right
                anchors.top: parent.top
                spacing: 3

                Text {
                    width: parent.width
                    text: bar.hasTrack ? bar.player.title : "Ничего не играет"
                    color: Theme.text
                    font.pixelSize: 16
                    font.bold: true
                    elide: Text.ElideRight
                }
                Text {
                    width: parent.width
                    text: bar.hasTrack ? bar.player.artists : "Нажмите ▶ или откройте плейлист"
                    color: Theme.textDim
                    font.pixelSize: 12
                    elide: Text.ElideRight
                }

                // Прогресс
                Item { width: 1; height: 6 }
                SeekBar {
                    id: progress
                    width: parent.width
                    enabled: bar.hasTrack && bar.player.durationMs > 0
                    from: 0
                    to: Math.max(1, bar.player.durationMs)
                    Connections {
                        target: bar.player
                        function onProgressChanged() {
                            if (!progress.pressed)
                                progress.value = bar.player.progressMs
                        }
                    }
                    onPressedChanged: if (!pressed) bar.player.seek(Math.round(value))
                }
                Item {
                    width: parent.width
                    height: 14
                    Text {
                        text: Theme.formatTime(progress.pressed ? progress.value : bar.player.progressMs)
                        color: Theme.textFaint
                        font.pixelSize: 10
                        font.features: { "tnum": 1 }
                    }
                    Text {
                        anchors.right: parent.right
                        text: Theme.formatTime(bar.player.durationMs)
                        color: Theme.textFaint
                        font.pixelSize: 10
                        font.features: { "tnum": 1 }
                    }
                }

                // Кнопки
                Row {
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: 18
                    IconButton { iconName: "previous"; size: 34; anchors.verticalCenter: parent.verticalCenter; onClicked: bar.player.previous() }
                    IconButton {
                        iconName: bar.player.isPlaying ? "pause" : "play"
                        accent: true
                        size: 38
                        iconSize: 22
                        onClicked: bar.player.togglePlay()
                    }
                    IconButton { iconName: "next"; size: 34; anchors.verticalCenter: parent.verticalCenter; onClicked: bar.player.next() }
                }
            }
        }
    }

    // ---------- Смена трека: «вздрагивание» и вспышка свечения ----------
    Connections {
        target: bar.player
        function onTrackChanged() {
            bump.restart()
            flash.restart()
        }
    }
    SequentialAnimation {
        id: bump
        NumberAnimation { target: island; property: "scale"; to: 1.07; duration: 140; easing.type: Easing.OutQuad }
        NumberAnimation { target: island; property: "scale"; to: 1.0; duration: 420; easing.type: Easing.OutBack }
    }
    SequentialAnimation {
        id: flash
        NumberAnimation { target: glow; property: "boost"; to: 0.7; duration: 180 }
        NumberAnimation { target: glow; property: "boost"; to: 0; duration: 900; easing.type: Easing.OutCubic }
    }
}
