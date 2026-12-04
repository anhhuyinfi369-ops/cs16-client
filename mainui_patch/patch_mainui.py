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

# ---- 3. simpler main menu: no "Load Game", "View Readme", "Previews";
#         "Training Room" becomes "Create Game" (the menu to choose a map and start a game)
main_path = os.path.join(root, 'menus', 'Main.cpp')

if not os.path.exists(main_path):
    print('WARNING: menus/Main.cpp not found, main menu not changed')
else:
    s = read(main_path)

    if MARK in s:
        print('already patched: menus/Main.cpp')
    else:
        ok = True

        # a) the Training Room button opens the Create Game menu
        last = None
        for m in re.finditer(r'\n[ \t]*hazardCourse\.onReleased\s*=[^;]*;', s):
            last = m

        if last:
            add = ('\n\t// %s "Training Room" -> "Create Game"\n'
                   '\thazardCourse.SetNameAndStatus( "Create Game", "Choose a map and start a game with bots." );\n'
                   '\thazardCourse.onReleasedClActive = UI_CreateGame_Menu;\n'
                   '\thazardCourse.onReleased = UI_CreateGame_Menu;\n') % MARK
            s = s[:last.end()] + add + s[last.end():]
        else:
            ok = False
            print('WARNING: hazardCourse.onReleased not found, Training Room not changed')

        # b) at the end of VidInit: hide the removed buttons and place the others again
        m = re.search(r'void\s+CMenuMain::VidInit\s*\(([^)]*)\)\s*\{', s)

        if m:
            depth = 0
            i = m.end() - 1
            end = -1

            while i < len(s):
                if s[i] == '{':
                    depth += 1
                elif s[i] == '}':
                    depth -= 1
                    if depth == 0:
                        end = i
                        break
                i += 1

            if end > 0:
                layout = '''
	// %s simpler main menu: Load Game, View Readme and Previews are hidden, the other
	// buttons are placed again from the bottom without gaps
	{
		const int cs_hoff = ( 70 / 640.0 ) * 1024.0;
		const int cs_gap = (( 404 - 373 ) / 480.0 ) * 768.0;
		const bool cs_single = gpGlobals->maxClients < 2;
		int cs_y = ( 404 / 480.0 ) * 768.0 + cs_gap; // where Quit always was

		saveRestore.SetVisibility( false );
		readme.SetVisibility( false );
		previews.SetVisibility( false );

		quit.SetCoord( cs_hoff, cs_y ); cs_y -= cs_gap;

		if( EngFuncs::GetCvarFloat( "host_allow_changegame" ))
		{
			customGame.SetCoord( cs_hoff, cs_y ); cs_y -= cs_gap;
		}

		multiPlayer.SetCoord( cs_hoff, cs_y ); cs_y -= cs_gap;
		configuration.SetCoord( cs_hoff, cs_y ); cs_y -= cs_gap;
		hazardCourse.SetCoord( cs_hoff, cs_y ); cs_y -= cs_gap;

		if( connected )
		{
			resumeGame.SetCoord( cs_hoff, cs_y ); cs_y -= cs_gap;

			if( !cs_single )
			{
				disconnect.SetCoord( cs_hoff, cs_y ); cs_y -= cs_gap;
			}
		}

		console.SetCoord( cs_hoff, cs_y );
	}
''' % MARK
                # the parameter that tells if a game is running (named "connected" in mainui)
                pm = re.match(r'\s*bool\s+(\w+)\s*$', m.group(1))
                layout = layout.replace('if( connected )', 'if( %s )' % (pm.group(1) if pm else 'CL_IsActive()'))
                s = s[:end] + layout + s[end:]
            else:
                ok = False
        else:
            ok = False
            print('WARNING: CMenuMain::VidInit not found, buttons not hidden')

        write(main_path, s)
        print('patched (main menu):', 'menus/Main.cpp', '' if ok else '(partly)')

# ---- 4. [cs16-advmenu] "Advanced Settings" window for the new commands
#         - copies mainui_patch/menus/AdvancedSettings.cpp into mainui_cpp/menus/
#         - Configuration menu gets an "Advanced Settings" button (console: menu_advsettings)
#         - the menu fonts get the Vietnamese letters (the window can be shown in Vietnamese)
import shutil

ADV = '[cs16-advmenu]'
here = os.path.dirname(os.path.abspath(__file__))
adv_src = os.path.join(here, 'menus', 'AdvancedSettings.cpp')

if not os.path.exists(adv_src):
    print('NOTE: mainui_patch/menus/AdvancedSettings.cpp not found, Advanced Settings window skipped')
else:
    shutil.copyfile(adv_src, os.path.join(root, 'menus', 'AdvancedSettings.cpp'))
    print('copied: menus/AdvancedSettings.cpp')

    # a) button in the Configuration menu
    cfg_path = os.path.join(root, 'menus', 'Configuration.cpp')
    if not os.path.exists(cfg_path):
        print('WARNING: menus/Configuration.cpp not found, open the window with the console command menu_advsettings')
    else:
        s = read(cfg_path)
        if ADV in s:
            print('already patched: menus/Configuration.cpp')
        else:
            btn = ('\n%s// %s\n%sAddButton( "Advanced Settings", "Shadows, ragdoll, flashlight, legs, minimap and more.",\n'
                   '%s\tPC_GAME_OPTIONS, UI_AdvSettings_Menu, QMF_NOTIFY );')
            m = re.search(r'\n([ \t]*)AddButton\s*\(\s*L\s*\(\s*"Done"\s*\)', s)
            if not m:
                allb = list(re.finditer(r'\n([ \t]*)AddButton\s*\(', s))
                m = allb[-1] if allb else None
            if not m:
                print('WARNING: no AddButton in Configuration.cpp, open the window with menu_advsettings')
            else:
                ind = m.group(1)
                s = s[:m.start()] + btn % (ind, ADV, ind, ind) + s[m.start():]
                includes = list(re.finditer(r'^[ \t]*#[ \t]*include[^\n]*\n', s, re.M))
                pos = includes[-1].end() if includes else 0
                s = s[:pos] + '\nvoid UI_AdvSettings_Menu( void ); // %s\n' % ADV + s[pos:]
                write(cfg_path, s)
                print('patched (Advanced Settings button): menus/Configuration.cpp')

    # a2) create the cvars of the window when the menu starts (before config.cfg),
    #     the client creates many of them only when a map is loaded
    for path in cpp_files():
        s = read(path)
        m = re.search(r'\n([ \t]*)g_FontMgr\s*=\s*new\s+CFontManager', s)
        if not m:
            continue
        if 'Adv_RegisterCvarsGlobal' in s:
            print('already patched:', os.path.relpath(path, root))
        else:
            ind = m.group(1)
            add = ('\n%s// %s cvars of the Advanced Settings window\n'
                   '%s{ extern void Adv_RegisterCvarsGlobal( void ); Adv_RegisterCvarsGlobal(); }') % (ind, ADV, ind)
            s = s[:m.start()] + add + s[m.start():]
            write(path, s)
            print('patched (register cvars at start):', os.path.relpath(path, root))
        break

    # b) Vietnamese letters in the menu fonts
    done_font = False
    for path in cpp_files():
        s = read(path)
        m = re.search(r'\n([ \t]*)\{\s*0x0400\s*,\s*0x045F\s*,\s*NULL\s*,\s*0\s*\}\s*,[^\n]*', s)
        if not m:
            continue
        if ADV in s:
            print('already patched:', os.path.relpath(path, root))
        else:
            ind = m.group(1)
            add = ('\n%s{ 0x01A0, 0x01B0, NULL, 0 }, // %s Vietnamese (o, u with horn)'
                   '\n%s{ 0x1EA0, 0x1EF9, NULL, 0 }, // %s Vietnamese (latin extended additional)') % (ind, ADV, ind, ADV)
            s = s[:m.end()] + add + s[m.end():]
            write(path, s)
            print('patched (Vietnamese font letters):', os.path.relpath(path, root))
        done_font = True
        break
    if not done_font:
        print('WARNING: font character ranges not found, use English in the window (ui_adv_lang 1)')

# ---- 5. [cs16-pcmenu] main menu in the style of CS 1.6 PC (Steam / VGUI2)
#         - copies menus/PCScheme.h, PCScheme.cpp, PCMainMenu.cpp
#         - Main.cpp: the original menu becomes UI_ClassicMain_Menu (ui_pcmenu 0)
#         - fonts: "pc_<name>" means gfx/fonts/<name>.ttf
PCM = '[cs16-pcmenu]'
pcm_files = ['PCScheme.h', 'PCScheme.cpp', 'PCMainMenu.cpp']
pcm_ok = all(os.path.exists(os.path.join(here, 'menus', f)) for f in pcm_files)

main_path = os.path.join(root, 'menus', 'Main.cpp')
if not pcm_ok:
    print('NOTE: PC menu files not found in mainui_patch/menus, PC style menu skipped')
elif not os.path.exists(main_path):
    print('WARNING: menus/Main.cpp not found, PC style menu skipped')
else:
    s = read(main_path)
    main_done = PCM in s
    if not main_done:
        m = re.search(r'ADD_MENU\s*\(\s*menu_main\s*,\s*CMenuMain\s*,\s*UI_Main_Menu\s*\)', s)
        if not m:
            print('WARNING: ADD_MENU( menu_main ... ) not found in Main.cpp, PC style menu skipped')
        else:
            s = s[:m.start()] + 'ADD_MENU( menu_main, CMenuMain, UI_ClassicMain_Menu ) /* %s */' % PCM + s[m.end():]
            # menu_quit (window close button) goes to the PC menu's dialog when it is used
            s = re.sub(r'menu_main\s*->\s*QuitDialogCb\s*\(\s*\)\s*;',
                       'if( !UI_PCMain_QuitDialog( )) menu_main->QuitDialogCb(); // %s' % PCM, s)
            includes = list(re.finditer(r'^[ \t]*#[ \t]*include[^\n]*\n', s, re.M))
            pos = includes[-1].end() if includes else 0
            s = s[:pos] + '\nbool UI_PCMain_QuitDialog( void ); // %s\n' % PCM + s[pos:]
            write(main_path, s)
            print('patched (classic menu renamed, PC menu is the main menu): menus/Main.cpp')
            main_done = True
    else:
        print('already patched: menus/Main.cpp')

    if main_done:
        for f in pcm_files:
            shutil.copyfile(os.path.join(here, 'menus', f), os.path.join(root, 'menus', f))
            print('copied: menus/' + f)

        # direct font files for the scheme fonts
        for path in cpp_files():
            s = read(path)
            m = re.search(r'bool\s+CFontManager::FindFontDataFile\s*\([^)]*\)\s*\{', s)
            if not m:
                continue
            if PCM in s:
                print('already patched:', os.path.relpath(path, root))
            else:
                add = ('\n\t// %s "pc_<name>" = gfx/fonts/<name>.ttf (fonts of TrackerScheme.res)\n'
                       '\tif( !strncmp( name, "pc_", 3 ) && name[3] )\n'
                       '\t{\n'
                       '\t\tsnprintf( dataFile, dataFileChars, "gfx/fonts/%%s.ttf", name + 3 );\n'
                       '\t\treturn true;\n'
                       '\t}\n') % PCM
                s = s[:m.end()] + add + s[m.end():]
                write(path, s)
                print('patched (pc_ font files):', os.path.relpath(path, root))
            break
        else:
            print('WARNING: CFontManager::FindFontDataFile not found, PC menu uses the default font')
