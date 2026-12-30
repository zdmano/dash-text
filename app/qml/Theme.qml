// The colours and sizes of the app, by night and by day. main.qml has one of these, "ui", and every part reads it.
import QtQuick 2.0

QtObject {
    property bool night: true
    property int accentIndex: 0                   // 0 neutral, 1 blue, 2 copper, 3 sand, 4 green

    property color surface: night ? "#090a0c" : "#e3e6ea"
    property color card: night ? "#1cffffff" : "#b0ffffff"
    property color pressed: night ? "#38ffffff" : "#26000000"
    property color line: night ? "#38ffffff" : "#26000000"
    property color text: night ? "#ffffff" : "#14161a"
    property color soft: night ? "#b4bbc5" : "#4c535d"
    property color good: night ? "#6fe3a8" : "#1f9d63"
    property color warn: night ? "#ffb454" : "#c26a00"
    property color onAccent: night ? "#0c0d10" : "#ffffff"
    property color accent: night ? (accentIndex === 1 ? "#8fbcff" : accentIndex === 2 ? "#eab08c" : accentIndex === 3 ? "#dfcba6" : accentIndex === 4 ? "#8fd9b6" : "#cfd3d9")
                                 : (accentIndex === 1 ? "#1f5aa8" : accentIndex === 2 ? "#8a4522" : accentIndex === 3 ? "#6b5632" : accentIndex === 4 ? "#1d6b4c" : "#14161a")

    property int margin: 24
    property int gap: 12
    property int radius: 34
}
