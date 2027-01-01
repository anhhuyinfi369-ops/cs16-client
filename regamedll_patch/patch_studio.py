#!/usr/bin/env python3
"""
patch_studio.py - ReGameDLL_CS: map builder ([cs16-studio])

The textures of the block maps are called stu_<type>_<name>, <type> is the letter of
materials.txt (C concrete, D dirt, M metal, W wood, T tile, S water, N snow). PM_FindTextureType
returns that letter, so the steps of the players and bots fit the block without a changed
sound/materials.txt. The client has the same change in pm_shared/pm_shared.cpp.

Doors of the block maps (spawn flag 4096) open by walking against them; here the use button also
opens and closes them (dlls/doors.h, dlls/doors.cpp). Other doors do not change.

Random spawn points of the block maps (info_spawn_point with spawn flag 4096): the game keeps them
instead of making its own from the .nav file, and with mp_randomspawn 1 (DM, Gun Random) a player
starts at one of them by chance, away from the enemies (dlls/bot/cs_bot_manager.cpp, dlls/player.cpp).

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


SPAWN_KEEP = """
	// @MARK@ the map has its own random spawn points: no other ones are made
	{
		CBaseEntity *pMapPoint = nullptr;
		while ((pMapPoint = UTIL_FindEntityByClassname(pMapPoint, "info_spawn_point")))
		{
			if (pMapPoint->pev->spawnflags & @FLAG@)
				return;
		}
	}
"""

SPAWN_SELECT = """
	// @MARK@ random spawn points of the map: a free one by chance, away from the enemies
	if (randomspawn.value > 0 && !m_bIsVIP)
	{
		CBaseEntity *points[128];
		int numPoints = 0;
		CBaseEntity *pPoint = nullptr;
		while ((pPoint = UTIL_FindEntityByClassname(pPoint, "info_spawn_point")) && numPoints < 128)
		{
			if ((pPoint->pev->spawnflags & @FLAG@) && IsSpawnPointValid(this, pPoint, 64.0f))
				points[numPoints++] = pPoint;
		}
		CBaseEntity *pBestPoint = nullptr;
		float flBest = -1.0f;
		for (int t = 0; t < 6 && numPoints > 0; t++)
		{
			CBaseEntity *pTry = points[RANDOM_LONG(0, numPoints - 1)];
			float flNearest = 1200.0f; // farther away makes no difference
			for (int i = 1; i <= gpGlobals->maxClients; i++)
			{
				CBasePlayer *pOther = UTIL_PlayerByIndex(i);
				if (!UTIL_IsValidPlayer(pOther) || pOther == this || !pOther->IsAlive())
					continue;
				if (!freeforall.value && pOther->m_iTeam == m_iTeam)
					continue;
				float d = (pOther->pev->origin - pTry->pev->origin).Length();
				if (d < flNearest)
					flNearest = d;
			}
			if (flNearest > flBest)
			{
				flBest = flNearest;
				pBestPoint = pTry;
			}
		}
		if (pBestPoint)
			return pBestPoint->edict();
	}
"""


def patch_spawns(root):
    jobs = (
        (os.path.join("bot", "cs_bot_manager.cpp"), r"void GenerateSpawnPointsFromNavData\(\)\s*?\n\{[ \t]*\r?\n", SPAWN_KEEP),
        ("player.cpp", r"edict_t \*EXT_FUNC CBasePlayer::__API_HOOK\(EntSelectSpawnPoint\)\(\)\s*?\n\{\s*?CBaseEntity \*pSpot;[ \t]*\r?\n", SPAWN_SELECT),
    )
    for name, place, code in jobs:
        path = os.path.join(root, "regamedll", "dlls", name)
        with open(path, encoding="utf-8", errors="surrogateescape", newline="") as f:
            text = f.read()
        if MARK in text:
            print(name + ": already patched")
            continue
        m = re.search(place, text)
        if not m:
            # an older ReGameDLL without random spawns: nothing to do there
            print("patch_studio: note: no random spawns in " + name)
            continue
        code = code.replace("@MARK@", MARK).replace("@FLAG@", DOOR_FLAG).lstrip("\n") + "\n"
        if "\r\n" in text:
            code = code.replace("\n", "\r\n")
        text = text[:m.end()] + code + text[m.end():]
        with open(path, "w", encoding="utf-8", errors="surrogateescape", newline="") as f:
            f.write(text)
        print("patched: regamedll/dlls/" + name.replace(os.sep, "/") + " (random spawn points of the map builder)")


def main():
    if len(sys.argv) != 2:
        print(__doc__)
        sys.exit(1)
    patch_doors(sys.argv[1])
    patch_spawns(sys.argv[1])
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
