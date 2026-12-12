#!/usr/bin/env python3
# [giant] Patches the ReGameDLL_CS submodule (server) for the giant mode of the client.
#
# The client sends "giant_sv <scale>" (commands giant / khonglo / giant_up / giant_down,
# cvar cl_giant_scale). The server keeps the scale of every player and:
#   - hitboxes      SV_StudioSetupBones (animation.cpp) makes the bones of the giant bigger,
#                   so bullets hit the big model (head = headshot ...)
#   - hit area      the box used to find what a bullet can hit (absmin/absmax, cbase.cpp)
#                   grows with the scale, also the area that touches triggers (buy zone ...)
#   - speed         ResetMaxSpeed (player.cpp) multiplies the speed (tiny: sqrt(scale)),
#                   sv_maxspeed is raised when needed
#   - tiny mode     scale below 1 (down to 0.1): small hitboxes, slower
#   - gun position  GetGunPosition (player.cpp): bullets start from the giant's eye
#   - the scale of every player goes to all clients (user message "GiantScale"),
#     so everybody sees the giant
# Cvars: mp_giant 1 (0 = not allowed), mp_giant_max 8 (biggest scale)
#
# NOT possible from the game dll: collision with the world uses the hulls compiled
# in the map (BSP), and the engine resets the player's own box (mins/maxs) every frame,
# so the giant still goes through normal doors and other players bump into a normal box.
#
# Run AFTER patch_regamedll.py:
#   python3 regamedll_patch/patch_giant.py 3rdparty/ReGameDLL_CS
import os
import re
import sys

root = sys.argv[1] if len(sys.argv) > 1 else '3rdparty/ReGameDLL_CS'
MARK = '[giant]'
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
# 1. client.cpp: storage, user message, command giant_sv, reset on connect / disconnect
# ---------------------------------------------------------------------------------------
p = path('dlls', 'client.cpp')
s = begin(p)
if s is not None:
    m = re.search(r'\nint\s+gmsgItemStatus\s*=\s*0\s*;[^\n]*\n', s)
    if not m:
        fail('client.cpp: gmsgItemStatus not found')
    else:
        code = '''
// %(M)s giant mode: scale of every player (1 = normal), index = entity index
int gmsgGiantScale = 0;
float g_flGiantScale[MAX_CLIENTS + 1];
extern cvar_t giant_allow;
extern cvar_t giant_max;

float Giant_GetScale(const edict_t *pEdict)
{
	if (!pEdict)
		return 1.0f;

	int idx = ENTINDEX(const_cast<edict_t *>(pEdict));
	if (idx < 1 || idx > gpGlobals->maxClients || idx > MAX_CLIENTS)
		return 1.0f;

	float s = g_flGiantScale[idx];
	return (s > 0.0f) ? s : 1.0f;
}

// send the scale of player idx to one client (pTo) or to everybody (pTo = nullptr)
static void Giant_Send(int idx, edict_t *pTo)
{
	if (!gmsgGiantScale)
		return;

	float s = (g_flGiantScale[idx] > 0.0f) ? g_flGiantScale[idx] : 1.0f;

	if (pTo)
		MESSAGE_BEGIN(MSG_ONE, gmsgGiantScale, nullptr, pTo);
	else
		MESSAGE_BEGIN(MSG_ALL, gmsgGiantScale);

	WRITE_BYTE(idx);
	WRITE_SHORT(int(s * 100.0f + 0.5f));
	MESSAGE_END();
}

void Giant_Set(edict_t *pEntity, float s, bool bSend)
{
	int idx = ENTINDEX(pEntity);
	if (idx < 1 || idx > MAX_CLIENTS)
		return;

	g_flGiantScale[idx] = s;

	CBasePlayer *pPlayer = CBasePlayer::Instance(pEntity);
	if (pPlayer && bSend)
	{
		pPlayer->ResetMaxSpeed();
		UTIL_SetOrigin(pPlayer->pev, pPlayer->pev->origin); // new hit area (absmin/absmax)
	}

	if (bSend)
		Giant_Send(idx, nullptr);
}

static void Giant_Command(CBasePlayer *pPlayer, const char *arg)
{
	float s = (arg && arg[0]) ? Q_atof(arg) : 1.0f;

	if (giant_allow.value == 0.0f && s != 1.0f)
	{
		ClientPrint(pPlayer->pev, HUD_PRINTCONSOLE, "Giant mode is disabled on this server (mp_giant 0)\\n");
		s = 1.0f;
	}

	float smax = (giant_max.value >= 1.0f) ? giant_max.value : 1.0f;

	if (s < 0.1f) s = 0.1f; // tiny mode down to 0.1
	if (s > smax) s = smax;

	Giant_Set(pPlayer->edict(), s, true);
}

// a new player gets the scale of everybody, his own scale starts at 1
static void Giant_PutInServer(edict_t *pEntity)
{
	Giant_Set(pEntity, 1.0f, true);

	for (int i = 1; i <= gpGlobals->maxClients && i <= MAX_CLIENTS; i++)
	{
		if (g_flGiantScale[i] > 0.0f && g_flGiantScale[i] != 1.0f)
			Giant_Send(i, pEntity);
	}
}
''' % {'M': MARK}
        s = s[:m.end()] + code + s[m.end():]

        m = re.search(r'\n([ \t]*)gmsgItemStatus\s*=\s*REG_USER_MSG\s*\(\s*"ItemStatus"\s*,\s*1\s*\)\s*;[^\n]*\n', s)
        if not m:
            fail('client.cpp: REG_USER_MSG("ItemStatus") not found')
        else:
            s = s[:m.end()] + '%sgmsgGiantScale = REG_USER_MSG("GiantScale", 3); // %s\n' % (m.group(1), MARK) + s[m.end():]

        m = re.search(r'void\s+EXT_FUNC\s+InternalCommand\s*\(\s*edict_t\s*\*\s*pEntity\s*,\s*const\s+char\s*\*\s*pcmd\s*,\s*const\s+char\s*\*\s*parg1\s*\)\s*\{.*?GetClassPtr<CCSPlayer>\(\(CBasePlayer\s*\*\)pev\)\s*;[^\n]*\n', s, re.S)
        if not m:
            fail('client.cpp: InternalCommand not found')
        else:
            s = s[:m.end()] + '''
	if (FStrEq(pcmd, "giant_sv")) // %s
	{
		Giant_Command(pPlayer, parg1);
		return;
	}
''' % MARK + s[m.end():]

        m = re.search(r'void\s+EXT_FUNC\s+ClientPutInServer\s*\(\s*edict_t\s*\*\s*pEntity\s*\)\s*\{[^\n]*\n', s)
        if not m:
            fail('client.cpp: ClientPutInServer not found')
        else:
            s = s[:m.end()] + '\tGiant_PutInServer(pEntity); // %s\n' % MARK + s[m.end():]

        m = re.search(r'void\s+EXT_FUNC\s+ClientDisconnect\s*\(\s*edict_t\s*\*\s*pEntity\s*\)\s*\{[^\n]*\n', s)
        if not m:
            fail('client.cpp: ClientDisconnect not found')
        else:
            s = s[:m.end()] + '\tGiant_Set(pEntity, 1.0f, true); // %s\n' % MARK + s[m.end():]

        write(p, s)
        print('patched: dlls/client.cpp')

# ---------------------------------------------------------------------------------------
# 2. game.cpp: cvars mp_giant, mp_giant_max
# ---------------------------------------------------------------------------------------
p = path('dlls', 'game.cpp')
s = begin(p)
if s is not None:
    m = re.search(r'\ncvar_t\s+fraglimit\s*=[^\n]*\n', s)
    m2 = re.search(r'\n([ \t]*)CVAR_REGISTER\s*\(\s*&fraglimit\s*\)\s*;[^\n]*\n', s)
    if not m or not m2:
        fail('game.cpp: fraglimit cvar not found')
    else:
        s = (s[:m.end()]
             + 'cvar_t giant_allow = { "mp_giant", "1", FCVAR_SERVER, 0.0f, nullptr }; // %s 0 = giant mode not allowed\n' % MARK
             + 'cvar_t giant_max = { "mp_giant_max", "8", FCVAR_SERVER, 0.0f, nullptr }; // %s biggest scale\n' % MARK
             + s[m.end():m2.end()]
             + '%sCVAR_REGISTER(&giant_allow); // %s\n%sCVAR_REGISTER(&giant_max);\n' % (m2.group(1), MARK, m2.group(1))
             + s[m2.end():])
        write(p, s)
        print('patched (mp_giant, mp_giant_max): dlls/game.cpp')

# ---------------------------------------------------------------------------------------
# 3. animation.cpp: bigger hitboxes
# ---------------------------------------------------------------------------------------
p = path('dlls', 'animation.cpp')
s = begin(p)
if s is not None:
    m = re.search(r'\nvoid\s+SV_StudioSetupBones\s*\(', s)
    if not m:
        fail('animation.cpp: SV_StudioSetupBones not found')
    else:
        helper = '''
// %s giant mode: the engine builds every hitbox from 6 planes, normal = column of the bone
// matrix, distance = normal . bone origin + hitbox size. Bone origins are moved away from the
// feet by the scale, and the columns are divided by the scale, so the hitbox planes end up
// "scale" times further from the bone: the hitboxes are scale times bigger.
float Giant_GetScale(const edict_t *pEdict);

static void Giant_ScaleBones(const edict_t *pEdict, const int *chain, int chainlength, const vec_t *origin)
{
	if (!pEdict || !(pEdict->v.flags & (FL_CLIENT | FL_FAKECLIENT)))
		return;

	const float s = Giant_GetScale(pEdict);
	if (s > 0.999f && s < 1.001f)
		return;

	const float inv = 1.0f / s;
	const float pivot[3] = { origin[0], origin[1], origin[2] - ((pEdict->v.flags & FL_DUCKING) ? 18.0f : 36.0f) };

	for (int i = 0; i < chainlength; i++)
	{
		float (*m)[4] = (*g_pBoneTransform)[chain[i]];

		for (int r = 0; r < 3; r++)
		{
			m[r][0] *= inv;
			m[r][1] *= inv;
			m[r][2] *= inv;
			m[r][3] = pivot[r] + (m[r][3] - pivot[r]) * s;
		}
	}
}
''' % MARK
        s = s[:m.start()] + '\n' + helper + s[m.start():]
        # end of SV_StudioSetupBones = after the last ConcatTransforms loop of the function
        start = s.find('void SV_StudioSetupBones', m.start() + len(helper))
        m2 = re.compile(r'ConcatTransforms\(\(\*g_pBoneTransform\)\[pbones\[j\]\.parent\]\s*,\s*bonematrix\s*,\s*\(\*g_pBoneTransform\)\[j\]\)\s*;\s*\n[ \t]*\}\s*\n').search(s, start)
        if start < 0 or not m2:
            fail('animation.cpp: end of SV_StudioSetupBones not found')
        else:
            s = s[:m2.end()] + '\n\tGiant_ScaleBones(pEdict, chain, chainlength, origin); // %s\n' % MARK + s[m2.end():]
        write(p, s)
        print('patched (hitboxes): dlls/animation.cpp')

# ---------------------------------------------------------------------------------------
# 4. cbase.cpp: bigger hit area (absmin / absmax)
# ---------------------------------------------------------------------------------------
p = path('dlls', 'cbase.cpp')
s = begin(p)
if s is not None:
    m = re.search(r'\nvoid\s+DispatchObjectCollsionBox\s*\(\s*edict_t\s*\*\s*pent\s*\)\s*\{', s)
    m2 = re.compile(r'pEntity->SetObjectCollisionBox\(\)\s*;[^\n]*\n').search(s, m.end() if m else 0)
    if not m or not m2:
        fail('cbase.cpp: DispatchObjectCollsionBox not found')
    else:
        helper = '''
// %s giant mode: the area where bullets / triggers can touch a giant player grows with the scale
float Giant_GetScale(const edict_t *pEdict);

static void Giant_CollisionBox(edict_t *pent)
{
	if (!(pent->v.flags & (FL_CLIENT | FL_FAKECLIENT)))
		return;

	const float s = Giant_GetScale(pent);
	if (s <= 1.001f)
		return;

	entvars_t *pev = &pent->v;
	const float feet = pev->origin.z + pev->mins.z;

	pev->absmin.x = pev->origin.x + pev->mins.x * s - 1;
	pev->absmin.y = pev->origin.y + pev->mins.y * s - 1;
	pev->absmin.z = feet - 1;
	pev->absmax.x = pev->origin.x + pev->maxs.x * s + 1;
	pev->absmax.y = pev->origin.y + pev->maxs.y * s + 1;
	pev->absmax.z = feet + (pev->maxs.z - pev->mins.z) * s + 1;
}
''' % MARK
        s = s[:m2.end()] + '\t\tGiant_CollisionBox(pent); // %s\n' % MARK + s[m2.end():]
        s = s[:m.start()] + '\n' + helper + s[m.start():]
        write(p, s)
        print('patched (hit area): dlls/cbase.cpp')

# ---------------------------------------------------------------------------------------
# 5. player.cpp: speed and gun position
# ---------------------------------------------------------------------------------------
p = path('dlls', 'player.cpp')
s = begin(p)
if s is not None:
    m = re.search(r'\nVector\s+CBasePlayer::GetGunPosition\s*\(\s*\)\s*\{\s*return\s+pev->origin\s*\+\s*pev->view_ofs\s*;\s*\}', s)
    if not m:
        fail('player.cpp: GetGunPosition not found')
    else:
        s = s[:m.start()] + '''
// %s giant mode: the eye (and the gun) is higher, like on the client (view.cpp Giant_Update)
float Giant_GetScale(const edict_t *pEdict);

static float Giant_EyeOffset(CBasePlayer *pPlayer)
{
	const float s = Giant_GetScale(pPlayer->edict());
	if (s > 0.999f && s < 1.001f)
		return 0.0f;

	entvars_t *pev = pPlayer->pev;
	float ofs = (pev->view_ofs.z + ((pev->flags & FL_DUCKING) ? 18.0f : 36.0f)) * (s - 1.0f);

	if (ofs > 0.0f)
	{
		// not through the ceiling
		TraceResult tr;
		Vector start = pev->origin + pev->view_ofs;
		UTIL_TraceLine(start, start + Vector(0, 0, ofs + 4.0f), ignore_monsters, pPlayer->edict(), &tr);

		if (tr.flFraction < 1.0f)
		{
			ofs = (ofs + 4.0f) * tr.flFraction - 4.0f;
			if (ofs < 0.0f)
				ofs = 0.0f;
		}
	}

	return ofs;
}

Vector CBasePlayer::GetGunPosition()
{
	return pev->origin + pev->view_ofs + Vector(0, 0, Giant_EyeOffset(this)); // %s
}''' % (MARK, MARK) + s[m.end():]

    m = re.search(r'void\s+EXT_FUNC\s+CBasePlayer::__API_HOOK\(ResetMaxSpeed\)\s*\(\s*\)\s*\{', s)
    m2 = re.compile(r'\n([ \t]*)pev->maxspeed\s*=\s*speed\s*;').search(s, m.end() if m else 0)
    if not m or not m2:
        fail('player.cpp: ResetMaxSpeed not found')
    else:
        ind = m2.group(1)
        s = s[:m2.start()] + '''
%(i)s// %(M)s giant mode: faster (sv_maxspeed is raised if it would cut the speed)
%(i)sif (speed > 1.0f && GetObserverMode() == OBS_NONE)
%(i)s{
%(i)s	const float gs = Giant_GetScale(edict());
%(i)s	if (gs < 0.999f || gs > 1.001f)
%(i)s	{
%(i)s		// tiny players (scale < 1) are slowed less: sqrt(scale), 0.3 -> 55%%
%(i)s		speed *= (gs > 1.0f) ? gs : sqrtf(gs);
%(i)s		if (CVAR_GET_FLOAT("sv_maxspeed") < speed)
%(i)s			CVAR_SET_FLOAT("sv_maxspeed", speed);
%(i)s	}
%(i)s}
''' % {'i': ind, 'M': MARK} + s[m2.start():]
    write(p, s)
    print('patched (speed, gun position): dlls/player.cpp')

if FAILED:
    sys.exit('giant patch FAILED: ' + '; '.join(FAILED))
print('giant patch done')
