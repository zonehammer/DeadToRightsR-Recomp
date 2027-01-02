#!/usr/bin/env python3
"""Checks a built DTRSetup.exe before it goes anywhere: everything that has to be in it is there, with the licences,
and nothing that comes from the game or from the PC it was built on.

    python tools/check_setup.py <build folder>
"""
import hashlib
import io
import os
import re
import sys
import zipfile

NEEDED = ("DTRRetribution.exe", "DTRLauncher.exe", "dxcompiler.dll", "dxil.dll", "avcodec-62.dll", "avutil-60.dll",
          "swresample-6.dll", "FFmpeg-LICENSE.txt", "LICENSE-XexRecomp.txt", "THIRD_PARTY.txt",
          "compiler/xex_recomp.exe", "compiler/lld-link.exe", "compiler/LLVM-LICENSE.txt",
          "compiler/config/game.toml", "compiler/config/game.overrides", "compiler/config/game.stubs")
GAME = re.compile(r"(DTRRetribution\.dll|\.xexp?|\.iso|\.pe|\.xen|\.bik|\.xma|\.sav|dtr\.ini|(^|/)TU_[^/]*)$", re.I)
PERSONAL = re.compile(rb"[A-Za-z]:\\Users\\(?!Public|runneradmin|Default)[^\\\0]{1,40}\\", re.I)


def main():
    build = sys.argv[1]
    wrong = []
    with open(os.path.join(build, "names", "setup-files.zip"), "rb") as f:
        packed = f.read()
    with open(os.path.join(build, "DTRSetup.exe"), "rb") as f:
        setup = f.read()
    if packed not in setup:
        wrong.append("DTRSetup.exe doesn't hold the files of this build")
    with zipfile.ZipFile(io.BytesIO(packed)) as z:
        names = z.namelist()
        wrong += [f"missing: {n}" for n in NEEDED if n not in names]
        for n in names:
            data = b"" if n.endswith("/") else z.read(n)
            if GAME.search(n) or data[:4] in (b"XEX2", b"XEX1", b"LIVE", b"PIRS", b"CON "):
                wrong.append(f"from the game: {n}")
            if n.startswith("DTR") and (m := PERSONAL.search(data)):
                wrong.append(f"a path of somebody's PC in {n}: {m[0]!r}")
        for n in names:
            if not n.startswith("compiler/include/") and not n.startswith("compiler/xdk/") and not n.endswith("/"):
                print(f"{z.getinfo(n).file_size:>11,}  {n}")
        print(f"{len(names)} files and folders")
    print(f"DTRSetup.exe: {len(setup):,} bytes, SHA-256 {hashlib.sha256(setup).hexdigest()}")
    if wrong:
        sys.exit("\n".join(wrong))


if __name__ == "__main__":
    main()
