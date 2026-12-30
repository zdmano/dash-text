// The app's place on the home screen: the clock, what the driver display has, and the four buttons.
import QtQuick 2.0

Item {
    id: tile
    Text { y: -6; text: plane.clock; color: ui.text; font.pixelSize: 56; font.weight: Font.Light }
    Rectangle { x: 176; y: 14; width: 10; height: 10; radius: 5; color: ui.good; visible: plane.shown }
    Rectangle { x: 176; y: 14; width: 10; height: 10; radius: 5; color: ui.warn; visible: !plane.shown }
    Text {
        objectName: "note"
        x: 196; y: 2; width: parent.width - 196; height: 58; wrapMode: Text.WordWrap; maximumLineCount: 2; elide: Text.ElideRight; textFormat: Text.PlainText
        text: plane.noteText; color: ui.soft; font.pixelSize: 21
    }
    Card {
        y: 66; width: parent.width; height: 134
        Repeater {
            model: 4
            Text {
                x: 30; y: 11 + index * 28; width: parent.width - 60; elide: Text.ElideRight; textFormat: Text.PlainText
                text: plane.shown && plane.lineSent(index) !== "" ? plane.lineSent(index) : plane.lineText(index); color: ui.text; font.pixelSize: 22
            }
        }
    }
    Btn {
        objectName: "show"; y: 210; width: parent.width - 222; height: 78; round: ui.radius; size: 29; fill: !plane.shown
        label: plane.shown ? "Take off" : "Show on driver display"; onClicked: plane.asked(plane.shown ? 0 : 1)
    }
    Btn { objectName: "full screen"; x: parent.width - 210; y: 210; width: 210; height: 78; round: ui.radius; size: 24; label: "Full screen"; onClicked: plane.fullScreenAsked() }
    Btn {
        objectName: "sound"; y: 298; width: (parent.width - 12) / 2; height: 58; size: 21; off: plane.shown
        label: plane.take ? "Car's sound: taken" : "Car's sound: left alone"; onClicked: plane.asked(plane.take ? 3 : 2)
    }
    Btn {
        objectName: "feed"; x: (parent.width + 12) / 2; y: 298; width: (parent.width - 12) / 2; height: 58; size: 21; fill: plane.feed
        label: plane.feed ? "Feed: on" : "Feed: off"; onClicked: plane.asked(plane.feed ? 5 : 4)
    }
}
