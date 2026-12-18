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
    // Ширина свёрнутой капсулы плавно меняется, когда появляется/пропадает трек.
    property real collapsedWidth: hasTrack ? 320 : 210
    Behavior on collapsedWidth { NumberAnimation { duration: Theme.slow; easing.type: Easing.InOutCubic } }
    readonly property size collapsedSize: Qt.size(collapsedWidth, 42)
    readonly property size expandedSize: Qt.size(470, 150)

    // «Раскрытость» 0 → 1. Одно число управляет всем: размером капсулы и прозрачностью
    // обоих видов. Анимируется только оно, поэтому всё движется согласованно, без рывков.
    property real openness: expanded ? 1 : 0
    // OutCubic — быстрый старт и мягкая остановка: реакция ощущается мгновенной.
    Behavior on openness { NumberAnimation { duration: 240; easing.type: Easing.OutCubic } }
    function mix(a, b, t) { return a + (b - a) * t }   // плавный переход от a к b

    Component.onCompleted: controller.attach(bar)

    // Отладочный лог панели. По умолчанию молчит; включить:
    //   QT_LOGGING_RULES="audioplayer.topbar.info=true" ./build/audio_player
    LoggingCategory {
        id: topBarLog
        name: "audioplayer.topbar"
        defaultLogLevel: LoggingCategory.Warning
    }

    // --- Маска окна: «осязаема» только капсула (с запасом под тень) ---
    function maskFor(size) {
        const m = shadowMargin
        return Qt.rect((width - size.width) / 2 - m, 0, size.width + 2 * m, island.y + size.height + m)
    }
    // Размер считаем прямо из expanded/hasTrack, а не через отдельное свойство-привязку:
    // в обработчике onExpandedChanged такая привязка может быть ещё не пересчитана
    // (QML обновляет зависимые привязки после обработчиков) — и маска получилась бы старой.
    function updateMask() {
        controller.setMask(maskFor(expanded ? expandedSize : Qt.size(hasTrack ? 320 : 210, 42)))
    }
    onVisibleChanged: if (visible) updateMask()
    onHasTrackChanged: if (!expanded) updateMask()
    onExpandedChanged: {
        console.info(topBarLog, "раскрыта:", expanded)
        if (expanded)
            updateMask()          // раскрываемся — сразу даём место
        else
            shrinkMask.restart()  // сворачиваемся — уменьшаем маску после анимации
    }
    Timer { id: shrinkMask; interval: 280; onTriggered: if (!bar.expanded) bar.updateMask() }

    // Раскрыть чуть с задержкой (не реагировать на случайный пролёт мыши), свернуть — с запасом.
    Timer { id: expandTimer; interval: 50; onTriggered: bar.expanded = true }
    Timer { id: collapseTimer; interval: 300; onTriggered: bar.expanded = false }

    // Корневой элемент — родитель ВСЕГО содержимого (свечения, капсулы, кнопок).
    // HoverHandler на нём считает «мышь внутри», даже когда она над дочерней кнопкой:
    // кнопки сами принимают наведение (для подсветки), и обработчик на соседнем элементе
    // под ними наведение терял — панель начинала сворачиваться над кнопками.
    // «Осязаемая» часть окна — маска: она меняется только в начале раскрытия и после
    // сворачивания, поэтому раскрытие и сворачивание не перебивают друг друга.
    Item {
        id: content
        anchors.fill: parent

        HoverHandler {
            id: hover
            onHoveredChanged: {
                console.info(topBarLog, "наведение:", hovered)
                if (hovered) {
                    collapseTimer.stop()
                    expandTimer.restart()
                } else {
                    expandTimer.stop()
                    collapseTimer.restart()
                }
            }
        }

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
            // Свечение окрашивается в цвет обложки играющего трека.
            color: glowCover.ready ? glowCover.color : Theme.accent
            Behavior on color { ColorAnimation { duration: Theme.slow } }
            CoverColor { id: glowCover; source: bar.player.coverUrl }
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
            width: bar.mix(bar.collapsedSize.width, bar.expandedSize.width, bar.openness)
            height: bar.mix(bar.collapsedSize.height, bar.expandedSize.height, bar.openness)
            radius: Math.min(height / 2, 30)
            color: "#0a0a0f"
            border.color: Qt.rgba(1, 1, 1, 0.08)
            clip: true


            // ================= Свёрнутый вид =================
            Item {
                id: compact
                anchors.fill: parent
                anchors.leftMargin: 7
                anchors.rightMargin: 16
                // Исчезает в первой трети раскрытия.
                opacity: Math.max(0, 1 - bar.openness * 3)
                visible: opacity > 0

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
                            running: marquee.overflow > 0 && bar.openness === 0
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
                // Размер — сразу конечный (а не «по капсуле»), чтобы ничего не перестраивалось
                // во время анимации. Появляется только в последней трети раскрытия, когда капсула
                // уже почти полного размера, — поэтому обложка не бывает обрезанной.
                x: 16
                y: 16
                width: bar.expandedSize.width - 32
                height: bar.expandedSize.height - 32
                opacity: Math.max(0, (bar.openness - 0.7) / 0.3)
                visible: opacity > 0
                transform: Translate { y: (1 - full.opacity) * -8 }   // чуть «подъезжает» сверху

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
                                progress.glideTo(bar.player.progressMs)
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
}
