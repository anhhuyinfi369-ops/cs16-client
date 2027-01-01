/*
PCMainMenu.cpp -- [cs16-pcmenu] main menu in the style of CS 1.6 PC (Steam)

- text list at the bottom left, read from cstrike/resource/GameMenu.res
  (the same file as the PC version: "label", "command", "OnlyInGame",
  "notsingle", "notmulti")
- colors and fonts from resource/TrackerScheme.res (see PCScheme.cpp)
- background: the normal mainui background, which already reads
  resource/BackgroundLayout.txt + resource/background/*.tga like the PC version

cvars:
  ui_pcmenu      1 = this menu, 0 = the classic mainui menu
  ui_pc_scale    size of texts and windows (1 = normal)
  ui_pc_advitem  1 = add "Advanced Settings" above Quit when GameMenu.res has none

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "Framework.h"
#include "PCScheme.h"
#include "keydefs.h"
#include "MenuStrings.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "PCStudio.h" // [cs16-studio] mode tiles (PCModes_*)

bool UI_PCConsole_Open( void ); // [cs16-console] PCConsole.cpp

void UI_ClassicMain_Menu( void );   // the original menu (renamed in Main.cpp by the patch)
void UI_AdvSettings_Menu( void );   // menus/AdvancedSettings.cpp
void UI_Gloves_Menu( void );        // [cs16-gloves] PCGloves.cpp, the window "Inventory"

#define PCM_MAX_ITEMS 32

enum
{
	PCF_INGAME   = 1 << 0,  // only while connected
	PCF_NOTSINGLE = 1 << 1, // hidden in a singleplayer game
	PCF_NOTMULTI = 1 << 2,  // hidden in a multiplayer game
	PCF_SEPARATOR = 1 << 3,
	PCF_DEVONLY = 1 << 4    // console button: only in developer mode (like the old menu)
};

struct pcMenuItem_t
{
	char label[96];
	char command[96];
	int flags;
};

// English texts for the GameUI keys, used when gameui_english.txt is missing
static const char *PCM_Fallback( const char *key )
{
	static const char *table[][2] = {
		{ "GameUI_GameMenu_ResumeGame", "Resume Game" },
		{ "GameUI_GameMenu_Disconnect", "Disconnect" },
		{ "GameUI_GameMenu_PlayerList", "Player List" },
		{ "GameUI_GameMenu_NewGame", "New Game" },
		{ "GameUI_GameMenu_CreateServer", "Create Server" },
		{ "GameUI_GameMenu_FindServers", "Find Servers" },
		{ "GameUI_GameMenu_ChangeGame", "Change Game" },
		{ "GameUI_GameMenu_Options", "Options" },
		{ "GameUI_GameMenu_Quit", "Quit" },
		{ "GameUI_GameMenu_LoadGame", "Load Game" },
		{ "GameUI_GameMenu_SaveGame", "Save Game" },
		{ "GameUI_QuitConfirmationTitle", "Quit Game" },
		{ "GameUI_QuitConfirmationText", "Are you sure you want to quit?" },
		{ "GameUI_Quit", "Quit Game" },
		{ "GameUI_Cancel", "Cancel" },
		{ "GameUI_OK", "OK" },
		{ "GameUI_Console", "Console" },
	};
	for( size_t i = 0; i < sizeof( table ) / sizeof( table[0] ); i++ )
		if( !stricmp( table[i][0], key ))
			return table[i][1];
	return NULL;
}

// localize "#Key" labels, with fallback when the key is unknown
static const char *PCM_Loc( const char *label )
{
	if( !label || label[0] != '#' )
		return label;

	const char *res = L( label );
	if( res && strcmp( res, label + 1 ) && strcmp( res, label ))
		return res;

	const char *fb = PCM_Fallback( label + 1 );
	return fb ? fb : label + 1;
}

// ---------------------------------------------------------------------------
class CMenuPCMain : public CMenuFramework
{
public:
	typedef CMenuFramework BaseClass;
	CMenuPCMain() : CMenuFramework( "CMenuPCMain" )
	{
		m_iNumItems = 0;
		m_iHot = m_iPressed = -1;
		m_bQuitDlg = false;
		m_iDlgPressed = -1;
		m_bLoaded = false;
	}

	void Show() override;
	void Draw() override;
	bool KeyDown( int key ) override;
	bool KeyUp( int key ) override;

	void OpenQuitDialog( void );
	void DrawBehind( void ); // texts only, under another PC window

private:
	void _Init( void ) override;
	void LoadItems( void );
	void AddDefaultItems( void );
	void AddItemDef( const char *label, const char *command, int flags );
	bool ItemVisible( const pcMenuItem_t &it ) const;
	bool CommandSupported( const char *cmd ) const;
	void Execute( const pcMenuItem_t &it );
	void Layout( void );
	int  ItemAt( int x, int y ) const;
	void DrawQuitDialog( void );
	void DialogRects( int r[2][4], int win[4] ) const;

	pcMenuItem_t m_items[PCM_MAX_ITEMS];
	int m_iNumItems;
	bool m_bLoaded;

	// screen rect of each visible item (h = 0 for hidden ones)
	int m_rect[PCM_MAX_ITEMS][4];

	int m_iHot;       // item under the cursor / keyboard focus
	int m_iPressed;   // item pressed by mouse / finger

	bool m_bQuitDlg;
	int m_iDlgPressed;

	pcFont_t m_fMenu, m_fText, m_fTitle;
};

void CMenuPCMain::_Init( void )
{
	// nothing to add: the whole menu is drawn by Draw()
}

void CMenuPCMain::AddItemDef( const char *label, const char *command, int flags )
{
	if( m_iNumItems >= PCM_MAX_ITEMS )
		return;
	pcMenuItem_t &it = m_items[m_iNumItems++];
	Q_strncpy( it.label, label ? label : "", sizeof( it.label ));
	Q_strncpy( it.command, command ? command : "", sizeof( it.command ));
	it.flags = flags;
	if( !it.label[0] )
		it.flags |= PCF_SEPARATOR;
}

void CMenuPCMain::AddDefaultItems( void )
{
	AddItemDef( "#GameUI_GameMenu_ResumeGame", "ResumeGame", PCF_INGAME );
	AddItemDef( "#GameUI_GameMenu_Disconnect", "Disconnect", PCF_INGAME | PCF_NOTSINGLE );
	AddItemDef( "", "", PCF_INGAME );
	AddItemDef( "#GameUI_GameMenu_NewGame", "OpenCreateMultiplayerGameDialog", 0 );
	AddItemDef( "#GameUI_GameMenu_FindServers", "OpenServerBrowser", 0 );
	AddItemDef( "#GameUI_GameMenu_Options", "OpenOptionsDialog", 0 );
	AddItemDef( "Advanced Settings", "OpenAdvancedSettings", 0 );
	AddItemDef( "", "", 0 );
	AddItemDef( "#GameUI_GameMenu_Quit", "Quit", 0 );
}

bool CMenuPCMain::CommandSupported( const char *cmd ) const
{
	// PC dialogs that do not exist in mainui
	static const char *unsupported[] = {
		"OpenPlayerListDialog", "OpenFriendsDialog", "OpenDemoDialog",
		"OpenControllerDialog", "OpenBenchmarkDialog", "OpenAchievementsDialog",
		"OpenCustomMapsDialog", "OpenLoadDemoDialog", "OpenLoadCommentaryDialog",
	};
	for( size_t i = 0; i < sizeof( unsupported ) / sizeof( unsupported[0] ); i++ )
		if( !stricmp( cmd, unsupported[i] ))
			return false;
	return true;
}

void CMenuPCMain::LoadItems( void )
{
	m_iNumItems = 0;

	char *afile = (char *)EngFuncs::COM_LoadFile( "resource/GameMenu.res" );
	if( afile )
	{
		// "GameMenu" { "1" { "label" "#..." "command" "..." "OnlyInGame" "1" } ... }
		char tok[256], key[256];
		char *p = afile;
		int depth = 0;
		bool haveKey = false;
		pcMenuItem_t cur;
		memset( &cur, 0, sizeof( cur ));
		bool hidden = false;

		while(( p = EngFuncs::COM_ParseFile( p, tok, sizeof( tok ))))
		{
			if( tok[0] == '[' )
				continue;

			if( !strcmp( tok, "{" ))
			{
				depth++;
				haveKey = false;
				if( depth == 2 )
				{
					memset( &cur, 0, sizeof( cur ));
					hidden = false;
				}
				continue;
			}
			if( !strcmp( tok, "}" ))
			{
				if( depth == 2 && !hidden )
				{
					if( !cur.command[0] || CommandSupported( cur.command ))
						AddItemDef( cur.label, cur.command, cur.flags );
				}
				depth--;
				haveKey = false;
				continue;
			}

			if( !haveKey )
			{
				Q_strncpy( key, tok, sizeof( key ));
				haveKey = true;
				continue;
			}
			haveKey = false;

			if( depth != 2 )
				continue;

			if( !stricmp( key, "label" )) Q_strncpy( cur.label, tok, sizeof( cur.label ));
			else if( !stricmp( key, "command" )) Q_strncpy( cur.command, tok, sizeof( cur.command ));
			else if( !stricmp( key, "OnlyInGame" ) && atoi( tok )) cur.flags |= PCF_INGAME;
			else if( !stricmp( key, "notsingle" ) && atoi( tok )) cur.flags |= PCF_NOTSINGLE;
			else if( !stricmp( key, "notmulti" ) && atoi( tok )) cur.flags |= PCF_NOTMULTI;
			else if(( !stricmp( key, "notsteam" ) || !stricmp( key, "ConsoleOnly" )) && atoi( tok )) hidden = true;
		}

		EngFuncs::COM_FreeFile( afile );
	}

	if( m_iNumItems == 0 )
	{
		AddDefaultItems();
	}
	else if( EngFuncs::GetCvarFloat( "ui_pc_advitem" ) != 0.0f )
	{
		bool has = false;
		int quit = -1;
		for( int i = 0; i < m_iNumItems; i++ )
		{
			if( !stricmp( m_items[i].command, "OpenAdvancedSettings" )) has = true;
			if( !stricmp( m_items[i].command, "Quit" ) || !stricmp( m_items[i].command, "QuitNoConfirm" )) quit = i;
		}
		if( !has && m_iNumItems < PCM_MAX_ITEMS )
		{
			if( quit < 0 ) quit = m_iNumItems;
			// put it before the separator in front of Quit, if any
			int at = quit;
			if( at > 0 && ( m_items[at - 1].flags & PCF_SEPARATOR ))
				at--;
			for( int i = m_iNumItems; i > at; i-- )
				m_items[i] = m_items[i - 1];
			m_iNumItems++;
			Q_strncpy( m_items[at].label, "Advanced Settings", sizeof( m_items[at].label ));
			Q_strncpy( m_items[at].command, "OpenAdvancedSettings", sizeof( m_items[at].command ));
			m_items[at].flags = 0;
		}
	}

	// [cs16-gloves] "Inventory" (gloves, knife) above Options, also with an own GameMenu.res
	int inv = -1, opt = m_iNumItems;
	for( int i = 0; i < m_iNumItems; i++ )
	{
		if( !stricmp( m_items[i].command, "OpenInventory" )) inv = i;
		if( !stricmp( m_items[i].command, "OpenOptionsDialog" )) opt = i;
	}
	if( inv < 0 && m_iNumItems < PCM_MAX_ITEMS )
	{
		for( int i = m_iNumItems; i > opt; i-- )
			m_items[i] = m_items[i - 1];
		m_iNumItems++;
		Q_strncpy( m_items[opt].label, "Inventory", sizeof( m_items[opt].label ));
		Q_strncpy( m_items[opt].command, "OpenInventory", sizeof( m_items[opt].command ));
		m_items[opt].flags = 0;
	}

	// [cs16-quickmenu] "Quick menu" under "Resume Game" (the first line without it), during a match
	int quick = -1, at = 0;
	for( int i = 0; i < m_iNumItems; i++ )
	{
		if( !stricmp( m_items[i].command, "ui_quickmenu" )) quick = i;
		if( !stricmp( m_items[i].command, "ResumeGame" )) at = i + 1;
	}
	if( quick < 0 && m_iNumItems < PCM_MAX_ITEMS )
	{
		for( int i = m_iNumItems; i > at; i-- )
			m_items[i] = m_items[i - 1];
		m_iNumItems++;
		Q_strncpy( m_items[at].label, "Quick menu", sizeof( m_items[at].label ));
		Q_strncpy( m_items[at].command, "ui_quickmenu", sizeof( m_items[at].command ));
		m_items[at].flags = PCF_INGAME;
	}

	// console button at the top, like the old menu (developer mode or ui_pc_console 1)
	bool hasConsole = false;
	for( int i = 0; i < m_iNumItems; i++ )
		if( !stricmp( m_items[i].command, "OpenConsole" ) || !stricmp( m_items[i].command, "toggleconsole" ))
			hasConsole = true;
	if( !hasConsole && m_iNumItems < PCM_MAX_ITEMS - 1 )
	{
		for( int i = m_iNumItems; i > 0; i-- )
			m_items[i + 1] = m_items[i - 1];
		m_iNumItems += 2;
		Q_strncpy( m_items[0].label, "#GameUI_Console", sizeof( m_items[0].label ));
		Q_strncpy( m_items[0].command, "OpenConsole", sizeof( m_items[0].command ));
		m_items[0].flags = PCF_DEVONLY;
		m_items[1].label[0] = m_items[1].command[0] = 0;
		m_items[1].flags = PCF_DEVONLY | PCF_SEPARATOR;
	}

	m_bLoaded = true;
}

bool CMenuPCMain::ItemVisible( const pcMenuItem_t &it ) const
{
	bool ingame = CL_IsActive();
	bool single = gpGlobals->maxClients < 2;

	if(( it.flags & PCF_DEVONLY ) && !gpGlobals->developer && EngFuncs::GetCvarFloat( "ui_pc_console" ) == 0.0f ) return false;
	if(( it.flags & PCF_INGAME ) && !ingame ) return false;
	if( ingame && single && ( it.flags & PCF_NOTSINGLE )) return false;
	if( ingame && !single && ( it.flags & PCF_NOTMULTI )) return false;
	if( !stricmp( it.command, "ResumeGame" ) && !ingame ) return false;
	if( !stricmp( it.command, "Disconnect" ) && !ingame ) return false;
	return true;
}

void CMenuPCMain::Show( void )
{
	PCScheme_Load();
	LoadItems();
	m_iHot = m_iPressed = -1;
	m_bQuitDlg = false;
	BaseClass::Show();
}

void CMenuPCMain::Execute( const pcMenuItem_t &it )
{
	const char *c = it.command;

	if( !strnicmp( c, "engine ", 7 ))
	{
		char cmd[128];
		snprintf( cmd, sizeof( cmd ), "%s\n", c + 7 );
		EngFuncs::ClientCmd( false, cmd );
	}
	else if( !stricmp( c, "ResumeGame" )) UI_CloseMenu();
	else if( !stricmp( c, "Disconnect" )) EngFuncs::ClientCmd( false, "disconnect\n" );
	else if( !stricmp( c, "OpenCreateMultiplayerGameDialog" ) || !stricmp( c, "OpenNewGameDialog" ) || !stricmp( c, "OpenCreateServer" ))
		UI_CreateGame_Menu();
	else if( !stricmp( c, "OpenServerBrowser" )) UI_InternetGames_Menu();
	else if( !stricmp( c, "OpenLanGames" )) UI_LanGame_Menu();
	else if( !stricmp( c, "OpenMultiplayerMenu" )) UI_MultiPlayer_Menu();
	else if( !stricmp( c, "OpenOptionsDialog" )) UI_Options_Menu();
	else if( !stricmp( c, "OpenAdvancedSettings" )) UI_AdvSettings_Menu();
	else if( !stricmp( c, "OpenInventory" )) UI_Gloves_Menu();
	else if( !stricmp( c, "OpenChangeGameDialog" )) UI_CustomGame_Menu();
	else if( !stricmp( c, "OpenLoadGameDialog" )) UI_LoadGame_Menu();
	else if( !stricmp( c, "OpenSaveGameDialog" )) UI_SaveLoad_Menu();
	else if( !stricmp( c, "OpenConsole" ) || !stricmp( c, "toggleconsole" ))
	{
		if( UI_PCConsole_Open( )) // [cs16-console] new console window (ui_console_native 1 = old console)
			return;
		UI_SetActiveMenu( false );
		EngFuncs::KEY_SetDest( KEY_CONSOLE );
	}
	else if( !stricmp( c, "Quit" )) OpenQuitDialog();
	else if( !stricmp( c, "QuitNoConfirm" )) EngFuncs::ClientCmd( false, "quit \"menu\"\n" );
	else if( c[0] )
	{
		// anything else is a console command
		char cmd[128];
		snprintf( cmd, sizeof( cmd ), "%s\n", c );
		EngFuncs::ClientCmd( false, cmd );
	}
}

void CMenuPCMain::OpenQuitDialog( void )
{
	m_bQuitDlg = true;
	m_iDlgPressed = -1;
}

// ---------------------------------------------------------------------------
// layout + drawing
// ---------------------------------------------------------------------------
void CMenuPCMain::Layout( void )
{
	const pcScheme_t &s = g_pcScheme;
	HFont f = m_fMenu.GetPx( s.menuFont, (int)( (s.menuTall) * PCMain_Scale() + 0.5f ));
	int fh = PC_FontH( f );
	int lineH = (int)( fh * 1.62f );
	int sepH = lineH / 2;

	// height of the visible block
	int total = 0;
	int last = -1;
	for( int i = 0; i < m_iNumItems; i++ )
	{
		if( !ItemVisible( m_items[i] )) continue;
		total += ( m_items[i].flags & PCF_SEPARATOR ) ? sepH : lineH;
		last = i;
	}
	// a separator at the very end takes no space
	if( last >= 0 && ( m_items[last].flags & PCF_SEPARATOR ))
		total -= sepH;

	float sc = PCMain_Scale();
	int x = (int)( 46 * sc );
	int bottom = (int)( ScreenHeight - 70 * sc );
	int y = bottom - total;
	if( y < (int)( 20 * sc )) y = (int)( 20 * sc );

	for( int i = 0; i < m_iNumItems; i++ )
	{
		m_rect[i][0] = m_rect[i][1] = m_rect[i][2] = m_rect[i][3] = 0;
		if( !ItemVisible( m_items[i] )) continue;

		if( m_items[i].flags & PCF_SEPARATOR )
		{
			if( i != last ) y += sepH;
			continue;
		}
		int w = PC_TextW( f, PCM_Loc( m_items[i].label ));
		m_rect[i][0] = x - (int)( 10 * sc );     // a bit wider for fingers
		m_rect[i][1] = y;
		m_rect[i][2] = w + (int)( 20 * sc );
		m_rect[i][3] = lineH;
		y += lineH;
	}
}

int CMenuPCMain::ItemAt( int x, int y ) const
{
	for( int i = 0; i < m_iNumItems; i++ )
	{
		if( m_rect[i][3] <= 0 ) continue;
		if( x >= m_rect[i][0] && x < m_rect[i][0] + m_rect[i][2] && y >= m_rect[i][1] && y < m_rect[i][1] + m_rect[i][3] )
			return i;
	}
	return -1;
}

// ---- [cs16-logo] game logo above the menu items, like CS 1.6 PC ---------------
//   ui_logo 1 = on, 0 = off; ui_logo_file "<path>" = own picture (empty = search below)
static HIMAGE s_hLogo = 0;
static bool s_bLogoTried = false;
static char s_szLogoFile[128];

static HIMAGE PCMain_Logo( void )
{
	const char *want = EngFuncs::GetCvarString( "ui_logo_file" );
	if( !want ) want = "";
	if( s_bLogoTried && !strcmp( want, s_szLogoFile ))
		return s_hLogo;
	s_bLogoTried = true;
	Q_strncpy( s_szLogoFile, want, sizeof( s_szLogoFile ));
	s_hLogo = 0;

	static const char *paths[] = {
		"resource/logo_game.tga", "gfx/shell/logo_game.tga", "gfx/logo_game.tga",
		"logo_game.tga", "resource/logo_game.png", "gfx/shell/logo_game.png"
	};
	if( want[0] && EngFuncs::FileExists( want ))
		s_hLogo = EngFuncs::PIC_Load( want );
	for( size_t i = 0; !s_hLogo && i < sizeof( paths ) / sizeof( paths[0] ); i++ )
		if( EngFuncs::FileExists( paths[i] ))
			s_hLogo = EngFuncs::PIC_Load( paths[i] );
	return s_hLogo;
}

// bottom of the logo just above the first menu item
static void PCMain_DrawLogo( int itemsTop )
{
	const char *on = EngFuncs::GetCvarString( "ui_logo" );
	if( on && on[0] && atof( on ) == 0.0 )
		return;
	HIMAGE h = PCMain_Logo();
	if( !h )
		return;
	int pw = EngFuncs::PIC_Width( h ), ph = EngFuncs::PIC_Height( h );
	if( pw <= 0 || ph <= 0 )
		return;
	float sc = PCMain_Scale();
	float k = ScreenHeight / 768.0f * sc;      // picture made for a 1024x768 screen
	float maxW = ScreenWidth * 0.5f;
	if( pw * k > maxW ) k = maxW / pw;
	int w = (int)( pw * k ), hh = (int)( ph * k );
	int x = (int)( 36 * sc );
	int y = itemsTop - (int)( 12 * sc ) - hh;
	if( y < (int)( 8 * sc )) y = (int)( 8 * sc );
	EngFuncs::PIC_Set( h, 255, 255, 255, 255 );
	EngFuncs::PIC_DrawTrans( x, y, w, hh );
}

static int PCMain_ItemsTop( const int rect[][4], int n )
{
	int top = (int)ScreenHeight;
	for( int i = 0; i < n; i++ )
		if( rect[i][3] > 0 && rect[i][1] < top ) top = rect[i][1];
	return top;
}

void CMenuPCMain::Draw( void )
{
	if( !m_bLoaded )
	{
		PCScheme_Load();
		LoadItems();
	}

	BaseClass::Draw(); // window transitions etc. (no items)

	const pcScheme_t &s = g_pcScheme;
	Layout();

	// mouse hover (the keyboard focus stays where it is when the mouse doesn't move)
	if( !m_bQuitDlg )
	{
		int hot = ItemAt( uiStatic.cursorX, uiStatic.cursorY );
		if( hot >= 0 && hot != m_iHot )
		{
			m_iHot = hot;
			EngFuncs::PlayLocalSound( uiStatic.sounds[SND_MOVE] );
		}
	}

	PCMain_DrawLogo( PCMain_ItemsTop( m_rect, m_iNumItems ));

	HFont f = m_fMenu.GetPx( s.menuFont, (int)( (s.menuTall) * PCMain_Scale() + 0.5f ));
	for( int i = 0; i < m_iNumItems; i++ )
	{
		if( m_rect[i][3] <= 0 ) continue;
		unsigned int col = s.menuText;
		if( i == m_iPressed ) col = s.accent;
		else if( i == m_iHot && !m_bQuitDlg ) col = s.menuTextHot;
		PC_Text( f, m_rect[i][0] + (int)( 10 * PCMain_Scale()), m_rect[i][1], m_rect[i][2], m_rect[i][3],
			PCM_Loc( m_items[i].label ), col, QM_LEFT, true );
	}

	PCModes_Draw( !m_bQuitDlg ); // [cs16-studio] other modes, bottom right

	if( m_bQuitDlg )
		DrawQuitDialog();
}

void CMenuPCMain::DrawBehind( void )
{
	if( !m_bLoaded )
	{
		PCScheme_Load();
		LoadItems();
	}
	const pcScheme_t &s = g_pcScheme;
	Layout();
	PCMain_DrawLogo( PCMain_ItemsTop( m_rect, m_iNumItems ));
	HFont f = m_fMenu.GetPx( s.menuFont, (int)( (s.menuTall) * PCMain_Scale() + 0.5f ));
	for( int i = 0; i < m_iNumItems; i++ )
	{
		if( m_rect[i][3] <= 0 ) continue;
		PC_Text( f, m_rect[i][0] + (int)( 10 * PCMain_Scale()), m_rect[i][1], m_rect[i][2], m_rect[i][3],
			PCM_Loc( m_items[i].label ), s.menuText, QM_LEFT, true );
	}
	PCModes_Draw( false ); // [cs16-studio]
}

void CMenuPCMain::DialogRects( int r[2][4], int win[4] ) const
{
	float sc = PCMain_Scale();
	int w = (int)( 330 * sc ), h = (int)( 130 * sc );
	win[0] = ( (int)ScreenWidth - w ) / 2;
	win[1] = ( (int)ScreenHeight - h ) / 2;
	win[2] = w;
	win[3] = h;

	int bw = (int)( 92 * sc ), bh = (int)( 24 * sc ), gap = (int)( 6 * sc ), pad = (int)( 10 * sc );
	int by = win[1] + h - pad - bh;
	r[1][0] = win[0] + w - pad - bw; r[1][1] = by; r[1][2] = bw; r[1][3] = bh;           // cancel
	r[0][0] = r[1][0] - gap - bw;    r[0][1] = by; r[0][2] = bw; r[0][3] = bh;           // quit
}

void CMenuPCMain::DrawQuitDialog( void )
{
	const pcScheme_t &s = g_pcScheme;
	float sc = PCMain_Scale();

	UI_FillRect( 0, 0, (int)ScreenWidth, (int)ScreenHeight, PackRGBA( 0, 0, 0, 90 ));

	int r[2][4], win[4];
	DialogRects( r, win );

	HFont ft = m_fTitle.GetPx( s.titleFont, (int)( (s.titleTall) * PCMain_Scale() + 0.5f ));
	HFont fx = m_fText.GetPx( s.font, (int)( (s.tall) * PCMain_Scale() + 0.5f ));
	int titleH = (int)( 26 * sc );

	PC_Window( win[0], win[1], win[2], win[3], PCM_Loc( "#GameUI_QuitConfirmationTitle" ), ft, titleH );

	int pad = (int)( 14 * sc );
	PC_Text( fx, win[0] + pad, win[1] + titleH + (int)( 6 * sc ), win[2] - pad * 2, PC_FontH( fx ) * 2,
		PCM_Loc( "#GameUI_QuitConfirmationText" ), s.text, QM_LEFT );

	const char *names[2] = { PCM_Loc( "#GameUI_Quit" ), PCM_Loc( "#GameUI_Cancel" ) };
	for( int i = 0; i < 2; i++ )
	{
		bool down = ( m_iDlgPressed == i );
		PC_Box( r[i][0], r[i][1], r[i][2], r[i][3], s.bg, down );
		if( i == 0 ) // default button gets the dark outline like VGUI
			UI_DrawRectangleExt( r[i][0] - 1, r[i][1] - 1, r[i][2] + 2, r[i][3] + 2, s.borderOuter, 1 );
		PC_Text( fx, r[i][0], r[i][1], r[i][2], r[i][3], names[i], down ? s.textBright : s.text, QM_CENTER );
	}
}

// ---------------------------------------------------------------------------
// input
// ---------------------------------------------------------------------------
static bool PCM_In( const int r[4], int x, int y )
{
	return x >= r[0] && x < r[0] + r[2] && y >= r[1] && y < r[1] + r[3];
}

bool CMenuPCMain::KeyDown( int key )
{
	const int cx = uiStatic.cursorX, cy = uiStatic.cursorY;

	if( m_bQuitDlg )
	{
		int r[2][4], win[4];
		DialogRects( r, win );

		if( key == K_ESCAPE )
		{
			m_bQuitDlg = false;
			return true;
		}
		if( key == K_ENTER || key == K_KP_ENTER )
		{
			EngFuncs::ClientCmd( false, "quit \"menu dialog\"\n" );
			return true;
		}
		if( key == K_MOUSE1 )
		{
			m_iDlgPressed = -1;
			for( int i = 0; i < 2; i++ )
				if( PCM_In( r[i], cx, cy ))
					m_iDlgPressed = i;
		}
		return true;
	}

	if( key == K_ESCAPE )
	{
		if( CL_IsActive( ))
			UI_CloseMenu();
		else
			OpenQuitDialog();
		return true;
	}

	if( key == K_MOUSE1 )
	{
		m_iPressed = ItemAt( cx, cy );
		if( m_iPressed < 0 && PCModes_Key( true )) // [cs16-studio]
			return true;
		if( m_iPressed >= 0 )
			m_iHot = m_iPressed;
		return true;
	}

	if( key == K_UPARROW || key == K_DOWNARROW )
	{
		int dir = ( key == K_UPARROW ) ? -1 : 1;
		int i = m_iHot;
		for( int n = 0; n < m_iNumItems; n++ )
		{
			i += dir;
			if( i < 0 ) i = m_iNumItems - 1;
			if( i >= m_iNumItems ) i = 0;
			if( m_rect[i][3] > 0 )
			{
				m_iHot = i;
				EngFuncs::PlayLocalSound( uiStatic.sounds[SND_MOVE] );
				break;
			}
		}
		return true;
	}

	if(( key == K_ENTER || key == K_KP_ENTER ) && m_iHot >= 0 && m_iHot < m_iNumItems )
	{
		EngFuncs::PlayLocalSound( uiStatic.sounds[SND_LAUNCH] );
		Execute( m_items[m_iHot] );
		return true;
	}

	return BaseClass::KeyDown( key );
}

bool CMenuPCMain::KeyUp( int key )
{
	if( key != K_MOUSE1 )
		return BaseClass::KeyUp( key );

	const int cx = uiStatic.cursorX, cy = uiStatic.cursorY;

	if( m_bQuitDlg )
	{
		int r[2][4], win[4];
		DialogRects( r, win );
		int b = m_iDlgPressed;
		m_iDlgPressed = -1;
		if( b >= 0 && PCM_In( r[b], cx, cy ))
		{
			EngFuncs::PlayLocalSound( uiStatic.sounds[SND_LAUNCH] );
			if( b == 0 )
				EngFuncs::ClientCmd( false, "quit \"menu dialog\"\n" );
			else
				m_bQuitDlg = false;
		}
		return true;
	}

	if( PCModes_Key( false )) // [cs16-studio]
		return true;

	int p = m_iPressed;
	m_iPressed = -1;
	if( p >= 0 && p == ItemAt( cx, cy ))
	{
		EngFuncs::PlayLocalSound( uiStatic.sounds[SND_LAUNCH] );
		Execute( m_items[p] );
	}
	return true;
}

// ---------------------------------------------------------------------------
static CMenuPCMain *s_pPCMain = NULL;

static void PCMain_Precache( void )
{
	EngFuncs::CvarRegister( "ui_pcmenu", "1", FCVAR_ARCHIVE );
	EngFuncs::CvarRegister( "ui_pc_scale", "1", FCVAR_ARCHIVE );
	EngFuncs::CvarRegister( "ui_pc_menuscale", "1", FCVAR_ARCHIVE ); // main menu size
	EngFuncs::CvarRegister( "ui_pc_winscale", "1", FCVAR_ARCHIVE );  // window size
	EngFuncs::CvarRegister( "ui_pc_advitem", "1", FCVAR_ARCHIVE );
	EngFuncs::CvarRegister( "ui_pc_console", "1", FCVAR_ARCHIVE );
	EngFuncs::CvarRegister( "ui_logo", "1", FCVAR_ARCHIVE );       // [cs16-logo] game logo above the menu
	EngFuncs::CvarRegister( "ui_logo_file", "", FCVAR_ARCHIVE );   // own logo picture (empty = logo_game.tga)
	// background cvars (patch_mainui.py [cs16-bgfit] / [cs16-ingamebg]): registered here, at menu start,
	// so the values saved in config.cfg are kept (registered later = the default comes back)
	EngFuncs::CvarRegister( "ui_background_fit", "0", FCVAR_ARCHIVE );
	EngFuncs::CvarRegister( "ui_ingame_transparent", "1", FCVAR_ARCHIVE );
	EngFuncs::CvarRegister( "ui_ingame_shade", "70", FCVAR_ARCHIVE );
	s_pPCMain = new CMenuPCMain();
	PC_SetNoFrame( s_pPCMain );

	// scheme colors for every other mainui page (tables, fields, texts...)
	PC_ApplyGlobalColors();
}

static void PCMain_Shutdown( void )
{
	delete s_pPCMain;
	s_pPCMain = NULL;
}

static void PCMain_Show( void )
{
	if( s_pPCMain )
		s_pPCMain->Show();
}

ADD_MENU4( menu_pcmain, PCMain_Precache, PCMain_Show, PCMain_Shutdown );

// UI_Main_Menu is called by the engine / mainui whenever the main menu opens
void UI_Main_Menu( void )
{
	if( s_pPCMain && EngFuncs::GetCvarFloat( "ui_pcmenu" ) != 0.0f )
		s_pPCMain->Show();
	else
		UI_ClassicMain_Menu();
}

// used by Main.cpp's menu_quit command (patched): true if the PC menu handled it
bool UI_PCMain_QuitDialog( void )
{
	if( !s_pPCMain || EngFuncs::GetCvarFloat( "ui_pcmenu" ) == 0.0f )
		return false;
	if( !s_pPCMain->IsVisible( ))
		s_pPCMain->Show();
	s_pPCMain->OpenQuitDialog();
	return true;
}

// reload TrackerScheme.res and GameMenu.res without restarting
static void PCMain_Reload_f( void )
{
	PCScheme_Load( true );
	if( s_pPCMain && s_pPCMain->IsVisible( ))
		s_pPCMain->Show();
}
ADD_COMMAND( ui_pc_reload, PCMain_Reload_f );

// the PC dialogs draw the main menu texts behind them, like the PC version
void PC_DrawMainMenuBehind( void )
{
	if( s_pPCMain && EngFuncs::GetCvarFloat( "ui_pcmenu" ) != 0.0f )
		s_pPCMain->DrawBehind();
}
