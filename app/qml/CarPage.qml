// What the car tells a Qt app, as it comes: the drawing shows which part is no longer as it was when the recording began.
import QtQuick 2.0

Item {
    id: carPage
    Head { title: "Car"; onBack: plane.go("home") }
    CarTop {
        objectName: "car"
        x: 34; y: 96; width: 212
        doorFL: plane.differs(40); doorFR: plane.differs(41); doorRL: plane.differs(42); doorRR: plane.differs(43); tailgate: plane.differs(44)
        windowFL: plane.differs(45); windowFR: plane.differs(46); windowRL: plane.differs(47); windowRR: plane.differs(48); sunroof: plane.differs(49)
        wheelFL: plane.differs(5); wheelFR: plane.differs(6); wheelRL: plane.differs(7); wheelRR: plane.differs(8)
    }
    Row {
        x: 8; y: 664; spacing: 10
        Rectangle { y: 6; width: 22; height: 14; radius: 4; color: ui.warn }
        Text { width: 240; wrapMode: Text.WordWrap; text: "no longer as it was when the recording began. Not \"open\": what the car's codes mean is not worked out. The left of the picture is taken as the driver's side."; color: ui.soft; font.pixelSize: 17 }
    }
    Btn {
        objectName: "diag signals"; x: 290; y: 96; width: parent.width - 290; height: 78; round: ui.radius; size: 27; fill: !plane.recording; off: !plane.recording && plane.busy
        label: plane.recording ? "Stop recording" : "Start recording"
        onClicked: { plane.recording = !plane.recording; plane.asked(plane.recording ? 8 : 9) }
    }
    Card {
        x: 290; y: 186; width: parent.width - 290; height: parent.height - 186
        Flickable {
            id: sheet
            x: 20; y: 16; width: parent.width - 40; height: parent.height - 32; clip: true
            contentWidth: width; contentHeight: words.height
            Text {
                id: words
                objectName: "signals"
                width: sheet.width; wrapMode: Text.WordWrap; textFormat: Text.PlainText; color: ui.text; font.pixelSize: 18
                text: plane.signalsText !== "" ? plane.signalsText
                    : plane.recording ? "Listening to the car."
                    : "Start recording listens to what the car tells a Qt app (doors, windows, sunroof, the trip computer with the range, tyre state, night mode, power mode) and writes every change to dash-text-signals.txt on a USB stick and to the app's folder. It asks nothing of the car and sets nothing."
            }
        }
    }
}
