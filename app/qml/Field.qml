// a line to type into with the app's own keys: a touch chooses it
import QtQuick 2.0

Item {
    id: field
    property string value: ""
    property string hint: ""
    property bool chosen: false
    property bool off: false
    signal clicked()
    height: 60
    opacity: off ? 0.4 : 1
    Rectangle { anchors.fill: parent; radius: 18; color: ui.card }
    Rectangle { anchors.fill: parent; radius: 18; color: "transparent"; border.width: 2; border.color: ui.accent; visible: field.chosen }
    Text {
        x: 20; width: parent.width - 40; anchors.verticalCenter: parent.verticalCenter; elide: Text.ElideLeft; textFormat: Text.PlainText
        text: field.value + (field.chosen ? "|" : ""); color: ui.text; font.pixelSize: 24; visible: field.value !== "" || field.chosen
    }
    Text {
        x: 20; width: parent.width - 40; anchors.verticalCenter: parent.verticalCenter; elide: Text.ElideRight
        text: field.hint; color: ui.soft; font.pixelSize: 22; visible: field.value === "" && !field.chosen
    }
    MouseArea { anchors.fill: parent; enabled: !field.off; onClicked: field.clicked() }
}
