#!/usr/bin/env python3
# [portal2] Skill 2: Portal-style gates shot onto walls (server, ReGameDLL).
#
# Client command "portal2_sv" (client commands portal2 / bancong, touch button touch/portal2)
# takes the portal gun out / puts it away (models/v_portal.mdl, p_portal.mdl, sound/weapons/
# portal-1/2.wav when present). While it is out the weapon cannot fire and ATTACK shoots:
#   1st shot  : shoots the BLUE gate onto the wall you aim at (a rectangle, mp_portal2_w x
#               mp_portal2_h units, stands on the floor when the floor is close)
#   2nd shot  : shoots the ORANGE gate. Now the pair works:
#               walk into one gate -> you come out of the other one, view and speed turned
#               the same way (like the game Portal). Players and bots, any team.
#               The pair stays mp_portal2_life seconds (60), the skill can be used again
#               after mp_portal2_cooldown seconds (10); using it again removes the old pair
#               and shoots a new blue gate.
#   Walls, floors and ceilings of the map itself (no slopes), the whole gate must fit on it.
#   A floor gate swallows whoever stands on / falls into it, a ceiling gate whoever jumps into it.
#   A blue gate without an orange one disappears after mp_portal2_life seconds too.
#   Gates are removed at the start of each round.
#
#   ATTACK2 (with the gun out) switches the THROUGH-WALL mode on / off (mp_portal2_thru 1).
#   In that mode one ATTACK makes the whole pair: the BLUE gate on the wall you aim at and the
#   ORANGE gate on the other side of that wall. Only when there is room inside the map behind
#   the wall (a player fits there); the outer walls of the map have nothing behind them (outside
#   the map is solid for the engine), so nothing is made there. Thick walls work too, up to
#   mp_portal2_thru_max units (512). Floors and ceilings too: a floor gate -> orange gate on the
#   ceiling of the room below, a ceiling gate -> orange gate on the floor above.
#
# The gates are drawn by the client (cl_dll/portal2.cpp: each gate shows the view out of the
# other one). The server sends the user message "Portal2" to everybody:
#   byte owner, byte gate (0 blue, 1 orange), byte on, [coord x y z, short n xyz*10000,
#   short up xyz*10000, short half width, short half height]
#
# Cvars: mp_portal2 1, mp_portal2_cooldown 10, mp_portal2_life 60, mp_portal2_w 56,
#        mp_portal2_h 96, mp_portal2_range 4096, mp_portal2_bullets 1,
#        mp_portal2_thru 1, mp_portal2_thru_max 512
#
# Run after the other patches:
#   python3 regamedll_patch/patch_portal2.py 3rdparty/ReGameDLL_CS
import os
import re
import sys

root = sys.argv[1] if len(sys.argv) > 1 else '3rdparty/ReGameDLL_CS'
MARK = '[portal2]'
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
// %(M)s ---- skill 2: Portal-style gates on walls --------------------------------------------
int gmsgPortal2 = 0;
int gmsgPortal2Gun = 0;

// portal gun (not a weapon): "portal2_sv" takes it out / puts it away. While it is out the weapon
// cannot fire, attack shoots the gates, attack2 = through-wall mode. The client draws models/v_portal.mdl.
#define PORTAL2_GUN_P    "models/p_portal.mdl"
#define PORTAL2_GUN_V    "models/v_portal.mdl"
#define PORTAL2_GUN_SND1 "weapons/portal-1.wav"
#define PORTAL2_GUN_SND2 "weapons/portal-2.wav"

extern cvar_t portal2_allow;
extern cvar_t portal2_cooldown;
extern cvar_t portal2_life;
extern cvar_t portal2_w;
extern cvar_t portal2_h;
extern cvar_t portal2_range;
extern cvar_t portal2_bullets;
extern cvar_t portal2_thru;
extern cvar_t portal2_thru_max;

struct portal2_gate_t
{
	bool on;
	Vector o;        // centre, on the wall surface
	Vector f, r, u;  // out of the wall, along the wall, up
	float hw, hh;    // half width / half height
};

struct portal2_owner_t
{
	portal2_gate_t g[2];
	int next;          // which gate the next press shoots
	float dieTime;     // the gates disappear
	float createTime;
	float nextUse;     // cooldown
};

static portal2_owner_t g_p2[MAX_CLIENTS + 1];
static float g_p2LastTp[MAX_CLIENTS + 1];   // last teleport of a player
static float g_p2PutTime[MAX_CLIENTS + 1];  // connected at
static bool g_p2Synced[MAX_CLIENTS + 1];    // got the gates that existed when he joined
static float g_p2GlobalTime = -1.0f;
static bool g_p2Gun[MAX_CLIENTS + 1];           // the portal gun is out
static string_t g_p2GunSavedP[MAX_CLIENTS + 1]; // the weapon's p_ model
static bool g_p2HasP = false, g_p2Snd1 = false, g_p2Snd2 = false;
static bool g_p2Thru[MAX_CLIENTS + 1];          // through-wall mode (attack2 switches it)

static float Portal2_Cv(cvar_t &cv, float def, float lo, float hi)
{
	float v = cv.value;

	if (v <= 0.0f) v = def;
	if (v < lo) v = lo;
	if (v > hi) v = hi;

	return v;
}

static void Portal2_WriteGate(int owner, int which)
{
	const portal2_gate_t &g = g_p2[owner].g[which];

	WRITE_BYTE(owner);
	WRITE_BYTE(which);
	WRITE_BYTE(g.on ? 1 : 0);

	if (g.on)
	{
		WRITE_COORD(g.o.x);
		WRITE_COORD(g.o.y);
		WRITE_COORD(g.o.z);
		WRITE_SHORT(int(g.f.x * 10000.0f));
		WRITE_SHORT(int(g.f.y * 10000.0f));
		WRITE_SHORT(int(g.f.z * 10000.0f));
		WRITE_SHORT(int(g.u.x * 10000.0f));
		WRITE_SHORT(int(g.u.y * 10000.0f));
		WRITE_SHORT(int(g.u.z * 10000.0f));
		WRITE_SHORT(int(g.hw));
		WRITE_SHORT(int(g.hh));
	}
}

static void Portal2_Send(int owner, int which, edict_t *to)
{
	if (!gmsgPortal2)
		return;

	if (to)
		MESSAGE_BEGIN(MSG_ONE, gmsgPortal2, nullptr, to);
	else
		MESSAGE_BEGIN(MSG_ALL, gmsgPortal2);

	Portal2_WriteGate(owner, which);
	MESSAGE_END();
}

static void Portal2_RemovePair(int owner)
{
	portal2_owner_t &po = g_p2[owner];

	for (int i = 0; i < 2; i++)
	{
		if (po.g[i].on)
		{
			po.g[i].on = false;
			Portal2_Send(owner, i, nullptr);
		}
	}

	po.next = 0;
}

static bool Portal2_FileExists(const char *name)
{
	int len = 0;
	byte *data = LOAD_FILE_FOR_ME((char *)name, &len);

	if (!data)
		return false;

	FREE_FILE(data);
	return len > 0;
}

// to the gun's owner: 0 put away, 1 out, 2 shot blue, 3 shot orange
static void Portal2_GunSend(CBasePlayer *pPlayer, int what)
{
	if (!gmsgPortal2Gun || !pPlayer || pPlayer->IsBot())
		return;

	MESSAGE_BEGIN(MSG_ONE, gmsgPortal2Gun, nullptr, pPlayer->pev);
	WRITE_BYTE(what);
	MESSAGE_END();
}

void Portal2_Precache()
{
	// new map: forget the gates of the last map
	for (int i = 0; i <= MAX_CLIENTS; i++)
	{
		g_p2[i].g[0].on = g_p2[i].g[1].on = false;
		g_p2[i].next = 0;
		g_p2[i].nextUse = 0.0f;
		g_p2LastTp[i] = 0.0f;
		g_p2Synced[i] = false;
	}

	g_p2GlobalTime = -1.0f;

	PRECACHE_SOUND("debris/beamstart1.wav");
	PRECACHE_SOUND("debris/beamstart2.wav");

	// the portal gun files, when they are there
	for (int i = 0; i <= MAX_CLIENTS; i++)
	{
		g_p2Gun[i] = false;
		g_p2GunSavedP[i] = 0;
		g_p2Thru[i] = false;
	}

	if (Portal2_FileExists(PORTAL2_GUN_V))
		PRECACHE_MODEL((char *)PORTAL2_GUN_V);

	g_p2HasP = Portal2_FileExists(PORTAL2_GUN_P);

	if (g_p2HasP)
		PRECACHE_MODEL((char *)PORTAL2_GUN_P);

	g_p2Snd1 = Portal2_FileExists("sound/" PORTAL2_GUN_SND1);
	g_p2Snd2 = Portal2_FileExists("sound/" PORTAL2_GUN_SND2);

	if (g_p2Snd1) PRECACHE_SOUND((char *)PORTAL2_GUN_SND1);
	if (g_p2Snd2) PRECACHE_SOUND((char *)PORTAL2_GUN_SND2);
}

static void Portal2_Reset(edict_t *pEntity)
{
	int idx = ENTINDEX(pEntity);

	if (idx < 1 || idx > MAX_CLIENTS)
		return;

	g_p2LastTp[idx] = 0.0f;
	g_p2PutTime[idx] = gpGlobals->time;
	g_p2Synced[idx] = false;
	g_p2[idx].nextUse = 0.0f;
	g_p2Gun[idx] = false;
	g_p2GunSavedP[idx] = 0;
	g_p2Thru[idx] = false;
}

static bool Portal2_IsWorld(edict_t *pHit)
{
	return pHit && ENTINDEX(pHit) == 0;
}

// does a gate with this centre fit on the wall? (every corner on the same flat wall, nothing in
// front of it)
static bool Portal2_Fits(const Vector &c, const Vector &f, const Vector &r, const Vector &u, float hw, float hh, edict_t *ignore)
{
	TraceResult tr;
	const float sx[5] = { -1, 1, 1, -1, 0 };
	const float sy[5] = { -1, -1, 1, 1, 0 };

	for (int i = 0; i < 5; i++)
	{
		Vector p = c + r * (hw * sx[i]) + u * (hh * sy[i]);

		// the wall is right there behind the corner
		UTIL_TraceLine(p + f * 3.0f, p - f * 3.0f, ignore_monsters, ignore, &tr);

		if (tr.fStartSolid || tr.flFraction >= 1.0f || !Portal2_IsWorld(tr.pHit))
			return false;

		if (DotProduct(tr.vecPlaneNormal, f) < 0.99f)
			return false; // another wall angle

		if (i == 4)
			break;

		// nothing between the centre and the corner (a corner of the room, a box...)
		UTIL_TraceLine(c + f * 2.0f, p + f * 2.0f, ignore_monsters, ignore, &tr);

		if (tr.fStartSolid || tr.flFraction < 1.0f)
			return false;
	}

	return true;
}

static bool Portal2_PlaceOn(CBasePlayer *pPlayer, int which, const Vector &hit, Vector f, bool wallsOnly, portal2_gate_t &out);

static bool Portal2_Place(CBasePlayer *pPlayer, int which, portal2_gate_t &out, Vector &hitPos)
{
	TraceResult tr;

	UTIL_MakeVectors(pPlayer->pev->v_angle + pPlayer->pev->punchangle);

	const Vector src = pPlayer->GetGunPosition();
	const Vector end = src + gpGlobals->v_forward * Portal2_Cv(portal2_range, 4096.0f, 64.0f, 8192.0f);

	UTIL_TraceLine(src, end, ignore_monsters, pPlayer->edict(), &tr);
	hitPos = tr.vecEndPos;

	if (tr.flFraction >= 1.0f || !Portal2_IsWorld(tr.pHit))
		return false;

	return Portal2_PlaceOn(pPlayer, which, tr.vecEndPos, tr.vecPlaneNormal, false, out);
}

// a gate on the surface at hit with normal n (wallsOnly: no floors / ceilings)
static bool Portal2_PlaceOn(CBasePlayer *pPlayer, int which, const Vector &hit, Vector f, bool wallsOnly, portal2_gate_t &out)
{
	Vector u;
	bool wall = true;

	if (fabs(f.z) <= 0.25f)
	{
		// wall: stands upright
		f.z = 0.0f;
		f = f.Normalize();
		u = Vector(0, 0, 1);
	}
	else if (fabs(f.z) >= 0.9f && !wallsOnly)
	{
		// floor / ceiling: lies flat, its "up" points the way the shooter looks
		wall = false;
		f = Vector(0, 0, (f.z > 0.0f) ? 1.0f : -1.0f);
		u = Vector(gpGlobals->v_forward.x, gpGlobals->v_forward.y, 0.0f);

		if (u.Length() < 0.01f)
			u = Vector(cos(pPlayer->pev->v_angle.y * 0.0174533f), sin(pPlayer->pev->v_angle.y * 0.0174533f), 0.0f);

		u = u.Normalize();
	}
	else
		return false; // slopes: no

	const Vector r = CrossProduct(u, f); // along the surface (right, seen from the front)

	const float hw = Portal2_Cv(portal2_w, 56.0f, 36.0f, 256.0f) * 0.5f;
	const float hh = Portal2_Cv(portal2_h, 96.0f, 76.0f, 256.0f) * 0.5f;

	Vector c = hit + f * 0.1f;

	// stand on the floor when it is close, so you can walk in
	TraceResult trf;
	trf.flFraction = 1.0f;
	trf.fStartSolid = 0;

	if (wall)
		UTIL_TraceLine(c + f * 20.0f, c + f * 20.0f - Vector(0, 0, hh * 2.0f + 64.0f), ignore_monsters, pPlayer->edict(), &trf);

	if (wall && trf.flFraction < 1.0f && !trf.fStartSolid)
	{
		float floorZ = trf.vecEndPos.z;

		if (c.z - floorZ < hh + 48.0f)
			c.z = floorZ + hh + 1.0f;
	}

	// find a spot where the whole gate fits (shift along the wall / up a little)
	static const float shifts[][2] = {
		{ 0, 0 }, { 8, 0 }, { -8, 0 }, { 16, 0 }, { -16, 0 }, { 24, 0 }, { -24, 0 },
		{ 32, 0 }, { -32, 0 }, { 0, 8 }, { 0, 16 }, { 8, 8 }, { -8, 8 }, { 0, -8 }
	};

	bool ok = false;
	Vector best = c;

	for (size_t i = 0; i < sizeof(shifts) / sizeof(shifts[0]); i++)
	{
		Vector t = c + r * shifts[i][0] + u * shifts[i][1];

		if (Portal2_Fits(t - f * 0.1f, f, r, u, hw, hh, pPlayer->edict()))
		{
			best = t;
			ok = true;
			break;
		}
	}

	if (!ok)
		return false;

	// not on top of the other gate
	const portal2_gate_t &other = g_p2[pPlayer->entindex()].g[1 - which];

	if (other.on && DotProduct(other.f, f) > 0.9f && (other.o - best).Length() < hw * 2.0f + 4.0f)
		return false;

	out.on = true;
	out.o = best - f * 0.1f;
	out.f = f;
	out.r = r;
	out.u = u;
	out.hw = hw;
	out.hh = hh;
	return true;
}

static void Portal2_Beam(CBasePlayer *pPlayer, const Vector &to, int which)
{
	const Vector from = pPlayer->GetGunPosition() + gpGlobals->v_right * 6.0f - gpGlobals->v_up * 6.0f;

	MESSAGE_BEGIN(MSG_PVS, SVC_TEMPENTITY, to);
	WRITE_BYTE(TE_BEAMPOINTS);
	WRITE_COORD(from.x); WRITE_COORD(from.y); WRITE_COORD(from.z);
	WRITE_COORD(to.x); WRITE_COORD(to.y); WRITE_COORD(to.z);
	WRITE_SHORT(g_sModelIndexLaser);
	WRITE_BYTE(0);   // start frame
	WRITE_BYTE(10);  // frame rate
	WRITE_BYTE(2);   // life 0.2 s
	WRITE_BYTE(12);  // width
	WRITE_BYTE(0);   // noise
	WRITE_BYTE(which ? 255 : 40);
	WRITE_BYTE(which ? 140 : 150);
	WRITE_BYTE(which ? 30 : 255);
	WRITE_BYTE(200); // brightness
	WRITE_BYTE(0);
	MESSAGE_END();
}

static void Portal2_Shoot(CBasePlayer *pPlayer)
{
	if (portal2_allow.value == 0.0f)
	{
		ClientPrint(pPlayer->pev, HUD_PRINTCONSOLE, "Portal gun is disabled on this server (mp_portal2 0)\n");
		return;
	}

	if (!pPlayer->IsAlive() || pPlayer->pev->deadflag != DEAD_NO)
		return;

	if (pPlayer->m_iTeam != TERRORIST && pPlayer->m_iTeam != CT)
		return;

	if (CSGameRules() && CSGameRules()->IsFreezePeriod())
		return;

	if (pPlayer->pev->movetype == MOVETYPE_NOCLIP)
		return; // skill 1 is pulling him

	const int idx = pPlayer->entindex();

	if (idx < 1 || idx > MAX_CLIENTS)
		return;

	portal2_owner_t &po = g_p2[idx];

	// the pair is complete: a new use removes it (after the cooldown)
	if (po.g[0].on && po.g[1].on)
	{
		if (gpGlobals->time < po.nextUse)
		{
			char buf[64];
			Q_snprintf(buf, sizeof(buf), "Portal gun: %%d s\n", int(po.nextUse - gpGlobals->time + 0.99f));
			ClientPrint(pPlayer->pev, HUD_PRINTCENTER, buf);
			return;
		}

		Portal2_RemovePair(idx);
	}

	const int which = po.g[0].on ? 1 : 0;
	portal2_gate_t gate;
	Vector hit;

	Portal2_GunSend(pPlayer, which ? 3 : 2);

	if (!Portal2_Place(pPlayer, which, gate, hit))
	{
		Portal2_Beam(pPlayer, hit, which);
		EMIT_SOUND(pPlayer->edict(), CHAN_WEAPON, which ? (g_p2Snd2 ? PORTAL2_GUN_SND2 : "debris/beamstart1.wav") : (g_p2Snd1 ? PORTAL2_GUN_SND1 : "debris/beamstart1.wav"), 0.6f, ATTN_NORM);
		ClientPrint(pPlayer->pev, HUD_PRINTCENTER, "Portal gun: not here (flat wall, floor or ceiling only)\n");
		return;
	}

	Portal2_Beam(pPlayer, gate.o, which);
	po.g[which] = gate;
	Portal2_Send(idx, which, nullptr);

	const float life = Portal2_Cv(portal2_life, 60.0f, 1.0f, 3600.0f);

	if (which == 0)
	{
		po.createTime = gpGlobals->time;
		po.dieTime = gpGlobals->time + life;
	}
	else
	{
		po.dieTime = gpGlobals->time + life;
		po.nextUse = gpGlobals->time + ((portal2_cooldown.value > 0.0f) ? portal2_cooldown.value : 0.0f);
	}

	EMIT_SOUND(pPlayer->edict(), CHAN_WEAPON, which ? (g_p2Snd2 ? PORTAL2_GUN_SND2 : "debris/beamstart1.wav") : (g_p2Snd1 ? PORTAL2_GUN_SND1 : "debris/beamstart1.wav"), 0.8f, ATTN_NORM);
}

// ---- through-wall mode: one shot = blue on this side of the wall + orange on the other side ----

// the "THROUGH-WALL" note at the top right of the owner's screen (off = cleared)
static void Portal2_ThruHud(CBasePlayer *pPlayer, bool on)
{
	if (!pPlayer || pPlayer->IsBot())
		return;

	hudtextparms_t t;
	Q_memset(&t, 0, sizeof(t));
	t.x = 0.80f;
	t.y = 0.10f;
	t.effect = 0;
	t.r1 = 200; t.g1 = 160; t.b1 = 255; t.a1 = 255;
	t.r2 = 200; t.g2 = 160; t.b2 = 255; t.a2 = 255;
	t.fadeinTime = 0.0f;
	t.fadeoutTime = 0.0f;
	t.holdTime = on ? 100000.0f : 0.01f;
	t.fxTime = 0.0f;
	t.channel = 3;

	UTIL_HudMessage(pPlayer, t, on ? "CHE DO: XUYEN THAU\n(attack2 = thuong)" : " ");
}

static void Portal2_ThruToggle(CBasePlayer *pPlayer)
{
	const int idx = pPlayer->entindex();

	if (idx < 1 || idx > MAX_CLIENTS)
		return;

	if (portal2_thru.value == 0.0f)
	{
		g_p2Thru[idx] = false;
		ClientPrint(pPlayer->pev, HUD_PRINTCENTER, "Portal gun: through-wall mode is off on this server (mp_portal2_thru 0)\n");
		return;
	}

	g_p2Thru[idx] = !g_p2Thru[idx];
	Portal2_ThruHud(pPlayer, g_p2Thru[idx]);
	ClientPrint(pPlayer->pev, HUD_PRINTCENTER, g_p2Thru[idx] ? "Portal gun: THROUGH-WALL mode\n" : "Portal gun: normal mode\n");
	EMIT_SOUND(pPlayer->edict(), CHAN_ITEM, "debris/beamstart2.wav", 0.4f, ATTN_NORM);
}

// is there room for a standing player right in front of the gate?
static bool Portal2_RoomInFront(const portal2_gate_t &g, edict_t *ignore)
{
	TraceResult tr;
	Vector p;

	if (fabs(g.f.z) > 0.5f)
		p = g.o + g.f * 38.0f; // floor / ceiling gate: a player just above / below it
	else
	{
		p = g.o + g.f * 20.0f;
		p.z = g.o.z - g.hh + 38.0f; // a standing player's origin on the gate's bottom edge
	}

	UTIL_TraceHull(p, p, ignore_monsters, human_hull, ignore, &tr);
	return !tr.fStartSolid && !tr.fAllSolid;
}

// from the blue gate straight into the wall until the other side: the first place behind it
// where a gate fits and a player has room. Outside the map is solid -> nothing is found there.
static bool Portal2_FindBehind(CBasePlayer *pPlayer, const portal2_gate_t &blue, portal2_gate_t &out, Vector &lastPos)
{
	const float maxDepth = Portal2_Cv(portal2_thru_max, 512.0f, 16.0f, 4096.0f);
	const Vector in = blue.f * -1.0f;
	bool inSolid = false;

	lastPos = blue.o;

	for (float d = 2.0f; d <= maxDepth + 2.0f; d += 4.0f)
	{
		const Vector p = blue.o + in * d;
		const int cont = POINT_CONTENTS(p);

		lastPos = p;

		if (cont == CONTENTS_SOLID || cont == CONTENTS_SKY)
		{
			inSolid = true;
			continue;
		}

		if (!inSolid)
			continue; // still in the same open space

		inSolid = false;

		if (cont != CONTENTS_EMPTY && cont != CONTENTS_WATER)
			continue;

		// the back face of the wall, just behind us
		TraceResult tr;
		UTIL_TraceLine(p, p - in * 8.0f, ignore_monsters, pPlayer->edict(), &tr);

		if (tr.fStartSolid || tr.flFraction >= 1.0f || !Portal2_IsWorld(tr.pHit))
			continue;

		const bool blueWall = fabs(blue.f.z) <= 0.25f;

		if (blueWall && fabs(tr.vecPlaneNormal.z) > 0.25f)
			continue; // not an upright wall

		if (!blueWall && (fabs(tr.vecPlaneNormal.z) < 0.9f || tr.vecPlaneNormal.z * blue.f.z > 0.0f))
			continue; // floor -> the ceiling below it, ceiling -> the floor above it

		if (!Portal2_PlaceOn(pPlayer, 1, tr.vecEndPos, tr.vecPlaneNormal, blueWall, out))
			continue;

		if (!Portal2_RoomInFront(out, pPlayer->edict()))
			continue;

		return true;
	}

	return false;
}

static void Portal2_ShootThru(CBasePlayer *pPlayer)
{
	if (portal2_allow.value == 0.0f)
		return;

	if (!pPlayer->IsAlive() || pPlayer->pev->deadflag != DEAD_NO)
		return;

	if (pPlayer->m_iTeam != TERRORIST && pPlayer->m_iTeam != CT)
		return;

	if (CSGameRules() && CSGameRules()->IsFreezePeriod())
		return;

	if (pPlayer->pev->movetype == MOVETYPE_NOCLIP)
		return;

	const int idx = pPlayer->entindex();

	if (idx < 1 || idx > MAX_CLIENTS)
		return;

	portal2_owner_t &po = g_p2[idx];

	if (po.g[0].on && po.g[1].on && gpGlobals->time < po.nextUse)
	{
		char buf[64];
		Q_snprintf(buf, sizeof(buf), "Portal gun: %%d s\n", int(po.nextUse - gpGlobals->time + 0.99f));
		ClientPrint(pPlayer->pev, HUD_PRINTCENTER, buf);
		return;
	}

	Portal2_GunSend(pPlayer, 2);

	// the blue gate on the wall we aim at (walls only: the orange one must stand behind it)
	portal2_gate_t blue, orange;
	Vector hit, deep;
	bool ok = false;
	const char *why = "Portal gun: not here (flat wall, floor or ceiling only)\n";

	// the old pair does not count while the new one is placed (it goes when this one is made)
	const bool on0 = po.g[0].on, on1 = po.g[1].on;
	po.g[0].on = po.g[1].on = false;

	if (Portal2_Place(pPlayer, 0, blue, hit))
	{
		if (Portal2_FindBehind(pPlayer, blue, orange, deep))
			ok = true;
		else
			why = "Portal gun: khong xuyen duoc (no room behind this wall)\n";
	}

	po.g[0].on = on0;
	po.g[1].on = on1;

	if (!ok)
	{
		Portal2_Beam(pPlayer, hit, 0);
		EMIT_SOUND(pPlayer->edict(), CHAN_WEAPON, g_p2Snd1 ? PORTAL2_GUN_SND1 : "debris/beamstart1.wav", 0.6f, ATTN_NORM);
		ClientPrint(pPlayer->pev, HUD_PRINTCENTER, why);
		return;
	}

	// the old pair (or a lone blue gate) goes
	Portal2_RemovePair(idx);

	Portal2_Beam(pPlayer, blue.o, 0);
	Portal2_Beam(pPlayer, orange.o, 1); // the orange beam goes on through the wall

	po.g[0] = blue;
	po.g[1] = orange;
	Portal2_Send(idx, 0, nullptr);
	Portal2_Send(idx, 1, nullptr);

	const float life = Portal2_Cv(portal2_life, 60.0f, 1.0f, 3600.0f);
	po.createTime = gpGlobals->time;
	po.dieTime = gpGlobals->time + life;
	po.nextUse = gpGlobals->time + ((portal2_cooldown.value > 0.0f) ? portal2_cooldown.value : 0.0f);
	po.next = 0;

	EMIT_SOUND(pPlayer->edict(), CHAN_WEAPON, g_p2Snd1 ? PORTAL2_GUN_SND1 : "debris/beamstart1.wav", 0.8f, ATTN_NORM);
	EMIT_SOUND(pPlayer->edict(), CHAN_ITEM, g_p2Snd2 ? PORTAL2_GUN_SND2 : "debris/beamstart2.wav", 0.7f, ATTN_NORM);
}

static bool Portal2_CanUse(CBasePlayer *pPlayer)
{
	if (portal2_allow.value == 0.0f)
		return false;

	if (!pPlayer->IsAlive() || pPlayer->pev->deadflag != DEAD_NO)
		return false;

	return pPlayer->m_iTeam == TERRORIST || pPlayer->m_iTeam == CT;
}

static void Portal2_GunSet(CBasePlayer *pPlayer, bool on)
{
	const int idx = pPlayer->entindex();

	if (idx < 1 || idx > MAX_CLIENTS || g_p2Gun[idx] == on)
		return;

	g_p2Gun[idx] = on;
	Portal2_GunSend(pPlayer, on ? 1 : 0);

	if (g_p2Thru[idx])
		Portal2_ThruHud(pPlayer, on && portal2_thru.value != 0.0f);

	if (on)
	{
		g_p2GunSavedP[idx] = pPlayer->pev->weaponmodel;
		pPlayer->m_flNextAttack = UTIL_WeaponTimeBase() + 0.5f;
	}
	else
	{
		// the weapon back in the hands of the player model
		if (g_p2HasP && pPlayer->pev->weaponmodel == MAKE_STRING(PORTAL2_GUN_P))
			pPlayer->pev->weaponmodel = g_p2GunSavedP[idx];

		g_p2GunSavedP[idx] = 0;

		if (pPlayer->IsAlive())
			pPlayer->m_flNextAttack = UTIL_WeaponTimeBase() + 0.3f;
	}
}

// client command portal2_sv: the portal gun out / away
static void Portal2_Command(CBasePlayer *pPlayer)
{
	const int idx = pPlayer->entindex();

	if (idx < 1 || idx > MAX_CLIENTS)
		return;

	if (portal2_allow.value == 0.0f)
	{
		ClientPrint(pPlayer->pev, HUD_PRINTCONSOLE, "Portal gun is disabled on this server (mp_portal2 0)\n");
		return;
	}

	if (!g_p2Gun[idx] && !Portal2_CanUse(pPlayer))
		return;

	Portal2_GunSet(pPlayer, !g_p2Gun[idx]);
}

// every frame while the gun is out
static void Portal2_GunThink(CBasePlayer *pPlayer)
{
	const int idx = pPlayer->entindex();

	if (idx < 1 || idx > MAX_CLIENTS || !g_p2Gun[idx])
		return;

	if (!Portal2_CanUse(pPlayer))
	{
		Portal2_GunSet(pPlayer, false);
		return;
	}

	// the weapon does not fire
	pPlayer->m_flNextAttack = UTIL_WeaponTimeBase() + 0.3f;

	// the gun in the hands of the player model (a weapon switch puts its own back)
	if (g_p2HasP && pPlayer->pev->weaponmodel != MAKE_STRING(PORTAL2_GUN_P))
	{
		g_p2GunSavedP[idx] = pPlayer->pev->weaponmodel;
		pPlayer->pev->weaponmodel = MAKE_STRING(PORTAL2_GUN_P);
	}

	// attack2 = through-wall mode on / off, attack = shoot
	if (pPlayer->m_afButtonPressed & IN_ATTACK2)
		Portal2_ThruToggle(pPlayer);

	if (g_p2Thru[idx] && portal2_thru.value == 0.0f)
	{
		g_p2Thru[idx] = false; // the server turned it off
		Portal2_ThruHud(pPlayer, false);
	}

	if (pPlayer->m_afButtonPressed & IN_ATTACK)
	{
		if (g_p2Thru[idx])
			Portal2_ShootThru(pPlayer);
		else
			Portal2_Shoot(pPlayer);
	}
}

// a direction through the gates: X frame -> Y frame, turned around
static Vector Portal2_MapDir(const portal2_gate_t &X, const portal2_gate_t &Y, const Vector &v)
{
	const float a = DotProduct(v, X.f), b = DotProduct(v, X.r), c = DotProduct(v, X.u);
	return Y.f * (-a) + Y.r * (-b) + Y.u * c;
}

// bullets (CBaseEntity::FireBullets3): a shot that hits the wall inside a gate of a pair goes on
// out of the other gate (same turn as for players). true = src/end/dir/dist changed, trace again
bool Portal2_BulletWarp(Vector &src, Vector &end, Vector &dir, float &dist, TraceResult *tr, int &hops)
{
	if (portal2_allow.value <= 0.0f || portal2_bullets.value <= 0.0f || hops >= 4)
		return false;

	if (tr->flFraction >= 1.0f || !tr->pHit || ENTINDEX(tr->pHit) != 0)
		return false; // only the map itself carries gates

	const Vector p = tr->vecEndPos;

	for (int o = 1; o <= MAX_CLIENTS; o++)
	{
		const portal2_owner_t &po = g_p2[o];

		if (!po.g[0].on || !po.g[1].on)
			continue;

		for (int w = 0; w < 2; w++)
		{
			const portal2_gate_t &X = po.g[w];
			const portal2_gate_t &Y = po.g[1 - w];

			if (DotProduct(dir, X.f) >= 0.0f)
				continue; // must go into the wall

			const Vector d = p - X.o;

			if (fabs(DotProduct(d, X.f)) > 3.0f || fabs(DotProduct(d, X.r)) > X.hw || fabs(DotProduct(d, X.u)) > X.hh)
				continue;

			const float a = DotProduct(d, X.f), b = DotProduct(d, X.r), c = DotProduct(d, X.u);
			const Vector out = Y.o + Y.f * (-a) + Y.r * (-b) + Y.u * c;
			const Vector nd = Portal2_MapDir(X, Y, dir).Normalize();
			const float left = dist * (1.0f - tr->flFraction);

			src = out + Y.f * 2.0f + nd * 1.0f;
			dir = nd;
			dist = left;
			end = src + dir * left;
			hops++;

			// a tracer out of the exit gate, so everybody sees the shot come out
			MESSAGE_BEGIN(MSG_PVS, SVC_TEMPENTITY, src);
				WRITE_BYTE(TE_TRACER);
				WRITE_COORD(src.x);
				WRITE_COORD(src.y);
				WRITE_COORD(src.z);
				WRITE_COORD(src.x + dir.x * 512.0f);
				WRITE_COORD(src.y + dir.y * 512.0f);
				WRITE_COORD(src.z + dir.z * 512.0f);
			MESSAGE_END();

			return true;
		}
	}

	return false;
}

// how far the player's box reaches from its origin towards the surface of gate g
static float Portal2_BoxExt(CBasePlayer *p, const portal2_gate_t &g)
{
	return 16.0f * (fabs(g.f.x) + fabs(g.f.y)) + ((g.f.z > 0.0f) ? -p->pev->mins.z * g.f.z : p->pev->maxs.z * -g.f.z);
}

static bool Portal2_TryTeleport(CBasePlayer *p, const portal2_gate_t &X, const portal2_gate_t &Y)
{
	const Vector d = p->pev->origin - X.o;
	const float a = DotProduct(d, X.f);
	float b = DotProduct(d, X.r);
	float c = DotProduct(d, X.u);
	const bool wallX = fabs(X.f.z) < 0.5f, wallY = fabs(Y.f.z) < 0.5f;

	// how far the box sticks out towards the surface
	const float ext = Portal2_BoxExt(p, X);

	if (a > ext + 2.0f || a < -8.0f)
		return false;

	Vector fwd;
	UTIL_MakeVectorsPrivate(p->pev->v_angle, fwd, nullptr, nullptr);

	if (wallX)
	{
		if (fabs(b) > X.hw - 8.0f)
			return false;

		const float zmin = c + p->pev->mins.z, zmax = c + p->pev->maxs.z;

		if (zmin < -X.hh - 6.0f || zmax > X.hh + 6.0f)
			return false;

		// moving into the wall, or pushing towards it
		const bool pushing = (p->pev->button & (IN_FORWARD | IN_BACK | IN_MOVELEFT | IN_MOVERIGHT)) != 0;

		if (DotProduct(p->pev->velocity, X.f) > -1.0f && !(pushing && DotProduct(fwd, X.f) < -0.2f))
			return false;
	}
	else
	{
		// floor / ceiling: the middle of the player over the gate
		if (fabs(b) > X.hw - 4.0f || fabs(c) > X.hh - 4.0f)
			return false;

		// floor: standing on it or falling in. ceiling: jumping into it
		if (DotProduct(p->pev->velocity, X.f) > ((X.f.z > 0.0f) ? 1.0f : -1.0f))
			return false;
	}

	// keep the box inside the other gate
	if (wallY)
	{
		b = Q_max(-Y.hw + 16.0f, Q_min(Y.hw - 16.0f, b));
		c = Q_max(-Y.hh - p->pev->mins.z + 1.0f, Q_min(Y.hh - p->pev->maxs.z - 1.0f, c));
	}
	else
	{
		b = Q_max(-Y.hw + 16.0f, Q_min(Y.hw - 16.0f, b));
		c = Q_max(-Y.hh + 16.0f, Q_min(Y.hh - 16.0f, c));
	}

	// out of the other gate
	const float extY = Portal2_BoxExt(p, Y);
	Vector out = Y.o + Y.f * (extY + 4.0f) + Y.r * (-b) + Y.u * c;

	TraceResult tr;
	const int hull = (p->pev->flags & FL_DUCKING) ? head_hull : human_hull;

	UTIL_TraceHull(out, out, dont_ignore_monsters, hull, p->edict(), &tr);

	if (tr.fStartSolid || tr.fAllSolid)
	{
		out = out + Y.f * 16.0f;
		UTIL_TraceHull(out, out, dont_ignore_monsters, hull, p->edict(), &tr);

		if (tr.fStartSolid || tr.fAllSolid)
			return false; // blocked
	}

	Vector vel = Portal2_MapDir(X, Y, p->pev->velocity);

	// at least this fast out of the gate (out of a floor gate: enough to jump out of it)
	const float minOut = (Y.f.z > 0.5f) ? 260.0f : 120.0f;

	if (DotProduct(vel, Y.f) < minOut)
		vel = vel + Y.f * (minOut - DotProduct(vel, Y.f));

	Vector newFwd = Portal2_MapDir(X, Y, fwd);
	Vector ang = UTIL_VecToAngles(newFwd);
	ang.x = -ang.x; // v_angle pitch

	if (ang.x > 180.0f) ang.x -= 360.0f;
	if (ang.x < -180.0f) ang.x += 360.0f;

	ang.x = Q_max(-85.0f, Q_min(85.0f, ang.x));

	UTIL_SetOrigin(p->pev, out);
	p->pev->velocity = vel;
	p->pev->angles = Vector(0, ang.y, 0);
	p->pev->v_angle = ang;
	p->pev->fixangle = 1;
	p->pev->flags &= ~FL_ONGROUND;
	p->m_flFallVelocity = 0.0f;
	p->pev->flFallVelocity = 0.0f;

	EMIT_SOUND(p->edict(), CHAN_ITEM, "debris/beamstart2.wav", 0.7f, ATTN_NORM);
	return true;
}

static void Portal2_GlobalThink()
{
	const float roundStart = CSGameRules() ? CSGameRules()->m_fRoundStartTime : 0.0f;

	for (int o = 1; o <= gpGlobals->maxClients && o <= MAX_CLIENTS; o++)
	{
		portal2_owner_t &po = g_p2[o];

		if (!po.g[0].on && !po.g[1].on)
			continue;

		if (gpGlobals->time >= po.dieTime || roundStart > po.createTime + 0.001f)
		{
			Portal2_RemovePair(o);
			continue;
		}

		if (!po.g[0].on || !po.g[1].on)
			continue;

		for (int i = 1; i <= gpGlobals->maxClients && i <= MAX_CLIENTS; i++)
		{
			CBasePlayer *p = UTIL_PlayerByIndex(i);

			if (!p || p->has_disconnected || !p->IsAlive() || p->pev->deadflag != DEAD_NO)
				continue;

			if (p->pev->movetype != MOVETYPE_WALK || gpGlobals->time < g_p2LastTp[i] + 0.25f)
				continue;

			if (Portal2_TryTeleport(p, po.g[0], po.g[1]) || Portal2_TryTeleport(p, po.g[1], po.g[0]))
				g_p2LastTp[i] = gpGlobals->time;
		}
	}

	// players who joined: send the gates that already exist
	for (int i = 1; i <= gpGlobals->maxClients && i <= MAX_CLIENTS; i++)
	{
		if (g_p2Synced[i] || gpGlobals->time < g_p2PutTime[i] + 1.5f)
			continue;

		CBasePlayer *p = UTIL_PlayerByIndex(i);

		if (!p || p->has_disconnected || p->IsBot())
		{
			g_p2Synced[i] = true;
			continue;
		}

		g_p2Synced[i] = true;

		for (int o = 1; o <= gpGlobals->maxClients && o <= MAX_CLIENTS; o++)
		{
			for (int w = 0; w < 2; w++)
			{
				if (g_p2[o].g[w].on)
					Portal2_Send(o, w, p->edict());
			}
		}
	}
}

// every frame for every player (CBasePlayer::PostThink)
void Portal2_Think(CBasePlayer *pPlayer)
{
	if (g_p2GlobalTime != gpGlobals->time)
	{
		g_p2GlobalTime = gpGlobals->time;
		Portal2_GlobalThink();
	}

	Portal2_GunThink(pPlayer);
}
'''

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
            s = s[:m.end()] + '%sgmsgPortal2 = REG_USER_MSG("Portal2", -1); // %s\n%sgmsgPortal2Gun = REG_USER_MSG("Portal2Gun", 1); // %s\n' % (m.group(1), MARK, m.group(1), MARK) + s[m.end():]

        m = re.search(r'void\s+EXT_FUNC\s+InternalCommand\s*\(\s*edict_t\s*\*\s*pEntity\s*,\s*const\s+char\s*\*\s*pcmd\s*,\s*const\s+char\s*\*\s*parg1\s*\)\s*\{.*?GetClassPtr<CCSPlayer>\(\(CBasePlayer\s*\*\)pev\)\s*;[^\n]*\n', s, re.S)
        if not m:
            fail('client.cpp: InternalCommand not found')
        else:
            s = s[:m.end()] + '''
	if (FStrEq(pcmd, "portal2_sv")) // %s
	{
		Portal2_Command(pPlayer);
		return;
	}
''' % MARK + s[m.end():]

        m = re.search(r'void\s+EXT_FUNC\s+ClientPutInServer\s*\(\s*edict_t\s*\*\s*pEntity\s*\)\s*\{[^\n]*\n', s)
        if not m:
            fail('client.cpp: ClientPutInServer not found')
        else:
            s = s[:m.end()] + '\tPortal2_Reset(pEntity); // %s\n' % MARK + s[m.end():]

        m = re.search(r'\nvoid\s+ClientPrecache\s*\(\s*\)\s*\{[^\n]*\n', s)
        if not m:
            fail('client.cpp: ClientPrecache not found')
        else:
            s = s[:m.end()] + '\tPortal2_Precache(); // %s\n' % MARK + s[m.end():]

        write(p, s)
        print('patched: dlls/client.cpp')

p = path('dlls', 'game.cpp')
s = begin(p)
if s is not None:
    m = re.search(r'\ncvar_t\s+fraglimit\s*=[^\n]*\n', s)
    m2 = re.search(r'\n([ \t]*)CVAR_REGISTER\s*\(\s*&fraglimit\s*\)\s*;[^\n]*\n', s)
    if not m or not m2:
        fail('game.cpp: fraglimit cvar not found')
    else:
        cv = [('portal2_allow', 'mp_portal2', '1', '0 = no portal gun skill'),
              ('portal2_cooldown', 'mp_portal2_cooldown', '10', 'seconds before a new pair'),
              ('portal2_life', 'mp_portal2_life', '60', 'seconds the gates stay'),
              ('portal2_w', 'mp_portal2_w', '56', 'gate width'),
              ('portal2_h', 'mp_portal2_h', '96', 'gate height'),
              ('portal2_range', 'mp_portal2_range', '4096', 'how far the gun shoots'),
              ('portal2_bullets', 'mp_portal2_bullets', '1', '1 = bullets go through the gates'),
              ('portal2_thru', 'mp_portal2_thru', '1', '1 = attack2 switches the through-wall mode'),
              ('portal2_thru_max', 'mp_portal2_thru_max', '512', 'thickest wall the through-wall shot goes through')]
        decl = ''.join('cvar_t %s = { "%s", "%s", FCVAR_SERVER, 0.0f, nullptr }; // %s %s\n' % (v, n, d, MARK, c) for v, n, d, c in cv)
        reg = ''.join('%sCVAR_REGISTER(&%s); // %s\n' % (m2.group(1), v, MARK) for v, n, d, c in cv)
        s = s[:m.end()] + decl + s[m.end():m2.end()] + reg + s[m2.end():]
        write(p, s)
        print('patched (mp_portal2*): dlls/game.cpp')

p = path('dlls', 'player.cpp')
s = begin(p)
if s is not None:
    m = re.search(r'void\s+EXT_FUNC\s+CBasePlayer::__API_HOOK\(PostThink\)\(\)\s*\{[^\n]*\n', s)
    if not m:
        fail('player.cpp: PostThink not found')
    else:
        s = s[:m.start()] + 'void Portal2_Think(CBasePlayer *pPlayer); // %s\n\n' % MARK + s[m.start():m.end()] + '\tPortal2_Think(this); // %s\n' % MARK + s[m.end():]
        write(p, s)
        print('patched (Portal2_Think): dlls/player.cpp')

p = path('dlls', 'cbase.cpp')
s = begin(p)
if s is not None:
    m = re.search(r'\nVectorRef\s+CBaseEntity::__API_HOOK\(FireBullets3\)\(', s)
    m2 = re.search(r'(\n([ \t]*)UTIL_TraceLine\(vecSrc,\s*vecEnd,\s*dont_ignore_monsters,\s*ENT\(pev\),\s*&tr\)\s*;[^\n]*\n)', s[m.end():] if m else '')
    if not m or not m2:
        fail('cbase.cpp: FireBullets3 / its UTIL_TraceLine not found')
    else:
        at = m.end() + m2.end()
        ind = m2.group(2)
        s = (s[:m.start()] +
             '\nbool Portal2_BulletWarp(Vector &src, Vector &end, Vector &dir, float &dist, TraceResult *tr, int &hops); // %s\n' % MARK +
             s[m.start():at] +
             '%sif (Portal2_BulletWarp(vecSrc, vecEnd, vecDir, flDistance, &tr, iPortal2Hops)) // %s: through a wall portal\n%s\tcontinue;\n' % (ind, MARK, ind) +
             s[at:])
        # the hop counter, next to the other locals
        s = re.sub(r'(\n([ \t]*)int iStartPenetration = iPenetration;\n)', lambda mm: mm.group(1) + '%sint iPortal2Hops = 0; // %s\n' % (mm.group(2), MARK), s, count=1)
        if 'iPortal2Hops = 0' not in s:
            fail('cbase.cpp: iStartPenetration not found')
        write(p, s)
        print('patched (bullets through gates): dlls/cbase.cpp')

if FAILED:
    print('portal2 patch FAILED:', len(FAILED), 'error(s)')
    sys.exit(1)
print('portal2 patch done')
