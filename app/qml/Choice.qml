// a row with a name and a few choices side by side; the chosen one is in the accent colour
import QtQuick 2.0

Item {
    id: row
    property string name: ""
    property string names: ""                     // the choices, with | between them
    property string tag: ""                       // objectName of a choice: tag + its number
    property int chosen: 0
    property bool off: false
    signal picked(int which)
    height: 126
    opacity: off ? 0.4 : 1
    Text { x: 30; y: 12; text: row.name; color: ui.text; font.pixelSize: 26 }
    Rectangle { x: 30; y: 52; width: parent.width - 60; height: 62; radius: 31; color: ui.line }
    Row {
        id: parts
        x: 30; y: 52; width: parent.width - 60; height: 62
        property variant all: row.names.split("|")
        Repeater {
            model: parts.all.length
            Item {
                objectName: row.tag + index
                property bool mine: row.chosen === index
                width: parts.width / parts.all.length; height: 62
                Rectangle { anchors.fill: parent; anchors.margins: 4; radius: 27; color: ui.accent; visible: parent.mine }
                Text { anchors.centerIn: parent; text: parts.all[index]; color: ui.text; font.pixelSize: 22; visible: !parent.mine }
                Text { anchors.centerIn: parent; text: parts.all[index]; color: ui.onAccent; font.pixelSize: 22; font.weight: Font.DemiBold; visible: parent.mine }
                MouseArea { anchors.fill: parent; enabled: !row.off; onClicked: row.picked(index) }
            }
        }
    }
}
