// a button: "fill" the main one, else a quiet one; "off" greys it out and takes no touch
import QtQuick 2.0

Rectangle {
    id: b
    property string label: ""
    property bool fill: false
    property bool off: false
    property int size: 24
    signal clicked()
    height: 64; radius: 8
    color: fill ? (touch.pressed ? "#4a9be8" : "#1a73cc") : touch.pressed ? "#3a4652" : "#27313b"
    opacity: off ? 0.4 : 1
    Text {
        anchors.centerIn: parent; width: parent.width - 8; horizontalAlignment: Text.AlignHCenter; elide: Text.ElideRight
        textFormat: Text.PlainText; text: b.label; color: "white"; font.pixelSize: b.size; font.bold: true
    }
    MouseArea { id: touch; anchors.fill: parent; enabled: !b.off; onClicked: b.clicked() }
}
