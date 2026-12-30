// the top of a page: back, its name, the clock
import QtQuick 2.0

Item {
    id: head
    property string title: ""
    property string backName: "back"
    signal back()
    width: parent.width; height: 72
    Round { objectName: head.backName; kind: "back"; onClicked: head.back() }
    Text { x: 92; anchors.verticalCenter: parent.verticalCenter; text: head.title; color: ui.text; font.pixelSize: 30 }
    Text { anchors.right: parent.right; anchors.rightMargin: 6; anchors.verticalCenter: parent.verticalCenter; text: plane.clock; color: ui.soft; font.pixelSize: 24 }
}
