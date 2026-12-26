/*
PCGloves.cpp -- [cs16-gloves] window "Inventory" (console: ui_inventory, ui_gloves):
gloves of the view model hands and the knife skin

Gloves, pictures .bmp, .tga or .png, numbers 1 to 99:
  models/texture/hands/#M_S_<number>.bmp   male hands
  models/texture/hands/#F_S_<number>.bmp   female hands
Knives, numbers 1 to 99:
  models/knife/v_knife_<number>.mdl

Only what is written in the lists (UTF-8) is shown, in the order of the list:
models/texture/hands/hands.txt
  1 Red black            glove 1, male and female
  M 2 Snake              male glove 2 only
  F 2 Flowers            female glove 2 only
  #M_S_3.bmp Brown       the same with the name of the picture
  // comment
models/knife/knife.txt
  1 Bayonet
  v_knife_2.mdl Butterfly

The choice is kept in cl_glove_male, cl_glove_female and cl_knife_skin (0 = the usual ones),
the client library does the rest.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "PCWindow.h"
#include "PlayerModelView.h"
#include "cl_entity.h"

void UI_Gloves_Menu( void );

#define GLOVE_DIR  "models/texture/hands/"
#define KNIFE_DIR  "models/knife/"
#define INV_MAX    99
#define GLOVE_COLS 5
#define GLOVE_PAGE ( GLOVE_COLS * 2 )

enum { INV_MALE = 0, INV_FEMALE, INV_KNIFE, INV_COUNT };

static const char *s_invTabs[INV_COUNT] = { "Male hands", "Female hands", "Knife skin" };
static const char *s_invCvar[INV_COUNT] = { "cl_glove_male", "cl_glove_female", "cl_knife_skin" };

class CMenuPCGloves : public CPCWindow
{
public:
	CMenuPCGloves() : CPCWindow( "CMenuPCGloves", "Inventory", 700, 430 ), m_iTab( 0 ), m_bMayLoad( false ), m_iBadKnife( -1 )
	{
		memset( m_iPage, 0, sizeof( m_iPage ));
		memset( m_iCount, 0, sizeof( m_iCount ));
	}
	void Show() override;
	void DrawContents( void ) override;
	void DrawListRow( int listId, int row, int x, int y, int w, int h, bool selected ) override;
	void OnClose( void ) override { RestoreCvars(); Leave(); }

private:
	struct item_t
	{
		int number;
		char file[64];
		char name[48];
		HIMAGE pic;
		bool loaded;
	};

	void FindFiles( void );
	void ReadList( bool knives );
	void AddItem( int kind, int number, const char *name );
	void Card( int slot, int number, const char *name, item_t *g );
	void PageGloves( void );
	void PageKnife( void );
	void DrawKnife( int number, int x, int y, int w, int h );
	void FreePictures( void );
	void Leave( void ) { FreePictures(); Hide(); }
	int Chosen( int kind ) const { return (int)EngFuncs::GetCvarFloat( s_invCvar[kind] ); }

	item_t m_list[INV_COUNT][INV_MAX];
	int m_iCount[INV_COUNT];
	int m_iPage[2];
	int m_iTab;
	bool m_bMayLoad;
	int m_iBadKnife;           // its model can not be loaded, do not try again
	pcListState_t m_knifeList;

	// files that are there: bit n = the n-th kind of file name, see AddItem
	unsigned char m_have[INV_COUNT][INV_MAX + 1];
};

void CMenuPCGloves::Show( void )
{
	ForgetSavedCvars();
	FreePictures();
	memset( m_iCount, 0, sizeof( m_iCount ));
	m_iBadKnife = -1;
	FindFiles();
	ReadList( false );
	ReadList( true );

	// open the page with the chosen glove
	for( int h = 0; h < 2; h++ )
	{
		m_iPage[h] = 0;
		for( int i = 0; i < m_iCount[h]; i++ )
			if( m_list[h][i].number == Chosen( h ))
				m_iPage[h] = ( i + 1 ) / GLOVE_PAGE;
	}
	CPCWindow::Show();
}

void CMenuPCGloves::FreePictures( void )
{
	for( int h = 0; h < 2; h++ )
	{
		for( int i = 0; i < m_iCount[h]; i++ )
		{
			item_t &g = m_list[h][i];
			if( g.pic )
				EngFuncs::PIC_Free( g.file );
			g.pic = 0;
			g.loaded = false;
		}
	}
}

static const char *s_exts[] = { "bmp", "tga", "png" };

// "<number>.<extension>" -> number, rest = the extension
static int FileNumber( const char *s, const char **rest )
{
	if( !isdigit( (unsigned char)*s ) || *s == '0' )
		return 0;
	char *end;
	const long n = strtol( s, &end, 10 );
	if( n < 1 || n > INV_MAX || *end != '.' )
		return 0;
	*rest = end + 1;
	return (int)n;
}

// One look at each folder. Asking the engine for every possible name is very slow: each
// name that does not exist makes it read the folders of the game again.
void CMenuPCGloves::FindFiles( void )
{
	memset( m_have, 0, sizeof( m_have ));

	const char *ext = "";
	int numFiles = 0;
	char **files = EngFuncs::GetFilesList( GLOVE_DIR "*", &numFiles, false );
	for( int i = 0; files && i < numFiles; i++ )
	{
		const char *s = strrchr( files[i], '/' );
		s = s ? s + 1 : files[i];
		const bool hash = *s == '#';
		if( hash ) s++;
		const int hand = !strnicmp( s, "M_S_", 4 ) ? INV_MALE : ( !strnicmp( s, "F_S_", 4 ) ? INV_FEMALE : -1 );
		if( hand < 0 ) continue;
		const int n = FileNumber( s + 4, &ext );
		for( int e = 0; n && e < 3; e++ )
			if( !stricmp( ext, s_exts[e] ))
				m_have[hand][n] |= 1 << ( e + ( hash ? 0 : 3 ));
	}

	// the list above is gone after this call
	numFiles = 0;
	files = EngFuncs::GetFilesList( KNIFE_DIR "*", &numFiles, false );
	for( int i = 0; files && i < numFiles; i++ )
	{
		const char *s = strrchr( files[i], '/' );
		s = s ? s + 1 : files[i];
		if( strnicmp( s, "v_knife_", 8 )) continue;
		const int n = FileNumber( s + 8, &ext );
		if( n && !stricmp( ext, "mdl" ))
			m_have[INV_KNIFE][n] = 1;
	}
}

// a line of the list; nothing happens when the file is missing or the number is there already
void CMenuPCGloves::AddItem( int kind, int number, const char *name )
{
	if( number < 1 || number > INV_MAX || !m_have[kind][number] )
		return;
	for( int i = 0; i < m_iCount[kind]; i++ )
		if( m_list[kind][i].number == number )
			return;
	if( m_iCount[kind] >= INV_MAX )
		return;

	item_t &g = m_list[kind][m_iCount[kind]++];
	g.number = number;
	g.pic = 0;
	g.loaded = false;

	if( kind == INV_KNIFE )
		snprintf( g.file, sizeof( g.file ), KNIFE_DIR "v_knife_%d.mdl", number );
	else
	{
		// the same order as the client library: with '#' first
		int t = 0;
		while( t < 5 && !( m_have[kind][number] & ( 1 << t ))) t++;
		snprintf( g.file, sizeof( g.file ), GLOVE_DIR "%s%s_%d.%s", t < 3 ? "#" : "", kind == INV_FEMALE ? "F_S" : "M_S", number, s_exts[t % 3] );
	}

	if( !name[0] )
	{
		snprintf( g.name, sizeof( g.name ), "%s %d", kind == INV_KNIFE ? L( "Knife skin" ) : L( "Glove" ), number );
		return;
	}
	Q_strncpy( g.name, name, sizeof( g.name ));
	// do not leave half of a UTF-8 letter at the end
	int len = (int)strlen( g.name );
	if( len == (int)sizeof( g.name ) - 1 )
	{
		while( len > 0 && ( (unsigned char)g.name[len - 1] & 0xC0 ) == 0x80 ) len--;
		if( len > 0 && ( (unsigned char)g.name[len - 1] & 0x80 )) len--;
		g.name[len] = 0;
	}
}

void CMenuPCGloves::ReadList( bool knives )
{
	int size = 0;
	byte *file = EngFuncs::COM_LoadFile( knives ? KNIFE_DIR "knife.txt" : GLOVE_DIR "hands.txt", &size );
	if( !file )
		return;

	const char *p = (const char *)file, *end = p + size;
	if( size >= 3 && !memcmp( p, "\xEF\xBB\xBF", 3 )) p += 3;

	while( p < end && *p )
	{
		char line[256];
		int n = 0;
		for( ; p < end && *p && *p != '\n'; p++ )
			if( n < (int)sizeof( line ) - 1 )
				line[n++] = ( *p == '\t' || *p == '\r' || *p == '"' || *p == '=' ) ? ' ' : *p;
		if( p < end && *p == '\n' ) p++;
		while( n > 0 && line[n - 1] == ' ' ) n--;
		line[n] = 0;

		char *s = line;
		while( *s == ' ' ) s++;
		if( !*s || ( s[0] == '/' && s[1] == '/' )) continue;

		// gloves: "M 2 name", "#M_S_2.bmp name", "M_S_2 name" or "2 name"
		// knives: "v_knife_2.mdl name" or "2 name"
		int hand = -1;
		if( knives )
		{
			if( !strnicmp( s, "v_knife_", 8 )) s += 8;
		}
		else
		{
			if( *s == '#' ) s++;
			const char c = (char)toupper( (unsigned char)*s );
			if( c == 'M' || c == 'F' )
			{
				hand = c == 'F' ? INV_FEMALE : INV_MALE;
				s++;
				if( !strnicmp( s, "_S_", 3 )) s += 3;
				while( *s == ' ' ) s++;
			}
		}
		if( !isdigit( (unsigned char)*s )) continue;
		const int number = (int)strtol( s, &s, 10 );
		if( !strnicmp( s, ".bmp", 4 ) || !strnicmp( s, ".tga", 4 ) || !strnicmp( s, ".png", 4 ) || !strnicmp( s, ".mdl", 4 )) s += 4;
		while( *s == ' ' || *s == '.' || *s == ':' || *s == '-' || *s == '|' ) s++;

		if( knives ) AddItem( INV_KNIFE, number, s );
		else
		{
			if( hand != INV_FEMALE ) AddItem( INV_MALE, number, s );
			if( hand != INV_MALE ) AddItem( INV_FEMALE, number, s );
		}
	}
	EngFuncs::COM_FreeFile( file );
}

// one glove: picture + name, a tap chooses it
void CMenuPCGloves::Card( int slot, int number, const char *name, item_t *g )
{
	const pcScheme_t &s = g_pcScheme;
	const int x = X( 14 + ( slot % GLOVE_COLS ) * 135.0f ), y = Y( 72 + ( slot / GLOVE_COLS ) * 150.0f );
	const int w = U( 127 ), h = U( 143 ), pic = U( 113 ), nameH = U( 22 );
	const bool on = Chosen( m_iTab ) == number;

	PC_Box( x, y, w, h, s.bgDark, !on );
	if( on )
	{
		const int t = U( 2 ) < 2 ? 2 : U( 2 );
		UI_DrawRectangleExt( x, y, w, h, s.accent, t );
	}

	const int px = x + ( w - pic ) / 2, py = y + U( 5 );
	if( g && !g->loaded && m_bMayLoad )
	{
		m_bMayLoad = false; // one picture per frame, the window stays quick
		g->loaded = true;
		g->pic = EngFuncs::PIC_Load( g->file );
	}
	if( g && g->pic )
	{
		EngFuncs::PIC_Set( g->pic, 255, 255, 255 );
		EngFuncs::PIC_Draw( px, py, pic, pic );
	}
	else
	{
		UI_FillRect( px, py, pic, pic, PackRGBA( 58, 60, 62, 255 ));
		PC_Text( Font(), px, py, pic, pic, !g ? "X" : ( g->loaded ? "No picture" : "..." ), s.textDim, QM_CENTER );
	}

	EngFuncs::PIC_EnableScissor( x + 2, y, w - 4, h );
	PC_Text( Font(), x + 2, y + h - nameH - U( 1 ), w - 4, nameH, name, on ? s.textBright : s.text, QM_CENTER );
	EngFuncs::PIC_DisableScissor();

	if( !Modal() && ClickedIn( x, y, w, h ))
	{
		in.released = false;
		SetCvarValue( s_invCvar[m_iTab], (float)number );
		EngFuncs::PlayLocalSound( uiStatic.sounds[SND_LAUNCH] );
	}
}

void CMenuPCGloves::PageGloves( void )
{
	const int total = m_iCount[m_iTab] + 1; // + the usual hands
	const int pages = ( total + GLOVE_PAGE - 1 ) / GLOVE_PAGE;
	int &page = m_iPage[m_iTab];

	for( int i = 0; i < GLOVE_PAGE; i++ )
	{
		const int k = page * GLOVE_PAGE + i;
		if( k >= total ) break;
		if( k == 0 ) Card( i, 0, L( "Usual hands" ), NULL );
		else Card( i, m_list[m_iTab][k - 1].number, m_list[m_iTab][k - 1].name, &m_list[m_iTab][k - 1] );
	}

	if( total == 1 )
	{
		LabelWrap( 160, 100, 520, 60, m_iTab == INV_FEMALE ? "No gloves in the list. The pictures are models/texture/hands/#F_S_1.bmp, #F_S_2.bmp..."
			: "No gloves in the list. The pictures are models/texture/hands/#M_S_1.bmp, #M_S_2.bmp..." );
		LabelWrap( 160, 160, 520, 60, "Only gloves written in hands.txt in the same folder are shown, for example: 1 Red black" );
	}

	if( pages > 1 )
	{
		char txt[32];
		snprintf( txt, sizeof( txt ), "%d / %d", page + 1, pages );
		if( Button( 10, 14, 392, 44, 28, "<", false, page > 0 )) page--;
		PC_Text( Font(), X( 62 ), Y( 392 ), U( 70 ), U( 28 ), txt, g_pcScheme.text, QM_CENTER );
		if( Button( 11, 136, 392, 44, 28, ">", false, page < pages - 1 )) page++;
	}
}

// ---- knives ---------------------------------------------------------------
// the model as the player sees it, drawn by the engine
void CMenuPCGloves::DrawKnife( int number, int x, int y, int w, int h )
{
	UI_FillRect( x, y, w, h, PackRGBA( 58, 60, 62, 255 ));

	char path[64];
	if( number > 0 ) snprintf( path, sizeof( path ), KNIFE_DIR "v_knife_%d.mdl", number );
	else Q_strncpy( path, "models/v_knife.mdl", sizeof( path ));

	cl_entity_t *ent = m_iBadKnife != number ? EngFuncs::GetPlayerModel() : NULL;
	if( ent )
	{
		EngFuncs::SetModel( ent, path );
		if( !ent->model ) m_iBadKnife = number;
	}
	if( !ent || !ent->model )
	{
		PC_Text( Font(), x, y, w, h, "No preview", g_pcScheme.textDim, QM_CENTER );
		return;
	}

	// the client library puts the hand textures on this model
	EngFuncs::CvarSetValue( "_cl_knife_preview", EngFuncs::GetCvarFloat( "_cl_knife_preview" ) == 1.0f ? 2.0f : 1.0f );

	memset( &ent->curstate, 0, sizeof( ent->curstate ));
	memset( &ent->latched, 0, sizeof( ent->latched ));
	ent->player = false;
	ent->index = 0;
	ent->curstate.number = 1;
	ent->curstate.animtime = gpGlobals->time;
	ent->curstate.scale = 1.0f;
	ent->curstate.framerate = 1.0f;
	ent->curstate.effects = EF_FULLBRIGHT;
	ent->curstate.rendermode = kRenderNormal;
	ent->curstate.renderamt = 255;
	for( int i = 0; i < 3; i++ )
		ent->origin[i] = ent->angles[i] = 0.0f;

	ref_viewpass_t rvp;
	memset( &rvp, 0, sizeof( rvp ));
	rvp.viewport[0] = x;
	rvp.viewport[1] = y;
	rvp.viewport[2] = w;
	rvp.viewport[3] = h;
	rvp.fov_x = 58.0f;
	rvp.viewangles[0] = 14.0f; // a bit down and to the right, where the hands are
	rvp.viewangles[1] = -7.0f;
	rvp.fov_y = 2.0f * RAD2DEG( atan( tan( DEG2RAD( rvp.fov_x * 0.5f )) * h / w ));

	EngFuncs::ClearScene();
	EngFuncs::CL_CreateVisibleEntity( ET_NORMAL, ent );
	EngFuncs::RenderScene( &rvp );
}

void CMenuPCGloves::DrawListRow( int listId, int row, int x, int y, int w, int h, bool selected )
{
	const pcScheme_t &s = g_pcScheme;
	PC_Text( Font(), x + U( 8 ), y, w - U( 10 ), h, row == 0 ? L( "Usual knife" ) : m_list[INV_KNIFE][row - 1].name,
		selected ? s.textBright : s.text, QM_LEFT );
}

void CMenuPCGloves::PageKnife( void )
{
	const int now = Chosen( INV_KNIFE );
	int sel = 0;
	for( int i = 0; i < m_iCount[INV_KNIFE]; i++ )
		if( m_list[INV_KNIFE][i].number == now ) sel = i + 1;

	bool twice;
	const int row = List( 20, 14, 74, 250, 306, m_iCount[INV_KNIFE] + 1, 32, sel, m_knifeList, twice );
	if( row >= 0 && row != sel )
	{
		sel = row;
		SetCvarValue( s_invCvar[INV_KNIFE], row ? (float)m_list[INV_KNIFE][row - 1].number : 0.0f );
		EngFuncs::PlayLocalSound( uiStatic.sounds[SND_LAUNCH] );
	}

	PC_Box( X( 276 ), Y( 74 ), U( 410 ), U( 306 ), g_pcScheme.bgDark, true );
	if( m_iCount[INV_KNIFE] == 0 )
	{
		LabelWrap( 290, 90, 380, 60, "No knives in the list. The models are models/knife/v_knife_1.mdl, v_knife_2.mdl..." );
		LabelWrap( 290, 150, 380, 60, "Only knives written in knife.txt in the same folder are shown, for example: 1 Bayonet" );
	}
	else if( !Modal() )
		DrawKnife( sel ? m_list[INV_KNIFE][sel - 1].number : 0, X( 276 ) + 1, Y( 74 ) + 1, U( 410 ) - 2, U( 306 ) - 2 );
}

void CMenuPCGloves::DrawContents( void )
{
	m_iTab = Tabs( 14, 38, s_invTabs, INV_COUNT, m_iTab );
	UI_FillRect( X( 14 ), Y( 63 ), U( 672 ), 1, g_pcScheme.borderLight );
	m_bMayLoad = true;

	if( EngFuncs::GetCvarString( s_invCvar[m_iTab] )[0] == 0 )
		LabelWrap( 30, 100, 640, 60, "This needs the new client library." );
	else if( m_iTab == INV_KNIFE ) PageKnife();
	else PageGloves();

	if( Button( 901, 496, 394, 90, 26, "OK", true ))
	{
		EngFuncs::ClientCmd( false, "host_writeconfig\n" );
		ForgetSavedCvars();
		Leave();
	}
	else if( Button( 902, 596, 394, 90, 26, "Cancel" )) OnClose();
}

// ---------------------------------------------------------------------------
static CMenuPCGloves *s_pPCGloves = NULL;

static void PCGloves_Precache( void ) { s_pPCGloves = new CMenuPCGloves(); }
static void PCGloves_Shutdown( void ) { delete s_pPCGloves; s_pPCGloves = NULL; }

ADD_MENU4( ui_inventory, PCGloves_Precache, UI_Gloves_Menu, PCGloves_Shutdown );

void UI_Gloves_Menu( void )
{
	if( s_pPCGloves )
		s_pPCGloves->Show();
}

ADD_COMMAND( ui_gloves, UI_Gloves_Menu ); // first name of the window
