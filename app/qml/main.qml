// The whole screen of the unit, see-through, with the app inside the place it was given.
// src/shell.cpp sets the properties below. Never write those numbers into the QML.
// The look is in Theme.qml ("ui"), the parts in the other files of this folder, one page in each *Page.qml.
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
    property int busy: 0                          // a report is being made, or the car is listened to
    property string version: ""
    property int look: 0                          // 0 night, 1 day, 2 as the car has it
    property int accent: 0
    property string signalsText: ""               // what the car tells, as raw numbers
    property string rawNow: ""                    // the same as 108 hex digits (54 bytes), and as it was when the recording began
    property string rawFirst: ""
    property string carId: ""                     // this car's name for the log server: random, not the car's own number
    property string logHost: ""                   // the log server that is saved
    property string logChecked: ""
    property string logLast: ""                   // how the last report fared
    property string logFound: ""                  // a server that has just answered well, and can be saved
    property string logSteps: ""                  // each step of a check or of sending, in plain words
    property int logSend: 0
    property int logNeeds: 0                      // the server wants a token
    property int logToken: 0                      // there is one
    property int logBusy: 0
    property string reqUrl: ""                    // a request the program wants made: set, then reqId goes up
    property string reqToken: ""
    property string reqBody: ""
    property int reqPost: 0
    property int reqId: 0

    property bool recording: false                // the car's signals are being written down
    property string page: "home"                  // home, lines, car, diag, log, settings: no stack, Back leads home
    property int line: 0                          // the one the keys write to
    property string logUrl: "https://"            // the address as it is typed
    property string logTokenText: ""
    property int logEdit: 0                       // 0: no keys on the Logging page; 1: they write the address; 2: the token
    property string clock: ""
    property bool full: layoutState === 4
    property bool haveCar: rawNow.length === 108
    property string noteText: note !== "" ? note
        : feed && feedNote !== "" ? feedNote
        : shown && sound ? "On the driver display. The car's sound is this app's, so other sources are silent."
        : shown ? "Sent to the driver display without the car's sound. The car may not show it."
        : drives && full ? "Typing only while the car stands."
        : "Show puts these four lines where the driver display shows what is playing."
    property string status: shown && sound ? "On the driver display" : shown ? "Sent, without the car's sound" : "Not on the driver display"
    signal fullScreenAsked()
    signal asked(int what)
    signal typed(int which, string text)
    signal net(int what, string text)             // a button of the Logging page: see log_ask in src/log.c
    signal netDone(int id, int status, string answer)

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
    function logPress(k) {                        // the keys of the Logging page: nothing is typed while the car drives
        if (drives || logEdit === 0) return
        var t = logEdit === 1 ? logUrl : logTokenText
        if (k === "DEL") t = t.slice(0, t.length - 1)
        else if (k === "CLR") t = logEdit === 1 ? "https://" : ""
        else if (k !== " " && t.length + k.length <= (logEdit === 1 ? 120 : 79)) t += k
        else return
        if (logEdit === 1) { logUrl = t; plane.net(10, "") } else logTokenText = t
    }
    function go(p) { logEdit = 0; page = p }

    // the car's raw bytes: number i of the 54, a whole number of four of them, and whether one is no longer as it was at the start
    function raw(i) { return rawNow.length === 108 ? parseInt(rawNow.substr(2 * i, 2), 16) : 0 }
    function rawWord(i) { var v = raw(i) + raw(i + 1) * 256 + raw(i + 2) * 65536 + raw(i + 3) * 16777216; return v > 2147483647 ? v - 4294967296 : v }
    function differs(i) { return rawNow.length === 108 && rawFirst.length === 108 && rawNow.substr(2 * i, 2) !== rawFirst.substr(2 * i, 2) }
    function changedCount() { var n = 0; for (var i = 40; i < 50; i++) if (differs(i)) n++; return n }

    // ---- the one request at a time that the program asks for: https only, the certificate is checked by Qt, the answer goes back
    property var request: null
    function ask() {
        var id = reqId, x = new XMLHttpRequest()
        if (request) { var old = request; request = null; old.abort() }
        if (reqUrl.indexOf("https://") !== 0) { plane.netDone(id, 0, ""); return }
        request = x
        x.onreadystatechange = function() {
            if (x.readyState !== 4 || request !== x) return
            request = null
            waiting.stop()
            var answer = ""
            try { answer = String(x.responseText || "").slice(0, 600) } catch (e) { answer = "" }
            plane.netDone(id, x.status, answer)
        }
        try {
            x.open(reqPost ? "POST" : "GET", reqUrl)
            x.setRequestHeader("Accept", "application/json")
            if (reqPost) x.setRequestHeader("Content-Type", "application/json")
            if (reqToken !== "") x.setRequestHeader("X-Ingest-Token", reqToken)
            if (reqPost) x.send(reqBody); else x.send()
        } catch (e) {
            request = null
            plane.netDone(id, 0, "")
            return
        }
        waiting.which = id
        waiting.restart()
    }
    function giveUp(status) {
        if (!request) return
        var x = request
        request = null
        waiting.stop()
        x.abort()
        if (status !== 0) plane.netDone(waiting.which, status, "")
    }
    onReqIdChanged: ask()
    onLogBusyChanged: if (!logBusy) giveUp(0)     // the program has given up first: 30 seconds are over
    Timer { id: waiting; objectName: "request wait"; property int which: 0; interval: 20000; onTriggered: plane.giveUp(-1) }

    Timer {
        interval: 1000; running: true; repeat: true; triggeredOnStart: true
        onTriggered: plane.clock = Qt.formatTime(new Date(), "hh:mm")
    }

    Theme {
        id: ui
        accentIndex: plane.accent
        night: plane.look === 1 ? false : plane.look === 2 && plane.haveCar ? plane.rawWord(0) !== 0 : true
    }

    Rectangle {                                   // everything outside of the app's place stays see-through
        x: plane.safeX; y: plane.safeY; width: plane.safeWidth; height: plane.safeHeight
        color: ui.surface
    }
    Item {                                        // nothing to press above freeY: the unit takes the touches there
        id: place
        x: plane.safeX + ui.margin; width: plane.safeWidth - 2 * ui.margin
        y: plane.freeY + 10; height: plane.safeY + plane.safeHeight - plane.freeY - 20
        clip: true

        TileView { anchors.fill: parent; visible: !plane.full }
        HomePage { anchors.fill: parent; visible: plane.full && plane.page === "home" }
        LinesPage { anchors.fill: parent; visible: plane.full && plane.page === "lines" }
        CarPage { anchors.fill: parent; visible: plane.full && plane.page === "car" }
        DiagPage { anchors.fill: parent; visible: plane.full && plane.page === "diag" }
        LogPage { anchors.fill: parent; visible: plane.full && plane.page === "log" }
        SettingsPage { anchors.fill: parent; visible: plane.full && plane.page === "settings" }
    }
}
