// A button. "fill": the one in the accent colour, else a quiet card; "off" greys it out and takes no touch.
// The colours sit in plain rectangles of their own, one over the other: on the unit's Qt a rectangle with properties of its own
// and a colour that depends on them has come out white.
import QtQuick 2.0

Item {
    id: b
    property string label: ""
    property bool fill: false
    property bool off: false
    property int size: 26
    property int round: 30
    signal clicked()
    height: 64
    opacity: off ? 0.4 : 1
    Rectangle { anchors.fill: parent; radius: b.round; color: ui.card; visible: !b.fill }
    Rectangle { anchors.fill: parent; radius: b.round; color: ui.accent; visible: b.fill }
    Rectangle { anchors.fill: parent; radius: b.round; color: ui.pressed; visible: touch.pressed }
    Text {
        anchors.centerIn: parent; width: parent.width - 16; horizontalAlignment: Text.AlignHCenter; elide: Text.ElideRight
        textFormat: Text.PlainText; text: b.label; color: ui.text; font.pixelSize: b.size; visible: !b.fill
    }
    Text {
        anchors.centerIn: parent; width: parent.width - 16; horizontalAlignment: Text.AlignHCenter; elide: Text.ElideRight
        textFormat: Text.PlainText; text: b.label; color: ui.onAccent; font.pixelSize: b.size; font.weight: Font.DemiBold; visible: b.fill
    }
    MouseArea { id: touch; anchors.fill: parent; enabled: !b.off; onClicked: b.clicked() }
}
