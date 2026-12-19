#!/usr/bin/env python3
# [gamemodes] Patches the ReGameDLL_CS submodule (server) for the game modes of the
# Create Server window (Classic, Team Deathmatch, Deathmatch, Gun Random, Knife).
#
# Most of the modes only use cvars that ReGameDLL already has (mp_round_infinite,
# mp_forcerespawn, mp_respawn_immunitytime, mp_freeforall, mp_fraglimit, mp_buy_anywhere,
# mp_default_weapons_random, mp_t_default_weapons_primary...). The menu writes them in
# pcmenu_server.cfg. This patch only adds what is missing:
#
#   mp_gm_teamfrags N  (0 = off) every kill of an enemy gives 1 point to the team of the
#                      killer (the team score of the scoreboard). The first team that has
#                      N points wins and the map changes. Off when mp_freeforall is 1.
#   mp_gm_freebuy 1    free weapons: the money is always mp_maxmoney ($16000, set again after
#                      every purchase) and the money of the HUD is hidden.
#   mp_gm_buymenu 1    the buy menu opens by itself when a (human) player spawns.
#   mp_gm_speed X      running speed multiplier (1 = normal, 1.25 = fast). sv_maxspeed is
#                      raised when it would cut the speed.
#   mp_randomspawn 1   (ReGameDLL cvar) random spawn. ReGameDLL uses the info_spawn_point
#                      entities, made from the .nav file of the map; when the map has none,
#                      this patch takes a random free T or CT spawn point far from the enemies.
#   mp_gm_gunonkill 1  gun random: every kill of an enemy gives the killer a new random
#                      primary weapon and pistol (full ammo).
#
# Run after the other patches:
#   python3 regamedll_patch/patch_gamemodes.py 3rdparty/ReGameDLL_CS
import os
import re
import sys

root = sys.argv[1] if len(sys.argv) > 1 else '3rdparty/ReGameDLL_CS'
MARK = '[gamemodes]'
FAILED = []


def path(*p):
    return os.path.join(root, 'regamedll', *p)


def read(p):
    with open(p, 'r', encoding='utf-8', errors='surrogateescape', newline='') as f:
        s = f.read()
    crlf = '\r\n' in s
    return s.replace('\r\n', '\n'), crlf


def write(p, s, crlf):
    if crlf:
        s = s.replace('\n', '\r\n')
    with open(p, 'w', encoding='utf-8', errors='surrogateescape', newline='') as f:
        f.write(s)


EXTERNS = '''// %s cvars of the game modes (game.cpp)
extern cvar_t gm_teamfrags;
extern cvar_t gm_freebuy;
extern cvar_t gm_buymenu;
extern cvar_t gm_speed;
extern cvar_t gm_gunonkill;
''' % MARK


GUN_HELPERS = '''// %s gun random: new random primary weapon + pistol for the killer
static float g_flGmGunSwap[MAX_CLIENTS + 1];

static void GM_QueueGunSwap(CBasePlayer *pPlayer)
{
	int i = pPlayer->entindex();
	if (i >= 1 && i <= MAX_CLIENTS)
		g_flGmGunSwap[i] = gpGlobals->time + 0.15f;
}

static void GM_GiveRandomGun(CBasePlayer *pPlayer)
{
	static const char *s_primary[] = {
		"weapon_ak47", "weapon_m4a1", "weapon_awp", "weapon_scout", "weapon_aug", "weapon_sg552",
		"weapon_famas", "weapon_galil", "weapon_mp5navy", "weapon_p90", "weapon_ump45", "weapon_mac10",
		"weapon_tmp", "weapon_xm1014", "weapon_m3", "weapon_m249" };
	static const char *s_pistol[] = {
		"weapon_deagle", "weapon_usp", "weapon_glock18", "weapon_elite", "weapon_fiveseven", "weapon_p228" };

	// what the player has now in the primary and pistol slots
	char old[2][32] = { "", "" };
	for (int slot = PRIMARY_WEAPON_SLOT; slot <= PISTOL_SLOT; slot++)
	{
		CBasePlayerItem *pItem = pPlayer->m_rgpPlayerItems[slot];
		if (pItem)
			Q_strlcpy(old[slot - PRIMARY_WEAPON_SLOT], STRING(pItem->pev->classname));
	}

	// another gun than the one he has
	const char *prim = s_primary[RANDOM_LONG(0, ARRAYSIZE(s_primary) - 1)];
	for (int t = 0; t < 4 && !Q_strcmp(prim, old[0]); t++)
		prim = s_primary[RANDOM_LONG(0, ARRAYSIZE(s_primary) - 1)];
	const char *pist = s_pistol[RANDOM_LONG(0, ARRAYSIZE(s_pistol) - 1)];

	for (int k = 0; k < 2; k++)
		if (old[k][0])
			pPlayer->CSPlayer()->RemovePlayerItemEx(old[k], true);

	CBasePlayerItem *pNew = nullptr;
	const char *give[2] = { pist, prim };
	for (int k = 0; k < 2; k++)
	{
		CBasePlayerItem *pItem = static_cast<CBasePlayerItem *>(pPlayer->GiveNamedItemEx(give[k]));
		if (pItem && pItem->pszAmmo1())
			pPlayer->GiveAmmo(pItem->iMaxAmmo1(), pItem->pszAmmo1(), pItem->iMaxAmmo1());
		if (pItem && k == 1)
			pNew = pItem;
	}
	if (pNew)
		pPlayer->SwitchWeapon(pNew);
}

static void GM_DoGunSwaps()
{
	for (int i = 1; i <= gpGlobals->maxClients && i <= MAX_CLIENTS; i++)
	{
		if (g_flGmGunSwap[i] <= 0.0f || gpGlobals->time < g_flGmGunSwap[i])
			continue;
		g_flGmGunSwap[i] = 0.0f;
		CBasePlayer *pPlayer = UTIL_PlayerByIndex(i);
		if (UTIL_IsValidPlayer(pPlayer) && pPlayer->IsAlive())
			GM_GiveRandomGun(pPlayer);
	}
}

''' % MARK


def add_externs(s, unused=None):
    """put the extern declarations after the last #include at the top of the file"""
    last = None
    for m in re.finditer(r'^#include[^\n]*\n', s, re.M):
        last = m
    pos = last.end() if last else 0
    return s[:pos] + '\n' + EXTERNS + s[pos:]


# ---- 1. game.cpp: the cvars
p = path('dlls', 'game.cpp')
s, crlf = read(p)
if MARK in s:
    print('already patched: dlls/game.cpp')
else:
    m = re.search(r'\ncvar_t\s+fraglimit\s*=[^\n]*\n', s)
    m2 = re.search(r'\n([ \t]*)CVAR_REGISTER\s*\(\s*&fraglimit\s*\)\s*;[^\n]*\n', s)
    if not m or not m2:
        FAILED.append('game.cpp: fraglimit cvar not found')
    else:
        ind = m2.group(1)
        s = (s[:m.end()]
             + 'cvar_t gm_teamfrags = { "mp_gm_teamfrags", "0", FCVAR_SERVER, 0.0f, nullptr }; // %s team kills to win\n' % MARK
             + 'cvar_t gm_freebuy   = { "mp_gm_freebuy", "0", FCVAR_SERVER, 0.0f, nullptr };   // %s weapons cost nothing\n' % MARK
             + 'cvar_t gm_buymenu   = { "mp_gm_buymenu", "0", FCVAR_SERVER, 0.0f, nullptr };   // %s buy menu at spawn\n' % MARK
             + 'cvar_t gm_speed     = { "mp_gm_speed", "1", FCVAR_SERVER, 1.0f, nullptr };     // %s running speed\n' % MARK
             + 'cvar_t gm_gunonkill = { "mp_gm_gunonkill", "0", FCVAR_SERVER, 0.0f, nullptr }; // %s new random gun per kill\n' % MARK
             + s[m.end():m2.end()]
             + '%sCVAR_REGISTER(&gm_teamfrags); // %s\n' % (ind, MARK)
             + '%sCVAR_REGISTER(&gm_freebuy);\n' % ind
             + '%sCVAR_REGISTER(&gm_buymenu);\n' % ind
             + '%sCVAR_REGISTER(&gm_speed);\n' % ind
             + '%sCVAR_REGISTER(&gm_gunonkill);\n' % ind
             + s[m2.end():])
        write(p, s, crlf)
        print('patched (cvars): dlls/game.cpp')

# ---- 2. multiplay_gamerules.cpp: team score per kill, money + buy menu at spawn
p = path('dlls', 'multiplay_gamerules.cpp')
s, crlf = read(p)
if MARK in s:
    print('already patched: dlls/multiplay_gamerules.cpp')
else:
    ok = True
    # 2a. PlayerKilled: after DeathNotice(...)
    fk = re.search(r'void\s+EXT_FUNC\s+CHalfLifeMultiplay::__API_HOOK\(PlayerKilled\)\s*\([^)]*\)\s*\{', s)
    dn = re.compile(r'\n([ \t]*)DeathNotice\s*\(\s*pVictim\s*,\s*pKiller\s*,\s*pInflictor\s*\)\s*;[^\n]*\n').search(s, fk.end() if fk else 0)
    if not fk or not dn or dn.start() - fk.end() > 200:
        FAILED.append('multiplay_gamerules.cpp: PlayerKilled / DeathNotice not found')
        ok = False
    else:
        i = dn.group(1)
        code = '''
%(i)s// %(M)s team deathmatch: a kill of an enemy = 1 point for the team of the killer
%(i)sif (gm_teamfrags.value > 0.0f && !freeforall.value && !m_bGameOver && pKiller)
%(i)s{
%(i)s	CBaseEntity *pGmKiller = CBaseEntity::Instance(pKiller);
%(i)s	if (pGmKiller && pGmKiller->IsPlayer() && pGmKiller != pVictim)
%(i)s	{
%(i)s		CBasePlayer *pGmPlayer = static_cast<CBasePlayer *>(pGmKiller);
%(i)s		if (pGmPlayer->m_iTeam != pVictim->m_iTeam && (pGmPlayer->m_iTeam == CT || pGmPlayer->m_iTeam == TERRORIST))
%(i)s		{
%(i)s			if (pGmPlayer->m_iTeam == CT)
%(i)s				m_iNumCTWins++;
%(i)s			else
%(i)s				m_iNumTerroristWins++;
%(i)s			UpdateTeamScores();
%(i)s			if (m_iNumCTWins >= (int)gm_teamfrags.value || m_iNumTerroristWins >= (int)gm_teamfrags.value)
%(i)s			{
%(i)s				UTIL_ClientPrintAll(HUD_PRINTCENTER, (m_iNumCTWins > m_iNumTerroristWins) ? "Counter-Terrorists Win!" : "Terrorists Win!");
%(i)s				ALERT(at_console, "Changing maps because the team frag limit has been met\\n");
%(i)s				GoToIntermission();
%(i)s			}
%(i)s		}
%(i)s	}
%(i)s}
%(i)s// %(M)s gun random: the killer gets a new random gun (a moment later, not inside the shot)
%(i)sif (gm_gunonkill.value != 0.0f && !m_bGameOver && pKiller)
%(i)s{
%(i)s	CBaseEntity *pGmKiller = CBaseEntity::Instance(pKiller);
%(i)s	if (pGmKiller && pGmKiller->IsPlayer() && pGmKiller != pVictim)
%(i)s	{
%(i)s		CBasePlayer *pGmPlayer = static_cast<CBasePlayer *>(pGmKiller);
%(i)s		if (freeforall.value || pGmPlayer->m_iTeam != pVictim->m_iTeam)
%(i)s			GM_QueueGunSwap(pGmPlayer);
%(i)s	}
%(i)s}
''' % {'i': i, 'M': MARK}
        s = s[:dn.end()] + code.lstrip('\n') + s[dn.end():]

    # 2c. helpers before Think + the swap in Think
    ft = re.search(r'void\s+EXT_FUNC\s+CHalfLifeMultiplay::__API_HOOK\(Think\)\s*\(\s*\)\s*\{\n', s)
    if not ft:
        FAILED.append('multiplay_gamerules.cpp: Think not found')
        ok = False
    else:
        helpers = GUN_HELPERS
        call = '\t// %s gun random: give the new guns of the killers\n\tGM_DoGunSwaps();\n\n' % MARK
        s = s[:ft.start()] + helpers + s[ft.start():ft.end()] + call + s[ft.end():]

    # 2b. PlayerSpawn: free money + buy menu (before the end of the function)
    fs = re.search(r'void\s+EXT_FUNC\s+CHalfLifeMultiplay::__API_HOOK\(PlayerSpawn\)\s*\(\s*CBasePlayer\s*\*\s*pPlayer\s*\)\s*\{', s)
    eq = re.compile(r'\n([ \t]*)pPlayer->OnSpawnEquip\s*\(\s*\)\s*;[^\n]*\n').search(s, fs.end() if fs else 0)
    if not fs or not eq or eq.start() - fs.end() > 600:
        FAILED.append('multiplay_gamerules.cpp: PlayerSpawn / OnSpawnEquip not found')
        ok = False
    else:
        i = eq.group(1)
        code = '''%(i)s// %(M)s free weapons: full money at every spawn, buy menu opens by itself
%(i)sif (gm_freebuy.value != 0.0f)
%(i)s{
%(i)s	pPlayer->AddAccount(0, RT_NONE, false); // sets $16000 (see AddAccount)
%(i)s	pPlayer->m_iHideHUD |= HIDEHUD_MONEY;
%(i)s}
%(i)selse
%(i)s	pPlayer->m_iHideHUD &= ~HIDEHUD_MONEY;
%(i)sif (gm_buymenu.value != 0.0f && !pPlayer->IsBot() && (pPlayer->m_iTeam == CT || pPlayer->m_iTeam == TERRORIST))
%(i)s	CLIENT_COMMAND(pPlayer->edict(), "buy\\n");
''' % {'i': i, 'M': MARK}
        s = s[:eq.end()] + code + s[eq.end():]

    if ok:
        # externs before the first function that uses them
        s = add_externs(s, fk.start())
        write(p, s, crlf)
        print('patched (team score, free money, buy menu): dlls/multiplay_gamerules.cpp')

# ---- 3. player.cpp: buying costs nothing, running speed
p = path('dlls', 'player.cpp')
s, crlf = read(p)
if MARK in s:
    print('already patched: dlls/player.cpp')
else:
    ok = True
    # 3a. every AddAccount (REGAMEDLL_ADD and the other one): with free weapons the money is
    #     always the maximum, whatever was bought or won
    n = 0
    pat = re.compile(r'void\s+EXT_FUNC\s+CBasePlayer::__API_HOOK\(AddAccount\)\s*\(\s*int\s+amount\s*,\s*RewardType\s+type\s*,\s*bool\s+bTrackChange\s*\)\s*\{\n')
    addl = re.compile(r'\n([ \t]*)m_iAccount\s*\+=\s*amount\s*;[^\n]*\n')
    pos = 0
    first = None
    while True:
        m = pat.search(s, pos)
        if not m:
            break
        if first is None:
            first = m.start()
        a = addl.search(s, m.end() - 1)
        if not a or a.start() - m.end() > 600:
            break
        code = ('%s// %s free weapons: money always $16000 (mp_maxmoney)\n'
                '%sif (gm_freebuy.value != 0.0f)\n'
                '%s\tm_iAccount = (maxmoney.value > 0.0f) ? (int)maxmoney.value : 16000;\n') % (a.group(1), MARK, a.group(1), a.group(1))
        s = s[:a.end()] + code + s[a.end():]
        pos = a.end() + len(code)
        n += 1
    if n == 0:
        FAILED.append('player.cpp: AddAccount not found')
        ok = False

    # 3b. ResetMaxSpeed: speed multiplier (after the giant patch, before pev->maxspeed = speed;)
    m = re.search(r'void\s+EXT_FUNC\s+CBasePlayer::__API_HOOK\(ResetMaxSpeed\)\s*\(\s*\)\s*\{', s)
    m2 = re.compile(r'\n([ \t]*)pev->maxspeed\s*=\s*speed\s*;').search(s, m.end() if m else 0)
    if not m or not m2:
        FAILED.append('player.cpp: ResetMaxSpeed not found')
        ok = False
    else:
        i = m2.group(1)
        code = '''
%(i)s// %(M)s game modes: running speed multiplier (knife mode "fast")
%(i)sif (speed > 1.0f && GetObserverMode() == OBS_NONE && gm_speed.value > 0.0f && gm_speed.value != 1.0f)
%(i)s{
%(i)s	speed *= gm_speed.value;
%(i)s	if (CVAR_GET_FLOAT("sv_maxspeed") < speed)
%(i)s		CVAR_SET_FLOAT("sv_maxspeed", speed);
%(i)s}''' % {'i': i, 'M': MARK}
        s = s[:m2.start()] + code + s[m2.start():]

    # 3c. EntSelectSpawnPoint: random spawn point far from the enemies
    m = re.search(r'edict_t\s*\*\s*EXT_FUNC\s+CBasePlayer::__API_HOOK\(EntSelectSpawnPoint\)\s*\(\s*\)\s*\{\n([ \t]*)CBaseEntity\s*\*\s*pSpot\s*;\n', s)
    if not m:
        FAILED.append('player.cpp: EntSelectSpawnPoint not found')
        ok = False
    else:
        code = '''
	// %s random spawn: any T or CT spawn point that is free, the one farthest from the enemies
	// of a few random tries
	// (ReGameDLL itself uses info_spawn_point, made from the .nav file: only when there is none)
	if (randomspawn.value > 0 && g_pGameRules->IsDeathmatch() && !m_bIsVIP
		&& FNullEnt(UTIL_FindEntityByClassname(nullptr, "info_spawn_point")))
	{
		CBaseEntity *spots[128];
		int numSpots = 0;
		const char *classes[2] = { "info_player_start", "info_player_deathmatch" };
		for (int c = 0; c < 2; c++)
		{
			CBaseEntity *pEnt = nullptr;
			while ((pEnt = UTIL_FindEntityByClassname(pEnt, classes[c])) && numSpots < 128)
			{
				if (!FNullEnt(pEnt) && pEnt->pev->origin != Vector(0, 0, 0) && IsSpawnPointValid(this, pEnt, 64.0f))
					spots[numSpots++] = pEnt;
			}
		}
		if (numSpots > 0)
		{
			CBaseEntity *pBest = nullptr;
			float bestDist = -1.0f;
			for (int t = 0; t < 4; t++)
			{
				CBaseEntity *pTry = spots[RANDOM_LONG(0, numSpots - 1)];
				float nearest = 999999.0f;
				for (int i = 1; i <= gpGlobals->maxClients; i++)
				{
					CBasePlayer *pOther = UTIL_PlayerByIndex(i);
					if (!UTIL_IsValidPlayer(pOther) || pOther == this || !pOther->IsAlive())
						continue;
					if (!freeforall.value && pOther->m_iTeam == m_iTeam)
						continue;
					float d = (pOther->pev->origin - pTry->pev->origin).Length();
					if (d < nearest)
						nearest = d;
				}
				if (nearest > bestDist)
				{
					bestDist = nearest;
					pBest = pTry;
				}
			}
			if (pBest)
				return pBest->edict();
		}
	}
''' % MARK
        s = s[:m.end()] + code + s[m.end():]

    if ok:
        s = add_externs(s, first)
        write(p, s, crlf)
        print('patched (free buy, speed): dlls/player.cpp')

if FAILED:
    sys.exit('gamemodes patch FAILED: ' + '; '.join(FAILED))
print('gamemodes patch done')
