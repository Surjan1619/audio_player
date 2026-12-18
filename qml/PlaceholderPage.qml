import QtQuick

// Placeholder for sections that will come later.
Item {
    id: page
    property string iconName: "search"
    property string title
    property string subtitle

    Column {
        anchors.centerIn: parent
        spacing: 12
        Icon {
            anchors.horizontalCenter: parent.horizontalCenter
            name: page.iconName
            size: 72
            color: Theme.textFaint
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: page.title
            color: Theme.text
            font.pixelSize: Theme.fontH2
            font.bold: true
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: page.subtitle
            color: Theme.textDim
            font.pixelSize: Theme.fontBody
        }
    }
}
