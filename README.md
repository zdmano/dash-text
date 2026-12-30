# Dash Text

**Your own four lines of text on the driver display of a Volvo with Sensus (SPA cars: XC90, S90, V90, XC60 and their kin).** An app for the head unit,
installed with the Homebrew store ([SPAppstore](https://github.com/aaayd/SPAppstore)). This repository is also the spappstore repository it is installed from.

![The app's full screen: the four lines, Show, the car's raw values with a drawing of the car, and the pages](docs/app.png)

> [!NOTE]
> **Typed lines are known to show in a car** (version 1.0.0, a 2018 XC90 with IHU 3.2). **The feed and the diagnostics report
> have not been in a car yet**: they were run in an ARM emulator against stand-ins for the unit (see [Tests](#tests)).
> **Nothing of 2.0.0 has been in a car: not the new look, and no part of [Logging](#logging-reports-to-your-own-server-from-200-untested-in-a-car).**
> Use it at your own risk.

## Install

On the unit, in Homebrew: **Repositories**, **Add repository**, type

```
zdmano/dash-text
```

then install **Dash Text** from the **Apps** tab. It is offered for IHU 3.1 and 3.2.

## Use

1. Open **Dash Text**. On the home screen its tile shows the clock, the four lines, **Show on driver display**,
   **Car's sound**, **Feed** and **Full screen**.
2. **Full screen** opens the app's own screen. Its first page has the four lines, **Show**, what the car tells (once a
   recording runs on the Car page), and a bar to the other pages: **Lines**, **Car**, **Logging**, **Diagnose**, **Settings**.
3. On **Lines**, tap a line and type with the keys on the screen. These are replaced each time the lines are sent:

   | Typed | Shown as |
   |---|---|
   | `{time}` | `14:05` |
   | `{date}` | `29.12.2026` |
   | `{avg}` | the trip computer's average consumption, `7.4 l/100 km` |
   | `{now}` | what the engine uses at the moment |

4. **Show** puts them where the driver display shows what is playing. **Take off** removes them.

The lines are kept for the next start. Keys work only while the car stands; Show and Take off always do.

Lines with `{time}` or the trip computer in them renew themselves: the app looks five times a second and sends them when they change.

**Settings** has the look: night, day, or "As the car" (follows the car's night number while a recording runs on the Car
page; which number means night is taken from its name and not confirmed), and the colour of the one bright tile. **About**
there shows the version and this car's logging id. Everything is tapped; nothing is swiped.

## Feed: lines from a phone or a laptop, with nothing to tap

A phone or a laptop on the same Wi-Fi as the car can write the lines: either the car is on that device's hotspot, or the device is on the car's own Wi-Fi.

1. On the device, run a sender that waits at port 8765, for a try [`app/tools/feed.py`](app/tools/feed.py): `python feed.py`
2. In the app, on the tile or the **Lines** page, tap **Feed: off** so that it reads **Feed: on**, and **Show**.

The app calls the hotspot's device (the car's gateway) and, the devices on the car's own Wi-Fi (in the cars seen so far another box of the car runs that Wi-Fi and gives its devices 192.168.55.2 to .14; the app calls those, and the addresses the usual hotspots give themselves: 172.20.10.1, 192.168.2.1, 192.168.3.1, 192.168.43.1), and reads lines of text from the first that answers, each `<line 1 to 4>:<text>`:

```
1:Hello from the phone
3:Coffee in {time}
```

A fed line stands in for the typed one and is on the display within a second. When the sender goes away the typed lines are
back and the app looks for it again. The choice is kept for the next start.

- The app only calls out and only reads: it waits for nobody in the car and sends nothing.
- It calls private addresses only (10.x, 172.16-31.x, 192.168.x), so never a mobile network.
- Any device on that Wi-Fi that waits at port 8765 can put text on your driver display. Switch Feed off on a Wi-Fi you share.

### The exception in the unit's network filter (from 1.5.0, not yet confirmed in a car)

The unit's own network filter turns back every call an app makes (Windows error 10013). So while Feed is on, and only then,
the app asks that filter for one exception: **outgoing TCP to port 8765**. Know what that means before you switch Feed on:

- It overrides a block Volvo put there, for that one port. While Feed is on, any program on the head unit can call out to port 8765.
- Nothing incoming is opened, and no other port.
- It is a temporary ("dynamic") one: Windows takes it back when Feed is switched off or the app ends. Nothing is written to the disk or the registry.
- **Diagnose** says whether it is in force, and Windows' answer if it was refused.

## Diagnose: what an app sees on this unit

**Diagnose** in the full screen's bar makes a report and shows it: Windows' version and memory, the storage that is mounted, the networks
and their addresses, whether an app gets a socket and may wait at a port, the firewall's settings, the programs that run, and
the trip computer's raw numbers. It only reads. With a USB stick in, the report is also written to `dash-text-diag.txt` on it.
It holds no name, phone book, destination or password, but it does hold the car's network addresses: look at it before you pass it on.

**Registry to USB** on that screen writes the unit's whole Windows registry to `dash-text-registry.txt` on the stick, reading only.
**That file holds what the unit remembers, which may include Wi-Fi passwords and paired phones. Keep it to yourself.**

### Getters: what the unit's library hands an app (from 2.1.0, untested in a car)

**Getters** on that screen reads, once, every value the unit's own library gives a Qt app for the asking, and writes a line
for each to `getters.txt` in the app's folder and, with a stick in, to `dash-text-getters.txt` on it: class and name, the size,
the raw bytes as hex, or the number. It is 71 getters in about 105 calls: the car's configuration (19 blocks), the personal
settings (17 blocks, the kept choices for the camera's picture among them), the two blocks of the Car page, the unit's clock
and languages, the units and formats with their texts, the unit's software version, the kept air quality values. What the
bytes mean is still to be worked out: that is what the file is for. The screen shows how many were read and left out, never a value.

**The file holds the car's identification number, the names of the driver profiles and, if the unit has any for the app,
stored routes. Send it to your own server only, and look at it before you pass it on.** These go into that file and nowhere
else: not onto the screen, not into the log, not into the Diagnose report.

It only reads, and it runs on a thread of its own. Each getter is in the list because the library's code for it was read and
shows no message sent, no setting and no file written. Never called, and not even looked up: the 15 that send a message to
the unit or the car, the one that deletes a stored route, and the one that makes the car's configuration ready for apps,
because it writes to the unit's shared memory. So the configuration blocks, the unit's software version and the
identification number may well come back as zeros or empty; the file says so where it happens.

None of this has run in a car. A getter may end the app on a real unit. Before each call the app notes its name in a small
file and removes the note after; a note still there at the next run names a getter that ended the app, and that one is
left out from then on (the list is `getters.skip` in the app's folder; the file and the screen name what was left out).

## Car: what the car tells an app (from 1.6.0, not yet confirmed in a car)

**Start recording** on the **Car** page listens to what the car tells Qt apps through the unit's own
library, the way Volvo's downloadable apps do: doors, windows, sunroof, the trip computer with the range, tyre state, night mode
and the power mode. It shows the raw numbers and writes every change as a line to `signals.txt` in the app's own folder
(the newest megabyte is kept) and, with a stick in, to `dash-text-signals.txt` on it, until **Stop recording**.
It asks nothing of the car and sets nothing; the one message it sends is to the unit's own
program, to say the power mode once more. What the numbers mean is still to be worked out: that is what the file is for.

The page has a drawing of the car from above (our own, made of plain shapes from the published length, width and wheelbase
of a large five-door SUV; it is no maker's drawing and has no badge). A door, a window, the sunroof or the tailgate is
coloured when its number **is no longer what it was when the recording began**. That says "changed", not "open": which
number means open is not worked out. Two things in it are guesses, to be put right after the first recording in a car:

- **Which side is the driver's is taken as the left of the picture, and that is unconfirmed.** The car's numbers come as
  driver front, passenger front, driver rear, passenger rear, tailgate.
- The four windows are taken to come in the same order as the doors.

The first page shows the same drawing, the range and the average consumption as plain numbers with the car's unit code
beside them, not as kilometres or litres.

## Logging: reports to your own server (from 2.0.0, untested in a car)

The **Logging** page can send three things to a server you run yourself (an `ihu-log` server: it answers
`GET /api/v1/hello` with `{ "ok": true, "service": "ihu-log", "api": 1 }` and takes `POST /api/v1/reports`):

1. Type the server's address, `https://logs.example.org`. Only `https://` at port 443 is taken; `http://`, another port,
   a path, and addresses inside private networks are refused on the spot, with nothing sent.
2. **Check** asks the server for its hello. Only after the right answer can the address be **Saved**. It then reads
   "Checked" with the time, and **Forget** removes it. If the server wants a token, the page says so and has a field for it.
3. **Send now** has three buttons: **The report** sends the last Diagnose report, **The recording** the last recording of
   the Car page, **The getters** the last Getters report. With **Send reports** on, each new report, each finished recording
   and each Getters report is sent once, by itself. Nothing else is ever sent by itself, and a failed sending is not tried
   again: tap to send it again.
4. When the server has taken a report, its file is deleted from the app's folder (from 2.1.0), so that a second tap does
   not store it twice: the page then says that the last one was sent already. A file stays when the sending failed, when a
   newer report was made while the old one was on its way, and when it was too long and went cut. The copy on a USB stick
   is never touched.

The page shows every step in plain words (the lookup, the filter's exception, the registration, the server's answer) and
the last result with its time. The log has the same lines. Nothing touches the network before **Check** is tapped.

### What is sent, and what never is

- Sent: the text of the Diagnose report, of the recording, or of the Getters report, and with it the kind of report, the app's name and version, a
  count, the unit's clock time, and this car's logging id. **The Diagnose report includes the unit's network addresses.**
- **The Getters report includes the car's identification number, the names of the driver profiles and stored routes.** It is
  sent only when you tap **The getters**, or by itself after a Getters run while **Send reports** is on. Send it to a server
  of your own only.
- The logging id (`car-` and 24 letters and digits) is made of random numbers at the first start and kept in the app's
  folder. It is not the car's identification number and is made from nothing of the car.
- **Never sent: the registry dump** (it can hold passwords; the sending part never opens it), anything of another app,
  contacts, Wi-Fi names or passwords. The Diagnose report and the recording hold no identification number and no position.
  The app sends only the three files it wrote itself.
- A report longer than the server takes (or than 200 kB) is cut in the middle, and the cut is marked in the text.
- The server's certificate is checked against Mozilla's list of authorities, which comes with the app
  (`cacert.pem`). There is no way to switch that check off. A wrong clock in the unit makes it fail.

### The exception in the unit's network filter for logging

The unit's filter turns back every call an app makes. So for one check or one sending, and only for its duration, the
app asks the filter for these exceptions, in a temporary ("dynamic") session of its own:

- **outgoing UDP to port 53, only to the address of the DNS server the unit itself is set to use**, to look the server's name up;
- **outgoing TCP to port 443, only to the address (or addresses, eight at most) that name resolved to.**

Know what that means before you tap Check:

- It overrides a block Volvo put there, for those addresses and ports. **While it is open, any program on the head unit
  could reach that one address at port 443**, and the unit's DNS server at port 53.
- It is closed as soon as the answer is there or the try has failed, and in any case 30 seconds after it was opened.
- There is never a rule without an address, none for port 80, nothing incoming, and nothing is written to the disk or the registry.
- A name that resolves to an address inside a private network (the car's own included) is not followed.
- The feed's exception above is a different one and is unchanged.

Before the request the app also takes the unit's proxy setting out of its own requests, and tells the unit's
connection manager about the stream (`https://<host>:443/`), as the unit's own programs do. If the unit does not
answer that within two seconds the app goes on, and says so.

**None of this has run in a car.** Whether the filter lets the calls through, whether the unit resolves names for an app,
whether its Qt 5.1 and its OpenSSL can talk to a server of today, and whether the registration is needed or taken: all of
it is still to be seen. The steps on the page are there to tell which one fails. **Diagnose** says whether an address is
saved (the name only) and how the last sending ended.

## What it does to the car, and what not

- The driver display has a place for the title and artist of what plays. The unit lets every app with a tile fill it, and the
  car shows the lines of the app that has the car's sound. So **Show asks the car for its sound, and plays nothing: the radio
  or your phone is silent while the lines are up.** Choose another source and the car shows that one again; the app notices and stops.
- **Car's sound: left alone** sends the lines without asking. The car may then not show them at all. It is there to find out.
- Nothing else is touched: not the dials, not the map, no warning, no setting of the car. Nothing is written outside the app's own
  folder, but for the diagnostics report, the registry, the recording and the Getters report on a USB stick when you ask for them. Nothing of
  the app runs unless it is opened. Logging sends only when an address was saved by you, see above.
- With the 8-inch driver display the place may be smaller or show fewer lines.

## What it cannot show

**Oil and coolant temperature are not there to read, and the app does not read the battery's voltage.** (The car-side processor does tell the head unit the voltage, the speed and more; this app does not listen to that processor yet, and asks it nothing.) The head unit's own programs know the engine oil *level* and nothing of
either temperature; those stay in the engine's and the driver display's own computers. What an app can read without touching the
car's networks is what the head unit is told for its own screens: the trip computer's consumption (used here), the clock,
units, doors, windows and tyres.

Two things are taken on trust: that the consumption is in tenths, and that it is litres per 100 km when the car's unit
setting is 0 (only then is the unit written). The log has the numbers as they came.

## If something is wrong

The app writes a log to its own folder on the unit, `\HDD3\Qt\0x000000A7\data\view.log` (`view.1.log` is the run before).
A log viewer or a dump tool from the store can copy it out. It says which calls the unit took and which it refused.

## Build

On a PC or Mac with Python 3.9 or later. zig brings the compiler; no Volvo or Microsoft files are needed.

```
pip install ziglang certifi "unicorn>=2" PySide6-Essentials pillow

cd app
python build.py package       build/pkg: the app's folder as it sits on the unit
python tests/emulate.py       runs that program in an ARM emulator (after "package")
python tests/screen.py        taps through the app's screen (needs the openssl command for its test servers)
```

The package in `packages/` and the index `spappstore.json` are made from `build/pkg` with SPAppstore's `tools/repo-tool.py add`,
and looked over with its `check`.

## Tests

`tests/emulate.py` runs the very program file for the unit on an emulated Cortex-A9 and Cortex-A15. Windows CE, Qt, the unit's
HMI and its two DLLs are stand-ins that note every call. The stories: the sound is asked for before the first line and only
once; each text is handed over with the count the car goes by; nothing is sent twice within 700 ms; another source taking
the sound stops the app without a further call; Take off sends empty lines and gives the sound back; nothing of the car's
is touched before Show; nothing is written outside the app's folder. Every name the program looks up was also compared
with what the DLLs of an IHU 3.2 export.

The feed's stories: the network is not touched while Feed is off; the gateway is called at port 8765 and only when its address is
private; fed lines stand in for the typed ones and a new one is sent with nothing tapped; nothing is ever sent into the network;
a sender going away brings the typed lines back. The filter is asked for one thing only, outgoing TCP to port 8765 in a
dynamic session, when Feed goes on, and the session is closed when Feed goes off. The report's: every part is there, settings are opened for reading only, and
it is written to the app's folder and a stick and nowhere else.

Logging's stories: nothing of the network, the filter, the certificates or the connection manager is touched until Check
is tapped; `http://`, other ports and private addresses are refused with no call at all; the filter is asked for UDP 53
to the DNS server's address and TCP 443 to the resolved addresses and nothing else, every rule with an address; the
session is closed after a good answer, after a failure and after 30 seconds when the lookup hangs; the address is saved
only after the right hello, and not when the field was changed since; what is sent has the logging id, the kind, the app,
the count and the text; the id is the same after a restart and has nothing of the car in it; the registry dump is never
opened by the sending part; Save and Forget write in the app's folder only; a report the server took is deleted from the
app's folder and one it did not take is kept, the stick's copy untouched.

The Getters' stories, with made-up values throughout: all 71 getters are called, on a thread of the app's own, and nothing
else of the library is looked up, none of those that send, delete or write; every room a getter writes to is there, marked
by the app, with 256 bytes to spare, at the sizes the real library's code has; the file has a line for each call with the
very bytes; the identification number and the names are in that file and in no log, screen text or other file; a getter
that never comes back is left out at the next run and at every run after; the upload has type `getters` and the file's text.

`tests/screen.py` runs the screen's own files with Qt 6 on the PC and taps through every page: each part of the car's
drawing can be coloured alone, in the night and the day look; text cannot be typed while the car drives. It also makes
the screen's requests against small HTTPS servers on the PC: the hello, a sending with its token and exact text, a
certificate of an unknown authority (refused, the server sees nothing), a server that does not answer.

**They cannot show that a car answers as the stand-ins do.** In particular the request itself is made by Qt 6 and the
PC's own TLS in the test, not by the unit's Qt 5.1 and OpenSSL, and the two halves (the program's filter and lookup in the
emulator, the screen's request on the PC) have never run together.

## What is where

| | |
|---|---|
| [`app/src/dim.c`](app/src/dim.c) | the lines, the car's sound, the trip computer: **the part to read** |
| [`app/src/feed.c`](app/src/feed.c), [`app/tools/feed.py`](app/tools/feed.py) | the feed, and a sender to try it with |
| [`app/src/diag.c`](app/src/diag.c) | the diagnostics report, the recording of the car's signals |
| [`app/src/get.c`](app/src/get.c) | Getters: the list of what is read, how each is called, and what is never called |
| [`app/src/log.c`](app/src/log.c) | logging: the address, the filter's exception, the lookup, what is sent |
| `app/src/fw.h` | the filter's structures, for the feed and for logging |
| `app/src/main.cpp`, `shell.cpp` | the program's start; its window and tile on the centre screen |
| `app/qml/` | the app's screen: `main.qml` (and the request to the log server), a file for each page, `CarTop.qml` the car's drawing, `Theme.qml` the colours |
| `app/ihu/`, `sdk/` | the build with zig; the parts of the OpenIHU SDK it uses |
| `packages/`, `spappstore.json` | what Homebrew downloads |

## Thanks, and licences

[MIT](LICENSE). The program's frame (start, window, tile, build, the emulator's frame) is the display sample of the
[OpenIHU SDK](https://github.com/x119/OpenIHU), MIT, and `sdk/` holds that SDK's `crt`, `include`, `spec` and one tool:
[`sdk/LICENSE`](sdk/LICENSE), [`app/licenses/display-sample.txt`](app/licenses/display-sample.txt). The list of certificate
authorities `cacert.pem` in the package is Mozilla's, as the Python package `certifi` carries it, under the MPL 2.0:
[`app/licenses/cacert-MPL-2.0.txt`](app/licenses/cacert-MPL-2.0.txt). The screen, its icons and the car's drawing are
this project's own.

## Disclaimer

This is an independent hobby project. It is not affiliated with, authorised, sponsored or endorsed by Volvo Car Corporation or any
of its suppliers. All product names and trademarks belong to their owners and are used only to say what this works with.
No Volvo software or firmware is included.
