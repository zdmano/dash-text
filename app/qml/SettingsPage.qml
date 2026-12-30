// Settings: the look, and what this is.
import QtQuick 2.0

Item {
    id: settings
    property int tab: 0
    Head { title: "Settings"; onBack: plane.go("home") }
    Row {
        y: 96; spacing: 8
        Btn { objectName: "tab look"; width: 169; height: 64; round: 32; fill: settings.tab === 0; label: "Look"; onClicked: settings.tab = 0 }
        Btn { objectName: "tab about"; width: 169; height: 64; round: 32; fill: settings.tab === 1; label: "About"; onClicked: settings.tab = 1 }
    }
    Card {
        visible: settings.tab === 0
        y: 190; width: parent.width; height: 344
        Choice {
            width: parent.width; y: 8; name: "Night or day"; names: "Night|Day|As the car"; tag: "theme"; chosen: plane.look
            onPicked: { plane.look = which; plane.asked(20 + which) }
        }
        Rectangle { x: 30; y: 142; width: parent.width - 60; height: 1; color: ui.line }
        Choice {
            width: parent.width; y: 148; name: "Accent"; names: "Neutral|Blue|Copper|Sand|Green"; tag: "accent"; chosen: plane.accent
            onPicked: { plane.accent = which; plane.asked(30 + which) }
        }
        Text {
            x: 30; y: 282; width: parent.width - 60; wrapMode: Text.WordWrap; color: ui.soft; font.pixelSize: 18
            text: "\"As the car\" follows the car's night number while a recording runs on the Car page, and is night otherwise. Which number means night is taken from the name, not yet seen in a car."
        }
    }
    Card {
        visible: settings.tab === 1
        y: 190; width: parent.width; height: 420
        Text { objectName: "about version"; x: 30; y: 24; text: "Dash Text " + plane.version; color: ui.text; font.pixelSize: 34; font.weight: Font.DemiBold }
        Text { x: 30; y: 80; width: parent.width - 60; wrapMode: Text.WordWrap; color: ui.soft; font.pixelSize: 21; text: "Your own four lines on the driver display, the car's raw signals, a report of the unit, and reports to your own log server. An independent hobby project, not Volvo's. MIT licence; the licences of its parts are in the package's licenses folder." }
        Rectangle { x: 30; y: 214; width: parent.width - 60; height: 1; color: ui.line }
        Text { x: 30; y: 230; text: "This car's logging id"; color: ui.text; font.pixelSize: 26 }
        Text { objectName: "about id"; x: 30; y: 268; textFormat: Text.PlainText; text: plane.carId; color: ui.text; font.pixelSize: 24 }
        Text { x: 30; y: 308; width: parent.width - 60; wrapMode: Text.WordWrap; color: ui.soft; font.pixelSize: 19; text: "Made of random numbers at the first start and kept in the app's folder. It is not the car's identification number and is made from nothing of the car. It is sent with a report, so that the server can tell cars apart." }
    }
}
