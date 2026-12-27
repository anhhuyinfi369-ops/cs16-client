#!/usr/bin/env python3
# [prone] Patches the ReGameDLL_CS submodule (server): lie down and crawl (PUBG style).
#
#   - client command  prone (or nam) = lie down / stand up, +prone / +nam = while held.
#     The client sends the button bit IN_RUN while the player wants to lie.
#   - movement        the same block is in pm_shared.cpp of the server and of the client:
#                     duck hull, slow crawl, no jump; the eye goes down to 17 units above the
#                     floor (standing 53, crouching 30). Bullets start from that eye too.
#   - hitboxes        SV_StudioSetupBones (animation.cpp) puts the skeleton in the lying pose, so
#                     the hitboxes lie on the floor behind the eye, turned with the player and
#                     tilted on slopes. They go down together with the eye.
#   - hit area        absmin/absmax (cbase.cpp) is made as long as the lying body
#   - other players   user message "Prone" (player, on/off): every client shows the pose
#                     (models/player/emotes.mdl: nam, bo, nam_xuong)
#   - server cvars    mp_prone 1 (0 = off), mp_prone_speed 0.2 (part of the run speed)
#
# NOT possible from the game dll: the collision with walls uses the hulls compiled in the map
# (BSP). The smallest one is the crouch hull, so a lying player still needs 36 units of height,
# and the legs can go into a wall behind the player.
#
# Run after the other patches (needs nothing from them, but must come after patch_giant.py and
# patch_slide.py when those are used):
#   python3 regamedll_patch/patch_prone.py 3rdparty/ReGameDLL_CS
#   python3 regamedll_patch/patch_prone.py --client pm_shared/pm_shared.cpp
import os
import re
import sys

MARK = '[prone]'
FAILED = []
CRLF = {}

PM_BLOCK = r"""
// %(M)s ---- lie down and crawl ---------------------------------------------------------------
// No extra state is sent: lying = the button IN_PRONE + the duck hull, and the height of the eye
// (view_ofs, already predicted) says how far the player has gone down.
// physinfo key "prn" = crawl speed in percent of the run speed, no key or 0 = not allowed.
// The server has the same code (regamedll_patch/patch_prone.py): keep both the same.
#define IN_PRONE        IN_RUN
#define PRONE_VIEW      -1.0f	// eye above the origin of the duck hull = 17 units above the floor
#define PRONE_VIEW_TIME 0.3f	// seconds between the crouching eye and the lying eye

int g_iPronePM = 0;				// 1 = the last move was lying / going down
unsigned int g_uiPronePMRuns = 0;	// counts the moves (the client sees that prediction runs)

static float PM_ProneSpeed()
{
	const char *v = pmove->PM_Info_ValueForKey(pmove->physinfo, "prn");
	float f = (v && v[0]) ? (float)atof(v) * 0.01f : 0.0f;

	if (!(f > 0.0f)) return 0.0f;
	return (f > 1.0f) ? 1.0f : f;
}

// the eye is lower than when crouching: lying, going down or getting up
static int PM_ProneLow()
{
	return ((pmove->flags & FL_DUCKING) && !pmove->dead && pmove->view_ofs[2] < PM_VEC_DUCK_VIEW - 0.2f) ? 1 : 0;
}

// start of PM_Duck
static void PM_ProneCheck()
{
	g_uiPronePMRuns++;
	g_iPronePM = 0;

	if (pmove->dead)
		return;

	if ((pmove->cmd.buttons & IN_PRONE) && PM_ProneSpeed() > 0.0f
		&& pmove->movetype == MOVETYPE_WALK && !g_onladder && pmove->waterlevel < 2
		&& !(pmove->iuser3 & (1 << 4))	// PLAYER_PREVENT_DUCK
		&& (pmove->onground != -1 || PM_ProneLow()))
	{
		g_iPronePM = 1;
		// ReGameDLL uses this bit for a faster run when fuser3 is set
		pmove->cmd.buttons &= ~IN_RUN;
	}

	const int low = PM_ProneLow();

	if (g_iPronePM || low)
	{
		// ducked the whole time; when getting up the hull grows only after the eye is up again
		pmove->cmd.buttons |= IN_DUCK;
		// no jump from the floor (PM_Jump wants a new press)
		pmove->oldbuttons |= IN_JUMP;
	}

	if ((pmove->flags & FL_DUCKING) && (g_iPronePM || low))
	{
		const float step = (PM_VEC_DUCK_VIEW - PRONE_VIEW) / PRONE_VIEW_TIME * pmove->frametime;

		if (g_iPronePM)
		{
			pmove->view_ofs[2] -= step;

			if (pmove->view_ofs[2] < PRONE_VIEW)
				pmove->view_ofs[2] = PRONE_VIEW;
		}
		else
		{
			pmove->view_ofs[2] += step;

			if (pmove->view_ofs[2] > PM_VEC_DUCK_VIEW - 0.2f)
				pmove->view_ofs[2] = PM_VEC_DUCK_VIEW;
		}
	}
}

// the crouch speed was applied already: down to the crawl speed
static void PM_ProneMove()
{
	if (!g_iPronePM && !PM_ProneLow())
		return;

	float speed = PM_ProneSpeed();

	if (speed <= 0.0f || speed >= PLAYER_DUCKING_MULTIPLIER)
		return;

	speed /= PLAYER_DUCKING_MULTIPLIER;
	pmove->cmd.forwardmove *= speed;
	pmove->cmd.sidemove *= speed;
	pmove->cmd.upmove *= speed;
}
// %(M)s ------------------------------------------------------------------------------------------
"""

CVARS = [
    ('prone_allow', 'mp_prone', '1', '1 = players can lie down and crawl'),
    ('prone_speed', 'mp_prone_speed', '0.2', 'crawl speed, part of the run speed (0.05 - 0.33)'),
]

PLAYER_CODE = r"""
// %(M)s ---- lie down and crawl: settings, other players, slope ---------------------------------
extern cvar_t prone_allow, prone_speed;
extern int gmsgProne;
float g_flProneTilt[MAX_CLIENTS + 1];	// degrees, front of the body up (animation.cpp)
static int g_iProneKey[MAX_CLIENTS + 1];
static bool g_bProneSent[MAX_CLIENTS + 1];
static float g_flProneNextSend[MAX_CLIENTS + 1];

#define PRONE_VIEW -1.0f	// the same as in pm_shared.cpp

// 0..1 how far the player lies, from the height of the eye (hitboxes follow the view)
float Prone_Amount(const edict_t *pEdict)
{
	if (!pEdict || !(pEdict->v.flags & FL_CLIENT) || !(pEdict->v.flags & FL_DUCKING) || pEdict->v.deadflag != DEAD_NO)
		return 0.0f;

	const float full = VEC_DUCK_VIEW.z - PRONE_VIEW;
	const float f = (VEC_DUCK_VIEW.z - pEdict->v.view_ofs.z) / full;

	if (f <= 0.02f) return 0.0f;
	return (f > 1.0f) ? 1.0f : f;
}

// crawl speed in percent -> physinfo, read by pm_shared.cpp on the server AND on the client
void Prone_PhysInfo(CBasePlayer *pPlayer, bool force)
{
	const int idx = pPlayer->entindex();

	if (idx < 1 || idx > MAX_CLIENTS)
		return;

	int key = 0;

	// bots never lie down (some bots use the same button bit)
	if (prone_allow.value > 0.0f && !(pPlayer->pev->flags & FL_FAKECLIENT))
	{
		key = (int)(prone_speed.value * 100.0f + 0.5f);
		if (key < 5) key = 5;
		if (key > 33) key = 33;
	}

	if (!force && key == g_iProneKey[idx])
		return;

	g_iProneKey[idx] = key;

	char buf[16];
	Q_snprintf(buf, sizeof(buf), "%%d", key);
	SET_PHYSICS_KEY_VALUE(pPlayer->edict(), "prn", buf);
}

// how much the floor under the body goes up or down, the client does the same
static float Prone_FloorTilt(CBasePlayer *pPlayer)
{
	const float len = 45.0f, down = 60.0f;
	entvars_t *pev = pPlayer->pev;
	const float yaw = pev->angles.y * (M_PI / 180.0f);
	const Vector org = pev->origin;
	const Vector back = org - Vector(Q_cos(yaw), Q_sin(yaw), 0) * len;
	TraceResult tr;

	UTIL_TraceLine(org, org - Vector(0, 0, 36), ignore_monsters, pPlayer->edict(), &tr);
	if (tr.fStartSolid || tr.flFraction >= 1.0f)
		return 0.0f;

	const float z0 = tr.vecEndPos.z;

	UTIL_TraceLine(org, back, ignore_monsters, pPlayer->edict(), &tr);
	if (tr.fStartSolid || tr.flFraction < 1.0f)
	{
		// the legs side goes up: look from higher
		UTIL_TraceLine(org + Vector(0, 0, 16), back + Vector(0, 0, 24), ignore_monsters, pPlayer->edict(), &tr);
		if (tr.fStartSolid || tr.flFraction < 1.0f)
			return 0.0f;
	}

	const Vector top = tr.vecEndPos;
	UTIL_TraceLine(top, top - Vector(0, 0, down), ignore_monsters, pPlayer->edict(), &tr);
	if (tr.fStartSolid || tr.flFraction >= 1.0f)
		return 0.0f;	// over an edge

	const float a = Q_atan2(z0 - tr.vecEndPos.z, len) * (180.0f / M_PI);
	return (a > 40.0f || a < -40.0f) ? 0.0f : a;
}

void Prone_Think(CBasePlayer *pPlayer)
{
	const int idx = pPlayer->entindex();

	if (idx < 1 || idx > MAX_CLIENTS)
		return;

	Prone_PhysInfo(pPlayer, false);

	entvars_t *pev = pPlayer->pev;
	const bool ducking = (pev->flags & FL_DUCKING) != 0;
	const bool on = g_iProneKey[idx] > 0 && pPlayer->IsAlive() && (pev->button & IN_RUN)
		&& pev->movetype == MOVETYPE_WALK && pev->waterlevel < 2
		&& (ducking ? pev->view_ofs.z < VEC_DUCK_VIEW.z : pev->bInDuck != 0);

	// hitboxes on a slope, turned slowly like on the client
	if (Prone_Amount(pPlayer->edict()) > 0.0f)
	{
		const float want = Prone_FloorTilt(pPlayer);
		const float step = 120.0f * gpGlobals->frametime;
		float d = want - g_flProneTilt[idx];

		if (d > step) d = step;
		if (d < -step) d = -step;
		g_flProneTilt[idx] += d;
	}
	else
		g_flProneTilt[idx] = 0.0f;

	// a new map: the clock starts again
	if (g_flProneNextSend[idx] > gpGlobals->time + 5.0f)
		g_flProneNextSend[idx] = 0.0f;

	// again every 2 seconds, so players who join later see it too
	if (on != g_bProneSent[idx] || (on && gpGlobals->time >= g_flProneNextSend[idx]))
	{
		g_bProneSent[idx] = on;
		g_flProneNextSend[idx] = gpGlobals->time + 2.0f;

		if (gmsgProne)
		{
			MESSAGE_BEGIN(MSG_ALL, gmsgProne);
				WRITE_BYTE(idx);
				WRITE_BYTE(on ? 1 : 0);
			MESSAGE_END();
		}
	}
}
// %(M)s ------------------------------------------------------------------------------------------
"""

ANIM_CODE = r"""
// %(M)s the skeleton of a lying player: turns of the bones in models/player/emotes.mdl, sequence
// "nam", first frame. Bones are found by name and keep the lengths of the player's own model, the
// client does the same (GameStudioModelRenderer.cpp), so the hitboxes are where the model is seen.
float Prone_Amount(const edict_t *pEdict);
extern float g_flProneTilt[MAX_CLIENTS + 1];

struct prone_bone_t
{
	const char *name;
	float q[4];
};

static const prone_bone_t s_proneBones[] =
{
%(TAB)s
};

#define PRONE_ROOT_X  %(RX)sf	// root bone: from the origin (the head is moved above the origin) ...
#define PRONE_ROOT_Z  %(RZ)sf	// ... and above the floor
#define PRONE_CALF    16.574f	// length of the thigh in the usual player models; bigger models are lifted

static void Prone_Bones(const edict_t *pEdict, const mstudiobone_t *pbones, const int *chain, int chainlength,
	float (*pos)[3], float (*q)[4], const vec_t *angles, vec_t *outangles)
{
	const float w = Prone_Amount(pEdict);

	if (w <= 0.0f)
		return;

	float size = 1.0f;

	for (int i = 0; i < g_pstudiohdr->numbones; i++)
	{
		if (!Q_stricmp(pbones[i].name, "Bip01 L Calf"))
		{
			size = pbones[i].value[0] / PRONE_CALF;
			if (!(size > 0.3f && size < 3.0f))
				size = 1.0f;
			break;
		}
	}

	for (int c = 0; c < chainlength; c++)
	{
		const int b = chain[c];

		for (size_t k = 0; k < ARRAYSIZE(s_proneBones); k++)
		{
			if (Q_stricmp(pbones[b].name, s_proneBones[k].name))
				continue;

			vec4_t from, to;
			Q_memcpy(from, q[b], sizeof(from));
			Q_memcpy(to, s_proneBones[k].q, sizeof(to));
			QuaternionSlerp(from, to, w, q[b]);

			if (pbones[b].parent == -1)
			{
				const float want[3] = { PRONE_ROOT_X, 0.0f, PRONE_ROOT_Z * size - 18.0f };

				for (int j = 0; j < 3; j++)
					pos[b][j] += (want[j] - pos[b][j]) * w;
			}
			break;
		}
	}

	// the body lies where the player looks, not where the legs walk
	float d = angles[1] - outangles[1];

	while (d > 180.0f) d -= 360.0f;
	while (d < -180.0f) d += 360.0f;

	outangles[1] += d * w;
}

// on a slope the body turns around the point of the floor under the origin
static void Prone_Tilt(const edict_t *pEdict, const int *chain, int chainlength, const vec_t *origin, float yaw)
{
	const float w = Prone_Amount(pEdict);
	const int idx = w > 0.0f ? ENTINDEX(const_cast<edict_t *>(pEdict)) : 0;

	if (idx < 1 || idx > MAX_CLIENTS)
		return;

	const float a = g_flProneTilt[idx] * w * (M_PI / 180.0f);

	if (a > -0.01f && a < 0.01f)
		return;

	const float y = yaw * (M_PI / 180.0f);
	const float fx = Q_cos(y), fy = Q_sin(y), c = Q_cos(a), s = Q_sin(a);
	const float pivot[3] = { origin[0], origin[1], origin[2] - 18.0f };

	for (int i = 0; i < chainlength; i++)
	{
		float (*m)[4] = (*g_pBoneTransform)[chain[i]];

		for (int k = 0; k < 4; k++)
		{
			float v[3] = { m[0][k], m[1][k], m[2][k] };

			if (k == 3)
			{
				v[0] -= pivot[0];
				v[1] -= pivot[1];
				v[2] -= pivot[2];
			}

			const float f = v[0] * fx + v[1] * fy;		// along the body
			const float df = f * c - v[2] * s - f;

			m[0][k] = v[0] + fx * df;
			m[1][k] = v[1] + fy * df;
			m[2][k] = v[2] * c + f * s;

			if (k == 3)
			{
				m[0][k] += pivot[0];
				m[1][k] += pivot[1];
				m[2][k] += pivot[2];
			}
		}
	}
}
"""

BOX_CODE = r"""
// %(M)s the area where a bullet can touch a lying player: as long as the body
float Prone_Amount(const edict_t *pEdict);
extern float g_flProneTilt[MAX_CLIENTS + 1];
%(GDECL)s
static void Prone_CollisionBox(edict_t *pent)
{
	if (Prone_Amount(pent) <= 0.0f)
		return;

	entvars_t *pev = &pent->v;
	const float s = %(GSCALE)s;
	const float yaw = pev->angles.y * (M_PI / 180.0f);
	const float tilt = g_flProneTilt[ENTINDEX(pent)] * (M_PI / 180.0f);
	const float feet = pev->origin.z + pev->mins.z;
	const float from = -82.0f * s, to = 34.0f * s, side = 26.0f * s;	// also for the bigger models

	for (int i = 0; i < 2; i++)
	{
		const float d = i ? to : from;
		const float x = pev->origin.x + Q_cos(yaw) * d;
		const float y = pev->origin.y + Q_sin(yaw) * d;
		const float z = feet + Q_sin(tilt) * d;

		pev->absmin.x = Q_min(pev->absmin.x, x - side);
		pev->absmin.y = Q_min(pev->absmin.y, y - side);
		pev->absmin.z = Q_min(pev->absmin.z, z - 4.0f);
		pev->absmax.x = Q_max(pev->absmax.x, x + side);
		pev->absmax.y = Q_max(pev->absmax.y, y + side);
		pev->absmax.z = Q_max(pev->absmax.z, z + 36.0f * s);
	}
}
"""

PRONE_TABLE = r"""	{ "Bip01", { 0.00000f, 0.74619f, -0.00000f, 0.66573f } },
	{ "Bip01 Pelvis", { -0.50008f, -0.49992f, -0.49991f, 0.50009f } },
	{ "Bip01 Spine", { 0.02902f, -0.00269f, -0.09144f, 0.99538f } },
	{ "Bip01 Spine1", { 0.02597f, -0.00737f, -0.08685f, 0.99586f } },
	{ "Bip01 Spine2", { 0.00675f, -0.01020f, -0.08656f, 0.99617f } },
	{ "Bip01 Spine3", { -0.10851f, -0.00121f, -0.08712f, 0.99027f } },
	{ "Bip01 Neck", { 0.04514f, 0.00592f, -0.12215f, 0.99147f } },
	{ "Bip01 Head", { 0.03537f, 0.01318f, -0.10229f, 0.99404f } },
	{ "Bip01 L Clavicle", { 0.62148f, 0.07528f, 0.77325f, 0.10096f } },
	{ "Bip01 L UpperArm", { -0.20646f, -0.11347f, -0.78703f, 0.57016f } },
	{ "Bip01 L Forearm", { -0.17133f, -0.02829f, -0.16044f, 0.97165f } },
	{ "Bip01 L Hand", { 0.86523f, 0.14609f, -0.00608f, -0.47958f } },
	{ "Bip01 R Clavicle", { -0.64582f, -0.03895f, 0.74372f, 0.16820f } },
	{ "Bip01 R UpperArm", { 0.06941f, -0.07604f, -0.37229f, 0.92239f } },
	{ "Bip01 R Forearm", { 0.07827f, 0.15500f, -0.87906f, 0.44395f } },
	{ "Bip01 R Hand", { 0.73200f, 0.55124f, 0.09817f, 0.38816f } },
	{ "Bip01 L Thigh", { 0.17496f, 0.79800f, 0.57619f, -0.02442f } },
	{ "Bip01 L Calf", { -0.00000f, 0.00000f, -0.11502f, 0.99336f } },
	{ "Bip01 L Foot", { 0.59125f, 0.16100f, -0.59558f, 0.51942f } },
	{ "Bip01 L Toe0", { -0.00000f, 0.00000f, 0.79624f, 0.60498f } },
	{ "Bip01 R Thigh", { -0.17496f, -0.79799f, 0.57620f, -0.02441f } },
	{ "Bip01 R Calf", { -0.00000f, 0.00000f, -0.11503f, 0.99336f } },
	{ "Bip01 R Foot", { -0.62343f, -0.17133f, -0.60703f, 0.46206f } },
	{ "Bip01 R Toe0", { 0.00000f, 0.00000f, 0.78799f, 0.61569f } },
	{ "Bip01 Spine01", { 0.02597f, -0.00737f, -0.08685f, 0.99586f } },
	{ "Bip01 Spine02", { 0.00675f, -0.01020f, -0.08656f, 0.99617f } },
	{ "Bip01 Spine03", { -0.10851f, -0.00121f, -0.08712f, 0.99027f } },"""
ROOT_X, ROOT_Z = '-19.03', '4.99'


def once(s, rx, fn, where, what, flags=0):
    """replaces the first match of rx by fn(match); a miss is an error"""
    m = re.search(rx, s, flags)
    if not m:
        FAILED.append('%s: %s not found' % (where, what))
        return s
    return s[:m.start()] + fn(m) + s[m.end():]


def patch_pm(s, where):
    if MARK in s:
        print('already patched:', where)
        return None

    # 1. helpers before PM_Friction
    s = once(s, r'\nvoid\s+PM_Friction\s*\(\s*\)', lambda m: (PM_BLOCK % {'M': MARK}).rstrip('\n') + '\n' + m.group(0), where, 'PM_Friction')

    # 2. sv_stopspeed would eat the slow crawl completely: friction from the real speed
    s = once(s, r'\n([ \t]*)control\s*=\s*\(\s*speed\s*<\s*pmove->movevars->stopspeed\s*\)[^\n]*\n',
             lambda m: m.group(0) + '\n%s// %s the crawl is slower than sv_stopspeed, which would stop it completely\n%sif (g_iPronePM || PM_ProneLow())\n%s\tcontrol = (speed < 10.0f) ? 10.0f : speed;\n' % (m.group(1), MARK, m.group(1), m.group(1)),
             where, 'PM_Friction "control ="')

    # 3. PM_Duck
    s = once(s, r'\nvoid\s+(?:EXT_FUNC\s+)?(?:__API_HOOK\(PM_Duck\)|PM_Duck)\s*\(\s*\)\s*\n\{[^\n]*\n', lambda m: m.group(0) + '\tPM_ProneCheck(); // %s\n\n' % MARK, where, 'PM_Duck')
    if 'PM_SlideCheck(duckpressed);' in s:
        s = s.replace('PM_SlideCheck(duckpressed);', 'if (g_iPronePM || PM_ProneLow()) /* %s */\n\t\tPM_SlideStop();\n\telse\n\t\tPM_SlideCheck(duckpressed);' % MARK, 1)
    s = once(s, r'\n([ \t]*)pmove->cmd\.upmove\s*\*=\s*(?:PLAYER_DUCKING_MULTIPLIER|mult)\s*;[^\n]*\n',
             lambda m: m.group(0) + '%sPM_ProneMove(); // %s\n' % (m.group(1), MARK), where, 'PM_Duck "upmove *= PLAYER_DUCKING_MULTIPLIER"')
    s = once(s, r'if\s*\(\s*\(\s*nButtonPressed\s*&\s*IN_DUCK\s*\)\s*&&\s*!\s*\(\s*pmove->flags\s*&\s*FL_DUCKING\s*\)\s*\)',
             lambda m: 'if (((nButtonPressed & IN_DUCK) || (g_iPronePM && !pmove->bInDuck) /* %s */) && !(pmove->flags & FL_DUCKING))' % MARK,
             where, 'PM_Duck "(nButtonPressed & IN_DUCK) && !(pmove->flags & FL_DUCKING)"')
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


def main():
    if len(sys.argv) > 2 and sys.argv[1] == '--client':
        p = sys.argv[2]
        s = patch_pm(read(p), p)
        for f in FAILED:
            print('ERROR:', f)
        if FAILED:
            sys.exit(1)
        if s is not None:
            write(p, s)
            print('patched:', p)
        return

    root = sys.argv[1] if len(sys.argv) > 1 else '3rdparty/ReGameDLL_CS'
    rp = lambda *a: os.path.join(root, 'regamedll', *a)
    out = {}

    def begin(*a):
        p = rp(*a)
        s = read(p)
        if MARK in s:
            print('already patched:', '/'.join(a))
            return p, None
        return p, s

    # 1. movement
    p = rp('pm_shared', 'pm_shared.cpp')
    s = patch_pm(read(p), 'pm_shared/pm_shared.cpp')
    if s is not None:
        out[p] = s

    # 2. game.cpp: cvars
    p, s = begin('dlls', 'game.cpp')
    if s is not None:
        decl = ''.join('cvar_t %s = { "%s", "%s", FCVAR_SERVER, 0.0f, nullptr }; // %s %s\n' % (v, n, d, MARK, c) for v, n, d, c in CVARS)
        s = once(s, r'\ncvar_t\s+fraglimit\s*=[^\n]*\n', lambda m: m.group(0) + decl, 'game.cpp', 'fraglimit cvar')
        s = once(s, r'\n([ \t]*)CVAR_REGISTER\s*\(\s*&fraglimit\s*\)\s*;[^\n]*\n',
                 lambda m: m.group(0) + ''.join('%sCVAR_REGISTER(&%s); // %s\n' % (m.group(1), v, MARK) for v, n, d, c in CVARS), 'game.cpp', 'CVAR_REGISTER(&fraglimit)')
        out[p] = s

    # 3. client.cpp: user message
    p, s = begin('dlls', 'client.cpp')
    if s is not None:
        s = once(s, r'\nint\s+gmsgItemStatus\s*=\s*0\s*;[^\n]*\n', lambda m: m.group(0) + 'int gmsgProne = 0; // %s\n' % MARK, 'client.cpp', 'gmsgItemStatus')
        s = once(s, r'\n([ \t]*)gmsgItemStatus\s*=\s*REG_USER_MSG\s*\(\s*"ItemStatus"\s*,\s*1\s*\)\s*;[^\n]*\n',
                 lambda m: m.group(0) + '%sgmsgProne = REG_USER_MSG("Prone", 2); // %s\n' % (m.group(1), MARK), 'client.cpp', 'REG_USER_MSG("ItemStatus")')
        out[p] = s

    # 4. player.cpp: settings, state for the other players, slope
    p, s = begin('dlls', 'player.cpp')
    if s is not None:
        s = once(s, r'\n([ \t]*)SET_PHYSICS_KEY_VALUE\s*\(\s*edict\s*\(\s*\)\s*,\s*"hl"\s*,\s*"1"\s*\)\s*;[^\n]*\n',
                 lambda m: m.group(0) + '%sProne_PhysInfo(this, true); // %s\n' % (m.group(1), MARK), 'player.cpp', 'SET_PHYSICS_KEY_VALUE(edict(), "hl", "1")')
        s = once(s, r'void\s+EXT_FUNC\s+CBasePlayer::__API_HOOK\(PostThink\)\(\)\s*\{[^\n]*\n',
                 lambda m: m.group(0) + '\tProne_Think(this); // %s\n' % MARK, 'player.cpp', 'PostThink')
        s = once(s, r'#include\s+"precompiled\.h"[^\n]*\n', lambda m: m.group(0) + PLAYER_CODE % {'M': MARK}, 'player.cpp', '#include "precompiled.h"')
        out[p] = s

    # 5. animation.cpp: hitboxes
    p, s = begin('dlls', 'animation.cpp')
    if s is not None:
        i = s.find('ConcatTransforms((*g_pRotationMatrix), bonematrix')
        i = s.rfind('\nvoid SV_StudioSetupBones(', 0, i) if i >= 0 else -1
        if i < 0:
            FAILED.append('animation.cpp: SV_StudioSetupBones not found')
        else:
            head, body = s[:i], s[i:]
            body = once(body, r'\n([ \t]*)AngleMatrix\s*\(\s*temp_angles\s*,\s*\(\*g_pRotationMatrix\)\s*\)\s*;[^\n]*\n',
                        lambda m: '\n%sProne_Bones(pEdict, pbones, chain, chainlength, pos, q, angles, temp_angles); // %s%s' % (m.group(1), MARK, m.group(0)),
                        'animation.cpp', 'AngleMatrix(temp_angles')
            body = once(body, r'ConcatTransforms\(\(\*g_pBoneTransform\)\[pbones\[j\]\.parent\]\s*,\s*bonematrix\s*,\s*\(\*g_pBoneTransform\)\[j\]\)\s*;\s*\n[ \t]*\}[ \t]*\n',
                        lambda m: m.group(0) + '\n\tProne_Tilt(pEdict, chain, chainlength, origin, temp_angles[1]); // %s\n' % MARK,
                        'animation.cpp', 'end of SV_StudioSetupBones')
            s = head + '\n' + ANIM_CODE.strip('\n') % {'M': MARK, 'TAB': PRONE_TABLE, 'RX': ROOT_X, 'RZ': ROOT_Z} + '\n' + body
            out[p] = s

    # 6. cbase.cpp: hit area (after the one of patch_giant.py)
    p, s = begin('dlls', 'cbase.cpp')
    if s is not None:
        giant = 'Giant_GetScale' in s
        m = re.search(r'\nvoid\s+DispatchObjectCollsionBox\s*\(\s*edict_t\s*\*\s*pent\s*\)\s*\{', s)
        if not m:
            FAILED.append('cbase.cpp: DispatchObjectCollsionBox not found')
        else:
            head, body = s[:m.start()], s[m.start():]
            body = once(body, r'\n([ \t]*)pEntity->SetObjectCollisionBox\(\)\s*;[^\n]*\n(?:[ \t]*Giant_CollisionBox\(pent\);[^\n]*\n)?',
                        lambda m: m.group(0) + '%sProne_CollisionBox(pent); // %s\n' % ('\t\t', MARK), 'cbase.cpp', 'SetObjectCollisionBox')
            s = head + '\n' + BOX_CODE.strip('\n') % {'M': MARK, 'GDECL': '', 'GSCALE': 'Q_max(Giant_GetScale(pent), 1.0f)' if giant else '1.0f'} + '\n' + body
            out[p] = s

    if FAILED:
        for f in FAILED:
            print('ERROR:', f)
        print('NOTHING written')
        sys.exit(1)

    for p, s in out.items():
        write(p, s)
        print('patched:', os.path.relpath(p, root))
    print('prone patch done')


main()
