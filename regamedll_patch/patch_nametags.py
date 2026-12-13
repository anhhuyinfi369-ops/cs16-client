#!/usr/bin/env python3
# [nametags] Patches the ReGameDLL_CS submodule (server) for the name tags of the client
# ("[BOT] Name" / "[PLAYER] Name" above every player, seen through walls).
#
# A normal server only sends the players that are near you (in the "PVS" of the map):
# a player far away behind many walls is not sent, so the client cannot know where he is
# and cannot draw his name. With this patch the server always sends every living player.
#
# Cvar: mp_nametags_all 1 (default) = send all players to everybody
#                       0 = normal (only players in the PVS)
#
# Run after patch_regamedll.py (the order with patch_giant.py does not matter):
#   python3 regamedll_patch/patch_nametags.py 3rdparty/ReGameDLL_CS
import os
import re
import sys

root = sys.argv[1] if len(sys.argv) > 1 else '3rdparty/ReGameDLL_CS'
MARK = '[nametags]'
FAILED = []


def path(*p):
    return os.path.join(root, 'regamedll', *p)


def read(p):
    with open(p, 'r', encoding='utf-8', errors='surrogateescape', newline='') as f:
        s = f.read()
    return s, '\r\n' in s


def write(p, s, crlf):
    if crlf:
        s = s.replace('\n', '\r\n')
    with open(p, 'w', encoding='utf-8', errors='surrogateescape', newline='') as f:
        f.write(s)


# ---- 1. game.cpp: cvar mp_nametags_all
p = path('dlls', 'game.cpp')
s, crlf = read(p)
s = s.replace('\r\n', '\n')
if MARK in s:
    print('already patched: dlls/game.cpp')
else:
    m = re.search(r'\ncvar_t\s+fraglimit\s*=[^\n]*\n', s)
    m2 = re.search(r'\n([ \t]*)CVAR_REGISTER\s*\(\s*&fraglimit\s*\)\s*;[^\n]*\n', s)
    if not m or not m2:
        FAILED.append('game.cpp: fraglimit cvar not found')
    else:
        s = (s[:m.end()]
             + 'cvar_t nametags_all = { "mp_nametags_all", "1", FCVAR_SERVER, 1.0f, nullptr }; // %s send all players (name tags through walls)\n' % MARK
             + s[m.end():m2.end()]
             + '%sCVAR_REGISTER(&nametags_all); // %s\n' % (m2.group(1), MARK)
             + s[m2.end():])
        write(p, s, crlf)
        print('patched (mp_nametags_all): dlls/game.cpp')

# ---- 2. client.cpp: AddToFullPack sends every player when mp_nametags_all is 1
p = path('dlls', 'client.cpp')
s, crlf = read(p)
s = s.replace('\r\n', '\n')
if MARK in s:
    print('already patched: dlls/client.cpp')
else:
    fn = re.search(r'BOOL\s+EXT_FUNC\s+AddToFullPack\s*\([^)]*\)\s*\{', s)
    if not fn:
        FAILED.append('client.cpp: AddToFullPack not found')
    else:
        # the PVS test: "if (ent != host) { if (!CheckEntityRecentlyInPVS(..."
        pv = re.compile(r'if\s*\(\s*ent\s*!=\s*host\s*\)(\s*\{\s*if\s*\(\s*!\s*CheckEntityRecentlyInPVS)')
        m = pv.search(s, fn.end())
        if not m:
            FAILED.append('client.cpp: PVS test in AddToFullPack not found')
        else:
            s = (s[:m.start()]
                 + 'if (ent != host && !(player && nametags_all.value != 0.0f && ent->v.deadflag == DEAD_NO)) /* %s */' % MARK
                 + m.group(1) + s[m.end():])
            # declaration of the cvar before the function
            s = s[:fn.start()] + 'extern cvar_t nametags_all; // %s game.cpp\n\n' % MARK + s[fn.start():]
            write(p, s, crlf)
            print('patched (all players sent): dlls/client.cpp')

if FAILED:
    sys.exit('nametags patch FAILED: ' + '; '.join(FAILED))
print('nametags patch done')
