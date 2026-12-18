import QtQuick
import QtQuick.Controls

// Круглая кнопка с иконкой.
//   accent: true  — залитая кнопка (главная ▶ в плеере);
//   active: true  — иконка подсвечена акцентным цветом (например, «устройства» открыты).
// Подсказка при наведении: tip: "Следующий трек".
AbstractButton {
    id: btn
    property string iconName
    property real iconSize: 20
    property int size: 36
    property bool accent: false
    property bool active: false
    property string tip

    implicitWidth: size
    implicitHeight: size
    hoverEnabled: true
    focusPolicy: Qt.NoFocus

    ToolTip.visible: hovered && tip.length > 0
    ToolTip.text: tip
    ToolTip.delay: 600

    contentItem: Item {
        Icon {
            anchors.centerIn: parent
            name: btn.iconName
            size: btn.iconSize
            opacity: btn.enabled ? 1 : 0.35
            color: btn.accent ? Theme.bg
                 : btn.active ? Theme.accent
                 : btn.hovered ? Theme.text : Theme.textDim
            Behavior on color { ColorAnimation { duration: Theme.fast } }
        }
    }
    background: Rectangle {
        radius: width / 2
        color: btn.accent ? Theme.text : (btn.hovered ? Theme.hover : "transparent")
        Behavior on color { ColorAnimation { duration: Theme.fast } }
    }

    // Нажатие — кнопка «проседает», наведение на главную — чуть растёт.
    scale: pressed ? 0.9 : (hovered && accent ? 1.07 : 1.0)
    Behavior on scale { NumberAnimation { duration: Theme.fast; easing.type: Easing.OutCubic } }
}
