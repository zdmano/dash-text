// A large five-door car seen from above, front at the top, drawn here from rounded rectangles.
// Only the proportions are a real car's: 4953 long, 1923 wide, 2684 between the axles (millimetres). Set the width; the height follows.
// Each part can be lit on its own. "Left" is the left of the picture and of the car; that the driver's door is the left one is
// taken for granted (a car with the wheel on the left).
import QtQuick 2.0

Item {
    id: car
    property bool doorFL: false
    property bool doorFR: false
    property bool doorRL: false
    property bool doorRR: false
    property bool tailgate: false
    property bool windowFL: false
    property bool windowFR: false
    property bool windowRL: false
    property bool windowRR: false
    property bool sunroof: false
    property bool wheelFL: false
    property bool wheelFR: false
    property bool wheelRL: false
    property bool wheelRR: false
    height: Math.round(width * 4953 / 1923)
    property real w: width
    property real l: height

    // the wheels first, so that the body covers their inner half: the axles are 2684 apart, the front one 950 behind the nose
    Part { objectName: "part wheelFL"; solid: true; lit: car.wheelFL; x: -0.035 * car.w; y: (0.192 - 0.077) * car.l; width: 0.15 * car.w; height: 0.154 * car.l; round: 0.05 * car.w }
    Part { objectName: "part wheelFR"; solid: true; lit: car.wheelFR; x: 0.885 * car.w; y: (0.192 - 0.077) * car.l; width: 0.15 * car.w; height: 0.154 * car.l; round: 0.05 * car.w }
    Part { objectName: "part wheelRL"; solid: true; lit: car.wheelRL; x: -0.035 * car.w; y: (0.734 - 0.077) * car.l; width: 0.15 * car.w; height: 0.154 * car.l; round: 0.05 * car.w }
    Part { objectName: "part wheelRR"; solid: true; lit: car.wheelRR; x: 0.885 * car.w; y: (0.734 - 0.077) * car.l; width: 0.15 * car.w; height: 0.154 * car.l; round: 0.05 * car.w }
    // the mirrors
    Rectangle { x: -0.07 * car.w; y: 0.285 * car.l; width: 0.1 * car.w; height: 0.022 * car.l; radius: 3; color: ui.soft }
    Rectangle { x: 0.97 * car.w; y: 0.285 * car.l; width: 0.1 * car.w; height: 0.022 * car.l; radius: 3; color: ui.soft }
    // the body
    Rectangle { anchors.fill: parent; radius: 0.2 * car.w; color: ui.surface }
    Rectangle { anchors.fill: parent; radius: 0.2 * car.w; color: ui.card; border.width: 2; border.color: ui.text }
    // bonnet, windscreen, roof, rear window: lines only
    Rectangle { objectName: "part bonnet"; x: 0.1 * car.w; y: 0.035 * car.l; width: 0.8 * car.w; height: 0.2 * car.l; radius: 0.12 * car.w; color: "transparent"; border.width: 2; border.color: ui.soft }
    Rectangle { x: 0.14 * car.w; y: 0.25 * car.l; width: 0.72 * car.w; height: 0.07 * car.l; radius: 0.05 * car.w; color: ui.line }
    Rectangle { x: 0.31 * car.w; y: 0.335 * car.l; width: 0.38 * car.w; height: 0.455 * car.l; radius: 0.06 * car.w; color: "transparent"; border.width: 2; border.color: ui.soft }
    Rectangle { x: 0.18 * car.w; y: 0.805 * car.l; width: 0.64 * car.w; height: 0.05 * car.l; radius: 0.04 * car.w; color: ui.line }
    // what can be lit
    Part { objectName: "part sunroof"; lit: car.sunroof; x: 0.36 * car.w; y: 0.36 * car.l; width: 0.28 * car.w; height: 0.2 * car.l; round: 0.04 * car.w }
    Part { objectName: "part doorFL"; lit: car.doorFL; x: 0.035 * car.w; y: 0.3 * car.l; width: 0.15 * car.w; height: 0.205 * car.l; round: 0.03 * car.w }
    Part { objectName: "part doorFR"; lit: car.doorFR; x: 0.815 * car.w; y: 0.3 * car.l; width: 0.15 * car.w; height: 0.205 * car.l; round: 0.03 * car.w }
    Part { objectName: "part doorRL"; lit: car.doorRL; x: 0.035 * car.w; y: 0.515 * car.l; width: 0.15 * car.w; height: 0.2 * car.l; round: 0.03 * car.w }
    Part { objectName: "part doorRR"; lit: car.doorRR; x: 0.815 * car.w; y: 0.515 * car.l; width: 0.15 * car.w; height: 0.2 * car.l; round: 0.03 * car.w }
    Part { objectName: "part windowFL"; lit: car.windowFL; x: 0.2 * car.w; y: 0.335 * car.l; width: 0.09 * car.w; height: 0.17 * car.l; round: 0.02 * car.w }
    Part { objectName: "part windowFR"; lit: car.windowFR; x: 0.71 * car.w; y: 0.335 * car.l; width: 0.09 * car.w; height: 0.17 * car.l; round: 0.02 * car.w }
    Part { objectName: "part windowRL"; lit: car.windowRL; x: 0.2 * car.w; y: 0.515 * car.l; width: 0.09 * car.w; height: 0.185 * car.l; round: 0.02 * car.w }
    Part { objectName: "part windowRR"; lit: car.windowRR; x: 0.71 * car.w; y: 0.515 * car.l; width: 0.09 * car.w; height: 0.185 * car.l; round: 0.02 * car.w }
    Part { objectName: "part tailgate"; lit: car.tailgate; x: 0.1 * car.w; y: 0.87 * car.l; width: 0.8 * car.w; height: 0.105 * car.l; round: 0.07 * car.w }
}
