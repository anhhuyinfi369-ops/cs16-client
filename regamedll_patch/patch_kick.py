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
#   - the kicker cannot shoot for mp_kick_noshoot s; mp_kick_lock > 0 = cannot move for that
#     long (default 0: the player keeps running while kicking)
#
# Gun shove (like Left 4 Dead 2): the client sends "shove_sv" (client commands shove / vay_sung,
# touch button touch/shove). Everybody gets the user message "ShoveAnim" (player index).
# mp_shove_delay seconds later every player / hostage in front (mp_shove_range, inside
# +-mp_shove_angle degrees, not behind a wall) takes mp_shove_damage and is pushed back
# (mp_shove_push). Team mates are left alone when mp_friendlyfire is 0. Walls / glass get hit.
# Friendly fire follows mp_friendlyfire, like every other weapon.
# Cvars (server, can be changed in the console during the game):
#   mp_kick 1, mp_kick_damage 90, mp_kick_range 64, mp_kick_push 320, mp_kick_pushup 0.35,
#   mp_kick_cooldown 1.0, mp_kick_delay 0.34, mp_kick_lock 0 (0 = kick while running),
#   mp_kick_noshoot 0.6, mp_kick_hitgroups 0 (0 = the same damage everywhere, 1 = like the knife)
#   mp_shove 1, mp_shove_damage 50, mp_shove_range 72, mp_shove_angle 50, mp_shove_push 650,
#   mp_shove_pushup 0.3, mp_shove_cooldown 0.7, mp_shove_delay 0.1, mp_shove_noshoot 0.45,
#   mp_shove_hitgroups 0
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
int gmsgShoveAnim = 0;
static float g_flKickNext[MAX_CLIENTS + 1];	// time of the next allowed kick
static float g_flKickHit[MAX_CLIENTS + 1];	// time the leg hits, 0 = no kick going on
static float g_flKickLock[MAX_CLIENTS + 1];	// the kicker cannot move until this time, 0 = free
static float g_flShoveNext[MAX_CLIENTS + 1];	// time of the next allowed shove
static float g_flShoveHit[MAX_CLIENTS + 1];	// time the gun hits, 0 = no shove going on
extern cvar_t kick_allow;
extern cvar_t kick_damage;
extern cvar_t kick_range;
extern cvar_t kick_push;
extern cvar_t kick_cooldown;
extern cvar_t kick_delay;
extern cvar_t kick_lock;
extern cvar_t kick_pushup;
extern cvar_t kick_noshoot;
extern cvar_t kick_hitgroups;
extern cvar_t shove_pushup;
extern cvar_t shove_noshoot;
extern cvar_t shove_hitgroups;
extern cvar_t shove_allow;
extern cvar_t shove_damage;
extern cvar_t shove_range;
extern cvar_t shove_angle;
extern cvar_t shove_push;
extern cvar_t shove_cooldown;
extern cvar_t shove_delay;

// knock back: the part of the victim's speed that goes against the push is taken away first
// (somebody running at you still flies back), then the push and a little up is added
static void Kick_Knockback(CBaseEntity *pEnt, Vector dir, float speed, float up)
{
	dir.z = 0.0f;

	if (speed <= 0.0f || dir.Length() < 0.01f)
		return;

	dir = dir.Normalize();

	Vector vel = pEnt->pev->velocity;
	float along = vel.x * dir.x + vel.y * dir.y;

	if (along < 0.0f)
	{
		vel.x -= dir.x * along;
		vel.y -= dir.y * along;
	}

	vel.x += dir.x * speed;
	vel.y += dir.y * speed;

	if (vel.z < 0.0f)
		vel.z = 0.0f;

	if (up < 0.0f)
		up = 0.0f;

	vel.z += speed * up;
	pEnt->pev->velocity = vel;
	pEnt->pev->flags &= ~FL_ONGROUND;
}

static void Kick_Reset(edict_t *pEntity)
{
	int idx = ENTINDEX(pEntity);

	if (idx >= 1 && idx <= MAX_CLIENTS)
	{
		g_flKickNext[idx] = 0.0f;
		g_flKickHit[idx] = 0.0f;
		g_flKickLock[idx] = 0.0f;
		g_flShoveNext[idx] = 0.0f;
		g_flShoveHit[idx] = 0.0f;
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
	if (kick_noshoot.value > 0.0f)
		pPlayer->m_flNextAttack = UTIL_WeaponTimeBase() + kick_noshoot.value;

	// no moving while kicking (stand still on the ground, keep falling in the air)
	if (kick_lock.value > 0.0f)
	{
		g_flKickLock[idx] = gpGlobals->time + kick_lock.value;
		pPlayer->pev->maxspeed = 1.0f;

		if (pPlayer->pev->flags & FL_ONGROUND)
		{
			pPlayer->pev->velocity.x = 0.0f;
			pPlayer->pev->velocity.y = 0.0f;
		}
	}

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

	// mp_kick_hitgroups 0: the same damage wherever the foot lands (head / legs x1)
	if (kick_hitgroups.value == 0.0f && pEntity->IsPlayer())
		tr.iHitgroup = HITGROUP_GENERIC;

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

		// push the victim back (and a little up so the ground does not stop it);
		// team mates are not pushed when mp_friendlyfire is 0
		bool mate = pEntity->IsPlayer() && CVAR_GET_FLOAT("mp_friendlyfire") == 0.0f
			&& g_pGameRules->PlayerRelationship(pPlayer, pEntity) == GR_TEAMMATE;

		if (pEntity->IsAlive() && !mate)
			Kick_Knockback(pEntity, gpGlobals->v_forward, kick_push.value, kick_pushup.value);
	}
	else
	{
		TEXTURETYPE_PlaySound(&tr, vecSrc, vecSrc + (vecEnd - vecSrc) * 2, BULLET_PLAYER_CROWBAR);
	}
}

// ---- gun shove (like Left 4 Dead 2) ---------------------------------------------------------
static void Shove_Command(CBasePlayer *pPlayer)
{
	if (shove_allow.value == 0.0f)
	{
		ClientPrint(pPlayer->pev, HUD_PRINTCONSOLE, "Shove is disabled on this server (mp_shove 0)\n");
		return;
	}

	if (!pPlayer->IsAlive() || pPlayer->pev->deadflag != DEAD_NO)
		return;

	if (pPlayer->m_iTeam != TERRORIST && pPlayer->m_iTeam != CT)
		return;

	if (CSGameRules() && CSGameRules()->IsFreezePeriod())
		return;

	int idx = pPlayer->entindex();

	if (idx < 1 || idx > MAX_CLIENTS || gpGlobals->time < g_flShoveNext[idx])
		return;

	// not in the middle of a kick
	if (g_flKickHit[idx] > 0.0f || (g_flKickLock[idx] > 0.0f && gpGlobals->time < g_flKickLock[idx]))
		return;

	float cooldown = (shove_cooldown.value > 0.2f) ? shove_cooldown.value : 0.2f;
	float delay = (shove_delay.value > 0.0f) ? shove_delay.value : 0.0f;

	g_flShoveNext[idx] = gpGlobals->time + cooldown;
	g_flShoveHit[idx] = gpGlobals->time + delay + 0.001f;

	// no shooting while the gun swings
	if (shove_noshoot.value > 0.0f)
		pPlayer->m_flNextAttack = UTIL_WeaponTimeBase() + shove_noshoot.value;

	if (gmsgShoveAnim)
	{
		// 2nd byte: cooldown in 1/20 s, so the client knows when it may swing again
		int cd = (int)(cooldown * 20.0f + 0.5f);

		MESSAGE_BEGIN(MSG_ALL, gmsgShoveAnim);
		WRITE_BYTE(idx);
		WRITE_BYTE(cd > 255 ? 255 : cd);
		MESSAGE_END();
	}
}

static void Shove_Hit(CBasePlayer *pPlayer)
{
	Vector angles = pPlayer->pev->v_angle;

	if (angles.x > 35.0f) angles.x = 35.0f;
	if (angles.x < -35.0f) angles.x = -35.0f;

	UTIL_MakeVectors(angles);

	const Vector fwd = gpGlobals->v_forward;
	const Vector vecSrc = pPlayer->GetGunPosition();
	const float range = (shove_range.value > 16.0f) ? shove_range.value : 16.0f;
	float ang = shove_angle.value;

	if (ang < 5.0f) ang = 5.0f;
	if (ang > 90.0f) ang = 90.0f;

	const float cosMax = cos(ang * (M_PI / 180.0));
	const bool ff = CVAR_GET_FLOAT("mp_friendlyfire") != 0.0f;
	bool hitAny = false;
	CBaseEntity *pEnt = nullptr;

	// everybody in a wide arc in front, like the L4D2 shove
	while ((pEnt = UTIL_FindEntityInSphere(pEnt, vecSrc, range + 16.0f)) != nullptr)
	{
		if (pEnt == pPlayer || pEnt->pev->takedamage == DAMAGE_NO || !pEnt->IsAlive())
			continue;

		if (!pEnt->IsPlayer() && !pEnt->MyMonsterPointer())
			continue;

		if (pEnt->IsPlayer() && !ff && g_pGameRules->PlayerRelationship(pPlayer, pEnt) == GR_TEAMMATE)
			continue;

		Vector target = pEnt->Center();
		Vector d = target - vecSrc;
		float len = d.Length();

		if (len < 0.01f || len > range + 16.0f)
			continue;

		if (len > 24.0f && DotProduct(d * (1.0f / len), fwd) < cosMax)
			continue;

		TraceResult tr;
		UTIL_TraceLine(vecSrc, target, dont_ignore_monsters, pPlayer->edict(), &tr);

		if (tr.pHit != pEnt->edict())
		{
			if (tr.flFraction < 1.0f)
				continue; // a wall or somebody else in between

			// the line went between the hit boxes: count it as a body hit
			tr.pHit = pEnt->edict();
			tr.iHitgroup = HITGROUP_CHEST;
			tr.vecEndPos = target;
			tr.flFraction = 0.99f;
		}

		Vector dir = d * (1.0f / len);

		// mp_shove_hitgroups 0: always the full mp_shove_damage (no x0.75 legs / x1.25 stomach)
		if (shove_hitgroups.value == 0.0f && pEnt->IsPlayer())
			tr.iHitgroup = HITGROUP_GENERIC;

		ClearMultiDamage();
		pEnt->TraceAttack(pPlayer->pev, shove_damage.value, dir, &tr, (DMG_NEVERGIB | DMG_BULLET));
		ApplyMultiDamage(pPlayer->pev, pPlayer->pev);
		hitAny = true;

		// push back hard, away from the shover, a little up so the ground does not stop it
		if (pEnt->IsAlive())
			Kick_Knockback(pEnt, dir + fwd, shove_push.value, shove_pushup.value);
	}

	if (hitAny)
	{
		EMIT_SOUND(pPlayer->edict(), CHAN_ITEM, RANDOM_LONG(0, 1) ? "weapons/knife_hit1.wav" : "weapons/knife_hit3.wav", VOL_NORM, ATTN_NORM);
		return;
	}

	// nobody: hit what is straight ahead (walls make a sound, glass breaks)
	TraceResult tr;
	Vector vecEnd = vecSrc + fwd * range;

	UTIL_TraceLine(vecSrc, vecEnd, dont_ignore_monsters, pPlayer->edict(), &tr);

	if (tr.flFraction >= 1.0f || !tr.pHit)
	{
		EMIT_SOUND_DYN(pPlayer->edict(), CHAN_ITEM, RANDOM_LONG(0, 1) ? "weapons/knife_slash1.wav" : "weapons/knife_slash2.wav", VOL_NORM, ATTN_NORM, 0, 70);
		return;
	}

	CBaseEntity *pHit = CBaseEntity::Instance(tr.pHit);

	if (pHit && pHit->pev->takedamage != DAMAGE_NO)
	{
		ClearMultiDamage();
		pHit->TraceAttack(pPlayer->pev, shove_damage.value, fwd, &tr, (DMG_NEVERGIB | DMG_CLUB));
		ApplyMultiDamage(pPlayer->pev, pPlayer->pev);
	}

	TEXTURETYPE_PlaySound(&tr, vecSrc, vecSrc + (vecEnd - vecSrc) * 2, BULLET_PLAYER_CROWBAR);
}

// every frame for every player (CBasePlayer::PostThink)
void Kick_Think(CBasePlayer *pPlayer)
{
	int idx = pPlayer->entindex();

	if (idx < 1 || idx > MAX_CLIENTS)
		return;

	const bool alive = pPlayer->IsAlive() != FALSE;

	// movement lock while kicking
	if (g_flKickLock[idx] > 0.0f)
	{
		if (!alive || gpGlobals->time >= g_flKickLock[idx])
		{
			g_flKickLock[idx] = 0.0f;

			if (alive)
				pPlayer->ResetMaxSpeed();
		}
		else if (pPlayer->pev->maxspeed > 1.0f)
			pPlayer->pev->maxspeed = 1.0f; // a weapon switch resets the speed: keep it locked
	}

	if (g_flKickHit[idx] > 0.0f)
	{
		if (!alive)
			g_flKickHit[idx] = 0.0f;
		else if (gpGlobals->time >= g_flKickHit[idx])
		{
			g_flKickHit[idx] = 0.0f;
			Kick_Hit(pPlayer);
		}
	}

	if (g_flShoveHit[idx] > 0.0f)
	{
		if (!alive)
			g_flShoveHit[idx] = 0.0f;
		else if (gpGlobals->time >= g_flShoveHit[idx])
		{
			g_flShoveHit[idx] = 0.0f;
			Shove_Hit(pPlayer);
		}
	}
}
''' % {'M': MARK}
        s = s[:m.end()] + code + s[m.end():]

        m = re.search(r'\n([ \t]*)gmsgItemStatus\s*=\s*REG_USER_MSG\s*\(\s*"ItemStatus"\s*,\s*1\s*\)\s*;[^\n]*\n', s)
        if not m:
            fail('client.cpp: REG_USER_MSG("ItemStatus") not found')
        else:
            s = s[:m.end()] + '%sgmsgKickAnim = REG_USER_MSG("KickAnim", 1); // %s\n%sgmsgShoveAnim = REG_USER_MSG("ShoveAnim", 1); // %s\n' % (m.group(1), MARK, m.group(1), MARK) + s[m.end():]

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

	if (FStrEq(pcmd, "shove_sv")) // %s
	{
		Shove_Command(pPlayer);
		return;
	}
''' % (MARK, MARK) + s[m.end():]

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
              ('kick_damage', 'mp_kick_damage', '90', 'kick damage'),
              ('kick_range', 'mp_kick_range', '64', 'reach in units (knife 48)'),
              ('kick_push', 'mp_kick_push', '320', 'push back speed, 0 = none'),
              ('kick_cooldown', 'mp_kick_cooldown', '1.0', 'seconds between kicks'),
              ('kick_delay', 'mp_kick_delay', '0.34', 'seconds from the start to the hit'),
              ('kick_lock', 'mp_kick_lock', '0', 'seconds the kicker cannot move, 0 = can kick while running'),
              ('kick_pushup', 'mp_kick_pushup', '0.35', 'kick: upward push = mp_kick_push x this'),
              ('kick_noshoot', 'mp_kick_noshoot', '0.6', 'kick: seconds the kicker cannot shoot'),
              ('kick_hitgroups', 'mp_kick_hitgroups', '0', 'kick: 0 = same damage everywhere, 1 = like the knife (head x4)'),
              ('shove_allow', 'mp_shove', '1', '0 = no gun shove'),
              ('shove_damage', 'mp_shove_damage', '50', 'shove damage'),
              ('shove_range', 'mp_shove_range', '72', 'shove reach in units'),
              ('shove_angle', 'mp_shove_angle', '50', 'shove arc, degrees to each side'),
              ('shove_push', 'mp_shove_push', '650', 'shove push back speed, 0 = none'),
              ('shove_pushup', 'mp_shove_pushup', '0.3', 'shove: upward push = mp_shove_push x this'),
              ('shove_cooldown', 'mp_shove_cooldown', '0.7', 'seconds between shoves'),
              ('shove_delay', 'mp_shove_delay', '0.1', 'seconds from the press to the hit'),
              ('shove_noshoot', 'mp_shove_noshoot', '0.45', 'shove: seconds the shover cannot shoot'),
              ('shove_hitgroups', 'mp_shove_hitgroups', '0', 'shove: 0 = same damage everywhere, 1 = hit groups')]
        decl = ''.join('cvar_t %s = { "%s", "%s", FCVAR_SERVER, 0.0f, nullptr }; // %s %s\n' % (v, n, d, MARK, c) for v, n, d, c in cv)
        reg = ''.join('%sCVAR_REGISTER(&%s); // %s\n' % (m2.group(1), v, MARK) for v, n, d, c in cv)
        s = s[:m.end()] + decl + s[m.end():m2.end()] + reg + s[m2.end():]
        write(p, s)
        print('patched (mp_kick*, mp_shove*): dlls/game.cpp')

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
