#!/usr/bin/env python3
"""Taps through the app's screen on a PC. Needs PySide6-Essentials. With --save: pictures of it in build/.

The frame of this test is that of the OpenIHU SDK's display sample (MIT, licenses/display-sample.txt).

Also looks for names in the QML that a PC knows and the unit's Qt 5.1 does not: one of them is enough for a black tile."""
import glob
import os
import re
import sys

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LACKING = re.compile(r"\bdrag\s*[.{]|\bDrag\b|\bDropArea\b|import QtQuick 2\.[1-9]|import Qt(?!Quick 2\.0)|\bCanvas\b|\bmipmap\b"
                     r"|\b(left|right|top|bottom)?[pP]adding:|=>|`|\blet\s+\w+\s*=|\bconst\s+\w"
                     r"|\.(includes|startsWith|endsWith|repeat|padStart|padEnd|find|findIndex|fill|entries|values)\("
                     r"|Object\.(assign|values|entries)|Number\.is|Math\.(sign|trunc|log10|hypot)|\bfor\s*\([^;)]* of ")
for f in glob.glob(os.path.join(HERE, "qml", "*.qml")):
    for i, ln in enumerate(open(f, encoding="utf-8"), 1):
        if LACKING.search(ln.split("//")[0]):
            sys.exit("%s:%d: the unit's Qt does not know this: %s" % (f, i, ln.strip()))

os.environ["QT_QUICK_BACKEND"] = "software"
os.environ["QT_QPA_PLATFORM"] = "offscreen"
from PySide6.QtCore import QPointF, Qt, QUrl  # noqa: E402
from PySide6.QtGui import QGuiApplication  # noqa: E402
from PySide6.QtQuick import QQuickView  # noqa: E402
from PySide6.QtTest import QTest  # noqa: E402

app = QGuiApplication(sys.argv[:1])
view = QQuickView()
view.setResizeMode(QQuickView.ResizeMode.SizeRootObjectToView)
view.setSource(QUrl.fromLocalFile(os.path.join(HERE, "qml", "main.qml")))
if view.errors():
    sys.exit("\n".join(e.toString() for e in view.errors()))
root = view.rootObject()
view.resize(768, 1024)
view.show()
for k, v in dict(safeX=8, safeY=320, safeWidth=748, safeHeight=576, freeY=499, layoutState=3).items():
    root.setProperty(k, v)
asked, typed = [], []
root.asked.connect(asked.append)
root.typed.connect(lambda i, t: typed.append((i, t)))
root.fullScreenAsked.connect(lambda: asked.append("full"))


def find(item, name):
    if item.objectName() == name:
        return item
    return next((f for c in item.childItems() for f in [find(c, name)] if f), None)


def tap(name):
    b = find(root, name)
    QTest.qWait(20)
    QTest.mouseClick(view, Qt.MouseButton.LeftButton, Qt.KeyboardModifier.NoModifier, b.mapToScene(QPointF(b.width() / 2, b.height() / 2)).toPoint())


def check(what, ok):
    print(("ok    " if ok else "FAIL  ") + what)
    if not ok: sys.exit("FAILED")


def save(name):
    if "--save" in sys.argv:
        os.makedirs(os.path.join(HERE, "build"), exist_ok=True)
        view.grabWindow().save(os.path.join(HERE, "build", name + ".png"))


FULL = dict(layoutState=4, safeX=10, safeY=56, safeWidth=748, safeHeight=856, freeY=56)
QTest.qWait(200)
for i, t in enumerate(["Dash Text", "{time}  {date}", "Average {avg}", ""]): root.setProperty("typed%d" % i, t)      # as the program does at its start
check("the program setting the lines is not typing", typed == [])
tap("show"); tap("sound"); tap("full screen"); tap("feed")
check("on the home screen: Show, the car's sound, the way to the keys, and the feed", asked == [1, 3, "full", 4])
check("no keys there, and no line to choose", not find(root, "key:q").parentItem().parentItem().isVisible())
save("tile")
for k, v in FULL.items(): root.setProperty(k, v)
QTest.qWait(50)
tap("line3"); tap("key:h"); tap("key:i"); tap("key:space"); tap("put:{now}")
check("typed into the fourth line: %s" % typed[-1:], typed[-1] == (3, "hi {now}") and len(typed) == 4)
tap("caps"); tap("key:A"); tap("signs"); tap("key:7"); tap("signs"); tap("caps")
check("capitals and figures", typed[-1] == (3, "hi {now}A7"))
tap("delete"); tap("delete"); tap("delete")
check("{now} is deleted as a whole", typed[-1] == (3, "hi "))
tap("line0"); tap("clear"); check("Clear empties the chosen line only", typed[-1] == (0, "") and root.property("typed3") == "hi " and root.property("typed1") == "{time}  {date}")
n = len(typed)
for _ in range(60): tap("key:x")
check("48 characters and no more", typed[-1] == (0, "x" * 48) and len(typed) == n + 48)
asked.clear(); root.setProperty("shown", 1); root.setProperty("sound", 1); root.setProperty("sent1", "14:05  29.12.2026"); tap("show"); tap("sound")
check("while shown: the button takes it off, and the sound cannot be switched", asked == [0])
save("full")
asked.clear(); root.setProperty("shown", 0); tap("feed"); root.setProperty("feed", 1); root.setProperty("feedNote", "Feed: connected to 192.168.43.1. Its lines stand in for the typed ones."); tap("feed")
check("Feed on and off, and what it does is said", asked == [4, 5] and "connected to" in find(root, "note").property("text"))
save("feed")
asked.clear(); tap("diag")
check("Diagnose asks for a report and shows that it is on its way", asked == [6] and "Looking at the unit" in find(root, "report").property("text") and not find(root, "show").parentItem().isVisible())
root.setProperty("report", "Dash Text 1.1.0, report\n== Windows\nversion 7.0 build 2824\n" + "\n".join("line %d of the report, long enough to wrap around the edge of the sheet at least once or twice" % i for i in range(60)))
check("the report is shown", "build 2824" in find(root, "report").property("text"))
save("diag")
asked.clear(); tap("diag registry"); check("Registry to USB asks for the registry", asked == [7])
asked.clear(); tap("diag again"); check("Again asks once more", asked == [6] and "Looking" in find(root, "report").property("text"))
asked.clear(); tap("diag signals"); check("Signals starts the recording, and the other two buttons go", asked == [8] and not find(root, "diag again").isVisible()); save("signals")
asked.clear(); tap("diag signals"); check("Stop signals stops it", asked == [9] and find(root, "diag again").isVisible())
tap("diag back"); check("Back: the lines and the keys again", find(root, "show").parentItem().isVisible() and find(root, "key:q").parentItem().parentItem().isVisible())
root.setProperty("feed", 0); root.setProperty("shown", 1); asked.clear()
typed.clear(); asked.clear(); root.setProperty("drives", 1); tap("key:q"); tap("delete"); tap("clear"); tap("put:{time}"); tap("show")
check("while the car drives: no key writes, the lines can still be taken off", typed == [] and asked == [0])
root.setProperty("note", "Another source plays now, and the driver display shows that one. Tap Show to take it back."); root.setProperty("shown", 0)
check("a message of the program is shown", "Another source" in find(root, "note").property("text"))
save("drives")
print("ok    the screen")
