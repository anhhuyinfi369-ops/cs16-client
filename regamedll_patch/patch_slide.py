#!/usr/bin/env python3
# [slide] Run + press duck = slide a short distance (player movement, pm_shared.cpp).
#
# The movement code runs on the server (ReGameDLL) AND on the client (prediction,
# cs16-client pm_shared/pm_shared.cpp), so both must have exactly the same code.
# This script adds it to the server; the client file pm_shared/pm_shared.cpp already has it
# (it was made with: python3 regamedll_patch/patch_slide.py --client pm_shared/pm_shared.cpp).
#
#   - start   : on the ground, running at >= 75% of the max speed (and at least 140 u/s),
#               duck key just pressed, not ducked yet, no slide in the last 0.5 s
#   - effect  : speed x1.25 (at most 1.35 x max speed), duck right away,
#               almost no friction for 0.75 s, then normal duck speed
#   - slide key: client commands +slide / +truot send IN_ALT1 + IN_DUCK: slides at once at any
#               speed > 1 u/s, speed raised to at least the max speed (at most 1.35 x)
#   - stays ducked for the whole slide (also when the key is only tapped)
#   - stops   : leaving the ground, water, too slow
#   - state   : pmove->fuser1 (sent to the owner's client in clientdata, so prediction works):
#               1/100 s left of slide + cooldown
#               (> mp_slide_cooldown x 100 = sliding)
#   - on/off  : physinfo key "sld" = 1 (server cvar mp_slide 1/0); a client on a server
#               without this patch never slides (no key = no prediction error)
#   - settings: server cvars, can be changed in the console during the game (sent to the
#               players in physinfo, so the client prediction uses the same numbers):
#               mp_slide 1, mp_slide_time 0.75, mp_slide_cooldown 0.5, mp_slide_boost 1.25,
#               mp_slide_maxboost 1.35, mp_slide_friction 0.22, mp_slide_stopspeed 0.36,
#               mp_slide_runspeed 0.75
#
# Run after the other patches:
#   python3 regamedll_patch/patch_slide.py 3rdparty/ReGameDLL_CS
import os
import re
import sys

MARK = '[slide]'
FAILED = []
CRLF = {}

PM_BLOCK = r'''
// %(M)s ---- run + duck = slide -------------------------------------------------------------
// state in pmove->fuser1, 1/100 s: (slide time + cooldown) counting down, > SLIDE_COOLDOWN = sliding
// The numbers can be changed on the server with cvars (mp_slide_time, mp_slide_cooldown,
// mp_slide_boost, mp_slide_maxboost, mp_slide_friction, mp_slide_stopspeed, mp_slide_runspeed).
// The server puts them in the physinfo string, so the client predicts with the same numbers.
// No key (old server) = the default below.
float g_flSlideCooldownPM = 50.0f; // last SLIDE_COOLDOWN used (the client renderer reads it)

static float PM_SlideKey(const char *key, float def, float lo, float hi)
{
	const char *v = pmove->PM_Info_ValueForKey(pmove->physinfo, key);
	float f = (v && v[0]) ? (float)atof(v) : def;

	if (!(f >= lo)) f = lo; // also NaN
	if (f > hi) f = hi;
	return f;
}

#define SLIDE_TIME          PM_SlideKey("sdt", 75.0f, 10.0f, 300.0f)  // 1/100 s of sliding (mp_slide_time 0.75)
#define SLIDE_COOLDOWN      PM_SlideKey("sdc", 50.0f, 0.0f, 200.0f)   // 1/100 s before the next slide (mp_slide_cooldown 0.5)
#define SLIDE_START_RATIO   PM_SlideKey("sds", 0.75f, 0.0f, 2.0f)     // run + duck: must run at >= this part of the max speed (mp_slide_runspeed)
#define SLIDE_START_MIN     140.0f  // ... and at least this fast
#define SLIDE_END_RATIO     PM_SlideKey("sde", 0.36f, 0.0f, 1.0f)     // stops when slower than this part of the max speed (mp_slide_stopspeed)
#define SLIDE_BOOST         PM_SlideKey("sdb", 1.25f, 0.5f, 3.0f)     // speed x this when the slide starts (mp_slide_boost)
#define SLIDE_BOOST_MAX     PM_SlideKey("sdm", 1.35f, 0.5f, 3.0f)     // but at most this x max speed (mp_slide_maxboost)
#define SLIDE_FRICTION      PM_SlideKey("sdf", 0.22f, 0.0f, 1.0f)     // ground friction x this while sliding (mp_slide_friction)
#define SLIDE_KEY_MIN       1.0f    // slide key: slides when moving faster than this
#define IN_SLIDE            IN_ALT1 // slide key bit (client: +slide / +truot)

int PM_SlideAllowed()
{
	const char *v = pmove->PM_Info_ValueForKey(pmove->physinfo, "sld");
	return (v && v[0] == '1') ? 1 : 0;
}

int PM_SlideActive()
{
	g_flSlideCooldownPM = SLIDE_COOLDOWN;
	return (pmove->fuser1 > g_flSlideCooldownPM) ? 1 : 0;
}

static void PM_SlideStop()
{
	const float cooldown = SLIDE_COOLDOWN;

	if (pmove->fuser1 > cooldown)
		pmove->fuser1 = cooldown;
}

// called from PM_Duck before the duck code; duckpressed = the duck key went down this frame
// Two ways to slide:
//   1. running fast + duck key pressed
//   2. the slide key (client commands +slide / +truot send IN_SLIDE + IN_DUCK): slides at once
//      at any speed above 1 u/s, the slide always reaches at least the max speed
void PM_SlideCheck(int duckpressed)
{
	if (!PM_SlideAllowed())
	{
		pmove->fuser1 = 0;
		return;
	}

	float speed = sqrt(float(pmove->velocity[0] * pmove->velocity[0] + pmove->velocity[1] * pmove->velocity[1]));
	float maxspeed = (pmove->maxspeed > 1.0f) ? float(pmove->maxspeed) : 250.0f;

	if (PM_SlideActive())
	{
		if (pmove->onground == -1 || pmove->waterlevel >= 2 || pmove->dead || g_onladder
			|| pmove->movetype != MOVETYPE_WALK || speed < maxspeed * SLIDE_END_RATIO)
		{
			PM_SlideStop();
			return;
		}

		// stay ducked for the whole slide, also when the key was only tapped
		pmove->cmd.buttons |= IN_DUCK;
		return;
	}

	if (pmove->fuser1 > 0.0f)
		return;

	int slidekey = ((pmove->cmd.buttons & IN_SLIDE) && !(pmove->oldbuttons & IN_SLIDE)) ? 1 : 0;

	if (!duckpressed && !slidekey)
		return;

	if (pmove->onground == -1 || pmove->waterlevel >= 2 || pmove->dead || g_onladder || pmove->movetype != MOVETYPE_WALK)
		return;

	float newspeed;

	if (slidekey)
	{
		if (speed <= SLIDE_KEY_MIN)
			return;

		newspeed = speed * SLIDE_BOOST;

		if (newspeed < maxspeed)
			newspeed = maxspeed;
	}
	else
	{
		if ((pmove->flags & FL_DUCKING) || pmove->bInDuck)
			return;

		if (speed < maxspeed * SLIDE_START_RATIO || speed < SLIDE_START_MIN)
			return;

		newspeed = speed * SLIDE_BOOST;
	}

	const float boostmax = SLIDE_BOOST_MAX;

	if (newspeed > maxspeed * boostmax)
		newspeed = maxspeed * boostmax;

	if (newspeed > speed)
	{
		pmove->velocity[0] *= newspeed / speed;
		pmove->velocity[1] *= newspeed / speed;
	}

	pmove->fuser1 = SLIDE_TIME + SLIDE_COOLDOWN;
	pmove->cmd.buttons |= IN_DUCK;

	// scrape sound of the floor material (only once, not again when the client re-predicts)
	PM_PlayStepSound(PM_MapTextureTypeStepType(pmove->chtexturetype), 1.0f);
}

static void PM_SlideReduceTimer()
{
	if (pmove->fuser1 > 0.0f)
	{
		pmove->fuser1 -= pmove->cmd.msec * 0.1f;

		if (pmove->fuser1 < 0.0f)
			pmove->fuser1 = 0.0f;
	}
}
// %(M)s ---------------------------------------------------------------------------------------

'''


# cvars (game.cpp): variable, name, default, comment
SLIDE_CVARS = [
    ('slide_allow', 'mp_slide', '1', '1 = run + duck / slide key slides'),
    ('slide_time', 'mp_slide_time', '0.75', 'seconds of sliding (0.1 - 3)'),
    ('slide_cooldown', 'mp_slide_cooldown', '0.5', 'seconds before the next slide (0 - 2)'),
    ('slide_boost', 'mp_slide_boost', '1.25', 'speed x this when the slide starts'),
    ('slide_maxboost', 'mp_slide_maxboost', '1.35', 'slide speed at most this x max speed'),
    ('slide_friction', 'mp_slide_friction', '0.22', 'ground friction x this while sliding (0 = ice, 1 = normal)'),
    ('slide_stopspeed', 'mp_slide_stopspeed', '0.36', 'the slide stops below this part of the max speed'),
    ('slide_runspeed', 'mp_slide_runspeed', '0.75', 'run + duck: needs at least this part of the max speed'),
]

# player.cpp: puts the numbers in the physinfo string (pm_shared.cpp reads them on the server
# AND on the client, so the prediction uses the same numbers). Sent again when a cvar changes.
PHYSINFO_CODE = r'''
// %(M)s ---- slide settings -> physinfo ---------------------------------------------------------
extern cvar_t slide_allow, slide_time, slide_cooldown, slide_boost, slide_maxboost;
extern cvar_t slide_friction, slide_stopspeed, slide_runspeed;
static float g_flSlideSent[MAX_CLIENTS + 1][8];

static float Slide_Clamp(float v, float lo, float hi)
{
	if (!(v >= lo)) return lo;
	return (v > hi) ? hi : v;
}

void Slide_PhysInfo(CBasePlayer *pPlayer, bool force)
{
	int idx = pPlayer->entindex();

	if (idx < 1 || idx > MAX_CLIENTS)
		return;

	// fuser1 (the slide timer) is sent to the client with few bits: time + cooldown <= 5 s
	const float v[8] = {
		(slide_allow.value > 0.0f) ? 1.0f : 0.0f,
		Slide_Clamp(slide_time.value, 0.1f, 3.0f),
		Slide_Clamp(slide_cooldown.value, 0.0f, 2.0f),
		Slide_Clamp(slide_boost.value, 0.5f, 3.0f),
		Slide_Clamp(slide_maxboost.value, 0.5f, 3.0f),
		Slide_Clamp(slide_friction.value, 0.0f, 1.0f),
		Slide_Clamp(slide_stopspeed.value, 0.0f, 1.0f),
		Slide_Clamp(slide_runspeed.value, 0.0f, 2.0f),
	};

	if (!force && !memcmp(v, g_flSlideSent[idx], sizeof(v)))
		return;

	memcpy(g_flSlideSent[idx], v, sizeof(v));

	char buf[32];
	edict_t *ed = pPlayer->edict();

	SET_PHYSICS_KEY_VALUE(ed, "sld", v[0] > 0.0f ? "1" : "0");
	Q_snprintf(buf, sizeof(buf), "%%d", (int)(v[1] * 100.0f + 0.5f)); SET_PHYSICS_KEY_VALUE(ed, "sdt", buf);
	Q_snprintf(buf, sizeof(buf), "%%d", (int)(v[2] * 100.0f + 0.5f)); SET_PHYSICS_KEY_VALUE(ed, "sdc", buf);
	Q_snprintf(buf, sizeof(buf), "%%.3g", v[3]); SET_PHYSICS_KEY_VALUE(ed, "sdb", buf);
	Q_snprintf(buf, sizeof(buf), "%%.3g", v[4]); SET_PHYSICS_KEY_VALUE(ed, "sdm", buf);
	Q_snprintf(buf, sizeof(buf), "%%.3g", v[5]); SET_PHYSICS_KEY_VALUE(ed, "sdf", buf);
	Q_snprintf(buf, sizeof(buf), "%%.3g", v[6]); SET_PHYSICS_KEY_VALUE(ed, "sde", buf);
	Q_snprintf(buf, sizeof(buf), "%%.3g", v[7]); SET_PHYSICS_KEY_VALUE(ed, "sds", buf);
}
// %(M)s ------------------------------------------------------------------------------------------
'''


def patch_pm(s, where):
    """adds the slide code to a pm_shared.cpp text (server or client), returns the new text"""
    if MARK in s:
        print('already patched:', where)
        return None

    # 1. helpers before PM_Friction
    m = re.search(r'\nvoid\s+PM_Friction\s*\(\s*\)', s)
    if not m:
        FAILED.append(where + ': PM_Friction not found')
        return None
    s = s[:m.start()] + '\n' + (PM_BLOCK % {'M': MARK}).rstrip('\n') + '\n' + s[m.start():]

    # 2. less friction while sliding
    m = re.search(r'\n([ \t]*)friction\s*\*=\s*pmove->friction\s*;[^\n]*\n', s)
    if not m:
        FAILED.append(where + ': "friction *= pmove->friction;" not found')
        return None
    i = m.group(1)
    s = s[:m.end()] + '\n%s// %s almost no friction while sliding\n%sif (PM_SlideActive())\n%s\tfriction *= SLIDE_FRICTION;\n' % (i, MARK, i, i) + s[m.end():]

    # 3. PM_Duck: start / stop the slide (after the "prevent duck" block)
    m = re.search(r'\n([ \t]*)if\s*\(\s*pmove->dead\s*\|\|\s*\(\s*!\s*\(\s*pmove->cmd\.buttons\s*&\s*IN_DUCK\s*\)\s*&&\s*!\s*pmove->bInDuck', s)
    if not m:
        FAILED.append(where + ': PM_Duck "if (pmove->dead || (!(pmove->cmd.buttons & IN_DUCK) && !pmove->bInDuck" not found')
        return None
    i = m.group(1)
    s = s[:m.start()] + '\n%s// %s run + duck = slide\n%sPM_SlideCheck(duckpressed);\n' % (i, MARK, i) + s[m.start():]

    # 4. PM_Duck: a slide ducks at once (no 0.4 s duck time)
    m = re.search(r'\(\s*\(\s*pmove->flDuckTime\s*/\s*1000\.0\s*\)\s*<=\s*\(\s*1\.0\s*-\s*TIME_TO_DUCK\s*\)\s*\)\s*\|\|\s*pmove->onground\s*==\s*-1\s*\)', s)
    if not m:
        FAILED.append(where + ': PM_Duck "(1.0 - TIME_TO_DUCK)) || pmove->onground == -1)" not found')
        return None
    s = s[:m.end() - 1] + ' || PM_SlideActive() /* %s */)' % MARK + s[m.end():]

    # 5. PM_ReduceTimers: count the slide time down
    m = re.search(r'\nvoid\s+PM_ReduceTimers\s*\(\s*\)\s*\n\{[^\n]*\n', s)
    if not m:
        FAILED.append(where + ': PM_ReduceTimers not found')
        return None
    s = s[:m.end()] + '\tPM_SlideReduceTimer(); // %s\n\n' % MARK + s[m.end():]

    if s.count('PM_SlideCheck(duckpressed)') != 1:
        FAILED.append(where + ': PM_Duck found more than once?')
        return None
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
        if s is not None and not FAILED:
            write(p, s)
            print('patched:', p)
        return

    root = sys.argv[1] if len(sys.argv) > 1 else '3rdparty/ReGameDLL_CS'
    rp = lambda *a: os.path.join(root, 'regamedll', *a)
    out = {}

    # 1. pm_shared.cpp (server movement)
    p = rp('pm_shared', 'pm_shared.cpp')
    s = patch_pm(read(p), 'pm_shared/pm_shared.cpp')
    if s is not None:
        out[p] = s

    # 2. game.cpp: cvar mp_slide
    p = rp('dlls', 'game.cpp')
    s = read(p)
    if MARK in s:
        print('already patched: dlls/game.cpp')
    else:
        m = re.search(r'\ncvar_t\s+fraglimit\s*=[^\n]*\n', s)
        m2 = re.search(r'\n([ \t]*)CVAR_REGISTER\s*\(\s*&fraglimit\s*\)\s*;[^\n]*\n', s)
        if not m or not m2:
            FAILED.append('game.cpp: fraglimit cvar not found')
        else:
            reg = ''.join('%sCVAR_REGISTER(&%s); // %s\n' % (m2.group(1), v, MARK) for v, n, d, c in SLIDE_CVARS)
            decl = ''.join('cvar_t %s = { "%s", "%s", FCVAR_SERVER, 0.0f, nullptr }; // %s %s\n' % (v, n, d, MARK, c) for v, n, d, c in SLIDE_CVARS)
            s = s[:m2.end()] + reg + s[m2.end():]
            s = s[:m.end()] + decl + s[m.end():]
            out[p] = s

    # 3. player.cpp: physinfo key "sld" on spawn
    p = rp('dlls', 'player.cpp')
    s = read(p)
    if MARK in s:
        print('already patched: dlls/player.cpp')
    else:
        m = re.search(r'\n([ \t]*)SET_PHYSICS_KEY_VALUE\s*\(\s*edict\s*\(\s*\)\s*,\s*"hl"\s*,\s*"1"\s*\)\s*;[^\n]*\n', s)
        if not m:
            FAILED.append('player.cpp: SET_PHYSICS_KEY_VALUE(edict(), "hl", "1") not found')
        else:
            i = m.group(1)
            s = s[:m.end()] + '%sSlide_PhysInfo(this, true); // %s\n' % (i, MARK) + s[m.end():]
            m = re.search(r'void\s+EXT_FUNC\s+CBasePlayer::__API_HOOK\(PostThink\)\(\)\s*\{[^\n]*\n', s)
            if not m:
                FAILED.append('player.cpp: PostThink not found')
            else:
                s = s[:m.end()] + '\tSlide_PhysInfo(this, false); // %s mp_slide_* changed in the console: send the new numbers\n' % MARK + s[m.end():]
            m = re.search(r'#include\s+"precompiled\.h"[^\n]*\n', s)
            if not m:
                FAILED.append('player.cpp: #include "precompiled.h" not found')
            else:
                s = s[:m.end()] + (PHYSINFO_CODE % {'M': MARK}) + s[m.end():]
                out[p] = s

    if FAILED:
        for f in FAILED:
            print('ERROR:', f)
        print('NOTHING written')
        sys.exit(1)

    for p, s in out.items():
        write(p, s)
        print('patched:', os.path.relpath(p, root))


main()
