// a row with a switch: the whole row takes the touch
import QtQuick 2.0

Item {
    id: row
    property string name: ""
    property string detail: ""
    property bool on: false
    property bool off: false
    signal clicked()
    height: 92
    opacity: off ? 0.4 : 1
    Text { x: 30; y: row.detail === "" ? 29 : 14; text: row.name; color: ui.text; font.pixelSize: 26 }
    Text { x: 30; y: 50; width: parent.width - 170; elide: Text.ElideRight; visible: row.detail !== ""; text: row.detail; color: ui.soft; font.pixelSize: 21 }
    Item {
        x: parent.width - 114; y: 22; width: 84; height: 48
        Rectangle { anchors.fill: parent; radius: 24; color: ui.line; visible: !row.on }
        Rectangle { anchors.fill: parent; radius: 24; color: ui.good; visible: row.on }
        Rectangle { x: row.on ? 40 : 4; y: 4; width: 40; height: 40; radius: 20; color: "#ffffff" }
    }
    MouseArea { anchors.fill: parent; enabled: !row.off; onClicked: row.clicked() }
}
