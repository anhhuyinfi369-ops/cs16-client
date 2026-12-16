#!/usr/bin/env python3
# [portal2] Skill 2: Portal-style gates shot onto walls (server, ReGameDLL).
#
# Client command "portal2_sv" (client commands portal2 / bancong, touch button touch/portal2):
#   1st press : shoots the BLUE gate onto the wall you aim at (a rectangle, mp_portal2_w x
#               mp_portal2_h units, stands on the floor when the floor is close)
#   2nd press : shoots the ORANGE gate. Now the pair works:
#               walk into one gate -> you come out of the other one, view and speed turned
#               the same way (like the game Portal). Players and bots, any team.
#               The pair stays mp_portal2_life seconds (60), the skill can be used again
#               after mp_portal2_cooldown seconds (10); using it again removes the old pair
#               and shoots a new blue gate.
#   Only walls (not floors / ceilings) of the map itself, the whole gate must fit on the wall.
#   A blue gate without an orange one disappears after mp_portal2_life seconds too.
#   Gates are removed at the start of each round.
#
# The gates are drawn by the client (cl_dll/portal2.cpp: each gate shows the view out of the
# other one). The server sends the user message "Portal2" to everybody:
#   byte owner, byte gate (0 blue, 1 orange), byte on, [coord x y z, short nx*10000,
#   short ny*10000, short half width, short half height]
#
# Cvars: mp_portal2 1, mp_portal2_cooldown 10, mp_portal2_life 60, mp_portal2_w 56,
#        mp_portal2_h 96, mp_portal2_range 4096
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

extern cvar_t portal2_allow;
extern cvar_t portal2_cooldown;
extern cvar_t portal2_life;
extern cvar_t portal2_w;
extern cvar_t portal2_h;
extern cvar_t portal2_range;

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

	Vector f = tr.vecPlaneNormal;

	if (fabs(f.z) > 0.25f)
		return false; // floors, ceilings, slopes: no

	f.z = 0.0f;
	f = f.Normalize();

	const Vector u(0, 0, 1);
	const Vector r = CrossProduct(u, f); // along the wall

	const float hw = Portal2_Cv(portal2_w, 56.0f, 36.0f, 256.0f) * 0.5f;
	const float hh = Portal2_Cv(portal2_h, 96.0f, 76.0f, 256.0f) * 0.5f;

	Vector c = tr.vecEndPos + f * 0.1f;

	// stand on the floor when it is close, so you can walk in
	TraceResult trf;
	UTIL_TraceLine(c + f * 20.0f, c + f * 20.0f - Vector(0, 0, hh * 2.0f + 64.0f), ignore_monsters, pPlayer->edict(), &trf);

	if (trf.flFraction < 1.0f && !trf.fStartSolid)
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

static void Portal2_Command(CBasePlayer *pPlayer)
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

	if (!Portal2_Place(pPlayer, which, gate, hit))
	{
		Portal2_Beam(pPlayer, hit, which);
		ClientPrint(pPlayer->pev, HUD_PRINTCENTER, "Portal gun: not here (flat wall only)\n");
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

	EMIT_SOUND(pPlayer->edict(), CHAN_ITEM, "debris/beamstart1.wav", 0.8f, ATTN_NORM);
}

// a direction through the gates: X frame -> Y frame, turned around
static Vector Portal2_MapDir(const portal2_gate_t &X, const portal2_gate_t &Y, const Vector &v)
{
	const float a = DotProduct(v, X.f), b = DotProduct(v, X.r), c = DotProduct(v, X.u);
	return Y.f * (-a) + Y.r * (-b) + Y.u * c;
}

static bool Portal2_TryTeleport(CBasePlayer *p, const portal2_gate_t &X, const portal2_gate_t &Y)
{
	const Vector d = p->pev->origin - X.o;
	const float a = DotProduct(d, X.f);
	const float b = DotProduct(d, X.r);
	const float c = DotProduct(d, X.u);

	// how far the box sticks out towards the wall
	const float ext = 16.0f * (fabs(X.f.x) + fabs(X.f.y));

	if (a > ext + 2.0f || a < -8.0f)
		return false;

	if (fabs(b) > X.hw - 8.0f)
		return false;

	const float zmin = c + p->pev->mins.z, zmax = c + p->pev->maxs.z;

	if (zmin < -X.hh - 6.0f || zmax > X.hh + 6.0f)
		return false;

	// moving into the wall, or pushing towards it
	Vector fwd;
	UTIL_MakeVectorsPrivate(p->pev->v_angle, fwd, nullptr, nullptr);

	const bool pushing = (p->pev->button & (IN_FORWARD | IN_BACK | IN_MOVELEFT | IN_MOVERIGHT)) != 0;

	if (DotProduct(p->pev->velocity, X.f) > -1.0f && !(pushing && DotProduct(fwd, X.f) < -0.2f))
		return false;

	// out of the other gate
	const float extY = 16.0f * (fabs(Y.f.x) + fabs(Y.f.y));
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

	if (DotProduct(vel, Y.f) < 120.0f)
		vel = vel + Y.f * (120.0f - DotProduct(vel, Y.f));

	Vector newFwd = Portal2_MapDir(X, Y, fwd);
	Vector ang = UTIL_VecToAngles(newFwd);
	ang.x = -ang.x; // v_angle pitch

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
            s = s[:m.end()] + '%sgmsgPortal2 = REG_USER_MSG("Portal2", -1); // %s\n' % (m.group(1), MARK) + s[m.end():]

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
              ('portal2_range', 'mp_portal2_range', '4096', 'how far the gun shoots')]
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

if FAILED:
    print('portal2 patch FAILED:', len(FAILED), 'error(s)')
    sys.exit(1)
print('portal2 patch done')
