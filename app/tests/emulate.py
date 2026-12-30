#!/usr/bin/env python3
"""Runs build/pkg/DashText.exe, the very file for the unit, in an ARM emulator on two made-up units: one with a Cortex-A9 (IHU 3.0)
and one with a Cortex-A15 (IHU 3.1, 3.2).

  python tests/emulate.py            all stories on both
  python tests/emulate.py <story> <3.0|3.2> [-v]

  needs: pip install "unicorn>=2"

Windows CE, Qt, the HMI and the unit's QtVictoriaIF.dll and AppSettingLib.dll are stand-ins written here. They note every call the
program makes to the car, so the stories can say what it was given and in which order. It does NOT show that a car answers in
the same way, nor what the driver display makes of the lines.

The emulator's frame (loading the program, threads, timers, Qt's signals) is that of the OpenIHU SDK's display sample, MIT licence:
see licenses/display-sample.txt."""
import json
import os
import re
import struct
import subprocess
import sys

from unicorn import Uc, UcError, UC_ARCH_ARM, UC_HOOK_CODE, UC_MODE_THUMB
from unicorn.arm_const import *

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
STORIES = ["start", "show", "typed", "kept", "stop", "lost", "no-sound", "refused", "not-taken", "drives", "leave", "no-dim", "noqml", "feed", "feed-own", "feed-bridge", "feed-far", "diag", "diag-stick", "signals", "signals-stick", "getters", "getters-stick", "getters-skip",
           "log-start", "log-refuse", "log-check", "log-bad", "log-timeout", "log-upload", "log-bare", "log-getters"]
if len(sys.argv) < 2:
    bad = 0
    for c in [(s, u) for s in STORIES for u in ("3.0", "3.2")]:
        p = subprocess.run([sys.executable, os.path.abspath(__file__), *c], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding="utf-8", timeout=300)
        print("== %s: %s\n%s" % (" ".join(c), "FAILED" if p.returncode else "ok", p.stdout if p.returncode or "-v" in sys.argv else "".join(x + "\n" for x in p.stdout.splitlines() if x.startswith("ok"))))
        bad += p.returncode != 0
    sys.exit("FAILED: %d" % bad if bad else print("all stories passed"))
STORY, UNIT = sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else "3.2"
assert STORY in STORIES and UNIT in ("3.0", "3.2")
APP, DATA = "\\HDD3\\Qt\\0x000000a7\\app\\", "\\HDD3\\Qt\\0x000000a7\\data\\"
STUBS, HEAP, STACKS, BACK = 0x70000000, 0x20000000, 0x60000000, 0x700FFF00
R = [UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3]
uc = Uc(UC_ARCH_ARM, UC_MODE_THUMB)
uc.ctl_set_cpu_model(UC_CPU_ARM_CORTEX_A9 if UNIT == "3.0" else UC_CPU_ARM_CORTEX_A15)
uc.reg_write(UC_ARM_REG_C1_C0_2, uc.reg_read(UC_ARM_REG_C1_C0_2) | (0xF << 20)); uc.reg_write(UC_ARM_REG_FPEXC, 0x40000000)
u32 = lambda a: struct.unpack("<I", uc.mem_read(a, 4))[0]
i32 = lambda a: struct.unpack("<i", uc.mem_read(a, 4))[0]
w32 = lambda a, *v: uc.mem_write(a, struct.pack("<%dI" % len(v), *[x & 0xFFFFFFFF for x in v]))
uc.mem_map(HEAP, 0x04000000); uc.mem_map(STUBS, 0x100000); uc.mem_map(STACKS, 0x1000000)
heap_at = HEAP


def cstr(a):
    b = b""
    while b"\0" not in b: b += bytes(uc.mem_read(a + len(b), 16))
    return b[:b.index(b"\0")].decode("latin-1")


def wstr(a, n=None):
    out = ""
    while n is None or len(out) < n:
        c = struct.unpack("<H", uc.mem_read(a + 2 * len(out), 2))[0]
        if n is None and not c: break
        out += chr(c)
    return out


def alloc(n):
    global heap_at
    a, heap_at = heap_at, heap_at + max(8, (n + 7) & ~7)
    assert heap_at < HEAP + 0x04000000, "the program takes ever more memory"
    return a


def text(s):
    a = alloc(2 * len(s) + 2); uc.mem_write(a, s.encode("utf-16le") + b"\0\0"); return a


names, by_name = [], {}


def stub(name):
    if name not in by_name:
        by_name[name] = STUBS + 4 * len(names); uc.mem_write(by_name[name], b"\x70\x47\x00\xbf"); names.append(name)      # bx lr
    return by_name[name] | 1


exe = open(os.path.join(HERE, "build", "pkg", "DashText.exe"), "rb").read()
pe = struct.unpack_from("<I", exe, 0x3C)[0]
opt = pe + 24
entry, base, room = (struct.unpack_from("<I", exe, opt + o)[0] for o in (16, 28, 56))
uc.mem_map(base, (room + 0xFFF) & ~0xFFF)


class Thread:
    def __init__(self, fn, a): self.fn, self.a, self.ctx, self.until, self.sp, self.dead = fn, a, None, 0, STACKS + 0x400000 + 0x40000 * (len(threads) + 1) - 0x100, False


now, threads, current = 1000, [], None
log, props, links, timers, told, written, unknown, sources, order, files, handles, errors = [], {}, {}, {}, [], [], set(), [], [], {}, {}, []
layout, stopped, tile, hu, listener = (8, 320, 748, 576, 8, 499, 3), None, None, 0, 0
car = []                                                 # every call to the car, in order: ("lines", [5 texts]), ("sound asked",), ("sound released",), ("dim opened",)
net, wire, sender = [], [], STORY != "feed-far"          # every network call; what the sender has sent (None: it went away); whether one is there
GATE = "100.64.0.1" if STORY == "feed-far" else "" if STORY == "feed-own" else "198.18.48.17" if STORY == "feed-bridge" else "192.168.43.1"
OWN, MASK = ("192.168.55.1", "255.255.255.240") if STORY == "feed-own" else ("198.18.34.1", "255.255.0.0") if STORY == "feed-bridge" else ("192.168.43.7", "255.255.255.0")
SENDER = bytes([192, 168, 55, 6]) if STORY in ("feed-own", "feed-bridge") else bytes([192, 168, 43, 1])
wall = []                                                # what was asked of the unit's network filter
called, waits, ports = {}, set(), {}                                # where each socket was told to call; the sockets that do not wait
STICK = STORY in ("diag-stick", "signals-stick", "log-upload", "getters-stick")
ROOT = [("HDD3", 0x110), ("Windows", 0x10), ("notes.txt", 0x20)] + ([("UH10", 0x110)] if STICK else [])
REG = {"Comm\\Firewall": ([("Enabled", 4, 1), ("Name", 1, "cefw")], ["Rules"]), "Rules": ([("Blob", 3, 7)], [])}
listed = [ROOT]
regs, found_at = {0x80000000: ([], []), 0x80000001: ([("Colour", 4, 0xAB)], []), 0x80000002: ([], ["Comm\\Firewall"]), 0x80000003: ([], [])}, [0]
cs = 0                                                   # the app's listener for the car's signals
sig_info, sig_more = bytearray(40), bytearray(14)
pending = []                                             # answers of the car that are due: (slot of the listener, value)
TEXTS = ("note", "feedNote", "report", "typed0", "typed1", "typed2", "typed3", "sent0", "sent1", "sent2", "sent3", "version", "signalsText", "rawNow", "rawFirst",
         "carId", "logHost", "logChecked", "logLast", "logFound", "logSteps", "reqUrl", "reqToken", "reqBody")
# ---- logging to the owner's server (src/log.c): the made-up unit's DNS servers, the server's name and where it is
LOG = STORY.startswith("log")
DNS, HOST, AT = ["198.18.48.17", "10.0.0.53"], "logs.example.org", ["203.0.113.7", "203.0.113.8"]
BARE = STORY == "log-bare"                               # a unit that lacks every call the logging would like to have
wall2 = []                                               # the filter, for logging: ("open", when), (protocol, port, address), ("closed", when)
looked, qtnet, stream, reads, randoms = [], [], [], [], []     # names looked up; what Qt's network was told; the registration; files opened for reading; random numbers given
lookup_takes, lookup_fails, grant, seed = [0], [0], [True], [7]
stream_listener, stream_due = [0], []
ENGINE, MANAGER, STREAM = 0x7000F600, 0x7000F640, 0x7000F700
G_PROTOCOL, G_PORT, G_ADDRESS = (bytes.fromhex(x) for x in ("2bef71393e629a4f8cb16e79b806b9a7", "4d605ac32bd21a4e91b468f674ee674b", "9aae35b2641db849a44c5ff3d9095045"))


# ---- the getters (src/get.c): what the made-up unit's library hands back. Sizes as the real library's code has them; every value
# here is made up, the identification number and the names too.
GET = STORY.startswith("getters") or STORY == "log-getters"
G_SELF = {"CarSignal": 0x7000F400, "HUInfo": 0x7000F100, "CarConfiguration": 0x7000F800, "PersonalSettings": 0x7000F840, "Locale": 0x7000F880, "CarStat": 0x7000F8C0}
G_BLOCKS = {"CarSignal": dict(GetInfo=0x28, GetInfoExtension=0xE), "HUInfo": dict(GetSystemDateTime=0x10),
            "CarConfiguration": dict(GetCarType=0x58, GetTire=8, GetAudio=0xC, GetDriveMode=0xC, GetEntertainment=0x14, GetExternalDevice=0x10, GetFrontModule=0x10, GetRearModule=8, GetLight=0x10, GetLock=0x1C,
                                     GetSeat=0x38, GetSensor=0x10, GetTelematic=0x18, GetTrafficInfo=8, GetDrivingAssist=0x44, GetOperateRestricted=4, GetNavigation=4, GetHardware=4, GetDriverDistraction=0xC),
            "PersonalSettings": dict(GetRestrictProfileStatus=4, GetAdaptiveCruiseControl=0xC, GetClimate=0x4C, GetDoorLock=0x18, GetLight=0x3C, GetDriveMode=8, GetMirror=0x10, GetSuspension=8, GetDriverSupport=0x3C,
                                     GetRestriction=0xC, GetSpeedAlert=0x14, GetElectricParkingBrake=8, GetWiper=8, GetNightMode=4, GetTrafficSignInformation=0x10, GetSpeech=0xC, GetCamera=0x10)}
G_UNITS = dict(ClockFormat=(1, None), DateFormat=(2, 2), TemperatureUnit=(1, None), DistanceLongUnit=(1, None), DistanceShortUnit=(2, None), FuelConsumptionUnit=(3, None), SpeedUnit=(1, None), VolumeUnit=(2, None), PressureUnit=(3, None))
G_NUMBERS = {"HUInfo": dict(RequestGetStartupLanguage=4, RequestGetSystemLanguage=7), "PersonalSettings": dict(GetProfileKeyID=2), "Locale": {"RequestGet" + k: 1 + len(k) % 3 for k in G_UNITS}}
G_WORDS = dict({"RequestGet%sString" % k: v for k, v in G_UNITS.items()}, RequestGetDayOfWeekFormatString=(1, None))
G_TEXTS = {"CarSignal": dict(GetVersionEcuSwString=(0x18, b"")), "CarConfiguration": dict(GetVersionHMI=(0x100, b"HMI-test 1.2"), GetVinString=(0x40, b"TESTCAR0000000017"))}
G_OTHER = {"CarSignal": ["getAirQualityMeasureValueBackupCount", "GetAirQualityMeasureValue"], "PersonalSettings": ["GetProfileNameString"], "HUInfo": ["RequestGetSpeechLanguage", "RequestGetHardKeyTimerThreshold"],
           "CarStat": ["RequestGetRouteInformationNum", "RequestGetRouteInformation"]}
G_ALL = {(c, f) for t in (G_BLOCKS, G_NUMBERS, G_TEXTS, G_OTHER) for c in t for f in t[c]} | {("Locale", f) for f in G_WORDS}
G_NEVER = re.compile("RequestDeleteRouteInformation|RequestPrepareCarConfigData|RequestPrepareRouteInformation|RequestStopRouteInformation|RequestADASInformation|RequestDestinationInfomation|RequestItineraryInfomation"
                     "|RequestNotificationSet|RequestCloudEntryPointInformation|NaviAppInformation|RequestRestartQtApplication|RequestGNSSData|RequestLocDiagInfo|RequestPrepareEcuSwString|QVICIFSensor|QVICIFLocation|@QVICIF\\w+@@\\w*Set[A-Z]")
VIN, PROFILES, ROUTE = b"TESTCAR0000000017", {1: "Driver One", 2: "Zo\u00eb", 13: "Guest"}, "made-up"
AIRS = 2 if STORY == "getters-stick" else 0
got, opened, roomy, hangs, lacks = [], set(), [0], [None], set()      # every call of a getter, in order; the classes opened; rooms checked; a getter that never comes back; names the unit lacks


def roomy_at(at, size, zeros=0):
    """the room a getter writes to is really there: marked by the app just before the call, with 256 marked bytes to spare behind it"""
    m = bytes(uc.mem_read(at, size + 0x100))
    assert m[:zeros] == bytes(zeros) and m[zeros:] == b"\xa5" * (len(m) - zeros), "the room for %d bytes is not there, or was not made ready" % size
    roomy[0] += 1


def getter(n):
    """None: not one of the six classes' calls. Else what the call gives back"""
    m = re.match(r"\?(\w+)@QVICIF(CarSignal|CarConfiguration|PersonalSettings|HUInfo|Locale|CarStat)@@", n)
    if not m or (m.group(2) == "HUInfo" and m.group(1) == "AddEventCallback"): return None
    fn, c = m.groups(); me = G_SELF[c]
    if fn == "GetInstance": return me
    assert current is not None, "a getter is called on the screen's thread"
    assert arg(0) == me, "not called on its own object"
    if (c, fn) == hangs[0]: return "hangs"
    if fn == "Initialize": opened.add(c); got.append((c, fn)); return 0
    assert c in opened, "called before its class was opened"
    assert (c, fn) in G_ALL, "a call to the car that the app has no business with"
    if fn in G_BLOCKS.get(c, ()):
        size = G_BLOCKS[c][fn]; roomy_at(arg(1), size)
        d = bytes(size) if (c, fn) == ("CarConfiguration", "GetTire") else bytes((i * 7 + size + len(fn)) % 250 + 1 for i in range(size))
        uc.mem_write(arg(1), d); got.append((c, fn, (), d)); return arg(1)
    if fn in G_NUMBERS.get(c, ()): got.append((c, fn, (), G_NUMBERS[c][fn])); return G_NUMBERS[c][fn]
    if fn in G_WORDS:
        a, b = G_WORDS[fn]; roomy_at(arg(1), 8)
        assert arg(2) <= a and (b is None or arg(3) <= b), "asked for a number the library does not know"
        t = b"" if (fn, arg(2)) == ("RequestGetSpeedUnitString", 1) else ("%s %d%s" % (fn[10:14], arg(2), "" if b is None else "/%d" % arg(3))).encode()
        p = alloc(len(t) + 1); uc.mem_write(p, t + b"\0"); w32(arg(1), p, len(t) + 1); got.append((c, fn, (arg(2),) if b is None else (arg(2), arg(3)), t)); return arg(1)
    if fn in G_TEXTS.get(c, ()):
        needs, t = G_TEXTS[c][fn]
        assert arg(2) >= needs, "the library copies %d bytes, the room is given as %d" % (needs, arg(2))
        roomy_at(arg(1), arg(2), zeros=arg(2)); uc.mem_write(arg(1), t + b"\0"); got.append((c, fn, (), t)); return 0
    if fn == "GetProfileNameString":
        assert 1 <= arg(1) <= 13 and arg(3) >= 0x80, "not a profile the library knows"
        t = PROFILES.get(arg(1), "").encode(); roomy_at(arg(2), arg(3), zeros=arg(3)); uc.mem_write(arg(2), t + b"\0"); got.append((c, fn, (arg(1),), t)); return 0
    if fn == "getAirQualityMeasureValueBackupCount": got.append((c, fn, (), AIRS)); return AIRS
    if fn == "GetAirQualityMeasureValue":
        assert arg(2) <= min(AIRS, 24), "an hour the unit has nothing for"
        roomy_at(arg(1), 16, zeros=16)
        if not AIRS: got.append((c, fn, (arg(2),), None)); return 0x3300                # false; only the low byte counts
        d = struct.pack("<4I", 1000 + arg(2), 31, 2000 + arg(2), 47); p = alloc(16); uc.mem_write(p, d); w32(arg(1), 2, p); got.append((c, fn, (arg(2),), d)); return 0x3301
    if fn == "RequestGetSpeechLanguage": assert arg(1) == 7, "not asked for the system's language"; got.append((c, fn, (7,), 12)); return 12
    if fn == "RequestGetHardKeyTimerThreshold": assert arg(1) in (0, 1); v = (300, 2000)[arg(1)]; got.append((c, fn, (arg(1),), v)); return 0xABCD0000 | v      # 16 bits count
    if fn == "RequestGetRouteInformationNum": assert given(1) == ROUTE, "a route that is not there"; got.append((c, fn, (ROUTE,), 3)); return 0xAB0003
    if fn == "RequestGetRouteInformation":
        assert given(2) == ROUTE and arg(3) == 0 and arg(4) == 2, "not the points 0 to 2 of the route that is there: %d to %d" % (arg(3), arg(4))
        roomy_at(arg(1), 0x324); d = struct.pack("<H", 3) + bytes((i * 3) % 251 for i in range(0x322)); uc.mem_write(arg(1), d); got.append((c, fn, (ROUTE, 0, 2), d)); return arg(1)
    raise AssertionError("no stand-in for it")


def ip4(b): return ".".join(str(x) for x in b)


def may_call(address, protocol, port):
    """the made-up unit's filter: everything is turned back, but for what the open session of the app allows"""
    at = max([i for i, w in enumerate(wall2) if w[0] == "open"], default=-1)
    return at >= 0 and not any(w[0] == "closed" for w in wall2[at:]) and (protocol, port, address) in wall2[at:]


def main_thread(what):
    assert current is None, "%s is called on a thread of the app's own, not on the screen's" % what


def arg(i): return uc.reg_read(R[i]) if i < 4 else u32(uc.reg_read(UC_ARM_REG_SP) + 4 * (i - 4))


def given(i):
    """a QVICIF_Common_String, handed over by address: the text, checked for the count the car goes by"""
    p, n = u32(arg(i)), u32(arg(i) + 4)
    if n == 0: return ""
    b = bytes(uc.mem_read(p, n))
    assert b[-1] == 0 and 0 not in b[:-1], "the count %d does not end at the text's 0: %r" % (n, b)
    return b[:-1].decode("utf-8")


def on_call(_uc, at, _size, _):
    try: call_of(names[(at - STUBS) // 4])
    except AssertionError as e: errors.append("%s: %s" % (names[(at - STUBS) // 4], e)); uc.emu_stop()


def call_of(n):
    global stopped, tile, hu, listener
    r = 0
    if n == "LocalAlloc": r = alloc(arg(1))
    elif n == "GetTickCount": r = now
    elif n == "GetLastError": r = 5
    elif n == "OutputDebugStringW": log.append(wstr(arg(0)).rstrip())
    elif n == "GetModuleFileNameW": t = APP + "DashText.exe"; uc.mem_write(arg(1), t.encode("utf-16le") + b"\0\0"); r = len(t)
    elif n == "Sleep":
        assert current, "the program's own thread sleeps"
        current.until = now + max(1, arg(0)); uc.reg_write(R[0], 0); uc.emu_stop(); return
    elif n == "CreateFileW":
        f = wstr(arg(0)); r = 1000 + len(handles)
        if arg(1) & 0x40000000:
            written.append(f); handles[r] = [f, 0]
            if arg(4) == 2 or f not in files: files[f] = b""
        elif f in files: handles[r] = [f, 0]; reads.append(f)
        else: r = 0xFFFFFFFF
    elif n == "WriteFile": f = handles[arg(0)][0]; files[f] += bytes(uc.mem_read(arg(1), arg(2))); w32(arg(3), arg(2)); r = 1
    elif n == "ReadFile": h = handles[arg(0)]; d = files[h[0]][h[1]:h[1] + arg(2)]; h[1] += len(d); uc.mem_write(arg(1), d); w32(arg(3), len(d)); r = 1
    elif n == "GetFileSize": r = len(files[handles[arg(0)][0]])
    elif n == "GetFileAttributesW": f = wstr(arg(0)); r = 0x80 if f in files else 0x10 if f in ("\\HDD3",) or (f == "\\UH10" and STICK) else 0xFFFFFFFF
    elif n == "MoveFileW": a, b = wstr(arg(0)), wstr(arg(1)); r = a in files; written.append(b); files.update({b: files.pop(a)} if r else {})
    elif n == "DeleteFileW": f = wstr(arg(0)); written.append(f); r = files.pop(f, None) is not None
    elif n == "CreateDirectoryW": written.append(wstr(arg(0))); r = 1
    elif n == "GetLocalTime": uc.mem_write(arg(0), struct.pack("<8H", 2026, 12, 2, 29, 14, 5, 9, 0))
    elif n in ("CreateMutexW", "WaitForSingleObject", "ReleaseMutex", "GetSystemTime", "FindClose", "LocalFree"): r = 5 if n[0] == "C" else 0
    elif n in ("SetFilePointer", "FlushFileBuffers", "CloseHandle"): r = 1
    elif n == "CreateThread": threads.append(Thread(arg(2), arg(3))); r = 104
    elif n == "LoadLibraryW": r = 104; order.append(n + " " + wstr(arg(0)))
    elif n == "GetProcAddressW":
        name = wstr(arg(1))
        lacking = [x for x in lacks if x in name] or STORY == "no-dim" and "QVICIFBuiltInDIM" in name or BARE and (name.startswith(("Fwpm", "CeGenRandom", "GetNetworkParams")) or "StreamCore" in name or "QNetworkProxy" in name or "QSsl" in name)
        r = 0 if lacking else stub(name)
    elif n == "AddVectoredExceptionHandler": pass
    elif n == "wsprintfW":
        f, k, out, i = wstr(arg(1)), 2, "", 0
        while i < len(f):
            if f[i] == "%":
                i += 1; pad = 0
                while f[i].isdigit(): pad = pad * 10 + int(f[i]); i += 1
                v = arg(k); k += 1
                out += wstr(v) if f[i] == "s" else ("%x" % v if f[i] == "x" else str(v - (v >> 31 << 32) if f[i] == "d" else v)).rjust(pad, "0")
            else: out += f[i]
            i += 1
        assert len(out) < 1024
        uc.mem_write(arg(0), out.encode("utf-16le") + b"\0\0"); r = len(out)
    elif n == "memcpy": uc.mem_write(arg(0), bytes(uc.mem_read(arg(1), arg(2)))); r = arg(0)
    # the network, the registry, the list of programs
    elif n in ("WSAStartup", "closesocket", "bind", "listen"): net.append((n,))
    elif n == "socket": net.append((n, arg(0), arg(1))); r = 500 + len(net)
    elif n == "ioctlsocket": assert arg(1) == 0x8004667E; (waits.add if u32(arg(2)) else waits.discard)(arg(0))
    elif n == "connect":
        a = bytes(uc.mem_read(arg(1), 8)); net.append((n, a)); called[arg(0)] = a[4:]; ports[arg(0)] = a[2:4]
        r = 0xFFFFFFFF if arg(0) in waits or not sender or a[4:] != SENDER else 0
    elif n == "WSAGetLastError": r = 10061
    elif n == "select" and arg(2) and ports.get(u32(arg(2) + 4)) == b"\x01\xbb":      # the test call of the logging: one socket, and the filter decides
        ids = [u32(arg(2) + 4 + 4 * i) for i in range(u32(arg(2)))]
        assert len(ids) == 1 and ids[0] in waits and arg(1) == 0
        ok = may_call(ip4(called[ids[0]]), 6, 443)
        w32(arg(2), *([1, ids[0]] if ok else [0])); w32(arg(3), *([0] if ok else [1, ids[0]])); r = 1
    elif n == "getsockopt" and ports.get(arg(0)) == b"\x01\xbb": w32(arg(3), 10013)
    elif n == "GetNetworkParams":
        assert u32(arg(1)) >= 584
        a = bytearray(584); more = alloc(40); a[268:272] = struct.pack("<I", more); a[272:272 + len(DNS[0])] = DNS[0].encode()
        uc.mem_write(more, struct.pack("<I", 0) + DNS[1].encode() + b"\0"); uc.mem_write(arg(0), bytes(a))
    elif n == "getaddrinfo":
        assert current is not None, "the name is looked up on the screen's thread"
        host = cstr(arg(0)); looked.append((host, now, may_call(DNS[0], 17, 53), may_call(DNS[1], 17, 53)))
        assert u32(arg(2) + 4) == 2 and u32(arg(2) + 8) == 1, "not asked for IPv4 addresses only"
        found = AT if host == HOST and not lookup_fails[0] else []
        first = 0
        for a in reversed(found):
            sa = alloc(16); uc.mem_write(sa, struct.pack("<HH", 2, 0) + bytes(int(x) for x in a.split(".")))
            ai = alloc(32); w32(ai, 0, 2, 1, 6, 16, 0, sa, first); first = ai
        w32(arg(3), first)
        if lookup_takes[0]: current.until = now + lookup_takes[0]; uc.reg_write(R[0], 0 if found else 11001); uc.emu_stop(); return
        r = 0 if found else 11001
    elif n == "freeaddrinfo": pass
    elif n == "CeGenRandom": b = bytes((seed[0] * 37 + i * 11) & 255 for i in range(arg(0))); randoms.append(b); uc.mem_write(arg(1), b); r = 1
    elif n == "QueryPerformanceCounter": w32(arg(0), now * 977 + seed[0], 0); r = 1
    elif n == "select" and arg(2):
        ids = [u32(arg(2) + 4 + 4 * i) for i in range(u32(arg(2)))]
        assert len(ids) <= 62 and all(i in waits for i in ids) and arg(1) == 0
        won = [i for i in ids if sender and called[i] == SENDER]
        lost = [i for i in ids if i not in won] if STORY == "feed-bridge" and len(net) > 60 else []
        w32(arg(2), len(won), *won); w32(arg(3), len(lost), *lost)
        if not won: current.until = now + 1500; uc.reg_write(R[0], 0); uc.emu_stop(); return
        r = len(won)
    elif n == "select":
        if not wire: current.until = now + 300; uc.reg_write(R[0], 0); uc.emu_stop(); return
        r = 1
    elif n == "recv":
        d = wire.pop(0)
        if d is not None: assert len(d) <= arg(2); uc.mem_write(arg(1), d); r = len(d)
    elif n == "getsockopt": assert arg(1) == 0xFFFF and arg(2) == 0x1007; w32(arg(3), 10061)
    elif n == "CeGetCallerTrust": r = 2
    elif n == "OpenProcess": r = 55
    elif n == "FwpmEngineOpen0" and wstr(u32(arg(3) + 16)) == "Dash Text logging":
        assert arg(1) == 10 and u32(arg(3) + 24) == 1, "the session is not a dynamic one"
        assert not wall2 or wall2[-1][0] == "closed", "a second session while the first is open"
        w32(arg(4), 0x7B00); wall2.append(("open", now))
    elif n == "FwpmSubLayerAdd0" and arg(0) == 0x7B00: assert u32(arg(1) + 40) & 0xFFFF == 0xFFFF; globals()["sublayer2"] = bytes(uc.mem_read(arg(1), 16))
    elif n == "FwpmFilterAdd0" and arg(0) == 0x7B00:
        f = arg(1); c = u32(f + 84)
        assert wall2 and wall2[-1][0] != "closed", "a rule is added to a session that is closed"
        assert u32(f + 24) == 8 and u32(f + 88) == 0x1002 and u32(f + 80) == 3, "not a permit with three conditions"
        assert bytes(uc.mem_read(f + 40, 16)) == bytes.fromhex("d1578dc3a705334c904f7fbceee60e82"), "not the layer of outgoing connections"
        assert bytes(uc.mem_read(f + 56, 16)) == sublayer2
        got = {bytes(uc.mem_read(c + 28 * i, 16)): (u32(c + 28 * i + 16), u32(c + 28 * i + 20), u32(c + 28 * i + 24)) for i in range(3)}
        assert set(got) == {G_PROTOCOL, G_PORT, G_ADDRESS} and all(v[0] == 0 for v in got.values()), "the conditions are not protocol, port and address, each to be equal"
        assert got[G_PROTOCOL][1] == 1 and got[G_PORT][1] == 2 and got[G_ADDRESS][1] == 3 and got[G_ADDRESS][2] != 0, "a rule without an address"
        wall2.append((got[G_PROTOCOL][2], got[G_PORT][2], ip4(struct.pack(">I", got[G_ADDRESS][2])))); w32(arg(3), 78, 0)
    elif n == "FwpmEngineClose0" and arg(0) == 0x7B00: assert wall2[-1][0] != "closed"; wall2.append(("closed", now))
    elif n == "FwpmEngineOpen0": assert arg(1) == 10 and u32(arg(3) + 24) == 1, "the session is not a dynamic one"; w32(arg(4), 0x7A00); wall.append(("open", len(net)))
    elif n == "FwpmSubLayerAdd0": assert arg(0) == 0x7A00 and u32(arg(1) + 40) & 0xFFFF == 0xFFFF
    elif n == "FwpmFilterAdd0":
        f = arg(1); c = u32(f + 84)
        assert arg(0) == 0x7A00 and u32(f + 24) == 8 and u32(f + 88) == 0x1002 and u32(f + 80) == 2
        assert bytes(uc.mem_read(f + 40, 16)) == bytes.fromhex("d1578dc3a705334c904f7fbceee60e82"), "not the layer of outgoing connections"
        assert u32(c + 20) == 1 and u32(c + 24) == 6 and u32(c + 28 + 20) == 2 and u32(c + 28 + 24) == 8765 and u32(c + 16) == 0 and u32(c + 28 + 16) == 0
        assert bytes(uc.mem_read(c, 4)) == bytes.fromhex("2bef7139") and bytes(uc.mem_read(c + 28, 4)) == bytes.fromhex("4d605ac3")
        wall.append(("permit tcp 8765",)); w32(arg(3), 77, 0)
    elif n == "FwpmEngineClose0": assert arg(0) == 0x7A00; wall.append(("closed",))
    elif n.startswith("Fwpm"): raise AssertionError("more is asked of the filter than one exception")
    elif n == "send": raise AssertionError("the app sends something into the network")
    elif n == "GetAdaptersInfo":
        a = bytearray(640); a[268:272] = b"WLAN"; a[416:420] = struct.pack("<I", 71); a[432:432 + len(OWN)] = OWN.encode(); a[448:448 + len(MASK)] = MASK.encode(); a[472:472 + len(GATE)] = GATE.encode()
        assert u32(arg(1)) >= 640; uc.mem_write(arg(0), bytes(a))
    elif n == "GetVersionExW": assert u32(arg(0)) == 276; w32(arg(0) + 4, 7, 0, 2824, 3); r = 1
    elif n == "GetSystemInfo": uc.mem_write(arg(0), struct.pack("<HHIIIIIIIHH", 5, 0, 4096, 0x10000, 0x7FFFFFFF, 15, 4, 0, 65536, 7, 0x0F02))
    elif n == "GlobalMemoryStatus": w32(arg(0) + 4, 40, 2000 << 20, 1200 << 20, 0, 0, 1024 << 20, 900 << 20)
    elif n in ("FindFirstFileW", "FindNextFileW"):
        if n[4] == "F":                                 # the top folder; or the app looks for stored routes in its own folder (src/get.c)
            assert wstr(arg(0)) in ("\\*", DATA + "NativeRouteInfo_*.dat"), "another folder is looked through: %s" % wstr(arg(0)); found_at[0] = 0
            listed[0] = ROOT if wstr(arg(0)) == "\\*" else [(f[len(DATA):], 0x20) for f in sorted(files) if f.startswith(DATA + "NativeRouteInfo_") and f.endswith(".dat")]
        r = found_at[0] < len(listed[0])
        if r: name, attr = listed[0][found_at[0]]; found_at[0] += 1; w32(arg(1), attr); uc.mem_write(arg(1) + 40, name.encode("utf-16le") + b"\0\0")
        r = (77 if r else 0xFFFFFFFF) if n[4] == "F" else r
    elif n == "GetDiskFreeSpaceExW": uc.mem_write(arg(2), struct.pack("<Q", 17000 << 20)); uc.mem_write(arg(3), struct.pack("<Q", 9000 << 20)); r = 1
    elif n == "RegOpenKeyExW":
        assert arg(3) == 0, "a setting is opened for more than reading"
        k = wstr(arg(1)); r = 2
        if k in REG: h = 900 + len(regs); regs[h] = REG[k]; w32(arg(4), h); r = 0
    elif n == "RegEnumValueW":
        v = regs[arg(0)][0]; r = 259
        if arg(1) < len(v):
            name, kind, d = v[arg(1)]; uc.mem_write(arg(2), name.encode("utf-16le") + b"\0\0"); w32(arg(5), kind); r = 0
            b = d.encode("utf-16le") + b"\0\0" if kind == 1 else struct.pack("<I", d); uc.mem_write(arg(6), b); w32(arg(7), len(b))
    elif n == "RegEnumKeyExW":
        v = regs[arg(0)][1]; r = 259
        if arg(1) < len(v): uc.mem_write(arg(2), v[arg(1)].encode("utf-16le") + b"\0\0"); r = 0
    elif n == "RegCloseKey": pass
    elif n.startswith("Reg"): raise AssertionError("a setting is to be changed")
    elif n == "CreateToolhelp32Snapshot": r = 78; found_at[0] = 0
    elif n in ("Process32First", "Process32Next"):
        assert u32(arg(1)) == 564
        r = found_at[0] < 3
        if r: w32(arg(1) + 8, 0x400 + found_at[0]); w32(arg(1) + 20, 5 + found_at[0]); uc.mem_write(arg(1) + 36, ("prog%d.exe" % found_at[0]).encode("utf-16le") + b"\0\0"); found_at[0] += 1
    elif n == "CloseToolhelp32Snapshot": r = 1
    # the car
    elif GET and "QVICIF" in n and (g := getter(n)) is not None:
        if g == "hangs": current.until = now + 10 ** 9; uc.reg_write(R[0], 0); uc.emu_stop(); return
        r = g
    elif n == "?GetInstance@QVICIFBuiltInDIM@@SAPAV1@XZ": r = 0x7000F200
    elif n == "?Initialize@QVICIFBuiltInDIM@@QAAXXZ": assert arg(0) == 0x7000F200; car.append(("dim opened",))
    elif n.startswith("?RequestSetNowPlayingInfo@QVICIFBuiltInDIM"):
        assert arg(0) == 0x7000F200 and ("dim opened",) in car, "the lines are sent before the driver display is opened"
        car.append(("lines", [given(i) for i in range(1, 6)], now)); r = 0x7F00 | (STORY != "refused" or len([c for c in car if c[0] == "lines"]) > 2)      # only the low byte counts
    elif n == "?GetInstance@QVICIFResourceStat@@SAPAV1@XZ": r = 0x7000F300
    elif n.startswith("?SetOnEventCallback@QVICIFResourceStat"): assert arg(0) == 0x7000F300; listener = arg(1); r = 1
    elif n.startswith("?GetAudioPriority@QVICIFResourceStat"): r = 0
    elif n == "?RequestAudioOutputEntertainment@QVICIFResourceStat@@QBA_NXZ":
        assert arg(0) == 0x7000F300 and listener, "the car's sound is asked for before its answers are heard"
        car.append(("sound asked",)); r = 1
        if STORY != "not-taken": pending.append((4, 0xAB01))                                  # only the low byte counts
    elif n == "?ReleaseAudioOutputEntertainment@QVICIFResourceStat@@QBA_NXZ": assert arg(0) == 0x7000F300; car.append(("sound released",)); pending.append((5, 1)); r = 1
    elif "QVICIFResourceStat" in n or "QVICIFBuiltInDIM" in n: raise AssertionError("a call to the car that the app has no business with")
    elif n == "?GetAvgFuelConsumption@APS_UserDataSetting@@QAAHXZ": r = 74
    elif n == "?GetCurrentFuelConsumption@APS_UserDataSetting@@QAAHXZ": r = 123
    elif n == "?GetFuelConsumptionUnit@APS_UserDataSetting@@QAAEXZ": r = 0xCC00                # only the low byte counts: litres
    elif "@APS_" in n: assert n.startswith(("??0", "??1")), "a setting is to be changed"
    elif n == "?GetInstance@QVICIFCarSignal@@SAPAV1@XZ": r = 0x7000F400
    elif n == "?Initialize@QVICIFCarSignal@@QAAXXZ": assert arg(0) == 0x7000F400; car.append(("signals opened",))
    elif n.startswith("?AddEventCallback@QVICIFCarSignal"): assert arg(0) == 0x7000F400 and ("signals opened",) in car; globals()["cs"] = arg(1); car.append(("signals listened to",)); r = 0xEE01
    elif n.startswith("?DeleteEventCallback@QVICIFCarSignal"): assert arg(0) == 0x7000F400 and arg(1) == cs; car.append(("signals left",)); r = 1
    elif n.startswith("?GetInfo@QVICIFCarSignal"): assert arg(0) == 0x7000F400; uc.mem_write(arg(1), bytes(sig_info))
    elif n.startswith("?GetInfoExtension@QVICIFCarSignal"): assert arg(0) == 0x7000F400; uc.mem_write(arg(1), bytes(sig_more))
    elif n == "?RequestPowerModeStatus@QVICIFCarSignal@@QBAXXZ": car.append(("power mode asked again",))
    elif "QVICIFCarSignal" in n: raise AssertionError("a call to the car's signals that the app has no business with")
    elif n == "?GetInstance@QVICIFStreamCore@@SAPAV1@XZ": main_thread(n); r = STREAM
    elif n.startswith("?SetOnEventCallback@QVICIFStreamCore"): main_thread(n); assert arg(0) == STREAM and arg(2) == 100; stream_listener[0] = arg(1); stream.append(("listens",)); r = 0x5501
    elif n.startswith("?RequestStreamConnection@QVICIFStreamCore"):
        main_thread(n); assert arg(0) == STREAM and stream_listener[0] and arg(2) == 1 and arg(3) == 0 and u32(arg(4) + 4) == 0
        p, k = u32(arg(1)), u32(arg(1) + 4); t = bytes(uc.mem_read(p, k + 1)); assert t[-1] == 0 and 0 not in t[:-1], "the count is not that of the text"
        stream.append(("host", t[:-1].decode(), now)); r = 1
    elif n.startswith("?RequestStreamControl@QVICIFStreamCore"):
        main_thread(n); assert arg(0) == STREAM and arg(1) in (0, 1) and stream[-1][0] == ("host" if arg(1) == 0 else "start")
        stream.append(("stop" if arg(1) else "start", now)); r = 1
        if arg(1) == 0 and grant[0]: stream_due.append(0)
    elif n.startswith("?SetOffEventCallback@QVICIFStreamCore"): main_thread(n); assert stream[-1][0] == "stop"; stream.append(("deaf",)); stream_listener[0] = 0; r = 1
    elif "QVICIFStreamCore" in n: raise AssertionError("a call to the unit's streams that the app has no business with")
    elif n == "?GetInstance@QVICIFHUInfo@@SAPAV1@XZ": r = 0x7000F100
    elif n.startswith("?AddEventCallback@QVICIFHUInfo"): hu = arg(1); r = 1
    elif re.search("QVICIF(HUInfo|CarStat|CarConfiguration|PersonalSettings|Locale|Sensor|Location)@", n): raise AssertionError("a call to the car's library that the app has no business with")
    # Qt
    elif n.startswith("??0QGuiApplication"): order.append("app " + " ".join(cstr(u32(arg(2) + 4 * i)) for i in range(1, u32(arg(1))))); r = arg(0)
    elif n.startswith("?fromWCharArray"): w32(arg(0), text(wstr(arg(1), arg(2)))); r = arg(0)
    elif n.startswith("?utf16@QString"): r = u32(arg(0))
    elif n.startswith("?fromLocalFile"): w32(arg(0), u32(arg(1))); r = arg(0)
    elif n.startswith("?setSource"): sources.append(wstr(u32(arg(1)))); order.append("source")
    elif n == "??0QVariant@@QAA@H@Z": w32(arg(0), arg(1)); r = arg(0)
    elif n == "??0QVariant@@QAA@ABVQString@@@Z": w32(arg(0), u32(arg(1))); r = arg(0)
    elif n.startswith("?timerId@"): r = u32(arg(0))
    elif n.startswith("?setProperty"): k = cstr(arg(1)); props[k] = wstr(u32(arg(2))) if k in TEXTS else u32(arg(2)); r = 1
    elif n.startswith("?rootObject"): r = 0 if STORY == "noqml" and sources[-1].endswith("main.qml") else 0x7000F000
    elif n.startswith("?connect@"): links[cstr(arg(2))[1:]] = (arg(3), cstr(arg(4))[1:]); w32(arg(0), 1); r = arg(0)
    elif n.startswith("?startTimer"): i = max(timers, default=0) + 1; timers[i] = [arg(1), now + arg(1), arg(0)]; r = i
    elif n.startswith("?killTimer"): timers.pop(arg(1), None)
    elif n.startswith(("?show@", "?hide@")): told.append(n[1:5])
    elif n.startswith("?exec@"): stopped = "exec"; uc.emu_stop()
    elif n.startswith("??0QIVI"): order.append("hmi"); r = arg(0)
    elif n.startswith("?engine@QQuickView"): r = ENGINE
    elif n.startswith("?networkAccessManager@QQmlEngine"): main_thread(n); assert arg(0) == ENGINE; r = MANAGER
    elif n.startswith("??0QNetworkProxy@@QAA@W4ProxyType"): main_thread(n); assert arg(1) == 2 and arg(3) == 0 and wstr(u32(arg(2))) == "", "not: no proxy"; w32(arg(0), 0x9209); r = arg(0)
    elif n.startswith("?setApplicationProxy@QNetworkProxy"): main_thread(n); assert u32(arg(0)) == 0x9209; qtnet.append(("no proxy for the app", len(looked)))
    elif n.startswith("?setProxy@QNetworkAccessManager"): main_thread(n); assert arg(0) == MANAGER and u32(arg(1)) == 0x9209; qtnet.append(("no proxy for the screen",))
    elif n.startswith("?supportsSsl@QSslSocket"): main_thread(n); r = 0x4401
    elif n == "??0QByteArray@@QAA@PBDH@Z": w32(arg(0), arg(1), arg(2)); r = arg(0)
    elif n.startswith("?fromData@QSslCertificate"):
        main_thread(n); assert arg(2) == 0, "not as PEM"
        pem = bytes(uc.mem_read(u32(arg(1)), u32(arg(1) + 4))); d = alloc(16); w32(d, 1, 0, 0, pem.count(b"-----BEGIN CERTIFICATE-----")); w32(arg(0), d); r = arg(0)
        assert pem == open(os.path.join(HERE, "build", "pkg", "cacert.pem"), "rb").read(), "not the list of the package"
    elif n.startswith("?addDefaultCaCertificates@QSslSocket@@SAX"): main_thread(n); qtnet.append(("authorities", u32(u32(arg(0)) + 12)))
    elif "QSsl" in n or "QNetwork" in n: raise AssertionError("a call to Qt's network that is not one of the few: %s" % n)
    elif n.startswith("?getWidgetAttribute"): w32(arg(1), *layout); r = arg(1)
    elif n.startswith("?registerAppDescriptions"): tile = wstr(u32(arg(1))), wstr(u32(arg(3)))
    elif n.startswith("?requestGetStartUp"): w32(arg(1), 0, 0, 0, 0); r = arg(1)
    elif n.startswith(("?report", "?request")) and "QIVI" in n: told.append(n[1:n.index("@")])
    elif n.startswith("??0"): r = arg(0)
    elif not n.startswith("?"): unknown.add(n)
    uc.reg_write(R[0], r & 0xFFFFFFFF)


uc.hook_add(UC_HOOK_CODE, on_call, begin=STUBS, end=STUBS + 0xEFFF)


def go(at):
    try: uc.emu_start(at, BACK)
    except UcError as e: print("\n".join(log)); sys.exit("CRASH: %s at %x (base %x)" % (e, uc.reg_read(UC_ARM_REG_PC), base))
    if errors: print("\n".join(log[-15:])); sys.exit("FAILED: " + errors[0])


def call(fn, *args):
    for r, v in zip(R, args): uc.reg_write(r, v & 0xFFFFFFFF)
    uc.reg_write(UC_ARM_REG_SP, STACKS + 0x3FFF00); uc.reg_write(UC_ARM_REG_LR, BACK | 1)
    go(fn)
    return uc.reg_read(R[0])


def run(t):
    global current
    current, main = t, uc.context_save()
    if t.ctx is None:
        uc.reg_write(R[0], t.a); uc.reg_write(UC_ARM_REG_SP, t.sp); uc.reg_write(UC_ARM_REG_LR, BACK | 1); go(t.fn | 1)
    else: uc.context_restore(t.ctx); go(uc.reg_read(UC_ARM_REG_LR) | 1)      # it slept: on after the call
    t.dead = uc.reg_read(UC_ARM_REG_PC) & ~1 == BACK
    assert t.dead or t.until > now, "the thread stopped somewhere else than in Sleep"
    t.ctx = uc.context_save(); uc.context_restore(main); current = None


def emit(signal, *args):
    """as Qt does it: the slot is found by its name in the program's hand-written meta-object"""
    receiver, slot = links[signal]
    meta = call(u32(u32(receiver)), receiver)
    strings, data = u32(meta + 4), u32(meta + 8)
    say = lambda i: bytes(uc.mem_read(strings + 16 * i + i32(strings + 16 * i + 12), i32(strings + 16 * i + 4))).decode()
    got = []
    for i in range(u32(data + 16)):
        name, argc, at = (u32(data + 4 * (u32(data + 20) + 5 * i + k)) for k in range(3))
        got.append("%s(%s)" % (say(name), ",".join({2: "int", 10: "QString"}[u32(data + 4 * (at + 1 + k))] for k in range(argc))))
    a = alloc(16)
    for i, v in enumerate(args): p = alloc(8); w32(p, text(v) if isinstance(v, str) else v); w32(a + 4 + 4 * i, p)      # a QString is a pointer to its text here
    call(u32(meta + 12), receiver, 0, got.index(slot), a)


def advance(ms, step=25):
    global now
    end = now + ms
    while now < end:
        now += step
        while pending: slot, v = pending.pop(0); call(u32(u32(listener) + 4 * slot), listener, v)      # the car's answer, on a thread of its own
        while stream_due: v = stream_due.pop(0); call(u32(u32(stream_listener[0]) + 4 * 2), stream_listener[0], v, 0, 0)
        for t in threads:
            if not t.dead and t.until <= now: run(t)
        for i, t in list(timers.items()):
            if t[1] <= now: t[1] = now + t[0]; e = alloc(16); w32(e, i); call(u32(u32(t[2]) + 4 * 6), t[2], e)      # timerEvent is number 6 in QObject's vtable


def boot():
    """the program is started; what an earlier run has left on the disk and on the display stays"""
    uc.mem_write(base, b"\0" * ((room + 0xFFF) & ~0xFFF))
    for i in range(struct.unpack_from("<H", exe, pe + 6)[0]):
        vs, va, rs, ro = struct.unpack_from("<4I", exe, opt + struct.unpack_from("<H", exe, pe + 20)[0] + 40 * i + 8)
        uc.mem_write(base + va, exe[ro:ro + min(rs, vs)])
    o = base + struct.unpack_from("<I", exe, opt + 104)[0]
    while u32(o + 12):
        ilt, iat, k = base + (u32(o) or u32(o + 16)), base + u32(o + 16), 0
        while u32(ilt + 4 * k):
            n = cstr(base + u32(ilt + 4 * k) + 2); w32(iat + 4 * k, alloc(32) if n.startswith("?staticMetaObject") else stub(n)); k += 1
        o += 20
    for x in (threads, log, props, links, timers, told, order): x.clear()
    files[APP + "cacert.pem"] = open(os.path.join(HERE, "build", "pkg", "cacert.pem"), "rb").read()
    call(base + entry, 0x1000, 0, text('0x00000004 0x000000a7 "" "" 0:3:1:0:0x0a:2'), 5)


fails = []


def check(what, ok):
    print(("ok    " if ok else "FAIL  ") + what)
    if not ok: fails.append(what)


def in_log(s): return any(s in x for x in log)


def lines(): return [c[1] for c in car if c[0] == "lines"]
def last(): return lines()[-1] if lines() else None
def count(what): return len([c for c in car if c[0] == what])
def say(slot, v): pending.append((slot, v))


FIRST = ["Dash Text", "14:05  29.12.2026", "Average 7.4 l/100 km", "", ""]
boot()
check("it reaches the event loop", stopped == "exec")
advance(1500)
tap = lambda n: emit("asked(int)", n)

if STORY == "start":
    check("application object, HMI, then the QML", [x.split()[0] for x in order if x.split()[0] in ("app", "hmi", "source")] == ["app", "hmi", "source"])
    emit("frameSwapped()"); advance(3000)
    check("the screen knows its place", [props[k] for k in ("safeX", "safeY", "safeWidth", "safeHeight", "freeY", "layoutState")] == [8, 320, 748, 576, 499, 3])
    check("and the lines of a first start", [props["typed%d" % i] for i in range(4)] == ["Dash Text", "{time}  {date}", "Average {avg}", ""])
    told.clear(); emit("fullScreenAsked()"); check("full screen", told == ["requestFullScreenView"])
    check("nothing of the car's is touched before Show: %s" % car, not car and not listener and props["shown"] == 0)
    check("the log is in its own folder", len(files.get(DATA + "view.log", b"")) > 300)
elif STORY == "show":
    tap(1); advance(1000)
    check("the car's sound is asked for first, once, then the driver display is opened", [c[0] for c in car[:3]] == ["dim opened", "sound asked", "lines"] or [c[0] for c in car[:3]] == ["sound asked", "dim opened", "lines"] or car[0][0] == "dim opened" and car[1][0] == "sound asked")
    check("the four lines and no picture: %s" % last(), last() == FIRST)
    check("the screen says so", props["shown"] == 1 and props["sound"] == 1 and props["sent1"] == "14:05  29.12.2026" and not props.get("note"))
    advance(4000); check("the same lines go twice and no more: %d" % len(lines()), len(lines()) == 2 and lines()[0] == lines()[1] and count("sound asked") == 1)
    advance(20000); check("then the car is left alone while nothing changes", len(lines()) == 2)
elif STORY == "typed":
    tap(1); advance(1000)
    emit("typed(int,QString)", 3, "Now {now} caf\u00e9"); advance(1000)
    check("a typed line is on its way within a second: %s" % last()[3], last()[:4] == FIRST[:3] + ["Now 12.3 l/100 km caf\u00e9"])
    emit("typed(int,QString)", 0, "x" * 80); advance(1000); check("a line is cut at 48 characters", last()[0] == "x" * 48)
    emit("typed(int,QString)", 7, "nowhere"); emit("typed(int,QString)", 1, ""); advance(1000); check("an empty line is given as empty, a fifth line is none", last()[1] == "" and "nowhere" not in last())
    t = [c[2] for c in car if c[0] == "lines"]; check("never two within 700 ms", all(b - a >= 700 for a, b in zip(t, t[1:])))
elif STORY == "kept":
    emit("typed(int,QString)", 2, "Kept {time}"); advance(2500)
    check("the lines are on the disk without Show, and the car was not touched", len(files.get(DATA + "lines.bin", b"")) == 4 * 49 * 2 and not car)
    boot(); advance(1500)
    check("they are there again at the next start", props["typed2"] == "Kept {time}" and props["typed0"] == "Dash Text")
    files[DATA + "lines.bin"] = b"\x41\x00" * 77; boot(); advance(1500); check("a file that is not ours is not used", props["typed0"] == "Dash Text" and props["typed2"] == "Average {avg}")
elif STORY == "stop":
    tap(1); advance(1000); tap(0); advance(1500)
    check("taken off: empty lines, twice, then the sound goes back", [c[0] for c in car[-3:]] == ["lines", "lines", "sound released"] and lines()[-1] == [""] * 5 and lines()[-2] == [""] * 5)
    check("the screen says so", props["shown"] == 0 and props["sound"] == 0 and props["sent0"] == "")
    n = len(car); advance(5000); check("and nothing more", len(car) == n)
    tap(1); advance(1000); check("and on again", last() == FIRST and count("sound asked") == 2 and props["shown"] == 1 and props["sound"] == 1)
elif STORY == "lost":
    tap(1); advance(1000); n = len(car)
    say(6, 0); advance(1000)                                 # the radio was chosen
    check("another source plays: nothing more is sent, the sound is not asked for again or given back", len(car) == n)
    check("the screen says why: %s" % props["note"], props["shown"] == 0 and props["sound"] == 0 and "Another source" in props["note"])
    emit("typed(int,QString)", 0, "later"); advance(5000); check("its lines are left alone", len(car) == n)
    tap(1); advance(1000); check("Show takes it back", count("sound asked") == 2 and last()[0] == "later" and props["note"] == "")
elif STORY == "no-sound":
    tap(3); tap(1); advance(1000)
    check("left alone: the car's sound is not asked for, the lines are sent", count("sound asked") == 0 and not listener and last() == FIRST and props["take"] == 0 and props["sound"] == 0)
    tap(0); advance(1500); check("taken off without giving anything back", count("sound released") == 0 and lines()[-1] == [""] * 5)
elif STORY == "refused":
    tap(1); advance(1000); check("refused once: the screen says so", len(lines()) == 1 and "refused" in props["note"])
    advance(3000); check("not asked again within 5 s", len(lines()) == 1)
    advance(9000); check("then again until the car takes them", len(lines()) >= 3 and last() == FIRST and props["sent0"] == "Dash Text")
elif STORY == "not-taken":
    tap(1); advance(1500)
    check("no answer to the question: the lines are sent all the same, and the screen says what that means", count("sound asked") == 1 and last() == FIRST and props["sound"] == 0 and "did not give" in props["note"])
    tap(0); advance(1500); check("taken off: empty lines in case the car showed them, and nothing is given back that was never ours", count("sound released") == 0 and lines()[-1] == [""] * 5)
elif STORY == "drives":
    call(u32(u32(hu) + 8), hu, 3, 1); advance(400); check("the car drives: the screen knows", props["drives"] == 1)
    emit("typed(int,QString)", 0, "typed at speed"); tap(1); advance(1000); check("nothing is typed then, but the lines can be shown", last() == FIRST)
    call(u32(u32(hu) + 8), hu, 0, 0); advance(400); check("it stands again", props["drives"] == 0)
elif STORY == "leave":
    tap(1); advance(1000); n = len(car); told.clear()
    emit("notifyWillSetWidgetState()"); emit("notifyDidSetWidgetState()"); advance(3000)
    check("another screen is opened: the unit is answered", told[:2] == ["reportWillSetWidgetStateCompleted", "reportDidSetWidgetStateCompleted"])
    check("and the lines stay as they are", props["shown"] == 1 and count("sound released") == 0 and all(c[1] == FIRST for c in car[n:]))
elif STORY == "no-dim":
    tap(1); advance(1000); check("a unit without the call: nothing is sent, nothing asked, and the screen says so", not car and props["shown"] == 0 and "does not let" in props["note"])
elif STORY == "noqml": check("Rescue.qml comes", sources[-1].endswith("Rescue.qml"))
elif STORY == "feed":
    check("off at first: the network and its filter are not touched", not net and not wall and props["feed"] == 0)
    tap(4); advance(1500)
    check("Feed on: one exception is asked of the filter before the first call, for outgoing TCP to port 8765: %s" % wall, wall == [("open", 1), ("permit tcp 8765",)] or wall == [("open", 0), ("permit tcp 8765",)])
    check("Feed: the app calls the car's gateway at port 8765: %s" % [c for c in net if c[0] == "connect"], [c for c in net if c[0] == "connect"] == [("connect", bytes([2, 0, 0x22, 0x3D, 192, 168, 43, 1]))])
    check("the screen says so: %s" % props["feedNote"], props["feed"] == 1 and "connected to 192.168.43.1" in props["feedNote"])
    wire.append(b"1:Hello\r\n3:Caf\xc3\xa9 {time}\n9:no\njunk\n4:half"); tap(1); advance(1500)
    check("its lines stand in for the typed ones: %s" % last(), last() == ["Hello", "14:05  29.12.2026", "Caf\u00e9 14:05", "", ""])
    wire.append(b" a line\n1:Speed 50\n"); advance(1500)
    check("a new one is on the display with nothing tapped: %s" % last(), last() == ["Speed 50", "14:05  29.12.2026", "Caf\u00e9 14:05", "half a line", ""])
    wire.append(b"1:" + b"y" * 300 + b"\n"); advance(1500); check("a long one is cut", last()[0] == "y" * 48)
    t = [c[2] for c in car if c[0] == "lines"]; check("never two within 700 ms", all(b - a >= 700 for a, b in zip(t, t[1:])))
    wire.append(None); advance(2500)
    check("the sender goes away: the typed lines are back, and the app looks again", last() == FIRST and len([c for c in net if c[0] == "connect"]) >= 2)
    boot(); advance(1500); check("the choice is kept for the next start", props["feed"] == 1)
    tap(5); advance(1000); n = len(net); advance(8000); check("off: the network is left alone, and the exception is given back: %s" % wall[-1:], len(net) == n and props["feed"] == 0 and props["feedNote"] == "" and wall[-1] == ("closed",) and wall.count(("permit tcp 8765",)) == 2)
elif STORY == "feed-own":
    tap(4); advance(2500)
    to = sorted(c[1][7] for c in net if c[0] == "connect")
    check("on the car's own small Wi-Fi every other address is called, the car's own and the last one not: %s" % to, to[:13] == list(range(2, 15)) and len(to) == 13 and all(c[1][:7] == bytes([2, 0, 0x22, 0x3D, 192, 168, 55]) for c in net if c[0] == "connect"))
    check("the one with a sender is taken: %s" % props["feedNote"], "connected to 192.168.55.6" in props["feedNote"] and net.count(("closesocket",)) == 12)
    wire.append(b"2:From the Mac\n"); tap(1); advance(1500); check("and its lines are shown: %s" % last(), last()[1] == "From the Mac")
elif STORY == "feed-bridge":
    tap(4); advance(2500)
    to = sorted(c[1][4:] for c in net if c[0] == "connect")
    check("on the car's inner network the usual hotspot addresses and the devices of the car's Wi-Fi are called: %d" % len(to), to == sorted([bytes([172, 20, 10, 1]), bytes([192, 168, 2, 1]), bytes([192, 168, 3, 1]), bytes([192, 168, 43, 1])] + [bytes([192, 168, 55, v]) for v in range(2, 15)]))
    check("and the sender is found: %s" % props["feedNote"], "connected to 192.168.55.6" in props["feedNote"])
    tap(6); advance(2500); rep = props.get("report", ""); check("the report tells who answered, and Windows' reason for the others", "port 8765: IN FORCE" in rep and "17 places" in rep and "ANSWERED, a sender is there: 1, 192.168.55.6" in rep and "turned back with Windows error 10061: 16, 172.20.10.1" in rep)
elif STORY == "feed-far":
    tap(4); advance(4000)
    check("a gateway that is not a private address is never called, nor a big network searched", not [c for c in net if c[0] in ("connect", "socket")] and "no Wi-Fi" in props["feedNote"])
elif STORY in ("diag", "diag-stick"):
    tap(6); advance(1500)
    rep = props.get("report", "")
    if "-v" in sys.argv: print(rep)
    check("the report has its parts", all(x in rep for x in ("== Windows", "version 7.0 build 2824", "4 cores", "1200 of 2000 MB free", "\\HDD3  mounted, 9000 of 17000 MB free", "\\Windows  folder",
                                                             "WLAN: type 71", "gateway 192.168.43.1", "a socket for an app: yes", "bind 0", "exception for outgoing TCP to port 8765: not asked for", "ANSWERED, a sender is there: 1, 192.168.43.1", "it runs in user mode", "trust as Windows tells it: 2", "another program's memory (prog0.exe) may be opened: yes", "(prog2.exe) may be opened",
                                                             "[Comm\\Firewall]", "Enabled = 1 (0x1)", 'Name = "cefw"', "  [Rules]", "Blob: 4 bytes of type 3", "prog0.exe (5)", "3 programs", "average 74, current 123, unit 0")))
    check("a file is no folder, and no hardware address is in it", "notes.txt" not in rep)
    check("it is in the app's folder", files.get(DATA + "diag.txt", b"").startswith(b"Dash Text 2.1.0, report of 29.12.2026 14:05\r\n== Windows"))
    check("the car was not touched", not car)
    tap(7); advance(1500); rep2 = props.get("report", ""); got = files.get("\\UH10\\dash-text-registry.txt", b"").decode()
    if STORY == "diag": check("the registry without a stick: the screen says so, nothing is written", "No USB stick to write the registry" in rep2 and not got)
    else:
        if "-v" in sys.argv: print(got)
        check("the registry is on the stick: %s" % rep2.splitlines()[1:2], "4 keys" not in rep2 and "6 keys, 4 values" in rep2 and all(x in got for x in (
            "[HKEY_LOCAL_MACHINE]", "[HKEY_LOCAL_MACHINE\\Comm\\Firewall]", '"Enabled" = dword:00000001', '"Name" = "cefw"', "[HKEY_LOCAL_MACHINE\\Comm\\Firewall\\Rules]",
            '"Blob" = hex(3,4 bytes):07000000', "[HKEY_CURRENT_USER]", '"Colour" = dword:000000ab', "[HKEY_CLASSES_ROOT]")))
    if STORY == "diag": check("no stick: the screen says so", "No USB stick" in rep)
    else: check("on the stick too", "Saved as dash-text-diag.txt" in rep and files.get("\\UH10\\dash-text-diag.txt") == files[DATA + "diag.txt"])
elif STORY in ("signals", "signals-stick"):
    import struct as _s
    name = "\\UH10\\dash-text-signals.txt" if STICK else DATA + "signals.txt"
    check("before Signals is tapped the car's signals are left alone", not car)
    sig_info[0:4] = _s.pack("<i", 1); sig_info[4] = 9; sig_info[24:40] = _s.pack("<4i", 74, 52, 123, 480); sig_more[0] = 1
    tap(8); advance(1200); rep = props.get("signalsText", ""); got = files.get(name, b"").decode()
    if "-v" in sys.argv: print(rep); print(got)
    check("it listens, after opening, and asks for nothing else: %s" % car, car == [("signals opened",), ("signals listened to",), ("power mode asked again",)])
    check("the screen shows the numbers as they are", all(x in rep for x in ("Listening: yes", "night mode 1, illumination 9", "average consumption 74, current 123, average speed 52, range 480", "doors: 1 0 0 0, tailgate 0")))
    check("the raw values are there for the pages, as they are now and as they were at the start", props["rawNow"].startswith("0100000009") and props["rawNow"][80:84] == "0100" and props["rawFirst"] == props["rawNow"] and len(props["rawNow"]) == 108)
    check("the first lines are in the file", "0 listens 1" in got and " info 0100000009" in got and " more 0100" in got and ("on the stick" not in rep) and (("dash-text-signals.txt" in rep) == STICK) and (("no USB stick" in rep) != STICK))
    n = got.count("\n"); advance(2000); check("nothing new, nothing written", files[name].decode().count("\n") == n)
    sig_more[4] = 2; call(u32(u32(cs) + 4 * 1), cs, 0, 0); call(u32(u32(cs) + 4 * 3), cs, 0xAA07, 0); advance(600)
    got = files[name].decode(); rep = props.get("signalsText", "")
    check("a door and the power mode: on the screen and in the file", props["rawNow"][88:90] == "02" and props["rawFirst"][88:90] == "00" and "tailgate 2" in rep and "power mode: 7 (told 1 times)" in rep and " more 0100000002" in got and " call 3 count 1 args 0000aa07" in got and " call 1 count 1" in got)
    tap(9); advance(600); rep = props.get("signalsText", "")
    check("Stop: no longer listening, and the screen says where it is", car[-1] == ("signals left",) and "== Stopped." in rep and ("Saved as dash-text-signals.txt" in rep) == STICK and " stopped, no longer listening: 1" in files[name].decode() and props["rawNow"] == "")
    check("the recording is in the app's own folder as well, for sending", files[DATA + "signals.txt"] == files[name] and not wall2 and not looked)
    n = len(files[name]); sig_more[0] = 3; advance(1500); check("after Stop nothing more is read or written", len(files[name]) == n and len(car) == 4)

elif STORY in ("getters", "getters-stick"):
    if STICK: files[DATA + "NativeRouteInfo_%s.dat" % ROUTE] = bytes(32)
    tap(10); advance(3000)
    rep = props.get("report", ""); txt = files.get(DATA + "getters.txt", b"").decode("ascii"); L = txt.split("\r\n")
    if "-v" in sys.argv: print(rep); print(txt)
    by = lambda c, f: [g for g in got if g[:2] == (c, f)]
    looked_up = {m.groups()[::-1] for m in (re.match(r"\?(\w+)@QVICIF(\w+)@@", n) for n in by_name) if m and m.group(2) in G_SELF} - {("HUInfo", "AddEventCallback")}
    routes = {("CarStat", "RequestGetRouteInformationNum"), ("CarStat", "RequestGetRouteInformation")}
    asked_of = {g[:2] for g in got if g[1] != "Initialize"}
    check("every getter was called on a thread of the app's own, not on the screen's (the stand-ins refuse it otherwise): %d calls" % len(got), len(got) > 100 and len(threads) == 3)
    check("the first line says what it is", L[0].startswith("Dash Text 2.1.0 getters, 29.12.2026 14:05. Each line: class and name,") and txt.endswith("\r\n"))
    check("each of the six classes is opened once, before its getters: %s" % [g[0] for g in got if g[1] == "Initialize"], sorted(g[0] for g in got if g[1] == "Initialize") == sorted(G_SELF))
    check("all %d getters of the list are called, and nothing else of the library is even looked up" % len(G_ALL), len(G_ALL) == 71 and asked_of == (G_ALL if STICK else G_ALL - routes) and looked_up == G_ALL | {(c, f) for c in G_SELF for f in ("GetInstance", "Initialize")})
    check("none of those that send, delete or write is looked up, in no class", not [n for n in by_name if G_NEVER.search(n)] and not [n for n in by_name if "APS_" in n and not n.startswith(("?Get", "??0", "??1"))])
    check("every room written to was there, marked, with 256 bytes to spare: %d rooms" % roomy[0], roomy[0] == len([g for g in got if len(g) == 4 and (g[1] in G_WORDS or g[1] in ("GetProfileNameString", "GetAirQualityMeasureValue", "RequestGetRouteInformation") or any(g[1] in t.get(g[0], ()) for t in (G_BLOCKS, G_TEXTS)))]) and roomy[0] >= 89)
    want = []
    for g in got:
        if len(g) != 4: continue
        c, f, a, v = g; name = "%s::%s%s" % (c, f, "(%s)" % ",".join(str(x) for x in a) if a else "")
        if f in G_BLOCKS.get(c, ()) or f == "RequestGetRouteInformation": want.append("%s %d %s" % (name, len(v), v.hex()))
        elif f == "GetAirQualityMeasureValue": want.append(name + (" false count 0" if v is None else " true count 2 " + v.hex()))
        elif isinstance(v, int): want.append("%s int %d" % (name, v))
        else: want.append('%s text %d %s "%s"' % (name, len(v), v.hex(), "".join(chr(x) if 32 <= x < 127 else "." for x in v)))
    missing = [w for w in want if not [x for x in L if x == w or x.startswith(w + " (")]]
    check("a line for each call, with the very bytes the library gave: %d lines %s" % (len(want), missing[:2]), not missing and len(want) == len(set(want)))
    check("a block of zeros and an empty text of the car's configuration say why they are so", "CarConfiguration::GetTire 8 0000000000000000 (all zeros: the unit's store of the car's configuration was not made ready)" in L
          and 'CarSignal::GetVersionEcuSwString text 0  "" (empty: the unit fills it only when asked by a message, and this app sends none)' in L and "(all zeros" not in "".join(x for x in L if "GetCarType" in x))
    check("numbers of 16 bits are cut to them, a bool to its low byte", "HUInfo::RequestGetHardKeyTimerThreshold(1) int 2000" in L and ("CarSignal::GetAirQualityMeasureValue(2) true count 2 " + struct.pack("<4I", 1002, 31, 2002, 47).hex() in L) == STICK)
    check("the ones never called are named, with the reason: %d" % len([x for x in L if " not called by Getters: " in x]), len([x for x in L if " not called by Getters: it sends a message" in x]) == 15 and "CarStat::RequestDeleteRouteInformation not called by Getters: it deletes a stored route" in L
          and "CarConfiguration::RequestPrepareCarConfigData not called by Getters: it writes to the unit's shared memory" in L)
    if STICK: check("a stored route of the app's folder is read: its count, then its points", "CarStat::RequestGetRouteInformationNum(made-up) int 3" in L and [x for x in L if x.startswith("CarStat::RequestGetRouteInformation(made-up,0,2) 804 0300")] and "Stored routes: read, 804 bytes." in rep)
    else: check("no stored route: the two route getters are not called, and the file says why", not asked_of & routes and "Not called, as there is no stored route: 2." in rep and [x for x in L if x.startswith("CarStat::RequestGetRouteInformationNum not called: no stored route")] and "Stored routes: none." in rep)
    check("the screen: how many were read and left out: %s" % rep.splitlines()[2:3], ("%d getters read, in %d calls. 0 left out in this run." % (71 if STICK else 69, len(want))) in rep and "Not called by Getters: 15 that send a message, 1 that deletes a stored route, 1 that writes" in rep)
    check("the screen says of the car's own values only that they were read", "identification number: read, 17 bytes." in rep and "Names of driver profiles: 3 read." in rep and "send it to your own server only" in rep)
    own = [VIN.decode(), VIN.hex(), "Driver One", "Guest", "Zo\u00eb".encode().hex()]
    everywhere = "\n".join(log) + files.get(DATA + "view.log", b"").decode("latin-1") + "".join(str(v) for v in props.values()) + files.get(DATA + "diag.txt", b"").decode("latin-1")
    check("the identification number and the names are in the file", all(x in txt for x in own))
    check("and nowhere else: not on the screen, not in the log", not [x for x in own if x in everywhere] and not [f for f, d in files.items() if VIN in d and f not in (DATA + "getters.txt", "\\UH10\\dash-text-getters.txt")])
    check("the note of the call under way is gone, and no getter is on the list of those left out", DATA + "getter.try" not in files and DATA + "getters.skip" not in files and props["busy"] == 0)
    check("nothing was sent to the car and nothing into the network", not car and not net and not wall and not wall2 and not looked and "reqId" not in props)
    if STICK: check("the same on the stick", files.get("\\UH10\\dash-text-getters.txt") == files[DATA + "getters.txt"] and "and as dash-text-getters.txt on the USB stick" in rep)
    else: check("no stick: the screen says so", "No USB stick was in." in rep)
    n = len(got); tap(6); advance(1500); check("a Diagnose report after it has nothing of them", not [x for x in own if x in props["report"] + files[DATA + "diag.txt"].decode()] and len(got) == n)
elif STORY == "getters-skip":
    files[DATA + "getter.try"] = b"CarConfiguration::GetSeat"; lacks.add("RequestGetVolumeUnit@")
    tap(10); advance(3000); rep = props["report"]; L = files[DATA + "getters.txt"].decode().split("\r\n")
    check("a note left behind names the getter that ended the app: it goes on the list, and is not called", files.get(DATA + "getters.skip") == b"CarConfiguration::GetSeat\r\n" and DATA + "getter.try" not in files
          and not [g for g in got if g[1] == "GetSeat"] and not [n for n in by_name if "GetSeat@" in n])
    check("the file and the screen say so", "CarConfiguration::GetSeat was being called when the app ended the last time: it is left out from now on" in L and "CarConfiguration::GetSeat left out: ended the app in an earlier run" in L and "  GetSeat: ended the app in an earlier run" in rep)
    check("a getter this unit's library lacks is left out, and said: %s" % rep.splitlines()[2:3], "Locale::RequestGetVolumeUnit left out: not in this unit's library" in L and "67 getters read" in rep and "2 left out in this run." in rep and [g for g in got if g[1] == "RequestGetVolumeUnitString"])
    hangs[0] = ("PersonalSettings", "GetClimate"); got.clear(); tap(10); advance(3000)
    L = files[DATA + "getters.txt"].decode().split("\r\n")
    check("a getter that never comes back: the note names it, and what was read before it is in the file", files.get(DATA + "getter.try") == b"PersonalSettings::GetClimate" and props["busy"] == 1
          and [x for x in L if x.startswith("PersonalSettings::GetRestrictProfileStatus 4 ")] and not [x for x in L if "GetClimate" in x] and not [g for g in got if g[1] == "GetDoorLock"])
    hangs[0] = None; got.clear(); opened.clear(); boot(); advance(1500); tap(10); advance(3000); rep = props["report"]
    check("at the next start it is on the list as well, for good: %s" % files.get(DATA + "getters.skip"), files.get(DATA + "getters.skip") == b"CarConfiguration::GetSeat\r\nPersonalSettings::GetClimate\r\n" and DATA + "getter.try" not in files
          and not [g for g in got if g[1] in ("GetSeat", "GetClimate")] and [g for g in got if g[1] == "GetDoorLock"] and "66 getters read" in rep and "3 left out in this run." in rep)
    got.clear(); tap(10); advance(3000); check("and at every run after that", not [g for g in got if g[1] in ("GetSeat", "GetClimate")] and files[DATA + "getters.skip"].count(b"\r\n") == 2 and "66 getters read" in props["report"])
    files[DATA + "getter.try"] = b"Locale::Initialize"; got.clear(); opened.clear(); boot(); advance(1500); tap(10); advance(3000)
    L = files[DATA + "getters.txt"].decode().split("\r\n")
    check("a class whose opening ended the app is left out with all its getters", not [g for g in got if g[0] == "Locale"] and "Locale left out with its 19 getters: opening it ended the app in an earlier run" in L and "  Locale: opening it ended the app in an earlier run" in props["report"]
          and [g for g in got if g[0] == "CarStat"] == [("CarStat", "Initialize")])
    check("nothing was sent to the car and nothing into the network", not car and not net and not wall2 and not looked)

elif LOG:
    HELLO = '{"ok":true,"service":"ihu-log","api":1,"time":"2026-12-30T10:00:00.000Z","maxBytes":%d,"needsToken":%s,"database":true}'
    press = lambda what, t="": emit("net(int,QString)", what, t)
    asked_for = lambda: props.get("reqId", 0)
    quiet = lambda: not net and not wall2 and not looked and not qtnet and not stream and "reqId" not in props
    rules = lambda: [w for w in wall2 if w[0] not in ("open", "closed")]
    WANT = [("open",), (17, 53, DNS[0]), (17, 53, DNS[1]), (6, 443, AT[0]), (6, 443, AT[1])]

    def answer(status, body=""): emit("netDone(int,int,QString)", props["reqId"], status, body)

    def check_and_save(needs="false", most=4194304):
        press(1, "https://" + HOST); advance(1500); answer(200, HELLO % (most, needs)); advance(600); press(2); advance(400)

    def last_session():
        at = max(i for i, w in enumerate(wall2) if w[0] == "open")
        return [w[:1] if w[0] in ("open", "closed") else w for w in wall2[at:]], wall2[at][1], ([w[1] for w in wall2[at:] if w[0] == "closed"] or [None])[0]

    cfg = DATA + "log-server.bin"
    if STORY == "log-start":
        idf = files.get(DATA + "car-id.txt", b"").decode()
        check("at the start nothing of the network is touched: no lookup, no filter, no socket, no request", quiet() and len(threads) == 2)
        check("the car has a logging id of random numbers, kept in the app's folder: %s" % idf, re.fullmatch("car-[0-9a-f]{24}", idf) is not None and idf == "car-" + randoms[0].hex() and props["carId"] == idf and len(randoms) == 1)
        check("and nothing of the car went into it: the car was not asked a thing", not car and not listener and not cs)
        tap(6); advance(1500); tap(8); advance(800); tap(9); advance(800); tap(4); advance(1500); tap(5); advance(800)
        check("a report, a recording, the feed: still nothing for logging", not wall2 and not looked and not qtnet and not stream and "reqId" not in props)
        check("the report says that no address is saved", "log server: no address is saved, nothing is sent" in props["report"])
        press(7); press(8); press(5); press(2); advance(3000)
        check("without a saved address, Send now, Send reports and Save do nothing", not wall2 and not looked and cfg not in files and props["logHost"] == "" and props["logSend"] == 0)
        seed[0] = 99; boot(); advance(1500)
        check("the id is the same at the next start, and no new one is made", props["carId"] == idf and len(randoms) == 1)
        del files[DATA + "car-id.txt"]; boot(); advance(1500)
        check("another unit, with the same car values but other random numbers, has another id: %s" % props["carId"], props["carId"] != idf and props["carId"] == "car-" + randoms[1].hex())
        files[DATA + "car-id.txt"] = b"car-VIN1234567890ABCDEFGHIJK"; boot(); advance(1500)
        check("a file that is not an id of ours is not used", props["carId"] == "car-" + randoms[2].hex())
    elif STORY == "log-refuse":
        for t in ("http://" + HOST, "HTTP://" + HOST + "/", HOST, "ftp://" + HOST, "https://192.168.1.5", "https://10.1.2.3/", "https://198.18.48.17", "https://127.0.0.1", "https://" + HOST + ":8443",
                  "https://" + HOST + "/some/path", "https://" + HOST + "?x=1", "https://user@" + HOST, "https://localhost", "https://", "https://300.1.1.1", ""):
            press(1, t); advance(700)
            check("refused with no network call at all: %r: %s" % (t, props["logSteps"].strip()), quiet() and len(threads) == 2 and props["logSteps"].startswith("Refused:") and "Nothing was sent" in props["logSteps"])
        check("http:// is told apart", (press(1, "http://" + HOST), advance(300), "starts with http://" in props["logSteps"])[2])
        press(2); advance(500); check("and nothing can be saved", cfg not in files and props["logHost"] == "" and props["logFound"] == "")
        call(u32(u32(hu) + 8), hu, 3, 1); advance(400)
        press(1, "https://" + HOST); press(4, "token"); advance(2000); check("while the car drives no address and no token is taken", quiet() and props["drives"] == 1)
    elif STORY == "log-check":
        press(1, "  https://Logs.Example.ORG/ "); advance(1200)
        got, opened, closed = last_session()
        check("the filter is asked for a dynamic session with exactly these rules: %s" % got[1:], got == WANT and closed is None)
        check("UDP to port 53 of the unit's own DNS servers and nowhere else", [w for w in rules() if w[0] == 17] == [(17, 53, d) for d in DNS])
        check("TCP to port 443 of the addresses the name led to and nowhere else", [w for w in rules() if w[0] == 6] == [(6, 443, a) for a in AT])
        check("the name was looked up once, in small letters, when the way to the DNS servers was open: %s" % looked, len(looked) == 1 and looked[0][0] == HOST and looked[0][2] and looked[0][3])
        check("one test call, to port 443 of the first address, after its rule: %s" % [c for c in net if c[0] == "connect"], [c for c in net if c[0] == "connect"] == [("connect", bytes([2, 0, 1, 0xBB, 203, 0, 113, 7]))] and "port 443 connected" in props["logSteps"])
        check("Qt: no proxy, and the package's list of authorities, before the request: %s" % qtnet, qtnet == [("no proxy for the app", 1), ("no proxy for the screen",), ("authorities", 137)] or (len(qtnet) == 3 and qtnet[2][0] == "authorities" and qtnet[2][1] > 100))
        check("the host is registered with the unit as https://name:443/, on the screen's thread: %s" % stream, [x[:2] if x[0] == "host" else x[:1] for x in stream] == [("listens",), ("host", "https://%s:443/" % HOST), ("start",)])
        check("then the screen is to ask the server who it is: %s" % props.get("reqUrl"), asked_for() == 1 and props["reqUrl"] == "https://%s/api/v1/hello" % HOST and props["reqPost"] == 0 and props["reqBody"] == "" and props["reqToken"] == "" and props["logBusy"] == 1)
        press(2); advance(300); check("Save does nothing before the server has answered", cfg not in files and props["logHost"] == "")
        answer(200, HELLO % (4194304, "false")); advance(500)
        got, opened, closed = last_session()
        check("after the answer the session is closed, %d ms after it was opened, and the registration given back: %s" % (closed - opened, stream[3:]), got[-1] == ("closed",) and closed - opened < 3000 and [x[0] for x in stream[3:]] == ["stop", "deaf"] and props["logBusy"] == 0)
        check("the page says each step: %s" % props["logSteps"].count("\n"), all(x in props["logSteps"] for x in ("Filter: outgoing UDP to port 53 of the unit's DNS server 198.18.48.17 only: in force", "Lookup: logs.example.org is at 203.0.113.7.", "Filter: outgoing TCP to port 443 of 203.0.113.8 only: in force",
              "Test call: TCP to 203.0.113.7 port 443 connected", "Proxy: switched off", "Certificates: 137 current authorities", "Registration with the unit: granted", "Answer: HTTP 200", "It is a log server (ihu-log, api 1). It takes up to 4096 kB", "Filter: the exception is closed again, as the request is over")))
        check("and the log has them too", in_log("[log] Lookup: logs.example.org is at 203.0.113.7.") and in_log("[log] Filter: the exception is closed again"))
        check("not saved yet: Save is offered for the name that answered", cfg not in files and props["logFound"] == HOST and props["logHost"] == "")
        press(2); advance(400)
        check("Save: the address is in the app's folder, with the time it was checked: %s" % props["logChecked"], cfg in files and props["logHost"] == HOST and props["logChecked"] == "29.12.2026 14:05" and props["logFound"] == "" and props["logSend"] == 0)
        n = len(wall2), len(looked), len(net)
        boot(); advance(2000)
        check("at the next start it is still there, and the network is left alone", props["logHost"] == HOST and (len(wall2), len(looked), len(net)) == n and "reqId" not in props)
        tap(6); advance(1500); check("the report names the server and no more of the address", "log server: an address is saved (%s), \"Send reports\" is off; last: nothing sent yet" % HOST in props["report"] and "https://" not in props["report"])
        grant[0] = False; press(1, "https://%s:443" % HOST); advance(1500)
        check("no answer to the registration: after two seconds the request is made all the same", "reqId" not in props); advance(1500)
        check("so it is: %s" % props["logSteps"].splitlines()[-2:], props.get("reqId") == 1 and "Registration with the unit: no answer in 2 seconds" in props["logSteps"])
        press(3); advance(300); press(10); answer(200, HELLO % (4194304, "false")); advance(500); found = props["logFound"]; press(2); advance(300)
        check("an address that was typed at after the Check is not saved by it", found == "" and cfg not in files and "typed at since" in props["logSteps"])
        press(1, "https://" + HOST); advance(3500); answer(200, HELLO % (4194304, "false")); advance(500); press(2); advance(300); check("checked once more, it is", cfg in files)
        press(3); advance(400)
        check("Forget: the file is gone, and so is the address", cfg not in files and props["logHost"] == "" and props["logChecked"] == "")
        check("every session was closed, and no rule was ever asked for but those five kinds", wall2[-1][0] == "closed" and len([w for w in wall2 if w[0] == "open"]) == len([w for w in wall2 if w[0] == "closed"]) == 3 and set(rules()) == set(WANT[1:]))
    elif STORY == "log-bad":
        for status, body, why in ((200, '{"ok":true,"service":"other","api":1}', "another service"), (200, '{"ok":true,"service":"ihu-log","api":2}', "another version"), (200, '{"ok":false,"service":"ihu-log","api":1}', "not ok"),
                                  (200, "<html>hello</html>", "a web page"), (404, '{"ok":false,"error":"not found"}', "404"), (0, "", "no answer, as when the certificate is not taken"), (-1, "", "the screen gave up")):
            press(1, "https://" + HOST); advance(1500); n = asked_for(); answer(status, body); advance(500)
            got, opened, closed = last_session()
            check("%s: not to be saved, and the session is closed after the failure" % why, props["logFound"] == "" and got == WANT + [("closed",)] and closed - opened < 3000 and stream[-1] == ("deaf",) and props["logBusy"] == 0)
            press(2); advance(300); check("  Save does nothing", cfg not in files and props["logHost"] == "")
        check("the page says what it was", "Answer: none within 20 seconds" in props["logSteps"])
        k = len(wall2); lookup_fails[0] = 1; press(1, "https://" + HOST); advance(1500)
        got, opened, closed = last_session()
        check("a name that is not found: no rule for port 443, no request, and the session is closed: %s" % got, got == WANT[:3] + [("closed",)] and asked_for() == n and "was not found (Windows error 11001)" in props["logSteps"] and props["logBusy"] == 0)
        lookup_fails[0] = 0; AT[:] = ["192.168.55.6", "198.18.34.1"]; press(1, "https://" + HOST); advance(1500)
        got, opened, closed = last_session()
        check("a name that leads into the car or a private network is not followed: %s" % got, got == WANT[:3] + [("closed",)] and asked_for() == n and "is left out" in props["logSteps"])
        check("no call was ever made to such an address", not [c for c in net if c[0] == "connect" and c[1][2:4] == b"\x01\xbb" and c[1][4:] != bytes([203, 0, 113, 7])] and not [c for c in net if c[0] == "connect" and c[1][2:4] not in (b"\x01\xbb", b"\x22\x3d")])
    elif STORY == "log-timeout":
        press(1, "https://" + HOST); advance(1500); n = asked_for()
        advance(27000); got, opened, closed = last_session(); check("no answer: after 28 seconds the session is still open", closed is None and n == 1)
        advance(3000); got, opened, closed = last_session()
        check("after 30 seconds it is closed, answer or none: %s ms" % (closed and closed - opened), got == WANT + [("closed",)] and 30000 <= closed - opened <= 30200)
        check("the page says so, and the registration is given back", "Filter: the exception is closed again, as 30 seconds are over" in props["logSteps"] and "No answer within 30 seconds" in props["logSteps"] and stream[-1] == ("deaf",) and props["logBusy"] == 0)
        answer(200, HELLO % (4194304, "false")); advance(500); press(2); advance(300)
        check("an answer that comes after that counts for nothing", props["logFound"] == "" and cfg not in files)
        lookup_takes[0] = 45000; press(1, "https://" + HOST); advance(29000)
        got, opened, closed = last_session(); check("a lookup that hangs: the session is open for 30 seconds and no longer", closed is None)
        advance(2000); got, opened, closed = last_session(); check("  closed while it still hangs: %s" % got, got == WANT[:3] + [("closed",)] and 30000 <= closed - opened <= 30200)
        advance(20000); got, opened, closed = last_session()
        check("  and when the lookup ends at last, no rule is added and no request made", got == WANT[:3] + [("closed",)] and asked_for() == 1 and props["logBusy"] == 0 and not [w for w in wall2 if w[0] == "closed"][2:])
        lookup_takes[0] = 0; press(1, "https://" + HOST); advance(1500); answer(200, HELLO % (4194304, "false")); advance(500)
        check("after all that a Check works as before", props["logFound"] == HOST and last_session()[0] == WANT + [("closed",)])
    elif STORY == "log-upload":
        check_and_save(needs="true")
        check("the server wants a token: the page knows", props["logHost"] == HOST and props["logNeeds"] == 1 and props["logToken"] == 0 and "This server wants a token" in props["logSteps"])
        press(4, "s3cret-Token"); advance(300); check("the token is kept in the app's folder", props["logToken"] == 1 and b"s\0003\0c\0r\0e\0t\0-\0T\0o\0k\0e\0n" in files[cfg])
        press(7); advance(1500); check("Send now without a report: nothing is sent, and the page says why", asked_for() == 1 and "no Diagnose report yet" in props["logSteps"] and "nothing to send yet" in props["logLast"] and len(looked) == 1)
        tap(6); advance(1500); tap(7); advance(1500)
        check("the registry is on the stick (and holds what must not be sent)", b"HKEY_LOCAL_MACHINE" in files["\\UH10\\dash-text-registry.txt"])
        check("Send reports is off: a report that is made is not sent", asked_for() == 1 and len(looked) == 1)
        reads.clear(); k = len(wall2); press(7); advance(1500)
        got, opened, closed = last_session(); body = props["reqBody"]; j = json.loads(body)
        if "-v" in sys.argv: print(body)
        check("Send now: the same narrow session as for a Check: %s" % got, got == WANT and len(wall2) == k + 5)
        check("the report goes to /api/v1/reports as a POST, with the token: %s %s %s %r" % (asked_for(), props["reqPost"], props["reqUrl"], props["reqToken"]), asked_for() == 3 and props["reqPost"] == 1 and props["reqUrl"] == "https://%s/api/v1/reports" % HOST and props["reqToken"] == "s3cret-Token")
        check("the envelope: carId, type, app, createdAt, seq, data: %s" % sorted(j), sorted(j) == ["app", "carId", "createdAt", "data", "seq", "type"] and j["carId"] == props["carId"] and j["type"] == "diag" and j["app"] == {"name": "Dash Text", "version": "2.1.0"}
              and j["createdAt"] == "2026-12-29T14:05:09" and j["seq"] == 1 and sorted(j["data"]) == ["text"])
        check("the text is the Diagnose report as it is in the app's folder, and nothing else", j["data"]["text"].encode() == files[DATA + "diag.txt"] and j["data"]["text"].startswith("Dash Text 2.1.0, report of"))
        check("only these files were read for it: %s" % sorted(set(x.split("\\")[-1] for x in reads)), set(reads) <= {DATA + "diag.txt", DATA + "log-seq.bin", APP + "cacert.pem"} and DATA + "diag.txt" in reads)
        check("nothing of the registry is in it", "HKEY_CURRENT_USER" not in body and "dword" not in body and "Colour" not in body and not [x for x in reads if "registry" in x])
        answer(201, '{"ok":true,"id":"6771"}'); advance(500)
        check("taken: the page says so, with the time, and the session is closed: %s" % props["logLast"], props["logLast"] == "29.12.2026 14:05  Diagnose report: sent" and last_session()[0][-1] == ("closed",) and props["logBusy"] == 0)
        check("its file is taken out of the app's folder, so that it is not sent twice; the stick's copy stays", DATA + "diag.txt" not in files and files.get("\\UH10\\dash-text-diag.txt", b"").startswith(b"Dash Text 2.1.0, report of") and "is taken away, so that it is not sent twice" in props["logSteps"])
        n = asked_for(); press(7); advance(1500)
        check("a second tap sends nothing, and says that the last one was sent already: %s" % props["logLast"], asked_for() == n and "was sent already" in props["logSteps"] and "nothing to send: the last one was sent already" in props["logLast"] and "yet" not in props["logLast"])
        tap(6); advance(1500); kept = files[DATA + "diag.txt"]
        press(7); advance(1500); j = json.loads(props["reqBody"]); answer(401, '{"ok":false,"error":"this server wants a token from the car"}'); advance(500)
        check("a report the server did not take stays in the app's folder", files.get(DATA + "diag.txt") == kept and "taken away" not in props["logSteps"])
        for status in (0, -1, 500): press(7); advance(1500); answer(status, '{"ok":true}'); advance(500); check("  so after status %d" % status, files.get(DATA + "diag.txt") == kept)
        press(7); advance(1500); advance(40000); tap(6); advance(1500); newer = files[DATA + "diag.txt"]; answer(201, '{"ok":true,"id":"6775"}'); advance(500)
        check("no answer within 30 seconds, and one that comes late: nothing is taken away", newer != kept and files.get(DATA + "diag.txt") == newer)
        press(7); advance(1500); sent = json.loads(props["reqBody"])["data"]["text"].encode(); tap(6); advance(1500); newer = files[DATA + "diag.txt"]; answer(201, '{"ok":true,"id":"6776"}'); advance(500)
        check("a report made while the one before it was on its way is not the one that was sent: it stays", sent != newer and files.get(DATA + "diag.txt") == newer and "A newer one was made meanwhile" in props["logSteps"] and props["logLast"].endswith("Diagnose report: sent"))
        check("the next one has the next number", j["seq"] == 2)
        n = asked_for(); advance(120000); check("nothing is sent again by itself", asked_for() == n and wall2[-1][0] == "closed")
        press(5); advance(300); tap(6); advance(2500); j = json.loads(props["reqBody"])
        check("Send reports on: a report is sent once when it is made", props["logSend"] == 1 and asked_for() == n + 1 and j["type"] == "diag" and j["seq"] == 8 and 'last: 29.12.2026 14:05  Diagnose report: sent' in j["data"]["text"] and struct.unpack("<I", files[DATA + "log-seq.bin"])[0] == 8)
        answer(200, '{"ok":true,"id":"6771","repeated":true}'); advance(500); check("  %s; that file is taken away as well" % props["logLast"], "had it already" in props["logLast"] and DATA + "diag.txt" not in files)
        n = asked_for(); advance(90000); check("  and not a second time", asked_for() == n)
        reads.clear(); tap(8); advance(1200); sig_more[4] = 2; call(u32(u32(cs) + 4 * 1), cs, 0, 0); advance(600); press(8); advance(1000)
        check("while the car is listened to nothing of it is sent: %s" % props["logSteps"].strip(), asked_for() == n and "stop the recording" in props["logSteps"])
        tap(9); advance(2500); j = json.loads(props["reqBody"])
        check("a recording that ends is sent once, as type signals", asked_for() == n + 1 and j["type"] == "signals" and j["data"]["text"].encode() == files[DATA + "signals.txt"] and " more 0000000002" in j["data"]["text"])
        check("for that the app read its own folder's copy, not the stick: %s" % sorted(set(reads)), not [x for x in reads if not x.startswith(DATA) and x != APP + "cacert.pem"])
        answer(201, '{"ok":true,"id":"1"}'); advance(500)
        check("the recording's file is taken away after it was sent, the stick's copy stays, and Send now says so", DATA + "signals.txt" not in files and b" more 0000000002" in files["\\UH10\\dash-text-signals.txt"]
              and (press(8), advance(1500), "The last Signals recording was sent already" in props["logSteps"])[2])
        press(6); advance(300); tap(6); advance(2500); check("Send reports off again: nothing more goes by itself", props["logSend"] == 0 and asked_for() == n + 1)
        check_and_save(most=2048); press(4, "t"); advance(200)
        files[DATA + "diag.txt"] = ("caf\u00e9 \"quoted\" \\ tab\t" + "".join("line %d of a long report\r\n" % i for i in range(400)) + "the end").encode()
        press(7); advance(1500); body = props["reqBody"]; j = json.loads(body); t = j["data"]["text"]
        check("a report too long for the server is cut, and says so: %d bytes for 2048" % len(body.encode()), len(body.encode()) <= 2048 and j["data"].get("cut") is True and "[... cut here by Dash Text:" in t
              and t.startswith("caf\u00e9 \"quoted\" \\ tab\tline 0 of") and t.endswith("line 399 of a long report\r\nthe end") and len(t) > 1200)
        answer(413); advance(500); check("  %s" % props["logLast"], "too large" in props["logLast"])
        press(7); advance(1500); answer(201, '{"ok":true,"id":"9"}'); advance(500)
        check("a report that could only go cut stays in the app's folder, though the server took it", len(files.get(DATA + "diag.txt", b"")) > 9000 and "too long to go whole" in props["logSteps"])
        check("in all of it: no rule but for the DNS servers and the server's addresses, every session closed", set(rules()) == set(WANT[1:]) and wall2[-1][0] == "closed" and len([w for w in wall2 if w[0] == "open"]) == len([w for w in wall2 if w[0] == "closed"]))
        check("and the only calls to port 443 were the test calls to the server (the others are the Diagnose report's, to port 8765)", not [c for c in net if c[0] == "connect" and c[1][2:4] == b"\x01\xbb" and c[1][4:] != bytes([203, 0, 113, 7])] and not [c for c in net if c[0] == "connect" and c[1][2:4] not in (b"\x01\xbb", b"\x22\x3d")])
    elif STORY == "log-getters":
        check_and_save()
        press(9); advance(1500); check("Send now without a Getters report: nothing is sent, and the page says why", asked_for() == 1 and "no Getters report yet" in props["logSteps"] and "Getters report: nothing to send yet" in props["logLast"])
        tap(10); advance(3000); check("Send reports is off: a Getters report that is made is not sent", asked_for() == 1 and DATA + "getters.txt" in files and len(looked) == 1)
        reads.clear(); n = asked_for(); press(9); advance(1500); body = props["reqBody"]; j = json.loads(body)
        check("Send now: the same narrow session, and a POST to /api/v1/reports", last_session()[0] == WANT and asked_for() > n and props["reqPost"] == 1 and props["reqUrl"] == "https://%s/api/v1/reports" % HOST)
        check("the envelope has type getters and the app's version: %s" % j["app"], sorted(j) == ["app", "carId", "createdAt", "data", "seq", "type"] and j["type"] == "getters" and j["app"] == {"name": "Dash Text", "version": "2.1.0"} and j["carId"] == props["carId"] and sorted(j["data"]) == ["text"])
        check("the text is getters.txt as it is in the app's folder, and nothing else", j["data"]["text"].encode() == files[DATA + "getters.txt"] and j["data"]["text"].startswith("Dash Text 2.1.0 getters, ") and VIN.decode() in j["data"]["text"])
        check("only these files were read for it: %s" % sorted(set(x.split("\\")[-1] for x in reads)), set(reads) <= {DATA + "getters.txt", DATA + "log-seq.bin", APP + "cacert.pem"} and DATA + "getters.txt" in reads)
        answer(201, '{"ok":true,"id":"6772"}'); advance(500)
        check("taken: the page says so, and the session is closed: %s" % props["logLast"], props["logLast"] == "29.12.2026 14:05  Getters report: sent" and last_session()[0][-1] == ("closed",) and props["logBusy"] == 0)
        check("its file is taken out of the app's folder; a second tap says that it was sent already", DATA + "getters.txt" not in files and (press(9), advance(1500), "The last Getters report was sent already" in props["logSteps"])[2])
        check("the identification number is in what was sent and nowhere on the page or in the log", not [x for x in (VIN.decode(), "Driver One") if x in "\n".join(log) + props["logSteps"] + props["logLast"] + props["report"]])
        n = asked_for(); advance(60000); check("nothing is sent again by itself", asked_for() == n)
        press(5); advance(300); tap(10); advance(4000); j = json.loads(props["reqBody"])
        check("Send reports on: a Getters report is sent once when it is made", asked_for() > n and j["type"] == "getters" and j["seq"] == 2 and j["data"]["text"].startswith("Dash Text 2.1.0 getters, ") and VIN.decode() in j["data"]["text"])
        answer(201, '{"ok":true,"id":"6773"}'); advance(500); n = asked_for(); advance(90000); check("  and not a second time", asked_for() == n and wall2[-1][0] == "closed")
        tap(6); advance(3000); j = json.loads(props["reqBody"]); check("a Diagnose report goes as before, as type diag, without any of it", asked_for() == n + 1 and j["type"] == "diag" and VIN.decode() not in props["reqBody"])
        answer(201, '{"ok":true,"id":"6774"}'); advance(500)
        check("in all of it: no rule but for the DNS servers and the server's addresses, every session closed", set(rules()) == set(WANT[1:]) and wall2[-1][0] == "closed" and len([w for w in wall2 if w[0] == "open"]) == len([w for w in wall2 if w[0] == "closed"]))
    elif STORY == "log-bare":
        idf = props["carId"]
        check("no random numbers from Windows: an id is made from the clocks all the same: %s" % idf, re.fullmatch("car-[0-9a-f]{24}", idf) is not None and not randoms and len(set(idf[4:])) > 4 and not car)
        press(1, "https://" + HOST); advance(1500)
        check("a unit without the filter's calls, the registration or Qt's certificates: said, and the request is made without them", not wall2 and not stream and not qtnet and asked_for() == 1 and all(x in props["logSteps"] for x in (
              "Filter: this unit has no way to ask for an exception", "Lookup: logs.example.org is at 203.0.113.7", "turned back, Windows error 10013", "Proxy: this unit's Qt has no call", "Certificates: this unit's Qt has no call", "Registration with the unit: this unit has no such call")))
        answer(0); advance(500); check("and it ends as any failure does", props["logBusy"] == 0 and props["logFound"] == "")

other = [w for w in written if not w.lower().startswith(DATA.lower()[:-1]) and not (STICK and w in ("\\UH10\\dash-text-diag.txt", "\\UH10\\dash-text-registry.txt", "\\UH10\\dash-text-signals.txt", "\\UH10\\dash-text-getters.txt"))]
check("written to: its own folder only %s" % (other[:3] or ""), not other)
check("no call without a stand-in %s" % (sorted(unknown) or ""), not unknown)
if "-v" in sys.argv: print("\n".join(log)); print(car)
sys.exit("FAILED: %s" % fails if fails else 0)
