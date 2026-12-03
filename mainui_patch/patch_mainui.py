#!/usr/bin/env python3
# Patches the mainui_cpp submodule (the menu) before the build:
#   ui_text_buttons 1  - the menu buttons are written with the menu font instead of the
#                        pictures of gfx/shell/btns_main.bmp (default 1)
#   ui_font "<file>"   - a .ttf font file for all menu text, e.g. "gfx/fonts/myfont.ttf"
#                        (empty = the normal menu font)
# The changes are found by searching the code (not exact lines), so they keep working when
# the mainui_cpp version changes a little.
# Usage: python3 mainui_patch/patch_mainui.py 3rdparty/mainui_cpp
import os
import re
import sys

root = sys.argv[1] if len(sys.argv) > 1 else '3rdparty/mainui_cpp'
MARK = '[cs16-textmenu]'

CVAR_EXPR = 'EngFuncs::GetCvarFloat( "ui_text_buttons" ) != 0.0f'
REGISTER = ('EngFuncs::CvarRegister( "ui_text_buttons", "1", FCVAR_ARCHIVE ); '
            'EngFuncs::CvarRegister( "ui_font", "", FCVAR_ARCHIVE );')


def read(path):
    with open(path, 'r', encoding='utf-8', errors='surrogateescape', newline='') as f:
        return f.read()


def write(path, s):
    with open(path, 'w', encoding='utf-8', errors='surrogateescape', newline='') as f:
        f.write(s)


def cpp_files():
    for d, _, files in os.walk(root):
        if '.git' in d:
            continue
        for n in files:
            if n.endswith('.cpp'):
                yield os.path.join(d, n)


# ---- 1. text buttons: every "uiStatic.renderPicbuttonText = <expr>;" also looks at ui_text_buttons
assign = re.compile(r'(uiStatic\.renderPicbuttonText\s*=)(?!=)\s*([^;]+);')
total = 0

for path in cpp_files():
    s = read(path)

    if MARK in s and 'ui_text_buttons' in s:
        print('already patched:', os.path.relpath(path, root))
        total += 1
        continue

    n = len(assign.findall(s))

    if not n:
        continue

    # the value from gameinfo is kept in a variable of this file, so it can be used again later
    # (the original expression may use local variables that only exist where it is)
    s = assign.sub(lambda m: '{ /* %s */ %s g_cs16GameinfoText = ( %s ) ? true : false; %s g_cs16GameinfoText || %s; }'
                   % (MARK, REGISTER, m.group(2).strip(), m.group(1), CVAR_EXPR), s)

    includes = list(re.finditer(r'^[ \t]*#[ \t]*include[^\n]*\n', s, re.M))
    pos = includes[-1].end() if includes else 0
    s = s[:pos] + '\n// %s text from gameinfo (GFL_RENDER_PICBUTTON_TEXT)\nstatic bool g_cs16GameinfoText = false;\n' % MARK + s[pos:]

    # read it again before the button pictures are loaded (config.cfg comes after UI_Init)
    load = re.compile(r'(\n([ \t]*)uiStatic\.btns\.LoadBmpButtons\s*\(\s*\)\s*;)')
    if load.search(s):
        s = load.sub(lambda m: '\n%s/* %s */ uiStatic.renderPicbuttonText = g_cs16GameinfoText || %s;%s'
                     % (m.group(2), MARK, CVAR_EXPR, m.group(1)), s, count=1)

    write(path, s)
    total += n
    print('patched (text buttons):', os.path.relpath(path, root), n, 'place(s)')

if total == 0:
    sys.exit('mainui patch FAILED: "uiStatic.renderPicbuttonText =" was not found in any .cpp file of ' + root)

# ---- 2. ui_font: custom .ttf for the menu text
font_fn = re.compile(r'(bool\s+CFontManager::FindFontDataFile\s*\(\s*const\s+char\s*\*\s*(\w+)[^)]*?char\s*\*\s*(\w+)\s*,\s*size_t\s+(\w+)\s*\)\s*\{)')
patched_font = False

for path in cpp_files():
    s = read(path)
    m = font_fn.search(s)

    if not m:
        continue

    if 'ui_font' in s:
        print('already patched:', os.path.relpath(path, root))
        patched_font = True
        break

    name, out, size = m.group(2), m.group(3), m.group(4)
    code = ('\n\t// %s custom font for the menu text: ui_font "gfx/fonts/xxx.ttf"\n'
            '\tif( !strcmp( %s, "Trebuchet MS" ))\n\t{\n'
            '\t\tconst char *custom = EngFuncs::GetCvarString( "ui_font" );\n\n'
            '\t\tif( custom && custom[0] )\n\t\t{\n'
            '\t\t\tint len = 0;\n'
            '\t\t\tbyte *data = EngFuncs::COM_LoadFile( custom, &len );\n\n'
            '\t\t\tif( data )\n\t\t\t{\n'
            '\t\t\t\tEngFuncs::COM_FreeFile( data );\n'
            '\t\t\t\tQ_strncpy( %s, custom, %s );\n'
            '\t\t\t\treturn true;\n\t\t\t}\n\t\t}\n\t}\n') % (MARK, name, out, size)
    s = s[:m.end()] + code + s[m.end():]
    write(path, s)
    patched_font = True
    print('patched (ui_font):', os.path.relpath(path, root))
    break

if not patched_font:
    print('WARNING: CFontManager::FindFontDataFile not found, ui_font will not work (text buttons still do)')
