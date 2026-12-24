#!/usr/bin/env python3
"""
patch_studio.py - ReGameDLL_CS: map builder ([cs16-studio])

The textures of the block maps are called stu_<type>_<name>, <type> is the letter of
materials.txt (C concrete, D dirt, M metal, W wood, T tile, S water, N snow). PM_FindTextureType
returns that letter, so the steps of the players and bots fit the block without a changed
sound/materials.txt. The client has the same change in pm_shared/pm_shared.cpp.

Usage: python3 regamedll_patch/patch_studio.py 3rdparty/ReGameDLL_CS
Safe to run more than once (marker [cs16-studio]).
"""
import os
import re
import sys

MARK = "[cs16-studio]"


def main():
    if len(sys.argv) != 2:
        print(__doc__)
        sys.exit(1)
    path = os.path.join(sys.argv[1], "regamedll", "pm_shared", "pm_shared.cpp")
    with open(path, encoding="utf-8", errors="surrogateescape", newline="") as f:
        text = f.read()
    if MARK in text:
        print("pm_shared.cpp: already patched")
        return
    m = re.search(r"\bPM_FindTextureType\s*\(\s*char\s*\*\s*name\s*\)\s*\{.*?(?=[ \t]*left\s*=\s*0\s*;)", text, re.S)
    if not m:
        print("patch_studio: ERROR: PM_FindTextureType not found in pm_shared.cpp")
        sys.exit(1)
    nl = "\r\n" if "\r\n" in text else "\n"
    code = nl.join([
        "\t// " + MARK + " blocks of the map builder: the surface is in the name (stu_W_plank = wood)",
        "\tif (!Q_strnicmp(name, \"stu_\", 4) && name[4])",
        "\t\treturn (char)((name[4] >= 'a' && name[4] <= 'z') ? name[4] - 32 : name[4]);",
        "", ""])
    text = text[:m.end()] + code + text[m.end():]
    with open(path, "w", encoding="utf-8", errors="surrogateescape", newline="") as f:
        f.write(text)
    print("patched: regamedll/pm_shared/pm_shared.cpp (surfaces of the map builder)")


if __name__ == "__main__":
    main()
