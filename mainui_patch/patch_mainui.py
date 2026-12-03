#!/usr/bin/env python3
# Patches the mainui_cpp submodule (the menu) before the build:
#   ui_text_buttons 1  - the menu buttons are written with the menu font instead of the
#                        pictures of gfx/shell/btns_main.bmp (default 1)
#   ui_font "<file>"   - a .ttf font file for all menu text, e.g. "gfx/fonts/myfont.ttf"
#                        (empty = the normal font gfx/fonts/FiraSans-Regular.ttf)
# Usage: python3 mainui_patch/patch_mainui.py 3rdparty/mainui_cpp
import os
import sys

root = sys.argv[1] if len(sys.argv) > 1 else '3rdparty/mainui_cpp'
MARK = '[cs16-textmenu]'


def patch(rel, pairs):
    path = os.path.join(root, rel)
    with open(path, 'r', encoding='utf-8', errors='surrogateescape', newline='') as f:
        s = f.read()
    if MARK in s:
        print('already patched:', rel)
        return
    crlf = '\r\n' in s
    t = s.replace('\r\n', '\n')
    for old, new in pairs:
        if t.count(old) != 1:
            sys.exit('mainui patch FAILED in %s, text not found:\n%s' % (rel, old))
        t = t.replace(old, new, 1)
    if crlf:
        t = t.replace('\n', '\r\n')
    with open(path, 'w', encoding='utf-8', errors='surrogateescape', newline='') as f:
        f.write(t)
    print('patched:', rel)


patch('BaseMenu.cpp', [
    ('\tuiStatic.renderPicbuttonText = gMenu.m_gameinfo.flags & GFL_RENDER_PICBUTTON_TEXT;\n',
     '\t// ' + MARK + ' ui_text_buttons 1: the menu buttons are written with the menu font\n'
     '\t// instead of the pictures of gfx/shell/btns_main.bmp; ui_font: .ttf file for the menu text\n'
     '\tEngFuncs::CvarRegister( "ui_text_buttons", "1", FCVAR_ARCHIVE );\n'
     '\tEngFuncs::CvarRegister( "ui_font", "", FCVAR_ARCHIVE );\n'
     '\tuiStatic.renderPicbuttonText = ( gMenu.m_gameinfo.flags & GFL_RENDER_PICBUTTON_TEXT ) ||\n'
     '\t\tEngFuncs::GetCvarFloat( "ui_text_buttons" ) != 0.0f;\n'),
    ('\t// load all menu buttons\n\tuiStatic.btns.LoadBmpButtons();\n',
     '\t// ' + MARK + ' read again: config.cfg is executed after UI_Init\n'
     '\tuiStatic.renderPicbuttonText = ( gMenu.m_gameinfo.flags & GFL_RENDER_PICBUTTON_TEXT ) ||\n'
     '\t\tEngFuncs::GetCvarFloat( "ui_text_buttons" ) != 0.0f;\n\n'
     '\t// load all menu buttons\n\tuiStatic.btns.LoadBmpButtons();\n'),
])

patch('font/FontManager.cpp', [
    ('\tif( !strcmp( name, "Trebuchet MS" ))\n\t{\n\t\tQ_strncpy( dataFile, "gfx/fonts/FiraSans-Regular.ttf", dataFileChars );\n',
     '\tif( !strcmp( name, "Trebuchet MS" ))\n\t{\n'
     '\t\t// ' + MARK + ' custom font for the menu text: ui_font "gfx/fonts/xxx.ttf"\n'
     '\t\tconst char *custom = EngFuncs::GetCvarString( "ui_font" );\n\n'
     '\t\tif( custom && custom[0] )\n\t\t{\n'
     '\t\t\tint len = 0;\n'
     '\t\t\tbyte *data = EngFuncs::COM_LoadFile( custom, &len );\n\n'
     '\t\t\tif( data )\n\t\t\t{\n'
     '\t\t\t\tEngFuncs::COM_FreeFile( data );\n'
     '\t\t\t\tQ_strncpy( dataFile, custom, dataFileChars );\n'
     '\t\t\t\treturn true;\n\t\t\t}\n\t\t}\n\n'
     '\t\tQ_strncpy( dataFile, "gfx/fonts/FiraSans-Regular.ttf", dataFileChars );\n'),
])
