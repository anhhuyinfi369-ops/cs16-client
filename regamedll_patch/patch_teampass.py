#!/usr/bin/env python3
# [teampass] Patches the ReGameDLL_CS submodule (server): walk through team mates, and the
# movement part of the bunny hop plugin (bhop_linh_hoat).
#
#   - team mates      players of the same team never block each other, on the ground, in the air
#                     and when ducking. Bullets, knives and grenades still see everybody.
#   - never stuck     two players who are inside each other when one of them changes the team
#                     (infection) can still walk apart, after that they block each other again
#   - server cvar     mp_teammate_pass 1 (0 = off, 1 = team mates, 2 = everybody)
#                     nobody passes in free for all (mp_freeforall 1), except with 2
#   - bots            do not wait for a team mate who stands in their way any more
#
# The server sends two physinfo keys, so the client predicts exactly the same movement:
#   "tp"   hex bit mask of the players that this player walks through (bit 0 = player 1)
#   "bhp"  "<flags> <cap> <turn>", set only by the plugin; no key = the normal jumps of the game
#          flags 1 = hold jump to jump again and again, 2 = a jump does not take speed away
#          cap   = highest speed when jumping, percent of the run speed (0 = no limit)
#          turn  = degrees per second that the flight turns to where the player runs (0 = off)
#
# Run after the other patches:
#   python3 regamedll_patch/patch_teampass.py 3rdparty/ReGameDLL_CS
#   python3 regamedll_patch/patch_teampass.py --client pm_shared/pm_shared.cpp
import os
import re
import sys

MARK = '[teampass]'
FAILED = []
CRLF = {}

PM_BLOCK = r"""
// [teampass] ---- walk through team mates + bunny hop ------------------------------------------
// physinfo "tp" = hex mask of the players to walk through, "bhp" = "<flags> <cap %> <turn deg/s>".
// The server has the same code (regamedll_patch/patch_teampass.py): keep both the same.
int PM_ProneLow();
extern int g_iPronePM;

static unsigned int g_uiPassMask = 0;
static int g_iHopFlags = 0;			// 1 = hold to jump again, 2 = jumps keep the speed
static float g_flHopCap = 0.0f, g_flHopTurn = 0.0f;

// start of PM_Move
static void PM_PassReadKeys()
{
	const char *v = pmove->PM_Info_ValueForKey(pmove->physinfo, "tp");
	g_uiPassMask = (v && v[0]) ? (unsigned int)strtoul(v, nullptr, 16) : 0;

	int flags = 0, cap = 0, turn = 0;
	v = pmove->PM_Info_ValueForKey(pmove->physinfo, "bhp");

	if (v && v[0])
		sscanf(v, "%d %d %d", &flags, &cap, &turn);

	g_iHopFlags = flags;
	g_flHopCap = (cap > 0) ? (cap < 100 ? 1.0f : cap * 0.01f) : 0.0f;
	g_flHopTurn = (turn > 0) ? (float)turn : 0.0f;
}

static int PM_PassIgnore(physent_t *pe)
{
	return (pe->player >= 1 && pe->player <= 32 && (g_uiPassMask & (1u << (pe->player - 1)))) ? 1 : 0;
}

static pmtrace_t PM_PassTrace(float *start, float *end, int flags, int ignore)
{
	if (!g_uiPassMask || !pmove->PM_PlayerTraceEx)
		return pmove->PM_PlayerTrace(start, end, flags, ignore);

	return pmove->PM_PlayerTraceEx(start, end, flags, PM_PassIgnore);
}

static int PM_PassTest(float *pos, pmtrace_t *ptrace)
{
	if (!g_uiPassMask || !pmove->PM_TestPlayerPositionEx)
		return pmove->PM_TestPlayerPosition(pos, ptrace);

	return pmove->PM_TestPlayerPositionEx(pos, ptrace, PM_PassIgnore);
}

// jump key held = jump again right after landing (not out of the lying pose)
static bool PM_HopAuto()
{
	return (g_iHopFlags & 1) && !g_iPronePM && !PM_ProneLow();
}

static bool PM_HopKeepSpeed()
{
	return (g_iHopFlags & 2) != 0;
}

// instead of PM_PreventMegaBunnyJumping, which cuts to 96% of the run speed: only down to the cap
static void PM_HopCap()
{
	const float speed = sqrt(float(pmove->velocity[0] * pmove->velocity[0] + pmove->velocity[1] * pmove->velocity[1]));
	const float top = float(pmove->maxspeed) * g_flHopCap;

	if (top <= 0.0f || speed <= top)
		return;

	pmove->velocity[0] *= top / speed;
	pmove->velocity[1] *= top / speed;
}

// in the air: the flight turns to where the player runs and keeps its speed. Only with the
// forward key, so the usual strafe jumps (left / right without forward) work as always.
static void PM_HopTurn()
{
	const float fmove = pmove->cmd.forwardmove, smove = pmove->cmd.sidemove;

	if (g_flHopTurn <= 0.0f || fmove <= 0.0f || fabs(smove) > fmove || pmove->dead || pmove->waterlevel >= 2)
		return;

	const float speed = sqrt(float(pmove->velocity[0] * pmove->velocity[0] + pmove->velocity[1] * pmove->velocity[1]));

	if (speed < 50.0f)
		return;

	// forward and right are flat and normalized here
	const float wx = pmove->forward[0] * fmove + pmove->right[0] * smove;
	const float wy = pmove->forward[1] * fmove + pmove->right[1] * smove;
	const float now = atan2(float(pmove->velocity[1]), float(pmove->velocity[0]));
	const float pi = 3.14159265f;
	float d = atan2(wy, wx) - now;

	while (d > pi) d -= 2.0f * pi;
	while (d < -pi) d += 2.0f * pi;

	// looking back while flying: no turn around
	if (fabs(d) > 1.75f)
		return;

	const float step = g_flHopTurn * (pi / 180.0f) * pmove->frametime;

	if (d > step) d = step;
	if (d < -step) d = -step;

	pmove->velocity[0] = cos(now + d) * speed;
	pmove->velocity[1] = sin(now + d) * speed;
}
// [teampass] ------------------------------------------------------------------------------------
"""

PLAYER_CODE = r"""
// [teampass] ---- who walks through whom, sent as physinfo "tp" ---------------------------------
extern cvar_t teammate_pass;
extern cvar_t freeforall;

static unsigned int g_uiPassSent[MAX_CLIENTS + 1];

// 4 units more than the bodies: the positions in the movement code can be a little older
static bool Pass_Inside(entvars_t *a, entvars_t *b)
{
	for (int i = 0; i < 3; i++)
	{
		if (a->origin[i] + a->mins[i] > b->origin[i] + b->maxs[i] + 4.0f
			|| b->origin[i] + b->mins[i] > a->origin[i] + a->maxs[i] + 4.0f)
			return false;
	}

	return true;
}

void Pass_Think(CBasePlayer *pPlayer, bool force)
{
	const int idx = pPlayer->entindex();

	if (idx < 1 || idx > MAX_CLIENTS)
		return;

	const int mode = (int)teammate_pass.value;
	unsigned int mask = 0;

	if (mode > 0 && pPlayer->IsAlive())
	{
		for (int i = 1; i <= gpGlobals->maxClients && i <= 32; i++)
		{
			CBasePlayer *pOther = UTIL_PlayerByIndex(i);

			if (i == idx || !UTIL_IsValidPlayer(pOther))
				continue;

			const unsigned int bit = 1u << (i - 1);
			const bool mate = mode >= 2 || (freeforall.value <= 0.0f && pOther->m_iTeam == pPlayer->m_iTeam
				&& (pPlayer->m_iTeam == TERRORIST || pPlayer->m_iTeam == CT));

			// not a mate any more, but still inside each other: let them walk apart first
			if (mate || (!force && (g_uiPassSent[idx] & bit) && pOther->IsAlive() && Pass_Inside(pPlayer->pev, pOther->pev)))
				mask |= bit;
		}
	}

	if (!force && mask == g_uiPassSent[idx])
		return;

	g_uiPassSent[idx] = mask;

	char buf[16];
	Q_snprintf(buf, sizeof(buf), "%x", mask);
	SET_PHYSICS_KEY_VALUE(pPlayer->edict(), "tp", mask ? buf : "");
}
// [teampass] ------------------------------------------------------------------------------------
"""


def once(s, rx, fn, where, what):
    """replaces the first match of rx by fn(match); a miss is an error"""
    m = re.search(rx, s)
    if not m:
        FAILED.append('%s: %s not found' % (where, what))
        return s
    return s[:m.start()] + fn(m) + s[m.end():]


def patch_pm(s, where):
    if MARK in s:
        print('already patched:', where)
        return None

    # 1. every trace of the movement ignores the players of the mask
    s, n = re.subn(r'pmove->PM_PlayerTrace\s*\(', 'PM_PassTrace(', s)
    if n < 10:
        FAILED.append('%s: only %d PM_PlayerTrace found' % (where, n))
    s, n = re.subn(r'pmove->PM_TestPlayerPosition\s*\(', 'PM_PassTest(', s)
    if n < 4:
        FAILED.append('%s: only %d PM_TestPlayerPosition found' % (where, n))

    # 2. helpers at the top; without patch_prone.py two small stand-ins
    block = PM_BLOCK
    if '[prone]' not in s:
        block = block.replace('int PM_ProneLow();\nextern int g_iPronePM;\n', 'static int PM_ProneLow() { return 0; }\nstatic const int g_iPronePM = 0;\n')
    else:
        s = re.sub(r'\nstatic int PM_ProneLow\(\)', '\nint PM_ProneLow()', s)
    s = once(s, r'\nplayermove_t\s*\*\s*pmove\s*=[^\n]*\n', lambda m: m.group(0) + block, where, 'playermove_t *pmove')

    # 3. air turn
    s = once(s, r'\n([ \t]*)PM_AirAccelerate\s*\(\s*wishdir\s*,[^\n]*\n', lambda m: m.group(0) + '%sPM_HopTurn(); // %s\n' % (m.group(1), MARK),
             where, 'PM_AirAccelerate(wishdir')

    # 4. jump
    s = once(s, r"(//\s*don't pogo stick\s*\n\s*if\s*\(\s*pmove->oldbuttons\s*&\s*IN_JUMP)", lambda m: m.group(1) + ' && !PM_HopAuto() /* %s */' % MARK,
             where, "PM_Jump don't pogo stick")
    s = once(s, r'(//\s*In the air now\.\s*\n)([ \t]*)(pmove->onground\s*=\s*-1\s*;[^\n]*\n)',
             lambda m: m.group(0) + '\n%sif (PM_HopKeepSpeed()) // %s\n%s\tPM_HopCap();\n' % (m.group(2), MARK, m.group(2)), where, 'PM_Jump in the air now')
    s = once(s, r'\n([ \t]*)PM_PreventMegaBunnyJumping\s*\(\s*\)\s*;', lambda m: '\n%sif (!PM_HopKeepSpeed()) // %s\n%s\tPM_PreventMegaBunnyJumping();' % (m.group(1), MARK, m.group(1)),
             where, 'PM_Jump PM_PreventMegaBunnyJumping()')
    s = once(s, r'\n([ \t]*)if\s*\(\s*pmove->fuser2\s*>\s*0\.0f\s*\)', lambda m: '\n%sif (PM_HopKeepSpeed()) // %s no tired legs\n%s\tpmove->fuser2 = 0.0f;\n%s' % (m.group(1), MARK, m.group(1), m.group(0)),
             where, 'PM_Jump fuser2 > 0')
    s = once(s, r'pmove->fuser2\s*=\s*(1315\.789429f?)\s*;', lambda m: 'pmove->fuser2 = PM_HopKeepSpeed() /* %s */ ? 0.0f : %s;' % (MARK, m.group(1)), where, 'PM_Jump fuser2 = 1315')

    # 5. PM_Move
    s = once(s, r'\n([ \t]*)pmove\s*=\s*ppmove\s*;[^\n]*\n', lambda m: m.group(0) + '%sPM_PassReadKeys(); // %s\n' % (m.group(1), MARK), where, 'PM_Move pmove = ppmove')
    return s


def read(p):
    with open(p, 'r', encoding='utf-8', errors='surrogateescape', newline='') as f:
        s = f.read()
    CRLF[p] = '\r\n' in s
    return s.replace('\r\n', '\n')


def write(p, s):
    if CRLF.get(p):
        s = s.replace('\n', '\r\n')
    with open(p, 'w', encoding='utf-8', errors='surrogateescape', newline='') as f:
        f.write(s)


def finish(out):
    if FAILED:
        for f in FAILED:
            print('ERROR:', f)
        print('NOTHING written')
        sys.exit(1)
    for p, s in out.items():
        write(p, s)
        print('patched:', p)


def main():
    if len(sys.argv) > 2 and sys.argv[1] == '--client':
        s = patch_pm(read(sys.argv[2]), sys.argv[2])
        finish({sys.argv[2]: s} if s is not None else {})
        return

    root = sys.argv[1] if len(sys.argv) > 1 else '3rdparty/ReGameDLL_CS'
    out = {}

    def begin(*a):
        p = os.path.join(root, 'regamedll', *a)
        s = read(p)
        if MARK in s:
            print('already patched:', '/'.join(a))
            return p, None
        return p, s

    # 1. movement
    p = os.path.join(root, 'regamedll', 'pm_shared', 'pm_shared.cpp')
    s = patch_pm(read(p), 'pm_shared/pm_shared.cpp')
    if s is not None:
        out[p] = s

    # 2. cvar
    p, s = begin('dlls', 'game.cpp')
    if s is not None:
        s = once(s, r'\ncvar_t\s+fraglimit\s*=[^\n]*\n', lambda m: m.group(0)
                 + 'cvar_t teammate_pass = { "mp_teammate_pass", "1", FCVAR_SERVER, 0.0f, nullptr }; // %s walk through: 0 nobody, 1 team mates, 2 everybody\n' % MARK,
                 'game.cpp', 'fraglimit cvar')
        s = once(s, r'\n([ \t]*)CVAR_REGISTER\s*\(\s*&fraglimit\s*\)\s*;[^\n]*\n', lambda m: m.group(0) + '%sCVAR_REGISTER(&teammate_pass); // %s\n' % (m.group(1), MARK),
                 'game.cpp', 'CVAR_REGISTER(&fraglimit)')
        out[p] = s

    # 3. player.cpp
    p, s = begin('dlls', 'player.cpp')
    if s is not None:
        s = once(s, r'\n([ \t]*)SET_PHYSICS_KEY_VALUE\s*\(\s*edict\s*\(\s*\)\s*,\s*"hl"\s*,\s*"1"\s*\)\s*;[^\n]*\n',
                 lambda m: m.group(0) + '%sPass_Think(this, true); // %s\n' % (m.group(1), MARK), 'player.cpp', 'SET_PHYSICS_KEY_VALUE(edict(), "hl", "1")')
        s = once(s, r'void\s+EXT_FUNC\s+CBasePlayer::__API_HOOK\(PostThink\)\(\)\s*\{[^\n]*\n',
                 lambda m: m.group(0) + '\tPass_Think(this, false); // %s\n' % MARK, 'player.cpp', 'PostThink')
        s = once(s, r'#include\s+"precompiled\.h"[^\n]*\n', lambda m: m.group(0) + PLAYER_CODE, 'player.cpp', '#include "precompiled.h"')
        out[p] = s

    # 4. bots do not wait for somebody they can walk through
    p, s = begin('dlls', 'bot', 'cs_bot_pathfind.cpp')
    if s is not None:
        s = once(s, r'\nbool\s+CCSBot::IsFriendInTheWay\s*\([^)]*\)\s*const\s*\n\{[^\n]*\n',
                 lambda m: '\nextern cvar_t teammate_pass; // %s\n%s\t// %s\n\tif (teammate_pass.value >= 2.0f || (teammate_pass.value > 0.0f && freeforall.value <= 0.0f))\n\t\treturn false;\n\n' % (MARK, m.group(0).lstrip('\n'), MARK),
                 'cs_bot_pathfind.cpp', 'IsFriendInTheWay')
        out[p] = s

    finish(out)
    print('teampass patch done')


main()
