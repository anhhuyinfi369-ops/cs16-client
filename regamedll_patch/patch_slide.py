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
#               1/100 s left of slide + cooldown, > 50 = sliding
#   - on/off  : physinfo key "sld" = 1 (server cvar mp_slide 1/0, applied on spawn); a client
#               on a server without this patch never slides (no key = no prediction error)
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
#define SLIDE_TIME          75.0f   // 0.75 s of sliding
#define SLIDE_COOLDOWN      50.0f   // 0.5 s before the next slide
#define SLIDE_START_RATIO   0.75f   // must run at >= 75%% of the max speed ...
#define SLIDE_START_MIN     140.0f  // ... and at least this fast
#define SLIDE_END_RATIO     0.36f   // stops when slower than this part of the max speed
#define SLIDE_BOOST         1.25f   // speed x1.25 when the slide starts
#define SLIDE_BOOST_MAX     1.35f   // but at most 1.35 x max speed
#define SLIDE_FRICTION      0.22f   // ground friction x0.22 while sliding
#define SLIDE_KEY_MIN       1.0f    // slide key: slides when moving faster than this
#define IN_SLIDE            IN_ALT1 // slide key bit (client: +slide / +truot)

int PM_SlideAllowed()
{
	const char *v = pmove->PM_Info_ValueForKey(pmove->physinfo, "sld");
	return (v && v[0] == '1') ? 1 : 0;
}

int PM_SlideActive()
{
	return (pmove->fuser1 > SLIDE_COOLDOWN) ? 1 : 0;
}

static void PM_SlideStop()
{
	if (pmove->fuser1 > SLIDE_COOLDOWN)
		pmove->fuser1 = SLIDE_COOLDOWN;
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

	if (newspeed > maxspeed * SLIDE_BOOST_MAX)
		newspeed = maxspeed * SLIDE_BOOST_MAX;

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
            s = (s[:m2.end()] + '%sCVAR_REGISTER(&slide_allow); // %s\n' % (m2.group(1), MARK) + s[m2.end():])
            s = (s[:m.end()] + 'cvar_t slide_allow = { "mp_slide", "1", FCVAR_SERVER, 0.0f, nullptr }; // %s 1 = run + duck slides\n' % MARK + s[m.end():])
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
            s = s[:m.end()] + '%sSET_PHYSICS_KEY_VALUE(edict(), "sld", (slide_allow.value > 0.0f) ? "1" : "0"); // %s\n' % (i, MARK) + s[m.end():]
            m = re.search(r'#include\s+"precompiled\.h"[^\n]*\n', s)
            if not m:
                FAILED.append('player.cpp: #include "precompiled.h" not found')
            else:
                s = s[:m.end()] + '\nextern cvar_t slide_allow; // %s mp_slide (game.cpp)\n' % MARK + s[m.end():]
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
