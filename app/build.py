#!/usr/bin/env python3
"""Build Dash Text.

  python build.py package    build/pkg: the app folder as it sits on the unit, ready for the Homebrew store's repo-tool.py

Needs Python 3.9 or later and `pip install ziglang certifi`."""
import glob
import json
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "ihu"))
import manifest  # noqa: E402
import toolchain  # noqa: E402

SDK, OUT, SRC = (os.path.normpath(os.path.join(HERE, *p)) for p in (("..", "sdk"), ("build",), ("src",)))
CONF = manifest.read_conf(os.path.join(HERE, "app.conf"))
SUMMARY = "Your own four lines of text on the driver display, typed in the car or fed live from a phone or laptop on the car's Wi-Fi. With a diagnostics report, the car's raw signals, and reports to your own log server."


def program():
    out = os.path.join(OUT, "ihu")
    shutil.rmtree(out, ignore_errors=True)                 # always all of it: an old object must not stay
    os.makedirs(out)
    tc = toolchain.Ihu(SDK, out)
    tc.imports("coredll", [os.path.join(SDK, "spec", "coredll.spec"), os.path.join(HERE, "ihu", "coredll_more.spec")])
    tc.cxx_imports("qt", os.path.join(SRC, "qt.imports"))
    flags = ["-ffile-prefix-map=%s=." % HERE, "-Wall", '-DAPP_NAME=L"%s"' % CONF["ApplicationName"], '-DAPP_VERSION=L"%s"' % CONF["VersionName"]]
    objs = []
    for f in ("main.cpp", "shell.cpp", "dim.c", "feed.c", "diag.c", "log.c"):
        objs.append(os.path.join(out, os.path.splitext(f)[0] + ".o"))
        cc = tc.cxx + tc.cflags + tc.cxxflags if f.endswith(".cpp") else tc.cc + tc.cflags
        subprocess.check_call(cc + flags + ["-c", "-o", objs[-1], os.path.join(SRC, f)])
    return tc.link(CONF["ViewProcess"], objs, ["coredll", "qt"])   # stops when the program would not run on an IHU 3.0 either


def authorities():
    """Mozilla's current list of certificate authorities, as the certifi package has it (MPL 2.0: licenses/cacert-MPL-2.0.txt).
    The unit's own list is from 2013; the app adds this one before its first https request (src/log.c)."""
    try:
        import certifi
    except ImportError:
        try:
            from pip._vendor import certifi           # the copy pip carries
        except ImportError:
            sys.exit("the list of certificate authorities is missing: pip install certifi")
    pem = open(certifi.where(), "rb").read()
    if pem.count(b"-----BEGIN CERTIFICATE-----") < 100:
        sys.exit("%s does not look like a list of certificate authorities" % certifi.where())
    return pem, getattr(certifi, "__version__", "?")


def package():
    exe = program()
    pkg = os.path.join(OUT, "pkg")
    shutil.rmtree(pkg, ignore_errors=True)
    shutil.copytree(os.path.join(HERE, "qml"), os.path.join(pkg, "qml"))
    for f in glob.glob(os.path.join(HERE, "assets", "*.png")) + [exe]:
        shutil.copy(f, pkg)
    os.makedirs(os.path.join(pkg, "licenses"))
    shutil.copy(os.path.join(HERE, "..", "LICENSE"), os.path.join(pkg, "licenses", "dash-text.txt"))
    shutil.copy(os.path.join(SDK, "LICENSE"), os.path.join(pkg, "licenses", "openihu.txt"))
    shutil.copy(os.path.join(HERE, "licenses", "display-sample.txt"), os.path.join(pkg, "licenses"))
    shutil.copy(os.path.join(HERE, "licenses", "cacert-MPL-2.0.txt"), os.path.join(pkg, "licenses"))
    pem, of = authorities()
    open(os.path.join(pkg, "cacert.pem"), "wb").write(pem)
    print("  cacert.pem: %d certificate authorities, certifi %s" % (pem.count(b"-----BEGIN CERTIFICATE-----"), of))
    manifest.write_manifest(CONF, os.path.join(pkg, "ManifestFile.ini"))
    json.dump({"version": CONF["VersionName"], "summary": SUMMARY, "author": "zdmano", "ihu": ["3.1", "3.2"]},
              open(os.path.join(pkg, "store.json"), "w"), indent=1)
    print("package folder", pkg)
    return pkg


if __name__ == "__main__":
    if sys.argv[1:] == ["package"]: package()
    else: sys.exit(__doc__)
