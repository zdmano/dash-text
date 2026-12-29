// The whole screen of the unit, see-through, with the app inside the place it was given.
// src/shell.cpp sets the properties below. Never write those numbers into the QML.
import QtQuick 2.0

Item {
    id: plane
    width: 768; height: 1024

    property int safeX: 0
    property int safeY: 0
    property int safeWidth: 0
    property int safeHeight: 0
    property int freeY: 0                         // where the part below the unit's own banner begins
    property int layoutState: 0                   // 3: a place on the home screen, 4: full screen
    property int shown: 0                         // the lines are on the driver display
    property int sound: 0                         // the car's sound is this app's
    property int take: 1                          // it is asked for
    property int drives: 0
    property string note: ""
    property string typed0: ""                    // the lines as typed
    property string typed1: ""
    property string typed2: ""
    property string typed3: ""
    property string sent0: ""                     // as the car was given them
    property string sent1: ""
    property string sent2: ""
    property string sent3: ""
    property int feed: 0                          // lines are taken from a phone or a laptop
    property string feedNote: ""                  // what the feed does
    property string report: ""                    // the diagnostics report
    property bool recording: false                  // the car's signals are being written down
    property bool diag: false                     // it is on the screen
    property int line: 0                          // the one the keys write to
    property bool caps: false
    property bool signs: false
    property bool full: layoutState === 4
    signal fullScreenAsked()
    signal asked(int what)
    signal typed(int which, string text)

    function lineText(i) { return i === 0 ? typed0 : i === 1 ? typed1 : i === 2 ? typed2 : typed3 }
    function lineSent(i) { return i === 0 ? sent0 : i === 1 ? sent1 : i === 2 ? sent2 : sent3 }
    function press(k) {
        if (drives) return
        var t = lineText(line)
        if (k === "DEL") {
            var m = t.match(/\{[a-z]+\}$/)        // {time} and the like go as a whole
            t = t.slice(0, t.length - (m ? m[0].length : 1))
        } else if (k === "CLR") t = ""
        else if (t.length + k.length <= 48) t += k
        else return
        if (line === 0) typed0 = t; else if (line === 1) typed1 = t; else if (line === 2) typed2 = t; else typed3 = t
        plane.typed(line, t)
    }

    Rectangle {                                   // everything outside of the app's place stays see-through
        x: plane.safeX; y: plane.safeY; width: plane.safeWidth; height: plane.safeHeight
        color: "#101418"
    }
    Item {                                        // nothing to press above freeY: the unit takes the touches there
        id: page
        x: plane.safeX + 24; width: plane.safeWidth - 48
        y: plane.freeY + 10; height: plane.safeY + plane.safeHeight - plane.freeY - 20

        Text { text: "Dash Text"; color: "white"; font.pixelSize: 28; font.bold: true }
        Text {
            objectName: "note"
            y: 36; width: parent.width; height: 52; wrapMode: Text.WordWrap; maximumLineCount: 2; elide: Text.ElideRight; textFormat: Text.PlainText; color: "#a9b6c2"; font.pixelSize: 19
            text: plane.note !== "" ? plane.note
                : plane.feed && plane.feedNote !== "" ? plane.feedNote
                : plane.shown && plane.sound ? "On the driver display. The car's sound is this app's, so other sources are silent."
                : plane.shown ? "Sent to the driver display without the car's sound. The car may not show it."
                : plane.drives && plane.full ? "Typing only while the car stands."
                : "Show puts these four lines where the driver display shows what is playing."
        }

        Column {
            id: fields
            visible: !plane.diag
            y: 92; width: parent.width; spacing: 5
            Repeater {
                model: 4
                Rectangle {
                    objectName: "line" + index
                    property bool chosen: plane.full && plane.line === index
                    width: fields.width; height: plane.full ? 56 : 42; radius: 8
                    color: "#1b232b"; border.width: 2; border.color: chosen ? "#1a73cc" : "#2c3742"
                    Text {
                        x: 12; width: parent.width - 24; y: plane.full ? 4 : 7; elide: Text.ElideRight; textFormat: Text.PlainText
                        text: plane.lineText(index) + (parent.chosen ? "|" : ""); color: "white"; font.pixelSize: 23
                    }
                    Text {                        // what the car was given, when that is not what was typed: {time} as 14:05
                        visible: plane.full && plane.shown && plane.lineSent(index) !== plane.lineText(index)
                        x: 12; width: parent.width - 24; y: 33; elide: Text.ElideRight; textFormat: Text.PlainText
                        text: plane.lineSent(index); color: "#7fb4e6"; font.pixelSize: 15
                    }
                    MouseArea { anchors.fill: parent; enabled: plane.full; onClicked: plane.line = index }
                }
            }
        }

        Row {
            id: does
            visible: !plane.diag
            y: fields.y + fields.height + 10; spacing: 10
            Btn { objectName: "show"; width: plane.full ? 200 : 150; fill: !plane.shown; label: plane.shown ? "Take off" : "Show"; onClicked: plane.asked(plane.shown ? 0 : 1) }
            Btn {
                objectName: "sound"; width: plane.full ? 216 : 220; size: 17; off: plane.shown
                label: plane.take ? "Car's sound: taken" : "Car's sound: left alone"; onClicked: plane.asked(plane.take ? 3 : 2)
            }
            Btn { objectName: "full screen"; visible: !plane.full; width: page.width - 530; size: 19; label: "Full screen"; onClicked: plane.fullScreenAsked() }
            Btn { objectName: "feed"; width: 130; size: 20; fill: plane.feed; label: plane.feed ? "Feed: on" : "Feed: off"; onClicked: plane.asked(plane.feed ? 5 : 4) }
            Btn { objectName: "diag"; visible: plane.full; width: 124; size: 20; label: "Diagnose"; onClicked: { plane.report = ""; plane.diag = true; plane.asked(6) } }
        }

        Item {                                    // the keys, on the full screen only
            id: keys
            visible: plane.full && !plane.diag
            y: does.y + 74; width: parent.width; opacity: plane.drives ? 0.4 : 1
            property real step: (width + 6) / 10
            Row {
                spacing: 6
                Repeater {
                    model: ["{time}", "{date}", "{avg}", "{now}"]
                    Btn { objectName: "put:" + modelData; width: (keys.width - 18) / 4; height: 52; size: 21; off: plane.drives; label: modelData; onClicked: plane.press(modelData) }
                }
            }
            Repeater {
                model: plane.signs ? ["1234567890", "!?:;/()+=%", "@#&*\"_<>'~"] : ["qwertyuiop", "asdfghjkl'", "zxcvbnm,.-"]
                Row {
                    property string row: modelData
                    y: 62 + index * 66; spacing: 6
                    Repeater {
                        model: 10
                        Btn {
                            property string key: plane.caps && !plane.signs ? parent.row.charAt(index).toUpperCase() : parent.row.charAt(index)
                            objectName: "key:" + key; width: keys.step - 6; height: 60; size: 26; off: plane.drives; label: key; onClicked: plane.press(key)
                        }
                    }
                }
            }
            Row {
                y: 62 + 3 * 66; spacing: 6
                Btn { objectName: "caps"; width: keys.step * 1.5 - 6; height: 60; size: 20; off: plane.drives || plane.signs; label: plane.caps ? "abc" : "ABC"; onClicked: plane.caps = !plane.caps }
                Btn { objectName: "signs"; width: keys.step * 1.5 - 6; height: 60; size: 20; off: plane.drives; label: plane.signs ? "abc" : "123"; onClicked: plane.signs = !plane.signs }
                Btn { objectName: "key:space"; width: keys.step * 4 - 6; height: 60; size: 20; off: plane.drives; label: "space"; onClicked: plane.press(" ") }
                Btn { objectName: "delete"; width: keys.step * 1.5 - 6; height: 60; size: 20; off: plane.drives; label: "Del"; onClicked: plane.press("DEL") }
                Btn { objectName: "clear"; width: keys.step * 1.5 - 6; height: 60; size: 20; off: plane.drives; label: "Clear"; onClicked: plane.press("CLR") }
            }
        }

        Item {                                    // the report of what an app sees on this unit: read only, see src/diag.c
            id: diagnostics
            visible: plane.full && plane.diag
            y: 92; width: parent.width; height: parent.height - 92
            Rectangle { anchors.fill: sheet; color: "#1b232b"; radius: 8 }
            Flickable {
                id: sheet
                width: parent.width; height: parent.height - 76; clip: true
                contentWidth: width; contentHeight: words.height + 20
                Text {
                    id: words
                    objectName: "report"
                    x: 10; y: 10; width: sheet.width - 20; wrapMode: Text.WrapAnywhere; textFormat: Text.PlainText; color: "#d5dde5"; font.pixelSize: 15
                    text: plane.report !== "" ? plane.report : "Looking at the unit. This can take a minute."
                }
            }
            Row {
                y: parent.height - 64; spacing: 10
                Btn { objectName: "diag back"; width: 150; fill: true; label: "Back"; onClicked: { if (plane.recording) { plane.recording = false; plane.asked(9) } plane.diag = false } }
                Btn { objectName: "diag again"; visible: !plane.recording; width: 130; size: 20; label: "Again"; onClicked: { plane.report = ""; plane.asked(6) } }
                Btn { objectName: "diag registry"; visible: !plane.recording; width: 230; size: 20; label: "Registry to USB"; onClicked: { plane.report = ""; plane.asked(7) } }
                Btn { objectName: "diag signals"; width: 200; size: 20; fill: plane.recording; label: plane.recording ? "Stop signals" : "Signals"; onClicked: { plane.recording = !plane.recording; if (plane.recording) plane.report = ""; plane.asked(plane.recording ? 8 : 9) } }
            }
        }
    }
}
