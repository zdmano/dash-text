// a round button with one of the app's pictures
import QtQuick 2.0

Item {
    id: r
    property string kind: "back"
    signal clicked()
    width: 72; height: 72
    Rectangle { anchors.fill: parent; radius: 36; color: ui.card }
    Rectangle { anchors.fill: parent; radius: 36; color: ui.pressed; visible: touch.pressed }
    Icon { anchors.centerIn: parent; kind: r.kind }
    MouseArea { id: touch; anchors.fill: parent; onClicked: r.clicked() }
}
