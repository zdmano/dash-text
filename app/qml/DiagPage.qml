// The report of what an app sees on this unit: read only, see src/diag.c. Getters: what the unit's library hands an app, see src/get.c.
import QtQuick 2.0

Item {
    id: diagnostics
    Head { title: "Diagnose"; backName: "diag back"; onBack: plane.go("home") }
    Card {
        y: 84; width: parent.width; height: parent.height - 84 - 76
        Flickable {
            id: sheet
            x: 20; y: 16; width: parent.width - 40; height: parent.height - 32; clip: true
            contentWidth: width; contentHeight: words.height
            Text {
                id: words
                objectName: "report"
                width: sheet.width; wrapMode: Text.WrapAnywhere; textFormat: Text.PlainText; color: ui.text; font.pixelSize: 16
                text: plane.report !== "" ? plane.report
                    : plane.recording ? "The car is being listened to. Stop the recording on the Car page, then tap Again."
                    : "Looking at the unit. This can take a minute."
            }
        }
    }
    Row {
        y: parent.height - 64; spacing: 12
        Btn { objectName: "diag again"; width: 104; size: 22; off: plane.recording; label: "Again"; onClicked: { plane.report = ""; sheet.contentY = 0; plane.asked(6) } }
        Btn { objectName: "diag registry"; width: 204; size: 22; off: plane.recording; label: "Registry to USB"; onClicked: { plane.report = ""; sheet.contentY = 0; plane.asked(7) } }
        Btn { objectName: "diag getters"; width: 124; size: 22; off: plane.recording; label: "Getters"; onClicked: { plane.report = ""; sheet.contentY = 0; plane.asked(10) } }
        Btn { objectName: "diag up"; width: 100; size: 22; label: "Up"; onClicked: sheet.contentY = Math.max(0, sheet.contentY - sheet.height + 40) }
        Btn { objectName: "diag down"; width: 120; size: 22; label: "Down"; onClicked: sheet.contentY = Math.max(0, Math.min(sheet.contentHeight - sheet.height, sheet.contentY + sheet.height - 40)) }
    }
}
