#!/usr/bin/env python3
# [kick] Kick skill: a kick that hurts like the knife (server, ReGameDLL).
#
# The client sends "kick_sv" (client commands kick_attack / da_chan, touch button touch/kick).
# The server:
#   - checks: alive, in a team, not in freeze time, cooldown (mp_kick_cooldown)
#   - tells every client to play the kick motion on that player (user message "KickAnim")
#   - mp_kick_delay seconds later (when the leg is out) traces forward from the chest, like the
#     knife (line, then hull): hit = damage mp_kick_damage (hit groups / armor like the knife:
#     a kick to the head does more), the victim is pushed back (mp_kick_push);
#     walls / breakables get hit too (glass breaks)
#   - the kicker cannot shoot for 0.6 s
# Friendly fire follows mp_friendlyfire, like every other weapon.
# Cvars: mp_kick 1, mp_kick_damage 35, mp_kick_range 64, mp_kick_push 320,
#        mp_kick_cooldown 1.0, mp_kick_delay 0.32
#
# Run after the other patches:
#   python3 regamedll_patch/patch_kick.py 3rdparty/ReGameDLL_CS
import os
import re
import sys

root = sys.argv[1] if len(sys.argv) > 1 else '3rdparty/ReGameDLL_CS'
MARK = '[kick]'
FAILED = []
FILE_FAILS = [0]
CRLF = {}


def path(*p):
    return os.path.join(root, 'regamedll', *p)


def read(p):
    with open(p, 'r', encoding='utf-8', errors='surrogateescape', newline='') as f:
        s = f.read()
    CRLF[p] = '\r\n' in s
    return s.replace('\r\n', '\n')


def write(p, s):
    if len(FAILED) != FILE_FAILS[0]:
        print('NOT written (errors):', os.path.relpath(p, root))
        return
    if CRLF.get(p):
        s = s.replace('\n', '\r\n')
    with open(p, 'w', encoding='utf-8', errors='surrogateescape', newline='') as f:
        f.write(s)


def fail(msg):
    print('ERROR:', msg)
    FAILED.append(msg)


def begin(p):
    FILE_FAILS[0] = len(FAILED)
    s = read(p)
    if MARK in s:
        print('already patched:', os.path.relpath(p, root))
        return None
    return s


# ---------------------------------------------------------------------------------------
# 1. client.cpp: kick code, user message, command kick_sv
# ---------------------------------------------------------------------------------------
p = path('dlls', 'client.cpp')
s = begin(p)
if s is not None:
    m = re.search(r'\nint\s+gmsgItemStatus\s*=\s*0\s*;[^\n]*\n', s)
    if not m:
        fail('client.cpp: gmsgItemStatus not found')
    else:
        code = r'''
// %(M)s ---- kick skill ------------------------------------------------------------------------
int gmsgKickAnim = 0;
static float g_flKickNext[MAX_CLIENTS + 1];	// time of the next allowed kick
static float g_flKickHit[MAX_CLIENTS + 1];	// time the leg hits, 0 = no kick going on
extern cvar_t kick_allow;
extern cvar_t kick_damage;
extern cvar_t kick_range;
extern cvar_t kick_push;
extern cvar_t kick_cooldown;
extern cvar_t kick_delay;

static void Kick_Reset(edict_t *pEntity)
{
	int idx = ENTINDEX(pEntity);

	if (idx >= 1 && idx <= MAX_CLIENTS)
	{
		g_flKickNext[idx] = 0.0f;
		g_flKickHit[idx] = 0.0f;
	}
}

static void Kick_Command(CBasePlayer *pPlayer)
{
	if (kick_allow.value == 0.0f)
	{
		ClientPrint(pPlayer->pev, HUD_PRINTCONSOLE, "Kick is disabled on this server (mp_kick 0)\n");
		return;
	}

	if (!pPlayer->IsAlive() || pPlayer->pev->deadflag != DEAD_NO)
		return;

	if (pPlayer->m_iTeam != TERRORIST && pPlayer->m_iTeam != CT)
		return;

	if (CSGameRules() && CSGameRules()->IsFreezePeriod())
		return;

	int idx = pPlayer->entindex();

	if (idx < 1 || idx > MAX_CLIENTS || gpGlobals->time < g_flKickNext[idx])
		return;

	float cooldown = (kick_cooldown.value > 0.2f) ? kick_cooldown.value : 0.2f;
	float delay = (kick_delay.value > 0.0f) ? kick_delay.value : 0.0f;

	g_flKickNext[idx] = gpGlobals->time + cooldown;
	g_flKickHit[idx] = gpGlobals->time + delay + 0.001f;

	// no shooting while the leg is out
	pPlayer->m_flNextAttack = UTIL_WeaponTimeBase() + 0.6f;

	// everybody plays the kick motion on this player
	if (gmsgKickAnim)
	{
		MESSAGE_BEGIN(MSG_ALL, gmsgKickAnim);
		WRITE_BYTE(idx);
		MESSAGE_END();
	}
}

// the leg is out: trace like the knife, from the hips
static void Kick_Hit(CBasePlayer *pPlayer)
{
	TraceResult tr;
	Vector angles = pPlayer->pev->v_angle;

	if (angles.x > 25.0f) angles.x = 25.0f;
	if (angles.x < -25.0f) angles.x = -25.0f;

	UTIL_MakeVectors(angles);

	Vector vecSrc = pPlayer->pev->origin + pPlayer->pev->view_ofs * 0.75f; // chest: the high kick hits the chest or head
	Vector vecEnd = vecSrc + gpGlobals->v_forward * ((kick_range.value > 16.0f) ? kick_range.value : 16.0f);

	UTIL_TraceLine(vecSrc, vecEnd, dont_ignore_monsters, pPlayer->edict(), &tr);

	if (tr.flFraction >= 1.0f)
	{
		UTIL_TraceHull(vecSrc, vecEnd, dont_ignore_monsters, head_hull, pPlayer->edict(), &tr);

		if (tr.flFraction < 1.0f)
		{
			CBaseEntity *pHit = CBaseEntity::Instance(tr.pHit);

			if (!pHit || pHit->IsBSPModel())
				FindHullIntersection(vecSrc, tr, VEC_DUCK_HULL_MIN, VEC_DUCK_HULL_MAX, pPlayer->edict());

			vecEnd = tr.vecEndPos;
		}
	}

	if (tr.flFraction >= 1.0f || !tr.pHit)
	{
		// miss
		EMIT_SOUND_DYN(pPlayer->edict(), CHAN_ITEM, RANDOM_LONG(0, 1) ? "weapons/knife_slash1.wav" : "weapons/knife_slash2.wav", VOL_NORM, ATTN_NORM, 0, 80);
		return;
	}

	CBaseEntity *pEntity = CBaseEntity::Instance(tr.pHit);

	if (!pEntity)
		return;

	ClearMultiDamage();
	pEntity->TraceAttack(pPlayer->pev, kick_damage.value, gpGlobals->v_forward, &tr, (DMG_NEVERGIB | DMG_BULLET));
	ApplyMultiDamage(pPlayer->pev, pPlayer->pev);

	if (pEntity->IsPlayer() || pEntity->Classify() == CLASS_PLAYER || pEntity->MyMonsterPointer())
	{
		switch (RANDOM_LONG(0, 3))
		{
			case 0: EMIT_SOUND(pPlayer->edict(), CHAN_ITEM, "weapons/knife_hit1.wav", VOL_NORM, ATTN_NORM); break;
			case 1: EMIT_SOUND(pPlayer->edict(), CHAN_ITEM, "weapons/knife_hit2.wav", VOL_NORM, ATTN_NORM); break;
			case 2: EMIT_SOUND(pPlayer->edict(), CHAN_ITEM, "weapons/knife_hit3.wav", VOL_NORM, ATTN_NORM); break;
			default: EMIT_SOUND(pPlayer->edict(), CHAN_ITEM, "weapons/knife_hit4.wav", VOL_NORM, ATTN_NORM); break;
		}

		// push the victim back (and a little up so the ground does not stop it)
		if (pEntity->IsAlive() && kick_push.value > 0.0f)
		{
			Vector dir = gpGlobals->v_forward;
			dir.z = 0.0f;

			if (dir.Length() > 0.01f)
			{
				dir = dir.Normalize();
				pEntity->pev->velocity = pEntity->pev->velocity + dir * kick_push.value;
				pEntity->pev->velocity.z += kick_push.value * 0.35f;
				pEntity->pev->flags &= ~FL_ONGROUND;
			}
		}
	}
	else
	{
		TEXTURETYPE_PlaySound(&tr, vecSrc, vecSrc + (vecEnd - vecSrc) * 2, BULLET_PLAYER_CROWBAR);
	}
}

// every frame for every player (CBasePlayer::PostThink)
void Kick_Think(CBasePlayer *pPlayer)
{
	int idx = pPlayer->entindex();

	if (idx < 1 || idx > MAX_CLIENTS || g_flKickHit[idx] <= 0.0f)
		return;

	if (!pPlayer->IsAlive())
	{
		g_flKickHit[idx] = 0.0f;
		return;
	}

	if (gpGlobals->time >= g_flKickHit[idx])
	{
		g_flKickHit[idx] = 0.0f;
		Kick_Hit(pPlayer);
	}
}
''' % {'M': MARK}
        s = s[:m.end()] + code + s[m.end():]

        m = re.search(r'\n([ \t]*)gmsgItemStatus\s*=\s*REG_USER_MSG\s*\(\s*"ItemStatus"\s*,\s*1\s*\)\s*;[^\n]*\n', s)
        if not m:
            fail('client.cpp: REG_USER_MSG("ItemStatus") not found')
        else:
            s = s[:m.end()] + '%sgmsgKickAnim = REG_USER_MSG("KickAnim", 1); // %s\n' % (m.group(1), MARK) + s[m.end():]

        m = re.search(r'void\s+EXT_FUNC\s+InternalCommand\s*\(\s*edict_t\s*\*\s*pEntity\s*,\s*const\s+char\s*\*\s*pcmd\s*,\s*const\s+char\s*\*\s*parg1\s*\)\s*\{.*?GetClassPtr<CCSPlayer>\(\(CBasePlayer\s*\*\)pev\)\s*;[^\n]*\n', s, re.S)
        if not m:
            fail('client.cpp: InternalCommand not found')
        else:
            s = s[:m.end()] + '''
	if (FStrEq(pcmd, "kick_sv")) // %s
	{
		Kick_Command(pPlayer);
		return;
	}
''' % MARK + s[m.end():]

        m = re.search(r'void\s+EXT_FUNC\s+ClientPutInServer\s*\(\s*edict_t\s*\*\s*pEntity\s*\)\s*\{[^\n]*\n', s)
        if not m:
            fail('client.cpp: ClientPutInServer not found')
        else:
            s = s[:m.end()] + '\tKick_Reset(pEntity); // %s\n' % MARK + s[m.end():]

        write(p, s)
        print('patched: dlls/client.cpp')

# ---------------------------------------------------------------------------------------
# 2. game.cpp: cvars
# ---------------------------------------------------------------------------------------
p = path('dlls', 'game.cpp')
s = begin(p)
if s is not None:
    m = re.search(r'\ncvar_t\s+fraglimit\s*=[^\n]*\n', s)
    m2 = re.search(r'\n([ \t]*)CVAR_REGISTER\s*\(\s*&fraglimit\s*\)\s*;[^\n]*\n', s)
    if not m or not m2:
        fail('game.cpp: fraglimit cvar not found')
    else:
        cv = [('kick_allow', 'mp_kick', '1', '0 = no kick'),
              ('kick_damage', 'mp_kick_damage', '35', 'damage (body; head x4 like the knife)'),
              ('kick_range', 'mp_kick_range', '64', 'reach in units (knife 48)'),
              ('kick_push', 'mp_kick_push', '320', 'push back speed, 0 = none'),
              ('kick_cooldown', 'mp_kick_cooldown', '1.0', 'seconds between kicks'),
              ('kick_delay', 'mp_kick_delay', '0.32', 'seconds from the start to the hit')]
        decl = ''.join('cvar_t %s = { "%s", "%s", FCVAR_SERVER, 0.0f, nullptr }; // %s %s\n' % (v, n, d, MARK, c) for v, n, d, c in cv)
        reg = ''.join('%sCVAR_REGISTER(&%s); // %s\n' % (m2.group(1), v, MARK) for v, n, d, c in cv)
        s = s[:m.end()] + decl + s[m.end():m2.end()] + reg + s[m2.end():]
        write(p, s)
        print('patched (mp_kick*): dlls/game.cpp')

# ---------------------------------------------------------------------------------------
# 3. player.cpp: Kick_Think every frame
# ---------------------------------------------------------------------------------------
p = path('dlls', 'player.cpp')
s = begin(p)
if s is not None:
    m = re.search(r'void\s+EXT_FUNC\s+CBasePlayer::__API_HOOK\(PostThink\)\(\)\s*\{[^\n]*\n', s)
    if not m:
        fail('player.cpp: PostThink not found')
    else:
        s = s[:m.start()] + 'void Kick_Think(CBasePlayer *pPlayer); // %s\n\n' % MARK + s[m.start():m.end()] + '\tKick_Think(this); // %s\n' % MARK + s[m.end():]
        write(p, s)
        print('patched (Kick_Think): dlls/player.cpp')

if FAILED:
    print('kick patch FAILED:', len(FAILED), 'error(s)')
    sys.exit(1)
print('kick patch done')
