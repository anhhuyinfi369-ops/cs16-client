#!/usr/bin/env python3
# [phys] Physics for dropped weapons and thrown grenades + Half-Life 2 style +use grab (server, ReGameDLL).
#
# Dropped weapons (weaponbox) and thrown HE / flash / smoke grenades are moved by the game code
# instead of the engine: gravity, bounces (mp_phys_bounce / mp_phys_nade_bounce), spinning in the
# air, friction on the floor, sliding / rolling down slopes, tipping over a ledge when the middle
# is past the edge, weapons pushing each other, running players kicking them, explosions
# throwing them around, bullets knocking them.
# Hold +use while looking at a weapon / grenade = pick it up and carry it in front of you,
# let go of +use (or +attack2) = it falls, +attack = throw it (no shooting while carrying).
# mp_grab_hold 0 = old way: press +use to pick up, press again to put down.
# A planted bomb or a hostage in front still gets the normal +use.
# The client gets the user message "GrabState" (byte: 0 nothing, 1 holding, 2 thrown) so its
# weapon prediction does not shoot while carrying (cl_dll/grab_object.cpp).
#
# Cvars (server, can be changed during the game):
#   mp_phys 1               0 = old engine behaviour
#   mp_phys_nades 1         grenades too
#   mp_phys_bounce 0.3      weapons: how much of the speed comes back from a hit (0..1)
#   mp_phys_nade_bounce 0.45
#   mp_phys_friction 0.6    weapons slide on the floor (bigger = stop sooner, slopes hold them)
#   mp_phys_nade_friction 0.2  grenades roll further and roll down slopes
#   mp_phys_nade_gravity 0  0 = keep CS grenade gravity (0.55), 1 = real gravity
#   mp_phys_spin 1          spinning in the air / after hits
#   mp_phys_tip 1           tip over ledges
#   mp_phys_push 1          weapons / grenades push each other
#   mp_phys_playerpush 0.35 players walking over them nudge them (0 = no push, 1+ = kick hard)
#   mp_phys_lifetime 300    seconds a dropped weapon stays on the floor (0 = gone right away, 1, 2 ...,
#                           -1 = mp_item_staytime)
#   mp_phys_bullet 1        bullets knock weapons / grenades on the floor (multiplier)
#   mp_phys_hit 1           bullets + explosions together (multiplier, the menu slider)
#   mp_phys_blast 1         explosions throw them (multiplier)
#   mp_grab 1, mp_grab_nades 1 (live grenades can be picked up and thrown back),
#   mp_grab_range 96, mp_grab_dist 50, mp_grab_throw 700, mp_grab_hold 1
# The same cvars are in the menu: Advanced Settings -> Ragdoll (mainui_patch/menus/AdvancedSettings.cpp).
#
#   python3 regamedll_patch/patch_physics.py 3rdparty/ReGameDLL_CS
import os
import re
import sys

root = sys.argv[1] if len(sys.argv) > 1 else '3rdparty/ReGameDLL_CS'
MARK = '[phys]'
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

// %(M)s ---- physics for dropped weapons / thrown grenades + HL2 style +use grab -----------------
// Dropped weapons (weaponbox) and thrown HE / flash / smoke grenades are moved by this code
// instead of the engine (MOVETYPE_NOCLIP with pev->velocity 0, our own velocity in g_phys[]):
// gravity, bounce with restitution, friction, sliding / rolling down slopes, tipping over ledges,
// pushing each other, players kicking them when running into them, explosions throwing them.
// +use on an object = pick it up and carry it in front of you (like Half-Life 2),
// +use again or +attack2 = put it down, +attack = throw it. No shooting while carrying.
extern cvar_t phys_allow;
extern cvar_t phys_nades;
extern cvar_t phys_bounce;
extern cvar_t phys_nade_bounce;
extern cvar_t phys_friction;
extern cvar_t phys_nade_friction;
extern cvar_t phys_nade_gravity;
extern cvar_t phys_spin;
extern cvar_t phys_tip;
extern cvar_t phys_push;
extern cvar_t phys_playerpush;
extern cvar_t phys_blast;
extern cvar_t grab_allow;
extern cvar_t grab_nades;
extern cvar_t grab_range;
extern cvar_t grab_dist;
extern cvar_t grab_throw;
extern cvar_t grab_hold;
extern cvar_t phys_lifetime;
extern cvar_t phys_max;
extern cvar_t phys_bullet;
extern cvar_t phys_hit;

// The Advanced Settings menu (mainui) creates the mp_phys* / mp_grab* cvars itself when it starts,
// often before this library is loaded. The engine then refuses our registration, so the values
// are read from whatever cvar exists under that name.
#define PHYS_MAXCV 32
static cvar_t *g_physCvDecl[PHYS_MAXCV];
static cvar_t *g_physCvReal[PHYS_MAXCV];
static int g_physCvCount = 0;

void Phys_RegisterCvar(cvar_t *cv)
{
	cvar_t *real = CVAR_GET_POINTER(cv->name);

	if (!real)
	{
		CVAR_REGISTER(cv);
		real = CVAR_GET_POINTER(cv->name);
	}

	if (!real)
		real = cv;

	if (g_physCvCount < PHYS_MAXCV)
	{
		g_physCvDecl[g_physCvCount] = cv;
		g_physCvReal[g_physCvCount] = real;
		g_physCvCount++;
	}
}

static float Phys_Val(cvar_t *cv)
{
	for (int i = 0; i < g_physCvCount; i++)
	{
		if (g_physCvDecl[i] == cv)
			return g_physCvReal[i]->value;
	}

	return cv->value;
}

#define PV(cv) Phys_Val(&(cv))

int gmsgGrabState = 0;

enum { PHYS_AIR = 0, PHYS_GROUND, PHYS_REST, PHYS_HELD };
enum { PHYS_WEAPON = 1, PHYS_NADE };

struct PhysObj_t
{
	edict_t *ed;
	int serial;
	int type;
	int state;
	Vector vel;		// our velocity (the engine's pev->velocity stays 0)
	Vector avel;		// our angular velocity, degrees / s
	Vector normal;		// ground normal
	edict_t *ground;	// ground entity (world or a brush entity)
	float halfLen;		// half length of the weapon
	float radius;		// radius for object vs object pushes
	float mass;
	float nextCheck;	// resting: next support check
	float nextSound;
	float rollBase;		// 0 or 180: lying on one side or the other
	int holder;		// player index while held
	float holdDist;
	float holdYaw;		// object yaw - player yaw while held
	int bounces;
};

#define PHYS_MAX 256
static PhysObj_t g_phys[PHYS_MAX];
static int g_physCount = 0;
static float g_physLastTime = -1.0f;
static int g_grabHeld[MAX_CLIENTS + 1];		// index in g_phys + 1 of the held object, 0 = nothing
static bool g_grabBlockAttack[MAX_CLIENTS + 1];	// after a throw: no shooting until +attack is released

static float Phys_Clamp(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
static float Phys_AngleNorm(float a) { while (a > 180.0f) a -= 360.0f; while (a < -180.0f) a += 360.0f; return a; }

static bool Phys_Valid(PhysObj_t &o)
{
	if (!o.ed || o.ed->free || o.ed->serialnumber != o.serial)
		return false;

	if (o.ed->v.flags & FL_KILLME)
		return false;

	if (o.type == PHYS_NADE && (o.ed->v.effects & EF_NODRAW)) // exploded
		return false;

	return true;
}

static float Phys_WeaponHalfLen(CWeaponBox *pBox)
{
	for (int i = 0; i < MAX_ITEM_TYPES; i++)
	{
		CBasePlayerItem *pItem = pBox->m_rgpPlayerItems[i];
		if (!pItem)
			continue;

		switch (pItem->m_iId)
		{
		case WEAPON_P228: case WEAPON_GLOCK: case WEAPON_GLOCK18: case WEAPON_USP:
		case WEAPON_DEAGLE: case WEAPON_FIVESEVEN: case WEAPON_ELITE:
			return 5.0f;
		case WEAPON_HEGRENADE: case WEAPON_FLASHBANG: case WEAPON_SMOKEGRENADE:
			return 3.0f;
		case WEAPON_C4:
			return 6.0f;
		case WEAPON_MAC10: case WEAPON_TMP: case WEAPON_UMP45: case WEAPON_MP5N: case WEAPON_P90:
			return 10.0f;
		case WEAPON_AWP: case WEAPON_SCOUT: case WEAPON_G3SG1: case WEAPON_SG550:
			return 18.0f;
		default:
			return 14.0f;
		}
	}

	return 10.0f;
}

static void Phys_SetFlags(PhysObj_t &o)
{
	entvars_t *pev = &o.ed->v;

	if (o.state == PHYS_GROUND || o.state == PHYS_REST)
	{
		pev->flags |= FL_ONGROUND; // weaponbox: players can pick it up only when this is set
		pev->groundentity = o.ground ? o.ground : ENT(0);
	}
	else
	{
		pev->flags &= ~FL_ONGROUND;
		pev->groundentity = nullptr;
	}
}

static void Phys_Adopt(edict_t *ed, int type)
{
	if (g_physCount >= PHYS_MAX)
	{
		// table full: forget dead entries
		int n = 0;
		for (int i = 0; i < g_physCount; i++)
		{
			if (Phys_Valid(g_phys[i]))
				g_phys[n++] = g_phys[i];
		}
		g_physCount = n;

		for (int i = 1; i <= MAX_CLIENTS; i++)
			g_grabHeld[i] = 0; // indices changed: drop everything that is held

		if (g_physCount >= PHYS_MAX)
			return;
	}

	PhysObj_t &o = g_phys[g_physCount++];
	Q_memset(&o, 0, sizeof(o));

	entvars_t *pev = &ed->v;
	o.ed = ed;
	o.serial = ed->serialnumber;
	o.type = type;
	o.state = PHYS_AIR;
	o.vel = pev->velocity;
	o.normal = Vector(0, 0, 1);
	o.holder = 0;

	if (type == PHYS_WEAPON)
	{
		CWeaponBox *pBox = (CWeaponBox *)CBaseEntity::Instance(ed);
		o.halfLen = pBox ? Phys_WeaponHalfLen(pBox) : 10.0f;
		o.radius = Phys_Clamp(o.halfLen * 0.6f, 3.0f, 10.0f);
		o.mass = 1.0f + o.halfLen * 0.1f;

		// how long it stays on the floor (the box's think is CWeaponBox::Kill); never for the bomb
		// (0 = gone right away, 1, 2, ... seconds; below 0 = keep mp_item_staytime)
		if (pBox && !pBox->m_bIsBomb && PV(phys_lifetime) >= 0.0f)
			pev->nextthink = gpGlobals->time + Q_max(PV(phys_lifetime), 0.05f);

		// too many guns on the floor (long matches where they never disappear): the oldest ones go,
		// otherwise the engine runs out of entities. g_phys is in the order the guns were dropped
		if (PV(phys_max) > 0.0f)
		{
			int extra = -(int)PV(phys_max);
			for (int pass = 0; pass < 2; pass++)
			{
				for (int i = 0; i < g_physCount; i++)
				{
					PhysObj_t &q = g_phys[i];
					if (q.type != PHYS_WEAPON || q.state == PHYS_HELD || !Phys_Valid(q))
						continue;

					CWeaponBox *pOld = (CWeaponBox *)CBaseEntity::Instance(q.ed);
					if (!pOld || pOld->m_bIsBomb)
						continue;

					if (pass == 0)
						extra++;
					else if (extra-- > 0)
						q.ed->v.nextthink = gpGlobals->time + 0.05f;
				}
			}
		}

		if (PV(phys_spin) > 0.0f)
		{
			float sp = Phys_Clamp(o.vel.Length() / 300.0f, 0.3f, 2.0f);
			o.avel.y = RANDOM_FLOAT(-360.0f, 360.0f) * sp;
			o.avel.x = RANDOM_FLOAT(-200.0f, 200.0f) * sp * PV(phys_spin);
			o.avel.z = RANDOM_FLOAT(-300.0f, 300.0f) * sp * PV(phys_spin);
		}
	}
	else
	{
		o.halfLen = 3.0f;
		o.radius = 3.0f;
		o.mass = 0.5f;

		if (PV(phys_nade_gravity) > 0.0f)
			pev->gravity = PV(phys_nade_gravity);
	}

	pev->velocity = g_vecZero;
	pev->avelocity = g_vecZero;
	pev->movetype = MOVETYPE_NOCLIP; // the engine does not move it, but the client still interpolates it
	Phys_SetFlags(o);
}

// give an object back to the engine (mp_phys 0)
static void Phys_Release(PhysObj_t &o)
{
	if (!Phys_Valid(o))
		return;

	entvars_t *pev = &o.ed->v;
	pev->velocity = (o.state == PHYS_REST) ? g_vecZero : o.vel;
	pev->movetype = (o.type == PHYS_NADE) ? MOVETYPE_BOUNCE : MOVETYPE_TOSS;
	pev->flags &= ~FL_ONGROUND;
}

static void Phys_PlayHit(PhysObj_t &o, float speed)
{
	if (speed < 70.0f || gpGlobals->time < o.nextSound)
		return;

	o.nextSound = gpGlobals->time + 0.15f;

	if (o.type == PHYS_NADE)
	{
		CGrenade *pNade = (CGrenade *)CBaseEntity::Instance(o.ed);
		if (pNade && o.bounces < 8)
			pNade->BounceSound();
	}
	else
	{
		float vol = Phys_Clamp(speed / 400.0f, 0.2f, 1.0f);
		EMIT_SOUND_DYN(o.ed, CHAN_VOICE, "items/weapondrop1.wav", vol, ATTN_NORM, 0, RANDOM_LONG(0, 29) + 95);
	}

	o.bounces++;
}

static edict_t *Phys_IgnoreEnt(PhysObj_t &o)
{
	return o.ed->v.owner ? o.ed->v.owner : o.ed;
}

static void Phys_Settle(PhysObj_t &o, float dt);

// set ground state from a floor plane
static void Phys_Land(PhysObj_t &o, const TraceResult &tr)
{
	o.state = PHYS_GROUND;
	o.normal = tr.vecPlaneNormal;
	o.ground = tr.pHit;

	float vn = DotProduct(o.vel, o.normal);
	o.vel = o.vel - o.normal * vn;
	o.avel.x = o.avel.z = 0.0f;

	// always lie the right way up: w_ models have their origin at the bottom, upside down
	// they went into the floor
	o.rollBase = 0.0f;
}

// move with collisions; returns false when stuck in a wall
static bool Phys_Move(PhysObj_t &o, Vector move, float bounce, float impactFriction, bool canLand)
{
	entvars_t *pev = &o.ed->v;
	Vector pos = pev->origin;

	for (int it = 0; it < 4; it++)
	{
		if (move.Length() < 0.01f)
			break;

		TraceResult tr;
		UTIL_TraceLine(pos, pos + move, dont_ignore_monsters, Phys_IgnoreEnt(o), &tr);

		if (tr.fAllSolid)
		{
			// inside a wall: try to get out upward a bit
			UTIL_TraceLine(pos + Vector(0, 0, 8), pos, ignore_monsters, Phys_IgnoreEnt(o), &tr);
			if (!tr.fAllSolid && !tr.fStartSolid)
				pos = tr.vecEndPos + Vector(0, 0, 0.5f);

			UTIL_SetOrigin(pev, pos);
			return false;
		}

		pos = tr.vecEndPos;

		if (tr.flFraction >= 1.0f)
			break;

		Vector n = tr.vecPlaneNormal;
		pos = pos + n * 0.25f;

		// a player or another moving thing that we hit
		Vector otherVel = g_vecZero;
		CBaseEntity *pHit = tr.pHit ? CBaseEntity::Instance(tr.pHit) : nullptr;
		if (pHit && pHit->pev->movetype != MOVETYPE_NONE)
			otherVel = pHit->pev->velocity;

		Vector rel = o.vel - otherVel;
		float vn = DotProduct(rel, n);

		if (vn < 0.0f)
		{
			float impact = -vn;
			Vector vt = rel - n * vn;

			float e = bounce;
			if (pHit && pHit->IsPlayer())
				e *= 0.5f;

			rel = vt * (1.0f - impactFriction) - n * (vn * e);
			o.vel = rel + otherVel;

			if (o.state != PHYS_HELD)
			{
				Phys_PlayHit(o, impact);

				if (o.type == PHYS_WEAPON && PV(phys_spin) > 0.0f && impact > 80.0f)
				{
					float k = Phys_Clamp(impact / 300.0f, 0.2f, 2.0f) * PV(phys_spin);
					o.avel.x += RANDOM_FLOAT(-250.0f, 250.0f) * k;
					o.avel.z += RANDOM_FLOAT(-350.0f, 350.0f) * k;
					o.avel.y += RANDOM_FLOAT(-200.0f, 200.0f) * k;
				}
			}

			// small bounce on a floor: it stays on the floor
			if (canLand && n.z > 0.7f && impact * e < 60.0f && (!pHit || !pHit->IsPlayer()))
			{
				Phys_Land(o, tr);
				UTIL_SetOrigin(pev, pos);
				Phys_Settle(o, 1.0f); // flat at once, a tilted model would stick into the floor
				move = Vector(0, 0, 0);
				break;
			}
		}

		float left = 1.0f - tr.flFraction;
		move = move * left;
		move = move - n * DotProduct(move, n); // slide the rest along the plane
	}

	UTIL_SetOrigin(pev, pos);
	return true;
}

// center has no floor under it: is one end still on the edge? then tip over
static void Phys_TipOff(PhysObj_t &o)
{
	entvars_t *pev = &o.ed->v;
	o.state = PHYS_AIR;

	if (PV(phys_tip) <= 0.0f || o.type != PHYS_WEAPON)
		return;

	UTIL_MakeVectors(Vector(0, pev->angles.y, 0));
	Vector f = gpGlobals->v_forward, r = gpGlobals->v_right;
	Vector pts[4] = { f * o.halfLen, f * -o.halfLen, r * (o.halfLen * 0.4f), r * (-o.halfLen * 0.4f) };
	Vector support = g_vecZero;
	int nsup = 0;

	for (int i = 0; i < 4; i++)
	{
		TraceResult tr;
		Vector p = pev->origin + pts[i];
		UTIL_TraceLine(p + Vector(0, 0, 2), p - Vector(0, 0, 4), ignore_monsters, Phys_IgnoreEnt(o), &tr);
		if (tr.flFraction < 1.0f && !tr.fStartSolid)
		{
			support = support + pts[i];
			nsup++;
		}
	}

	if (!nsup)
		return;

	// fall away from the edge and turn over it
	Vector away = -(support * (1.0f / nsup));
	away.z = 0.0f;
	if (away.Length() < 0.01f)
		return;

	away = away.Normalize();
	float push = 40.0f * PV(phys_tip);
	if (DotProduct(o.vel, away) < push)
		o.vel = o.vel + away * push;

	float rate = 260.0f * PV(phys_tip);
	o.avel.x = -DotProduct(away, f) * rate;	// nose goes down toward the drop
	o.avel.z = DotProduct(away, r) * rate;	// side goes down toward the drop
}

// is there floor right under the object? (also follows moving platforms)
static bool Phys_Support(PhysObj_t &o, float dt)
{
	entvars_t *pev = &o.ed->v;

	if (o.ground && o.ground != ENT(0) && !o.ground->free)
	{
		Vector gv = o.ground->v.velocity;
		if (gv.Length() > 0.01f)
		{
			UTIL_SetOrigin(pev, pev->origin + gv * dt);
			if (o.state == PHYS_REST)
				o.nextCheck = 0.0f;
		}
	}

	TraceResult tr;
	UTIL_TraceLine(pev->origin + o.normal * 2.0f, pev->origin - Vector(0, 0, 6), ignore_monsters, Phys_IgnoreEnt(o), &tr);

	if (tr.flFraction >= 1.0f || tr.fAllSolid || tr.vecPlaneNormal.z < 0.5f)
		return false;

	UTIL_SetOrigin(pev, tr.vecEndPos + tr.vecPlaneNormal * 0.25f);
	o.normal = tr.vecPlaneNormal;
	o.ground = tr.pHit;
	return true;
}

// turn the model toward lying flat on the floor
static void Phys_Settle(PhysObj_t &o, float dt)
{
	entvars_t *pev = &o.ed->v;

	float yaw = pev->angles.y * (M_PI / 180.0f);
	Vector f(cos(yaw), sin(yaw), 0.0f), r(sin(yaw), -cos(yaw), 0.0f);
	Vector n = o.normal;

	// slope under the long axis / the side axis
	Vector ft = f - n * DotProduct(f, n);
	Vector rt = r - n * DotProduct(r, n);
	float pitch = 0.0f, roll = 0.0f;

	if (ft.Length() > 0.01f)
		pitch = asin(Phys_Clamp(ft.Normalize().z, -1.0f, 1.0f)) * (180.0f / M_PI); // + = nose up (the renderer flips pitch)

	if (rt.Length() > 0.01f)
		roll = -asin(Phys_Clamp(rt.Normalize().z, -1.0f, 1.0f)) * (180.0f / M_PI);

	if (o.type == PHYS_NADE)
		roll = 0.0f, pitch = 0.0f;

	if (o.rollBase > 90.0f)
		roll = 180.0f - roll;

	float k = Phys_Clamp(dt * 25.0f, 0.0f, 1.0f);
	pev->angles.x = pev->angles.x + Phys_AngleNorm(pitch - pev->angles.x) * k;
	pev->angles.z = pev->angles.z + Phys_AngleNorm(roll - pev->angles.z) * k;
}

static void Phys_Step(PhysObj_t &o, float dt)
{
	entvars_t *pev = &o.ed->v;
	const bool nade = (o.type == PHYS_NADE);
	float g = (g_psv_gravity ? g_psv_gravity->value : 800.0f) * (pev->gravity > 0.0f ? pev->gravity : 1.0f);
	float bounce = nade ? PV(phys_nade_bounce) : PV(phys_bounce);
	float mu = nade ? PV(phys_nade_friction) : PV(phys_friction);
	bool water = (UTIL_PointContents(pev->origin) == CONTENTS_WATER);

	if (water)
	{
		g *= 0.25f;
		o.vel = o.vel * Phys_Clamp(1.0f - 3.0f * dt, 0.0f, 1.0f);
		o.avel = o.avel * Phys_Clamp(1.0f - 3.0f * dt, 0.0f, 1.0f);
	}

	// out of the map: let its own think remove it
	if (fabs(pev->origin.x) > 8000.0f || fabs(pev->origin.y) > 8000.0f || fabs(pev->origin.z) > 8000.0f)
	{
		o.vel = g_vecZero;
		o.state = PHYS_REST;
		if (o.type == PHYS_WEAPON)
			pev->nextthink = gpGlobals->time; // CWeaponBox::Kill
		return;
	}

	switch (o.state)
	{
	case PHYS_HELD:
	{
		CBasePlayer *pHolder = UTIL_PlayerByIndex(o.holder);
		if (!pHolder || !pHolder->IsAlive())
		{
			o.state = PHYS_AIR;
			break;
		}

		UTIL_MakeVectors(pHolder->pev->v_angle);
		Vector eye = pHolder->pev->origin + pHolder->pev->view_ofs;
		Vector target = eye + gpGlobals->v_forward * o.holdDist - Vector(0, 0, 4);

		TraceResult tr;
		UTIL_TraceLine(eye, target, ignore_monsters, pHolder->edict(), &tr);
		target = tr.vecEndPos - gpGlobals->v_forward * 2.0f;

		Vector d = target - pev->origin;
		if (d.Length() > 140.0f)
		{
			// stuck behind something: drop it
			o.state = PHYS_AIR;
			o.vel = pHolder->pev->velocity * 0.5f;
			break;
		}

		o.vel = d * 18.0f;
		if (o.vel.Length() > 1500.0f)
			o.vel = o.vel.Normalize() * 1500.0f;

		Phys_Move(o, o.vel * dt, 0.0f, 0.0f, false);

		pev->angles.y = Phys_AngleNorm(pHolder->pev->v_angle.y + o.holdYaw);
		float k = Phys_Clamp(dt * 8.0f, 0.0f, 1.0f);
		pev->angles.x += Phys_AngleNorm(0.0f - pev->angles.x) * k;
		pev->angles.z += Phys_AngleNorm(o.rollBase - pev->angles.z) * k;
		o.avel = g_vecZero;
		Phys_SetFlags(o);
		return;
	}

	case PHYS_AIR:
	{
		o.vel.z -= g * dt;
		pev->angles = pev->angles + o.avel * dt;

		Vector oldVel = o.vel;
		Phys_Move(o, o.vel * dt, bounce, 0.25f, true);

		if (o.state == PHYS_AIR && (o.vel - oldVel).Length() > 0.1f && o.type == PHYS_WEAPON)
			o.avel = o.avel * 0.7f; // spin is lost on every hit

		break;
	}

	case PHYS_GROUND:
	{
		Vector n = o.normal;
		Vector grav(0, 0, -g);
		Vector gt = grav - n * DotProduct(grav, n);	// pull along the slope
		float normalForce = g * n.z;
		float speed = o.vel.Length();

		// static friction: weapons stay on gentle slopes, grenades roll down them
		if (speed < 4.0f && gt.Length() <= mu * normalForce * 1.2f)
		{
			o.vel = g_vecZero;
			o.state = PHYS_REST;
			o.nextCheck = gpGlobals->time + 0.1f;
			break;
		}

		o.vel = o.vel + gt * dt;
		speed = o.vel.Length();
		float drop = mu * normalForce * dt;
		o.vel = (speed > drop) ? o.vel * ((speed - drop) / speed) : g_vecZero;

		// spin slows down on the floor
		o.avel.y *= Phys_Clamp(1.0f - (nade ? 1.5f : 5.0f) * dt, 0.0f, 1.0f);
		o.avel.x = o.avel.z = 0.0f;
		pev->angles.y += o.avel.y * dt;

		Phys_Move(o, o.vel * dt, bounce * 0.6f, 0.0f, false);

		if (o.state == PHYS_GROUND)
		{
			if (!Phys_Support(o, dt))
			{
				Phys_TipOff(o);
				break;
			}

			o.vel = o.vel - o.normal * DotProduct(o.vel, o.normal);
		}

		Phys_Settle(o, dt);

		if (nade)
		{
			float fr = o.vel.Length() / 200.0f;
			pev->sequence = 1;
			pev->framerate = (fr < 0.5f) ? 0.0f : Phys_Clamp(fr, 0.0f, 1.0f);
		}
		break;
	}

	case PHYS_REST:
	default:
	{
		Phys_Settle(o, dt);

		if (nade)
			pev->framerate = 0.0f;

		bool moving = (o.ground && o.ground != ENT(0) && !o.ground->free && o.ground->v.velocity.Length() > 0.01f);
		if (gpGlobals->time >= o.nextCheck || moving)
		{
			o.nextCheck = gpGlobals->time + 0.1f;
			if (!Phys_Support(o, moving ? dt : 0.0f))
			{
				Phys_TipOff(o);
				break;
			}

			// too steep to stay
			Vector grav(0, 0, -g);
			Vector gt = grav - o.normal * DotProduct(grav, o.normal);
			if (gt.Length() > mu * g * o.normal.z * 1.2f)
				o.state = PHYS_GROUND;
		}
		break;
	}
	}

	Phys_SetFlags(o);
}

// wake an object that got hit
static void Phys_Wake(PhysObj_t &o)
{
	if (o.state == PHYS_REST)
		o.state = PHYS_GROUND;

	if (o.state == PHYS_GROUND && o.vel.z > 60.0f)
		o.state = PHYS_AIR;
}

// objects push each other, players kick them
static void Phys_Collide()
{
	if (PV(phys_push) > 0.0f)
	{
		for (int i = 0; i < g_physCount; i++)
		{
			PhysObj_t &a = g_phys[i];
			if (!Phys_Valid(a))
				continue;

			for (int j = i + 1; j < g_physCount; j++)
			{
				PhysObj_t &b = g_phys[j];
				if (!Phys_Valid(b))
					continue;

				if (a.state == PHYS_REST && b.state == PHYS_REST)
					continue;

				if (a.state == PHYS_HELD && b.state == PHYS_HELD)
					continue;

				Vector d = b.ed->v.origin - a.ed->v.origin;
				float minDist = a.radius + b.radius;

				if (fabs(d.z) > 10.0f)
					continue;

				bool flat = (a.state != PHYS_AIR && b.state != PHYS_AIR);
				if (flat)
					d.z = 0.0f;

				float dist = d.Length();
				if (dist >= minDist)
					continue;

				Vector n = (dist > 0.01f) ? d * (1.0f / dist) : Vector(RANDOM_FLOAT(-1, 1), RANDOM_FLOAT(-1, 1), 0).Normalize();

				// held = cannot be moved by others
				float ima = (a.state == PHYS_HELD) ? 0.0f : 1.0f / a.mass;
				float imb = (b.state == PHYS_HELD) ? 0.0f : 1.0f / b.mass;
				if (ima + imb <= 0.0f)
					continue;

				// separate (not into walls)
				float overlap = (minDist - dist) * PV(phys_push);
				TraceResult tr;
				if (ima > 0.0f)
				{
					Vector to = a.ed->v.origin - n * (overlap * ima / (ima + imb));
					UTIL_TraceLine(a.ed->v.origin, to, ignore_monsters, a.ed, &tr);
					UTIL_SetOrigin(&a.ed->v, tr.vecEndPos);
				}
				if (imb > 0.0f)
				{
					Vector to = b.ed->v.origin + n * (overlap * imb / (ima + imb));
					UTIL_TraceLine(b.ed->v.origin, to, ignore_monsters, b.ed, &tr);
					UTIL_SetOrigin(&b.ed->v, tr.vecEndPos);
				}

				// bounce off each other
				float vn = DotProduct(b.vel - a.vel, n);
				if (vn < 0.0f)
				{
					float e = 0.3f;
					float jimp = -(1.0f + e) * vn / (ima + imb) * PV(phys_push);
					a.vel = a.vel - n * (jimp * ima);
					b.vel = b.vel + n * (jimp * imb);

					if (a.state != PHYS_HELD) Phys_Wake(a);
					if (b.state != PHYS_HELD) Phys_Wake(b);

					Phys_PlayHit(-vn > 120.0f ? a : b, -vn * 0.7f);
				}
				else
				{
					if (a.state == PHYS_REST) a.state = PHYS_GROUND;
					if (b.state == PHYS_REST) b.state = PHYS_GROUND;
				}
			}
		}
	}

	if (PV(phys_playerpush) > 0.0f)
	{
		for (int p = 1; p <= gpGlobals->maxClients; p++)
		{
			CBasePlayer *pPlayer = UTIL_PlayerByIndex(p);
			if (!pPlayer || !pPlayer->IsAlive() || pPlayer->pev->solid == SOLID_NOT)
				continue;

			Vector pv = pPlayer->pev->velocity;
			pv.z = 0.0f;
			float pspeed = pv.Length();
			if (pspeed < 90.0f)
				continue;

			Vector mins = pPlayer->pev->absmin, maxs = pPlayer->pev->absmax;

			for (int i = 0; i < g_physCount; i++)
			{
				PhysObj_t &o = g_phys[i];
				if (!Phys_Valid(o) || o.state == PHYS_HELD || o.state == PHYS_AIR)
					continue;

				Vector op = o.ed->v.origin;
				float r = o.radius;
				if (op.x < mins.x - r || op.x > maxs.x + r || op.y < mins.y - r || op.y > maxs.y + r)
					continue;
				if (op.z < mins.z - 4.0f || op.z > maxs.z)
					continue;

				Vector d = op - pPlayer->pev->origin;
				d.z = 0.0f;
				d = (d.Length() > 0.01f) ? d.Normalize() : pv * (1.0f / pspeed);

				// the foot nudges it aside (gently, heavy guns move less)
				Vector dir = (pv * (0.5f / pspeed) + d).Normalize();
				float want = pspeed * 0.6f * PV(phys_playerpush) / o.mass;
				if (want > 1.0f && DotProduct(o.vel, dir) < want)
				{
					o.vel = dir * want;
					o.vel.z = (PV(phys_playerpush) > 1.0f && pspeed > 200.0f) ? 30.0f * (PV(phys_playerpush) - 1.0f) : 0.0f;
					if (o.type == PHYS_WEAPON)
						o.avel.y = RANDOM_FLOAT(-120.0f, 120.0f) * PV(phys_playerpush);
					o.state = (o.vel.z > 0.0f) ? PHYS_AIR : PHYS_GROUND;
					Phys_PlayHit(o, want);
				}
			}
		}
	}
}

// an explosion (RadiusDamage) throws the objects around
void Phys_Blast(const Vector &src, float damage, float radius, entvars_t *pevInflictor)
{
	if (PV(phys_allow) <= 0.0f || PV(phys_blast) <= 0.0f || radius <= 0.0f)
		return;

	for (int i = 0; i < g_physCount; i++)
	{
		PhysObj_t &o = g_phys[i];
		if (!Phys_Valid(o) || &o.ed->v == pevInflictor)
			continue;

		Vector d = o.ed->v.origin - src;
		float dist = d.Length();
		if (dist > radius)
			continue;

		TraceResult tr;
		UTIL_TraceLine(src + Vector(0, 0, 8), o.ed->v.origin + Vector(0, 0, 4), ignore_monsters, o.ed, &tr);
		if (tr.flFraction < 0.95f && tr.pHit != o.ed)
			continue;

		float f = 1.0f - dist / radius;
		float speed = damage * 10.0f * f * PV(phys_blast) * PV(phys_hit) / o.mass;
		Vector dir = (dist > 1.0f) ? d * (1.0f / dist) : Vector(0, 0, 1);
		dir.z += 0.6f;
		dir = dir.Normalize();

		if (o.state == PHYS_HELD)
			continue;

		o.vel = o.vel + dir * speed;
		o.state = PHYS_AIR;
		if (o.type == PHYS_WEAPON)
			o.avel = Vector(RANDOM_FLOAT(-600, 600), RANDOM_FLOAT(-600, 600), RANDOM_FLOAT(-600, 600)) * (0.3f + f);
		Phys_SetFlags(o);
	}
}

// a bullet (CBaseEntity::FireBullets3) that passes by / hits a weapon or grenade on its way
// knocks it: the first object along the shot gets pushed and bounces up
void Phys_Bullet(const Vector &src, const Vector &end, const Vector &dir, float damage)
{
	if (PV(phys_allow) <= 0.0f || PV(phys_bullet) <= 0.0f || PV(phys_hit) <= 0.0f)
		return;

	Vector seg = end - src;
	float len = seg.Length();
	if (len < 1.0f)
		return;

	Vector fwd = seg * (1.0f / len);
	int best = -1;
	float bestT = len + 1.0f;

	for (int i = 0; i < g_physCount; i++)
	{
		PhysObj_t &o = g_phys[i];
		if (!Phys_Valid(o) || o.state == PHYS_HELD)
			continue;

		// the middle of the model is a bit above its origin (the floor)
		Vector c = o.ed->v.origin + Vector(0, 0, 2);
		float t = Phys_Clamp(DotProduct(c - src, fwd), 0.0f, len);
		float dist = (src + fwd * t - c).Length();

		if (dist > o.radius + 3.0f || t >= bestT)
			continue;

		best = i;
		bestT = t;
	}

	if (best < 0)
		return;

	PhysObj_t &o = g_phys[best];
	float speed = Phys_Clamp(damage, 5.0f, 150.0f) * 5.0f * PV(phys_bullet) * PV(phys_hit) / o.mass;

	Vector push = dir;
	push.z = 0.0f;
	push = (push.Length() > 0.01f) ? push.Normalize() : Vector(0, 0, 0);

	o.vel = o.vel + push * speed;
	o.vel.z = Q_max(o.vel.z, 0.0f) + 60.0f + speed * 0.45f; // jumps up off the floor
	o.state = PHYS_AIR;

	if (o.type == PHYS_WEAPON && PV(phys_spin) > 0.0f)
	{
		float k = Phys_Clamp(speed / 300.0f, 0.3f, 2.0f) * PV(phys_spin);
		o.avel = o.avel + Vector(RANDOM_FLOAT(-400, 400), RANDOM_FLOAT(-600, 600), RANDOM_FLOAT(-400, 400)) * k;
	}

	Phys_SetFlags(o);
	o.nextSound = 0.0f;
	Phys_PlayHit(o, 200.0f);
}

static void Grab_Send(int idx, int state)
{
	CBasePlayer *pPlayer = UTIL_PlayerByIndex(idx);
	if (!pPlayer || !gmsgGrabState || pPlayer->IsBot())
		return;

	MESSAGE_BEGIN(MSG_ONE, gmsgGrabState, nullptr, pPlayer->pev);
		WRITE_BYTE(state); // 0 = nothing, 1 = holding, 2 = thrown (no shooting until +attack is released)
	MESSAGE_END();
}

static void Grab_Drop(int idx, bool thrown)
{
	int h = g_grabHeld[idx];
	g_grabHeld[idx] = 0;
	Grab_Send(idx, thrown ? 2 : 0);

	if (h <= 0 || h > g_physCount)
		return;

	PhysObj_t &o = g_phys[h - 1];
	if (o.state == PHYS_HELD && o.holder == idx)
	{
		o.state = PHYS_AIR;
		o.holder = 0;
		if (Phys_Valid(o))
			Phys_SetFlags(o);
	}
}

// every frame (StartFrame)
void Phys_Frame()
{
	float now = gpGlobals->time;

	if (g_physLastTime < 0.0f || now < g_physLastTime)
	{
		// new map
		g_physCount = 0;
		Q_memset(g_grabHeld, 0, sizeof(g_grabHeld));
		Q_memset(g_grabBlockAttack, 0, sizeof(g_grabBlockAttack));
		g_physLastTime = now;
		return;
	}

	float dt = now - g_physLastTime;
	g_physLastTime = now;

	if (PV(phys_allow) <= 0.0f)
	{
		if (g_physCount)
		{
			for (int i = 0; i < g_physCount; i++)
				Phys_Release(g_phys[i]);
			g_physCount = 0;
			for (int i = 1; i <= MAX_CLIENTS; i++)
			{
				if (g_grabHeld[i])
					Grab_Send(i, 0);
				g_grabHeld[i] = 0;
			}
		}
		return;
	}

	if (dt <= 0.0f)
		return;

	if (dt > 0.1f)
		dt = 0.1f;

	// new weapons on the floor / new grenades in the air
	edict_t *ed = nullptr;
	CBaseEntity *pEnt = nullptr;
	while ((pEnt = UTIL_FindEntityByClassname(pEnt, "weaponbox")))
	{
		ed = pEnt->edict();
		if (pEnt->pev->movetype == MOVETYPE_TOSS && !(pEnt->pev->flags & FL_KILLME) && !(pEnt->pev->effects & EF_NODRAW))
			Phys_Adopt(ed, PHYS_WEAPON);
	}

	if (PV(phys_nades) > 0.0f)
	{
		pEnt = nullptr;
		while ((pEnt = UTIL_FindEntityByClassname(pEnt, "grenade")))
		{
			CGrenade *pNade = (CGrenade *)pEnt;
			if (pEnt->pev->movetype == MOVETYPE_BOUNCE && !pNade->m_bIsC4 && !(pEnt->pev->effects & EF_NODRAW) && !(pEnt->pev->flags & FL_KILLME))
				Phys_Adopt(pEnt->edict(), PHYS_NADE);
		}
	}

	// sub steps: fast objects do not go through thin things in one big step
	int steps = (dt > 0.02f) ? 2 : 1;
	float sdt = dt / steps;

	for (int s = 0; s < steps; s++)
	{
		for (int i = 0; i < g_physCount; i++)
		{
			if (Phys_Valid(g_phys[i]))
				Phys_Step(g_phys[i], sdt);
		}
	}

	Phys_Collide();

	// forget removed objects (keep the indices of held ones valid: only shrink from the end)
	while (g_physCount > 0 && !Phys_Valid(g_phys[g_physCount - 1]))
		g_physCount--;

	for (int i = 1; i <= MAX_CLIENTS; i++)
	{
		int h = g_grabHeld[i];
		if (h && (h > g_physCount || !Phys_Valid(g_phys[h - 1]) || g_phys[h - 1].state != PHYS_HELD))
		{
			g_grabHeld[i] = 0;
			Grab_Send(i, 0);
		}
	}
}

// the object the player is looking at, -1 = none
static int Grab_Find(CBasePlayer *pPlayer)
{
	UTIL_MakeVectors(pPlayer->pev->v_angle);
	Vector eye = pPlayer->pev->origin + pPlayer->pev->view_ofs;
	Vector fwd = gpGlobals->v_forward;
	float range = Phys_Clamp(PV(grab_range), 32.0f, 400.0f);

	int best = -1;
	float bestT = range + 1.0f;

	for (int i = 0; i < g_physCount; i++)
	{
		PhysObj_t &o = g_phys[i];
		if (!Phys_Valid(o) || o.state == PHYS_HELD)
			continue;

		if (o.type == PHYS_NADE && PV(grab_nades) <= 0.0f)
			continue;

		if (o.type == PHYS_WEAPON)
		{
			CWeaponBox *pBox = (CWeaponBox *)CBaseEntity::Instance(o.ed);
			if (pBox && pBox->m_bIsBomb)
				continue; // the dropped bomb cannot be carried away
		}

		Vector d = o.ed->v.origin + Vector(0, 0, 2) - eye;
		float t = DotProduct(d, fwd);
		if (t < 0.0f || t > range)
			continue;

		float perp = (d - fwd * t).Length();
		if (perp > o.radius + 6.0f + t * 0.1f)
			continue;

		TraceResult tr;
		UTIL_TraceLine(eye, o.ed->v.origin + Vector(0, 0, 2), ignore_monsters, pPlayer->edict(), &tr);
		if (tr.flFraction < 0.97f)
			continue;

		if (t < bestT)
		{
			bestT = t;
			best = i;
		}
	}

	if (best < 0)
		return -1;

	// a planted bomb or a hostage closer in the same direction: leave +use to them
	CBaseEntity *pOther = nullptr;
	while ((pOther = UTIL_FindEntityInSphere(pOther, eye, bestT + 16.0f)))
	{
		bool bomb = FClassnameIs(pOther->pev, "grenade") && ((CGrenade *)pOther)->m_bIsC4;
		bool hostage = FClassnameIs(pOther->pev, "hostage_entity");
		if (!bomb && !hostage)
			continue;

		Vector d = pOther->Center() - eye;
		float t = DotProduct(d, fwd);
		if (t > 0.0f && t < bestT + 8.0f && (d - fwd * t).Length() < 24.0f)
			return -1;
	}

	return best;
}

static int g_grabPrevBtn[MAX_CLIENTS + 1];	// real buttons of the last frame (pev->button gets cut below)
static bool g_grabBlockUse[MAX_CLIENTS + 1];	// after letting go: +use does nothing until it is released
static bool g_grabBlockAttack2[MAX_CLIENTS + 1];

static void Grab_Strip(CBasePlayer *pPlayer, int bits)
{
	pPlayer->pev->button &= ~bits;
	pPlayer->m_afButtonPressed &= ~bits;
}

// every frame for every player, before the weapons (top of CBasePlayer::PostThink)
void Grab_Think(CBasePlayer *pPlayer)
{
	int idx = pPlayer->entindex();
	if (idx < 1 || idx > MAX_CLIENTS)
		return;

	// own edge detection: the engine's m_afButtonPressed is spoiled by the cut buttons
	const int btn = pPlayer->pev->button;
	const int pressed = btn & ~g_grabPrevBtn[idx];
	g_grabPrevBtn[idx] = btn;

	if (g_grabBlockAttack[idx])
	{
		if (btn & IN_ATTACK) Grab_Strip(pPlayer, IN_ATTACK);
		else g_grabBlockAttack[idx] = false;
	}

	if (g_grabBlockAttack2[idx])
	{
		if (btn & IN_ATTACK2) Grab_Strip(pPlayer, IN_ATTACK2);
		else g_grabBlockAttack2[idx] = false;
	}

	if (g_grabBlockUse[idx])
	{
		if (btn & IN_USE) Grab_Strip(pPlayer, IN_USE);
		else g_grabBlockUse[idx] = false;
	}

	if (!pPlayer->IsAlive() || PV(phys_allow) <= 0.0f || PV(grab_allow) <= 0.0f)
	{
		if (g_grabHeld[idx])
			Grab_Drop(idx, false);
		return;
	}

	const bool holdMode = PV(grab_hold) > 0.0f; // 1 = carry while +use is held, 0 = press to pick up / press to drop
	int h = g_grabHeld[idx];

	if (h)
	{
		PhysObj_t &o = g_phys[h - 1];

		if (holdMode ? !(btn & IN_USE) : (pressed & IN_USE) != 0)
		{
			// put it down
			o.vel = pPlayer->pev->velocity;
			Grab_Drop(idx, false);
			if (btn & IN_USE)
			{
				g_grabBlockUse[idx] = true;
				Grab_Strip(pPlayer, IN_USE);
			}
			return;
		}

		if (pressed & IN_ATTACK)
		{
			// throw it
			UTIL_MakeVectors(pPlayer->pev->v_angle);
			o.vel = pPlayer->pev->velocity + gpGlobals->v_forward * Phys_Clamp(PV(grab_throw), 0.0f, 3000.0f) / (o.type == PHYS_NADE ? 1.0f : Phys_Clamp(o.mass * 0.7f, 1.0f, 3.0f));
			o.ed->v.owner = pPlayer->edict(); // does not hit the thrower
			if (o.type == PHYS_WEAPON && PV(phys_spin) > 0.0f)
				o.avel = Vector(RANDOM_FLOAT(-300, 300), RANDOM_FLOAT(-500, 500), RANDOM_FLOAT(-300, 300)) * PV(phys_spin);
			o.bounces = 0;
			g_grabBlockAttack[idx] = true;
			g_grabBlockUse[idx] = (btn & IN_USE) != 0;
			Grab_Strip(pPlayer, IN_ATTACK | IN_ATTACK2 | IN_USE);
			EMIT_SOUND_DYN(pPlayer->edict(), CHAN_ITEM, "weapons/knife_slash1.wav", 0.6f, ATTN_NORM, 0, 110);
			Grab_Drop(idx, true);
			return;
		}

		if (pressed & IN_ATTACK2)
		{
			o.vel = pPlayer->pev->velocity;
			g_grabBlockAttack2[idx] = true;
			g_grabBlockUse[idx] = (btn & IN_USE) != 0;
			Grab_Strip(pPlayer, IN_ATTACK2 | IN_USE);
			Grab_Drop(idx, false);
			return;
		}

		// hands busy: no shooting, no other +use
		Grab_Strip(pPlayer, IN_ATTACK | IN_ATTACK2 | IN_USE);
		return;
	}

	if (!(pressed & IN_USE) || g_grabBlockUse[idx])
		return;

	int i = Grab_Find(pPlayer);
	if (i < 0)
		return; // normal +use (doors, hostages, bomb)

	PhysObj_t &o = g_phys[i];

	// someone else's? take it from them
	for (int p = 1; p <= MAX_CLIENTS; p++)
	{
		if (g_grabHeld[p] == i + 1)
			Grab_Drop(p, false);
	}

	o.state = PHYS_HELD;
	o.holder = idx;
	o.holdDist = Phys_Clamp(PV(grab_dist), 24.0f, 200.0f) + o.halfLen * 0.5f;
	o.holdYaw = Phys_AngleNorm(o.ed->v.angles.y - pPlayer->pev->v_angle.y);
	o.rollBase = 0.0f;
	o.ed->v.owner = pPlayer->edict();
	Phys_SetFlags(o);

	g_grabHeld[idx] = i + 1;
	Grab_Strip(pPlayer, IN_USE | IN_ATTACK | IN_ATTACK2);
	EMIT_SOUND_DYN(pPlayer->edict(), CHAN_ITEM, "items/weapondrop1.wav", 0.5f, ATTN_NORM, 0, 130);
	Grab_Send(idx, 1);
}

void Grab_Reset(edict_t *pEntity)
{
	int idx = ENTINDEX(pEntity);
	if (idx < 1 || idx > MAX_CLIENTS)
		return;

	if (g_grabHeld[idx])
		Grab_Drop(idx, false);

	g_grabBlockAttack[idx] = false;
	g_grabBlockAttack2[idx] = false;
	g_grabBlockUse[idx] = false;
	g_grabPrevBtn[idx] = 0;
}
''' % {'M': MARK}

# ---------------------------------------------------------------------------------------
# 1. client.cpp: physics + grab code, user message, StartFrame, connect / disconnect
# ---------------------------------------------------------------------------------------
p = path('dlls', 'client.cpp')
s = begin(p)
if s is not None:
    m = re.search(r'\nint\s+gmsgItemStatus\s*=\s*0\s*;[^\n]*\n', s)
    if not m:
        fail('client.cpp: gmsgItemStatus not found')
    else:
        s = s[:m.end()] + CODE + s[m.end():]

    m = re.search(r'\n([ \t]*)gmsgItemStatus\s*=\s*REG_USER_MSG\s*\(\s*"ItemStatus"\s*,\s*1\s*\)\s*;[^\n]*\n', s)
    if not m:
        fail('client.cpp: REG_USER_MSG("ItemStatus") not found')
    else:
        s = s[:m.end()] + '%sgmsgGrabState = REG_USER_MSG("GrabState", 1); // %s\n' % (m.group(1), MARK) + s[m.end():]

    m = re.search(r'void\s+EXT_FUNC\s+StartFrame\s*\(\s*\)\s*\{[^\n]*\n', s)
    if not m:
        fail('client.cpp: StartFrame not found')
    else:
        s = s[:m.end()] + '\tPhys_Frame(); // %s\n' % MARK + s[m.end():]

    for fn in ('ClientPutInServer', 'ClientDisconnect'):
        m = re.search(r'void\s+EXT_FUNC\s+' + fn + r'\s*\(\s*edict_t\s*\*\s*pEntity\s*\)\s*\{[^\n]*\n', s)
        if not m:
            fail('client.cpp: %s not found' % fn)
        else:
            s = s[:m.end()] + '\tGrab_Reset(pEntity); // %s\n' % MARK + s[m.end():]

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
        cv = [('phys_allow', 'mp_phys', '1', '0 = dropped weapons / grenades use the old engine physics'),
              ('phys_nades', 'mp_phys_nades', '1', 'thrown grenades use the new physics too'),
              ('phys_bounce', 'mp_phys_bounce', '0.3', 'weapons: speed kept after a hit (0..1)'),
              ('phys_nade_bounce', 'mp_phys_nade_bounce', '0.45', 'grenades: speed kept after a hit (0..1)'),
              ('phys_friction', 'mp_phys_friction', '0.6', 'weapons: floor friction'),
              ('phys_nade_friction', 'mp_phys_nade_friction', '0.2', 'grenades: floor friction (rolling)'),
              ('phys_nade_gravity', 'mp_phys_nade_gravity', '0', 'grenade gravity, 0 = keep CS 0.55'),
              ('phys_spin', 'mp_phys_spin', '1', 'spinning in the air / after hits'),
              ('phys_tip', 'mp_phys_tip', '1', 'weapons tip over ledges'),
              ('phys_push', 'mp_phys_push', '1', 'objects push each other'),
              ('phys_playerpush', 'mp_phys_playerpush', '0.35', 'players walking over objects nudge them (0 = no push)'),
              ('phys_lifetime', 'mp_phys_lifetime', '300', 'seconds a dropped weapon stays (0 = gone right away, -1 = mp_item_staytime)'),
              ('phys_max', 'mp_phys_max', '64', 'most dropped weapons on the floor, the oldest disappear first (0 = no limit)'),
              ('phys_bullet', 'mp_phys_bullet', '1', 'bullets knock objects (multiplier, 0 = off)'),
              ('phys_hit', 'mp_phys_hit', '1', 'bullets + explosions knock objects (multiplier, menu slider)'),
              ('phys_blast', 'mp_phys_blast', '1', 'explosions throw objects (multiplier)'),
              ('grab_allow', 'mp_grab', '1', '+use picks up weapons / grenades like Half-Life 2'),
              ('grab_nades', 'mp_grab_nades', '1', 'live grenades can be picked up'),
              ('grab_range', 'mp_grab_range', '96', 'reach of +use pick up'),
              ('grab_dist', 'mp_grab_dist', '50', 'carry distance in front of the eyes'),
              ('grab_throw', 'mp_grab_throw', '700', 'throw speed'),
              ('grab_hold', 'mp_grab_hold', '1', '1 = carry while +use is held, 0 = press +use to pick up / again to drop')]
        decl = ''.join('cvar_t %s = { "%s", "%s", FCVAR_SERVER, 0.0f, nullptr }; // %s %s\n' % (v, n, d, MARK, c) for v, n, d, c in cv)
        decl += 'void Phys_RegisterCvar(cvar_t *cv); // %s client.cpp: also works when the menu made the cvar first\n' % MARK
        reg = ''.join('%sPhys_RegisterCvar(&%s); // %s\n' % (m2.group(1), v, MARK) for v, n, d, c in cv)
        s = s[:m.end()] + decl + s[m.end():m2.end()] + reg + s[m2.end():]
        write(p, s)
        print('patched (mp_phys*, mp_grab*): dlls/game.cpp')

# ---------------------------------------------------------------------------------------
# 3. player.cpp: Grab_Think at the top of PostThink (before the weapons shoot)
# ---------------------------------------------------------------------------------------
p = path('dlls', 'player.cpp')
s = begin(p)
if s is not None:
    m = re.search(r'void\s+EXT_FUNC\s+CBasePlayer::__API_HOOK\(PostThink\)\(\)\s*\{[^\n]*\n', s)
    if not m:
        fail('player.cpp: PostThink not found')
    else:
        s = s[:m.start()] + 'void Grab_Think(CBasePlayer *pPlayer); // %s\n\n' % MARK + s[m.start():m.end()] + '\tGrab_Think(this); // %s\n' % MARK + s[m.end():]
        write(p, s)
        print('patched (Grab_Think): dlls/player.cpp')

# ---------------------------------------------------------------------------------------
# 4. combat.cpp: explosions throw weapons / grenades
# ---------------------------------------------------------------------------------------
p = path('dlls', 'combat.cpp')
s = begin(p)
if s is not None:
    n = 0
    for fn in ('RadiusDamage', 'RadiusDamage2'):
        m = re.search(r'\nvoid\s+' + fn + r'\s*\(\s*Vector\s+vecSrc\s*,\s*entvars_t\s*\*\s*pevInflictor\s*,\s*entvars_t\s*\*\s*pevAttacker\s*,\s*float\s+flDamage\s*,\s*float\s+flRadius\s*,[^)]*\)\s*\{[^\n]*\n', s)
        if not m:
            fail('combat.cpp: %s not found' % fn)
            continue
        s = s[:m.end()] + '\tPhys_Blast(vecSrc, flDamage, flRadius, pevInflictor); // %s\n' % MARK + s[m.end():]
        n += 1
    if n:
        m = re.search(r'\nvoid\s+RadiusDamage\s*\(\s*Vector\s+vecSrc', s)
        s = s[:m.start()] + '\nvoid Phys_Blast(const Vector &src, float damage, float radius, entvars_t *pevInflictor); // %s\n' % MARK + s[m.start():]
    write(p, s)
    print('patched (Phys_Blast): dlls/combat.cpp')

# ---------------------------------------------------------------------------------------
# 5. cbase.cpp: bullets knock weapons / grenades (FireBullets3, after the trace)
# ---------------------------------------------------------------------------------------
p = path('dlls', 'cbase.cpp')
s = begin(p)
if s is not None:
    m = re.search(r'\nVectorRef\s+CBaseEntity::__API_HOOK\(FireBullets3\)\(', s)
    if not m:
        fail('cbase.cpp: FireBullets3 not found')
    else:
        m2 = re.compile(r'\n([ \t]*)char\s+cTextureType\s*=\s*UTIL_TextureHit\s*\(\s*&tr\s*,\s*vecSrc\s*,\s*vecEnd\s*\)\s*;').search(s, m.end())
        if not m2:
            fail('cbase.cpp: UTIL_TextureHit in FireBullets3 not found')
        else:
            s = (s[:m2.start()] + '\n%sPhys_Bullet(vecSrc, tr.vecEndPos, vecDir, (float)iCurrentDamage); // %s' % (m2.group(1), MARK)
                 + s[m2.start():])
            s = s[:m.start()] + '\nvoid Phys_Bullet(const Vector &src, const Vector &end, const Vector &dir, float damage); // %s\n' % MARK + s[m.start():]
            write(p, s)
            print('patched (Phys_Bullet): dlls/cbase.cpp')

if FAILED:
    print('physics patch FAILED:', len(FAILED), 'error(s)')
    sys.exit(1)
print('physics patch done')
