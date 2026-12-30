// The full view's first page: the clock, the driver display's lines with the one big button, the car's values, the ways on.
import QtQuick 2.0

Item {
    id: home
    Text { y: 10; text: plane.clock; color: ui.text; font.pixelSize: 40; font.weight: Font.Light }
    Row {
        anchors.horizontalCenter: parent.horizontalCenter; y: 22; spacing: 10
        Item {
            width: 10; height: 28
            Rectangle { y: 9; width: 10; height: 10; radius: 5; color: ui.good; visible: plane.shown }
            Rectangle { y: 9; width: 10; height: 10; radius: 5; color: ui.warn; visible: !plane.shown }
        }
        Text { objectName: "status"; text: plane.status; color: ui.text; font.pixelSize: 24 }
    }
    Text {
        objectName: "note"
        y: 72; width: parent.width; height: 56; wrapMode: Text.WordWrap; maximumLineCount: 2; elide: Text.ElideRight; textFormat: Text.PlainText
        horizontalAlignment: Text.AlignHCenter; text: plane.noteText; color: ui.soft; font.pixelSize: 21
    }

    Card {                                        // what the driver display has, or will have
        id: display
        y: 136; width: parent.width; height: 250
        Text { x: 30; y: 20; text: plane.shown ? "On the driver display now" : "The four lines"; color: ui.soft; font.pixelSize: 21 }
        Repeater {
            model: 4
            Text {
                objectName: "preview" + index
                x: 30; y: 58 + index * 44; width: 336; elide: Text.ElideRight; textFormat: Text.PlainText
                text: plane.shown && plane.lineSent(index) !== "" ? plane.lineSent(index) : plane.lineText(index); color: ui.text; font.pixelSize: 28
            }
        }
        Item {                                    // the next step, in the accent colour
            objectName: "show"
            x: parent.width - 314; y: 24; width: 290; height: 202
            Rectangle { anchors.fill: parent; radius: ui.radius; color: ui.accent }
            Rectangle { anchors.fill: parent; radius: ui.radius; color: ui.pressed; visible: touch.pressed }
            Text { x: 26; y: 22; text: plane.shown ? "Take off" : "Show"; color: ui.onAccent; font.pixelSize: 38; font.weight: Font.DemiBold }
            Text { x: 26; y: 74; width: 240; wrapMode: Text.WordWrap; text: plane.shown ? "the driver display" : "on driver display"; color: ui.onAccent; font.pixelSize: 23 }
            Rectangle { x: 26; y: 126; width: 56; height: 56; radius: 28; color: ui.onAccent }
            Icon { x: 33; y: 133; kind: "arrow"; ink: ui.accent }
            MouseArea { id: touch; anchors.fill: parent; onClicked: plane.asked(plane.shown ? 0 : 1) }
        }
    }

    Card {                                        // the car, as far as it tells: raw numbers, and what is no longer as it was
        id: values
        objectName: "car card"
        y: 398; width: parent.width; height: 290
        CarTop {
            x: 44; y: 20; width: 97
            doorFL: plane.differs(40); doorFR: plane.differs(41); doorRL: plane.differs(42); doorRR: plane.differs(43); tailgate: plane.differs(44)
            windowFL: plane.differs(45); windowFR: plane.differs(46); windowRL: plane.differs(47); windowRR: plane.differs(48); sunroof: plane.differs(49)
            wheelFL: plane.differs(5); wheelFR: plane.differs(6); wheelRL: plane.differs(7); wheelRR: plane.differs(8)
        }
        Item {
            visible: plane.haveCar
            x: 200; width: parent.width - 230; height: parent.height
            Text { y: 20; text: "Range, as the car tells it"; color: ui.soft; font.pixelSize: 21 }
            Row {
                y: 40; spacing: 12
                Text { objectName: "range"; text: "" + plane.rawWord(36); color: ui.text; font.pixelSize: 80; font.weight: Font.Light }
                Text { y: 52; text: "distance unit " + plane.rawWord(20); color: ui.soft; font.pixelSize: 21 }
            }
            Text { objectName: "average"; y: 142; text: "Average consumption: " + plane.rawWord(24) + "  (unit " + plane.rawWord(12) + ")"; color: ui.text; font.pixelSize: 24 }
            Text {
                objectName: "parts"
                y: 180; width: parent.width; wrapMode: Text.WordWrap; font.pixelSize: 24; color: plane.changedCount() ? ui.warn : ui.text
                text: plane.changedCount() ? "Doors and windows: " + plane.changedCount() + " changed since the recording began" : "Doors and windows: all as when the recording began"
            }
            Text { y: 246; width: parent.width; text: "Raw numbers. Their units and codes are not worked out yet."; color: ui.soft; font.pixelSize: 19 }
        }
        Text {
            objectName: "no car"
            visible: !plane.haveCar
            x: 200; y: 76; width: parent.width - 230; wrapMode: Text.WordWrap; color: ui.soft; font.pixelSize: 24
            text: "No values from the car yet. Start a recording on the Car page: the range, the consumption and what changes then show here."
        }
    }

    Card {                                        // the ways on
        y: 700; width: parent.width; height: 124
        Row {
            anchors.fill: parent
            Repeater {
                model: 5
                Item {
                    objectName: index === 0 ? "nav lines" : index === 1 ? "nav car" : index === 2 ? "nav log" : index === 3 ? "diag" : "nav settings"
                    width: home.width / 5; height: 124
                    Rectangle { anchors.fill: parent; anchors.margins: 8; radius: 26; color: ui.pressed; visible: way.pressed }
                    Icon { anchors.horizontalCenter: parent.horizontalCenter; y: 24; kind: index === 0 ? "lines" : index === 1 ? "car" : index === 2 ? "send" : index === 3 ? "look" : "gear" }
                    Text { anchors.horizontalCenter: parent.horizontalCenter; y: 76; text: index === 0 ? "Lines" : index === 1 ? "Car" : index === 2 ? "Logging" : index === 3 ? "Diagnose" : "Settings"; color: ui.text; font.pixelSize: 19 }
                    MouseArea {
                        id: way
                        anchors.fill: parent
                        onClicked: {
                            if (index === 3) { plane.go("diag"); if (!plane.recording) { plane.report = ""; plane.asked(6) } }
                            else plane.go(index === 0 ? "lines" : index === 1 ? "car" : index === 2 ? "log" : "settings")
                        }
                    }
                }
            }
        }
    }
}
