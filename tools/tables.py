#!/usr/bin/env python3
"""The lists of the game's function addresses the programs are built with (config/tables).

xex_recomp writes them from the player's default.xex, together with the game's translated code. The code goes into
DTRRetribution.dll, which every player's PC makes for itself; the programs only need the lists. With them in the
repository GitHub can build the programs and Setup without any game files. They hold addresses and nothing else.

    tables.py expand <generated folder>   config/tables -> what the build expects there
    tables.py update <generated folder>   after a change that moves them (a new hook, a new SDK): the other way round
    tables.py check  <generated folder>   are they still the ones a full build makes?
"""
import os
import sys

HERE = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "config", "tables")
COPIED = ("stubs.txt", "overrides.txt", "image_symbols.h", "hook_exports.h", "image_sha1.cpp", "imports.def")


def read(path):
    with open(path, encoding="utf-8") as f:
        return f.read()


def write(path, text):
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)


def host_bodies(stubs, symbols):
    """host_bodies.cpp: a function that passes on to the DLL for each address, then for each symbol the game lacks."""
    names = stubs.split()
    missing = symbols.count(" sub_FFFF")
    names += [f"{0xFFFF0000 + i:08X}" for i in range(missing)]
    out = ['#include "cpu/dispatch.h"\n\n']
    for i, name in enumerate(names):
        out.append(f'extern "C" void __imp__sub_{name}(PPCContext& __restrict ctx, uint8_t* base) '
                   f'{{ dispatch::Body({i})(ctx, base); }}\n'
                   f'#pragma comment(linker, "/alternatename:sub_{name}=__imp__sub_{name}")\n')
    return "".join(out)


def main():
    if len(sys.argv) != 3 or sys.argv[1] not in ("expand", "update", "check"):
        sys.exit(__doc__)
    what, gen = sys.argv[1:]
    bodies = os.path.join(gen, "host_bodies.cpp")
    if what == "expand":
        os.makedirs(gen, exist_ok=True)
        for name in COPIED:
            write(os.path.join(gen, name), read(os.path.join(HERE, name)))
        write(bodies, host_bodies(read(os.path.join(HERE, "stubs.txt")), read(os.path.join(HERE, "image_symbols.h"))))
        return
    if what == "update":
        for name in COPIED:
            write(os.path.join(HERE, name), read(os.path.join(gen, name)))
    wrong = [n for n in COPIED if read(os.path.join(HERE, n)) != read(os.path.join(gen, n))]
    if read(bodies) != host_bodies(read(os.path.join(HERE, "stubs.txt")), read(os.path.join(HERE, "image_symbols.h"))):
        wrong.append("host_bodies.cpp")
    sys.exit(f"Not the same: {', '.join(wrong)}" if wrong else 0)


if __name__ == "__main__":
    main()
