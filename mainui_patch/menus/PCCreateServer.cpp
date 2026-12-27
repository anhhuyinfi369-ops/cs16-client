/*
PCCreateServer.cpp -- [cs16-pcmenu] "Create Server" window in the style of CS 1.6 PC

Tabs: Server (map list, name, password, [gamemodes] game mode + its options, max players,
             bot type ZBot / YaPB, number of bots)
      Game   (time limit, round time, money... server rules)
      Bots   (difficulty, team, quota mode, chatter, weapons)
      Player [nametags] team and character of the player: when the game starts the client
             joins them at once (no team / class menu). Cvars pcsv_join (on/off),
             pcsv_join_team (1 T, 2 CT, 5 auto, 6 spectator), pcsv_join_class (0 random,
             1..4, 5..8 female versions), given to the client in _ui_autojoin.

[pluginmodes] The mode list also shows every addons/amxmodx/configs/<name>.mode file (AMX Mod X
             plugin lists). See "plugin modes" below.

Used instead of the old Create Game page while ui_pcmenu is 1.
The values are kept in archived cvars "pcsv_*" and given to the server
in pcmenu_server.cfg, which is executed right after the map starts.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "Framework.h"
#include "Field.h"
#include "PCScheme.h"
#include "keydefs.h"
#include "MenuStrings.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

void UI_ClassicCreateGame_Menu( void ); // the old page (renamed in CreateGame.cpp by the patch)

// ---------------------------------------------------------------------------
// settings
// ---------------------------------------------------------------------------
struct pcsvChoice_t
{
	const char *label;
	const char *value;
};

enum
{
	SV_DROP = 0,   // drop down list
	SV_CHECK       // check box
};

struct pcsvOpt_t
{
	const char *cvar;      // menu cvar that keeps the value (pcsv_...)
	const char *server;    // server cvar written in pcmenu_server.cfg (NULL = engine cvar handled elsewhere)
	const char *def;
	int type;
	const char *label;
	const pcsvChoice_t *choices;
	int numChoices;
	bool invert;           // check box shows the opposite of the value (Friendly fire off)
};

#define PCSV_COUNT( a ) ( (int)( sizeof( a ) / sizeof( a[0] )))
#define DROP( cv, sv, def, label, ch ) { cv, sv, def, SV_DROP, label, ch, PCSV_COUNT( ch ), false }
#define CHECK( cv, sv, def, label ) { cv, sv, def, SV_CHECK, label, NULL, 0, false }
#define CHECKINV( cv, sv, def, label ) { cv, sv, def, SV_CHECK, label, NULL, 0, true }

static const pcsvChoice_t s_players[] = {
	{ "2", "2" }, { "4", "4" }, { "6", "6" }, { "8", "8" }, { "10", "10" },
	{ "12", "12" }, { "16", "16" }, { "20", "20" }, { "24", "24" }, { "32", "32" } };
static const pcsvChoice_t s_bots[] = {
	{ "No bots", "0" }, { "1 bot", "1" }, { "2 bots", "2" }, { "4 bots", "4" }, { "6 bots", "6" },
	{ "8 bots", "8" }, { "10 bots", "10" }, { "12 bots", "12" }, { "16 bots", "16" }, { "20 bots", "20" },
	{ "24 bots", "24" }, { "31 bots", "31" } };
static const pcsvChoice_t s_diff[] = { { "Easy", "0" }, { "Normal", "1" }, { "Hard", "2" }, { "Expert", "3" } };
static const pcsvChoice_t s_team[] = { { "Any team", "any" }, { "Terrorists", "T" }, { "Counter-Terrorists", "CT" } };
static const pcsvChoice_t s_quota[] = { { "Normal", "normal" }, { "Fill", "fill" }, { "Match", "match" } };
static const pcsvChoice_t s_chatter[] = { { "Off", "off" }, { "Radio only", "radio" }, { "Minimal", "minimal" }, { "Normal", "normal" } };
static const pcsvChoice_t s_time[] = {
	{ "No limit", "0" }, { "10 min", "10" }, { "15 min", "15" }, { "20 min", "20" }, { "25 min", "25" },
	{ "30 min", "30" }, { "45 min", "45" }, { "60 min", "60" } };
static const pcsvChoice_t s_round[] = {
	{ "1:30", "1.5" }, { "1:45", "1.75" }, { "2:00", "2" }, { "2:30", "2.5" }, { "3:00", "3" },
	{ "4:00", "4" }, { "5:00", "5" }, { "9:00", "9" } };
static const pcsvChoice_t s_freeze[] = { { "None", "0" }, { "3 sec", "3" }, { "6 sec", "6" }, { "10 sec", "10" }, { "15 sec", "15" } };
static const pcsvChoice_t s_buy[] = { { "15 sec", "0.25" }, { "30 sec", "0.5" }, { "45 sec", "0.75" }, { "1 min", "1" }, { "1:30", "1.5" }, { "No limit", "999" } };
static const pcsvChoice_t s_money[] = {
	{ "$800", "800" }, { "$1600", "1600" }, { "$3000", "3000" }, { "$5000", "5000" },
	{ "$10000", "10000" }, { "$16000", "16000" } };
static const pcsvChoice_t s_c4[] = { { "25 sec", "25" }, { "35 sec", "35" }, { "45 sec", "45" }, { "60 sec", "60" }, { "90 sec", "90" } };
static const pcsvChoice_t s_rounds[] = { { "No limit", "0" }, { "10", "10" }, { "15", "15" }, { "20", "20" }, { "24", "24" }, { "30", "30" } };

// [gamemodes] game modes and bot type
static const pcsvChoice_t s_gmMode[] = {
	{ "Classic", "0" }, { "Team Deathmatch", "1" }, { "Deathmatch", "2" }, { "Gun Random", "3" }, { "Knife", "4" } };

// [pluginmodes] the list on the screen: the modes above, then the *.mode files.
// Value of a plugin mode = "plugin:<name>": read as a number it is 0, so every other part of the
// menu treats it as Classic, which is the base of all plugin modes.
#define PCSV_MODE_DIR     "addons/amxmodx/configs/"
#define PCSV_MODE_INI     PCSV_MODE_DIR "plugins-mode.ini"
#define PCSV_MODE_PREFIX  "plugin:"
#define PCSV_MAX_PLUGIN_MODES 48
static pcsvChoice_t s_gmModeAll[PCSV_COUNT( s_gmMode ) + PCSV_MAX_PLUGIN_MODES];
static char s_pluginModeName[PCSV_MAX_PLUGIN_MODES][64];
static char s_pluginModeValue[PCSV_MAX_PLUGIN_MODES][80];

static const pcsvChoice_t s_gmFrags[] = {
	{ "No limit", "0" }, { "10", "10" }, { "20", "20" }, { "30", "30" }, { "50", "50" },
	{ "75", "75" }, { "100", "100" }, { "150", "150" }, { "200", "200" } };
static const pcsvChoice_t s_gmRespawn[] = { { "1 sec", "1" }, { "2 sec", "2" }, { "3 sec", "3" }, { "5 sec", "5" }, { "10 sec", "10" } };
static const pcsvChoice_t s_gmProtect[] = { { "None", "0" }, { "1 sec", "1" }, { "2 sec", "2" }, { "3 sec", "3" }, { "5 sec", "5" } };
static const pcsvChoice_t s_gmWeapons[] = { { "Free", "0" }, { "Paid ($)", "1" } };
static const pcsvChoice_t s_gmPlayAs[] = { { "Teams (T vs CT)", "0" }, { "Free for all", "1" } };
static const pcsvChoice_t s_gmSpeed[] = { { "Normal", "1" }, { "Fast", "1.25" }, { "Very fast", "1.5" } };
static const pcsvChoice_t s_gmOnOff[] = { { "Off", "0" }, { "On", "1" } };
static const pcsvChoice_t s_gmGunChange[] = { { "Every spawn", "0" }, { "Every kill", "1" } };
static const pcsvChoice_t s_botType[] = { { "ZBot (CS bot)", "0" }, { "YaPB", "1" } };

// Server tab (besides map list, name and password)
static pcsvOpt_t s_optServer[] = {
	DROP( "pcsv_maxplayers", NULL, "20", "Max. players", s_players ),
	DROP( "pcsv_bot_quota", "bot_quota", "10", "Bots", s_bots ),
	DROP( "pcsv_bottype", NULL, "0", "Bot type", s_botType ),
	CHECK( "pcsv_lan", NULL, "0", "LAN game only" ),
};
enum { SO_MAXPLAYERS = 0, SO_BOTS, SO_BOTTYPE, SO_LAN };

// [gamemodes] Game mode group of the Server tab (values written by Start())
static pcsvOpt_t s_optMode[] = {
	DROP( "pcsv_gamemode", NULL, "0", "Mode", s_gmMode ), // [pluginmodes] list replaced by PCSV_ScanPluginModes
	DROP( "pcsv_gm_frags", NULL, "50", "Frag limit", s_gmFrags ),
	DROP( "pcsv_gm_respawn", NULL, "3", "Respawn delay", s_gmRespawn ),
	DROP( "pcsv_gm_protect", NULL, "3", "Spawn protection", s_gmProtect ),
	DROP( "pcsv_gm_weapons", NULL, "0", "Weapons", s_gmWeapons ),
	DROP( "pcsv_gm_playas", NULL, "0", "Play as", s_gmPlayAs ),
	DROP( "pcsv_gm_speed", NULL, "1.25", "Run speed", s_gmSpeed ),
	DROP( "pcsv_gm_randspawn", NULL, "1", "Random spawn", s_gmOnOff ),
	DROP( "pcsv_gm_gunchange", NULL, "1", "Gun changes", s_gmGunChange ),
};
enum { GM_MODE = 0, GM_FRAGS, GM_RESPAWN, GM_PROTECT, GM_WEAPONS, GM_PLAYAS, GM_SPEED, GM_RANDSPAWN, GM_GUNCHANGE };
#define GM_MAX_ROWS 7

// Game tab
static pcsvOpt_t s_optGame[] = {
	DROP( "pcsv_timelimit", "mp_timelimit", "20", "Time limit", s_time ),
	DROP( "pcsv_roundtime", "mp_roundtime", "2.5", "Round time", s_round ),
	DROP( "pcsv_freezetime", "mp_freezetime", "3", "Freeze time", s_freeze ),
	DROP( "pcsv_buytime", "mp_buytime", "0.5", "Buy time", s_buy ),
	DROP( "pcsv_startmoney", "mp_startmoney", "800", "Start money", s_money ),
	DROP( "pcsv_c4timer", "mp_c4timer", "35", "C4 timer", s_c4 ),
	DROP( "pcsv_maxrounds", "mp_maxrounds", "0", "Max. rounds", s_rounds ),
	CHECK( "pcsv_flashlight", "mp_flashlight", "1", "Allow flashlight" ),
	CHECK( "pcsv_footsteps", "mp_footsteps", "1", "Footsteps" ),
	CHECK( "pcsv_spectators", "allow_spectators", "1", "Allow spectators" ),
	CHECK( "pcsv_tkpunish", "mp_tkpunish", "0", "Punish team killers" ),
	CHECKINV( "pcsv_friendlyfire", "mp_friendlyfire", "0", "Friendly fire off" ),      // [gamemodes] was on the Server tab
	CHECK( "pcsv_autoteambalance", "mp_autoteambalance", "1", "Auto team balance" ),
};

// Bots tab
static pcsvOpt_t s_optBots[] = {
	DROP( "pcsv_bot_quota", "bot_quota", "10", "Number of bots", s_bots ),
	DROP( "pcsv_bot_difficulty", "bot_difficulty", "1", "Difficulty", s_diff ),
	DROP( "pcsv_bot_join_team", "bot_join_team", "any", "Bots join", s_team ),
	DROP( "pcsv_bot_quota_mode", "bot_quota_mode", "normal", "Quota mode", s_quota ),
	DROP( "pcsv_bot_chatter", "bot_chatter", "normal", "Radio chatter", s_chatter ),
	CHECK( "pcsv_bot_snipers", "bot_allow_snipers", "1", "Allow sniper rifles" ),
	CHECK( "pcsv_bot_shotguns", "bot_allow_shotguns", "1", "Allow shotguns" ),
	CHECK( "pcsv_bot_mg", "bot_allow_machine_guns", "1", "Allow machine guns" ),
	CHECK( "pcsv_bot_grenades", "bot_allow_grenades", "1", "Allow grenades" ),
	CHECK( "pcsv_bot_defer", "bot_defer_to_human", "0", "Bots let humans do objectives" ),
};

// [nametags] Player tab
static pcsvOpt_t s_optPlayer[] = {
	CHECK( "pcsv_join", NULL, "1", "Auto-join this team and character when the game starts" ),
};

struct pcsvMap_t
{
	char name[64];
};

#define PCSV_MAX_MAPS 512

// ---------------------------------------------------------------------------
class CMenuPCCreateServer;

// field placed in screen pixels
class CPCField : public CMenuField
{
public:
	void PlaceScreen( const Point &windowOffset, int x, int y, int w, int h, HFont f )
	{
		iFlags |= QMF_DISABLESCAILING;
		pos.x = x - windowOffset.x;
		pos.y = y - windowOffset.y;
		size.w = w;
		size.h = h;
		font = f;
		charSize = g_FontMgr->GetFontTall( f );
		// the window draws the sunken box, the field only the text
		szBackground = PC_ClearPic();
	}
};

class CPCServerPanel : public CMenuBaseItem
{
public:
	CPCServerPanel() : owner( NULL ) {}
	void VidInit() override;
	void Draw() override;
	bool KeyDown( int key ) override;
	bool KeyUp( int key ) override;
	CMenuPCCreateServer *owner;
};

class CPCServerOverlay : public CMenuBaseItem
{
public:
	CPCServerOverlay() : owner( NULL ) {}
	void VidInit() override;
	void Draw() override;
	CMenuPCCreateServer *owner;
};

class CMenuPCCreateServer : public CMenuFramework
{
public:
	typedef CMenuFramework BaseClass;
	CMenuPCCreateServer();

	void Show() override;
	bool KeyDown( int key ) override;

	// layout (screen pixels)
	float k;
	int wx, wy, ww, wh;
	int U( float v ) const { return (int)( v * k + 0.5f ); }
	int X( float v ) const { return wx + U( v ); }
	int Y( float v ) const { return wy + U( v ); }
	void Layout( void );

	void DrawPanel( void );
	void DrawOverlay( void );
	bool PanelKeyDown( int key );
	bool PanelKeyUp( int key );

	CPCServerPanel panel;
	CPCServerOverlay overlay;
	CPCField hostName;
	CPCField password;

	pcFont_t fText, fTitle, fTab;

	int m_iTab;

	// map list
	pcsvMap_t m_maps[PCSV_MAX_MAPS];
	int m_iNumMaps;
	int m_iMap;
	float m_flListScroll;     // pixels
	bool m_bListDown;
	bool m_bListMoved;
	int m_iListDownY;
	float m_flListDownScroll;
	void LoadMaps( void );
	void ListRect( int &x, int &y, int &w, int &h ) const;
	int  ListRowH( void ) const;

	// drop down
	const pcsvOpt_t *m_pDrop;  // open list, NULL = closed
	int m_dropRect[4];         // the box that opened it
	int m_iDropHot;
	float m_flDropScroll;      // [pluginmodes] pixels, long lists only
	float m_flDropDownScroll;
	int m_iDropDownY;
	bool m_bDropDown, m_bDropMoved;
	int DropRows( void ) const; // rows on the screen
	void DropClampScroll( void );
	void DragDrop( void );
	void DropListRect( int r[4] ) const;

	// confirm dialog (new game while playing)
	bool m_bConfirm;

	int m_iPressed; // button id while pressed

	// window drag by the title bar
	bool m_bDrag;
	int m_iDragX, m_iDragY, m_iDragStartX, m_iDragStartY, m_iDragCurX, m_iDragCurY;
	void PlaceFields( void );

	void DrawDrop( const pcsvOpt_t *o, int x, int y, int w, bool label = true );
	void DrawGroup( int x, int y, int w, int h, const char *title ); // [gamemodes] etched frame
	int ModeRows( const pcsvOpt_t *rows[GM_MAX_ROWS] ) const;                   // [gamemodes] options of the mode
	void DrawCheck( const pcsvOpt_t *o, int x, int y );
	void OptRect( const pcsvOpt_t *o, int x, int y, int w, int r[4] ) const;

	void ButtonRects( int r[3][4] ) const; // start, cancel, advanced
	void TabRects( int r[4][4] ) const;

	// [nametags] Player tab: team buttons and character tiles
	void PlayerTeamRect( int i, int r[4] ) const;
	void PlayerTileRect( int i, int r[4] ) const; // 0..4 first row (4 + random), 5..8 female
	void DrawPlayerTab( HFont f );
	bool PlayerTabClick( void );
	void CloseRect( int r[4] ) const;

	// option positions for the active tab
	struct placed_t { const pcsvOpt_t *o; int x, y, w; int lx; }; // lx: label on the left (0 = above)
	placed_t m_placed[24];
	int m_iNumPlaced;
	void PlaceOptions( void );

	void Start( void );
	void UpdateFields( void );

private:
	void _Init( void ) override;
	void _VidInit( void ) override;
};

// ---------------------------------------------------------------------------
CMenuPCCreateServer::CMenuPCCreateServer() : CMenuFramework( "CMenuPCCreateServer" )
{
	k = 1.0f;
	wx = wy = ww = wh = 0;
	m_iTab = 0;
	m_iNumMaps = 0;
	m_iMap = 0;
	m_flListScroll = 0;
	m_bListDown = m_bListMoved = false;
	m_iListDownY = 0;
	m_flListDownScroll = 0;
	m_pDrop = NULL;
	m_iDropHot = -1;
	m_flDropScroll = m_flDropDownScroll = 0;
	m_iDropDownY = 0;
	m_bDropDown = m_bDropMoved = false;
	m_bConfirm = false;
	m_iPressed = -1;
	m_iNumPlaced = 0;
	m_bDrag = false;
	m_iDragX = m_iDragY = m_iDragStartX = m_iDragStartY = m_iDragCurX = m_iDragCurY = 0;
}

#include "PCStudio.h" // [cs16-studio] UI_PCServer_*, UI_PCLoading_StartMap

// the engine puts the default back when an existing cvar is registered again,
// so keep the value that is already there (from config.cfg)
static void PCSV_RegisterKeep( const char *name, const char *def )
{
	const char *cur = EngFuncs::GetCvarString( name );
	if( cur && cur[0] )
	{
		char keep[128];
		Q_strncpy( keep, cur, sizeof( keep ));
		EngFuncs::CvarRegister( name, keep, FCVAR_ARCHIVE );
	}
	else EngFuncs::CvarRegister( name, def, FCVAR_ARCHIVE );
}

// The engine does not save "hostname" to config.cfg, so the name typed here is kept
// in an archived cvar of the menu. Quotes, backslashes and line breaks would break a cfg line.
static void PCSV_SaveHostName( const char *name )
{
	char clean[64];
	int n = 0;
	for( ; name && *name && n < (int)sizeof( clean ) - 1; name++ )
	{
		if( *name == '"' || *name == '\\' || (byte)*name < ' ' )
			continue;
		clean[n++] = *name;
	}
	clean[n] = 0;
	EngFuncs::CvarSetString( "pcsv_hostname", clean );
}

static void PCSV_HostNameChanged( CMenuBaseItem *pSelf, void * )
{
	PCSV_SaveHostName( ((CMenuField *)pSelf)->GetBuffer( ));
}

static void PCSV_RegisterCvars( void )
{
	pcsvOpt_t *lists[5] = { s_optServer, s_optGame, s_optBots, s_optPlayer, s_optMode };
	int counts[5] = { PCSV_COUNT( s_optServer ), PCSV_COUNT( s_optGame ), PCSV_COUNT( s_optBots ), PCSV_COUNT( s_optPlayer ), PCSV_COUNT( s_optMode ) };
	for( int l = 0; l < 5; l++ )
		for( int i = 0; i < counts[l]; i++ )
			PCSV_RegisterKeep( lists[l][i].cvar, lists[l][i].def );
	PCSV_RegisterKeep( "pcsv_map", "" );
	PCSV_RegisterKeep( "pcsv_hostname", "" );
	PCSV_RegisterKeep( "pcsv_join_team", "1" );  // [nametags]
	PCSV_RegisterKeep( "pcsv_join_class", "0" );
	{
		// the engine gives NULL for a cvar that does not exist yet
		const char *aj = EngFuncs::GetCvarString( "_ui_autojoin" );
		if( !aj || !aj[0] )
			EngFuncs::CvarRegister( "_ui_autojoin", "0", 0 ); // read by the client (nametags.cpp)
	}
}

// ---------------------------------------------------------------------------
// [pluginmodes] modes made with AMX Mod X plugins
//
//   addons/amxmodx/configs/zombie-hero.mode   a plugin list, written like plugins.ini:
//                                             zombie_plague4.amxx
//                                             (one plugin per line)
//
// The mode list shows the file name without ".mode". Start copies the whole file over
// addons/amxmodx/configs/plugins-mode.ini, and AMX Mod X loads every configs/plugins-*.ini when
// the map starts. plugins-mode.ini is never created: when it does not exist nothing is written.
// All other modes (Classic, TDM...) make plugins-mode.ini empty.
// ---------------------------------------------------------------------------
static bool PCSV_FileExists( const char *path )
{
	// not COM_LoadFile: an empty plugins-mode.ini is fine too
	int n = 0;
	char **files = EngFuncs::GetFilesList( path, &n, true );
	return files && n > 0;
}

static const char *PCSV_PluginMode( void ) // name of the chosen plugin mode or NULL
{
	const char *v = EngFuncs::GetCvarString( "pcsv_gamemode" );
	const size_t n = sizeof( PCSV_MODE_PREFIX ) - 1;
	return ( v && !strncmp( v, PCSV_MODE_PREFIX, n ) && v[n] ) ? v + n : NULL;
}

static int PCSV_CompareNames( const void *a, const void *b )
{
	return stricmp( (const char *)a, (const char *)b );
}

static void PCSV_ScanPluginModes( void )
{
	int n = 0;
	for( int i = 0; i < PCSV_COUNT( s_gmMode ); i++ )
		s_gmModeAll[n++] = s_gmMode[i];

	int numFiles = 0, count = 0;
	char **files = EngFuncs::GetFilesList( PCSV_MODE_DIR "*.mode", &numFiles, true );
	for( int i = 0; files && i < numFiles && count < PCSV_MAX_PLUGIN_MODES; i++ )
	{
		const char *name = files[i];
		for( const char *p = files[i]; *p; p++ )
			if( *p == '/' || *p == '\\' ) name = p + 1;

		const int len = (int)strlen( name ) - 5; // ".mode"
		if( len <= 0 || len >= (int)sizeof( s_pluginModeName[0] ) || stricmp( name + len, ".mode" ))
			continue;
		if( strpbrk( name, "\";" )) // cannot be kept in config.cfg
			continue;
		memcpy( s_pluginModeName[count], name, len );
		s_pluginModeName[count++][len] = 0;
	}
	qsort( s_pluginModeName, count, sizeof( s_pluginModeName[0] ), PCSV_CompareNames );

	for( int i = 0; i < count; i++ )
	{
		if( i > 0 && !stricmp( s_pluginModeName[i], s_pluginModeName[i - 1] ))
			continue; // the same file in two search paths
		snprintf( s_pluginModeValue[i], sizeof( s_pluginModeValue[i] ), "%s%s", PCSV_MODE_PREFIX, s_pluginModeName[i] );
		s_gmModeAll[n].label = s_pluginModeName[i];
		s_gmModeAll[n++].value = s_pluginModeValue[i];
	}

	s_optMode[GM_MODE].choices = s_gmModeAll;
	s_optMode[GM_MODE].numChoices = n;

	// the chosen .mode file was deleted: back to classic
	if( PCSV_PluginMode( ))
	{
		const char *v = EngFuncs::GetCvarString( "pcsv_gamemode" );
		bool found = false;
		for( int i = 0; i < n; i++ )
			if( !stricmp( v, s_gmModeAll[i].value ))
				found = true;
		if( !found )
			EngFuncs::CvarSetString( "pcsv_gamemode", "0" );
	}
}

// the plugins of a .mode file for the info text: "a.amxx, b.amxx"
static void PCSV_PluginModeInfo( const char *mode, char *out, int size )
{
	char path[160];
	out[0] = 0;
	snprintf( path, sizeof( path ), PCSV_MODE_DIR "%s.mode", mode );
	int len = 0, n = 0;
	char *data = (char *)EngFuncs::COM_LoadFile( path, &len );
	if( !data )
		return;

	for( int i = 0; i < len; )
	{
		char word[64];
		int w = 0;
		while( i < len && ( data[i] == ' ' || data[i] == '\t' )) i++;
		while( i < len && (byte)data[i] > ' ' && data[i] != ';' )
		{
			if( w < (int)sizeof( word ) - 1 ) word[w++] = data[i];
			i++;
		}
		word[w] = 0;
		while( i < len && data[i] != '\n' ) i++; // rest of the line: "debug" or a comment
		i++;
		if( strstr( word, ".amxx" ) && n < size - 1 )
		{
			n += snprintf( out + n, size - n, "%s%s", n ? ", " : "", word );
			if( n > size - 1 ) n = size - 1;
		}
	}
	EngFuncs::COM_FreeFile( data );
}

// before the map starts: plugins-mode.ini = the .mode file of a plugin mode, empty for all other modes
static void PCSV_WritePluginMode( void )
{
	if( !PCSV_FileExists( PCSV_MODE_INI ))
		return;

	char *data = NULL;
	int len = 0;
	const char *mode = PCSV_PluginMode();
	if( mode )
	{
		char path[160];
		snprintf( path, sizeof( path ), PCSV_MODE_DIR "%s.mode", mode );
		data = (char *)EngFuncs::COM_LoadFile( path, &len );
	}

	const char *src = data;
	if( src && len >= 3 && !memcmp( src, "\xEF\xBB\xBF", 3 )) // UTF-8 mark of some editors, AMXX would skip the first plugin
	{
		src += 3;
		len -= 3;
	}
	if( !src || len <= 0 )
	{
		src = "\n"; // the engine does not write files of 0 bytes
		len = 1;
	}

	if( !EngFuncs::COM_SaveFile( PCSV_MODE_INI, src, len ))
		Con_Printf( "Create Server: could not write %s\n", PCSV_MODE_INI );
	if( data )
		EngFuncs::COM_FreeFile( data );
}

void CMenuPCCreateServer::_Init( void )
{
	PCSV_RegisterCvars();
	PC_SetNoFrame( this );

	panel.owner = this;
	panel.SetRect( 0, 0, 1024, 768 );
	overlay.owner = this;
	overlay.SetRect( 0, 0, 1024, 768 );

	hostName.szName = "";
	hostName.iMaxLength = 28;
	hostName.eTextAlignment = QM_LEFT;
	hostName.LinkCvar( "hostname" );
	hostName.onChanged = PCSV_HostNameChanged; // saved while typing, also when no map is started

	password.szName = "";
	password.iMaxLength = 16;
	password.eTextAlignment = QM_LEFT;
	password.bHideInput = true;
	password.LinkCvar( "sv_password" );

	AddItem( panel );
	AddItem( hostName );
	AddItem( password );
	AddItem( overlay );
}

void CMenuPCCreateServer::Layout( void )
{
	float user = PCWin_Scale(); // ui_pc_scale * ui_pc_winscale

	k = ScreenHeight / 640.0f * user;
	float kw = ScreenWidth * 0.96f / 640.0f;
	float kh = ScreenHeight * 0.96f / 500.0f;
	if( k > kw ) k = kw;
	if( k > kh ) k = kh;

	ww = U( 640 );
	wh = U( 500 );
	wx = ( (int)ScreenWidth - ww ) / 2 + m_iDragX;
	wy = ( (int)ScreenHeight - wh ) / 2 + m_iDragY;

	// keep the title bar reachable
	if( wx > ScreenWidth - U( 60 )) wx = (int)ScreenWidth - U( 60 );
	if( wx + ww < U( 60 )) wx = U( 60 ) - ww;
	if( wy < 0 ) wy = 0;
	if( wy > ScreenHeight - U( 26 )) wy = (int)ScreenHeight - U( 26 );
}

void CMenuPCCreateServer::PlaceFields( void )
{
	HFont f = fText.GetPx( g_pcScheme.font, U( 12.5f ));
	Point off = pos.Scale();
	hostName.PlaceScreen( off, X( 400 ) + U( 6 ), Y( 80 ), U( 200 - 10 ), U( 22 ), f );
	password.PlaceScreen( off, X( 400 ) + U( 6 ), Y( 104 ), U( 200 - 10 ), U( 22 ), f );
}

void CMenuPCCreateServer::_VidInit( void )
{
	Layout();
	PCScheme_Load();

	PlaceFields();
	UpdateFields();
}

void CMenuPCCreateServer::UpdateFields( void )
{
	bool show = ( m_iTab == 0 ) && !m_bConfirm;
	hostName.SetVisibility( show );
	password.SetVisibility( show );
	if( m_pDrop )
	{
		hostName.iFlags |= QMF_INACTIVE;
		password.iFlags |= QMF_INACTIVE;
	}
	else
	{
		hostName.iFlags &= ~QMF_INACTIVE;
		password.iFlags &= ~QMF_INACTIVE;
	}
}

void CMenuPCCreateServer::LoadMaps( void )
{
	m_iNumMaps = 0;
	Q_strncpy( m_maps[m_iNumMaps++].name, "< Random Map >", sizeof( m_maps[0].name ));

	char *afile = NULL;
	if( EngFuncs::CreateMapsList( true ))
		afile = (char *)EngFuncs::COM_LoadFile( "maps.lst", NULL );

	if( afile )
	{
		char *p = afile;
		char token[1024];
		while(( p = EngFuncs::COM_ParseFile( p, token, sizeof( token ))) != NULL && m_iNumMaps < PCSV_MAX_MAPS )
		{
			char name[64];
			Q_strncpy( name, token, sizeof( name ));
			// map title follows the name
			p = EngFuncs::COM_ParseFile( p, token, sizeof( token ));
			if( !strncmp( name, "tr_", 3 ))
			{
				if( !p ) break;
				continue;
			}
			Q_strncpy( m_maps[m_iNumMaps++].name, name, sizeof( m_maps[0].name ));
			if( !p ) break;
		}
		EngFuncs::COM_FreeFile( afile );
	}

	// select the last used map
	m_iMap = 0;
	const char *last = EngFuncs::GetCvarString( "pcsv_map" );
	for( int i = 1; i < m_iNumMaps; i++ )
		if( last && !stricmp( last, m_maps[i].name ))
			m_iMap = i;
}

void CMenuPCCreateServer::Show( void )
{
	PCSV_RegisterCvars();
	PCSV_ScanPluginModes(); // [pluginmodes]
	UI_LoadScriptConfig();
	PCScheme_Load();
	LoadMaps();

	m_pDrop = NULL;
	m_bConfirm = false;
	m_iPressed = -1;
	m_bListDown = false;

	// max players from the engine value
	int mp = (int)EngFuncs::GetCvarFloat( "maxplayers" );
	if( mp >= 2 )
	{
		char b[16];
		snprintf( b, sizeof( b ), "%d", mp );
		EngFuncs::CvarSetString( "pcsv_maxplayers", b );
	}
	EngFuncs::CvarSetValue( "pcsv_lan", EngFuncs::GetCvarFloat( "sv_lan" ));
	if( EngFuncs::GetCvarFloat( "pcsv_gm_weapons" ) > 1.0f ) // [gamemodes] old 4-choice value
		EngFuncs::CvarSetValue( "pcsv_gm_weapons", 1.0f );

	hostName.UpdateCvar( true );
	const char *savedName = EngFuncs::GetCvarString( "pcsv_hostname" );
	if( savedName && savedName[0] )
		hostName.SetBuffer( savedName );
	password.UpdateCvar( true );

	BaseClass::Show();

	// scroll so the selected map can be seen
	int lx, ly, lw, lh;
	ListRect( lx, ly, lw, lh );
	int rh = ListRowH();
	m_flListScroll = 0;
	if( rh > 0 && ( m_iMap + 1 ) * rh > lh )
		m_flListScroll = ( m_iMap + 1 ) * rh - lh + rh;
	UpdateFields();
}

bool CMenuPCCreateServer::KeyDown( int key )
{
	if( key == K_ESCAPE )
	{
		if( m_pDrop ) { m_pDrop = NULL; UpdateFields(); return true; }
		if( m_bConfirm ) { m_bConfirm = false; UpdateFields(); return true; }
		Hide();
		return true;
	}
	return BaseClass::KeyDown( key );
}

// ---------------------------------------------------------------------------
// geometry
// ---------------------------------------------------------------------------
void CMenuPCCreateServer::ListRect( int &x, int &y, int &w, int &h ) const
{
	x = X( 30 ); y = Y( 86 ); w = U( 220 ); h = U( 348 );
}

int CMenuPCCreateServer::ListRowH( void ) const
{
	return U( 20 );
}

void CMenuPCCreateServer::ButtonRects( int r[3][4] ) const
{
	int bw = U( 76 ), bh = U( 24 ), gap = U( 6 );
	int by = Y( 500 - 12 - 24 );
	r[1][0] = X( 640 - 10 ) - bw; r[1][1] = by; r[1][2] = bw; r[1][3] = bh; // cancel
	r[0][0] = r[1][0] - gap - bw; r[0][1] = by; r[0][2] = bw; r[0][3] = bh; // start
	r[2][0] = X( 10 ); r[2][1] = by; r[2][2] = U( 130 ); r[2][3] = bh;        // advanced (game tab)
}

void CMenuPCCreateServer::TabRects( int r[4][4] ) const
{
	static const char *names[4] = { "Server", "Game", "Bots", "Player" };
	int x = X( 12 );
	for( int i = 0; i < 4; i++ )
	{
		int tw = PC_TextW( const_cast<pcFont_t &>( fTab ).GetPx( g_pcScheme.font, U( 12.5f )), L( names[i] )) + U( 26 );
		r[i][0] = x; r[i][1] = Y( 32 ); r[i][2] = tw; r[i][3] = U( 25 );
		x += tw + U( 2 );
	}
}

void CMenuPCCreateServer::CloseRect( int r[4] ) const
{
	r[0] = X( 640 - 8 - 16 ); r[1] = Y( 5 ); r[2] = U( 16 ); r[3] = U( 16 );
}

void CMenuPCCreateServer::PlaceOptions( void )
{
	m_iNumPlaced = 0;
	if( m_iTab == 0 )
	{
		// [gamemodes] label | box rows: Game mode group, then Players group
		int lx = X( 282 ), bx = X( 400 ), bw = U( 210 );
		m_placed[m_iNumPlaced++] = { &s_optMode[GM_MODE], bx, Y( 150 ), bw, lx };
		const pcsvOpt_t *rows[GM_MAX_ROWS];
		int n = ModeRows( rows );
		for( int i = 0; i < n; i++ )
			m_placed[m_iNumPlaced++] = { rows[i], bx, Y( 176 + i * 24 ), bw, lx };
		m_placed[m_iNumPlaced++] = { &s_optServer[SO_MAXPLAYERS], bx, Y( 366 ), U( 96 ), lx };
		m_placed[m_iNumPlaced++] = { &s_optServer[SO_LAN], X( 508 ), Y( 370 ), 0, 0 };
		m_placed[m_iNumPlaced++] = { &s_optServer[SO_BOTTYPE], bx, Y( 392 ), bw, lx };
		m_placed[m_iNumPlaced++] = { &s_optServer[SO_BOTS], bx, Y( 418 ), bw, lx };
		return;
	}

	if( m_iTab == 3 ) // [nametags]
	{
		m_placed[m_iNumPlaced++] = { &s_optPlayer[0], X( 28 ), Y( 420 ), 0 };
		return;
	}

	pcsvOpt_t *list = m_iTab == 1 ? s_optGame : s_optBots;
	int n = m_iTab == 1 ? PCSV_COUNT( s_optGame ) : PCSV_COUNT( s_optBots );

	// drop downs in two columns, check boxes below
	int drops = 0;
	for( int i = 0; i < n; i++ )
		if( list[i].type == SV_DROP ) drops++;
	int perCol = ( drops + 1 ) / 2;
	int d = 0, c = 0;
	int top = 116;
	int checksY = top + perCol * 58 + 6;
	for( int i = 0; i < n; i++ )
	{
		if( list[i].type == SV_DROP )
		{
			int col = d / perCol, row = d % perCol;
			m_placed[m_iNumPlaced++] = { &list[i], X( 28 + col * 300 ), Y( top + row * 58 ), U( 170 ) };
			d++;
		}
		else
		{
			int col = c % 2, row = c / 2;
			m_placed[m_iNumPlaced++] = { &list[i], X( 28 + col * 300 ), Y( checksY + row * 24 ), 0 };
			c++;
		}
	}
}

void CMenuPCCreateServer::OptRect( const pcsvOpt_t *o, int x, int y, int w, int r[4] ) const
{
	if( o->type == SV_DROP )
	{
		r[0] = x; r[1] = y; r[2] = w; r[3] = U( 22 );
	}
	else
	{
		// box + label, whole line is clickable
		r[0] = x - U( 4 ); r[1] = y - U( 4 ); r[2] = U( o == &s_optPlayer[0] ? 560 : 260 ); r[3] = U( 22 );
	}
}

// [pluginmodes] a list longer than this is scrolled with the finger or the wheel
int CMenuPCCreateServer::DropRows( void ) const
{
	const int rows = m_pDrop ? m_pDrop->numChoices : 0;
	return rows > 14 ? 14 : rows;
}

void CMenuPCCreateServer::DropClampScroll( void )
{
	const float maxScroll = m_pDrop ? ( m_pDrop->numChoices - DropRows( )) * U( 20 ) : 0;
	if( m_flDropScroll > maxScroll ) m_flDropScroll = maxScroll;
	if( m_flDropScroll < 0 ) m_flDropScroll = 0;
}

void CMenuPCCreateServer::DragDrop( void )
{
	if( !m_bDropDown || !m_pDrop )
		return;
	const int dy = uiStatic.cursorY - m_iDropDownY;
	if( m_pDrop->numChoices > DropRows() && abs( dy ) > U( 6 ))
	{
		m_bDropMoved = true;
		m_iDropHot = -1;
	}
	if( m_bDropMoved )
		m_flDropScroll = m_flDropDownScroll - dy;
	DropClampScroll();
}

void CMenuPCCreateServer::DropListRect( int r[4] ) const
{
	int rows = DropRows();
	int rh = U( 20 );
	r[0] = m_dropRect[0];
	r[2] = m_dropRect[2];
	r[3] = rows * rh + 2;
	r[1] = m_dropRect[1] + m_dropRect[3];
	if( r[1] + r[3] > ScreenHeight - U( 4 )) // open upwards
		r[1] = m_dropRect[1] - r[3];
	if( r[1] < 0 ) r[1] = 0;
}

// ---------------------------------------------------------------------------
// drawing
// ---------------------------------------------------------------------------
static int PCSV_ChoiceIndex( const pcsvOpt_t *o )
{
	const char *v = EngFuncs::GetCvarString( o->cvar );
	for( int i = 0; i < o->numChoices; i++ )
	{
		if( !stricmp( v, o->choices[i].value ))
			return i;
		if( atof( v ) != 0.0f && fabs( atof( v ) - atof( o->choices[i].value )) < 0.001 )
			return i;
	}
	return -1;
}

// [gamemodes] options of the chosen mode (Time limit is the cvar of the Game tab)
static int PCSV_ModeRows( const pcsvOpt_t *rows[GM_MAX_ROWS] )
{
	int mode = (int)EngFuncs::GetCvarFloat( "pcsv_gamemode" );
	const pcsvOpt_t *timeOpt = &s_optGame[0]; // pcsv_timelimit
	int n = 0;
	switch( mode )
	{
	case 1: // team deathmatch
	case 2: // deathmatch
		rows[n++] = &s_optMode[GM_FRAGS]; rows[n++] = timeOpt; rows[n++] = &s_optMode[GM_RESPAWN];
		rows[n++] = &s_optMode[GM_PROTECT]; rows[n++] = &s_optMode[GM_WEAPONS];
		if( mode == 2 ) rows[n++] = &s_optMode[GM_RANDSPAWN];
		break;
	case 3: // gun random
		rows[n++] = &s_optMode[GM_FRAGS]; rows[n++] = timeOpt; rows[n++] = &s_optMode[GM_RESPAWN];
		rows[n++] = &s_optMode[GM_PROTECT]; rows[n++] = &s_optMode[GM_PLAYAS];
		rows[n++] = &s_optMode[GM_GUNCHANGE]; rows[n++] = &s_optMode[GM_RANDSPAWN];
		break;
	case 4: // knife
		rows[n++] = &s_optMode[GM_FRAGS]; rows[n++] = timeOpt; rows[n++] = &s_optMode[GM_RESPAWN];
		rows[n++] = &s_optMode[GM_PLAYAS]; rows[n++] = &s_optMode[GM_SPEED];
		break;
	default: // classic: no options here
		break;
	}
	return n;
}

int CMenuPCCreateServer::ModeRows( const pcsvOpt_t *rows[GM_MAX_ROWS] ) const
{
	return PCSV_ModeRows( rows );
}

// [cs16-studio] the same drop down lists for the window of the map builder (see PCStudio.h)
bool UI_PCServer_Option( int group, int row, const char **cvar, const char **label, const char *const **labels, const char *const **values, int *count )
{
	const pcsvOpt_t *rows[GM_MAX_ROWS + 1];
	int n = 0;
	if( group == 0 )
	{
		rows[n++] = &s_optMode[GM_MODE];
		n += PCSV_ModeRows( rows + n );
		if( n == 1 ) rows[n++] = &s_optGame[0]; // classic: time limit
	}
	else
	{
		rows[n++] = &s_optServer[SO_MAXPLAYERS];
		rows[n++] = &s_optServer[SO_BOTTYPE];
		rows[n++] = &s_optServer[SO_BOTS];
		rows[n++] = &s_optBots[1]; // difficulty
	}
	if( row < 0 || row >= n )
		return false;

	// [pluginmodes] room for the plugin modes
	static const char *names[2][GM_MAX_ROWS + 1][64], *vals[2][GM_MAX_ROWS + 1][64];
	const pcsvOpt_t *o = rows[row];
	*cvar = o->cvar;
	*label = o->label;
	*count = 0;
	for( int i = 0; i < o->numChoices && i < 64; i++ )
	{
		names[group][row][i] = o->choices[i].label;
		vals[group][row][i] = o->choices[i].value;
		( *count )++;
	}
	*labels = names[group][row];
	*values = vals[group][row];
	return true;
}

void CMenuPCCreateServer::DrawGroup( int x, int y, int w, int h, const char *title )
{
	const pcScheme_t &s = g_pcScheme;
	HFont fb = fTitle.GetPx( s.titleFont, U( 12.5f ));
	int t = (int)( k * 0.9f ); if( t < 1 ) t = 1;
	// etched line: dark line + light line under / right of it
	UI_FillRect( x, y, w, t, s.borderDark );
	UI_FillRect( x, y + h, w, t, s.borderDark );
	UI_FillRect( x, y, t, h, s.borderDark );
	UI_FillRect( x + w, y, t, h + t, s.borderDark );
	UI_FillRect( x + t, y + t, w - t, t, s.borderLight );
	UI_FillRect( x, y + h + t, w + t * 2, t, s.borderLight );
	UI_FillRect( x + t, y + t, t, h - t, s.borderLight );
	UI_FillRect( x + w + t, y, t, h + t * 2, s.borderLight );
	// title over the line
	int tw = PC_TextW( fb, title );
	UI_FillRect( x + U( 8 ), y - U( 8 ), tw + U( 10 ), U( 16 ), s.bg );
	PC_Text( fb, x + U( 13 ), y - U( 8 ), tw + U( 4 ), U( 16 ), title, s.textBright, QM_LEFT );
}

void CMenuPCCreateServer::DrawDrop( const pcsvOpt_t *o, int x, int y, int w, bool label )
{
	const pcScheme_t &s = g_pcScheme;
	HFont f = fText.GetPx( s.font, U( 12.5f ));
	int h = U( 22 );

	if( label && o->label && o->label[0] )
		PC_Text( f, x, y - U( 18 ), U( 280 ), U( 16 ), o->label, s.text, QM_LEFT );

	PC_Box( x, y, w, h, s.bgDark, true );
	int idx = PCSV_ChoiceIndex( o );
	const char *txt = idx >= 0 ? o->choices[idx].label : EngFuncs::GetCvarString( o->cvar );
	PC_Text( f, x + U( 6 ), y, w - U( 26 ), h, txt, s.textBright, QM_LEFT );

	// arrow button
	int bw = U( 18 );
	PC_Box( x + w - bw - 1, y + 1, bw, h - 2, s.bg, m_pDrop == o );
	int cx = x + w - bw / 2 - 1, cy = y + h / 2;
	int a = U( 3.5f );
	for( int i = 0; i <= a; i++ )
		UI_FillRect( cx - a + i, cy - a / 2 + i, ( a - i ) * 2 + 1, 1, s.text );
}

void CMenuPCCreateServer::DrawCheck( const pcsvOpt_t *o, int x, int y )
{
	const pcScheme_t &s = g_pcScheme;
	HFont f = fText.GetPx( s.font, U( 12.5f ));
	int box = U( 13 );
	bool on = EngFuncs::GetCvarFloat( o->cvar ) != 0.0f;
	if( o->invert ) on = !on;

	PC_Box( x, y, box, box, s.bgDark, true );
	if( on )
	{
		int t = box / 6 + 1;
		for( int i = 0; i <= box / 4; i++ )
			UI_FillRect( x + box / 5 + i, y + box / 2 + i - t / 2, t, t, s.accent );
		for( int i = 0; i <= box / 2; i++ )
			UI_FillRect( x + box / 5 + box / 4 + i, y + box / 2 + box / 4 - i - t / 2, t, t, s.accent );
	}
	PC_Text( f, x + box + U( 7 ), y - U( 2 ), U( o == &s_optPlayer[0] ? 550 : 250 ), box + U( 4 ), o->label, s.text, QM_LEFT );
}

void CMenuPCCreateServer::DrawPanel( void )
{
	Layout();
	PCScheme_Load();
	const pcScheme_t &s = g_pcScheme;

	HFont ft = fTitle.GetPx( s.titleFont, U( 13.5f ));
	HFont f = fText.GetPx( s.font, U( 12.5f ));
	HFont ftab = fTab.GetPx( s.font, U( 12.5f ));

	// window
	PC_Window( wx, wy, ww, wh, "Create Server", ft, U( 26 ));

	// close button
	int cr[4];
	CloseRect( cr );
	PC_Box( cr[0], cr[1], cr[2], cr[3], s.bg, m_iPressed == 10 );
	{
		int c = cr[2] / 4, t = U( 1.4f ) < 1 ? 1 : U( 1.4f );
		for( int i = c; i < cr[2] - c; i++ )
		{
			UI_FillRect( cr[0] + i, cr[1] + i, t, t, s.text );
			UI_FillRect( cr[0] + cr[2] - 1 - i, cr[1] + i, t, t, s.text );
		}
	}

	// page
	int px = X( 10 ), py = Y( 57 ), pw = U( 620 ), ph = U( 500 - 57 - 48 );
	PC_Bevel( px, py, pw, ph, false );

	// tabs (drawn over the page border)
	static const char *names[4] = { "Server", "Game", "Bots", "Player" };
	int tr[4][4];
	TabRects( tr );
	for( int i = 0; i < 4; i++ )
	{
		bool on = ( i == m_iTab );
		int x = tr[i][0], y = tr[i][1], w = tr[i][2], h = tr[i][3];
		if( !on ) { y += U( 2 ); h -= U( 2 ); }
		UI_FillRect( x, y, w, h + ( on ? 1 : 0 ), on ? s.bg : s.bgDark );
		int t = (int)( k * 0.9f ); if( t < 1 ) t = 1;
		UI_FillRect( x, y, w, t, s.borderLight );
		UI_FillRect( x, y, t, h, s.borderLight );
		UI_FillRect( x + w - t, y, t, h, s.borderDark );
		PC_Text( ftab, x, y, w, h, names[i], on ? s.textBright : s.textDim, QM_CENTER );
	}

	PlaceOptions();

	if( m_iTab == 0 )
	{
		// [gamemodes] groups: Map | Server | Game mode | Players
		DrawGroup( X( 20 ), Y( 72 ), U( 240 ), U( 372 ), "Map" );
		DrawGroup( X( 272 ), Y( 72 ), U( 348 ), U( 60 ), "Server" );
		DrawGroup( X( 272 ), Y( 142 ), U( 348 ), U( 206 ), "Game mode" );
		DrawGroup( X( 272 ), Y( 358 ), U( 348 ), U( 86 ), "Players" );
		int lx, ly, lw, lh;
		ListRect( lx, ly, lw, lh );
		PC_Box( lx, ly, lw, lh, s.bgDark, true );

		int rh = ListRowH();
		int total = m_iNumMaps * rh;
		float maxScroll = total - lh + 2 > 0 ? total - lh + 2 : 0;
		if( m_flListScroll > maxScroll ) m_flListScroll = maxScroll;
		if( m_flListScroll < 0 ) m_flListScroll = 0;

		int sbw = U( 16 );
		EngFuncs::PIC_EnableScissor( lx + 1, ly + 1, lw - sbw - 2, lh - 2 );
		for( int i = 0; i < m_iNumMaps; i++ )
		{
			int y = ly + 1 + i * rh - (int)m_flListScroll;
			if( y + rh < ly || y > ly + lh ) continue;
			if( i == m_iMap )
				UI_FillRect( lx + 1, y, lw - sbw - 2, rh, s.selBg );
			PC_Text( f, lx + U( 8 ), y, lw - sbw - U( 10 ), rh, m_maps[i].name, i == m_iMap ? s.selText : s.text, QM_LEFT );
		}
		EngFuncs::PIC_DisableScissor();

		// scroll bar
		int sx = lx + lw - sbw - 1;
		UI_FillRect( sx, ly + 1, sbw, lh - 2, s.bg );
		UI_FillRect( sx, ly + 1, 1, lh - 2, s.borderDark );
		if( total > lh )
		{
			int th = (int)( (float)lh * lh / total );
			if( th < U( 20 )) th = U( 20 );
			int ty = ly + 1 + (int)(( lh - 2 - th ) * ( m_flListScroll / maxScroll ));
			PC_Box( sx + 1, ty, sbw - 2, th, s.bg, false );
		}

		// labels of the right column
		PC_Text( f, X( 282 ), Y( 80 ), U( 116 ), U( 22 ), "Name", s.text, QM_LEFT );
		PC_Text( f, X( 282 ), Y( 104 ), U( 116 ), U( 22 ), "Password", s.text, QM_LEFT );
		// sunken border around the fields like VGUI text entries
		PC_Box( X( 400 ), Y( 80 ), U( 210 ), U( 22 ), g_pcScheme.bgDark, true );
		PC_Box( X( 400 ), Y( 104 ), U( 210 ), U( 22 ), g_pcScheme.bgDark, true );

		int gmode = (int)EngFuncs::GetCvarFloat( "pcsv_gamemode" );
		if(( gmode == 1 || gmode == 2 ) && EngFuncs::GetCvarFloat( "pcsv_gm_weapons" ) == 0.0f )
		{
			const pcsvOpt_t *rows[GM_MAX_ROWS];
			int n = ModeRows( rows );
			PC_Text( f, X( 282 ), Y( 176 + n * 24 + 2 ), U( 332 ), U( 18 ), "Free: always $16000, buy anywhere.", s.textDim, QM_LEFT );
		}
		const char *pluginMode = PCSV_PluginMode(); // [pluginmodes]
		if( pluginMode )
		{
			// read the file once, not every frame
			static char lastMode[64] = "", info[512] = "";
			static bool haveIni = false;
			static float nextCheck = 0.0f;
			if( strcmp( lastMode, pluginMode ) || gpGlobals->time >= nextCheck || nextCheck - gpGlobals->time > 5.0f )
			{
				Q_strncpy( lastMode, pluginMode, sizeof( lastMode ));
				PCSV_PluginModeInfo( pluginMode, info, sizeof( info ));
				haveIni = PCSV_FileExists( PCSV_MODE_INI );
				nextCheck = gpGlobals->time + 2.0f;
			}
			PC_Text( f, X( 282 ), Y( 182 ), U( 330 ), U( 18 ), "Plugin mode (AMX Mod X), played on the classic rules.", s.textDim, QM_LEFT );
			if( !haveIni )
				PC_Text( f, X( 282 ), Y( 200 ), U( 330 ), U( 18 ), "No plugins-mode.ini file: this mode will not load.", s.textBright, QM_LEFT );

			// names of the plugins, as many lines as fit in the frame
			char line[256] = "";
			int row = 0;
			for( const char *p = info; *p && row < 6; )
			{
				const char *e = strstr( p, ", " );
				const int n = e ? (int)( e - p ) + 2 : (int)strlen( p );
				char test[256];
				snprintf( test, sizeof( test ), "%s%.*s", line, n, p );
				if( line[0] && PC_TextW( f, test ) > U( 326 ))
				{
					PC_Text( f, X( 282 ), Y( 222 + row++ * 18 ), U( 330 ), U( 18 ), line, s.text, QM_LEFT );
					line[0] = 0;
					continue;
				}
				Q_strncpy( line, test, sizeof( line ));
				p += n;
			}
			if( line[0] && row < 6 )
				PC_Text( f, X( 282 ), Y( 222 + row * 18 ), U( 330 ), U( 18 ), line, s.text, QM_LEFT );
		}
		else if( gmode == 0 )
		{
			PC_Text( f, X( 282 ), Y( 182 ), U( 330 ), U( 18 ), "Original rules: bomb / hostage rounds.", s.textDim, QM_LEFT );
			PC_Text( f, X( 282 ), Y( 200 ), U( 330 ), U( 18 ), "Round time, money... are in the Game tab.", s.textDim, QM_LEFT );
		}
	}
	else if( m_iTab == 1 )
	{
		PC_Text( f, X( 28 ), Y( 68 ), U( 580 ), U( 16 ), "Rules for the next game. The server reads them when the map starts.", s.textDim, QM_LEFT );
	}
	else if( m_iTab == 2 )
	{
		PC_Text( f, X( 28 ), Y( 68 ), U( 580 ), U( 16 ), "Settings of the built-in bots (bot_* cvars).", s.textDim, QM_LEFT );
	}
	else
	{
		DrawPlayerTab( f ); // [nametags]
	}

	for( int i = 0; i < m_iNumPlaced; i++ )
	{
		if( m_placed[i].o->type == SV_DROP && m_placed[i].lx > 0 )
		{
			// [gamemodes] label on the left of the box
			PC_Text( f, m_placed[i].lx, m_placed[i].y, m_placed[i].x - m_placed[i].lx - U( 4 ), U( 22 ), m_placed[i].o->label, s.text, QM_LEFT );
			DrawDrop( m_placed[i].o, m_placed[i].x, m_placed[i].y, m_placed[i].w, false );
		}
		else if( m_placed[i].o->type == SV_DROP )
			DrawDrop( m_placed[i].o, m_placed[i].x, m_placed[i].y, m_placed[i].w );
		else
			DrawCheck( m_placed[i].o, m_placed[i].x, m_placed[i].y );
	}

	// buttons
	int br[3][4];
	ButtonRects( br );
	const char *bn[3] = { "Start", "Cancel", "More options..." };
	for( int i = 0; i < 3; i++ )
	{
		if( i == 2 && ( m_iTab != 1 || !UI_AdvServerOptions_IsAvailable( )))
			continue;
		bool down = ( m_iPressed == i );
		PC_Box( br[i][0], br[i][1], br[i][2], br[i][3], s.bg, down );
		if( i == 0 )
			UI_DrawRectangleExt( br[i][0] - 1, br[i][1] - 1, br[i][2] + 2, br[i][3] + 2, s.borderOuter, 1 );
		PC_Text( f, br[i][0], br[i][1], br[i][2], br[i][3], bn[i], down ? s.textBright : s.text, QM_CENTER );
	}
}

void CMenuPCCreateServer::DrawOverlay( void )
{
	const pcScheme_t &s = g_pcScheme;
	HFont f = fText.GetPx( s.font, U( 12.5f ));

	if( m_pDrop )
	{
		int r[4];
		DropListRect( r );
		UI_FillRect( r[0] - 1, r[1] - 1, r[2] + 2, r[3] + 2, s.borderOuter );
		PC_Box( r[0], r[1], r[2], r[3], s.bg, false );
		int rh = U( 20 );
		int cur = PCSV_ChoiceIndex( m_pDrop );
		const bool scroll = m_pDrop->numChoices > DropRows(); // [pluginmodes]
		const int bar = scroll ? U( 6 ) : 0;
		DropClampScroll();
		EngFuncs::PIC_EnableScissor( r[0] + 1, r[1] + 1, r[2] - 2, r[3] - 2 );
		for( int i = 0; i < m_pDrop->numChoices; i++ )
		{
			int y = r[1] + 1 + i * rh - (int)m_flDropScroll;
			if( y + rh <= r[1] || y >= r[1] + r[3] ) continue;
			bool hot = ( i == m_iDropHot ) || ( m_iDropHot < 0 && i == cur );
			if( hot )
				UI_FillRect( r[0] + 1, y, r[2] - 2 - bar, rh, s.selBg );
			PC_Text( f, r[0] + U( 6 ), y, r[2] - U( 8 ) - bar, rh, m_pDrop->choices[i].label, hot ? s.selText : s.text, QM_LEFT );
		}
		EngFuncs::PIC_DisableScissor();
		if( scroll )
		{
			const int total = m_pDrop->numChoices * rh, th = r[3] * r[3] / total;
			UI_FillRect( r[0] + r[2] - 1 - bar, r[1] + 1 + (int)(( r[3] - 2 - th ) * m_flDropScroll / ( total - r[3] + 2 )), bar, th, s.borderLight );
		}
	}

	if( m_bConfirm )
	{
		UI_FillRect( 0, 0, (int)ScreenWidth, (int)ScreenHeight, PackRGBA( 0, 0, 0, 90 ));
		int w = U( 340 ), h = U( 120 );
		int x = ( (int)ScreenWidth - w ) / 2, y = ( (int)ScreenHeight - h ) / 2;
		HFont ft = fTitle.GetPx( s.titleFont, U( 13.5f ));
		PC_Window( x, y, w, h, "Create Server", ft, U( 26 ));
		PC_Text( f, x + U( 14 ), y + U( 34 ), w - U( 28 ), U( 18 ), "Starting a new game will exit the current game.", s.text, QM_LEFT );
		int bw = U( 76 ), bh = U( 24 );
		int by = y + h - U( 10 ) - bh;
		int bx2 = x + w - U( 10 ) - bw, bx1 = bx2 - U( 6 ) - bw;
		PC_Box( bx1, by, bw, bh, s.bg, m_iPressed == 20 );
		UI_DrawRectangleExt( bx1 - 1, by - 1, bw + 2, bh + 2, s.borderOuter, 1 );
		PC_Text( f, bx1, by, bw, bh, "OK", s.text, QM_CENTER );
		PC_Box( bx2, by, bw, bh, s.bg, m_iPressed == 21 );
		PC_Text( f, bx2, by, bw, bh, "Cancel", s.text, QM_CENTER );
	}
}

// ---------------------------------------------------------------------------
// input
// ---------------------------------------------------------------------------
static bool PCSV_In( int x, int y, int w, int h )
{
	return uiStatic.cursorX >= x && uiStatic.cursorX < x + w && uiStatic.cursorY >= y && uiStatic.cursorY < y + h;
}

bool CMenuPCCreateServer::PanelKeyDown( int key )
{
	if( key == K_MWHEELUP || key == K_MWHEELDOWN )
	{
		if( m_pDrop )
		{
			m_flDropScroll += ( key == K_MWHEELUP ? -3 : 3 ) * U( 20 );
			DropClampScroll();
		}
		else if( m_iTab == 0 )
			m_flListScroll += ( key == K_MWHEELUP ? -3 : 3 ) * ListRowH();
		return true;
	}

	if( key == K_UPARROW || key == K_DOWNARROW )
	{
		if( m_iTab == 0 && !m_pDrop && m_iNumMaps > 0 )
		{
			m_iMap += key == K_UPARROW ? -1 : 1;
			if( m_iMap < 0 ) m_iMap = 0;
			if( m_iMap >= m_iNumMaps ) m_iMap = m_iNumMaps - 1;
		}
		return true;
	}

	if( key != K_MOUSE1 )
		return false;

	m_iPressed = -1;

	if( m_bConfirm )
	{
		int w = U( 340 ), h = U( 120 );
		int x = ( (int)ScreenWidth - w ) / 2, y = ( (int)ScreenHeight - h ) / 2;
		int bw = U( 76 ), bh = U( 24 );
		int by = y + h - U( 10 ) - bh;
		int bx2 = x + w - U( 10 ) - bw, bx1 = bx2 - U( 6 ) - bw;
		if( PCSV_In( bx1, by, bw, bh )) m_iPressed = 20;
		else if( PCSV_In( bx2, by, bw, bh )) m_iPressed = 21;
		return true;
	}

	if( m_pDrop )
	{
		int r[4];
		DropListRect( r );
		if( PCSV_In( r[0], r[1], r[2], r[3] ))
		{
			int i = ( uiStatic.cursorY - r[1] - 1 + (int)m_flDropScroll ) / U( 20 );
			if( i >= 0 && i < m_pDrop->numChoices )
				m_iDropHot = i;
			m_bDropDown = true;
			m_bDropMoved = false;
			m_iDropDownY = uiStatic.cursorY;
			m_flDropDownScroll = m_flDropScroll;
			return true;
		}
		// click outside closes the list
		m_pDrop = NULL;
		UpdateFields();
		return true;
	}

	// close
	int cr[4];
	CloseRect( cr );
	if( PCSV_In( cr[0], cr[1], cr[2], cr[3] )) { m_iPressed = 10; return true; }

	// title bar: move the window
	if( PCSV_In( wx, wy, ww, U( 26 )))
	{
		m_bDrag = true;
		m_iDragStartX = m_iDragX;
		m_iDragStartY = m_iDragY;
		m_iDragCurX = uiStatic.cursorX;
		m_iDragCurY = uiStatic.cursorY;
		return true;
	}

	// tabs
	int tr[4][4];
	TabRects( tr );
	for( int i = 0; i < 4; i++ )
	{
		if( PCSV_In( tr[i][0], tr[i][1], tr[i][2], tr[i][3] ))
		{
			if( m_iTab != i )
			{
				m_iTab = i;
				EngFuncs::PlayLocalSound( uiStatic.sounds[SND_LAUNCH] );
				UpdateFields();
			}
			return true;
		}
	}

	// buttons
	int br[3][4];
	ButtonRects( br );
	for( int i = 0; i < 3; i++ )
	{
		if( i == 2 && ( m_iTab != 1 || !UI_AdvServerOptions_IsAvailable( )))
			continue;
		if( PCSV_In( br[i][0], br[i][1], br[i][2], br[i][3] )) { m_iPressed = i; return true; }
	}

	// [nametags] team buttons and character tiles
	if( m_iTab == 3 && PlayerTabClick( ))
		return true;

	// map list
	if( m_iTab == 0 )
	{
		int lx, ly, lw, lh;
		ListRect( lx, ly, lw, lh );
		if( PCSV_In( lx, ly, lw, lh ))
		{
			m_bListDown = true;
			m_bListMoved = false;
			m_iListDownY = uiStatic.cursorY;
			m_flListDownScroll = m_flListScroll;
			return true;
		}
	}

	// options
	PlaceOptions();
	for( int i = 0; i < m_iNumPlaced; i++ )
	{
		const pcsvOpt_t *o = m_placed[i].o;
		int r[4];
		OptRect( o, m_placed[i].x, m_placed[i].y, m_placed[i].w, r );
		if( !PCSV_In( r[0], r[1], r[2], r[3] ))
			continue;

		if( o->type == SV_CHECK )
		{
			bool v = EngFuncs::GetCvarFloat( o->cvar ) != 0.0f;
			EngFuncs::CvarSetValue( o->cvar, v ? 0.0f : 1.0f );
		}
		else
		{
			m_pDrop = o;
			m_dropRect[0] = r[0]; m_dropRect[1] = r[1]; m_dropRect[2] = r[2]; m_dropRect[3] = r[3];
			m_iDropHot = -1;
			m_bDropDown = false;
			m_flDropScroll = ( PCSV_ChoiceIndex( o ) - DropRows() / 2 ) * U( 20 ); // the chosen one can be seen
			DropClampScroll();
			UpdateFields();
		}
		EngFuncs::PlayLocalSound( uiStatic.sounds[SND_LAUNCH] );
		return true;
	}

	return false;
}

bool CMenuPCCreateServer::PanelKeyUp( int key )
{
	if( key != K_MOUSE1 )
		return false;

	if( m_bDrag )
	{
		m_bDrag = false;
		return true;
	}

	if( m_bListDown )
	{
		m_bListDown = false;
		if( !m_bListMoved )
		{
			int lx, ly, lw, lh;
			ListRect( lx, ly, lw, lh );
			int i = (int)(( uiStatic.cursorY - ly - 1 + m_flListScroll ) / ListRowH());
			if( i >= 0 && i < m_iNumMaps && uiStatic.cursorX < lx + lw - U( 16 ))
			{
				m_iMap = i;
				EngFuncs::PlayLocalSound( uiStatic.sounds[SND_MOVE] );
			}
		}
		return true;
	}

	if( m_bDropDown )
	{
		m_bDropDown = false;
		if( m_bDropMoved )
			return true; // the list was dragged, nothing is chosen
	}

	if( m_pDrop && m_iDropHot >= 0 )
	{
		int r[4];
		DropListRect( r );
		int i = ( uiStatic.cursorY - r[1] - 1 + (int)m_flDropScroll ) / U( 20 );
		if( PCSV_In( r[0], r[1], r[2], r[3] ) && i == m_iDropHot )
		{
			EngFuncs::CvarSetString( m_pDrop->cvar, m_pDrop->choices[i].value );
			// both tabs show bots and difficulty, keep them in sync (same cvar)
			m_pDrop = NULL;
			UpdateFields();
			EngFuncs::PlayLocalSound( uiStatic.sounds[SND_LAUNCH] );
		}
		m_iDropHot = -1;
		return true;
	}

	int b = m_iPressed;
	m_iPressed = -1;
	if( b < 0 )
		return false;

	if( b >= 20 )
	{
		int w = U( 340 ), h = U( 120 );
		int x = ( (int)ScreenWidth - w ) / 2, y = ( (int)ScreenHeight - h ) / 2;
		int bw = U( 76 ), bh = U( 24 );
		int by = y + h - U( 10 ) - bh;
		int bx2 = x + w - U( 10 ) - bw, bx1 = bx2 - U( 6 ) - bw;
		if( b == 20 && PCSV_In( bx1, by, bw, bh )) { m_bConfirm = false; Start(); }
		else if( b == 21 && PCSV_In( bx2, by, bw, bh )) { m_bConfirm = false; UpdateFields(); }
		return true;
	}

	if( b == 10 )
	{
		int cr[4];
		CloseRect( cr );
		if( PCSV_In( cr[0], cr[1], cr[2], cr[3] )) Hide();
		return true;
	}

	int br[3][4];
	ButtonRects( br );
	if( !PCSV_In( br[b][0], br[b][1], br[b][2], br[b][3] ))
		return true;

	EngFuncs::PlayLocalSound( uiStatic.sounds[SND_LAUNCH] );
	if( b == 0 )
	{
		if( CL_IsActive( ))
		{
			m_bConfirm = true;
			UpdateFields();
		}
		else Start();
	}
	else if( b == 1 ) Hide();
	else if( b == 2 ) UI_AdvServerOptions_Menu();
	return true;
}

// ---------------------------------------------------------------------------
// [nametags] Player tab
// ---------------------------------------------------------------------------
static const char *s_joinTeamValue[4] = { "5", "1", "2", "6" };
static const char *s_joinTeamName[4] = { "Auto-select", "Terrorist", "Counter-Terrorist", "Spectator" };
static const char *s_classModelT[4] = { "terror", "leet", "arctic", "guerilla" };
static const char *s_classModelCT[4] = { "urban", "gsg9", "sas", "gign" };
static const char *s_classNameT[4] = { "Phoenix", "L337 Krew", "Arctic", "Guerilla" };
static const char *s_classNameCT[4] = { "SEAL Team 6", "GSG-9", "SAS", "GIGN" };

static int PCSV_CvarInt( const char *name )
{
	const char *v = EngFuncs::GetCvarString( name );
	return v ? atoi( v ) : 0;
}

static int PCSV_JoinTeamIndex( void )
{
	const char *v = EngFuncs::GetCvarString( "pcsv_join_team" );
	if( !v ) return 0;
	for( int i = 0; i < 4; i++ )
		if( !strcmp( v, s_joinTeamValue[i] ))
			return i;
	return 0;
}

void CMenuPCCreateServer::PlayerTeamRect( int i, int r[4] ) const
{
	r[0] = X( 28 + i * 148 ); r[1] = Y( 100 ); r[2] = U( 140 ); r[3] = U( 26 );
}

void CMenuPCCreateServer::PlayerTileRect( int i, int r[4] ) const
{
	int col = i < 5 ? i : i - 5;
	int row = i < 5 ? 0 : 1;
	r[0] = X( 28 + col * 117 ); r[1] = Y( 160 + row * 124 ); r[2] = U( 109 ); r[3] = U( 118 );
}

// picture of the character, the aspect is kept (female picture missing: the male one)
static void PCSV_DrawClassPic( const char *model, const char *male, int x, int y, int w, int h, bool dim )
{
	char path[64];
	snprintf( path, sizeof( path ), "gfx/vgui/%s.tga", model );
	HIMAGE img = EngFuncs::PIC_Load( path );
	if( !img && male )
	{
		snprintf( path, sizeof( path ), "gfx/vgui/%s.tga", male );
		img = EngFuncs::PIC_Load( path );
	}
	if( !img )
		return;
	int iw = EngFuncs::PIC_Width( img ), ih = EngFuncs::PIC_Height( img );
	if( iw <= 0 || ih <= 0 )
		return;
	float k = (float)w / iw;
	if( ih * k > h ) k = (float)h / ih;
	int dw = (int)( iw * k ), dh = (int)( ih * k );
	int c = dim ? 90 : 255;
	EngFuncs::PIC_Set( img, c, c, c, 255 );
	EngFuncs::PIC_DrawTrans( x + ( w - dw ) / 2, y + ( h - dh ) / 2, dw, dh );
}

void CMenuPCCreateServer::DrawPlayerTab( HFont f )
{
	const pcScheme_t &s = g_pcScheme;
	const int team = PCSV_JoinTeamIndex();
	const int cls = PCSV_CvarInt( "pcsv_join_class" );
	const bool spec = team == 3;
	const bool ct = team == 2;

	PC_Text( f, X( 28 ), Y( 68 ), U( 580 ), U( 16 ), "Your team and character when the game starts.", s.textDim, QM_LEFT );

	// team
	PC_Text( f, X( 28 ), Y( 84 ), U( 200 ), U( 16 ), "Team", s.text, QM_LEFT );
	for( int i = 0; i < 4; i++ )
	{
		int r[4];
		PlayerTeamRect( i, r );
		const bool on = i == team;
		PC_Box( r[0], r[1], r[2], r[3], on ? s.selBg : s.bg, on );
		PC_Text( f, r[0], r[1], r[2], r[3], s_joinTeamName[i], on ? s.selText : s.text, QM_CENTER );
	}

	// characters
	char head[160];
	if( spec )
		snprintf( head, sizeof( head ), "%s", L( "Character (not used by spectators)" ));
	else if( team == 0 )
		snprintf( head, sizeof( head ), "%s", L( "Character (auto team: the same place in the list of CT)" ));
	else
		snprintf( head, sizeof( head ), "%s  (%s)", L( "Character" ), L( s_joinTeamName[team] ));
	PC_Text( f, X( 28 ), Y( 142 ), U( 580 ), U( 16 ), head, s.text, QM_LEFT );

	HFont fs = fTab.GetPx( s.font, U( 11.0f ));
	for( int i = 0; i < 9; i++ )
	{
		int r[4];
		PlayerTileRect( i, r );

		int value;          // pcsv_join_class
		const char *model, *male = NULL;
		char name[64];
		if( i < 4 )
		{
			value = i + 1;
			model = ct ? s_classModelCT[i] : s_classModelT[i];
			Q_strncpy( name, ct ? s_classNameCT[i] : s_classNameT[i], sizeof( name ));
		}
		else if( i == 4 )
		{
			value = 0;
			model = NULL;
			Q_strncpy( name, L( "Random" ), sizeof( name ));
		}
		else
		{
			const int k = i - 5;
			value = k + 5;
			static char fm[16][32];
			snprintf( fm[k], sizeof( fm[k] ), "%s_w", ct ? s_classModelCT[k] : s_classModelT[k] );
			model = fm[k];
			male = ct ? s_classModelCT[k] : s_classModelT[k];
			snprintf( name, sizeof( name ), "%s (%s)", ct ? s_classNameCT[k] : s_classNameT[k], L( "Female" ));
		}

		const bool on = !spec && value == cls;
		PC_Box( r[0], r[1], r[2], r[3], s.bgDark, true );
		int labelH = U( 20 );
		if( model )
			PCSV_DrawClassPic( model, male, r[0] + U( 3 ), r[1] + U( 3 ), r[2] - U( 6 ), r[3] - labelH - U( 6 ), spec );
		else
			PC_Text( fTitle.GetPx( s.titleFont, U( 40 )), r[0], r[1], r[2], r[3] - labelH, "?", spec ? s.textDim : s.text, QM_CENTER );

		UI_FillRect( r[0] + 1, r[1] + r[3] - labelH, r[2] - 2, labelH - 1, on ? s.selBg : PackRGBA( 0, 0, 0, 150 ));
		PC_Text( fs, r[0] + U( 3 ), r[1] + r[3] - labelH, r[2] - U( 6 ), labelH, name, on ? s.selText : ( spec ? s.textDim : s.text ), QM_CENTER );
		if( on )
		{
			UI_DrawRectangleExt( r[0], r[1], r[2], r[3], s.accent, U( 2 ) > 1 ? U( 2 ) : 1 );
		}
	}
}

bool CMenuPCCreateServer::PlayerTabClick( void )
{
	for( int i = 0; i < 4; i++ )
	{
		int r[4];
		PlayerTeamRect( i, r );
		if( PCSV_In( r[0], r[1], r[2], r[3] ))
		{
			EngFuncs::CvarSetString( "pcsv_join_team", s_joinTeamValue[i] );
			EngFuncs::PlayLocalSound( uiStatic.sounds[SND_LAUNCH] );
			return true;
		}
	}

	if( PCSV_JoinTeamIndex() == 3 )
		return false; // spectator: no character

	for( int i = 0; i < 9; i++ )
	{
		int r[4];
		PlayerTileRect( i, r );
		if( PCSV_In( r[0], r[1], r[2], r[3] ))
		{
			int value = i < 4 ? i + 1 : ( i == 4 ? 0 : i );
			char b[8];
			snprintf( b, sizeof( b ), "%d", value );
			EngFuncs::CvarSetString( "pcsv_join_class", b );
			EngFuncs::PlayLocalSound( uiStatic.sounds[SND_LAUNCH] );
			return true;
		}
	}
	return false;
}

// ---------------------------------------------------------------------------
// start the server (same steps as the old Create Game page)
// ---------------------------------------------------------------------------
// [gamemodes] server cvars of the game mode and of the bot type. Every mode first puts the
// classic values back (the cvars stay set from one map to the next), then sets its own.
// mp_gm_* cvars come from regamedll_patch/patch_gamemodes.py, the others are ReGameDLL ones.
#define PCSV_ADD( ... ) do { if( len < size - 1 ) len += snprintf( cfg + len, size - len, __VA_ARGS__ ); if( len > size - 1 ) len = size - 1; } while( 0 )
static int PCSV_WriteModeCfg( char *cfg, int len, int size )
{
	int mode = (int)EngFuncs::GetCvarFloat( "pcsv_gamemode" );
	int frags = (int)EngFuncs::GetCvarFloat( "pcsv_gm_frags" );
	int respawn = (int)EngFuncs::GetCvarFloat( "pcsv_gm_respawn" );
	int protect = (int)EngFuncs::GetCvarFloat( "pcsv_gm_protect" );
	int weapons = (int)EngFuncs::GetCvarFloat( "pcsv_gm_weapons" );
	bool ffa = EngFuncs::GetCvarFloat( "pcsv_gm_playas" ) != 0.0f;
	float speed = EngFuncs::GetCvarFloat( "pcsv_gm_speed" );
	bool randSpawn = EngFuncs::GetCvarFloat( "pcsv_gm_randspawn" ) != 0.0f;
	bool gunOnKill = EngFuncs::GetCvarFloat( "pcsv_gm_gunchange" ) != 0.0f;
	if( respawn < 1 ) respawn = 1;
	if( speed < 0.5f || speed > 3.0f ) speed = 1.0f;

	// classic values
	PCSV_ADD( "// game mode %d\n", mode );
	PCSV_ADD( "mp_round_infinite 0\nmp_forcerespawn 0\nmp_respawn_immunitytime 0\nmp_freeforall 0\nmp_fraglimit 0\n" );
	PCSV_ADD( "mp_gm_teamfrags 0\nmp_gm_freebuy 0\nmp_gm_buymenu 0\nmp_gm_speed 1\nmp_randomspawn 0\nmp_gm_gunonkill 0\n" );
	PCSV_ADD( "mp_give_player_c4 1\nmp_buy_anywhere 0\nmp_default_weapons_random 0\nmp_free_armor 0\n" );
	PCSV_ADD( "mp_t_default_weapons_primary \"\"\nmp_ct_default_weapons_primary \"\"\n" );
	PCSV_ADD( "mp_t_default_weapons_secondary glock18\nmp_ct_default_weapons_secondary usp\n" );
	PCSV_ADD( "mp_t_give_player_knife 1\nmp_ct_give_player_knife 1\nmp_t_default_grenades \"\"\nmp_ct_default_grenades \"\"\n" );
	PCSV_ADD( "mp_weapons_allow_map_placed 1\nmp_item_staytime 300\nbot_knives_only 0\n" );

	if( mode >= 1 && mode <= 4 )
	{
		if( mode == 1 ) ffa = false; // team deathmatch
		if( mode == 2 ) ffa = true;  // deathmatch
		if( mode == 4 ) protect = 1;

		PCSV_ADD( "mp_round_infinite 1\nmp_forcerespawn %d\nmp_respawn_immunitytime %d\nmp_respawn_immunity_effects 1\n", respawn, protect );
		PCSV_ADD( "mp_freezetime 0\nmp_give_player_c4 0\nmp_item_staytime 15\nmp_maxrounds 0\nmp_winlimit 0\n" );
		PCSV_ADD( "mp_freeforall %d\nmp_fraglimit %d\nmp_gm_teamfrags %d\n", ffa ? 1 : 0, ffa ? frags : 0, ffa ? 0 : frags );

		if( mode == 3 ) weapons = 2; // gun random = free random weapons
		if(( mode == 2 || mode == 3 ) && randSpawn )
			PCSV_ADD( "mp_randomspawn 1\n" );
		if( mode == 3 && gunOnKill )
			PCSV_ADD( "mp_gm_gunonkill 1\n" );
		if( mode == 4 )
		{
			// knife only
			PCSV_ADD( "mp_t_default_weapons_secondary \"\"\nmp_ct_default_weapons_secondary \"\"\n" );
			PCSV_ADD( "mp_buytime 0\nmp_weapons_allow_map_placed 0\nbot_knives_only 1\nmp_gm_speed %g\n", speed );
		}
		else if( weapons == 0 ) // free: money always $16000 (hidden), buy menu at spawn
			PCSV_ADD( "mp_gm_freebuy 1\nmp_buy_anywhere 1\nmp_buytime -1\nmp_maxmoney 16000\n" );
		else if( weapons == 2 ) // gun random: random weapons at every spawn
		{
			PCSV_ADD( "mp_default_weapons_random 1\nmp_buytime 0\nmp_free_armor 2\nmp_weapons_allow_map_placed 0\n" );
			PCSV_ADD( "mp_t_default_weapons_primary \"ak47 m4a1 awp scout aug sg552 famas galil mp5navy p90 ump45 mac10 tmp xm1014 m3 m249\"\n" );
			PCSV_ADD( "mp_ct_default_weapons_primary \"ak47 m4a1 awp scout aug sg552 famas galil mp5navy p90 ump45 mac10 tmp xm1014 m3 m249\"\n" );
			PCSV_ADD( "mp_t_default_weapons_secondary \"deagle usp glock18 elite fiveseven p228\"\n" );
			PCSV_ADD( "mp_ct_default_weapons_secondary \"deagle usp glock18 elite fiveseven p228\"\n" );
			PCSV_ADD( "mp_t_default_grenades hegrenade\nmp_ct_default_grenades hegrenade\n" );
		}
		else // paid: buy anywhere, any time
			PCSV_ADD( "mp_buy_anywhere 1\nmp_buytime -1\n" );

		// the new rules start at once
		PCSV_ADD( "sv_restartround 1\n" );
	}

	// bot type: ZBot = bot_quota (already written), YaPB = yb_quota
	int quota = (int)EngFuncs::GetCvarFloat( "pcsv_bot_quota" );
	if( EngFuncs::GetCvarFloat( "pcsv_bottype" ) != 0.0f )
	{
		int diff = (int)EngFuncs::GetCvarFloat( "pcsv_bot_difficulty" ) + 1; // ZBot 0..3 -> YaPB 1..4
		PCSV_ADD( "bot_quota 0\nyb_quota %d\nyb_difficulty %d\nyb_jasonmode %d\n", quota, diff, mode == 4 ? 1 : 0 );
	}
	else
		PCSV_ADD( "yb_quota 0\n" );

	return len;
}
#undef PCSV_ADD

// [cs16-studio] starts a map with the options kept in the pcsv_* cvars (also used by the map builder)
bool UI_PCServer_StartMap( const char *mapName )
{
	if( !EngFuncs::IsMapValid( (char *)mapName ))
		return false;

	int players = atoi( EngFuncs::GetCvarString( "pcsv_maxplayers" ));
	if( players < 2 ) players = 2;
	if( players > MAX_CLIENTS ) players = MAX_CLIENTS;

	if( EngFuncs::GetCvarFloat( "host_serverstate" ))
	{
		if( EngFuncs::GetCvarFloat( "maxplayers" ) == 1.0f )
			EngFuncs::HostEndGame( "end of the game" );
		else
			EngFuncs::HostEndGame( "starting new server" );
	}

	PCSV_WritePluginMode(); // [pluginmodes]

	EngFuncs::CvarSetValue( "deathmatch", 1.0f );

	// engine cvars (the name and the password were written by the window)
	UI_SetScriptCvar( "hostname", EngFuncs::GetCvarString( "hostname" ));
	UI_SetScriptCvar( "maxplayers", EngFuncs::GetCvarString( "pcsv_maxplayers" ));
	UI_SetScriptCvar( "sv_password", EngFuncs::GetCvarString( "sv_password" ));
	EngFuncs::CvarSetValue( "sv_lan", EngFuncs::GetCvarFloat( "pcsv_lan" ));
	EngFuncs::CvarSetValue( "sv_nat", 0 );

	UI_SaveScriptConfig();
	UI_ApplyServerSettings();

	// game dll cvars: written to a cfg executed after the map is loaded
	char cfg[8192];
	int len = snprintf( cfg, sizeof( cfg ), "// written by the Create Server window (cs16-client)\n" );
	pcsvOpt_t *lists[3] = { s_optServer, s_optGame, s_optBots };
	int counts[3] = { PCSV_COUNT( s_optServer ), PCSV_COUNT( s_optGame ), PCSV_COUNT( s_optBots ) };
	for( int l = 0; l < 3; l++ )
	{
		for( int i = 0; i < counts[l]; i++ )
		{
			const pcsvOpt_t *o = &lists[l][i];
			if( !o->server ) continue;
			if( len >= (int)sizeof( cfg ) - 128 ) break;
			len += snprintf( cfg + len, sizeof( cfg ) - len, "%s \"%s\"\n", o->server, EngFuncs::GetCvarString( o->cvar ));
		}
	}
	// [gamemodes] game mode + bot type (written last, they win over the lines above)
	len = PCSV_WriteModeCfg( cfg, len, sizeof( cfg ));
	// listenserver.cfg (executed below) may have its own hostname: the name typed here wins
	const char *savedName = EngFuncs::GetCvarString( "pcsv_hostname" );
	if( savedName && savedName[0] && len < (int)sizeof( cfg ) - 128 )
		len += snprintf( cfg + len, sizeof( cfg ) - len, "hostname \"%s\"\n", savedName );
	EngFuncs::COM_SaveFile( "pcmenu_server.cfg", cfg, len );

	// [nametags] the client joins the chosen team / character at once (nametags.cpp)
	if( EngFuncs::GetCvarFloat( "pcsv_join" ) != 0.0f )
	{
		char aj[32];
		snprintf( aj, sizeof( aj ), "%d %d", PCSV_CvarInt( "pcsv_join_team" ),
			PCSV_CvarInt( "pcsv_join_class" ));
		EngFuncs::CvarSetString( "_ui_autojoin", aj );
	}
	else EngFuncs::CvarSetString( "_ui_autojoin", "0" );

	EngFuncs::PlayBackgroundTrack( NULL, NULL );

	char cmd[1024];
	snprintf( cmd, sizeof( cmd ), "exec %s\n", EngFuncs::GetCvarString( "lservercfgfile" ));
	EngFuncs::ClientCmd( true, cmd );

	char cmd2[256];
	Com_EscapeCommand( cmd2, mapName, sizeof( cmd2 ));
	snprintf( cmd, sizeof( cmd ), "maxplayers %i;latch;map %s;exec pcmenu_server.cfg\n", players, cmd2 );
	EngFuncs::ClientCmd( false, "disconnect;menu_connectionprogress localserver\n" );
	UI_PCLoading_StartMap( cmd ); // runs once the loading window is on screen
	return true;
}

void CMenuPCCreateServer::Start( void )
{
	if( m_iNumMaps <= 1 )
	{
		UI_ShowMessageBox( "No maps found (maps.lst)." );
		return;
	}

	int item = m_iMap;
	if( item <= 0 || item >= m_iNumMaps )
		item = EngFuncs::RandomLong( 1, m_iNumMaps - 1 );
	const char *mapName = m_maps[item].name;
	if( !EngFuncs::IsMapValid( (char *)mapName ))
		return;

	EngFuncs::CvarSetString( "pcsv_map", m_iMap > 0 ? m_maps[m_iMap].name : "" );

	// engine cvars
	hostName.WriteCvar();
	PCSV_SaveHostName( hostName.GetBuffer( ));
	password.WriteCvar();
	UI_PCServer_StartMap( mapName );
}

// ---------------------------------------------------------------------------
void CPCServerPanel::VidInit( void )
{
	CMenuBaseItem::VidInit();
	m_scPos.x = 0;
	m_scPos.y = 0;
	m_scSize.w = (int)ScreenWidth;
	m_scSize.h = (int)ScreenHeight;
}

void CPCServerPanel::Draw( void )
{
	if( !owner ) return;

	// move the window
	if( owner->m_bDrag )
	{
		int nx = owner->m_iDragStartX + ( uiStatic.cursorX - owner->m_iDragCurX );
		int ny = owner->m_iDragStartY + ( uiStatic.cursorY - owner->m_iDragCurY );
		if( nx != owner->m_iDragX || ny != owner->m_iDragY )
		{
			owner->m_iDragX = nx;
			owner->m_iDragY = ny;
			owner->Layout();
			owner->PlaceFields();
			owner->hostName.VidInit();
			owner->password.VidInit();
		}
	}

	// drag the map list with the finger
	if( owner->m_bListDown )
	{
		int dy = uiStatic.cursorY - owner->m_iListDownY;
		if( abs( dy ) > owner->U( 6 ))
			owner->m_bListMoved = true;
		if( owner->m_bListMoved )
			owner->m_flListScroll = owner->m_flListDownScroll - dy;
	}
	owner->DragDrop(); // [pluginmodes]
	owner->DrawPanel();
}

bool CPCServerPanel::KeyDown( int key )
{
	return owner ? owner->PanelKeyDown( key ) : false;
}

bool CPCServerPanel::KeyUp( int key )
{
	return owner ? owner->PanelKeyUp( key ) : false;
}

void CPCServerOverlay::VidInit( void )
{
	CMenuBaseItem::VidInit();
	m_scPos.x = 0;
	m_scPos.y = 0;
	m_scSize.w = 1;
	m_scSize.h = 1;
	iFlags |= QMF_INACTIVE; // never takes the focus, only draws
}

void CPCServerOverlay::Draw( void )
{
	if( owner ) owner->DrawOverlay();
}

// ---------------------------------------------------------------------------
static CMenuPCCreateServer *s_pPCServer = NULL;

static void PCServer_Precache( void )
{
	s_pPCServer = new CMenuPCCreateServer();
	PCSV_RegisterCvars();
	PCSV_ScanPluginModes(); // [pluginmodes] also for the window of the map builder
}

static void PCServer_Shutdown( void )
{
	delete s_pPCServer;
	s_pPCServer = NULL;
}

static void PCServer_Show( void )
{
	if( s_pPCServer )
		s_pPCServer->Show();
}

ADD_MENU4( menu_pccreateserver, PCServer_Precache, PCServer_Show, PCServer_Shutdown );

// every caller of the old page (main menu, multiplayer menu...) comes here
void UI_CreateGame_Menu( void )
{
	if( s_pPCServer && PC_Active( ))
		s_pPCServer->Show();
	else
		UI_ClassicCreateGame_Menu();
}
