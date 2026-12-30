// The four lines and the keys; the feed and the car's sound.
import QtQuick 2.0

Item {
    id: lines
    Head { title: "Lines"; onBack: plane.go("home") }
    Text {
        objectName: "note"
        y: 78; width: parent.width; height: 50; wrapMode: Text.WordWrap; maximumLineCount: 2; elide: Text.ElideRight; textFormat: Text.PlainText
        text: plane.noteText; color: ui.soft; font.pixelSize: 20
    }
    Column {
        id: fields
        y: 132; width: parent.width; spacing: 6
        Repeater {
            model: 4
            Item {
                objectName: "line" + index
                property bool chosen: plane.line === index
                width: fields.width; height: 58
                Rectangle { anchors.fill: parent; radius: 18; color: ui.card }
                Rectangle { anchors.fill: parent; radius: 18; color: "transparent"; border.width: 2; border.color: ui.accent; visible: parent.chosen }
                Text {
                    x: 20; width: parent.width - 40; y: 5; elide: Text.ElideRight; textFormat: Text.PlainText
                    text: plane.lineText(index) + (parent.chosen ? "|" : ""); color: ui.text; font.pixelSize: 25
                }
                Text {                            // what the car was given, when that is not what was typed: {time} as 14:05
                    visible: plane.shown && plane.lineSent(index) !== plane.lineText(index)
                    x: 20; width: parent.width - 40; y: 35; elide: Text.ElideRight; textFormat: Text.PlainText
                    text: plane.lineSent(index); color: ui.soft; font.pixelSize: 16
                }
                MouseArea { anchors.fill: parent; onClicked: plane.line = index }
            }
        }
    }
    Row {
        y: 392; spacing: 12
        Btn { objectName: "show"; width: 190; height: 60; fill: !plane.shown; label: plane.shown ? "Take off" : "Show"; onClicked: plane.asked(plane.shown ? 0 : 1) }
        Btn {
            objectName: "sound"; width: 306; height: 60; size: 21; off: plane.shown
            label: plane.take ? "Car's sound: taken" : "Car's sound: left alone"; onClicked: plane.asked(plane.take ? 3 : 2)
        }
        Btn { objectName: "feed"; width: lines.width - 520; height: 60; size: 21; fill: plane.feed; label: plane.feed ? "Feed: on" : "Feed: off"; onClicked: plane.asked(plane.feed ? 5 : 4) }
    }
    KeyPad { id: keys; y: 464; width: parent.width; off: plane.drives; onStruck: plane.press(k) }
}
