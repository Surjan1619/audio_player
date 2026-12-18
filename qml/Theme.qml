pragma Singleton
import QtQuick

// Theme: all colours, sizes and animation durations in one place.
// `pragma Singleton`: the object exists once, and any QML file of the module
// refers to it by name: Theme.accent, Theme.radiusLarge…
// Want a different accent colour? Change it here and it changes across the whole window.
QtObject {
    // --- Colours: dark theme with a purple accent ---
    readonly property color bg: "#0c0c11"           // window background (between panels)
    readonly property color surface: "#14141b"      // panels: sidebar, content, player
    readonly property color surfaceHigh: "#1c1c26"  // cards, popups
    readonly property color hover: "#252532"        // hover highlight
    readonly property color border: "#22222d"
    readonly property color text: "#f2f2f7"
    readonly property color textDim: "#a3a3b8"      // secondary text
    readonly property color textFaint: "#686880"    // captions, placeholders
    readonly property color accent: "#8f72ff"       // purple
    readonly property color accent2: "#ff6fa3"      // pink, for gradients
    readonly property color ok: "#3fdc98"
    readonly property color error: "#ff6b7a"

    // --- Corner radii and spacing ---
    readonly property int radiusSmall: 6
    readonly property int radiusMedium: 10
    readonly property int radiusLarge: 14
    readonly property int gap: 8          // between window panels
    readonly property int padding: 20     // inside panels

    // --- Font (sizes in pixels) ---
    readonly property int fontSmall: 12
    readonly property int fontBody: 14
    readonly property int fontTitle: 16
    readonly property int fontH2: 24
    readonly property int fontH1: 44

    // --- Animations (ms) ---
    readonly property int fast: 120
    readonly property int normal: 220
    readonly property int slow: 420

    // Time like "3:07" from milliseconds.
    function formatTime(ms) {
        const totalSec = Math.max(0, Math.floor(ms / 1000))
        const sec = totalSec % 60
        return Math.floor(totalSec / 60) + ":" + (sec < 10 ? "0" : "") + sec
    }

    // "Mood" colour for the playlist header: stable for the same name.
    // (It is a fallback; the real cover colour comes from CoverColor.)
    readonly property var moodColors: ["#5b3fd1", "#c23f86", "#2f78c9", "#1d9b73",
                                       "#c7782c", "#8a3fd1", "#3f5bd1", "#c23f4a"]
    function moodColor(text) {
        let hash = 0
        for (let i = 0; i < text.length; ++i)
            hash = (hash * 31 + text.charCodeAt(i)) % 1000003
        return moodColors[hash % moodColors.length]
    }
}
