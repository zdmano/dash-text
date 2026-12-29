#!/usr/bin/env python3
"""A sender for Dash Text's feed: run it on the laptop (or phone) whose Wi-Fi hotspot the car is on.

  python feed.py              a demo: a counter and this computer's clock, once a second
  python feed.py -            what you type: "1:Hello" sets line 1, "3:" empties line 3
  some-program | python feed.py -

The car calls this device at port 8765 when Feed is on in the app; this waits for that call and then sends lines of text,
"<line 1-4>:<text>", each ended by a line break. {time}, {date}, {avg} and {now} in the text are filled in by the app.
Nothing is read from the car. Allow incoming connections for Python if the computer's firewall asks."""
import socket
import sys
import time

PORT = 8765


def lines():
    if sys.argv[1:] == ["-"]:
        for ln in sys.stdin:
            yield ln.rstrip("\r\n")
    else:
        n = 0
        while True:
            n += 1
            yield "1:Fed from %s" % socket.gethostname()[:30]
            yield "2:Count %d" % n
            yield "3:Sender's clock %s" % time.strftime("%H:%M:%S")
            time.sleep(1)


server = socket.socket()
server.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
server.bind(("0.0.0.0", PORT))
server.listen(1)
source = lines()
while True:
    print("waiting for the car at port %d ..." % PORT)
    car, where = server.accept()
    print("the car called from", where[0])
    try:
        for ln in source:
            car.sendall(ln.encode("utf-8") + b"\n")
    except OSError as e:
        print("the car went away:", e)
        continue
    finally:
        car.close()
    break
