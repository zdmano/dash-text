# Dash Text

**Your own four lines of text on the driver display of a Volvo with Sensus (SPA cars: XC90, S90, V90, XC60 and their kin).** An app for the head unit,
installed with the Homebrew store ([SPAppstore](https://github.com/aaayd/SPAppstore)). This repository is also the spappstore repository it is installed from.

![The app on the centre screen: four lines, Show, and the keys](docs/app.png)

> [!NOTE]
> **Typed lines are known to show in a car** (version 1.0.0, a 2018 XC90 with IHU 3.2). **The feed and the diagnostics report
> have not been in a car yet**: they were run in an ARM emulator against stand-ins for the unit (see [Tests](#tests)).
> Use it at your own risk.

## Install

On the unit, in Homebrew: **Repositories**, **Add repository**, type

```
zdmano/dash-text
```

then install **Dash Text** from the **Apps** tab. It is offered for IHU 3.1 and 3.2.

## Use

1. Open **Dash Text**. On the home screen it shows the four lines, **Show**, and **Full screen**.
2. **Full screen** opens the full screen with keys. Tap a line, type. These are replaced each time the lines are sent:

   | Typed | Shown as |
   |---|---|
   | `{time}` | `14:05` |
   | `{date}` | `29.12.2026` |
   | `{avg}` | the trip computer's average consumption, `7.4 l/100 km` |
   | `{now}` | what the engine uses at the moment |

3. **Show** puts them where the driver display shows what is playing. **Take off** removes them.

The lines are kept for the next start. Keys work only while the car stands; Show and Take off always do.

Lines with `{time}` or the trip computer in them renew themselves: the app looks five times a second and sends them when they change.

## Feed: lines from a phone or a laptop, with nothing to tap

A phone or a laptop on the same Wi-Fi as the car can write the lines: either the car is on that device's hotspot, or the device is on the car's own Wi-Fi.

1. On the device, run a sender that waits at port 8765, for a try [`app/tools/feed.py`](app/tools/feed.py): `python feed.py`
2. In the app, tap **Feed: off** so that it reads **Feed: on**, and **Show**.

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

**Diagnose** in the full screen makes a report and shows it: Windows' version and memory, the storage that is mounted, the networks
and their addresses, whether an app gets a socket and may wait at a port, the firewall's settings, the programs that run, and
the trip computer's raw numbers. It only reads. With a USB stick in, the report is also written to `dash-text-diag.txt` on it.
It holds no name, phone book, destination or password, but it does hold the car's network addresses: look at it before you pass it on.

**Registry to USB** on that screen writes the unit's whole Windows registry to `dash-text-registry.txt` on the stick, reading only.
**That file holds what the unit remembers, which may include Wi-Fi passwords and paired phones. Keep it to yourself.**

**Signals** on that screen (from 1.6.0, not yet confirmed in a car) listens to what the car tells Qt apps through the unit's own
library, the way Volvo's downloadable apps do: doors, windows, sunroof, the trip computer with the range, tyre state, night mode
and the power mode. It shows the raw numbers and writes every change as a line to `dash-text-signals.txt` on the stick, until
**Stop signals** or **Back**. It asks nothing of the car and sets nothing; the one message it sends is to the unit's own
program, to say the power mode once more. What the numbers mean is still to be worked out: that is what the file is for.

## What it does to the car, and what not

- The driver display has a place for the title and artist of what plays. The unit lets every app with a tile fill it, and the
  car shows the lines of the app that has the car's sound. So **Show asks the car for its sound, and plays nothing: the radio
  or your phone is silent while the lines are up.** Choose another source and the car shows that one again; the app notices and stops.
- **Car's sound: left alone** sends the lines without asking. The car may then not show them at all. It is there to find out.
- Nothing else is touched: not the dials, not the map, no warning, no setting of the car. Nothing is written outside the app's own
  folder, but for the diagnostics report on a USB stick when you ask for it. Nothing of the app runs unless it is opened.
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
pip install ziglang "unicorn>=2" PySide6-Essentials pillow

cd app
python build.py package       build/pkg: the app's folder as it sits on the unit
python tests/emulate.py       runs that program in an ARM emulator (after "package")
python tests/screen.py        taps through the app's screen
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

**They cannot show that a car answers as the stand-ins do.**

## What is where

| | |
|---|---|
| [`app/src/dim.c`](app/src/dim.c) | the lines, the car's sound, the trip computer: **the part to read** |
| [`app/src/feed.c`](app/src/feed.c), [`app/tools/feed.py`](app/tools/feed.py) | the feed, and a sender to try it with |
| [`app/src/diag.c`](app/src/diag.c) | the diagnostics report |
| `app/src/main.cpp`, `shell.cpp` | the program's start; its window and tile on the centre screen |
| `app/qml/` | the app's screen and keys |
| `app/ihu/`, `sdk/` | the build with zig; the parts of the OpenIHU SDK it uses |
| `packages/`, `spappstore.json` | what Homebrew downloads |

## Thanks, and licences

[MIT](LICENSE). The program's frame (start, window, tile, build, the emulator's frame) is the display sample of the
[OpenIHU SDK](https://github.com/x119/OpenIHU), MIT, and `sdk/` holds that SDK's `crt`, `include`, `spec` and one tool:
[`sdk/LICENSE`](sdk/LICENSE), [`app/licenses/display-sample.txt`](app/licenses/display-sample.txt). That the driver display takes lines
this way in cars is known from [Lysview](https://github.com/toyomsk/Lysview); no code of it is in here.

## Disclaimer

This is an independent hobby project. It is not affiliated with, authorised, sponsored or endorsed by Volvo Car Corporation or any
of its suppliers. All product names and trademarks belong to their owners and are used only to say what this works with.
No Volvo software or firmware is included.
