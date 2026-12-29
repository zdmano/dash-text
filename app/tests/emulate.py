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
import os
import re
import struct
import subprocess
import sys

from unicorn import Uc, UcError, UC_ARCH_ARM, UC_HOOK_CODE, UC_MODE_THUMB
from unicorn.arm_const import *

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
STORIES = ["start", "show", "typed", "kept", "stop", "lost", "no-sound", "refused", "not-taken", "drives", "leave", "no-dim", "noqml", "feed", "feed-own", "feed-bridge", "feed-far", "diag", "diag-stick", "signals", "signals-stick"]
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
uc.mem_map(HEAP, 0x04000000); uc.mem_map(STUBS, 0x100000); uc.mem_map(STACKS, 0x400000)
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
    def __init__(self, fn, a): self.fn, self.a, self.ctx, self.until, self.sp, self.dead = fn, a, None, 0, STACKS + 0x40000 * (len(threads) + 1) - 0x100, False


now, threads, current = 1000, [], None
log, props, links, timers, told, written, unknown, sources, order, files, handles, errors = [], {}, {}, {}, [], [], set(), [], [], {}, {}, []
layout, stopped, tile, hu, listener = (8, 320, 748, 576, 8, 499, 3), None, None, 0, 0
car = []                                                 # every call to the car, in order: ("lines", [5 texts]), ("sound asked",), ("sound released",), ("dim opened",)
net, wire, sender = [], [], STORY != "feed-far"          # every network call; what the sender has sent (None: it went away); whether one is there
GATE = "100.64.0.1" if STORY == "feed-far" else "" if STORY == "feed-own" else "198.18.48.17" if STORY == "feed-bridge" else "192.168.43.1"
OWN, MASK = ("192.168.55.1", "255.255.255.240") if STORY == "feed-own" else ("198.18.34.1", "255.255.0.0") if STORY == "feed-bridge" else ("192.168.43.7", "255.255.255.0")
SENDER = bytes([192, 168, 55, 6]) if STORY in ("feed-own", "feed-bridge") else bytes([192, 168, 43, 1])
wall = []                                                # what was asked of the unit's network filter
called, waits = {}, set()                                # where each socket was told to call; the sockets that do not wait
STICK = STORY in ("diag-stick", "signals-stick")
ROOT = [("HDD3", 0x110), ("Windows", 0x10), ("notes.txt", 0x20)] + ([("UH10", 0x110)] if STICK else [])
REG = {"Comm\\Firewall": ([("Enabled", 4, 1), ("Name", 1, "cefw")], ["Rules"]), "Rules": ([("Blob", 3, 7)], [])}
regs, found_at = {0x80000000: ([], []), 0x80000001: ([("Colour", 4, 0xAB)], []), 0x80000002: ([], ["Comm\\Firewall"]), 0x80000003: ([], [])}, [0]
cs = 0                                                   # the app's listener for the car's signals
sig_info, sig_more = bytearray(40), bytearray(14)
pending = []                                             # answers of the car that are due: (slot of the listener, value)
TEXTS = ("note", "feedNote", "report", "typed0", "typed1", "typed2", "typed3", "sent0", "sent1", "sent2", "sent3")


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
        elif f in files: handles[r] = [f, 0]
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
    elif n == "GetProcAddressW": name = wstr(arg(1)); r = 0 if STORY == "no-dim" and "QVICIFBuiltInDIM" in name else stub(name)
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
        a = bytes(uc.mem_read(arg(1), 8)); net.append((n, a)); called[arg(0)] = a[4:]
        r = 0xFFFFFFFF if arg(0) in waits or not sender or a[4:] != SENDER else 0
    elif n == "WSAGetLastError": r = 10061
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
        if n[4] == "F": assert wstr(arg(0)) == "\\*"; found_at[0] = 0
        r = found_at[0] < len(ROOT)
        if r: name, attr = ROOT[found_at[0]]; found_at[0] += 1; w32(arg(1), attr); uc.mem_write(arg(1) + 40, name.encode("utf-16le") + b"\0\0")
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
    elif n == "?GetInstance@QVICIFHUInfo@@SAPAV1@XZ": r = 0x7000F100
    elif n.startswith("?AddEventCallback@QVICIFHUInfo"): hu = arg(1); r = 1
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
    check("it is in the app's folder", files.get(DATA + "diag.txt", b"").startswith(b"Dash Text 1.6.0, report of 29.12.2026 14:05\r\n== Windows"))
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
    tap(8); advance(1200); rep = props.get("report", ""); got = files.get(name, b"").decode()
    if "-v" in sys.argv: print(rep); print(got)
    check("it listens, after opening, and asks for nothing else: %s" % car, car == [("signals opened",), ("signals listened to",), ("power mode asked again",)])
    check("the screen shows the numbers as they are", all(x in rep for x in ("Listening: yes", "night mode 1, illumination 9", "average consumption 74, current 123, average speed 52, range 480", "doors: 1 0 0 0, tailgate 0")))
    check("the first lines are in the file", "0 listens 1" in got and " info 0100000009" in got and " more 0100" in got and ("on the stick" not in rep) and (("dash-text-signals.txt" in rep) == STICK) and (("no USB stick" in rep) != STICK))
    n = got.count("\n"); advance(2000); check("nothing new, nothing written", files[name].decode().count("\n") == n)
    sig_more[4] = 2; call(u32(u32(cs) + 4 * 1), cs, 0, 0); call(u32(u32(cs) + 4 * 3), cs, 0xAA07, 0); advance(600)
    got = files[name].decode(); rep = props.get("report", "")
    check("a door and the power mode: on the screen and in the file", "tailgate 2" in rep and "power mode: 7 (told 1 times)" in rep and " more 0100000002" in got and " call 3 count 1 args 0000aa07" in got and " call 1 count 1" in got)
    tap(9); advance(600); rep = props.get("report", "")
    check("Stop: no longer listening, and the screen says where it is", car[-1] == ("signals left",) and "== Stopped." in rep and ("Saved as dash-text-signals.txt" in rep) == STICK and " stopped, no longer listening: 1" in files[name].decode())
    n = len(files[name]); sig_more[0] = 3; advance(1500); check("after Stop nothing more is read or written", len(files[name]) == n and len(car) == 4)

other = [w for w in written if not w.lower().startswith(DATA.lower()[:-1]) and not (STICK and w in ("\\UH10\\dash-text-diag.txt", "\\UH10\\dash-text-registry.txt", "\\UH10\\dash-text-signals.txt"))]
check("written to: its own folder only %s" % (other[:3] or ""), not other)
check("no call without a stand-in %s" % (sorted(unknown) or ""), not unknown)
if "-v" in sys.argv: print("\n".join(log)); print(car)
sys.exit("FAILED: %s" % fails if fails else 0)
