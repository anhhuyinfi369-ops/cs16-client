#!/usr/bin/env python3
# [portal] Teleport gate skill (server, ReGameDLL).
#
# Hold the skill button (client +portal / -portal, touch button touch/portal):
#   press   : client sends "portal_sv 1"
#             - gate 1 (blue sprite) appears where the player stands
#             - the player becomes invisible (nobody receives him, bots do not see him, no
#               footstep sounds), runs fast (mp_portal_speed), jumps high (mp_portal_gravity),
#               can duck, can NOT shoot / slash / throw / kick / shove
#             - the server records the path he walks
#   release : client sends "portal_sv 0" (or mp_portal_maxtime seconds have passed)
#             - gate 2 (orange sprite) appears where he is now, he is back to normal
#             - the skill can be used again after mp_portal_cooldown seconds (10)
#             - the gates stay mp_portal_life seconds (60), or until the next use of the skill
#               (the old pair is removed when a new gate 1 is made), or until the round ends
#   bodies  : while in the skill (making the gates or being pulled) you walk through other
#             players and they walk through you; no fall damage
#   gates   : anybody (the owner too, any team, bots too) who walks into gate 1 becomes
#             invisible, cannot attack and is pulled along the recorded path, faster
#             (mp_portal_travel_speed), out of gate 2. Gate 2 works the other way round
#             (the path backwards, out of gate 1). After coming out you must step away from
#             the gate before it takes you again.
#
# The client gets the user message "PortalState" (byte: 0 normal, 1 making the gate,
# 2 pulled in through gate 1, 3 pulled in through gate 2) for the screen effects, to make the weapon in the hands 50% see-through and to turn off
# movement prediction while being pulled (smooth camera).
#
# Cvars: mp_portal 1, mp_portal_cooldown 10, mp_portal_life 60, mp_portal_speed 400,
#        mp_portal_travel_speed 700, mp_portal_gravity 0.45, mp_portal_maxtime 8,
#        mp_portal_radius 32, mp_portal_back 1 (orange gate -> blue gate; exists only in v5+)
# Sprites (in the game folder, cs16client-extras): sprites/portal_in.spr, sprites/portal_out.spr
# (if missing, the gates still work, they are just not drawn).
#
# Run after the other patches (after patch_kick.py if you use it: kick and shove are blocked
# while the skill is active):
#   python3 regamedll_patch/patch_portal.py 3rdparty/ReGameDLL_CS
import os
import re
import sys

root = sys.argv[1] if len(sys.argv) > 1 else '3rdparty/ReGameDLL_CS'
MARK = '[portal]'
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


CODE = r'''
// %(M)s ---- teleport gate skill ------------------------------------------------------------
#include "effects.h"

int gmsgPortalState = 0;

#define PORTAL_MAXPTS     512      // recorded path points
#define PORTAL_STEP       16.0f    // a point every 16 units
#define PORTAL_SPR_IN     "sprites/portal_in.spr"
#define PORTAL_SPR_OUT    "sprites/portal_out.spr"
#define PORTAL_SND_OPEN   "debris/beamstart1.wav"
#define PORTAL_SND_TRAVEL "debris/beamstart2.wav"

extern cvar_t portal_allow;
extern cvar_t portal_cooldown;
extern cvar_t portal_life;
extern cvar_t portal_speed;
extern cvar_t portal_travel_speed;
extern cvar_t portal_gravity;
extern cvar_t portal_maxtime;
extern cvar_t portal_radius;
extern cvar_t portal_back;

enum { PORTAL_NONE = 0, PORTAL_MAKING = 1, PORTAL_TRAVEL = 2, PORTAL_TRAVEL_BACK = 3 };

struct portal_pair_t
{
	bool active;          // gate 1 exists
	bool done;            // gate 2 exists too (the path is finished)
	float createTime;
	float dieTime;
	Vector a, b;
	EHANDLE sprA, sprB;
	bool endDuck;         // the owner was ducking at gate 2
	bool startDuck;       // ... at gate 1
	int numPts;
	Vector pts[PORTAL_MAXPTS];
};

struct portal_player_t
{
	int state;
	float stateStart;
	float nextUse;        // cooldown
	float makeEnd;        // auto release
	float lastThink;
	float noEnterUntil;   // just came out of a gate: do not enter again right away
	bool waitLeave;       // ... and not before stepping away from leavePos
	Vector leavePos;
	bool setNotarget;     // we set FL_NOTARGET (leave it alone if it was there before)
	// being pulled
	int trNum, trIdx;
	bool trDuck;
	Vector trDir;
	Vector trPts[PORTAL_MAXPTS];
};

static portal_pair_t g_portalPair[MAX_CLIENTS + 1];
static portal_player_t g_portalPl[MAX_CLIENTS + 1];
static bool g_portalSprIn = false, g_portalSprOut = false;
static float g_portalGlobalTime = -1.0f;

static bool Portal_FileExists(const char *name)
{
	int len = 0;
	byte *data = LOAD_FILE_FOR_ME((char *)name, &len);

	if (!data)
		return false;

	FREE_FILE(data);
	return len > 0;
}

void Portal_Precache()
{
	// new map: forget everything from the last map (the entities are gone already)
	for (int i = 0; i <= MAX_CLIENTS; i++)
	{
		g_portalPair[i].sprA = nullptr;
		g_portalPair[i].sprB = nullptr;
		g_portalPair[i].active = false;
		g_portalPair[i].done = false;
		g_portalPair[i].numPts = 0;
		g_portalPl[i].state = PORTAL_NONE;
		g_portalPl[i].nextUse = 0.0f;
		g_portalPl[i].noEnterUntil = 0.0f;
		g_portalPl[i].waitLeave = false;
		g_portalPl[i].setNotarget = false;
	}

	g_portalGlobalTime = -1.0f;

	g_portalSprIn = Portal_FileExists(PORTAL_SPR_IN);
	g_portalSprOut = Portal_FileExists(PORTAL_SPR_OUT);

	if (g_portalSprIn) PRECACHE_MODEL(PORTAL_SPR_IN);
	else ALERT(at_console, "portal: %%s not found, gates are not drawn\n", PORTAL_SPR_IN);

	if (g_portalSprOut) PRECACHE_MODEL(PORTAL_SPR_OUT);
	else ALERT(at_console, "portal: %%s not found, gates are not drawn\n", PORTAL_SPR_OUT);

	// screen effect sprites of the client (portal_skill.cpp): precached so every client has them
	static const char *fx[] = { "sprites/portal_fx_in.spr", "sprites/portal_fx_out.spr", "sprites/portal_tunnel.spr" };

	for (int i = 0; i < 3; i++)
	{
		if (Portal_FileExists(fx[i]))
			PRECACHE_MODEL((char *)fx[i]);
	}

	PRECACHE_SOUND(PORTAL_SND_OPEN);
	PRECACHE_SOUND(PORTAL_SND_TRAVEL);
}

static float Portal_Speed(cvar_t &cv, float def, float lo, float hi)
{
	float v = cv.value;

	if (v <= 0.0f) v = def;
	if (v < lo) v = lo;
	if (v > hi) v = hi;

	return v;
}

static void Portal_SendState(CBasePlayer *pPlayer, int state)
{
	if (!gmsgPortalState || !pPlayer || pPlayer->IsBot())
		return;

	MESSAGE_BEGIN(MSG_ONE, gmsgPortalState, nullptr, pPlayer->pev);
	WRITE_BYTE(state);
	MESSAGE_END();
}

static CSprite *Portal_MakeSprite(bool in, const Vector &origin)
{
	if (in ? !g_portalSprIn : !g_portalSprOut)
		return nullptr;

	CSprite *spr = CSprite::SpriteCreate(in ? PORTAL_SPR_IN : PORTAL_SPR_OUT, origin, FALSE);

	if (!spr)
		return nullptr;

	spr->SetTransparency(kRenderTransAdd, 255, 255, 255, 255, kRenderFxNone);
	spr->SetScale(1.0f);
	spr->pev->framerate = 15.0f;
	spr->TurnOn();
	return spr;
}

// a gate made in the air (high jump) is moved down to the floor, so walking into it works
static Vector Portal_Ground(CBasePlayer *pPlayer, const Vector &org)
{
	TraceResult tr;
	const bool duck = (pPlayer->pev->flags & FL_DUCKING) != 0;

	UTIL_TraceHull(org, org - Vector(0, 0, 512), ignore_monsters, duck ? head_hull : human_hull, pPlayer->edict(), &tr);

	if (tr.fStartSolid || tr.fAllSolid || tr.flFraction >= 1.0f)
		return org;

	Vector g = tr.vecEndPos;

	// gates are compared with standing players: put the gate at standing height
	if (duck)
		g.z += 18.0f;

	return g;
}

static void Portal_RemovePair(int idx)
{
	portal_pair_t &pr = g_portalPair[idx];

	if (pr.sprA.IsValid()) UTIL_Remove(pr.sprA);
	if (pr.sprB.IsValid()) UTIL_Remove(pr.sprB);

	pr.sprA = nullptr;
	pr.sprB = nullptr;
	pr.active = false;
	pr.done = false;
	pr.numPts = 0;
}

// invisible for everybody else (not sent, see AddToFullPack), bots do not see him
static void Portal_Hide(CBasePlayer *pPlayer, bool hide)
{
	portal_player_t &pl = g_portalPl[pPlayer->entindex()];

	if (hide)
	{
		pPlayer->pev->effects |= EF_NODRAW;

		if (!(pPlayer->pev->flags & FL_NOTARGET))
		{
			pPlayer->pev->flags |= FL_NOTARGET;
			pl.setNotarget = true;
		}
	}
	else
	{
		pPlayer->pev->effects &= ~EF_NODRAW;

		if (pl.setNotarget)
			pPlayer->pev->flags &= ~FL_NOTARGET;

		pl.setNotarget = false;
	}
}

// back to normal
static void Portal_EndState(CBasePlayer *pPlayer)
{
	int idx = pPlayer->entindex();
	portal_player_t &pl = g_portalPl[idx];
	int old = pl.state;

	if (old == PORTAL_NONE)
		return;

	pl.state = PORTAL_NONE;

	if (pPlayer->IsAlive() && pPlayer->pev->deadflag == DEAD_NO)
	{
		Portal_Hide(pPlayer, false);
		pPlayer->pev->gravity = 1.0f;
		pPlayer->pev->flTimeStepSound = 0;

		if (old == PORTAL_TRAVEL || old == PORTAL_TRAVEL_BACK)
		{
			pPlayer->pev->flags &= ~FL_FROZEN;
			pPlayer->pev->movetype = MOVETYPE_WALK;
		}

		pPlayer->ResetMaxSpeed();
		pPlayer->m_flNextAttack = UTIL_WeaponTimeBase() + 0.25f;
	}
	else
	{
		pPlayer->pev->effects &= ~EF_NODRAW;

		if (pl.setNotarget)
			pPlayer->pev->flags &= ~FL_NOTARGET;

		pl.setNotarget = false;
		pPlayer->pev->flags &= ~FL_FROZEN;
	}

	Portal_SendState(pPlayer, PORTAL_NONE);
}

bool Portal_Busy(CBasePlayer *pPlayer)
{
	int idx = pPlayer->entindex();
	return idx >= 1 && idx <= MAX_CLIENTS && g_portalPl[idx].state != PORTAL_NONE;
}

static void Portal_Reset(edict_t *pEntity)
{
	int idx = ENTINDEX(pEntity);

	if (idx < 1 || idx > MAX_CLIENTS)
		return;

	Portal_RemovePair(idx);
	g_portalPl[idx].state = PORTAL_NONE;
	g_portalPl[idx].nextUse = 0.0f;
	g_portalPl[idx].noEnterUntil = 0.0f;
	g_portalPl[idx].waitLeave = false;
	g_portalPl[idx].setNotarget = false;
}

// ---- making the gates (the owner holds the button) ----------------------------------------
static void Portal_StartMaking(CBasePlayer *pPlayer)
{
	int idx = pPlayer->entindex();
	portal_player_t &pl = g_portalPl[idx];
	portal_pair_t &pr = g_portalPair[idx];

	// a second use removes the old gates
	Portal_RemovePair(idx);

	pr.active = true;
	pr.done = false;
	pr.createTime = gpGlobals->time;
	pr.dieTime = 0.0f;
	pr.a = Portal_Ground(pPlayer, pPlayer->pev->origin);
	pr.numPts = 1;
	pr.pts[0] = pr.a;
	pr.startDuck = (pPlayer->pev->flags & FL_DUCKING) != 0;
	pr.sprA = Portal_MakeSprite(true, pr.a);

	pl.state = PORTAL_MAKING;
	pl.stateStart = gpGlobals->time;
	pl.makeEnd = gpGlobals->time + Portal_Speed(portal_maxtime, 8.0f, 1.0f, 30.0f);

	Portal_Hide(pPlayer, true);
	pPlayer->pev->gravity = Portal_Speed(portal_gravity, 0.45f, 0.1f, 1.0f);
	pPlayer->pev->maxspeed = Portal_Speed(portal_speed, 400.0f, 100.0f, 2000.0f);
	pPlayer->m_flNextAttack = UTIL_WeaponTimeBase() + 0.5f;

	// the engine clamps the speed to sv_maxspeed
	if (CVAR_GET_FLOAT("sv_maxspeed") < pPlayer->pev->maxspeed)
		CVAR_SET_FLOAT("sv_maxspeed", pPlayer->pev->maxspeed);

	EMIT_SOUND(pPlayer->edict(), CHAN_ITEM, PORTAL_SND_OPEN, VOL_NORM, ATTN_NORM);
	Portal_SendState(pPlayer, PORTAL_MAKING);
}

// release: gate 2 here
static void Portal_FinishMaking(CBasePlayer *pPlayer)
{
	int idx = pPlayer->entindex();
	portal_player_t &pl = g_portalPl[idx];
	portal_pair_t &pr = g_portalPair[idx];

	if (pl.state != PORTAL_MAKING)
		return;

	const Vector org = pPlayer->pev->origin;

	if (pr.numPts < PORTAL_MAXPTS && (org - pr.pts[pr.numPts - 1]).Length() > 1.0f)
		pr.pts[pr.numPts++] = org;

	float len = 0.0f;

	for (int i = 1; i < pr.numPts; i++)
		len += (pr.pts[i] - pr.pts[i - 1]).Length();

	Portal_EndState(pPlayer);

	if (pr.numPts < 2 || len < 64.0f || (org - pr.a).Length() < 48.0f)
	{
		// did not go anywhere: no gates, short cooldown
		Portal_RemovePair(idx);
		pl.nextUse = gpGlobals->time + 1.0f;
		ClientPrint(pPlayer->pev, HUD_PRINTCENTER, "Portal: too close\n");
		return;
	}

	pr.b = Portal_Ground(pPlayer, org);
	pr.endDuck = (pPlayer->pev->flags & FL_DUCKING) != 0;

	// the path ends on the floor too
	if ((pr.b - pr.pts[pr.numPts - 1]).Length() > 1.0f)
	{
		if (pr.numPts < PORTAL_MAXPTS)
			pr.numPts++;

		pr.pts[pr.numPts - 1] = pr.b;
	}
	pr.sprB = Portal_MakeSprite(false, pr.b);
	pr.done = true;
	pr.dieTime = gpGlobals->time + Portal_Speed(portal_life, 60.0f, 1.0f, 3600.0f);
	pl.nextUse = gpGlobals->time + ((portal_cooldown.value > 0.0f) ? portal_cooldown.value : 0.0f);

	// the owner stands in gate 2 now: step out first
	pl.waitLeave = true;
	pl.leavePos = pr.b;

	EMIT_SOUND(pPlayer->edict(), CHAN_ITEM, PORTAL_SND_OPEN, VOL_NORM, ATTN_NORM);
}

static void Portal_Command(CBasePlayer *pPlayer, const char *arg)
{
	const bool press = (arg && arg[0] == '1');
	int idx = pPlayer->entindex();

	if (idx < 1 || idx > MAX_CLIENTS)
		return;

	portal_player_t &pl = g_portalPl[idx];

	if (!press)
	{
		Portal_FinishMaking(pPlayer);
		return;
	}

	if (portal_allow.value == 0.0f)
	{
		ClientPrint(pPlayer->pev, HUD_PRINTCONSOLE, "Portal is disabled on this server (mp_portal 0)\n");
		return;
	}

	if (!pPlayer->IsAlive() || pPlayer->pev->deadflag != DEAD_NO)
		return;

	if (pPlayer->m_iTeam != TERRORIST && pPlayer->m_iTeam != CT)
		return;

	if (CSGameRules() && CSGameRules()->IsFreezePeriod())
		return;

	if (pl.state != PORTAL_NONE)
		return;

	if (gpGlobals->time < pl.nextUse)
	{
		char buf[64];
		Q_snprintf(buf, sizeof(buf), "Portal: %%d s\n", int(pl.nextUse - gpGlobals->time + 0.99f));
		ClientPrint(pPlayer->pev, HUD_PRINTCENTER, buf);
		return;
	}

	Portal_StartMaking(pPlayer);
}

// ---- being pulled along the path ------------------------------------------------------------
static void Portal_StartTravel(CBasePlayer *pPlayer, portal_pair_t &pr, bool back)
{
	int idx = pPlayer->entindex();
	portal_player_t &pl = g_portalPl[idx];

	pl.trNum = pr.numPts;
	pl.trIdx = 0;
	pl.trDuck = back ? pr.startDuck : pr.endDuck;
	pl.trDir = Vector(0, 0, 0);

	// gate 2: the same path backwards
	for (int i = 0; i < pr.numPts; i++)
		pl.trPts[i] = pr.pts[back ? (pr.numPts - 1 - i) : i];

	pl.state = back ? PORTAL_TRAVEL_BACK : PORTAL_TRAVEL;
	pl.stateStart = gpGlobals->time;
	pl.lastThink = gpGlobals->time;

	Portal_Hide(pPlayer, true);
	pPlayer->pev->movetype = MOVETYPE_NOCLIP; // no walls, no gravity: exactly the path
	pPlayer->pev->flags |= FL_FROZEN;         // no control
	pPlayer->pev->velocity = Vector(0, 0, 0);
	pPlayer->m_flNextAttack = UTIL_WeaponTimeBase() + 0.5f;

	EMIT_SOUND(pPlayer->edict(), CHAN_ITEM, PORTAL_SND_TRAVEL, VOL_NORM, ATTN_NORM);
	Portal_SendState(pPlayer, pl.state);
}

static void Portal_TravelThink(CBasePlayer *pPlayer)
{
	int idx = pPlayer->entindex();
	portal_player_t &pl = g_portalPl[idx];

	float dt = gpGlobals->time - pl.lastThink;
	pl.lastThink = gpGlobals->time;

	if (dt < 0.0f) dt = 0.0f;
	if (dt > 0.1f) dt = 0.1f;

	const float speed = Portal_Speed(portal_travel_speed, 700.0f, 100.0f, 4000.0f);
	float left = speed * dt;
	Vector cur = pPlayer->pev->origin;

	while (left > 0.0f && pl.trIdx < pl.trNum)
	{
		Vector d = pl.trPts[pl.trIdx] - cur;
		float dist = d.Length();

		if (dist <= left)
		{
			cur = pl.trPts[pl.trIdx++];
			left -= dist;

			if (dist > 0.01f)
				pl.trDir = d * (1.0f / dist);
		}
		else
		{
			pl.trDir = d * (1.0f / dist);
			cur = cur + pl.trDir * left;
			left = 0.0f;
		}
	}

	UTIL_SetOrigin(pPlayer->pev, cur);
	pPlayer->pev->velocity = pl.trDir * speed;
	pPlayer->pev->flTimeStepSound = 999;
	pPlayer->m_flNextAttack = UTIL_WeaponTimeBase() + 0.5f;

	if (pl.trIdx < pl.trNum)
		return;

	// out of gate 2
	Portal_EndState(pPlayer);

	Vector out = pl.trDir;
	out.z = 0.0f;
	pPlayer->pev->velocity = (out.Length() > 0.01f) ? out.Normalize() * 250.0f : Vector(0, 0, 0);

	if (pl.trDuck)
	{
		pPlayer->pev->flags |= FL_DUCKING;
		pPlayer->pev->view_ofs = VEC_DUCK_VIEW;
		UTIL_SetSize(pPlayer->pev, VEC_DUCK_HULL_MIN, VEC_DUCK_HULL_MAX);
	}

	pPlayer->m_flFallVelocity = 0.0f;
	pPlayer->pev->flFallVelocity = 0.0f;

	pl.noEnterUntil = gpGlobals->time + 0.5f;
	pl.waitLeave = true;
	pl.leavePos = pl.trPts[pl.trNum - 1];
	EMIT_SOUND(pPlayer->edict(), CHAN_ITEM, PORTAL_SND_TRAVEL, VOL_NORM, ATTN_NORM);
}

// once a frame: gates expire, round restart, somebody walks into gate 1
static void Portal_GlobalThink()
{
	const float roundStart = CSGameRules() ? CSGameRules()->m_fRoundStartTime : 0.0f;
	const float radius = Portal_Speed(portal_radius, 32.0f, 8.0f, 256.0f);

	for (int o = 1; o <= gpGlobals->maxClients && o <= MAX_CLIENTS; o++)
	{
		portal_pair_t &pr = g_portalPair[o];

		if (!pr.active)
			continue;

		if (roundStart > pr.createTime + 0.001f || (pr.done && gpGlobals->time >= pr.dieTime))
		{
			Portal_RemovePair(o);
			continue;
		}

		if (!pr.done)
			continue;

		for (int i = 1; i <= gpGlobals->maxClients && i <= MAX_CLIENTS; i++)
		{
			CBasePlayer *p = UTIL_PlayerByIndex(i);

			if (!p || p->has_disconnected || !p->IsAlive() || p->pev->deadflag != DEAD_NO)
				continue;

			if (p->m_iTeam != TERRORIST && p->m_iTeam != CT)
				continue;

			portal_player_t &pl = g_portalPl[i];

			if (pl.state != PORTAL_NONE || gpGlobals->time < pl.noEnterUntil)
				continue;

			// just came out of a gate: must step away from it first
			if (pl.waitLeave)
			{
				Vector dl = p->pev->origin - pl.leavePos;

				if (fabs(dl.z) <= 64.0f && dl.Make2D().Length() <= radius + 24.0f)
					continue;

				pl.waitLeave = false;
			}

			Vector da = p->pev->origin - pr.a;
			Vector db = p->pev->origin - pr.b;

			if (fabs(da.z) <= 48.0f && da.Make2D().Length() <= radius)
				Portal_StartTravel(p, pr, false);      // gate 1 -> gate 2
			else if (portal_back.value != 0.0f && fabs(db.z) <= 48.0f && db.Make2D().Length() <= radius)
				Portal_StartTravel(p, pr, true);       // gate 2 -> gate 1
		}
	}
}

// player movement (pm_shared.cpp PM_Move, server side): players in the skill walk through other
// players, and the others walk through them (the client does the same for its own player)
void Portal_FilterPhysents(struct playermove_s *ppmove)
{
	if (!ppmove)
		return;

	const int self = ppmove->player_index + 1;
	const bool selfBusy = (self >= 1 && self <= MAX_CLIENTS && g_portalPl[self].state != PORTAL_NONE);

	for (int i = ppmove->numphysent - 1; i >= 1; i--) // 0 = the world
	{
		physent_t *pe = &ppmove->physents[i];

		if (!pe->player)
			continue;

		const int other = pe->info;
		const bool otherBusy = (other >= 1 && other <= MAX_CLIENTS && g_portalPl[other].state != PORTAL_NONE);

		if (!selfBusy && !otherBusy)
			continue;

		// remove it: the last one takes its place
		ppmove->physents[i] = ppmove->physents[ppmove->numphysent - 1];
		ppmove->numphysent--;
	}
}

// every frame for every player (CBasePlayer::PostThink)
void Portal_Think(CBasePlayer *pPlayer)
{
	if (g_portalGlobalTime != gpGlobals->time)
	{
		g_portalGlobalTime = gpGlobals->time;
		Portal_GlobalThink();
	}

	int idx = pPlayer->entindex();

	if (idx < 1 || idx > MAX_CLIENTS)
		return;

	portal_player_t &pl = g_portalPl[idx];

	if (pl.state == PORTAL_NONE)
		return;

	const float roundStart = CSGameRules() ? CSGameRules()->m_fRoundStartTime : 0.0f;

	// no fall damage while in the skill (being pulled down a path counts as falling for the game)
	pPlayer->m_flFallVelocity = 0.0f;
	pPlayer->pev->flFallVelocity = 0.0f;

	// died, new round
	if (!pPlayer->IsAlive() || pPlayer->pev->deadflag != DEAD_NO || roundStart > pl.stateStart + 0.001f)
	{
		if (pl.state == PORTAL_MAKING)
			Portal_RemovePair(idx);

		Portal_EndState(pPlayer);
		return;
	}

	if (pl.state == PORTAL_TRAVEL || pl.state == PORTAL_TRAVEL_BACK)
	{
		Portal_TravelThink(pPlayer);
		return;
	}

	// making: keep the speed (a weapon switch resets it), no attacks, no footsteps
	portal_pair_t &pr = g_portalPair[idx];
	const float speed = Portal_Speed(portal_speed, 400.0f, 100.0f, 2000.0f);

	if (pPlayer->pev->maxspeed != speed)
		pPlayer->pev->maxspeed = speed;

	pPlayer->pev->gravity = Portal_Speed(portal_gravity, 0.45f, 0.1f, 1.0f);
	pPlayer->pev->flTimeStepSound = 999;
	pPlayer->m_flNextAttack = UTIL_WeaponTimeBase() + 0.5f;

	const Vector org = pPlayer->pev->origin;

	if (pr.numPts > 0 && pr.numPts < PORTAL_MAXPTS && (org - pr.pts[pr.numPts - 1]).Length() >= PORTAL_STEP)
		pr.pts[pr.numPts++] = org;

	if (pr.numPts >= PORTAL_MAXPTS - 1 || gpGlobals->time >= pl.makeEnd)
		Portal_FinishMaking(pPlayer);
}
'''


# ---------------------------------------------------------------------------------------
# 1. client.cpp
# ---------------------------------------------------------------------------------------
p = path('dlls', 'client.cpp')
s = begin(p)
if s is not None:
    m = re.search(r'\nint\s+gmsgItemStatus\s*=\s*0\s*;[^\n]*\n', s)
    if not m:
        fail('client.cpp: gmsgItemStatus not found')
    else:
        s = s[:m.end()] + CODE % {'M': MARK} + s[m.end():]

        m = re.search(r'\n([ \t]*)gmsgItemStatus\s*=\s*REG_USER_MSG\s*\(\s*"ItemStatus"\s*,\s*1\s*\)\s*;[^\n]*\n', s)
        if not m:
            fail('client.cpp: REG_USER_MSG("ItemStatus") not found')
        else:
            s = s[:m.end()] + '%sgmsgPortalState = REG_USER_MSG("PortalState", 1); // %s\n' % (m.group(1), MARK) + s[m.end():]

        m = re.search(r'void\s+EXT_FUNC\s+InternalCommand\s*\(\s*edict_t\s*\*\s*pEntity\s*,\s*const\s+char\s*\*\s*pcmd\s*,\s*const\s+char\s*\*\s*parg1\s*\)\s*\{.*?GetClassPtr<CCSPlayer>\(\(CBasePlayer\s*\*\)pev\)\s*;[^\n]*\n', s, re.S)
        if not m:
            fail('client.cpp: InternalCommand not found')
        else:
            s = s[:m.end()] + '''
	if (FStrEq(pcmd, "portal_sv")) // %s
	{
		Portal_Command(pPlayer, parg1);
		return;
	}
''' % MARK + s[m.end():]

        m = re.search(r'void\s+EXT_FUNC\s+ClientPutInServer\s*\(\s*edict_t\s*\*\s*pEntity\s*\)\s*\{[^\n]*\n', s)
        if not m:
            fail('client.cpp: ClientPutInServer not found')
        else:
            s = s[:m.end()] + '\tPortal_Reset(pEntity); // %s\n' % MARK + s[m.end():]

        m = re.search(r'\nvoid\s+ClientPrecache\s*\(\s*\)\s*\{[^\n]*\n', s)
        if not m:
            fail('client.cpp: ClientPrecache not found')
        else:
            s = s[:m.end()] + '\tPortal_Precache(); // %s\n' % MARK + s[m.end():]

        # kick / shove (patch_kick.py) are blocked while the skill is active
        for fn in ('Kick_Command', 'Shove_Command'):
            m = re.search(r'\nstatic\s+void\s+%s\s*\(\s*CBasePlayer\s*\*\s*pPlayer\s*\)\s*\{[^\n]*\n' % fn, s)
            if m:
                s = s[:m.end()] + '\tif (Portal_Busy(pPlayer)) // %s\n\t\treturn;\n\n' % MARK + s[m.end():]
                print('  %s blocked while the skill is active' % fn)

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
        cv = [('portal_allow', 'mp_portal', '1', '0 = no teleport gate skill'),
              ('portal_cooldown', 'mp_portal_cooldown', '10', 'seconds before the skill can be used again'),
              ('portal_life', 'mp_portal_life', '60', 'seconds the gates stay'),
              ('portal_speed', 'mp_portal_speed', '400', 'run speed while making the gates'),
              ('portal_travel_speed', 'mp_portal_travel_speed', '700', 'speed when pulled through'),
              ('portal_gravity', 'mp_portal_gravity', '0.45', 'gravity while making the gates (high jump)'),
              ('portal_maxtime', 'mp_portal_maxtime', '8', 'longest hold in seconds'),
              ('portal_radius', 'mp_portal_radius', '32', 'how close to a gate to be pulled in'),
              ('portal_back', 'mp_portal_back', '1', '1 = the orange gate takes you back to the blue one')]
        decl = ''.join('cvar_t %s = { "%s", "%s", FCVAR_SERVER, 0.0f, nullptr }; // %s %s\n' % (v, n, d, MARK, c) for v, n, d, c in cv)
        reg = ''.join('%sCVAR_REGISTER(&%s); // %s\n' % (m2.group(1), v, MARK) for v, n, d, c in cv)
        s = s[:m.end()] + decl + s[m.end():m2.end()] + reg + s[m2.end():]
        write(p, s)
        print('patched (mp_portal*): dlls/game.cpp')

# ---------------------------------------------------------------------------------------
# 3. player.cpp: Portal_Think every frame
# ---------------------------------------------------------------------------------------
p = path('dlls', 'player.cpp')
s = begin(p)
if s is not None:
    m = re.search(r'void\s+EXT_FUNC\s+CBasePlayer::__API_HOOK\(PostThink\)\(\)\s*\{[^\n]*\n', s)
    if not m:
        fail('player.cpp: PostThink not found')
    else:
        s = s[:m.start()] + 'void Portal_Think(CBasePlayer *pPlayer); // %s\n\n' % MARK + s[m.start():m.end()] + '\tPortal_Think(this); // %s\n' % MARK + s[m.end():]
        write(p, s)
        print('patched (Portal_Think): dlls/player.cpp')

# ---------------------------------------------------------------------------------------
# 4. pm_shared.cpp: walk through other players while in the skill
# ---------------------------------------------------------------------------------------
p = path('pm_shared', 'pm_shared.cpp')
s = begin(p)
if s is not None:
    m = re.search(r'void\s+EXT_FUNC\s+__API_HOOK\(PM_Move\)\s*\(\s*struct\s+playermove_s\s*\*\s*ppmove\s*,\s*int\s+server\s*\)\s*\{.*?\n([ \t]*)pmove\s*=\s*ppmove\s*;[^\n]*\n', s, re.S)
    if not m:
        fail('pm_shared.cpp: PM_Move not found')
    else:
        s = (s[:m.start()] + 'void Portal_FilterPhysents(struct playermove_s *ppmove); // %s\n\n' % MARK
             + s[m.start():m.end()]
             + '\n%sif (server) // %s\n%s\tPortal_FilterPhysents(ppmove);\n' % (m.group(1), MARK, m.group(1))
             + s[m.end():])
        write(p, s)
        print('patched (walk through players): pm_shared/pm_shared.cpp')

if FAILED:
    print('portal patch FAILED:', len(FAILED), 'error(s)')
    sys.exit(1)
print('portal patch done')
