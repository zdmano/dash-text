// Logging: the owner's own server. Type its address, Check, Save; then reports can be sent to it. See src/log.c for what
// happens at each step, and for what is never sent.
import QtQuick 2.0

Item {
    id: logging
    property bool saved: plane.logHost !== ""
    property bool keysUp: plane.logEdit !== 0 && !plane.drives
    Head { title: "Logging"; onBack: plane.go("home") }

    Column {
        id: flow
        y: 84; width: parent.width; spacing: ui.gap

        Card {                                    // no server yet: its address, Check, Save
            visible: !logging.saved
            width: parent.width; height: 164
            Field {
                objectName: "log url"; x: 16; y: 16; width: parent.width - 32; off: plane.drives || plane.logBusy
                value: plane.logUrl; hint: "https://your.server"; chosen: plane.logEdit === 1 && !plane.drives
                onClicked: plane.logEdit = 1
            }
            Btn {
                objectName: "log check"; x: 16; y: 88; width: 190; height: 60; fill: plane.logFound === ""; off: plane.logBusy || plane.drives
                label: plane.logBusy ? "Checking" : "Check"; onClicked: plane.net(1, plane.logUrl)
            }
            Btn {
                objectName: "log save"; x: 218; y: 88; width: parent.width - 234; height: 60; size: 22; fill: plane.logFound !== ""; off: plane.logFound === "" || plane.logBusy
                label: plane.logFound !== "" ? "Save " + plane.logFound : "Save (after a good Check)"; onClicked: { plane.logEdit = 0; plane.net(2, "") }
            }
        }
        Card {                                    // the saved server
            visible: logging.saved
            width: parent.width; height: 116
            Text { objectName: "log host"; x: 30; y: 20; width: parent.width - 230; elide: Text.ElideRight; textFormat: Text.PlainText; text: plane.logHost; color: ui.text; font.pixelSize: 28 }
            Text { objectName: "log checked"; x: 30; y: 64; text: "Checked " + plane.logChecked; color: ui.soft; font.pixelSize: 21 }
            Btn { objectName: "log forget"; x: parent.width - 176; y: 28; width: 160; height: 60; size: 22; off: plane.logBusy; label: "Forget"; onClicked: { plane.logEdit = 0; plane.net(3, "") } }
        }
        Item {                                    // a server that wants a token
            visible: plane.logNeeds !== 0
            width: parent.width; height: 60
            Field {
                objectName: "log token"; width: parent.width - 172; off: plane.drives
                value: plane.logTokenText; hint: plane.logToken ? "This server wants a token: one is kept" : "This server wants a token: type it"
                chosen: plane.logEdit === 2 && !plane.drives; onClicked: plane.logEdit = 2
            }
            Btn { objectName: "log token set"; x: parent.width - 160; width: 160; height: 60; size: 22; off: plane.logTokenText === "" || plane.drives; label: "Keep it"; onClicked: { plane.net(4, plane.logTokenText); plane.logTokenText = ""; plane.logEdit = 0 } }
        }
        Card {                                    // sending
            visible: logging.saved && !logging.keysUp
            width: parent.width; height: 278
            Toggle {
                objectName: "log send"; width: parent.width; name: "Send reports"; detail: "once each: a report, a recording, the getters"
                on: plane.logSend !== 0; onClicked: plane.net(plane.logSend ? 6 : 5, "")
            }
            Rectangle { x: 30; y: 92; width: parent.width - 60; height: 1; color: ui.line }
            Text { x: 30; y: 122; text: "Send now"; color: ui.soft; font.pixelSize: 21 }
            Btn { objectName: "log now diag"; x: 144; y: 106; width: (parent.width - 184) / 3; height: 60; size: 21; off: plane.logBusy; label: "The report"; onClicked: plane.net(7, "") }
            Btn { objectName: "log now signals"; x: 156 + (parent.width - 184) / 3; y: 106; width: (parent.width - 184) / 3; height: 60; size: 21; off: plane.logBusy || plane.recording; label: "The recording"; onClicked: plane.net(8, "") }
            Btn { objectName: "log now getters"; x: 168 + 2 * (parent.width - 184) / 3; y: 106; width: (parent.width - 184) / 3; height: 60; size: 21; off: plane.logBusy; label: "The getters"; onClicked: plane.net(9, "") }
            Text {
                objectName: "log last"
                x: 30; y: 178; width: parent.width - 60; elide: Text.ElideRight; textFormat: Text.PlainText; color: ui.text; font.pixelSize: 21
                text: plane.logLast !== "" ? "Last: " + plane.logLast : "Nothing was sent yet."
            }
            Text {
                objectName: "log notice"
                x: 30; y: 208; width: parent.width - 60; wrapMode: Text.WordWrap; color: ui.soft; font.pixelSize: 17
                text: "The Diagnose report includes the unit's network addresses. The Getters report includes the car's identification number, profile names and stored routes. The registry dump is never sent."
            }
        }
        Card {                                    // how it went, step by step
            width: parent.width
            height: logging.height - flow.y - y - (logging.keysUp ? 354 : 0)
            Flickable {
                id: sheet
                x: 20; y: 14; width: parent.width - 40; height: parent.height - 28; clip: true
                contentWidth: width; contentHeight: words.height
                contentY: Math.max(0, words.height - height)
                Text {
                    id: words
                    objectName: "log steps"
                    width: sheet.width; wrapMode: Text.WordWrap; textFormat: Text.PlainText; color: ui.text; font.pixelSize: 17
                    text: plane.logSteps !== "" ? plane.logSteps
                        : plane.drives ? "Nothing is typed here while the car drives."
                        : logging.saved ? "Each step of sending shows here: the lookup, the filter's exception, the registration, the server's answer. While a report is sent, the unit's filter lets calls through to this one server's address, port 443, and to the unit's DNS server; it is closed again within 30 seconds."
                        : "Type the address of your own log server and tap Check. Only then is the network touched: the name is looked up, the unit's filter is asked for an exception for that one server's address (port 443) and the unit's DNS server, and the server is asked who it is. The exception is closed again within 30 seconds. This car's id for the server: " + plane.carId
                }
            }
        }
    }
    KeyPad {
        id: keys
        visible: logging.keysUp
        y: parent.height - 342; width: parent.width; off: plane.drives
        words: plane.logEdit === 1 ? "https://|.com|.org|.net" : "-|_|.|:"
        onStruck: plane.logPress(k)
    }
}
