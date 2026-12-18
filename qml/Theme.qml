pragma Singleton
import QtQuick

// Тема оформления: все цвета, размеры и длительности анимаций — в одном месте.
// `pragma Singleton` — объект существует в одном экземпляре, в любом QML-файле модуля
// к нему обращаются по имени: Theme.accent, Theme.radiusLarge…
// Хотите другой цвет акцента — меняете здесь, и он поменяется во всём окне.
QtObject {
    // --- Цвета: тёмная тема с фиолетовым акцентом ---
    readonly property color bg: "#0c0c11"           // фон окна (между панелями)
    readonly property color surface: "#14141b"      // панели: боковая, контент, плеер
    readonly property color surfaceHigh: "#1c1c26"  // карточки, всплывающие окна
    readonly property color hover: "#252532"        // подсветка при наведении
    readonly property color border: "#22222d"
    readonly property color text: "#f2f2f7"
    readonly property color textDim: "#a3a3b8"      // второстепенный текст
    readonly property color textFaint: "#686880"    // подписи, заглушки
    readonly property color accent: "#8f72ff"       // фиолетовый
    readonly property color accent2: "#ff6fa3"      // розовый — для градиентов
    readonly property color ok: "#3fdc98"
    readonly property color error: "#ff6b7a"

    // --- Скругления и отступы ---
    readonly property int radiusSmall: 6
    readonly property int radiusMedium: 10
    readonly property int radiusLarge: 14
    readonly property int gap: 8          // между панелями окна
    readonly property int padding: 20     // внутри панелей

    // --- Шрифт (размеры в пикселях) ---
    readonly property int fontSmall: 12
    readonly property int fontBody: 14
    readonly property int fontTitle: 16
    readonly property int fontH2: 24
    readonly property int fontH1: 44

    // --- Анимации (мс) ---
    readonly property int fast: 120
    readonly property int normal: 220
    readonly property int slow: 420

    // Время «3:07» из миллисекунд.
    function formatTime(ms) {
        const totalSec = Math.max(0, Math.floor(ms / 1000))
        const sec = totalSec % 60
        return Math.floor(totalSec / 60) + ":" + (sec < 10 ? "0" : "") + sec
    }

    // Цвет «настроения» для шапки плейлиста: стабильный для одного и того же названия.
    // (Настоящий доминирующий цвет обложки можно вычислять позже — это сложнее.)
    readonly property var moodColors: ["#5b3fd1", "#c23f86", "#2f78c9", "#1d9b73",
                                       "#c7782c", "#8a3fd1", "#3f5bd1", "#c23f4a"]
    function moodColor(text) {
        let hash = 0
        for (let i = 0; i < text.length; ++i)
            hash = (hash * 31 + text.charCodeAt(i)) % 1000003
        return moodColors[hash % moodColors.length]
    }
}
