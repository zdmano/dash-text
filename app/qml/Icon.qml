// The app's small pictures, drawn here from bars and rings: "lines", "car", "send", "look", "gear", "back", "arrow".
import QtQuick 2.0

Item {
    id: icon
    property string kind: ""
    property color ink: ui.text
    width: 42; height: 42

    Item {                                        // four lines of text
        visible: icon.kind === "lines"; anchors.fill: parent
        Rectangle { x: 5; y: 8; width: 32; height: 3; radius: 1; color: icon.ink }
        Rectangle { x: 5; y: 16; width: 24; height: 3; radius: 1; color: icon.ink }
        Rectangle { x: 5; y: 24; width: 32; height: 3; radius: 1; color: icon.ink }
        Rectangle { x: 5; y: 32; width: 17; height: 3; radius: 1; color: icon.ink }
    }
    Item {                                        // a car from above
        visible: icon.kind === "car"; anchors.fill: parent
        Rectangle { x: 12; y: 3; width: 18; height: 36; radius: 7; color: "transparent"; border.width: 3; border.color: icon.ink }
        Rectangle { x: 16; y: 14; width: 10; height: 3; radius: 1; color: icon.ink }
        Rectangle { x: 16; y: 28; width: 10; height: 3; radius: 1; color: icon.ink }
        Rectangle { x: 8; y: 9; width: 3; height: 8; radius: 1; color: icon.ink }
        Rectangle { x: 31; y: 9; width: 3; height: 8; radius: 1; color: icon.ink }
        Rectangle { x: 8; y: 26; width: 3; height: 8; radius: 1; color: icon.ink }
        Rectangle { x: 31; y: 26; width: 3; height: 8; radius: 1; color: icon.ink }
    }
    Item {                                        // an arrow up out of a tray
        visible: icon.kind === "send"; anchors.fill: parent
        Rectangle { x: 19; y: 6; width: 3; height: 22; radius: 1; color: icon.ink }
        Rectangle { x: 11; y: 10; width: 14; height: 3; radius: 1; rotation: -45; color: icon.ink }
        Rectangle { x: 17; y: 10; width: 14; height: 3; radius: 1; rotation: 45; color: icon.ink }
        Rectangle { x: 6; y: 33; width: 30; height: 3; radius: 1; color: icon.ink }
        Rectangle { x: 6; y: 25; width: 3; height: 9; radius: 1; color: icon.ink }
        Rectangle { x: 33; y: 25; width: 3; height: 9; radius: 1; color: icon.ink }
    }
    Item {                                        // a looking glass
        visible: icon.kind === "look"; anchors.fill: parent
        Rectangle { x: 5; y: 5; width: 24; height: 24; radius: 12; color: "transparent"; border.width: 3; border.color: icon.ink }
        Rectangle { x: 24; y: 30; width: 14; height: 3; radius: 1; rotation: 45; color: icon.ink }
    }
    Item {                                        // a wheel with four teeth
        visible: icon.kind === "gear"; anchors.fill: parent
        Rectangle { x: 9; y: 9; width: 24; height: 24; radius: 12; color: "transparent"; border.width: 3; border.color: icon.ink }
        Rectangle { x: 17; y: 17; width: 8; height: 8; radius: 4; color: icon.ink }
        Rectangle { x: 19; y: 2; width: 4; height: 8; radius: 1; color: icon.ink }
        Rectangle { x: 19; y: 32; width: 4; height: 8; radius: 1; color: icon.ink }
        Rectangle { x: 2; y: 19; width: 8; height: 4; radius: 1; color: icon.ink }
        Rectangle { x: 32; y: 19; width: 8; height: 4; radius: 1; color: icon.ink }
    }
    Item {                                        // back
        visible: icon.kind === "back"; anchors.fill: parent
        Rectangle { x: 11; y: 14; width: 18; height: 3; radius: 1; rotation: -45; color: icon.ink }
        Rectangle { x: 11; y: 25; width: 18; height: 3; radius: 1; rotation: 45; color: icon.ink }
    }
    Item {                                        // on, to the right
        visible: icon.kind === "arrow"; anchors.fill: parent
        Rectangle { x: 7; y: 19; width: 27; height: 3; radius: 1; color: icon.ink }
        Rectangle { x: 20; y: 14; width: 16; height: 3; radius: 1; rotation: 45; color: icon.ink }
        Rectangle { x: 20; y: 25; width: 16; height: 3; radius: 1; rotation: -45; color: icon.ink }
    }
}
