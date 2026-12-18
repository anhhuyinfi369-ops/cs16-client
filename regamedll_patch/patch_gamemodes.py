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
#   mp_gm_freebuy 1    weapons cost nothing: money is set to mp_maxmoney at every spawn and
#                      buying does not take money.
#   mp_gm_buymenu 1    the buy menu opens by itself when a (human) player spawns.
#   mp_gm_speed X      running speed multiplier (1 = normal, 1.25 = fast). sv_maxspeed is
#                      raised when it would cut the speed.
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
             + s[m.end():m2.end()]
             + '%sCVAR_REGISTER(&gm_teamfrags); // %s\n' % (ind, MARK)
             + '%sCVAR_REGISTER(&gm_freebuy);\n' % ind
             + '%sCVAR_REGISTER(&gm_buymenu);\n' % ind
             + '%sCVAR_REGISTER(&gm_speed);\n' % ind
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
''' % {'i': i, 'M': MARK}
        s = s[:dn.end()] + code.lstrip('\n') + s[dn.end():]

    # 2b. PlayerSpawn: free money + buy menu (before the end of the function)
    fs = re.search(r'void\s+EXT_FUNC\s+CHalfLifeMultiplay::__API_HOOK\(PlayerSpawn\)\s*\(\s*CBasePlayer\s*\*\s*pPlayer\s*\)\s*\{', s)
    eq = re.compile(r'\n([ \t]*)pPlayer->OnSpawnEquip\s*\(\s*\)\s*;[^\n]*\n').search(s, fs.end() if fs else 0)
    if not fs or not eq or eq.start() - fs.end() > 600:
        FAILED.append('multiplay_gamerules.cpp: PlayerSpawn / OnSpawnEquip not found')
        ok = False
    else:
        i = eq.group(1)
        code = '''%(i)s// %(M)s free weapons: full money at every spawn, buy menu opens by itself
%(i)sif (gm_freebuy.value != 0.0f && pPlayer->m_iAccount < (int)maxmoney.value)
%(i)s	pPlayer->AddAccount((int)maxmoney.value - pPlayer->m_iAccount, RT_NONE, false);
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
    # 3a. every AddAccount (REGAMEDLL_ADD and the other one): no money taken for a purchase
    n = 0
    pat = re.compile(r'void\s+EXT_FUNC\s+CBasePlayer::__API_HOOK\(AddAccount\)\s*\(\s*int\s+amount\s*,\s*RewardType\s+type\s*,\s*bool\s+bTrackChange\s*\)\s*\{\n')
    pos = 0
    first = None
    while True:
        m = pat.search(s, pos)
        if not m:
            break
        if first is None:
            first = m.start()
        code = ('\t// %s free weapons: buying does not take money\n'
                '\tif (gm_freebuy.value != 0.0f && amount < 0 && type == RT_PLAYER_BOUGHT_SOMETHING)\n'
                '\t\tamount = 0;\n\n') % MARK
        s = s[:m.end()] + code + s[m.end():]
        pos = m.end() + len(code)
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

    if ok:
        s = add_externs(s, first)
        write(p, s, crlf)
        print('patched (free buy, speed): dlls/player.cpp')

if FAILED:
    sys.exit('gamemodes patch FAILED: ' + '; '.join(FAILED))
print('gamemodes patch done')
