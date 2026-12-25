#!/usr/bin/env python3
"""
patch_studio.py - ReGameDLL_CS: map builder ([cs16-studio])

The textures of the block maps are called stu_<type>_<name>, <type> is the letter of
materials.txt (C concrete, D dirt, M metal, W wood, T tile, S water, N snow). PM_FindTextureType
returns that letter, so the steps of the players and bots fit the block without a changed
sound/materials.txt. The client has the same change in pm_shared/pm_shared.cpp.

Doors of the block maps (spawn flag 4096) open by walking against them; here the use button also
opens and closes them (dlls/doors.h, dlls/doors.cpp). Other doors do not change.

Usage: python3 regamedll_patch/patch_studio.py 3rdparty/ReGameDLL_CS
Safe to run more than once (marker [cs16-studio]).
"""
import os
import re
import sys

MARK = "[cs16-studio]"


DOOR_FLAG = "4096"


def patch_doors(root):
    done = 0
    for name in ("doors.h", "doors.cpp"):
        path = os.path.join(root, "regamedll", "dlls", name)
        with open(path, encoding="utf-8", errors="surrogateescape", newline="") as f:
            text = f.read()
        if MARK in text:
            print(name + ": already patched")
            continue
        nl = "\r\n" if "\r\n" in text else "\n"
        if name == "doors.h":
            m = re.search(r"class CBaseDoor\b.*?virtual int ObjectCaps\(\)\s*\{\s*?(?=[ \t]*if)", text, re.S)
            code = nl.join([
                "\t\t// " + MARK + " doors of the map builder: by touch and by the use button",
                "\t\tif (pev->spawnflags & " + DOOR_FLAG + ")",
                "\t\t\treturn (CBaseToggle::ObjectCaps() & ~FCAP_ACROSS_TRANSITION) | FCAP_IMPULSE_USE;",
                "", ""])
        else:
            m = re.search(r"void CBaseDoor::Use\([^)]*\)\s*\{\s*?m_hActivator = pActivator;[ \t]*\r?\n", text)
            code = nl.join([
                "",
                "\t// " + MARK + " the use button also closes an open door of the map builder",
                "\tif ((pev->spawnflags & " + DOOR_FLAG + ") && m_toggle_state == TS_AT_TOP)",
                "\t{",
                "\t\tDoorGoDown();",
                "\t\treturn;",
                "\t}",
                ""])
        if not m:
            print("patch_studio: ERROR: place not found in " + name)
            sys.exit(1)
        text = text[:m.end()] + code + text[m.end():]
        with open(path, "w", encoding="utf-8", errors="surrogateescape", newline="") as f:
            f.write(text)
        done += 1
    if done:
        print("patched: regamedll/dlls/doors.h, doors.cpp (doors of the map builder)")


def main():
    if len(sys.argv) != 2:
        print(__doc__)
        sys.exit(1)
    patch_doors(sys.argv[1])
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
