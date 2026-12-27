#!/usr/bin/env python3
"""
patch_buyteams.py - ReGameDLL_CS: every team can buy the guns of both teams ([buyteams])

  mp_buy_anyteam 1   (default) T can buy M4A1, FAMAS, AUG, SG550, TMP, Five-SeveN and
                     CT can buy AK-47, Galil, SG552, G3SG1, MAC-10, Dual Elites
  mp_buy_anyteam 0   the normal rules of Counter-Strike

When a player opens the buy menu, the server also tells the client how many seconds are
left to buy (client cvar _buy_left, -1 = no limit) for the "Buy time left" of the menu.

The tactical shield and the defuse kit stay for CT only. Assassination maps keep their
own list of weapons (the weapons of both teams of that list).

Usage: python3 regamedll_patch/patch_buyteams.py 3rdparty/ReGameDLL_CS
Safe to run more than once (marker [buyteams]).
"""
import os
import re
import sys

MARK = "[buyteams]"


def fail(msg):
    print("patch_buyteams: ERROR: " + msg)
    sys.exit(1)


def load(path):
    with open(path, encoding="utf-8", errors="surrogateescape", newline="") as f:
        text = f.read()
    return text.replace("\r\n", "\n"), "\r\n" in text


def save(path, text, crlf):
    if crlf:
        text = text.replace("\n", "\r\n")
    with open(path, "w", encoding="utf-8", errors="surrogateescape", newline="") as f:
        f.write(text)


def main():
    if len(sys.argv) != 2:
        print(__doc__)
        sys.exit(1)
    dlls = os.path.join(sys.argv[1], "regamedll", "dlls")

    # the cvar
    path = os.path.join(dlls, "game.cpp")
    game, game_crlf = load(path)
    if MARK not in game:
        m = re.search(r"^void EXT_FUNC GameDLLInit\(\)\n\{\n", game, re.M) or re.search(r"^void[^\n;]*\bGameDLLInit\(\)\n\{\n", game, re.M)
        if not m:
            fail("GameDLLInit not found in game.cpp")
        game = (game[:m.start()]
                + 'cvar_t buy_anyteam = { "mp_buy_anyteam", "1", FCVAR_SERVER, 1.0f, nullptr }; // ' + MARK + " buy the guns of both teams\n\n"
                + game[m.start():m.end()]
                + "\tCVAR_REGISTER(&buy_anyteam); // " + MARK + "\n"
                + game[m.end():])

    # the rule
    wpath = os.path.join(dlls, "weapontype.cpp")
    weap, weap_crlf = load(wpath)
    if MARK not in weap:
        sig = "bool CanBuyWeaponByMaptype(int playerTeam, WeaponIdType weaponID, bool useAssasinationRestrictions)\n{"
        if weap.count(sig) != 1:
            fail("CanBuyWeaponByMaptype not found in weapontype.cpp")
        weap = weap.replace(sig, "// " + MARK + " the normal rules of one team\nstatic " + sig.replace("CanBuyWeaponByMaptype", "CanTeamBuyWeapon"))
        weap = weap.rstrip("\n") + """

// %s with mp_buy_anyteam 1 the guns of the other team are allowed too (not the shield)
extern cvar_t buy_anyteam;

bool CanBuyWeaponByMaptype(int playerTeam, WeaponIdType weaponID, bool useAssasinationRestrictions)
{
	if (CanTeamBuyWeapon(playerTeam, weaponID, useAssasinationRestrictions))
		return true;

	if (buy_anyteam.value <= 0.0f || weaponID == WEAPON_SHIELDGUN || (playerTeam != CT && playerTeam != TERRORIST))
		return false;

	return CanTeamBuyWeapon(playerTeam == CT ? TERRORIST : CT, weaponID, useAssasinationRestrictions);
}
""" % MARK

    # the time that is left
    cpath = os.path.join(dlls, "client.cpp")
    cl, cl_crlf = load(cpath)
    if MARK not in cl:
        func = re.search(r"^BOOL HandleBuyAliasCommands\(", cl, re.M)
        if not func:
            fail("HandleBuyAliasCommands not found in client.cpp")
        cl = cl[:func.start()] + """// %s how many seconds are left to buy, for the buy menu of the client
static void BuyTeams_SendTime(CBasePlayer *pPlayer)
{
	if (pPlayer->IsBot() || (pPlayer->pev->flags & FL_FAKECLIENT))
		return;

	int left = -1;
	if (buytime.value >= 0.0f)
	{
		left = int(buytime.value * 60.0f - (gpGlobals->time - CSGameRules()->m_fRoundStartTime));
		if (left < 0)
			left = 0;
	}

	CLIENT_COMMAND(pPlayer->edict(), "_buy_left %%d\\n", left);
}

""" % MARK + cl[func.start():]
        cl, n = re.subn(r"^([ \t]*)(ShowVGUIMenu\(pPlayer, VGUI_Menu_Buy, )", r"\1BuyTeams_SendTime(pPlayer); // " + MARK + r"\n\1\2", cl, flags=re.M)
        if not n:
            fail("the buy menu was not found in client.cpp")

    save(path, game, game_crlf)
    save(cpath, cl, cl_crlf)
    save(wpath, weap, weap_crlf)
    print("buyteams patch done")


if __name__ == "__main__":
    main()
