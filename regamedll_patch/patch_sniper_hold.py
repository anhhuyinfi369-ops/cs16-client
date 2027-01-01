#!/usr/bin/env python3
"""Hold the fire button to aim, let go to fire (client: cl_dll/sniper_hold.cpp).

A player with "cl_sniper_hold 1" (sent by the client in the userinfo) gets his scope closed right
after the shot: AWP and Scout do not open it again after the bolt, G3SG1 and SG550 close it too.
Everybody else, and the bots, play as before.

usage: python3 patch_sniper_hold.py <ReGameDLL_CS folder>
"""
import os
import re
import sys

MARK = '[sniperhold]'
HELPER = '''
// %s the player aims by holding the fire button: no scope after the shot
static void SniperHold_Shot(CBasePlayer *pPlayer)
{
	const char *hold = GET_KEY_VALUE(GET_INFO_BUFFER(pPlayer->edict()), "cl_sniper_hold");
	if (!hold || atoi(hold) == 0)
		return;

	pPlayer->m_bResumeZoom = false;
	pPlayer->m_iFOV = pPlayer->pev->fov = DEFAULT_FOV;
	pPlayer->ResetMaxSpeed();
}
''' % MARK


def main():
    root = sys.argv[1] if len(sys.argv) > 1 else '3rdparty/ReGameDLL_CS'
    out = {}
    for gun in ('awp', 'scout', 'g3sg1', 'sg550'):
        p = os.path.join(root, 'regamedll', 'dlls', 'wpn_shared', 'wpn_%s.cpp' % gun)
        with open(p, encoding='utf-8', errors='surrogateescape', newline='') as f:
            raw = f.read()
        if MARK in raw:
            print('already patched:', p)
            continue
        s = raw.replace('\r\n', '\n')
        # the time of the next shot is set once, after the bullet has left
        s, n = re.subn(r'\n([ \t]*)(m_flNextPrimaryAttack\s*=\s*(?:m_flNextSecondaryAttack\s*=\s*)?GetNextAttackDelay\(flCycleTime\);[^\n]*\n)',
                       lambda m: '\n%s%s%sSniperHold_Shot(m_pPlayer); // %s\n' % (m.group(1), m.group(2), m.group(1), MARK), s)
        s, k = re.subn(r'(#include\s+"precompiled\.h"[^\n]*\n)', lambda m: m.group(1) + HELPER, s, count=1)
        if n != 1 or k != 1:
            sys.exit('sniper hold patch FAILED: wpn_%s.cpp (%d shots, %d includes)' % (gun, n, k))
        out[p] = s.replace('\n', '\r\n') if '\r\n' in raw else s
    for p, s in out.items():
        with open(p, 'w', encoding='utf-8', errors='surrogateescape', newline='') as f:
            f.write(s)
        print('patched:', p)
    print('sniper hold patch done')


main()
