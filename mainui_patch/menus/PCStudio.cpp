/*
PCStudio.cpp -- [cs16-studio] map builder: window "Build a map" and the mode tiles of the main menu

  ui_studio            opens the window
Files: maps/studio/<id>.stu (the blocks), .bsp (compiled when the map is played), .nav (made by
the bots). They are not in maps/, so Create Server does not list them.

A new mode in the main menu = one more row in s_modes.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "PCWindow.h"
#include "PCStudio.h"
#include "Utils.h"
#include "keydefs.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>

#define STUDIO_DIR "maps/studio/"

// ---------------------------------------------------------------------------
// files
// ---------------------------------------------------------------------------
static void Studio_Path( char *out, int size, const char *id, const char *ext )
{
	snprintf( out, size, STUDIO_DIR "%s.%s", id, ext );
}

bool Studio_LoadFile( const char *path, CStudioMap &map )
{
	int len = 0;
	byte *f = EngFuncs::COM_LoadFile( path, &len );
	if( !f ) return false;
	const bool ok = map.Load( f, len );
	EngFuncs::COM_FreeFile( f );
	return ok;
}

bool Studio_LoadMap( const char *id, CStudioMap &map )
{
	char path[128];
	Studio_Path( path, sizeof( path ), id, "stu" );
	return Studio_LoadFile( path, map );
}

static void Studio_Remove( const char *path )
{
	if( EngFuncs::FileExists( path, true ))
		EngFuncs::DeleteFile( path );
}

void Studio_DeleteFiles( const char *id, bool mapToo )
{
	// the walking maps of the bots belong to the old blocks
	static const char *const ext[] = { "bsp", "nav" };
	static const char *const yapb[] = { "graph/studio/%s.graph", "train/studio/%s.prc", "train/studio/%s.vis", "train/studio/%s.pmx" };
	char path[160];
	for( size_t i = 0; i < sizeof( ext ) / sizeof( ext[0] ); i++ )
	{
		Studio_Path( path, sizeof( path ), id, ext[i] );
		Studio_Remove( path );
	}
	for( size_t i = 0; i < sizeof( yapb ) / sizeof( yapb[0] ); i++ )
	{
		char name[96];
		snprintf( name, sizeof( name ), yapb[i], id );
		snprintf( path, sizeof( path ), "addons/yapb/data/%s", name );
		Studio_Remove( path );
	}
	if( !mapToo ) return;
	Studio_Path( path, sizeof( path ), id, "stu" );
	Studio_Remove( path );
	Studio_Path( path, sizeof( path ), id, "auto" );
	Studio_Remove( path );
}

bool Studio_SaveMap( const char *id, const CStudioMap &map )
{
	std::vector<uint8_t> out;
	map.Save( out );
	char path[128];
	Studio_Path( path, sizeof( path ), id, "stu" );
	if( !EngFuncs::COM_SaveFile( path, &out[0], (int)out.size( )))
		return false;

	// read it again: a full storage gives a cut file without an error
	CStudioMap check;
	if( !Studio_LoadMap( id, check ) || check.cells != map.cells )
		return false;
	Studio_DeleteFiles( id, false );
	return true;
}

const char *Studio_SkyName( int sky )
{
	static const char *const want[STU_SKY_COUNT][6] =
	{
		{ "blue", "desert", "TrainYard", "cx", "green", NULL },
		{ "dusk", "tornsky", "morning", "desert", NULL, NULL },
		{ "night", "neb6", "space", "black", "office", NULL },
	};
	if( sky < 0 || sky >= STU_SKY_COUNT ) sky = 0;
	for( int i = 0; i < 6 && want[sky][i]; i++ )
	{
		char f[96];
		snprintf( f, sizeof( f ), "gfx/env/%sup.tga", want[sky][i] );
		if( EngFuncs::FileExists( f )) return want[sky][i];
		snprintf( f, sizeof( f ), "gfx/env/%sup.bmp", want[sky][i] );
		if( EngFuncs::FileExists( f )) return want[sky][i];
	}
	return "desert";
}

HIMAGE Studio_MakePicture( const char *name, const uint8_t *rgba, int w, int h )
{
	std::vector<uint8_t> tga;
	Studio_MakeTGA( tga, rgba, w, h );
	EngFuncs::PIC_Free( name );
	return EngFuncs::PIC_Load( name, &tga[0], (int)tga.size( ));
}

// the .bsp on the disk was made by this version of the compiler
static bool Studio_HasBSP( const char *id )
{
	char path[128];
	Studio_Path( path, sizeof( path ), id, "bsp" );
	if( !EngFuncs::FileExists( path, true )) return false;
	int len = 0;
	byte *f = EngFuncs::COM_LoadFile( path, &len );
	if( !f ) return false;
	bool ok = false;
	if( len > 1024 ) // the entities are the first thing after the header
	{
		const std::string head( (const char *)f, 1024 );
		ok = head.find( "\"studio_version\" \"" STU_COMPILER_VERSION "\"" ) != std::string::npos;
	}
	EngFuncs::COM_FreeFile( f );
	return ok;
}

// YaPB needs its points before the level starts, and does not make folders for its files
static void Studio_SaveBotGraph( const char *id, const CStudioMap &map )
{
	static const char note[] = "Bot files of the maps made with the map builder.\n";
	if( !EngFuncs::FileExists( "addons/yapb/data/train/studio/readme.txt", true ))
		EngFuncs::COM_SaveFile( "addons/yapb/data/train/studio/readme.txt", note, (int)sizeof( note ) - 1 );
	std::vector<uint8_t> graph;
	char path[160];
	snprintf( path, sizeof( path ), "addons/yapb/data/graph/studio/%s.graph", id );
	if( map.BotGraph( graph ))
		EngFuncs::COM_SaveFile( path, &graph[0], (int)graph.size( ));
}

bool Studio_Play( const char *id, const CStudioMap *given )
{
	const bool yapb = EngFuncs::GetCvarFloat( "pcsv_bottype" ) != 0.0f;
	char graph[160];
	snprintf( graph, sizeof( graph ), "addons/yapb/data/graph/studio/%s.graph", id );
	const bool compile = !Studio_HasBSP( id );
	if( compile || ( yapb && !EngFuncs::FileExists( graph, true )))
	{
		CStudioMap loaded;
		if( !given )
		{
			if( !Studio_LoadMap( id, loaded )) return false;
			given = &loaded;
		}
		if( compile )
		{
			std::vector<uint8_t> bsp;
			studioCompileInfo_t info;
			if( !given->Compile( bsp, Studio_SkyName( given->sky ), &info ))
				return false;
			Studio_DeleteFiles( id, false );
			char path[128];
			Studio_Path( path, sizeof( path ), id, "bsp" );
			if( !EngFuncs::COM_SaveFile( path, &bsp[0], (int)bsp.size( )))
				return false;
			Con_Printf( "studio: %s.bsp %d KB, %d faces, %d clip nodes%s\n", id, (int)( bsp.size() / 1024 ), info.faces, info.clipnodes, info.bsp2 ? " (BSP2)" : "" );
		}
		Studio_SaveBotGraph( id, *given );
	}
	char map[96];
	snprintf( map, sizeof( map ), "studio/%s", id );
	return UI_PCServer_StartMap( map );
}

// file name from the title: "Đảo nhỏ" -> dao_nho
static std::string Studio_MakeId( const char *title )
{
	static const struct { char base; const char *letters; } table[] =
	{
		{ 'a', "àáảãạăằắẳẵặâầấẩẫậÀÁẢÃẠĂẰẮẲẴẶÂẦẤẨẪẬ" }, { 'd', "đĐ" }, { 'e', "èéẻẽẹêềếểễệÈÉẺẼẸÊỀẾỂỄỆ" },
		{ 'i', "ìíỉĩịÌÍỈĨỊ" }, { 'o', "òóỏõọôồốổỗộơờớởỡợÒÓỎÕỌÔỒỐỔỖỘƠỜỚỞỠỢ" },
		{ 'u', "ùúủũụưừứửữựÙÚỦŨỤƯỪỨỬỮỰ" }, { 'y', "ỳýỷỹỵỲÝỶỸỴ" },
	};
	std::string id;
	for( const char *p = title; *p; )
	{
		int n = 1;
		while(( p[n] & 0xC0 ) == 0x80 ) n++;
		char c = 0;
		if( n == 1 ) c = isalnum( (unsigned char)*p ) ? (char)tolower( (unsigned char)*p ) : '_';
		else
		{
			const std::string ch( p, n );
			for( size_t i = 0; i < sizeof( table ) / sizeof( table[0] ) && !c; i++ )
				if( strstr( table[i].letters, ch.c_str( ))) c = table[i].base;
		}
		if( c && !( c == '_' && ( id.empty() || id[id.size() - 1] == '_' ))) id += c;
		p += n;
	}
	while( !id.empty() && id[id.size() - 1] == '_' ) id.erase( id.size() - 1 );
	if( id.empty( )) id = "map";
	if( id.size() > 24 ) id.resize( 24 );

	// free name
	std::string r = id;
	char path[128];
	for( int i = 2; i < 1000; i++ )
	{
		Studio_Path( path, sizeof( path ), r.c_str(), "stu" );
		if( !EngFuncs::FileExists( path )) break;
		char b[8];
		snprintf( b, sizeof( b ), "_%d", i );
		r = id + b;
	}
	return r;
}

// ---------------------------------------------------------------------------
// window
// ---------------------------------------------------------------------------
struct studioRow_t { std::string id, title; int blocks; };

enum { MSG_DELETE = 1, MSG_INFO };
enum { PREV_W = 512, PREV_H = 260 };

class CMenuPCStudio : public CPCWindow
{
public:
	CMenuPCStudio() : CPCWindow( "CMenuPCStudio", "Build map", 740, 459 )
	{
		m_fScaleRefH = 340; // almost the whole height of the screen
		m_iTab = 0;
		m_iSel = -1;
		m_hPic = m_hNewPic = 0;
		m_iNewKey = -1;
		m_iStart = 0;
		m_iBuild = 0;
	}
	void Show() override;
	void DrawContents( void ) override;
	void DrawBehind( void ) override { PCModes_Draw( false ); }
	void DrawListRow( int listId, int row, int x, int y, int w, int h, bool selected ) override;
	void OnMessage( int id, int button ) override;
	void Refresh( const char *select );
	void Rename( const char *title );
	const studioRow_t *Selected( void ) const { return m_iSel >= 0 && m_iSel < (int)m_rows.size() ? &m_rows[m_iSel] : NULL; }

private:
	void InitWindow( void ) override;
	void DrawGroup( float x, float y, float w, float h, const char *title );
	void DrawPicture( HIMAGE h, float x, float y, float w, float hh );
	void DrawMyMaps( void );
	void DrawNewMap( void );
	void Duplicate( void );
	void CreateMap( void );
	void LoadPicture( void );

	std::vector<studioRow_t> m_rows;
	int m_iTab, m_iSel;
	pcListState_t m_list;
	HIMAGE m_hPic, m_hNewPic;
	int m_iNewKey;
	int m_iStart, m_iBuild; // frames until it is done, so "please wait" is seen first
	pcFont_t m_fBold;
};

// rename: a small window with one field
class CMenuPCStudioName : public CPCWindow
{
public:
	CMenuPCStudioName() : CPCWindow( "CMenuPCStudioName", "Rename map", 360, 130 ) { m_fScaleRefH = 340; }
	void DrawContents( void ) override;
	void DrawBehind( void ) override { PCModes_Draw( false ); }
private:
	void InitWindow( void ) override { m_iNumFields = 1; fields[0].iMaxLength = 28; fields[0].bNoBack = true; }
};

static CMenuPCStudio *s_pStudio;
static CMenuPCStudioName *s_pName;

void CMenuPCStudio::InitWindow( void )
{
	m_iNumFields = 1;
	fields[0].iMaxLength = 28; fields[0].bNoBack = true;
}

static bool RowLess( const studioRow_t &a, const studioRow_t &b ) { return stricmp( a.title.c_str(), b.title.c_str( )) < 0; }

void CMenuPCStudio::Refresh( const char *select )
{
	m_rows.clear();
	int num = 0;
	char **files = EngFuncs::GetFilesList( STUDIO_DIR "*.stu", &num, false );
	for( int i = 0; files && i < num; i++ )
	{
		studioRow_t r;
		const char *s = strrchr( files[i], '/' );
		r.id = s ? s + 1 : files[i];
		r.id.resize( r.id.size() - 4 );
		int len = 0, size;
		char path[128];
		Studio_Path( path, sizeof( path ), r.id.c_str(), "stu" );
		byte *f = EngFuncs::COM_LoadFile( path, &len );
		if( !f ) continue;
		if( CStudioMap::PeekHeader( f, len, r.title, r.blocks, size )) m_rows.push_back( r );
		EngFuncs::COM_FreeFile( f );
	}
	std::sort( m_rows.begin(), m_rows.end(), RowLess );
	m_iSel = m_rows.empty() ? -1 : 0;
	for( size_t i = 0; select && i < m_rows.size(); i++ )
		if( m_rows[i].id == select ) m_iSel = (int)i;
	LoadPicture();
}

void CMenuPCStudio::Show( void )
{
	const char *last = EngFuncs::GetCvarString( "ui_studio_last" );
	Refresh( last );
	m_iTab = m_rows.empty() ? 1 : 0;
	m_iStart = m_iBuild = 0;
	m_iNewKey = -1;
	CPCWindow::Show();
	if( !fields[0].GetBuffer()[0] ) fields[0].SetBuffer( L( "My map" ));
}

void CMenuPCStudio::LoadPicture( void )
{
	m_hPic = 0;
	const studioRow_t *r = Selected();
	CStudioMap map;
	if( !r || !Studio_LoadMap( r->id.c_str(), map )) return;
	EngFuncs::CvarSetString( "ui_studio_last", r->id.c_str( ));
	std::vector<uint8_t> px( PREV_W * PREV_H * 4 );
	map.RenderOverview( &px[0], PREV_W, PREV_H );
	m_hPic = Studio_MakePicture( "#studio_preview.tga", &px[0], PREV_W, PREV_H );
}

void CMenuPCStudio::DrawGroup( float fx, float fy, float fw, float fh, const char *title )
{
	const pcScheme_t &s = g_pcScheme;
	const int x = X( fx ), y = Y( fy ), w = U( fw ), h = U( fh );
	HFont f = m_fBold.GetPx( s.font, U( 12.5f ), true );
	UI_DrawRectangleExt( x, y, w, h, s.borderDark, 1 );
	UI_DrawRectangleExt( x + 1, y + 1, w, h, s.borderLight, 1 );
	const int tw = PC_TextW( f, L( title ));
	UI_FillRect( x + U( 8 ), y - U( 3 ), tw + U( 8 ), U( 8 ), s.bg );
	PC_Text( f, x + U( 12 ), y - U( 9 ), tw + U( 40 ), U( 18 ), title, s.text, QM_LEFT );
}

void CMenuPCStudio::DrawPicture( HIMAGE pic, float fx, float fy, float fw, float fh )
{
	const int x = X( fx ), y = Y( fy ), w = U( fw ), h = U( fh );
	PC_Box( x, y, w, h, g_pcScheme.bgDark, true );
	if( !pic ) return;
	EngFuncs::PIC_Set( pic, 255, 255, 255, 255 );
	EngFuncs::PIC_Draw( x + 2, y + 2, w - 4, h - 4 );
}

void CMenuPCStudio::DrawListRow( int, int row, int x, int y, int w, int h, bool selected )
{
	const pcScheme_t &s = g_pcScheme;
	if( row < 0 || row >= (int)m_rows.size( )) return;
	char b[64], n[32];
	const int c = m_rows[row].blocks;
	if( c >= 1000 ) snprintf( n, sizeof( n ), "%d.%03d", c / 1000, c % 1000 );
	else snprintf( n, sizeof( n ), "%d", c );
	snprintf( b, sizeof( b ), "%s %s", n, L( "blocks" ));
	PC_Text( Font(), x + U( 7 ), y, w - U( 110 ), h, m_rows[row].title.c_str(), selected ? s.selText : s.text, QM_LEFT );
	PC_Text( Font(), x, y, w - U( 7 ), h, b, selected ? s.selText : s.textDim, QM_RIGHT );
}

void CMenuPCStudio::DrawMyMaps( void )
{
	const studioRow_t *sel = Selected();
	DrawGroup( 21, 74, 322, 334, "Map" );
	bool dbl = false;
	const int hit = List( 1, 31, 86, 302, 112, (int)m_rows.size(), 22, m_iSel, m_list, dbl );
	if( hit >= 0 && hit != m_iSel ) { m_iSel = hit; LoadPicture(); sel = Selected(); }
	DrawPicture( m_hPic, 31, 206, 302, 154 );
	if( m_rows.empty( ))
		LabelWrap( 40, 92, 284, 90, "No map yet. Make one on the other page." );

	if( Button( 10, 31, 370, 78, 26, "Edit map", false, sel != NULL )) m_iBuild = 3;
	if( Button( 11, 115, 370, 68, 26, "Rename", false, sel != NULL ))
	{
		s_pName->Show();
		s_pName->fields[0].SetBuffer( sel->title.c_str( ));
	}
	if( Button( 12, 189, 370, 74, 26, "Duplicate", false, sel != NULL )) Duplicate();
	if( Button( 13, 269, 370, 64, 26, "Delete", false, sel != NULL ))
	{
		static char text[160];
		snprintf( text, sizeof( text ), "%s\n%s", Selected()->title.c_str(), L( "Delete this map? It cannot be brought back." ));
		Message( MSG_DELETE, "Delete", text, "Delete", "Cancel" );
	}

	static const char *const titles[2] = { "Game mode", "Players" };
	float y = 74;
	for( int g = 0; g < 2; g++ )
	{
		int rows = 0, count;
		const char *cvar, *label, *const *labels, *const *values;
		while( UI_PCServer_Option( g, rows, &cvar, &label, &labels, &values, &count )) rows++;
		// the first group keeps its size, so the second does not jump when the mode changes
		const float step = 25.0f, h = g ? rows * step + 16 : 8 * step + 16;
		DrawGroup( 359, y, 360, h, titles[g] );
		for( int i = 0; i < rows; i++ )
		{
			// the number of rows can change while this list is drawn
			if( !UI_PCServer_Option( g, i, &cvar, &label, &labels, &values, &count )) break;
			const float ry = y + 11 + i * step;
			Label( 370, ry + 3, label, false, 150 );
			DropCvar( 20 + g * 10 + i, 510, ry, 198, NULL, labels, values, count, cvar );
		}
		y += h + 16;
	}
}

static const char *const s_sizeNames[] = { "Small (32 x 32)", "Medium (48 x 48)", "Large (64 x 64)" };
static const char *const s_sizeValues[] = { "32", "48", "64" };
static const char *const s_groundNames[STU_GROUND_COUNT] = { "Flat grass", "Flat desert", "Hills", "Island", "Sample: fort" };
static const char *const s_groundValues[STU_GROUND_COUNT] = { "0", "1", "2", "3", "4" };
static const char *const s_skyNames[STU_SKY_COUNT] = { "Day", "Dusk", "Night" };
static const char *const s_skyValues[STU_SKY_COUNT] = { "0", "1", "2" };

static const char *const s_unitNames[] = { "Small (fits the players)", "Large (first version)" };
static const char *const s_unitValues[] = { "32", "40" };

static int CvarInt( const char *name ) { return (int)EngFuncs::GetCvarFloat( name ); }

void CMenuPCStudio::DrawNewMap( void )
{
	DrawGroup( 21, 74, 698, 250, "New map" );
	Label( 36, 97, "Map name", false, 120 );
	Field( 0, 156, 94, 190, 22 );
	Label( 36, 131, "Size", false, 120 );
	DropCvar( 40, 156, 128, 190, NULL, s_sizeNames, s_sizeValues, 3, "ui_studio_size" );
	Label( 36, 165, "Ground", false, 120 );
	DropCvar( 41, 156, 162, 190, NULL, s_groundNames, s_groundValues, STU_GROUND_COUNT, "ui_studio_ground" );
	Label( 36, 199, "Sky", false, 120 );
	DropCvar( 42, 156, 196, 190, NULL, s_skyNames, s_skyValues, STU_SKY_COUNT, "ui_studio_sky" );
	Label( 36, 233, "Block size", false, 120 );
	DropCvar( 43, 156, 230, 190, NULL, s_unitNames, s_unitValues, 2, "ui_studio_unit" );
	LabelWrap( 36, 262, 310, 60, "The map is kept in maps/studio. It is not shown in the list of Create Server. Large maps need a stronger phone." );

	const int key = CvarInt( "ui_studio_size" ) * 100 + CvarInt( "ui_studio_ground" ) * 10 + CvarInt( "ui_studio_sky" );
	if( key != m_iNewKey )
	{
		m_iNewKey = key;
		CStudioMap map;
		map.Create( CvarInt( "ui_studio_size" ), CvarInt( "ui_studio_ground" ), CvarInt( "ui_studio_sky" ), CvarInt( "ui_studio_unit" ));
		std::vector<uint8_t> px( PREV_W * PREV_H * 4 );
		map.RenderOverview( &px[0], PREV_W, PREV_H );
		m_hNewPic = Studio_MakePicture( "#studio_new.tga", &px[0], PREV_W, PREV_H );
	}
	DrawPicture( m_hNewPic, 366, 94, 338, 172 );
}

void CMenuPCStudio::DrawContents( void )
{
	static const char *const tabs[2] = { "My maps", "New map" };
	const int t = Tabs( 10, 34, tabs, 2, m_iTab );
	if( t != m_iTab ) m_iTab = t;

	if( m_iTab == 0 ) DrawMyMaps();
	else DrawNewMap();

	const bool busy = m_iStart || m_iBuild;
	if( busy ) Label( 21, 428, "Making the map, please wait...", false, 400 );
	if( m_iTab == 0 )
	{
		if( Button( 1, 540, 424, 86, 26, "Start", true, Selected() != NULL && !busy )) m_iStart = 3;
	}
	else if( Button( 2, 540, 424, 86, 26, "Create map", true, !busy )) CreateMap();
	if( Button( 3, 634, 424, 86, 26, "Cancel" )) Hide();

	if( m_iBuild && --m_iBuild == 0 && Selected( ) && !UI_PCStudio_Build( Selected()->id.c_str( )))
		Message( MSG_INFO, "Build map", "The map could not be opened.", "OK" );
	if( m_iStart && --m_iStart == 0 && Selected( ) && !Studio_Play( Selected()->id.c_str(), NULL ))
		Message( MSG_INFO, "Build map", "The map could not be started. It needs solid blocks to stand on.", "OK" );
}

void CMenuPCStudio::CreateMap( void )
{
	CStudioMap map;
	map.Create( CvarInt( "ui_studio_size" ), CvarInt( "ui_studio_ground" ), CvarInt( "ui_studio_sky" ), CvarInt( "ui_studio_unit" ));
	map.title = fields[0].GetBuffer();
	if( map.title.find_first_not_of( ' ' ) == std::string::npos ) map.title = L( "My map" );
	const std::string id = Studio_MakeId( map.title.c_str( ));
	if( !Studio_SaveMap( id.c_str(), map ))
	{
		Message( MSG_INFO, "Build map", "The map could not be saved (storage full or not writable)", "OK" );
		return;
	}
	Refresh( id.c_str( ));
	m_iTab = 0;
	m_iBuild = 3; // straight to the build screen
}

void CMenuPCStudio::Duplicate( void )
{
	CStudioMap map;
	if( !Studio_LoadMap( Selected()->id.c_str(), map )) return;
	map.title += " 2";
	const std::string id = Studio_MakeId( map.title.c_str( ));
	if( Studio_SaveMap( id.c_str(), map )) Refresh( id.c_str( ));
}

void CMenuPCStudio::Rename( const char *title )
{
	CStudioMap map;
	const studioRow_t *r = Selected();
	if( !r || !title[0] || r->title == title || !Studio_LoadMap( r->id.c_str(), map )) return;
	const std::string old = r->id;
	map.title = title;
	const std::string id = Studio_MakeId( title );
	if( !Studio_SaveMap( id.c_str(), map )) return;
	Studio_DeleteFiles( old.c_str(), true );
	Refresh( id.c_str( ));
}

void CMenuPCStudio::OnMessage( int id, int button )
{
	if( id != MSG_DELETE || button != 0 || !Selected( )) return;
	Studio_DeleteFiles( Selected()->id.c_str(), true );
	Refresh( NULL );
}

void CMenuPCStudioName::DrawContents( void )
{
	Label( 18, 44, "Map name", false, 90 );
	Field( 0, 110, 41, 232, 22 );
	bool ok = Button( 1, 160, 92, 86, 26, "OK", true );
	if( ok )
	{
		const std::string title = fields[0].GetBuffer();
		Hide();
		s_pStudio->Rename( title.c_str( ));
		return;
	}
	if( Button( 2, 256, 92, 86, 26, "Cancel" )) Hide();
}

// ---------------------------------------------------------------------------
static void Studio_RegisterKeep( const char *name, const char *def )
{
	// a value from config.cfg stays (registering again would put the default back)
	const char *cur = EngFuncs::GetCvarString( name );
	char keep[64];
	Q_strncpy( keep, cur && cur[0] ? cur : def, sizeof( keep ));
	EngFuncs::CvarRegister( name, keep, FCVAR_ARCHIVE );
}

static void Studio_Precache( void )
{
	Studio_RegisterKeep( "ui_studio_size", "48" );
	Studio_RegisterKeep( "ui_studio_unit", "32" );
	Studio_RegisterKeep( "ui_studio_ground", "0" );
	Studio_RegisterKeep( "ui_studio_sky", "0" );
	Studio_RegisterKeep( "ui_studio_last", "" );
	Studio_RegisterKeep( "ui_studio_speed", "12" ); // flying, blocks per second
	Studio_RegisterKeep( "ui_studio_sens", "1" );
	Studio_RegisterKeep( "ui_modes", "1" );         // mode tiles in the main menu
	s_pStudio = new CMenuPCStudio();
	s_pName = new CMenuPCStudioName();
}

static void Studio_Shutdown( void )
{
	delete s_pStudio;
	delete s_pName;
	s_pStudio = NULL;
	s_pName = NULL;
}

void UI_PCStudio_Open( void )
{
	if( s_pStudio ) s_pStudio->Show();
}
ADD_MENU4( ui_studio, Studio_Precache, UI_PCStudio_Open, Studio_Shutdown );

// ---------------------------------------------------------------------------
// main menu: other modes, bottom right, one long tile each (picture, name, description)
// ---------------------------------------------------------------------------
static HIMAGE Studio_TilePicture( void )
{
	const int w = 380, h = 212;
	CStudioMap map;
	map.Create( 48, STU_GROUND_FORT, STU_SKY_DAY, STU_SMALL );
	std::vector<uint8_t> px( w * h * 4 );
	map.RenderOverview( &px[0], w, h );
	return Studio_MakePicture( "#mode_studio.tga", &px[0], w, h );
}

static const struct pcMode_t
{
	const char *name;
	const char *text;              // description, two lines
	const char *picture;           // own picture (.tga / .png), used when the file exists
	HIMAGE (*makePicture)( void ); // otherwise this one, can be NULL
	void (*open)( void );
}
s_modes[] =
{
	{ "Build map", "Build a map with blocks,\nsave it and play with bots", "gfx/shell/modes/studio.tga", Studio_TilePicture, UI_PCStudio_Open },
};
enum { NUM_MODES = sizeof( s_modes ) / sizeof( s_modes[0] ) };

static struct
{
	HIMAGE pic[NUM_MODES];
	bool loaded[NUM_MODES];
	int pressed;                   // tile under the finger, -1 = none
	int pressY;
	float scroll, pressScroll;     // when the tiles do not fit the screen
	bool moved;
	pcFont_t fName, fText;
} s_tiles = { {}, {}, -1, 0, 0, 0, false, pcFont_t(), pcFont_t() };

static float Modes_Scale( void ) { return PCMain_Scale() * 600.0f / 920.0f; }

static void Modes_Rect( int i, int r[4] )
{
	const float k = Modes_Scale();
	r[2] = (int)( 560 * k ); r[3] = (int)( 122 * k );
	r[0] = (int)( ScreenWidth - uiStatic.safeRight - 40 * k ) - r[2];
	r[1] = (int)( ScreenHeight - 44 * k - r[3] - i * ( r[3] + 12 * k ) + s_tiles.scroll );
}

static bool Modes_Visible( void )
{
	return EngFuncs::GetCvarFloat( "ui_modes" ) != 0.0f && !UI_PCStudio_Building();
}

static int Modes_At( int x, int y )
{
	for( int i = 0; i < NUM_MODES; i++ )
	{
		int r[4];
		Modes_Rect( i, r );
		if( x >= r[0] && x < r[0] + r[2] && y >= r[1] && y < r[1] + r[3] ) return i;
	}
	return -1;
}

void PCModes_Draw( bool active )
{
	if( !Modes_Visible( )) return;
	const pcScheme_t &s = g_pcScheme;
	const float k = Modes_Scale();

	if( s_tiles.pressed >= 0 && active )
	{
		const int dy = uiStatic.cursorY - s_tiles.pressY;
		if( abs( dy ) > 16 * k ) s_tiles.moved = true;
		if( s_tiles.moved ) s_tiles.scroll = s_tiles.pressScroll + dy;
	}
	const float total = 88 * k + NUM_MODES * 134 * k - 12 * k;
	s_tiles.scroll = std::max( 0.0f, std::min( s_tiles.scroll, total - ScreenHeight ));

	const int hot = active ? Modes_At( uiStatic.cursorX, uiStatic.cursorY ) : -1;
	HFont fn = s_tiles.fName.GetPx( s.titleFont, (int)( 27 * k ), true ), ft = s_tiles.fText.GetPx( s.font, (int)( 19 * k ));
	for( int i = 0; i < NUM_MODES; i++ )
	{
		const pcMode_t &m = s_modes[i];
		int r[4];
		Modes_Rect( i, r );
		if( r[1] + r[3] < 0 || r[1] > ScreenHeight ) continue;
		if( !s_tiles.loaded[i] )
		{
			s_tiles.loaded[i] = true;
			if( m.picture && EngFuncs::FileExists( m.picture )) s_tiles.pic[i] = EngFuncs::PIC_Load( m.picture );
			if( !s_tiles.pic[i] && m.makePicture ) s_tiles.pic[i] = m.makePicture();
		}
		const bool down = active && s_tiles.pressed == i && hot == i && !s_tiles.moved;
		const int pad = (int)( 7 * k ), pw = (int)( 190 * k ), ph = r[3] - pad * 2;
		PC_Box( r[0], r[1], r[2], r[3], s.bg, down );
		PC_Box( r[0] + pad, r[1] + pad, pw, ph, s.bgDark, true );
		if( s_tiles.pic[i] )
		{
			EngFuncs::PIC_Set( s_tiles.pic[i], 255, 255, 255, 255 );
			EngFuncs::PIC_Draw( r[0] + pad + 2, r[1] + pad + 2, pw - 4, ph - 4 );
		}
		const int tx = r[0] + pad + pw + (int)( 10 * k ), tw = r[0] + r[2] - pad - tx;
		PC_Text( fn, tx + (int)( 5 * k ), r[1] + pad, tw, (int)( 38 * k ), m.name, hot == i || down ? s.menuTextHot : s.textBright, QM_LEFT );
		const int by = r[1] + pad + (int)( 42 * k ), bh = r[1] + r[3] - pad - by;
		PC_Box( tx, by, tw, bh, s.bgDark, true );
		const int ch = PC_FontH( ft );
		if( ch > 0 )
			UI_DrawString( ft, tx + (int)( 12 * k ), by + ( bh - ch * 2 ) / 2, tw - (int)( 16 * k ), bh, L( m.text ), s.text, ch, QM_TOP | QM_LEFT, ETF_FORCECOL );
	}
}

bool PCModes_Key( bool down )
{
	if( !Modes_Visible( )) return false;
	const int at = Modes_At( uiStatic.cursorX, uiStatic.cursorY );
	if( down )
	{
		s_tiles.pressed = at;
		s_tiles.pressY = uiStatic.cursorY;
		s_tiles.pressScroll = s_tiles.scroll;
		s_tiles.moved = false;
		return at >= 0;
	}
	const int p = s_tiles.pressed;
	s_tiles.pressed = -1;
	if( p < 0 ) return false;
	if( p == at && !s_tiles.moved )
	{
		EngFuncs::PlayLocalSound( uiStatic.sounds[SND_LAUNCH] );
		s_modes[p].open();
	}
	return true;
}
