// One part of the car's drawing: an outline, filled in the warning colour while "lit".
import QtQuick 2.0

Item {
    id: part
    property bool lit: false
    property real round: 4
    property bool solid: false                    // a wheel: dark when it is not lit
    Rectangle { anchors.fill: parent; radius: part.round; color: ui.soft; visible: part.solid && !part.lit }
    Rectangle { anchors.fill: parent; radius: part.round; color: "transparent"; border.width: 2; border.color: ui.soft; visible: !part.solid && !part.lit }
    Rectangle { anchors.fill: parent; radius: part.round; color: ui.warn; visible: part.lit }
}
