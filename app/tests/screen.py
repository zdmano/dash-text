#!/usr/bin/env python3
"""Taps through the app's screen on a PC. Needs PySide6-Essentials. With --save: pictures of it in build/, and docs/app.png.

The frame of this test is that of the OpenIHU SDK's display sample (MIT, licenses/display-sample.txt).

Also looks for names in the QML that a PC knows and the unit's Qt 5.1 does not: one of them is enough for a black tile.

The requests of the Logging page are made by the QML (main.qml, "ask"). They are tried here against two small https servers on
this PC, one with a certificate this test trusts and one without (needs the openssl program to make them; without it that part is
skipped, and says so). That shows what the QML sends and that it reports what came back; it shows nothing of the unit's Qt 5.1,
its certificates or its network."""
import glob
import http.server
import json
import os
import re
import shutil
import ssl
import subprocess
import sys
import tempfile
import threading
import time

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LACKING = re.compile(r"\bdrag\s*[.{]|\bDrag\b|\bDropArea\b|import QtQuick 2\.[1-9]|import Qt(?!Quick 2\.0)|\bCanvas\b|\bmipmap\b"
                     r"|\b(left|right|top|bottom)?[pP]adding:|=>|`|\blet\s+\w+\s*=|\bconst\s+\w"
                     r"|\.(includes|startsWith|endsWith|repeat|padStart|padEnd|find|findIndex|fill|entries|values)\("
                     r"|Object\.(assign|values|entries)|Number\.is|Math\.(sign|trunc|log10|hypot)|\bfor\s*\([^;)]* of ")
for f in glob.glob(os.path.join(HERE, "qml", "*.qml")):
    for i, ln in enumerate(open(f, encoding="utf-8"), 1):
        if LACKING.search(ln.replace("https://", "").split("//")[0]):
            sys.exit("%s:%d: the unit's Qt does not know this: %s" % (f, i, ln.strip()))
        if re.search(r"\.jpe?g|ignoreSslErrors|http://", ln):
            sys.exit("%s:%d: not in this app: %s" % (f, i, ln.strip()))

os.environ["QT_QUICK_BACKEND"] = "software"
os.environ["QT_QPA_PLATFORM"] = "offscreen"
from PySide6.QtCore import QObject, QPointF, Qt, QUrl  # noqa: E402
from PySide6.QtGui import QGuiApplication  # noqa: E402
from PySide6.QtNetwork import QSslCertificate, QSslConfiguration  # noqa: E402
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
asked, typed, net, done = [], [], [], []
root.asked.connect(asked.append)
root.typed.connect(lambda i, t: typed.append((i, t)))
root.fullScreenAsked.connect(lambda: asked.append("full"))
root.net.connect(lambda what, t: net.append((what, t)))
root.netDone.connect(lambda i, status, answer: done.append((i, status, answer)))


def every(item, name):
    return ([item] if item.objectName() == name else []) + [f for c in item.childItems() for f in every(c, name)]


def find(item, name):
    """the one with this name that is on the screen now; else any (the pages and the tile have some names in common)"""
    all_of_them = every(item, name)
    return next((f for f in all_of_them if f.isVisible()), all_of_them[0] if all_of_them else None)


def seen(name):
    f = find(root, name)
    return f is not None and f.isVisible()


def tap(name):
    b = find(root, name)
    assert b is not None and b.isVisible(), "%s is not on the screen" % name
    QTest.qWait(20)
    QTest.mouseClick(view, Qt.MouseButton.LeftButton, Qt.KeyboardModifier.NoModifier, b.mapToScene(QPointF(b.width() / 2, b.height() / 2)).toPoint())


def text(name): return find(root, name).property("text")
def put(**values): [root.setProperty(k, v) for k, v in values.items()]


def check(what, ok):
    print(("ok    " if ok else "FAIL  ") + what)
    if not ok: sys.exit("FAILED")


def save(name):
    if "--save" in sys.argv:
        os.makedirs(os.path.join(HERE, "build"), exist_ok=True)
        QTest.qWait(50)
        view.grabWindow().save(os.path.join(HERE, "build", name + ".png"))


def colour(x, y): return view.grabWindow().pixelColor(x, y).name()


def raw(**change):
    """the car's 54 bytes as the program hands them over; byte=value changes one of them"""
    b = bytearray(54)
    b[0:4] = (1).to_bytes(4, "little"); b[4] = 9; b[12:24] = b"".join(v.to_bytes(4, "little") for v in (0, 0, 0))
    b[24:40] = b"".join(v.to_bytes(4, "little") for v in (74, 52, 123, 480))
    for k, v in change.items(): b[int(k[1:])] = v
    return b.hex()


FULL = dict(layoutState=4, safeX=10, safeY=56, safeWidth=748, safeHeight=856, freeY=56)
QTest.qWait(200)
for i, t in enumerate(["Dash Text", "{time}  {date}", "Average {avg}", ""]): root.setProperty("typed%d" % i, t)      # as the program does at its start
put(version="2.0.0", carId="car-0123456789abcdef01234567")
check("the program setting the lines is not typing", typed == [])

# ---- the tile on the home screen
check("the tile: a clock, one line of what is going on, the four lines", re.fullmatch(r"\d\d:\d\d", root.property("clock")) is not None and "Show puts these four lines" in text("note"))
tap("show"); tap("sound"); tap("full screen"); tap("feed")
check("on the home screen: Show, the car's sound, the way to the full view, and the feed", asked == [1, 3, "full", 4])
check("no keys there, no pages, no line to choose", not seen("key:q") and not seen("line0") and not seen("nav lines") and not seen("log check"))
check("the room is the night's, inside the app's place only", colour(20, 400) == "#090a0c" and colour(20, 300) != "#090a0c")
save("tile")

# ---- the full view: Home
put(**FULL); QTest.qWait(50)
check("the full view opens at Home: status, the four lines, the ways on", seen("status") and text("status") == "Not on the driver display" and text("preview1") == "{time}  {date}" and all(seen(n) for n in ("nav lines", "nav car", "nav log", "diag", "nav settings")))
check("no values of the car yet, and it says how to get them", seen("no car") and not seen("range") and "Start a recording on the Car page" in text("no car"))
asked.clear(); tap("show"); put(shown=1, sound=1, sent1="14:05  29.12.2026"); QTest.qWait(30)
check("the accent tile shows the lines; then it reads Take off and the card has what the car was given", asked == [1] and text("status") == "On the driver display" and text("preview1") == "14:05  29.12.2026")
tap("show"); check("and takes them off", asked == [1, 0]); put(shown=0, sound=0)

# ---- Lines
tap("nav lines"); QTest.qWait(30)
check("Lines: the fields and the keys", seen("line0") and seen("key:q") and not seen("nav lines"))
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
asked.clear(); put(shown=1, sound=1); tap("show"); tap("sound")
check("while shown: the button takes it off, and the sound cannot be switched", asked == [0])
save("lines")
asked.clear(); put(shown=0); tap("feed"); put(feed=1, feedNote="Feed: connected to 192.168.43.1. Its lines stand in for the typed ones."); tap("feed")
check("Feed on and off, and what it does is said", asked == [4, 5] and "connected to" in text("note"))
save("feed")
put(feed=0, feedNote=""); tap("back"); check("Back leads home", seen("nav lines") and not seen("key:q"))

# ---- Diagnose
asked.clear(); tap("diag")
check("Diagnose asks for a report and shows that it is on its way", asked == [6] and "Looking at the unit" in text("report") and not seen("show"))
put(report="Dash Text 2.0.0, report\n== Windows\nversion 7.0 build 2824\n" + "\n".join("line %d of the report, long enough to wrap around the edge of the sheet at least once or twice" % i for i in range(60)))
check("the report is shown", "build 2824" in text("report"))
save("diag")
at = find(root, "report").mapToScene(QPointF(0, 0)).y(); tap("diag down"); QTest.qWait(30); low = find(root, "report").mapToScene(QPointF(0, 0)).y(); tap("diag up"); QTest.qWait(30)
check("Down and Up move the report with a tap", low < at - 300 and find(root, "report").mapToScene(QPointF(0, 0)).y() == at)
asked.clear(); tap("diag registry"); check("Registry to USB asks for the registry", asked == [7])
asked.clear(); tap("diag again"); check("Again asks once more", asked == [6] and "Looking" in text("report"))
put(report="Dash Text, report"); asked.clear(); tap("diag getters"); check("Getters asks for the getters to be read, and the old report is off the screen", asked == [10] and "Looking" in text("report"))
put(report="Getters: what the unit's library hands a Qt app for the asking. Read only: nothing is sent, nothing is set.\n\n69 getters read, in 105 calls. 0 left out in this run.\nNot called, as there is no stored route: 2.\nNot called by Getters: 15 that send a message, 1 that deletes a stored route, 1 that writes to the unit's shared memory.\n\nThe car's identification number: read, 17 bytes.\nNames of driver profiles: 3 read.\nStored routes: none.\n\nSaved as getters.txt in the app's folder. No USB stick was in.\nThat file holds the identification number, the profile names and the routes: send it to your own server only.\n")
check("what came of it is shown", "69 getters read" in text("report")); save("getters"); put(report="")
b = [find(root, n) for n in ("diag again", "diag registry", "diag getters", "diag up", "diag down")]
check("the five buttons are side by side within the page", all(x.isVisible() for x in b) and all(p.mapToScene(QPointF(p.width(), 0)).x() <= q.mapToScene(QPointF(0, 0)).x() for p, q in zip(b, b[1:])) and b[-1].mapToScene(QPointF(b[-1].width(), 0)).x() <= root.property("safeX") + root.property("safeWidth") - 24)
tap("diag back"); check("Back: home again", seen("nav car") and not seen("report"))

# ---- Car
tap("nav car"); QTest.qWait(30)
check("Car: the drawing, and what Start recording does", seen("car") and seen("part bonnet") and "asks nothing of the car" in text("signals"))
asked.clear(); tap("diag signals")
check("Start recording starts it", asked == [8] and root.property("recording") is True and text("diag signals") is None and find(root, "diag signals").property("label") == "Stop recording")
put(busy=1, rawNow=raw(), rawFirst=raw(), signalsText="Signals: what the car tells a Qt app. Listening: yes.\n3 lines written\n\nnight mode 1, illumination 9\ndoors: 0 0 0 0, tailgate 0")
PARTS = dict(wheelFL=5, wheelFR=6, wheelRL=7, wheelRR=8, doorFL=40, doorFR=41, doorRL=42, doorRR=43, tailgate=44, windowFL=45, windowFR=46, windowRL=47, windowRR=48, sunroof=49)
lit = lambda: sorted(p for p in PARTS if find(root, "part " + p).property("lit"))
check("the raw numbers are shown, and no part is lit while all is as at the start", "night mode 1" in text("signals") and lit() == [])
for part, byte in PARTS.items():
    put(rawNow=raw(**{"b%d" % byte: 3})); QTest.qWait(10)
    p = find(root, "part " + part)      # a wheel shows only its outer edge: the body covers the rest
    x = p.mapToScene(QPointF(3 if part in ("wheelFL", "wheelRL") else p.width() - 3 if part.startswith("wheel") else p.width() / 2, p.height() / 2)).toPoint()
    check("  byte %d differs from the start: %s is lit, alone, in the warning colour" % (byte, part), lit() == [part] and colour(x.x(), x.y()) == "#ffb454")
put(rawNow=raw(b41=1, b49=2, b10=7, b50=1)); QTest.qWait(10)
check("two at once; the climate's bytes light nothing", lit() == ["doorFR", "sunroof"])
check("the bonnet is only a line: it cannot be lit", find(root, "part bonnet").property("lit") is None)
save("car")
tap("back"); QTest.qWait(30)
check("Home has the car's numbers now, raw, and says how many parts changed: %s" % text("parts"), seen("range") and text("range") == "480" and "74" in text("average") and "2 changed since the recording began" in text("parts") and not seen("no car"))
save("full")
asked.clear(); tap("diag"); check("while the car is listened to, Diagnose makes no report and says why", asked == [] and "Stop the recording" in text("report")); tap("diag back")
put(rawNow=raw()); QTest.qWait(10); check("all as at the start again: Home says so", "all as when the recording began" in text("parts"))
tap("nav car"); asked.clear(); tap("diag signals"); put(busy=0, rawNow="", rawFirst="")
check("Stop recording stops it", asked == [9] and root.property("recording") is False and lit() == [])
tap("back")

# ---- Logging
tap("nav log"); QTest.qWait(30)
check("Logging: nothing is asked of the program by opening the page", net == [] and seen("log url") and not seen("key:q") and "Only then is the network touched" in text("log steps") and "car-0123456789abcdef01234567" in text("log steps"))
tap("log save"); check("Save does nothing before a Check", net == [])
tap("log url"); QTest.qWait(30); check("a touch on the address brings the keys", seen("key:q") and seen("put:https://"))
tap("clear")
for k in "logs": tap("key:" + k)
tap("key:.")
for k in "example": tap("key:" + k)
tap("put:.org")
check("the address as typed: %s" % root.property("logUrl"), root.property("logUrl") == "https://logs.example.org" and net and all(x == (10, "") for x in net))
tap("key:space"); check("no blank goes into it", root.property("logUrl") == "https://logs.example.org")
net.clear(); tap("log check"); check("Check hands the address to the program", net == [(1, "https://logs.example.org")])
put(logBusy=1, logSteps="Lookup: logs.example.org is at 203.0.113.7.\nFilter: outgoing TCP to port 443 of 203.0.113.7 only: in force (Windows 0x0).\n"); QTest.qWait(20)
net.clear(); tap("log check"); tap("log save"); check("while it is checked, neither button does anything, and the steps are shown", net == [] and "Lookup: logs.example.org" in text("log steps"))
put(logBusy=0, logFound="logs.example.org", logSteps="Answer: HTTP 200.\nIt is a log server (ihu-log, api 1). It takes up to 4096 kB a report.\n"); QTest.qWait(20)
save("log-check")
check("a good answer: Save offers the name", find(root, "log save").property("label") == "Save logs.example.org")
tap("log save"); check("and asks the program to save it", net == [(2, "")])
put(logFound="", logHost="logs.example.org", logChecked="29.12.2026 14:05", logSteps=""); QTest.qWait(30)
check("saved: the name, when it was checked, Forget, and no keys", text("log host") == "logs.example.org" and text("log checked") == "Checked 29.12.2026 14:05" and seen("log forget") and not seen("log url") and not seen("key:q"))
check("the page says that the report holds the unit's network addresses, the Getters report the car's own number and names, and that the registry is never sent", "includes the unit's network addresses" in text("log notice")
      and "The Getters report includes the car's identification number, profile names and stored routes" in text("log notice") and "registry dump is never sent" in text("log notice"))
p = find(root, "log notice"); check("and all of that is within its card", p.mapToItem(p.parentItem(), QPointF(0, p.height())).y() <= p.parentItem().height() - 6)
net.clear(); tap("log send"); put(logSend=1); tap("log send"); put(logSend=0)
check("Send reports on and off", net == [(5, ""), (6, "")])
net.clear(); tap("log now diag"); tap("log now signals"); tap("log now getters"); check("Send now: the report, the recording, the getters", net == [(7, ""), (8, ""), (9, "")])
put(logLast="29.12.2026 14:05  Diagnose report: sent"); check("how the last one fared is shown", text("log last") == "Last: 29.12.2026 14:05  Diagnose report: sent")
save("log")
put(logNeeds=1); QTest.qWait(30); check("a server that wants a token: a line for it", seen("log token") and "wants a token" in find(root, "log token").property("hint"))
net.clear(); tap("log token set"); check("no token typed, none kept", net == [])
tap("log token"); QTest.qWait(30); tap("key:a"); tap("key:b"); tap("put:-"); tap("signs"); tap("key:1"); tap("signs"); tap("log token set")
check("the token goes to the program, and is not left on the screen", net == [(4, "ab-1")] and root.property("logTokenText") == "" and not seen("key:q"))
put(logToken=1); check("that one is kept is said, the token itself is not shown", "one is kept" in find(root, "log token").property("hint"))
net.clear(); tap("log forget"); check("Forget", net == [(3, "")])
put(logHost="", logChecked="", logNeeds=0, logToken=0, drives=1); QTest.qWait(30)
net.clear(); tap("log url"); QTest.qWait(20)
check("while the car drives: no address is typed and none is checked", not seen("key:q") and net == [] and (tap("log check"), net == [])[1])
put(drives=0); tap("back")

# ---- Settings
tap("nav settings"); QTest.qWait(30)
asked.clear(); tap("theme1"); QTest.qWait(50)
check("Day: the room is pale, and the program is told to keep the choice", asked == [21] and root.property("look") == 1 and colour(20, 400) == "#e3e6ea")
save("day")
tap("back"); tap("nav car"); put(rawNow=raw(b45=1), rawFirst=raw()); QTest.qWait(30)
p = find(root, "part windowFL"); x = p.mapToScene(QPointF(p.width() / 2, p.height() / 2)).toPoint()
check("by day a lit part has the day's warning colour", colour(x.x(), x.y()) == "#c26a00"); save("car-day")
put(rawNow="", rawFirst=""); tap("back"); tap("nav settings")
tap("theme2"); QTest.qWait(50); check("As the car, with nothing from the car: night", asked == [21, 22] and colour(20, 400) == "#090a0c")
put(rawNow=raw(b0=0), rawFirst=raw()); QTest.qWait(50); check("the car's night number 0: day", colour(20, 400) == "#e3e6ea")
put(rawNow=raw(), rawFirst=raw()); QTest.qWait(50); check("another number: night", colour(20, 400) == "#090a0c")
put(rawNow="", rawFirst=""); tap("theme0"); asked.clear(); tap("accent1"); QTest.qWait(50)
p = find(root, "accent1"); x = p.mapToScene(QPointF(p.width() / 2, 10)).toPoint()
check("the accent colour: blue", asked == [31] and root.property("accent") == 1 and colour(x.x(), x.y()) == "#8fbcff")
save("settings")
tap("accent0"); tap("tab about"); QTest.qWait(30)
check("About: the version and the car's logging id", text("about version") == "Dash Text 2.0.0" and text("about id") == "car-0123456789abcdef01234567")
save("about")
tap("back")

# ---- while the car drives
tap("nav lines"); put(shown=1)
typed.clear(); asked.clear(); put(drives=1); tap("key:q"); tap("delete"); tap("clear"); tap("put:{time}"); tap("show")
check("while the car drives: no key writes, the lines can still be taken off", typed == [] and asked == [0])
put(note="Another source plays now, and the driver display shows that one. Tap Show to take it back.", shown=0)
check("a message of the program is shown", "Another source" in text("note"))
save("drives")
put(drives=0, note=""); tap("back")
put(layoutState=3, safeX=8, safeY=320, safeWidth=748, safeHeight=576, freeY=499); QTest.qWait(30)
check("back on the home screen the tile is there again, and no page", seen("full screen") and not seen("nav lines"))
put(**FULL)

# ---- the requests the Logging page makes for the program (main.qml, "ask")
seen_by = []


class Server(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a): pass

    def answer(self, status, what):
        b = json.dumps(what).encode()
        self.send_response(status); self.send_header("Content-Type", "application/json"); self.send_header("Content-Length", str(len(b))); self.end_headers(); self.wfile.write(b)

    def do_GET(self):
        seen_by.append(("GET", self.path, dict(self.headers), b""))
        if self.path == "/slow/api/v1/hello": time.sleep(1.5)
        self.answer(200, {"ok": True, "service": "ihu-log", "api": 1, "maxBytes": 4194304, "needsToken": False, "long": "x" * 2000})

    def do_POST(self):
        seen_by.append(("POST", self.path, dict(self.headers), self.rfile.read(int(self.headers.get("Content-Length", "0")))))
        self.answer(201, {"ok": True, "id": "6771"})


def serve(folder, name, trusted):
    """an https server on this PC with a certificate signed by an authority made up here; trusted: the test's Qt is told of that authority"""
    ca, key, crt, ask, ext = (os.path.join(folder, name + e) for e in (".ca", ".key", ".crt", ".csr", ".ext"))
    quiet = dict(check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    subprocess.run(["openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-keyout", ca + ".key", "-out", ca, "-days", "2", "-subj", "/CN=Dash Text test authority " + name,
                    "-addext", "basicConstraints=critical,CA:TRUE", "-addext", "keyUsage=critical,keyCertSign,cRLSign"], **quiet)
    subprocess.run(["openssl", "req", "-new", "-newkey", "rsa:2048", "-nodes", "-keyout", key, "-out", ask, "-subj", "/CN=127.0.0.1"], **quiet)
    open(ext, "w").write("subjectAltName=IP:127.0.0.1\nbasicConstraints=CA:FALSE\nkeyUsage=digitalSignature,keyEncipherment\nextendedKeyUsage=serverAuth\n")
    subprocess.run(["openssl", "x509", "-req", "-in", ask, "-CA", ca, "-CAkey", ca + ".key", "-CAcreateserial", "-out", crt, "-days", "2", "-extfile", ext], **quiet)
    s = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Server)
    c = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER); c.load_cert_chain(crt, key)
    s.socket = c.wrap_socket(s.socket, server_side=True)
    threading.Thread(target=s.serve_forever, daemon=True).start()
    if trusted:
        conf = QSslConfiguration.defaultConfiguration(); conf.addCaCertificates(QSslCertificate.fromPath(ca)); QSslConfiguration.setDefaultConfiguration(conf)
    return "https://127.0.0.1:%d" % s.server_address[1]


def request(n, url, post=0, body="", token="", wait=4000):
    done.clear()
    put(logBusy=1, reqUrl=url, reqToken=token, reqBody=body, reqPost=post, reqId=n)
    for _ in range(wait // 20):
        if done: break
        QTest.qWait(20)
    return done[0] if done else None


if not shutil.which("openssl"):
    print("SKIPPED the requests of the Logging page: there is no openssl program here to make a test certificate with")
else:
    with tempfile.TemporaryDirectory() as folder:
        good, strange = serve(folder, "good", True), serve(folder, "strange", False)
        plain = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Server); threading.Thread(target=plain.serve_forever, daemon=True).start()
        got = request(1, good + "/api/v1/hello")
        check("the screen asks GET /api/v1/hello over https and hands back the status and the first 600 characters of the answer",
              got is not None and got[:2] == (1, 200) and '"service": "ihu-log"' in got[2] and len(got[2]) == 600 and seen_by[-1][:2] == ("GET", "/api/v1/hello") and "X-Ingest-Token" not in seen_by[-1][2])
        body = json.dumps({"carId": "car-0123456789abcdef01234567", "type": "diag", "seq": 1, "data": {"text": "caf\u00e9 \u2192 \"x\"\r\n"}}, ensure_ascii=False)
        got = request(2, good + "/api/v1/reports", post=1, body=body, token="s3cret")
        how, path, heads, sent = seen_by[-1]
        check("a report: POST /api/v1/reports, as JSON in UTF-8, the very text, with the token: %s" % heads.get("Content-Type"), got is not None and got[:2] == (2, 201) and '"ok": true' in got[2] and (how, path) == ("POST", "/api/v1/reports")
              and heads.get("Content-Type", "").startswith("application/json") and heads.get("X-Ingest-Token") == "s3cret" and sent == body.encode("utf-8"))
        n = len(seen_by); got = request(3, strange + "/api/v1/hello")
        check("a server whose certificate is not known gets nothing, and the program is told status 0", got == (3, 0, "") and len(seen_by) == n)
        got = request(4, "http://127.0.0.1:%d/api/v1/hello" % plain.server_address[1])
        check("an address without https is not asked at all", got == (4, 0, "") and len(seen_by) == n)
        root.findChild(QObject, "request wait").setProperty("interval", 300)
        got = request(5, good + "/slow/api/v1/hello")
        check("no answer in time (20 seconds in the car, 0.3 here): given up, and the program is told -1", got == (5, -1, ""))
        done.clear(); put(reqUrl=good + "/slow/api/v1/hello", reqPost=0, reqId=6); QTest.qWait(100); put(logBusy=0); QTest.qWait(2200)
        check("when the program gives up first, the request is dropped and nothing is handed back late", done == [])
        root.findChild(QObject, "request wait").setProperty("interval", 20000)
        got = request(7, good + "/api/v1/hello"); check("and the next request works as the first", got is not None and got[:2] == (7, 200))
if "--save" in sys.argv:
    shutil.copy(os.path.join(HERE, "build", "full.png"), os.path.join(HERE, "..", "docs", "app.png"))
print("ok    the screen")
