pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Effects
import QtQuick.Particles
import QtQuick.Shapes
import QtQuick.Window

// Панель-«остров» вверху по центру экрана. Три вида:
//
//   compact — капсула: крутящаяся обложка-«пластинка», бегущее название, «эквалайзер»;
//   peek    — при смене трека капсула сама на 3 секунды раскрывается в уведомление
//             «Сейчас играет» (обложка покрупнее, название, исполнитель);
//   full    — при наведении: мини-плеер — обложка, название, устройство, громкость,
//             прогресс, 🔀 ⏮ ▶ ⏭ 🔁; по клику на устройство — список устройств.
//
// Управление мышью прямо по панели:
//   колесо — громкость, правая кнопка — пауза/играть, средняя — следующий трек,
//   клик по обложке в раскрытом виде — открыть главное окно.
//
// Эффекты: вращающееся цветное кольцо (пока играет), «дышащее» свечение в цвет обложки,
// искры и пробегающий блик при смене трека, размытая обложка фоном раскрытой панели,
// плавная смена обложек, столбики «визуализатора», «волна» от нажатой кнопки.
//
// Окно больше капсулы (запас под раскрытие, тень и искры) и прозрачное. Чтобы прозрачные
// края не мешали кликать по окнам под ними, задаём маску окна (controller.setMask).
Window {
    id: bar
    required property PlayerController player
    required property TopBarController controller
    signal openMainWindow()

    // Tool — нет на панели задач и в Alt+Tab; без рамки; поверх всех окон; не забирает фокус.
    // На X11/XWayland ещё и BypassWindowManagerHint: оконный менеджер GNOME окном не управляет
    // (как всплывающими меню) — оно стоит ровно там, где мы сказали, на всех рабочих столах.
    flags: Qt.Tool | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.WindowDoesNotAcceptFocus
           | (controller.canPlaceWindows ? Qt.BypassWindowManagerHint : 0)
    color: "transparent"
    transientParent: null   // самостоятельное окно: не прячется вместе с главным
    width: 600
    height: 420
    title: "Audio Player — панель"

    // ---------------- Состояние ----------------
    readonly property bool hasTrack: player.hasPlayback && player.title.length > 0
    property bool expanded: false       // мышь над панелью
    property bool peeking: false        // показываем уведомление о новом треке
    property bool devicesOpen: false    // в раскрытом виде открыт список устройств
    property bool volumeShown: false    // крутили колесо — на секунду показываем громкость

    readonly property string mode: expanded ? "full" : (peeking && hasTrack ? "peek" : "compact")
    onPeekingChanged: console.info(topBarLog, "уведомление:", peeking)

    // Цвет обложки — для кольца, свечения, искр и «визуализатора».
    CoverColor { id: coverColor; source: bar.player.coverUrl }
    property color mood: coverColor.ready ? coverColor.color : Theme.accent
    Behavior on mood { ColorAnimation { duration: Theme.slow } }

    // ---------------- Размеры капсулы ----------------
    readonly property size peekSize: Qt.size(400, 72)
    readonly property size expandedSize: Qt.size(500, 196)
    readonly property int deviceRowHeight: 34

    // Целевой размер считаем функцией прямо из исходных свойств (а не через цепочку
    // привязок): так он всегда свежий, даже внутри обработчиков изменений.
    function targetSize() {
        if (expanded) {
            const extra = devicesOpen ? Math.max(1, player.devices.length) * deviceRowHeight + 14 : 0
            return Qt.size(expandedSize.width, expandedSize.height + extra)
        }
        if (peeking && hasTrack)
            return peekSize
        return Qt.size(hasTrack ? 320 : 210, 42)
    }
    readonly property string targetKey: targetSize().width + "x" + targetSize().height

    Component.onCompleted: {
        controller.attach(bar)
        syncMask()
    }

    // Отладочный лог панели. По умолчанию молчит; включить:
    //   QT_LOGGING_RULES="audioplayer.topbar.info=true" ./build/audio_player
    LoggingCategory {
        id: topBarLog
        name: "audioplayer.topbar"
        defaultLogLevel: LoggingCategory.Warning
    }

    // ---------------- Маска окна ----------------
    // «Осязаема» только капсула с запасом 40 px (тень, искры, «пружинный» перелёт размера).
    // Растём — маска сразу становится больше (объединение старой и новой), сжимаемся —
    // уменьшаем её только после анимации, иначе край капсулы на миг стал бы «дырявым».
    readonly property int maskMargin: 40
    property rect currentMask: Qt.rect(0, 0, 0, 0)
    function rectFor(size) {
        return Qt.rect((width - size.width) / 2 - maskMargin, 0,
                       size.width + 2 * maskMargin, island.y + size.height + maskMargin)
    }
    function applyMask(r) {
        currentMask = r
        controller.setMask(r)
    }
    function syncMask() {
        const target = rectFor(targetSize())
        const c = currentMask
        const x1 = Math.min(c.x, target.x), x2 = Math.max(c.x + c.width, target.x + target.width)
        applyMask(c.width === 0 ? target : Qt.rect(x1, 0, x2 - x1, Math.max(c.height, target.height)))
        shrinkMask.restart()
    }
    Timer { id: shrinkMask; interval: 380; onTriggered: bar.applyMask(bar.rectFor(bar.targetSize())) }
    // Qt.callLater — уже после того, как QML пересчитает все привязки.
    onTargetKeyChanged: Qt.callLater(syncMask)
    onVisibleChanged: if (visible) Qt.callLater(syncMask)

    onExpandedChanged: {
        console.info(topBarLog, "раскрыта:", expanded)
        if (!expanded)
            devicesOpen = false
        else
            peeking = false   // мышь пришла — уведомление больше не нужно
    }

    // Раскрыть чуть с задержкой (не реагировать на случайный пролёт мыши), свернуть — с запасом.
    Timer { id: expandTimer; interval: 50; onTriggered: bar.expanded = true }
    Timer { id: collapseTimer; interval: 300; onTriggered: bar.expanded = false }
    Timer { id: peekTimer; interval: 3200; onTriggered: bar.peeking = false }
    Timer { id: volumeTimer; interval: 1200; onTriggered: bar.volumeShown = false }

    // Корневой элемент — родитель ВСЕГО содержимого. HoverHandler на нём считает «мышь внутри»,
    // даже когда она над дочерней кнопкой (кнопки сами принимают наведение для подсветки).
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

        // Колесо мыши — громкость. Тачпад присылает много маленьких шагов, поэтому копим
        // их и меняем громкость на 5 % за каждый «щелчок» колеса (120 единиц).
        WheelHandler {
            property real accumulated: 0
            acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
            onWheel: (event) => {
                accumulated += event.angleDelta.y
                while (Math.abs(accumulated) >= 120) {
                    bar.player.changeVolumeBy(accumulated > 0 ? 5 : -5)
                    accumulated -= accumulated > 0 ? 120 : -120
                }
                bar.volumeShown = true
                volumeTimer.restart()
            }
        }

        // ---------- Свечение вокруг капсулы ----------
        // Мягкое сияние в цвет обложки: «дышит», пока играет музыка, вспыхивает при смене трека.
        RectangularShadow {
            id: glow
            // Яркость = основа (играет / не играет) × «дыхание» + вспышка. Три отдельных
            // свойства, чтобы анимации не мешали друг другу.
            property real base: bar.player.isPlaying ? 0.38 : 0
            property real pulse: 1
            property real boost: 0
            Behavior on base { NumberAnimation { duration: Theme.slow } }
            SequentialAnimation on pulse {
                running: bar.player.isPlaying && bar.visible
                loops: Animation.Infinite
                NumberAnimation { to: 1.45; duration: 1600; easing.type: Easing.InOutSine }
                NumberAnimation { to: 0.6; duration: 1600; easing.type: Easing.InOutSine }
            }
            anchors.fill: island
            radius: island.radius
            blur: 28
            spread: 2
            color: bar.mood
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

        // Маска «форма капсулы» — для эффектов, которые должны быть строго внутри скруглений
        // (обычный clip режет только прямоугольником).
        Item {
            id: islandMask
            anchors.fill: island
            layer.enabled: true
            visible: false
            Rectangle { anchors.fill: parent; radius: island.radius }
        }

        // ---------- Сама капсула ----------
        Rectangle {
            id: island
            anchors.horizontalCenter: parent.horizontalCenter
            y: 4
            width: bar.targetSize().width
            height: bar.targetSize().height
            radius: Math.min(height / 2, 30)
            color: "#0a0a0f"
            clip: true
            // «Пружинистый» размер: OutBack чуть перелетает цель и возвращается.
            Behavior on width { NumberAnimation { duration: 340; easing.type: Easing.OutBack; easing.overshoot: 1.1 } }
            Behavior on height { NumberAnimation { duration: 340; easing.type: Easing.OutBack; easing.overshoot: 1.1 } }

            // Правая кнопка — пауза/играть, средняя — следующий трек (по всей капсуле).
            TapHandler { acceptedButtons: Qt.RightButton; onTapped: bar.player.togglePlay() }
            TapHandler { acceptedButtons: Qt.MiddleButton; onTapped: bar.player.next() }

            // ---------- Фон раскрытой панели: размытая обложка ----------
            Image {
                id: ambientSource
                anchors.fill: parent
                source: bar.player.coverUrl
                sourceSize: Qt.size(64, 64)   // для размытия большая картинка не нужна
                fillMode: Image.PreserveAspectCrop
                asynchronous: true
                visible: false
            }
            MultiEffect {
                anchors.fill: parent
                source: ambientSource
                blurEnabled: true
                blur: 1.0
                blurMax: 48
                saturation: 0.3
                brightness: -0.5
                maskEnabled: true
                maskSource: islandMask
                maskThresholdMin: 0.5
                maskSpreadAtMin: 1.0
                opacity: full.opacity * 0.55
                visible: opacity > 0 && ambientSource.status === Image.Ready
            }
            // Тёмная «вуаль» сверху: на светлой обложке иначе вся панель становилась серой,
            // а мелкий текст — нечитаемым. Внизу темнее — там кнопки и время.
            Rectangle {
                anchors.fill: parent
                opacity: full.opacity
                visible: opacity > 0
                gradient: Gradient {
                    orientation: Gradient.Vertical
                    GradientStop { position: 0.0; color: Qt.rgba(0.04, 0.04, 0.06, 0.35) }
                    GradientStop { position: 1.0; color: Qt.rgba(0.04, 0.04, 0.06, 0.75) }
                }
            }

            // ---------- «Визуализатор»: столбики у нижнего края раскрытой панели ----------
            // Настоящего звука у нас нет (его играет Spotify), поэтому это декоративный ритм:
            // у каждого столбика свой случайный темп и высота.
            Row {
                id: viz
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 6
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: 3
                height: 30
                opacity: full.opacity * (bar.player.isPlaying ? 0.32 : 0)
                visible: opacity > 0
                Repeater {
                    model: 52
                    Rectangle {
                        id: vizBar
                        required property int index
                        readonly property real high: 8 + Math.random() * 22
                        readonly property real low: 2 + Math.random() * 5
                        readonly property int tempo: 200 + Math.random() * 300
                        width: 4
                        radius: 2
                        height: 3
                        anchors.bottom: parent.bottom
                        color: bar.mood
                        SequentialAnimation on height {
                            running: viz.visible && bar.player.isPlaying
                            loops: Animation.Infinite
                            NumberAnimation { to: vizBar.high; duration: vizBar.tempo; easing.type: Easing.InOutSine }
                            NumberAnimation { to: vizBar.low; duration: vizBar.tempo * 1.3; easing.type: Easing.InOutSine }
                        }
                    }
                }
            }

            // ================= compact: капсула =================
            Item {
                id: compact
                anchors.fill: parent
                anchors.leftMargin: 7
                anchors.rightMargin: 16
                opacity: bar.mode === "compact" ? 1 : 0
                visible: opacity > 0
                Behavior on opacity { NumberAnimation { duration: bar.mode === "compact" ? 260 : 110 } }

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
                        running: bar.player.isPlaying && compact.visible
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
                    opacity: bar.volumeShown ? 0 : 1
                    Behavior on opacity { NumberAnimation { duration: Theme.fast } }

                    Text {
                        id: marquee
                        text: bar.hasTrack ? bar.player.title + "  ·  " + bar.player.artists : "Audio Player"
                        color: Theme.text
                        font.pixelSize: 13
                        font.bold: true
                        readonly property real overflow: Math.max(0, implicitWidth - marqueeBox.width)

                        SequentialAnimation on x {
                            running: marquee.overflow > 0 && bar.mode === "compact" && !bar.volumeShown
                            loops: Animation.Infinite
                            PauseAnimation { duration: 1800 }
                            NumberAnimation { to: -marquee.overflow; duration: marquee.overflow * 28; easing.type: Easing.InOutQuad }
                            PauseAnimation { duration: 1200 }
                            NumberAnimation { to: 0; duration: marquee.overflow * 28; easing.type: Easing.InOutQuad }
                            onStopped: marquee.x = 0
                        }
                    }
                }

                // Громкость вместо названия, пока крутят колесо.
                VolumeMeter {
                    anchors.fill: marqueeBox
                    opacity: bar.volumeShown ? 1 : 0
                }

                Equalizer {
                    id: compactEq
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    playing: bar.player.isPlaying && compact.visible
                    color: bar.mood
                    opacity: bar.player.isPlaying ? 1 : 0.35
                }
            }

            // ================= peek: «Сейчас играет» =================
            Item {
                id: peekView
                width: bar.peekSize.width
                height: bar.peekSize.height
                opacity: bar.mode === "peek" ? 1 : 0
                visible: opacity > 0
                Behavior on opacity {
                    NumberAnimation { duration: bar.mode === "peek" ? 300 : 110; easing.type: Easing.InQuad }
                }

                CrossfadeCover {
                    id: peekCover
                    x: 10
                    y: 10
                    width: 52
                    height: 52
                    radius: 14
                    source: bar.player.coverUrl
                }
                Column {
                    anchors.left: peekCover.right
                    anchors.leftMargin: 12
                    anchors.right: peekEq.left
                    anchors.rightMargin: 12
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 1
                    Text {
                        text: "СЕЙЧАС ИГРАЕТ"
                        color: bar.mood
                        font.pixelSize: 9
                        font.bold: true
                        font.letterSpacing: 1.4
                    }
                    Text {
                        width: parent.width
                        text: bar.player.title
                        color: Theme.text
                        font.pixelSize: 14
                        font.bold: true
                        elide: Text.ElideRight
                    }
                    Text {
                        width: parent.width
                        text: bar.player.artists
                        color: Theme.textDim
                        font.pixelSize: 11
                        elide: Text.ElideRight
                    }
                }
                Equalizer {
                    id: peekEq
                    anchors.right: parent.right
                    anchors.rightMargin: 18
                    anchors.verticalCenter: parent.verticalCenter
                    playing: bar.player.isPlaying && peekView.visible
                    color: bar.mood
                }
            }

            // ================= full: мини-плеер =================
            Item {
                id: full
                // Размер — сразу конечный, чтобы ничего не перестраивалось во время анимации.
                width: bar.expandedSize.width
                height: bar.expandedSize.height
                opacity: bar.mode === "full" ? 1 : 0
                visible: opacity > 0
                // Появляется ближе к концу раскрытия (InCubic: медленный старт), гаснет быстро.
                Behavior on opacity {
                    NumberAnimation {
                        duration: bar.mode === "full" ? 300 : 110
                        easing.type: bar.mode === "full" ? Easing.InCubic : Easing.OutCubic
                    }
                }
                transform: Translate { y: (1 - full.opacity) * -8 }   // чуть «подъезжает» сверху

                // Обложка: клик — открыть главное окно.
                CrossfadeCover {
                    id: bigCover
                    x: 18
                    y: 18
                    width: 104
                    height: 104
                    radius: 20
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
                    id: info
                    x: bigCover.x + bigCover.width + 18
                    y: 16
                    width: full.width - x - 18
                    spacing: 2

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

                    // Устройство (клик — список устройств) и громкость.
                    Item {
                        width: parent.width
                        height: 26
                        AbstractButton {
                            id: deviceChip
                            anchors.verticalCenter: parent.verticalCenter
                            width: Math.min(parent.width - volumeBox.width - 10, deviceRow.implicitWidth + 16)
                            height: 22
                            hoverEnabled: true
                            focusPolicy: Qt.NoFocus
                            background: Rectangle {
                                radius: height / 2
                                color: bar.devicesOpen ? Qt.alpha(bar.mood, 0.35)
                                     : deviceChip.hovered ? Qt.rgba(1, 1, 1, 0.12) : Qt.rgba(1, 1, 1, 0.06)
                                Behavior on color { ColorAnimation { duration: Theme.fast } }
                            }
                            contentItem: Item {
                                Row {
                                    id: deviceRow
                                    anchors.verticalCenter: parent.verticalCenter
                                    x: 8
                                    spacing: 5
                                    Icon { name: "speaker"; size: 12; color: bar.mood; anchors.verticalCenter: parent.verticalCenter }
                                    Text {
                                        width: Math.min(implicitWidth, deviceChip.width - 33)
                                        text: bar.player.deviceName || "Выбрать устройство"
                                        color: Theme.text
                                        font.pixelSize: 11
                                        elide: Text.ElideRight
                                        anchors.verticalCenter: parent.verticalCenter
                                    }
                                }
                            }
                            onClicked: {
                                bar.devicesOpen = !bar.devicesOpen
                                if (bar.devicesOpen)
                                    bar.player.refresh()   // свежий список устройств
                            }
                        }
                        Row {
                            id: volumeBox
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 6
                            visible: bar.player.volume >= 0
                            Icon { name: "volume"; size: 14; color: Theme.textDim; anchors.verticalCenter: parent.verticalCenter }
                            SeekBar {
                                id: volumeSlider
                                width: 86
                                anchors.verticalCenter: parent.verticalCenter
                                from: 0
                                to: 100
                                value: bar.player.volume
                                onPressedChanged: if (!pressed) bar.player.setVolume(Math.round(value))
                                Connections {
                                    target: bar.player
                                    function onStateChanged() {
                                        if (!volumeSlider.pressed && bar.player.volume >= 0)
                                            volumeSlider.value = bar.player.volume
                                    }
                                }
                            }
                        }
                    }

                    // Прогресс
                    SeekBar {
                        id: progress
                        width: parent.width
                        enabled: bar.hasTrack && bar.player.durationMs > 0
                        from: 0
                        to: Math.max(1, bar.player.durationMs)
                        Connections {
                            target: bar.player
                            function onProgressChanged() { progress.glideTo(bar.player.progressMs) }
                        }
                        onPressedChanged: if (!pressed) bar.player.seek(Math.round(value))
                    }
                    Item {
                        width: parent.width
                        height: 13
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
                }

                // Кнопки управления — по центру правой части.
                Row {
                    anchors.horizontalCenter: info.horizontalCenter
                    y: 136
                    spacing: 14
                    PanelButton {
                        iconName: "shuffle"
                        size: 30
                        iconSize: 16
                        active: bar.player.shuffle
                        enabled: bar.player.hasPlayback
                        onClicked: bar.player.toggleShuffle()
                    }
                    PanelButton { iconName: "previous"; size: 34; onClicked: bar.player.previous() }
                    PanelButton {
                        iconName: bar.player.isPlaying ? "pause" : "play"
                        accent: true
                        size: 42
                        iconSize: 24
                        onClicked: bar.player.togglePlay()
                    }
                    PanelButton { iconName: "next"; size: 34; onClicked: bar.player.next() }
                    PanelButton {
                        iconName: bar.player.repeatMode === "track" ? "repeatOne" : "repeat"
                        size: 30
                        iconSize: 16
                        active: bar.player.repeatMode !== "off"
                        enabled: bar.player.hasPlayback
                        onClicked: bar.player.cycleRepeat()
                    }
                }
            }

            // ---------- Список устройств (под мини-плеером) ----------
            Column {
                x: 14
                y: bar.expandedSize.height - 8
                width: parent.width - 28
                opacity: bar.devicesOpen && bar.mode === "full" ? 1 : 0
                visible: opacity > 0
                Behavior on opacity { NumberAnimation { duration: Theme.normal } }

                Text {
                    visible: bar.player.devices.length === 0
                    height: bar.deviceRowHeight
                    verticalAlignment: Text.AlignVCenter
                    leftPadding: 10
                    text: "Устройств нет — откройте Spotify на телефоне или компьютере"
                    color: Theme.textDim
                    font.pixelSize: 12
                }
                Repeater {
                    model: bar.player.devices
                    delegate: AbstractButton {
                        id: deviceItem
                        required property var modelData
                        required property int index
                        width: parent.width
                        height: bar.deviceRowHeight
                        hoverEnabled: true
                        focusPolicy: Qt.NoFocus
                        // Строки выезжают по очереди.
                        opacity: 0
                        transform: Translate { id: deviceShift; x: -12 }
                        Component.onCompleted: deviceAppear.start()
                        SequentialAnimation {
                            id: deviceAppear
                            PauseAnimation { duration: 40 * deviceItem.index }
                            ParallelAnimation {
                                NumberAnimation { target: deviceItem; property: "opacity"; to: 1; duration: Theme.normal }
                                NumberAnimation { target: deviceShift; property: "x"; to: 0; duration: Theme.normal; easing.type: Easing.OutCubic }
                            }
                        }
                        background: Rectangle {
                            radius: Theme.radiusMedium
                            color: deviceItem.hovered ? Qt.rgba(1, 1, 1, 0.08) : "transparent"
                        }
                        contentItem: Item {
                            Row {
                                anchors.verticalCenter: parent.verticalCenter
                                x: 10
                                spacing: 10
                                Icon {
                                    name: "speaker"
                                    size: 16
                                    color: deviceItem.modelData.isActive ? bar.mood : Theme.textDim
                                    anchors.verticalCenter: parent.verticalCenter
                                }
                                Text {
                                    text: deviceItem.modelData.name
                                    color: deviceItem.modelData.isActive ? bar.mood : Theme.text
                                    font.pixelSize: 13
                                    font.bold: deviceItem.modelData.isActive
                                    anchors.verticalCenter: parent.verticalCenter
                                }
                            }
                            Equalizer {
                                anchors.right: parent.right
                                anchors.rightMargin: 12
                                anchors.verticalCenter: parent.verticalCenter
                                visible: deviceItem.modelData.isActive
                                playing: bar.player.isPlaying && visible
                                color: bar.mood
                            }
                        }
                        onClicked: {
                            if (!deviceItem.modelData.isActive)
                                bar.player.transferTo(deviceItem.modelData.id)
                            bar.devicesOpen = false
                        }
                    }
                }
            }
        }

        // ---------- Вращающееся цветное кольцо по краю капсулы ----------
        // Кольцо = прямоугольник со скруглением минус такой же поменьше внутри (правило
        // заливки OddEven вырезает середину). Заливка — конический градиент, его угол крутится.
        Shape {
            id: ring
            anchors.fill: island
            scale: island.scale
            preferredRendererType: Shape.CurveRenderer
            readonly property real thickness: 1.6
            property real angle: 0
            opacity: bar.player.isPlaying ? 0.95 : 0.28
            Behavior on opacity { NumberAnimation { duration: Theme.slow } }
            NumberAnimation on angle {
                from: 0; to: 360
                duration: 5200
                loops: Animation.Infinite
                running: bar.player.isPlaying && bar.visible
            }
            ShapePath {
                strokeWidth: -1
                strokeColor: "transparent"
                fillRule: ShapePath.OddEvenFill
                fillGradient: ConicalGradient {
                    centerX: ring.width / 2
                    centerY: ring.height / 2
                    angle: ring.angle
                    GradientStop { position: 0.0; color: bar.mood }
                    GradientStop { position: 0.3; color: Qt.rgba(1, 1, 1, 0.08) }
                    GradientStop { position: 0.5; color: Theme.accent2 }
                    GradientStop { position: 0.75; color: Qt.rgba(1, 1, 1, 0.08) }
                    GradientStop { position: 1.0; color: bar.mood }
                }
                PathRectangle {
                    x: 0; y: 0
                    width: ring.width; height: ring.height
                    radius: island.radius
                }
                PathRectangle {
                    x: ring.thickness; y: ring.thickness
                    width: ring.width - 2 * ring.thickness
                    height: ring.height - 2 * ring.thickness
                    radius: Math.max(0, island.radius - ring.thickness)
                }
            }
        }

        // ---------- Блик: светлая полоса пробегает по капсуле ----------
        Item {
            id: shineLayer
            anchors.fill: island
            scale: island.scale
            visible: shineAnim.running
            layer.enabled: visible
            layer.effect: MultiEffect {
                maskEnabled: true
                maskSource: islandMask
                maskThresholdMin: 0.5
                maskSpreadAtMin: 1.0
            }
            Rectangle {
                id: shine
                width: 70
                height: shineLayer.height * 3
                y: -shineLayer.height
                x: -140
                rotation: 20
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0.0; color: "transparent" }
                    GradientStop { position: 0.5; color: Qt.rgba(1, 1, 1, 0.22) }
                    GradientStop { position: 1.0; color: "transparent" }
                }
            }
        }
        NumberAnimation {
            id: shineAnim
            target: shine
            property: "x"
            from: -140
            to: island.width + 70
            duration: 800
            easing.type: Easing.InOutQuad
        }

        // ---------- Искры при смене трека ----------
        // Система частиц работает только во время «вспышки» (~1,4 с): постоянно запущенная
        // она заставляла бы окно перерисовываться без остановки.
        ParticleSystem {
            id: sparks
            anchors.fill: parent
            running: sparksTimer.running
            onRunningChanged: if (running) Qt.callLater(() => sparkEmitter.burst(56))
        }
        Timer { id: sparksTimer; interval: 1400 }
        Emitter {
            id: sparkEmitter
            system: sparks
            anchors.fill: island
            enabled: false          // только залпами (burst), без постоянного потока
            shape: EllipseShape { fill: false }   // искры вылетают с контура капсулы
            lifeSpan: 900
            lifeSpanVariation: 300
            size: 9
            sizeVariation: 4
            endSize: 1
            velocity: AngleDirection { angleVariation: 360; magnitude: 38; magnitudeVariation: 22 }
        }
        ImageParticle {
            system: sparks
            source: "qrc:///particleresources/glowdot.png"
            color: bar.mood
            colorVariation: 0.25
            alpha: 0.9
            entryEffect: ImageParticle.Scale
        }

        // ---------- Реакция на события плеера ----------
        Connections {
            target: bar.player
            function onTrackChanged() {
                bump.restart()
                flash.restart()
                shineAnim.restart()
                sparksTimer.restart()
                if (!bar.expanded && bar.hasTrack) {   // уведомление «Сейчас играет»
                    bar.peeking = true
                    peekTimer.restart()
                }
            }
            function onStateChanged() {
                // Заиграло — по капсуле пробегает блик.
                if (bar.player.isPlaying && !bar.wasPlaying)
                    shineAnim.restart()
                bar.wasPlaying = bar.player.isPlaying
            }
        }
        SequentialAnimation {
            id: bump
            NumberAnimation { target: island; property: "scale"; to: 1.06; duration: 140; easing.type: Easing.OutQuad }
            NumberAnimation { target: island; property: "scale"; to: 1.0; duration: 420; easing.type: Easing.OutBack }
        }
        SequentialAnimation {
            id: flash
            NumberAnimation { target: glow; property: "boost"; to: 0.75; duration: 180 }
            NumberAnimation { target: glow; property: "boost"; to: 0; duration: 900; easing.type: Easing.OutCubic }
        }
    }
    property bool wasPlaying: false

    // Громкость: значок и полоска (показывается в капсуле, пока крутят колесо).
    component VolumeMeter: Item {
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: Theme.fast } }
        Icon {
            id: meterIcon
            anchors.verticalCenter: parent.verticalCenter
            name: "volume"
            size: 14
            color: Theme.text
        }
        Rectangle {
            anchors.left: meterIcon.right
            anchors.leftMargin: 8
            anchors.right: meterText.left
            anchors.rightMargin: 8
            anchors.verticalCenter: parent.verticalCenter
            height: 4
            radius: 2
            color: Qt.rgba(1, 1, 1, 0.15)
            Rectangle {
                width: parent.width * Math.max(0, bar.player.volume) / 100
                height: parent.height
                radius: 2
                color: bar.mood
                Behavior on width { NumberAnimation { duration: Theme.fast } }
            }
        }
        Text {
            id: meterText
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            text: bar.player.volume >= 0 ? bar.player.volume + "%" : "—"
            color: Theme.textDim
            font.pixelSize: 11
            font.features: { "tnum": 1 }
        }
    }

    // Кнопка панели: обычная IconButton + «волна» (кольцо расходится от кнопки при нажатии).
    component PanelButton: IconButton {
        id: pbtn
        anchors.verticalCenter: parent ? parent.verticalCenter : undefined
        Rectangle {
            id: ripple
            anchors.centerIn: parent
            width: pbtn.width
            height: width
            radius: width / 2
            color: "transparent"
            border.width: 2
            border.color: pbtn.accent ? Theme.text : bar.mood
            opacity: 0
        }
        ParallelAnimation {
            id: rippleAnim
            NumberAnimation { target: ripple; property: "scale"; from: 0.9; to: 1.7; duration: 420; easing.type: Easing.OutCubic }
            NumberAnimation { target: ripple; property: "opacity"; from: 0.8; to: 0; duration: 420 }
        }
        onPressed: rippleAnim.restart()
    }
}
