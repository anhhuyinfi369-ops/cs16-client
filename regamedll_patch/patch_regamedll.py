#!/usr/bin/env python3
# [female-chars] Patches the ReGameDLL_CS submodule (the server, cs.so / libserver) for the
# female characters: every class has a female version whose model name ends with "_w"
# (models/player/sas_w/sas_w.mdl, models/player/terror_w/terror_w.mdl, ...).
#
#   joinclass 1..4    male classes as before (urban, gsg9, sas, gign / terror, leet, arctic, guerilla)
#   joinclass 11..14  female versions of class 1..4 (urban_w, gsg9_w, sas_w, gign_w / terror_w, ...)
#   auto select       random class, half of the time a female one
#   bots              mp_bot_female (default 50) percent of the bots get a female character
#
# Female characters:
#   - model "<class>_w" (the client sees it and shows female hands, v_knife_w.mdl, radio_w/)
#   - sounds from sound/player_w/ instead of sound/player/ (pain, headshot, death, footsteps,
#     swimming, ladder). A player_w/ file that does not exist is replaced by the player/ one.
#   - physinfo key "fm" = 1 (pm_shared.cpp uses it for the footsteps)
#
# The changes are found by searching the code, so they keep working when the
# ReGameDLL_CS version changes a little.
# Usage: python3 regamedll_patch/patch_regamedll.py 3rdparty/ReGameDLL_CS
import os
import re
import sys

root = sys.argv[1] if len(sys.argv) > 1 else '3rdparty/ReGameDLL_CS'
MARK = '[female-chars]'
FAILED = []
FILE_FAILS = [0]  # errors before the current file


def path(*p):
    return os.path.join(root, 'regamedll', *p)


CRLF = {}


def read(p):
    # ReGameDLL files use CRLF: work with LF and put CRLF back when writing
    with open(p, 'r', encoding='utf-8', errors='surrogateescape', newline='') as f:
        s = f.read()
    CRLF[p] = '\r\n' in s
    return s.replace('\r\n', '\n')


def write(p, s):
    # a file is only written when nothing failed in it (a half patched file would be
    # taken as "already patched" next time)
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


# every player/ sound that can have a player_w/ version
SOUNDS = [
    # pain / death (player.cpp)
    'bhit_flesh-1', 'bhit_flesh-2', 'bhit_flesh-3', 'bhit_kevlar-1', 'bhit_helmet-1',
    'headshot1', 'headshot2', 'headshot3', 'die1', 'die2', 'die3', 'death6',
    # swimming (player.cpp)
    'pl_swim1', 'pl_swim2', 'pl_swim3', 'pl_swim4',
    # footsteps (pm_shared.cpp)
    'pl_step1', 'pl_step2', 'pl_step3', 'pl_step4',
    'pl_metal1', 'pl_metal2', 'pl_metal3', 'pl_metal4',
    'pl_dirt1', 'pl_dirt2', 'pl_dirt3', 'pl_dirt4',
    'pl_duct1', 'pl_duct2', 'pl_duct3', 'pl_duct4',
    'pl_grate1', 'pl_grate2', 'pl_grate3', 'pl_grate4',
    'pl_tile1', 'pl_tile2', 'pl_tile3', 'pl_tile4', 'pl_tile5',
    'pl_slosh1', 'pl_slosh2', 'pl_slosh3', 'pl_slosh4',
    'pl_wade1', 'pl_wade2', 'pl_wade3', 'pl_wade4',
    'pl_ladder1', 'pl_ladder2', 'pl_ladder3', 'pl_ladder4',
    'pl_snow1', 'pl_snow2', 'pl_snow3', 'pl_snow4',
]

# ---- 1. player.cpp: female state, player_w/ sounds, model name + "_w"
p = path('dlls', 'player.cpp')
FILE_FAILS[0] = len(FAILED)
s = read(p)
if MARK in s:
    print('already patched: dlls/player.cpp')
else:
    table = ''.join('\t{ "player/%s.wav", "player_w/%s.wav", false },\n' % (n, n) for n in SOUNDS)
    helpers = '''
// %(m)s female characters: model name + "_w", sounds from player_w/
bool g_bFemaleChar[MAX_CLIENTS + 1];

struct femaleSound_t { const char *male; const char *female; bool exists; };
static femaleSound_t s_femaleSounds[] =
{
%(t)s};

// called from ClientPrecache: only player_w/ files that exist are used
void PrecacheFemalePlayerSounds()
{
	for (auto &snd : s_femaleSounds)
	{
		char szPath[MAX_PATH];
		Q_snprintf(szPath, sizeof(szPath), "sound/%%s", snd.female);

		int len = 0;
		byte *data = LOAD_FILE_FOR_ME(szPath, &len);
		snd.exists = (data != nullptr);

		if (data)
		{
			FREE_FILE(data);
			PRECACHE_SOUND(snd.female);
		}
	}
}

// "player/pl_step1.wav" -> "player_w/pl_step1.wav" (if that file exists); used by pm_shared.cpp
const char *PM_FemalePlayerSound(const char *sample)
{
	for (auto &snd : s_femaleSounds)
	{
		if (snd.exists && !Q_stricmp(snd.male, sample))
			return snd.female;
	}

	return sample;
}

bool IsFemaleChar(CBasePlayer *pPlayer)
{
	int idx = pPlayer->entindex();
	return idx >= 1 && idx <= MAX_CLIENTS && g_bFemaleChar[idx];
}

void SetFemaleChar(CBasePlayer *pPlayer, bool bFemale)
{
	int idx = pPlayer->entindex();
	if (idx < 1 || idx > MAX_CLIENTS)
		return;

	g_bFemaleChar[idx] = bFemale;
	SET_PHYSICS_KEY_VALUE(pPlayer->edict(), "fm", bFemale ? "1" : "0");
}

static const char *FemalePlayerSound(CBasePlayer *pPlayer, const char *sample)
{
	return IsFemaleChar(pPlayer) ? PM_FemalePlayerSound(sample) : sample;
}

// the 4 standard models of each team have a female version
bool HasFemaleModel(int model_id)
{
	switch (model_id)
	{
	case MODEL_URBAN: case MODEL_GSG9: case MODEL_SAS: case MODEL_GIGN:
	case MODEL_TERROR: case MODEL_LEET: case MODEL_ARCTIC: case MODEL_GUERILLA:
		return true;
	}
	return false;
}

// one of those 8 model names (not a model set by a plugin)
static bool IsStandardModelName(const char *model)
{
	static const char *names[] = { "urban", "gsg9", "sas", "gign", "terror", "leet", "arctic", "guerilla" };
	if (!model)
		return false;

	for (auto name : names)
	{
		if (!Q_strcmp(model, name))
			return true;
	}
	return false;
}
''' % {'m': MARK, 't': table}

    m = re.search(r'#include\s+"precompiled\.h"[^\n]*\n', s)
    if not m:
        fail('player.cpp: #include "precompiled.h" not found')
    else:
        s = s[:m.end()] + helpers + s[m.end():]

        # sounds: EMIT_SOUND(ENT(pev), CHAN_x, "player/..." (not the spray sound)
        snd = re.compile(r'(EMIT_SOUND\s*\(\s*ENT\s*\(\s*pev\s*\)\s*,\s*\w+\s*,\s*)("player/(?!sprayer)[^"]+")')
        s, n = snd.subn(r'\1FemalePlayerSound(this, \2)', s)
        print('player.cpp: %d sounds can be player_w/' % n)
        if n == 0:
            fail('player.cpp: no EMIT_SOUND with "player/" found')

        # model name + "_w": at the end of CBasePlayer::SetPlayerModel
        m2 = re.search(r'(void\s+CBasePlayer::SetPlayerModel\s*\(\s*BOOL\s+\w+\s*\)\s*\{.*?)(\n([ \t]*)SetClientUserInfoModel\s*\(\s*infobuffer\s*,\s*model\s*\)\s*;)', s, re.S)
        if not m2:
            fail('player.cpp: SetClientUserInfoModel(infobuffer, model) in SetPlayerModel not found')
        else:
            ind = m2.group(3)
            add = '''
%(i)s// %(m)s female version of the model: "sas" -> "sas_w"
%(i)sif (IsFemaleChar(this) && HasFemaleModel(m_iModelName) && IsStandardModelName(model))
%(i)s{
%(i)s	static char szFemaleModel[64];
%(i)s	Q_snprintf(szFemaleModel, sizeof(szFemaleModel), "%%s_w", model);
%(i)s	model = szFemaleModel;
%(i)s}
%(i)sSET_PHYSICS_KEY_VALUE(edict(), "fm", IsFemaleChar(this) ? "1" : "0");
''' % {'i': ind, 'm': MARK}
            s = s[:m2.end(1)] + add + s[m2.end(1):]
            print('patched (model name + _w): CBasePlayer::SetPlayerModel')

        write(p, s)
        print('patched: dlls/player.cpp')

# ---- 2. client.cpp: joinclass 11..14, precache, reset on connect
p = path('dlls', 'client.cpp')
FILE_FAILS[0] = len(FAILED)
s = read(p)
if MARK in s:
    print('already patched: dlls/client.cpp')
else:
    decl = '''
// %s female characters (player.cpp)
extern cvar_t bot_female;
void PrecacheFemalePlayerSounds();
bool IsFemaleChar(CBasePlayer *pPlayer);
void SetFemaleChar(CBasePlayer *pPlayer, bool bFemale);
bool HasFemaleModel(int model_id);
''' % MARK
    m = re.search(r'#include\s+"precompiled\.h"[^\n]*\n', s)
    if not m:
        fail('client.cpp: #include "precompiled.h" not found')
    else:
        s = s[:m.end()] + decl + s[m.end():]

    # a) HandleMenu_ChooseAppearance: female slots at the start ...
    m = re.search(r'(void\s+EXT_FUNC\s+__API_HOOK\s*\(\s*HandleMenu_ChooseAppearance\s*\)\s*\(\s*CBasePlayer\s*\*\s*pPlayer\s*,\s*int\s+slot\s*\)\s*\{)', s)
    if not m:
        fail('client.cpp: HandleMenu_ChooseAppearance not found')
    else:
        start = '''
	// %s joinclass 11..14 = female version of class 1..4
	bool bFemale = false;
	if (slot >= 11 && slot <= 14)
	{
		bFemale = true;
		slot -= 10;
	}
	else if (pPlayer->pev->flags & FL_FAKECLIENT)
	{
		// bots: mp_bot_female percent get a female character
		bFemale = RANDOM_LONG(1, 100) <= (int)bot_female.value;
	}
	else if (slot < 1 || slot > (AreRunningCZero() ? CZ_NUM_SKIN : CS_NUM_SKIN))
	{
		// auto select: female half of the time
		bFemale = RANDOM_LONG(0, 1) != 0;
	}
''' % MARK
        s = s[:m.end()] + start + s[m.end():]

        # ... and the name "<model>_w" before the model is given to the player
        fn_end = s.find('\n}\n', m.end())
        if fn_end < 0:
            fn_end = len(s)
        k = s.find('pPlayer->pev->body = 0;', m.end())
        if k < 0 or k > fn_end:
            fail('client.cpp: "pPlayer->pev->body = 0;" in HandleMenu_ChooseAppearance not found')
        else:
            line = s.rfind('\n', 0, k) + 1
            ind = s[line:k]
            add = '''// %(m)s female version: model "sas" -> "sas_w"
%(i)sif (bFemale && HasFemaleModel(appearance.model_id) && appearance.model_name)
%(i)s{
%(i)s	static char szFemaleModel[64];
%(i)s	Q_snprintf(szFemaleModel, sizeof(szFemaleModel), "%%s_w", appearance.model_name);
%(i)s	appearance.model_name = szFemaleModel;
%(i)s}
%(i)selse
%(i)s	bFemale = false;

%(i)sSetFemaleChar(pPlayer, bFemale);

%(i)s''' % {'i': ind, 'm': MARK}
            s = s[:k] + add + s[k:]
            print('patched (joinclass 11..14): HandleMenu_ChooseAppearance')

    # b) precache the player_w/ sounds
    m = re.search(r'(void\s+ClientPrecache\s*\(\s*(void)?\s*\)\s*\{)', s)
    if not m:
        fail('client.cpp: ClientPrecache not found')
    else:
        s = s[:m.end()] + '\n\tPrecacheFemalePlayerSounds(); // %s\n' % MARK + s[m.end():]
        print('patched (player_w/ precache): ClientPrecache')

    # c) a new player in the slot starts male
    m = re.search(r'(void\s+EXT_FUNC\s+ClientPutInServer\s*\(\s*edict_t\s*\*\s*pEntity\s*\)\s*\{[^}]*?CBasePlayer\s*\*\s*pPlayer\s*=[^;]+;)', s, re.S)
    if not m:
        fail('client.cpp: ClientPutInServer not found')
    else:
        s = s[:m.end()] + '\n\tSetFemaleChar(pPlayer, false); // %s\n' % MARK + s[m.end():]
        print('patched (reset on connect): ClientPutInServer')

    write(p, s)
    print('patched: dlls/client.cpp')

# ---- 3. game.cpp: cvar mp_bot_female
p = path('dlls', 'game.cpp')
FILE_FAILS[0] = len(FAILED)
s = read(p)
if MARK in s:
    print('already patched: dlls/game.cpp')
else:
    m = re.search(r'\ncvar_t\s+fraglimit\s*=[^\n]*\n', s)
    m2 = re.search(r'\n([ \t]*)CVAR_REGISTER\s*\(\s*&fraglimit\s*\)\s*;[^\n]*\n', s)
    if not m or not m2:
        fail('game.cpp: fraglimit cvar not found')
    else:
        s = (s[:m.end()] + 'cvar_t bot_female = { "mp_bot_female", "50", FCVAR_SERVER, 0.0f, nullptr }; // %s percent of bots that are female\n' % MARK
             + s[m.end():m2.end()] + '%sCVAR_REGISTER(&bot_female); // %s\n' % (m2.group(1), MARK) + s[m2.end():])
        write(p, s)
        print('patched (mp_bot_female): dlls/game.cpp')

# ---- 4. pm_shared.cpp: footsteps from player_w/
p = path('pm_shared', 'pm_shared.cpp')
FILE_FAILS[0] = len(FAILED)
s = read(p)
if MARK in s:
    print('already patched: pm_shared/pm_shared.cpp')
else:
    n = s.count('pmove->PM_PlaySound(CHAN_BODY, "player/')
    m = re.search(r'\n(LINK_HOOK_VOID_CHAIN\s*\(\s*PM_PlayStepSound|void\s+PM_PlayStepSound\s*\()', s)
    if n == 0 or not m:
        fail('pm_shared.cpp: footstep sounds / PM_PlayStepSound not found')
    else:
        helper = '''// %s female characters (model *_w): the server sets the physinfo key "fm" to 1 and
// their footsteps come from player_w/ instead of player/ (when that file exists)
const char *PM_FemalePlayerSound(const char *sample);

static void PM_PlayPlayerSound(int channel, const char *sample, float volume, float attenuation, int fFlags, int pitch)
{
	const char *fm = pmove->PM_Info_ValueForKey(pmove->physinfo, "fm");
	if (fm && fm[0] == '1')
		sample = PM_FemalePlayerSound(sample);

	pmove->PM_PlaySound(channel, sample, volume, attenuation, fFlags, pitch);
}

''' % MARK
        s = s[:m.start() + 1] + helper + s[m.start() + 1:]
        s = s.replace('pmove->PM_PlaySound(CHAN_BODY, "player/', 'PM_PlayPlayerSound(CHAN_BODY, "player/')
        write(p, s)
        print('patched (player_w/ footsteps): pm_shared/pm_shared.cpp, %d sounds' % n)

if FAILED:
    sys.exit('regamedll patch FAILED: ' + '; '.join(FAILED))
print('regamedll patch done')
