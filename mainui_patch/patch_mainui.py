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
# register only when missing: the engine puts the default back when an existing
# cvar is registered again (this code runs again on every video mode change)
REGISTER = ('if( !EngFuncs::GetCvarString( "ui_text_buttons" )[0] ) EngFuncs::CvarRegister( "ui_text_buttons", "1", FCVAR_ARCHIVE ); '
            'if( !EngFuncs::GetCvarString( "ui_font" )[0] ) EngFuncs::CvarRegister( "ui_font", "", FCVAR_ARCHIVE );')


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
    # the CSO hands tab was removed: delete its old preview file if an earlier run copied it
    hp_old = os.path.join(root, 'menus', 'PCHandPreview.cpp')
    if os.path.exists(hp_old):
        os.remove(hp_old)
        print('removed: menus/PCHandPreview.cpp')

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
pcm_files = ['PCScheme.h', 'PCScheme.cpp', 'PCMainMenu.cpp', 'PCWindow.h', 'PCWindow.cpp',
             'PCConsole.cpp',  # [cs16-console] console window (ui_console)
             'PCStudio.h', 'PCStudio.cpp', 'PCStudioBuild.cpp', 'PCStudioMap.h', 'PCStudioMap.cpp',
             'PCStudioArt.cpp', 'PCStudioModels.cpp']  # [cs16-studio] map builder (ui_studio)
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

        # menu language: ui_vietnamese 1 = Vietnamese, 2 = Simplified Chinese ([cs16-zh]):
        # built-in strings (PCLang.cpp) put into the dictionary
        lang_src = os.path.join(here, 'menus', 'PCLang.cpp')
        ms_path = os.path.join(root, 'MenuStrings.cpp')
        if os.path.exists(lang_src) and os.path.exists(ms_path):
            shutil.copyfile(lang_src, os.path.join(root, 'menus', 'PCLang.cpp'))
            print('copied: menus/PCLang.cpp')
            s = read(ms_path)
            lang_code = ('\n\n\t// %s menu language (ui_vietnamese 1 = Vietnamese, 2 = Simplified Chinese):\n'
                         '\t// built-in strings, then resource/mainui_<language>.txt if there is one\n'
                         '\tif( EngFuncs::GetCvarFloat( "ui_vietnamese" ) != 0.0f )\n'
                         '\t{\n'
                         '\t\tconst char *pcLangName = EngFuncs::GetCvarFloat( "ui_vietnamese" ) == 2.0f ? "schinese" : "vietnamese";\n'
                         '\t\tchar pcLangFile[64];\n'
                         '\t\tPCLang_InsertBuiltin( Dictionary_Insert );\n'
                         '\t\tsnprintf( pcLangFile, sizeof( pcLangFile ), "resource/mainui_%%s.txt", pcLangName );\n'
                         '\t\tif( EngFuncs::FileExists( pcLangFile ))\n'
                         '\t\t\tLocalize_AddToDictionary( "mainui", pcLangName );\n'
                         '\t}\n') % PCM
            # code of an older run (Vietnamese only): replaced by the new one
            old_code = ('\n\n\t// %s Vietnamese: built-in strings, then resource/mainui_vietnamese.txt if there is one\n'
                        '\tif( EngFuncs::GetCvarFloat( "ui_vietnamese" ) != 0.0f )\n'
                        '\t{\n'
                        '\t\tPCLang_InsertBuiltin( Dictionary_Insert );\n'
                        '\t\tif( EngFuncs::FileExists( "resource/mainui_vietnamese.txt" ))\n'
                        '\t\t\tLocalize_AddToDictionary( "mainui", "vietnamese" );\n'
                        '\t}\n') % PCM
            if 'schinese' in s:
                print('already patched: MenuStrings.cpp (menu language)')
            elif old_code in s:
                s = s.replace(old_code, lang_code)
                write(ms_path, s)
                print('patched (Vietnamese -> Vietnamese + Chinese): MenuStrings.cpp')
            elif 'PCLang_InsertBuiltin' in s:
                print('WARNING: MenuStrings.cpp has an unknown version of the language code, Chinese file resource/mainui_schinese.txt not loaded')
            else:
                m = re.search(r'UI_InitAliasStrings\s*\(\s*\)\s*;', s)
                if m:
                    s = s[:m.start()] + m.group(0) + lang_code + s[m.end():]
                    includes = list(re.finditer(r'^[ \t]*#[ \t]*include[^\n]*\n', s, re.M))
                    pos = includes[-1].end() if includes else 0
                    s = s[:pos] + 'void PCLang_InsertBuiltin( void (*insert)( const char *key, const char *value )); // %s\n' % PCM + s[pos:]
                    write(ms_path, s)
                    print('patched (menu language): MenuStrings.cpp')
                else:
                    print('WARNING: UI_InitAliasStrings() not found in MenuStrings.cpp, menu language skipped')

        # Create Server window: the old page becomes UI_ClassicCreateGame_Menu
        cg_src = os.path.join(here, 'menus', 'PCCreateServer.cpp')
        cg_path = os.path.join(root, 'menus', 'CreateGame.cpp')
        if os.path.exists(cg_src) and os.path.exists(cg_path):
            s = read(cg_path)
            ok = PCM in s
            if not ok:
                m = re.search(r'ADD_MENU\s*\(\s*menu_creategame\s*,\s*CMenuCreateGame\s*,\s*UI_CreateGame_Menu\s*\)', s)
                if m:
                    s = s[:m.start()] + 'ADD_MENU( menu_creategame, CMenuCreateGame, UI_ClassicCreateGame_Menu ) /* %s */' % PCM + s[m.end():]
                    write(cg_path, s)
                    print('patched (old page renamed): menus/CreateGame.cpp')
                    ok = True
                else:
                    print('WARNING: ADD_MENU( menu_creategame ... ) not found, PC Create Server window skipped')
            else:
                print('already patched: menus/CreateGame.cpp')
            if ok:
                shutil.copyfile(cg_src, os.path.join(root, 'menus', 'PCCreateServer.cpp'))
                print('copied: menus/PCCreateServer.cpp')

        # Options window: the old page becomes UI_ClassicOptions_Menu
        op_src = os.path.join(here, 'menus', 'PCOptions.cpp')
        op_path = os.path.join(root, 'menus', 'Configuration.cpp')
        if os.path.exists(op_src) and os.path.exists(op_path):
            s = read(op_path)
            ok = 'UI_ClassicOptions_Menu' in s
            if not ok:
                m = re.search(r'ADD_MENU\s*\(\s*menu_options\s*,\s*CMenuOptions\s*,\s*UI_Options_Menu\s*\)', s)
                if m:
                    s = s[:m.start()] + 'ADD_MENU( menu_options, CMenuOptions, UI_ClassicOptions_Menu ) /* %s */' % PCM + s[m.end():]
                    write(op_path, s)
                    print('patched (old page renamed): menus/Configuration.cpp')
                    ok = True
                else:
                    print('WARNING: ADD_MENU( menu_options ... ) not found, PC Options window skipped')
            else:
                print('already patched: menus/Configuration.cpp (options)')
            if ok:
                shutil.copyfile(op_src, os.path.join(root, 'menus', 'PCOptions.cpp'))
                print('copied: menus/PCOptions.cpp')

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

# ---- 6. [cs16-pcmenu] VGUI skin for the other mainui pages (only while ui_pcmenu 1)
#         frame window behind each page, VGUI buttons / check boxes / sliders / tabs,
#         scheme colors for tables and fields
def pcm_patch(relpath, edits, label):
    path = os.path.join(root, relpath)
    if not os.path.exists(path):
        print('WARNING: %s not found, %s skipped' % (relpath, label))
        return
    s = read(path)
    if PCM + ' skin' in s:
        print('already patched:', relpath)
        return
    done = 0
    for pattern, code, where in edits:
        m = re.search(pattern, s)
        if not m:
            print('WARNING: %s: anchor not found for %s' % (relpath, label))
            continue
        pos = m.end() if where == 'after' else m.start()
        s = s[:pos] + code + s[pos:]
        done += 1
    if not done:
        return
    includes = list(re.finditer(r'^[ \t]*#[ \t]*include[^\n]*\n', s, re.M))
    pos = includes[-1].end() if includes else 0
    s = s[:pos] + '#include "PCScheme.h" // %s skin\n' % PCM + s[pos:]
    write(path, s)
    print('patched (%s): %s, %d place(s)' % (label, relpath, done))

if pcm_ok and os.path.exists(os.path.join(root, 'menus', 'PCScheme.h')):
    T = '/* %s skin */' % PCM

    # Framework.cpp needs a custom edit (insert before BaseClass::Draw inside CMenuFramework::Draw)
    fpath = os.path.join(root, 'controls', 'Framework.cpp')
    if os.path.exists(fpath):
        s = read(fpath)
        if PCM + ' skin' in s:
            print('already patched: controls/Framework.cpp')
        else:
            n = 0
            m = re.search(r'void\s+CMenuFramework::Draw\s*\(\s*(void)?\s*\)\s*\{', s)
            if m:
                m2 = re.compile(r'\n([ \t]*)BaseClass::Draw\s*\(\s*\)\s*;').search(s, m.end())
                if m2:
                    ind = m2.group(1)
                    code = ('\n%s%s if( PC_TakeClose( this )) { Hide(); return; }'
                            '\n%sif( PC_FrameworkDrag( this, szName, &pos )) { CalcPosition(); CalcSizes(); VidInitItems(); }'
                            '\n%sPC_FrameworkBackground( this, szName, banner.szName, &banner, GetPositionOffset() );') % (ind, T, ind, ind)
                    s = s[:m2.start()] + code + s[m2.start():]
                    n += 1
            m = re.search(r'void\s+CMenuFramework::CMenuBannerBitmap::Draw\s*\(\s*Point\s+\w+\s*,\s*Size\s+\w+\s*\)\s*\{', s)
            if m:
                s = s[:m.end()] + '\n\t%s if( PC_Active( )) return;' % T + s[m.end():]
                n += 1
            m = re.search(r'void\s+CMenuFramework::CMenuBannerBitmap::SetPicture\s*\(\s*const\s+char\s*\*\s*(\w+)\s*\)\s*\{', s)
            if m:
                s = s[:m.end()] + '\n\t%s PC_BannerPicture( this, %s );' % (T, m.group(1)) + s[m.end():]
                n += 1
            if n:
                includes = list(re.finditer(r'^[ \t]*#[ \t]*include[^\n]*\n', s, re.M))
                pos = includes[-1].end() if includes else 0
                s = s[:pos] + '#include "PCScheme.h" // %s skin\n' % PCM + s[pos:]
                write(fpath, s)
            print('patched (page frame): controls/Framework.cpp, %d of 3 place(s)' % n)

    pcm_patch('controls/PicButton.cpp', [
        (r'void\s+CMenuPicButton::Draw\s*\(\s*(void)?\s*\)\s*\{',
         '\n\t%s if( PC_DrawPicButton( m_scPos, m_scSize, szName, iFlags, m_pParent && this == m_pParent->ItemAtCursor(), m_bPressed )) return;' % T,
         'after'),
    ], 'VGUI buttons')

    pcm_patch('controls/CheckBox.cpp', [
        (r'void\s+CMenuCheckBox::Draw\s*\(\s*(void)?\s*\)\s*\{',
         '\n\t%s if( PC_DrawCheckBox( m_scPos, m_scSize, m_scTextPos, m_scTextSize, szName, font, m_scChSize, bChecked, iFlags, m_pParent && this == m_pParent->ItemAtCursor(), m_bPressed )) return;' % T,
         'after'),
    ], 'VGUI check boxes')

    pcm_patch('controls/Slider.cpp', [
        (r'\n[ \t]*sliderX\s*=[^;]*;',
         '\n\t%s if( PC_DrawSlider( m_scPos, m_scSize, sliderX, m_scCenterBox.w, szName, font, m_scChSize, m_pParent && this == m_pParent->ItemAtCursor() )) return;' % T,
         'after'),
    ], 'VGUI sliders')

    switch_code = '''
	%s
	if( PC_Active( ))
	{
		UI_DrawString( font, m_scTextPos, m_scTextSize, szName, uiColorHelp, m_scChSize, eTextAlignment, ETF_FORCECOL );
		for( int i = 0; i < m_switches.Count(); i++ )
		{
			if( m_switches[i].hidden )
				continue;
			Point pt = m_switches[i].pt;
			Size sz = m_switches[i].sz;
			if( i == m_switches.Count() - 1 )
				sz.w = m_scSize.w - ( pt.x - m_scPos.x );
			PC_DrawTab( pt, sz, m_switches[i].name, font, m_scChSize, m_iState == i,
				UI_CursorInRect( pt, sz ) && !( iFlags & ( QMF_GRAYED | QMF_INACTIVE )), ( iFlags & QMF_GRAYED ) != 0 );
		}
		return;
	}''' % T
    pcm_patch('controls/Switch.cpp', [
        (r'void\s+CMenuSwitch::Draw\s*\(\s*(void)?\s*\)\s*\{', switch_code, 'after'),
    ], 'VGUI tabs')

    pcm_patch('controls/Table.cpp', [
        (r'\n[ \t]*int\s+selColor\s*=\s*PackRGB\s*\([^;]*;',
         '\n\t%s if( PC_Active( )) selColor = PC_SelColor();' % T, 'after'),
    ], 'table selection color')

    # buttons of movable dialogs go into one row at the bottom right
    fpath = os.path.join(root, 'controls', 'Framework.cpp')
    s = read(fpath)
    if 'PC_DialogRect' not in s:
        m = re.search(r'void\s+CMenuFramework::RealignButtons\s*\(\s*(void)?\s*\)\s*\{', s)
        if m:
            code = """
	%s
	{
		int dx, dy, dw, dh;
		if( PC_DialogRect( szName, &dx, &dy, &dw, &dh ))
		{
			int n = 0;
			for( int i = 0; i < m_iBtnsNum; i++ )
				if( m_apBtns[i]->IsVisible( )) n++;
			int bw = 150, gap = 8;
			if( n > 0 && n * ( bw + gap ) > dw - 28 ) bw = ( dw - 28 ) / n - gap;
			int x = dx + dw - 14 - n * ( bw + gap ) + gap;
			for( int i = 0; i < m_iBtnsNum; i++ )
			{
				if( !m_apBtns[i]->IsVisible( )) continue;
				m_apBtns[i]->SetRect( x, dy + dh - 46, bw, 34 );
				m_apBtns[i]->CalcPosition();
				m_apBtns[i]->CalcSizes();
				x += bw + gap;
			}
			return;
		}
	}""" % T
            s = s[:m.end()] + code + s[m.end():]
            write(fpath, s)
            print('patched (dialog button row): controls/Framework.cpp')
        else:
            print('WARNING: RealignButtons not found')

    ipath = os.path.join(root, 'controls', 'ItemsHolder.cpp')
    s = read(ipath)
    if PCM + ' skin' not in s:
        m = re.search(r'bool\s+CMenuItemsHolder::Key\s*\(\s*const\s+int\s+(\w+)\s*,\s*const\s+bool\s+(\w+)\s*\)\s*\{', s)
        if m:
            code = '\n\t%s if( PC_WindowKey( this, szName, %s, %s, GetPositionOffset() )) return true;' % (T, m.group(1), m.group(2))
            s = s[:m.end()] + code + s[m.end():]
            includes = list(re.finditer(r'^[ \t]*#[ \t]*include[^\n]*\n', s, re.M))
            pos = includes[-1].end() if includes else 0
            s = s[:pos] + '#include "PCScheme.h" // %s skin\n' % PCM + s[pos:]
            write(ipath, s)
            print('patched (dialog drag): controls/ItemsHolder.cpp')
        else:
            print('WARNING: CMenuItemsHolder::Key not found, dialogs can not be moved')


    # loading window (connection progress) like the PC version
    pcm_patch('controls/ProgressBar.cpp', [
        (r'\n([ \t]*)//\s*draw the background\s*\n',
         '\n\t%s if( PC_DrawProgress( m_scPos, m_scSize, flProgress, m_szCvarName )) return;\n' % T, 'before'),
    ], 'VGUI progress bar')

    cpath = os.path.join(root, 'menus', 'ConnectionProgress.cpp')
    if os.path.exists(cpath):
        s = read(cpath)
        if PCM + ' skin' in s:
            print('already patched: menus/ConnectionProgress.cpp')
        else:
            n = 0
            m = re.search(r'void\s+CMenuConnectionProgress::_VidInit\s*\(\s*(void)?\s*\)\s*\{', s)
            if m:
                end = s.find('\n}', m.end())
                body = s[m.end():end]
                k = body.rfind('CalcPosition()')
                if k >= 0:
                    line_start = body.rfind('\n', 0, k)
                    code = """
	%s
	if( PC_Active( ))
	{
		int w = 460, h = 160; // third row: status / download from the server (drawn by PC_DrawLoadingFrame)
		SetRect( ( uiStatic.width - w ) / 2, ( 768 - h ) / 2, w, h );
		pos.x += uiStatic.xOffset;
		pos.y += uiStatic.yOffset;
		title.Hide();
		consoleButton.Hide();
		commonText.SetCharSize( QM_SMALLFONT );
		commonText.SetRect( 18, 40, w - 36, 24 );
		commonProgress.SetRect( 18, 72, w - 140, 24 );
		disconnectButton.szName = "Cancel";
		disconnectButton.SetRect( w - 114, 70, 96, 28 );
		// the engine never reports downloads to the menu: the status row shows scr_download
		downloadText.Hide();
		downloadProgress.Hide();
		skipButton.Hide();
	}
""" % T
                    pos = m.end() + line_start
                    s = s[:pos] + code + s[pos:]
                    n += 1
            m = re.search(r'void\s+CMenuConnectionProgress::Draw\s*\(\s*(void)?\s*\)\s*\{', s)
            if m:
                k = s.find('CMenuBaseWindow::Draw()', m.end())
                if k >= 0:
                    ls = s.rfind('\n', 0, k)
                    code = '\n\t%s if( PC_Active( )) PC_DrawLoadingFrame( m_scPos.x, m_scPos.y, m_scSize.w, m_scSize.h, false );' % T
                    s = s[:ls] + code + s[ls:]
                    k = s.find('CMenuBaseWindow::Draw()', ls + len(code))
                    le = s.find('\n', k)
                    code2 = '\n\tif( PC_Active( )) PC_DrawLoadingFrame( m_scPos.x, m_scPos.y, m_scSize.w, m_scSize.h, true ); // %s' % PCM
                    s = s[:le] + code2 + s[le:]
                    n += 1
            # keep the loading window on screen while the map loads.
            # The engine closes the menu (UI_SetActiveMenu(false)) when the map starts loading,
            # so the window was removed and only a black screen was left until the game began.
            m = re.search(r'ADD_MENU3\s*\(\s*menu_connectionprogress[^\n]*\n', s)
            if m:
                helper = '''
// %s loading overlay: drawn by UI_UpdateMenu while the menu is closed during loading.
// While it is up: key dest is KEY_MENU (so the engine does not draw the touch buttons
// and does not take over the screen with the console) and allow_levelshots is 1
// (otherwise the engine draws the full screen console over everything while connecting).
// Both are put back when the game starts or the loading is cancelled.
static bool s_pcLoading = false;
static bool s_pcKeyMenu = false;
static bool s_pcLevelshots = false;
static float s_pcOldLevelshots = 0.0f;
static int s_pcLoadingStart = 0;
// "map" waiting for the loading window. The engine does not call the menu anymore in a frame
// where "map" was executed before drawing: it showed an empty (black) frame, and that frame
// stayed on screen until the whole server was loaded. So "map" is executed from inside
// UI_UpdateMenu: the loading window is drawn after it in the same frame and stays visible.
static char s_pcMapCmd[512];
static int s_pcMapFrames = 0;
void UI_PCLoading_StartMap( const char *cmd )
{
	Q_strncpy( s_pcMapCmd, cmd, sizeof( s_pcMapCmd ));
	s_pcMapFrames = 3; // let the loading window open first
}
void UI_PCLoading_Begin( void )
{
	if( !PC_Active( )) return;
	s_pcLoading = true;
	s_pcLoadingStart = uiStatic.realTime;
	PC_LoadingStart();
	if( !s_pcLevelshots )
	{
		s_pcOldLevelshots = EngFuncs::GetCvarFloat( "allow_levelshots" );
		s_pcLevelshots = true;
		if( s_pcOldLevelshots == 0.0f )
			EngFuncs::CvarSetValue( "allow_levelshots", 1.0f );
	}
}
void UI_PCLoading_End( void )
{
	s_pcLoading = false;
	PC_LoadingStop();
	if( s_pcKeyMenu )
	{
		s_pcKeyMenu = false;
		// a client window (team / class / buy menu) may already be open:
		// it owns the key dest then (and hides the touch buttons)
		if( !uiStatic.menu.IsActive() && !uiStatic.client.IsActive( ))
			EngFuncs::KEY_SetDest( KEY_GAME );
	}
	if( s_pcLevelshots )
	{
		s_pcLevelshots = false;
		if( s_pcOldLevelshots == 0.0f )
			EngFuncs::CvarSetValue( "allow_levelshots", 0.0f );
	}
}
// Cancel while the overlay is up: the menu is closed, so the window gets no input
// the normal way. UI_KeyEvent / UI_MouseMove send it here.
bool CMenuConnectionProgress::PCOverlayKey( int key, int down )
{
	bool cancel = false;
	if( key == K_ESCAPE && down )
		cancel = true;
	else if( key == K_MOUSE1 && !down )
	{
		Point bp = disconnectButton.GetRenderPosition();
		Size bs = disconnectButton.GetRenderSize();
		int pad = 8; // a bit bigger for fingers
		cancel = uiStatic.cursorX >= bp.x - pad && uiStatic.cursorX < bp.x + bs.w + pad
			&& uiStatic.cursorY >= bp.y - pad && uiStatic.cursorY < bp.y + bs.h + pad;
	}
	if( !cancel )
		return true; // eat the key: nothing else is open

	EngFuncs::PlayLocalSound( uiStatic.sounds[SND_LAUNCH] );
	s_pcMapCmd[0] = 0;
	UI_PCLoading_End();
	m_iState = STATE_NONE;
	EngFuncs::ClientCmd( true, "http_clear\\n" ); // stop HTTP downloads too
	EngFuncs::ClientCmd( false, "disconnect\\n" );
	UI_SetActiveMenu( true ); // back to the main menu
	return true;
}

bool UI_PCLoading_Key( int key, int down )
{
	if( !s_pcLoading || uiStatic.menu.IsActive() || uiStatic.client.IsActive() || !menu_connectionprogress )
		return false;
	return menu_connectionprogress->PCOverlayKey( key, down );
}

bool UI_PCLoading_Active( void )
{
	return s_pcLoading && !uiStatic.menu.IsActive() && !uiStatic.client.IsActive();
}

bool UI_PCLoading_Update( void )
{
	if( s_pcMapCmd[0] && --s_pcMapFrames < 0 )
	{
		char cmd[sizeof( s_pcMapCmd )];
		Q_strncpy( cmd, s_pcMapCmd, sizeof( cmd ));
		s_pcMapCmd[0] = 0;
		EngFuncs::ClientCmd( true, cmd );
	}

	if( !s_pcLoading )
		return false;
	if( !PC_Active() || !menu_connectionprogress || CL_IsActive()
		|| menu_connectionprogress->m_iState == STATE_NONE
		|| menu_connectionprogress->m_iState == STATE_CONSOLE
		|| uiStatic.realTime - s_pcLoadingStart > 600000 )
	{
		UI_PCLoading_End();
		return false;
	}
	if( uiStatic.client.IsActive( ))
	{
		// team / class menu is open: the game has started, stop and leave the keys to it
		UI_PCLoading_End();
		return false;
	}
	if( uiStatic.menu.IsActive( ))
	{
		// back in the menu without the loading window (loading failed): stop
		if( !menu_connectionprogress->IsVisible( ))
			UI_PCLoading_End();
		else s_pcKeyMenu = false; // the menu owns the key dest now
		return false; // the window is on the menu stack, drawn the normal way
	}

	if( !uiStatic.client.IsActive( ))
	{
		EngFuncs::KEY_SetDest( KEY_MENU );
		s_pcKeyMenu = true;
	}
	else s_pcKeyMenu = false; // the team menu is up: leave the keys to it

	bool enableAlphaFactor = uiStatic.enableAlphaFactor;
	uiStatic.enableAlphaFactor = false;
	if( uiStatic.background )
		uiStatic.background->Draw();
	uiStatic.enableAlphaFactor = enableAlphaFactor;

	Point p = menu_connectionprogress->GetRenderPosition();
	Size sz = menu_connectionprogress->GetRenderSize();
	PC_DrawLoadingFrame( p.x, p.y, sz.w, sz.h, false );
	menu_connectionprogress->CMenuBaseWindow::Draw();
	PC_DrawLoadingFrame( p.x, p.y, sz.w, sz.h, true );
	return true;
}
''' % PCM
                s = s[:m.end()] + helper + s[m.end():]
                md = re.search(r'(class\s+CMenuConnectionProgress\b.*?)(void\s+HandleDisconnect\s*\(\s*(void)?\s*\)\s*;)', s, re.S)
                if md:
                    s = s[:md.end()] + '\n\tbool PCOverlayKey( int key, int down ); // %s' % PCM + s[md.end():]
                else:
                    print('WARNING: CMenuConnectionProgress class not found, Cancel in the overlay skipped')
                for fn in ('Download', 'Precache', 'Connect', 'ChangeLevel', 'ParseServerInfo'):
                    mm = re.search(r'void\s+UI_ConnectionProgress_' + fn + r'\s*\([^)]*\)\s*(//[^\n]*)?\s*\{', s)
                    if mm:
                        s = s[:mm.end()] + '\n\tUI_PCLoading_Begin(); // %s' % PCM + s[mm.end():]
                mm = re.search(r'void\s+CMenuConnectionProgress::HandleDisconnect\s*\(\s*(void)?\s*\)\s*\{', s)
                if mm:
                    s = s[:mm.end()] + '\n\tUI_PCLoading_End(); // %s' % PCM + s[mm.end():]
                n += 1
            else:
                print('WARNING: ADD_MENU3( menu_connectionprogress ) not found, loading overlay not added')
            if n:
                includes = list(re.finditer(r'^[ \t]*#[ \t]*include[^\n]*\n', s, re.M))
                p0 = includes[-1].end() if includes else 0
                s = s[:p0] + '#include "PCScheme.h" // %s skin\nvoid UI_PCLoading_End( void );\n' % PCM + s[p0:]
                write(cpath, s)
            print('patched (loading window): menus/ConnectionProgress.cpp, %d of 3 place(s)' % n)

    # BaseMenu.cpp: draw the loading overlay while the menu is closed
    bpath = os.path.join(root, 'BaseMenu.cpp')
    if os.path.exists(bpath):
        s = read(bpath)
        if 'UI_PCLoading_Update' in s:
            print('already patched: BaseMenu.cpp (loading overlay)')
        else:
            m = re.search(r'void\s+UI_UpdateMenu\s*\([^)]*\)\s*\{', s)
            k = s.find('if( !uiStatic.menu.IsActive( ))', m.end()) if m else -1
            if k < 0 and m:
                mm = re.compile(r'if\s*\(\s*!\s*uiStatic\.menu\.IsActive\s*\(\s*\)\s*\)').search(s, m.end())
                k = mm.start() if mm else -1
            if k >= 0:
                ls = s.rfind('\n', 0, k)
                watch = '''
	// %s touch buttons: when the last client window (team / class / buy menu) goes away,
	// show all touch buttons again (a lost "touch_setclientonly 0" left the screen empty)
	{
		static bool s_bClientWasActive = false;
		const bool clientNow = uiStatic.client.IsActive();
		if( s_bClientWasActive && !clientNow )
			EngFuncs::ClientCmd( true, "touch_setclientonly 0\\n" );
		s_bClientWasActive = clientNow;

	}''' % PCM
                s = s[:ls] + watch + '\n\tif( UI_PCLoading_Update( )) return; // %s loading overlay' % PCM + s[ls:]
                s = s[:m.start()] + 'bool UI_PCLoading_Update( void ); // %s\nbool UI_PCLoading_Key( int key, int down );\nbool UI_PCLoading_Active( void );\n' % PCM + s[m.start():]
                mm2 = re.search(r'void\s+UI_MouseMove\s*\([^)]*\)\s*\{.*?menuActive\s*=\s*uiStatic\.menu\.IsActive\s*\(\s*\)\s*;', s, re.S)
                if mm2:
                    s = s[:mm2.end()] + '''

	// %s the loading window needs the finger position for its Cancel button
	if( !clientActive && !menuActive && UI_PCLoading_Active( ))
	{
		uiStatic.cursorX = x;
		uiStatic.cursorY = y;
		return;
	}''' % PCM + s[mm2.end():]
                else:
                    print('WARNING: UI_MouseMove not found, Cancel in the overlay may not work')
                # NOTE: no "touch_setclientonly 0" when the menu closes or every second: touch
                # menus made with cfg files (buy menu, settings...) use client only mode too
                # keys / touches sent to the menu while nothing of it is open (stuck in KEY_MENU):
                # give them back to the game, so the touch buttons and the console work again
                mk = re.search(r'(menuActive\s*=\s*uiStatic\.menu\.IsActive\s*\(\s*\)\s*;)', s)
                if mk:
                    s = s[:mk.end()] + '''

	// %s Cancel button of the loading window while the engine has closed the menu
	if( UI_PCLoading_Key( key, down ))
		return;''' % PCM + s[mk.end():]
                    mk = re.search(r'(menuActive\s*=\s*uiStatic\.menu\.IsActive\s*\(\s*\)\s*;)', s)
                    s = s[:mk.end()] + '''

	// %s nothing is open but the keys still come here: the game lost its keys
	if( !clientActive && !menuActive && !uiStatic.nextFrameActive && CL_IsActive( ))
	{
		EngFuncs::KEY_SetDest( KEY_GAME );
		return;
	}''' % PCM + s[mk.end():]
                else:
                    print('WARNING: UI_KeyEvent not found, key recovery skipped')
                write(bpath, s)
                print('patched (loading overlay): BaseMenu.cpp')
            else:
                print('WARNING: UI_UpdateMenu not found in BaseMenu.cpp, loading overlay not added')

    # Servers page: table, tabs and filters inside the dialog
    spath = os.path.join(root, 'menus', 'ServerBrowser.cpp')
    if os.path.exists(spath):
        s = read(spath)
        if PCM + ' skin' in s:
            print('already patched: menus/ServerBrowser.cpp')
        else:
            m = re.search(r'void\s+CMenuServerBrowser::_VidInit\s*\(\s*(void)?\s*\)\s*\{', s)
            if m:
                # find the end of the function (first "\n}" after it)
                end = s.find('\n}', m.end())
                code = """
	%s
	{
		int dx, dy, dw, dh;
		if( PC_DialogRect( "CMenuServerBrowser", &dx, &dy, &dw, &dh ))
		{
			// tabs always shown (LAN is one of them in PC mode)
			int top = dy + 44;
			tabSwitch.SetCharSize( QM_SMALLFONT );
			tabSwitch.SetRect( dx + 14, top, s_pcLanTab ? 520 : 420, 30 );
			top += 30;
			int bottom = dy + dh - 100;
			gameList.SetRect( dx + 14, top, dw - 28, bottom - top );
			int fx = dx + 14, fy = bottom + 8;
			filterPing.SetCoord( fx, fy ); fx += filterPing.size.w + 8;
			filterEmpty.SetCoord( fx, fy ); fx += filterEmpty.size.w + 8;
			filterFull.SetCoord( fx, fy ); fx += filterFull.size.w + 8;
			filterMap.SetCoord( fx, fy ); fx += filterMap.size.w + 8;
			filterProtocol.SetCoord( fx, fy );
		}
	}""" % T
                s = s[:end] + code + s[end:]

                # LAN tab next to Direct / Favorites / History (PC mode), like the PC server browser
                n = 0
                m2 = re.search(r'tabSwitch\.AddSwitch\(\s*L\(\s*"History"\s*\)\s*\)\s*;', s)
                if m2:
                    s = s[:m2.end()] + '\n\tif( PC_Active( )) { tabSwitch.AddSwitch( "LAN" ); s_pcLanTab = true; } // %s' % PCM + s[m2.end():]
                    n += 1
                m2 = re.search(r'void\s+CMenuServerBrowser::OnTabSwitch\s*\(\s*(void)?\s*\)\s*\{', s)
                if m2:
                    s = s[:m2.end()] + """
	// %s LAN tab: the same list as the LAN games page
	if( s_pcLanTab && tabSwitch.GetState() == 4 )
	{
		m_bLanOnly = true;
		EngFuncs::CvarSetValue( "cl_nat", 0.0f );
		ClearList();
		for( int i = 0; i < m_LanServers.Count(); ++i )
			gameListModel.AddServerToList( m_LanServers[i].adr, m_LanServers[i].info, m_LanServers[i].favorite );
		RefreshList();
		return;
	}
	if( s_pcLanTab )
		m_bLanOnly = false;
""" % PCM + s[m2.end():]
                    n += 1
                m2 = re.search(r'void\s+CMenuServerBrowser::Show\s*\(\s*(void)?\s*\)\s*\{\s*CMenuFramework::Show\s*\(\s*\)\s*;', s)
                if m2:
                    s = s[:m2.end()] + """

	// %s opened as "LAN games" -> LAN tab, as "Find servers" -> leave the LAN tab
	if( s_pcLanTab )
	{
		if( m_bLanOnly )
		{
			// the other tabs can be opened from here: load their lists too,
			// otherwise closing the window would save them empty
			favoritesList.RemoveAll();
			historyList.RemoveAll();
			if( EngFuncs::FileExists( "favorite_servers.lst", true ))
				ParseServerListFromFile( "favorite_servers.lst", favoritesList );
			if( EngFuncs::FileExists( "history_servers.lst", true ))
				ParseServerListFromFile( "history_servers.lst", historyList );
			tabSwitch.SetState( 4 );
		}
		else if( tabSwitch.GetState() == 4 )
			tabSwitch.SetState( 0 );
	}
""" % PCM + s[m2.end():]
                    k = s.find('tabSwitch.Hide();', m2.end())
                    if k >= 0:
                        s = s[:k] + 'if( !s_pcLanTab ) tabSwitch.Hide();' + s[k + len('tabSwitch.Hide();'):]
                    n += 1
                m2 = re.search(r'(void\s+CMenuServerBrowser::SaveLists\s*\(\s*(void)?\s*\)\s*\{[^}]*?)if\s*\(\s*m_bLanOnly\s*\)', s, re.S)
                if m2:
                    # with the LAN tab the lists are always loaded: save them in LAN mode too
                    s = s[:m2.start()] + m2.group(1) + 'if( m_bLanOnly && !s_pcLanTab )' + s[m2.end():]
                includes = list(re.finditer(r'^[ \t]*#[ \t]*include[^\n]*\n', s, re.M))
                pos = includes[-1].end() if includes else 0
                s = s[:pos] + '#include "PCScheme.h" // %s skin\nstatic bool s_pcLanTab = false; // %s\n' % (PCM, PCM) + s[pos:]
                write(spath, s)
                print('patched (Servers dialog layout + LAN tab %d of 3): menus/ServerBrowser.cpp' % n)
            else:
                print('WARNING: CMenuServerBrowser::_VidInit not found')


# ---- 6. [female-chars] class menu with the female characters (*_w)
#         copies mainui_patch/menus/client/JoinClass.cpp over mainui_cpp/menus/client/JoinClass.cpp:
#         4 classes + their 4 female versions per team ("joinclass 11".."14" for the
#         female ones, the server needs regamedll_patch for them)
FEM = '[female-chars]'
jc_src = os.path.join(here, 'menus', 'client', 'JoinClass.cpp')
jc_dst = os.path.join(root, 'menus', 'client', 'JoinClass.cpp')
if not os.path.exists(jc_src):
    print('NOTE: mainui_patch/menus/client/JoinClass.cpp not found, class menu not changed')
elif not os.path.isdir(os.path.dirname(jc_dst)):
    print('WARNING: menus/client/ not found in mainui_cpp, class menu not changed')
else:
    shutil.copyfile(jc_src, jc_dst)
    print('copied (%s class menu): menus/client/JoinClass.cpp' % FEM)


# ---- 7. [nametags] classic team menu (team picture + members) and buy menu (one window:
#         categories, weapons with prices, picture, stats, buy button)
#         copies mainui_patch/menus/client/JoinGame.cpp and BuyMenu*.cpp/.h over mainui_cpp/menus/client/
NT = '[nametags]'
for fname in ('JoinGame.cpp', 'BuyMenu.cpp', 'BuyMenu.h', 'BuyMenuWheel.cpp'):
    src = os.path.join(here, 'menus', 'client', fname)
    dst = os.path.join(root, 'menus', 'client', fname)
    if not os.path.exists(src):
        print('NOTE: mainui_patch/menus/client/%s not found, not changed' % fname)
    elif not os.path.isdir(os.path.dirname(dst)):
        print('WARNING: menus/client/ not found in mainui_cpp, %s not changed' % fname)
    else:
        shutil.copyfile(src, dst)
        print('copied (%s): menus/client/%s' % (NT, fname))

# [buyteams] cvars of the buy menus: registered in UI_Init, before config.cfg is executed,
# otherwise the saved values are lost
BT = '[buyteams]'
bt_path = os.path.join(root, 'BaseMenu.cpp')
bt = read(bt_path)
bt_re = re.compile(r'\n([ \t]*)EngFuncs\s*::\s*CvarRegister\s*\(\s*"ui_cs_autofill"[^\n]*')
if BT in bt:
    print('already patched (%s cvars): BaseMenu.cpp' % BT)
else:
    m = bt_re.search(bt)
    if not m:
        print('WARNING: ui_cs_autofill not found in BaseMenu.cpp, the style of the buy menu is not saved')
    else:
        bt = (bt[:m.end()] + '\n' + m.group(1) + '// %s buy menu: 0 = CSO, 1 = wheel; last bought set of the CSO one' % BT
              + '\n' + m.group(1) + 'EngFuncs::CvarRegister( "ui_buy_style", "1", FCVAR_ARCHIVE );'
              + '\n' + m.group(1) + 'EngFuncs::CvarRegister( "ui_buy_set", "- - -", FCVAR_ARCHIVE );' + bt[m.end():])
        write(bt_path, bt)
        print('patched (%s cvars): BaseMenu.cpp' % BT)


# ---- 8. [cs16-zh] Simplified Chinese menu (ui_vietnamese 2, Options -> Video -> Language)
#         a) every menu font uses gfx/fonts/chinese.ttf while the menu is in Chinese
#         b) the Chinese letters of PCLang.cpp (s_pcZhChars) are put into the font textures
#            (the menu fonts only render the letters they are given)
ZHM = '[cs16-zh]'
done_zh_font = False
for path in cpp_files():
    s = read(path)
    m = font_fn.search(s)
    if not m:
        continue
    done_zh_font = True
    if ZHM in s:
        print('already patched:', os.path.relpath(path, root))
        break
    name, out, size = m.group(2), m.group(3), m.group(4)
    code = ('\n\t// %s Chinese menu: all menu fonts use the Chinese font (gfx/fonts/chinese.ttf)\n'
            '\t{\n'
            '\t\textern const char *PCLang_ZhFontFile( void );\n'
            '\t\tconst char *zhFont = PCLang_ZhFontFile();\n'
            '\t\tif( zhFont && strcmp( %s, "Bitmap Font" ))\n'
            '\t\t{\n'
            '\t\t\tQ_strncpy( %s, zhFont, %s );\n'
            '\t\t\treturn true;\n'
            '\t\t}\n'
            '\t}\n') % (ZHM, name, out, size)
    s = s[:m.end()] + code + s[m.end():]
    write(path, s)
    print('patched (%s Chinese font):' % ZHM, os.path.relpath(path, root))
    break
if not done_zh_font:
    print('WARNING: CFontManager::FindFontDataFile not found, the Chinese menu will have no Chinese letters')

done_zh_chars = False
up_re = re.compile(r'(\n([ \t]*)font\s*->\s*UploadGlyphsForRanges\s*\(\s*range\s*,\s*V_ARRAYSIZE\s*\(\s*range\s*\)\s*\)\s*;)')
for path in cpp_files():
    s = read(path)
    if 'CFontManager::UploadTextureForFont' not in s:
        continue
    m = up_re.search(s, s.index('CFontManager::UploadTextureForFont'))
    if not m:
        continue
    done_zh_chars = True
    if 'PCLang_ZhChars' in s:
        print('already patched:', os.path.relpath(path, root))
        break
    ind = m.group(2)
    code = ('\n{i}// {mark} Chinese menu: its letters first (a font cache of another language does not match then)\n'
            '{i}{{\n'
            '{i}\textern const uint32_t *PCLang_ZhChars( size_t *count );\n'
            '{i}\tsize_t zhCount = 0;\n'
            '{i}\tconst uint32_t *zhChars = PCLang_ZhChars( &zhCount );\n'
            '{i}\tif( zhChars && zhCount )\n'
            '{i}\t{{\n'
            '{i}\t\tcharRange_t zhRange[V_ARRAYSIZE( range ) + 1];\n'
            '{i}\t\tzhRange[0].chMin = 0; zhRange[0].chMax = 0;\n'
            '{i}\t\tzhRange[0].sequence = zhChars; zhRange[0].size = zhCount;\n'
            '{i}\t\tfor( size_t r = 0; r < V_ARRAYSIZE( range ); r++ )\n'
            '{i}\t\t\tzhRange[r + 1] = range[r];\n'
            '{i}\t\tfont->UploadGlyphsForRanges( zhRange, V_ARRAYSIZE( zhRange ));\n'
            '{i}\t\treturn;\n'
            '{i}\t}}\n'
            '{i}}}').format(i=ind, mark=ZHM)
    s = s[:m.start()] + code + s[m.start():]
    write(path, s)
    print('patched (%s Chinese letters in the fonts):' % ZHM, os.path.relpath(path, root))
    break
if not done_zh_chars:
    print('WARNING: font->UploadGlyphsForRanges( range, ... ) not found, the Chinese menu will have no Chinese letters')

# ---- 9. [cs16-ingamebg] in game the menu background is see-through, like CS 1.6 PC:
#         the game keeps being drawn behind the menu (ui_renderworld 1) with a light shade
#         instead of the opaque background picture / black.
#         ui_ingame_transparent 1 = on (default), 0 = old look; ui_ingame_shade 0..255 (default 70)
IGB = '[cs16-ingamebg]'
done_igb = False
for path in cpp_files():
    if os.path.basename(path) != 'BackgroundBitmap.cpp':
        continue
    s = read(path)
    if IGB in s:
        print('already patched:', os.path.relpath(path, root))
        done_igb = True
        break
    m = re.search(r'void\s+CMenuBackgroundBitmap::Draw\s*\(\s*(void)?\s*\)\s*\{', s)
    if not m:
        break
    m2 = re.compile(r'\n([ \t]*)if\s*\(\s*EngFuncs::ClientInGame\s*\(\s*\)\s*\)\s*\n[ \t]*\{').search(s, m.end())
    if not m2:
        break
    ind = m2.group(1)
    code = ('\n{i}// {mark} in game: the game is drawn behind the menu (see-through, like CS 1.6 PC)\n'
            '{i}if( EngFuncs::ClientInGame() && !EngFuncs::GetCvarFloat( "cl_background" ))\n'
            '{i}{{\n'
            '{i}\tstatic bool s_igbReg = false;\n'
            '{i}\tif( !s_igbReg )\n'
            '{i}\t{{\n'
            '{i}\t\ts_igbReg = true;\n'
            '{i}\t\tconst char *v = EngFuncs::GetCvarString( "ui_ingame_transparent" );\n'
            '{i}\t\tif( !v || !v[0] ) EngFuncs::CvarRegister( "ui_ingame_transparent", "1", FCVAR_ARCHIVE );\n'
            '{i}\t\tv = EngFuncs::GetCvarString( "ui_ingame_shade" );\n'
            '{i}\t\tif( !v || !v[0] ) EngFuncs::CvarRegister( "ui_ingame_shade", "70", FCVAR_ARCHIVE );\n'
            '{i}\t}}\n'
            '{i}\tif( EngFuncs::GetCvarFloat( "ui_ingame_transparent" ) != 0.0f )\n'
            '{i}\t{{\n'
            '{i}\t\tif( EngFuncs::GetCvarFloat( "ui_renderworld" ) == 0.0f )\n'
            '{i}\t\t\tEngFuncs::CvarSetValue( "ui_renderworld", 1.0f ); // engine: keep drawing the world while the menu is open\n'
            '{i}\t\tint shade = (int)EngFuncs::GetCvarFloat( "ui_ingame_shade" );\n'
            '{i}\t\tif( shade < 0 ) shade = 0;\n'
            '{i}\t\tif( shade > 255 ) shade = 255;\n'
            '{i}\t\tif( shade > 0 )\n'
            '{i}\t\t\tUI_FillRect( m_scPos, m_scSize, PackRGBA( 0, 0, 0, shade ));\n'
            '{i}\t\treturn;\n'
            '{i}\t}}\n'
            '{i}}}\n').format(i=ind, mark=IGB)
    s = s[:m2.start()] + code + s[m2.start():]
    write(path, s)
    print('patched (%s see-through menu in game):' % IGB, os.path.relpath(path, root))
    done_igb = True
    break
if not done_igb:
    print('WARNING: CMenuBackgroundBitmap::Draw not found, the menu background in game stays opaque')

# ---- 10. [cs16-bgfit] the WHOLE background picture is shown (like CS 1.6 PC), not cut:
#          ui_background_fit 1 = whole picture in the middle, the sides are filled with the
#          same picture stretched and darkened; 2 = stretched to the screen;
#          0 = fills the screen, keeps the proportions, the top and bottom are cut (default)
#          (the cvars are registered at menu start in PCMainMenu.cpp, before config.cfg, so they are saved)
BGF = '[cs16-bgfit]'
done_bgf = False
for path in cpp_files():
    if os.path.basename(path) != 'BackgroundBitmap.cpp':
        continue
    s = read(path)
    if BGF in s:
        print('already patched:', os.path.relpath(path, root))
        done_bgf = True
        break
    m = re.compile(r'\n([ \t]*)if\s*\(\s*s_state\s*==\s*DRAW_WON\s*\)\s*\n[ \t]*DrawBackgroundPiece\s*\(\s*s_WONBackground\s*,\s*p\s*,\s*xOffset').search(s)
    if not m:
        break
    code = ('\n{i}// {mark} whole picture (CS 1.6 PC look)\n'
            '{i}{{\n'
            '{i}\tstatic bool s_bgfReg = false;\n'
            '{i}\tif( !s_bgfReg )\n'
            '{i}\t{{\n'
            '{i}\t\ts_bgfReg = true;\n'
            '{i}\t\tconst char *v = EngFuncs::GetCvarString( "ui_background_fit" );\n'
            '{i}\t\tif( !v || !v[0] ) EngFuncs::CvarRegister( "ui_background_fit", "0", FCVAR_ARCHIVE );\n'
            '{i}\t}}\n'
            '{i}\tint fit = (int)EngFuncs::GetCvarFloat( "ui_background_fit" );\n'
            '{i}\tif( s.w > 0 && s.h > 0 && !ui_background_stretch->value && fit == 1 )\n'
            '{i}\t{{\n'
            '{i}\t\tfloat sx = ScreenWidth / (float)s.w, sy = ScreenHeight / (float)s.h;\n'
            '{i}\t\tif( fabs( sx - sy ) > 0.01f )\n'
            '{i}\t\t{{\n'
            '{i}\t\t\t// behind: the picture stretched over the screen, darkened (fills the sides)\n'
            '{i}\t\t\tif( s_state == DRAW_WON )\n'
            '{i}\t\t\t\tDrawBackgroundPiece( s_WONBackground, p, 0, 0, sx, sy );\n'
            '{i}\t\t\telse\n'
            '{i}\t\t\t\tDrawSteamBackgroundLayout( p, 0, 0, sx, sy );\n'
            '{i}\t\t\tUI_FillRect( 0, 0, (int)ScreenWidth, (int)ScreenHeight, PackRGBA( 0, 0, 0, 170 ));\n'
            '{i}\t\t}}\n'
            '{i}\t\txScale = yScale = sx < sy ? sx : sy;\n'
            '{i}\t\txOffset = (int)(( ScreenWidth - s.w * xScale ) / 2 );\n'
            '{i}\t\tyOffset = (int)(( ScreenHeight - s.h * yScale ) / 2 );\n'
            '{i}\t}}\n'
            '{i}\telse if( s.w > 0 && s.h > 0 && fit == 2 )\n'
            '{i}\t{{\n'
            '{i}\t\txScale = ScreenWidth / (float)s.w;\n'
            '{i}\t\tyScale = ScreenHeight / (float)s.h;\n'
            '{i}\t\txOffset = yOffset = 0;\n'
            '{i}\t}}\n'
            '{i}}}\n').format(i=m.group(1), mark=BGF)
    s = s[:m.start()] + code + s[m.start():]
    if '#include <math.h>' not in s:
        s = s.replace('#include "BackgroundBitmap.h"', '#include "BackgroundBitmap.h"\n#include <math.h>', 1)
    write(path, s)
    print('patched (%s whole background picture):' % BGF, os.path.relpath(path, root))
    done_bgf = True
    break
if not done_bgf:
    print('WARNING: CMenuBackgroundBitmap::Draw (DRAW_WON piece) not found, the background stays cut')


# ---- 9. [cs16-xhairmenu] / [cs16-touchmenu] new crosshair window and touch button editor
#         - PCCrosshair.cpp: UI_Crosshair_Menu
#         - PCTouchEditor.cpp: touch button editor and layouts, opened from Options -> Touch
#         The old pages are removed, everything they did is in the new windows.
#         console: ui_crosshair, ui_touchbuttons, ui_touchlayouts (the old names work too)
XHM = '[cs16-xhairmenu]'
xh_src = os.path.join(here, 'menus', 'PCCrosshair.cpp')
te_src = os.path.join(here, 'menus', 'PCTouchEditor.cpp')
if not os.path.exists(os.path.join(root, 'menus', 'PCWindow.h')):
    print('NOTE: PC menu not installed, new crosshair / touch menus skipped')
elif not os.path.exists(xh_src) or not os.path.exists(te_src):
    sys.exit('mainui patch FAILED: PCCrosshair.cpp or PCTouchEditor.cpp is missing in mainui_patch/menus '
             '(PCOptions.cpp needs them)')
else:
    for name in ('Crosshair.cpp', 'Touch.cpp', 'TouchButtons.cpp', 'TouchEdit.cpp', 'TouchOptions.cpp'):
        old = os.path.join(root, 'menus', name)
        if os.path.exists(old):
            os.remove(old)
            print('removed (replaced by the new windows): menus/' + name)
    # the edit button of older layouts opens the new editor
    bpath = os.path.join(root, 'BaseMenu.cpp')
    s = read(bpath)
    if 'UI_PCTouch_Frame' in s:
        print('already patched: BaseMenu.cpp (touch edit button)')
    else:
        m = re.search(r'void\s+UI_UpdateMenu\s*\([^)]*\)\s*\{', s)
        k = s.find('uiStatic.realTime = flTime * 1000;', m.end()) if m else -1
        if k < 0:
            print('WARNING: UI_UpdateMenu not found, old layouts keep the edit button of the engine')
        else:
            k = s.find('\n', k)
            s = s[:k] + '\n\tUI_PCTouch_Frame(); // [cs16-touchmenu]' + s[k:]
            s = s[:m.start()] + 'void UI_PCTouch_Frame( void ); // [cs16-touchmenu]\n' + s[m.start():]
            write(bpath, s)
            print('patched (touch edit button): BaseMenu.cpp')
    for src in (xh_src, te_src):
        shutil.copyfile(src, os.path.join(root, 'menus', os.path.basename(src)))
        print('copied: menus/' + os.path.basename(src))

# ---- 13. [cs16-gloves] glove window PCGloves.cpp (console: ui_gloves), opened from Options -> Multiplayer
gl_src = os.path.join(here, 'menus', 'PCGloves.cpp')
if os.path.exists(os.path.join(root, 'menus', 'PCWindow.h')):
    if not os.path.exists(gl_src):
        sys.exit('mainui patch FAILED: PCGloves.cpp is missing in mainui_patch/menus (PCOptions.cpp needs it)')
    shutil.copyfile(gl_src, os.path.join(root, 'menus', 'PCGloves.cpp'))
    print('copied: menus/PCGloves.cpp')
    # [cs16-gunskin] gun skin designer, opened from this window
    for name in ('PCSkin.h', 'PCSkinCore.h', 'PCSkinCore.cpp', 'PCSkinPattern.cpp', 'PCSkinArt.cpp', 'PCSkinStage.cpp', 'PCSkinEditor.cpp'):
        sk_src = os.path.join(here, 'menus', name)
        if not os.path.exists(sk_src):
            sys.exit('mainui patch FAILED: ' + name + ' is missing in mainui_patch/menus (PCGloves.cpp needs it)')
        shutil.copyfile(sk_src, os.path.join(root, 'menus', name))
        print('copied: menus/' + name)

# ---- 14. [cs16-quickmenu] quick menu of the match PCQuickMenu.cpp (console: ui_quickmenu)
qm_src = os.path.join(here, 'menus', 'PCQuickMenu.cpp')
if os.path.exists(os.path.join(root, 'menus', 'PCWindow.h')):
    if os.path.exists(qm_src):
        shutil.copyfile(qm_src, os.path.join(root, 'menus', 'PCQuickMenu.cpp'))
        print('copied: menus/PCQuickMenu.cpp')
    else:
        print('WARNING: PCQuickMenu.cpp is missing in mainui_patch/menus, no quick menu')

# ---- 12. [cs16-studio] map builder: its build screen is drawn from UI_UpdateMenu, over the game
if pcm_ok:
    bpath = os.path.join(root, 'BaseMenu.cpp')
    s = read(bpath)
    if 'UI_PCStudio_Frame' in s:
        print('already patched: BaseMenu.cpp (map builder)')
    else:
        m = re.search(r'void\s+UI_UpdateMenu\s*\([^)]*\)\s*\{', s)
        k = s.find('uiStatic.realTime = flTime * 1000;', m.end()) if m else -1
        if k < 0:
            print('WARNING: UI_UpdateMenu not found, the map builder has no buttons')
        else:
            k = s.find('\n', k)
            s = s[:k] + '\n\tUI_PCStudio_Frame(); // [cs16-studio]' + s[k:]
            s = s[:m.start()] + 'void UI_PCStudio_Frame( void ); // [cs16-studio]\n' + s[m.start():]
            write(bpath, s)
            print('patched (map builder): BaseMenu.cpp')

# 14b. BaseMenu.cpp: a team / class window closed with Cancel was never taken off the list (the
#      active window is not removed in CWindowStack::Update), so the next time the main menu was
#      closed the keys did not go back to the game: no touch buttons, nothing could be pressed
bpath = os.path.join(root, 'BaseMenu.cpp')
if os.path.exists(bpath):
    s = read(bpath)
    if '[cs16-quickmenu]' in s:
        print('already patched: BaseMenu.cpp (closed team window)')
    else:
        m = re.search(r'void\s+UI_UpdateMenu\s*\([^)]*\)\s*\{', s)
        mm = re.compile(r'[ \t]*if\s*\(\s*uiStatic\.client\.IsActive\s*\(\s*\)\s*\)\s*uiStatic\.client\.Update\s*\(\s*\)\s*;').search(s, m.end()) if m else None
        if mm:
            s = s[:mm.start()] + '''	// [cs16-quickmenu] every client window (team, class) has been closed: empty the list
	// and give the keys back to the game
	if( uiStatic.client.Current() && FBitSet( uiStatic.client.Current()->iFlags, QMF_CLOSING ))
	{
		uiStatic.client.Clean();
		if( !uiStatic.menu.IsActive() && CL_IsActive( ))
			EngFuncs::KEY_SetDest( KEY_GAME );
	}

''' + s[mm.start():]
            write(bpath, s)
            print('patched (closed team window): BaseMenu.cpp')
        else:
            print('WARNING: client.Update not found in BaseMenu.cpp, closed team window not fixed')
