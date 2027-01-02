#!/usr/bin/env python3
"""Installs Dead to Rights Retribution Recompiled for somebody who comes from version 0.2.1.

Version 0.2.1 updates itself by checking out the newest release's source and running its
tools/build.py. Since 0.3.0 there is nothing to build that way: this downloads the release's
DTRSetup.exe and lets it install where 0.2.1's Setup looks for the result,
build\\runtime (build-tu1\\runtime with Title Update #1):

  * the disc's files come from game\\extracted, as hard links: no second copy on the drive
  * saves, achievements, DLC, the title update and settings come along
  * version 0.2.1 stays as it is in old-0.2.1 (old-0.2.1-tu1), for the launcher's
    "Go back to version 0.2.1"

Nothing of 0.2.1 is touched before the new version is whole.

    python tools/build.py [--iso <disc image or extracted disc>] [--title-update [FILE]]

To build the programs themselves, see build.bat.

On Linux without Windows' Setup this version hasn't been tried: there the source goes back to
0.2.1, which builds itself as before.
"""
import argparse
import hashlib
import os
import re
import shutil
import struct
import subprocess
import sys
import time
import urllib.request

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
RELEASES = "https://github.com/zonehammer/DeadToRightsR-Recomp/releases/download"
OLD = "0.2.1"
XEXP_SHA1 = "bd587ff097abbde6300d187d7d35acbb95f6f127"   # Title Update #1's default.xexp


def step(msg):
    print(f"\n==> {msg}", flush=True)


def version():
    with open(os.path.join(REPO, "src", "dtr", "version.h"), encoding="utf-8") as f:
        return re.search(r'DTR_VERSION_SHOWN\s+"([0-9.]+)"', f.read()).group(1)


def old_version(args):
    """Linux: 0.2.1's own source builds and runs as it did."""
    step(f"Version {OLD} is the newest one for Linux")
    if subprocess.run(["git", "-C", REPO, "checkout", "--force", f"v{OLD}"]).returncode:
        sys.exit(f"\nCouldn't switch to version {OLD}.")
    os.execv(sys.executable, [sys.executable, "-u", os.path.join(REPO, "tools", "build.py")] + args)


def get_setup(folder):
    """This version's Setup. $DTR_SETUP_EXE: one that is on this PC already (tests)."""
    local = os.environ.get("DTR_SETUP_EXE")
    if local:
        return local
    url = f"{RELEASES}/v{version()}/DTRSetup.exe"
    to = os.path.join(folder, "DTRSetup-new.exe")
    step(f"Downloading version {version()}")
    print(f"   {url}", flush=True)
    try:
        with urllib.request.urlopen(urllib.request.Request(url, headers={"User-Agent": "build.py"}), timeout=60) as r, \
                open(to, "wb") as f:
            total, done, shown = int(r.headers.get("Content-Length") or 0), 0, -1
            while piece := r.read(1 << 20):
                f.write(piece)
                done += len(piece)
                if total and done * 100 // total != shown:
                    shown = done * 100 // total
                    print(f"{shown}%", flush=True)
        if total and done != total:
            raise OSError("the download stopped early")
        with open(to, "rb") as f:
            if f.read(2) != b"MZ":
                raise OSError("that isn't a program")
    except OSError as e:
        sys.exit(f"\nCouldn't download the new version ({e}).\nCheck the internet connection and try again. "
                 "The version you have still works.")
    return to


def package(xexp):
    """A title update package around default.xexp, the one file 0.2.1 keeps of it. Always the same bytes:
    config/game.toml knows them by their SHA-1."""
    block = 0x1000
    header = bytearray(0xB000)
    header[0:4] = b"LIVE"
    struct.pack_into(">I", header, 0x340, 0xAD0E)          # header size: the blocks start at 0xB000
    struct.pack_into(">I", header, 0x344, 0x000B0000)      # a title update
    struct.pack_into(">I", header, 0x348, 2)
    struct.pack_into(">I", header, 0x360, 0x4E4D07F5)
    blocks = (len(xexp) + block - 1) // block
    header[0x379] = 0x24
    header[0x37B] = 1                                      # one hash table per level
    struct.pack_into("<H", header, 0x37C, 1)               # the file table: one block, block 0
    struct.pack_into(">I", header, 0x395, blocks + 1)
    name = "Title Update #1".encode("utf-16-be")
    header[0x411:0x411 + len(name)] = name
    entry = bytearray(block)
    entry[0:12] = b"default.xexp"
    entry[0x28] = 12 | 0x40                                # the name's length, in consecutive blocks
    entry[0x29:0x2C] = entry[0x2C:0x2F] = blocks.to_bytes(3, "little")
    entry[0x2F:0x32] = (1).to_bytes(3, "little")
    struct.pack_into(">H", entry, 0x32, 0xFFFF)
    struct.pack_into(">I", entry, 0x34, len(xexp))
    data = [bytes(entry)] + [xexp[i:i + block].ljust(block, b"\0") for i in range(0, len(xexp), block)]
    out = bytearray(header)
    for first in range(0, len(data), 0xAA):
        if first == 0xAA:
            out += bytes(block)                            # the table over the first 170 tables
        table = bytearray(block)
        for i, b in enumerate(data[first:first + 0xAA]):
            n = first + i
            table[i * 0x18:i * 0x18 + 0x14] = hashlib.sha1(b).digest()
            table[i * 0x18 + 0x14] = 0x80
            table[i * 0x18 + 0x15:i * 0x18 + 0x18] = (0xFFFFFF if n in (0, len(data) - 1) else n + 1).to_bytes(3, "big")
        out += table
        for b in data[first:first + 0xAA]:
            out += b
    return bytes(out)


def title_update(given, folder):
    """The title update to hand to Setup, or None."""
    if given:
        return given
    xexp = os.path.join(REPO, "game", "title_update", "default.xexp")
    if not os.path.exists(xexp):
        return None
    with open(xexp, "rb") as f:
        data = f.read()
    if hashlib.sha1(data).hexdigest() != XEXP_SHA1:
        print("   game\\title_update\\default.xexp isn't Title Update #1: left out", flush=True)
        return None
    to = os.path.join(folder, "TU_1_from_0.2.1")
    with open(to, "wb") as f:
        f.write(package(data))
    return to


def rename(a, b):
    """A folder's new name; Windows may hold something in it for a moment (the launcher closing, a virus scanner)."""
    for left in range(40, -1, -1):
        try:
            return os.rename(a, b)
        except OSError:
            if not left:
                raise
            time.sleep(0.5)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--iso", help="your disc image, or the folder of an extracted disc (only needed the first time)")
    ap.add_argument("--title-update", nargs="?", const="", metavar="FILE", help="with Title Update #1")
    args, other = ap.parse_known_args()
    if other:
        print(f"   (not used any more: {' '.join(other)})", flush=True)

    updated = args.title_update is not None
    suffix = "-tu1" if updated else ""
    build, new, kept = (os.path.join(REPO, n + suffix) for n in ("build", "new", "old-" + OLD))
    runtime = os.path.join(build, "runtime")
    extracted = os.path.join(REPO, "game", "extracted")
    hdd = os.path.join(REPO, "game", "hdd_tu1" if updated else "hdd")

    # an install of this version or a later one is renewed where it is
    renew = os.path.exists(os.path.join(runtime, "DTRRetribution.exe"))
    target = runtime if renew else os.path.join(new, "runtime")
    if not renew:
        shutil.rmtree(new, ignore_errors=True)
    os.makedirs(target, exist_ok=True)
    work = os.path.join(REPO, "setup-work")
    os.makedirs(work, exist_ok=True)
    try:
        setup = get_setup(work)
        cmd = [setup, "--prepare", "--out", target]
        if os.path.exists(os.path.join(extracted, "default.xex")):
            cmd += ["--game", extracted, "--link"]
        elif args.iso:
            cmd += ["--game", os.path.abspath(args.iso)]
        elif not renew:
            sys.exit("\nGive your disc image the first time: --iso <file or folder>")
        update = title_update(args.title_update, work) if updated else None
        if update:
            cmd += ["--extra", update]
        if os.path.isdir(hdd):
            cmd += ["--old-saves", hdd]
        for old in (os.path.join(runtime, "dtr.ini"), os.path.join(kept, "runtime", "dtr.ini")):
            if os.path.exists(old):
                cmd += ["--old-settings", old]
                break
        step(f"Installing version {version()}")
        p = subprocess.Popen(cmd, stdout=subprocess.PIPE, text=True, encoding="utf-8", errors="replace")
        for line in p.stdout:
            m = re.match(r"progress ([0-9.]+) (.*)", line)
            print(f"{int(float(m[1]) * 100)}% {m[2]}" if m else "   " + line.rstrip(), flush=True)
        if p.wait():
            if not renew:
                shutil.rmtree(new, ignore_errors=True)
            sys.exit("\nSetup couldn't install the new version. The version you have still works.")
    finally:
        shutil.rmtree(work, ignore_errors=True)

    if not renew:
        if os.path.exists(build):
            step(f"Keeping version {OLD} beside it")
            if os.path.exists(os.path.join(runtime, "DTRRecomp.exe")):
                # one kept before would be in the way; it is the same version
                shutil.rmtree(kept, ignore_errors=True)
                away = kept
            else:
                away = build + time.strftime("-unfinished-%Y%m%d-%H%M%S")   # never finished building
            try:
                rename(build, away)
            except OSError as e:
                sys.exit(f"\n{build} is in use ({e}). Close the game and its launcher, then update again.")
        else:
            away = None
        try:
            rename(new, build)
        except OSError as e:
            if away:
                rename(away, build)
            sys.exit(f"\nCouldn't put the new version in place ({e}). The version you have still works.")
    step("Done")
    print(f"   {os.path.join(runtime, 'DTRLauncher.exe')}", flush=True)


if __name__ == "__main__":
    if os.name != "nt":
        old_version(sys.argv[1:])
    main()
