#!/usr/bin/env python3
"""
patch_amxx_fix.py - ReGameDLL_CS: fix the crash a few seconds into a map when
AMX Mod X (metamod) plugins are loaded.

Crash (engine.log, 2026-12-21):
    strncpy <- ClientCommand_ <- UTIL_FakeClientCommand (amxmodx) <- engclient_cmd
    <- plugin task (Zombie Plague) <- StartFrame

A plugin sends a fake client command (engclient_cmd / client_cmd on a bot).
CMD_ARGV_(0) can then give NULL: when UseBotArgs is still set but BotArgs[0]
is empty, or when CBasePlayer/CBot::ClientCommand got a NULL command.
ClientCommand_ copied that NULL with Q_strncpy -> SIGSEGV, the game closes.

Same fixes as the Yoriva ReGameDLL fork (used by the patcher with AMXX):
  1. CMD_ARGV_ / CMD_ARGC_: bot args are used only when BotArgs[0] is set,
     otherwise ask the engine (metamod/AMXX hooks included).
  2. ClientCommand_: no command -> return instead of copying NULL.
  3. CBasePlayer::ClientCommand and CBot::ClientCommand: ignore a NULL command.

Usage: python3 regamedll_patch/patch_amxx_fix.py 3rdparty/ReGameDLL_CS
Safe to run more than once (marker [cs16-amxxfix]).
"""
import os
import re
import sys

MARK = "[cs16-amxxfix]"


def read(path):
    with open(path, encoding="utf-8", errors="surrogateescape", newline="") as f:
        return f.read()


def write(path, text):
    with open(path, "w", encoding="utf-8", errors="surrogateescape", newline="") as f:
        f.write(text)


def fail(msg):
    print("patch_amxx_fix: ERROR: " + msg)
    sys.exit(1)


def patch_client(root):
    path = os.path.join(root, "regamedll", "dlls", "client.cpp")
    text = read(path)
    if MARK in text:
        print("client.cpp: already patched")
        return

    # 1) CMD_ARGC_ / CMD_ARGV_
    n_total = 0
    for func in ("CMD_ARGC_", "CMD_ARGV_"):
        pat = re.compile(
            r"(\b" + func + r"\s*\([^)]*\)\s*\{\s*)if\s*\(\s*!\s*UseBotArgs\s*\)",
            re.S)
        text, n = pat.subn(
            r"\1if (!UseBotArgs || !BotArgs[0]) // " + MARK + " no bot command: ask the engine", text, count=1)
        if n != 1:
            fail("client.cpp: %s() not found" % func)
        n_total += n

    # 2) ClientCommand_: NULL command
    pat = re.compile(
        r"([ \t]*)Q_strncpy\s*\(\s*command\s*,\s*CMD_ARGV_\s*\(\s*0\s*\)\s*,\s*sizeof\s*\(?\s*command\s*\)?\s*-\s*1\s*\)\s*;")
    m = pat.search(text)
    if not m:
        fail("client.cpp: Q_strncpy(command, CMD_ARGV_(0), ...) in ClientCommand_ not found")
    ind = m.group(1)
    nl = "\r\n" if "\r\n" in text else "\n"
    new = (ind + "// " + MARK + " a fake command (AMXX engclient_cmd, bots) can have no name\n"
           + ind + "const char *pcmd_amxxfix = CMD_ARGV_(0);\n"
           + ind + "if (!pcmd_amxxfix)\n"
           + ind + "\treturn;\n\n"
           + ind + "Q_strncpy(command, pcmd_amxxfix, sizeof command - 1);").replace("\n", nl)
    text = text[:m.start()] + new + text[m.end():]

    write(path, text)
    print("client.cpp: CMD_ARGC_/CMD_ARGV_ + ClientCommand_ patched")


def patch_botargs(path, func_re, label):
    text = read(path)
    if MARK in text:
        print("%s: already patched" % label)
        return
    nl = "\r\n" if "\r\n" in text else "\n"
    pat = re.compile(r"(" + func_re + r"\s*\(\s*const char \*cmd[^)]*\)\s*\{)(\s*)(BotArgs\[0\]\s*=\s*cmd;)")
    text, n = pat.subn(
        lambda m: m.group(1) + m.group(2) + "if (!cmd) // " + MARK + m.group(2) + "\treturn;" + nl
        + m.group(2) + m.group(3),
        text)
    if n < 1:
        fail("%s: ClientCommand(const char *cmd, ...) not found" % label)
    write(path, text)
    print("%s: %d ClientCommand patched" % (label, n))


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        sys.exit(1)
    root = sys.argv[1]
    if not os.path.isdir(os.path.join(root, "regamedll", "dlls")):
        fail("%s is not a ReGameDLL_CS folder" % root)

    patch_client(root)
    patch_botargs(os.path.join(root, "regamedll", "dlls", "player.cpp"),
                  r"void\s+CBasePlayer::ClientCommand", "player.cpp")
    patch_botargs(os.path.join(root, "regamedll", "game_shared", "bot", "bot.cpp"),
                  r"void\s+CBot::ClientCommand", "bot.cpp")
    print("patch_amxx_fix: done")


if __name__ == "__main__":
    main()
