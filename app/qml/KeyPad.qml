// The keys. They act when touched and tell the page which one it was: a letter, "DEL", "CLR", or a whole word of "words".
import QtQuick 2.0

Item {
    id: keys
    property bool off: false                      // while the car drives
    property string words: "{time}|{date}|{avg}|{now}"
    property bool caps: false
    property bool signs: false
    signal struck(string k)
    height: 342
    opacity: off ? 0.4 : 1
    property real step: (width + 8) / 10
    property variant quick: words.split("|")

    Row {
        spacing: 8
        Repeater {
            model: keys.quick.length
            Btn { objectName: "put:" + keys.quick[index]; width: (keys.width - 8 * (keys.quick.length - 1)) / keys.quick.length; height: 62; round: 12; size: 22; off: keys.off; label: keys.quick[index]; onClicked: keys.struck(keys.quick[index]) }
        }
    }
    Repeater {
        model: keys.signs ? ["1234567890", "!?:;/()+=%", "@#&*\"_<>'~"] : ["qwertyuiop", "asdfghjkl'", "zxcvbnm,.-"]
        Row {
            property string row: modelData
            y: 70 + index * 70; spacing: 8
            Repeater {
                model: 10
                Btn {
                    property string key: keys.caps && !keys.signs ? parent.row.charAt(index).toUpperCase() : parent.row.charAt(index)
                    objectName: "key:" + key; width: keys.step - 8; height: 62; round: 12; size: 28; off: keys.off; label: key; onClicked: keys.struck(key)
                }
            }
        }
    }
    Row {
        y: 70 + 3 * 70; spacing: 8
        Btn { objectName: "caps"; width: keys.step * 1.5 - 8; height: 62; round: 12; size: 21; off: keys.off || keys.signs; label: keys.caps ? "abc" : "ABC"; onClicked: keys.caps = !keys.caps }
        Btn { objectName: "signs"; width: keys.step * 1.5 - 8; height: 62; round: 12; size: 21; off: keys.off; label: keys.signs ? "abc" : "123"; onClicked: keys.signs = !keys.signs }
        Btn { objectName: "key:space"; width: keys.step * 4 - 8; height: 62; round: 12; size: 21; off: keys.off; label: "space"; onClicked: keys.struck(" ") }
        Btn { objectName: "delete"; width: keys.step * 1.5 - 8; height: 62; round: 12; size: 21; off: keys.off; label: "Del"; onClicked: keys.struck("DEL") }
        Btn { objectName: "clear"; width: keys.step * 1.5 - 8; height: 62; round: 12; size: 21; off: keys.off; label: "Clear"; onClicked: keys.struck("CLR") }
    }
}
