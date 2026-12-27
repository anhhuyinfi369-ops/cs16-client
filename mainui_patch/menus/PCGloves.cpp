/*
PCGloves.cpp -- [cs16-gloves] window "Inventory" (console: ui_inventory, ui_gloves):
gloves of the view model hands and the knife skin

Gloves, pictures .bmp, .tga or .png, numbers 1 to 99:
  models/texture/hands/#M_S_<number>.bmp   male hands
  models/texture/hands/#F_S_<number>.bmp   female hands
Knives, numbers 1 to 99:
  models/knife/v_knife_<number>.mdl

Small pictures for this window (bmp, tga or png), number 0 = the usual ones:
  models/texture/hands/icon/M_S_<number>.bmp, F_S_<number>.bmp   256x256
  models/knife/icon/v_knife_<number>.bmp                         512x192
The large picture on the right has the same name in the folder icon/big/ (688x512), without
one the small picture is shown there.
A glove without one shows its own picture. No model is loaded here, that is slow on a phone.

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
written when OK is pressed. The client library does the rest.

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

void UI_Gloves_Menu( void );

#define GLOVE_DIR  "models/texture/hands/"
#define KNIFE_DIR  "models/knife/"
#define INV_MAX    99
#define ICON_DIR   "icon/"
#define BIG_DIR    "icon/big/"

// layout: kinds, names, large picture from left to right
#define INV_TOP    30
#define INV_H      456
#define INV_KIND_W 139
#define INV_KIND_H 55       // 8 kinds fit, with more the column scrolls
#define INV_LIST_X 140
#define INV_LIST_W 206
#define INV_ROW_H  38
#define INV_BOX_X  346
#define INV_BOX_W  613
#define INV_CAP_H  52       // strip with the name over the picture

#define INV_ID_KINDS 20
#define INV_ID_LIST  21     // + kind

// a further kind: one more here, in s_invTabs and s_invCvar, and its files in FindFiles / ReadList
enum { INV_MALE = 0, INV_FEMALE, INV_KNIFE, INV_COUNT };

static const char *s_invTabs[INV_COUNT] = { "Male hands", "Female hands", "Knife skin" };
static const char *s_invCvar[INV_COUNT] = { "cl_glove_male", "cl_glove_female", "cl_knife_skin" };

// some engines give NULL for a cvar that is not there
static bool HasCvar( const char *name )
{
	const char *s = EngFuncs::GetCvarString( name );
	return s && s[0];
}

class CMenuPCGloves : public CPCWindow
{
public:
	CMenuPCGloves() : CPCWindow( "CMenuPCGloves", "Inventory", 960, 500 ), m_iTab( 0 ), m_iLargeTab( -1 ), m_iRow( 0 )
	{
		memset( m_iCount, 0, sizeof( m_iCount ));
		memset( m_usual, 0, sizeof( m_usual ));
		memset( m_iPick, 0, sizeof( m_iPick ));
		memset( &m_large, 0, sizeof( m_large ));
	}
	void Show() override;
	void DrawContents( void ) override;
	void DrawListRow( int listId, int row, int x, int y, int w, int h, bool selected ) override;
	void OnClose( void ) override { Leave(); }

private:
	struct item_t
	{
		int number;
		char file[64];         // the picture to show, empty = none
		char name[48];
		HIMAGE pic;
		bool loaded;
	};

	void FindFiles( void );
	void ReadList( bool knives );
	void AddItem( int kind, int number, const char *name );
	int DarkList( int id, float x, float w, int rows, float rowH, pcListState_t &st );
	void Page( void );
	void DrawLarge( int row );
	void ListFill( int x, int y, int w, int h, unsigned int color );
	void FindIcons( bool big );
	void IconName( int kind, int number, char *out, int size, bool big = false ) const;
	item_t &Item( int row ) { return row > 0 ? m_list[m_iTab][row - 1] : m_usual[m_iTab]; }
	static void FreeItem( item_t &g );
	void FreePictures( void );
	void Leave( void ) { FreePictures(); Hide(); }

	item_t m_list[INV_COUNT][INV_MAX];
	item_t m_usual[INV_COUNT];  // number 0
	int m_iPick[INV_COUNT];     // chosen here, goes to the cvars with OK
	int m_iCount[INV_COUNT];
	pcListState_t m_scroll[INV_COUNT];
	pcListState_t m_kindScroll;
	item_t m_large;             // the large picture, only one is loaded
	int m_iLargeTab;
	int m_iRow;                 // line of the chosen one
	pcFont_t m_fName;
	int m_iTab;

	// files that are there: bit n = the n-th kind of file name, see AddItem
	unsigned char m_have[INV_COUNT][INV_MAX + 1];
	unsigned char m_icon[INV_COUNT][INV_MAX + 1];
	unsigned char m_big[INV_COUNT][INV_MAX + 1];
};

void CMenuPCGloves::Show( void )
{
	ForgetSavedCvars();
	FreePictures();
	memset( m_iCount, 0, sizeof( m_iCount ));
	FindFiles();
	ReadList( false );
	ReadList( true );

	for( int k = 0; k < INV_COUNT; k++ )
	{
		item_t &u = m_usual[k];
		memset( &u, 0, sizeof( u ));
		Q_strncpy( u.name, L( k == INV_KNIFE ? "Usual knife" : "Usual hands" ), sizeof( u.name ));
		if( m_icon[k][0] ) IconName( k, 0, u.file, sizeof( u.file ));

		// the chosen one is in the middle of the list
		m_iPick[k] = (int)EngFuncs::GetCvarFloat( s_invCvar[k] );
		m_scroll[k] = pcListState_t();
		for( int i = 0; i < m_iCount[k]; i++ )
			if( m_list[k][i].number == m_iPick[k] )
				m_scroll[k].scroll = (float)( U( INV_ROW_H ) * ( i - 3 ));
	}
	m_iLargeTab = -1;
	CPCWindow::Show();
}

void CMenuPCGloves::FreeItem( item_t &g )
{
	if( g.pic )
		EngFuncs::PIC_Free( g.file );
	g.pic = 0;
	g.loaded = false;
}

void CMenuPCGloves::FreePictures( void )
{
	FreeItem( m_large );
	m_iLargeTab = -1;
	for( int k = 0; k < INV_COUNT; k++ )
	{
		FreeItem( m_usual[k] );
		for( int i = 0; i < m_iCount[k]; i++ )
			FreeItem( m_list[k][i] );
	}
}

static const char *s_exts[] = { "bmp", "tga", "png" };

// "<number>.<extension>" -> number, rest = the extension; -1 = something else
static int FileNumber( const char *s, const char **rest )
{
	if( !isdigit( (unsigned char)*s ) || ( *s == '0' && s[1] != '.' ))
		return -1;
	char *end;
	const long n = strtol( s, &end, 10 );
	if( n < 0 || n > INV_MAX || *end != '.' )
		return -1;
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
		for( int e = 0; n > 0 && e < 3; e++ )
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
		if( n > 0 && !stricmp( ext, "mdl" ))
			m_have[INV_KNIFE][n] = 1;
	}

	FindIcons( false );
	FindIcons( true );
}

void CMenuPCGloves::FindIcons( bool big )
{
	unsigned char ( *have )[INV_MAX + 1] = big ? m_big : m_icon;
	const char *ext = "";
	memset( have, 0, sizeof( m_icon ));
	for( int d = 0; d < 2; d++ )
	{
		char mask[64];
		int numFiles = 0;
		snprintf( mask, sizeof( mask ), "%s%s*", d ? KNIFE_DIR : GLOVE_DIR, big ? BIG_DIR : ICON_DIR );
		char **files = EngFuncs::GetFilesList( mask, &numFiles, false );
		for( int i = 0; files && i < numFiles; i++ )
		{
			const char *s = strrchr( files[i], '/' );
			s = s ? s + 1 : files[i];
			const int kind = d ? ( !strnicmp( s, "v_knife_", 8 ) ? INV_KNIFE : -1 )
				: ( !strnicmp( s, "M_S_", 4 ) ? INV_MALE : ( !strnicmp( s, "F_S_", 4 ) ? INV_FEMALE : -1 ));
			if( kind < 0 ) continue;
			const int n = FileNumber( s + ( d ? 8 : 4 ), &ext );
			for( int e = 0; n >= 0 && e < 3; e++ )
				if( !stricmp( ext, s_exts[e] ))
					have[kind][n] |= 1 << e;
		}
	}
}

void CMenuPCGloves::IconName( int kind, int number, char *out, int size, bool big ) const
{
	static const char *names[INV_COUNT] = { "M_S_", "F_S_", "v_knife_" };
	const unsigned char have = big ? m_big[kind][number] : m_icon[kind][number];
	int e = 0;
	while( e < 2 && !( have & ( 1 << e ))) e++;
	snprintf( out, size, "%s%s%s%d.%s", kind == INV_KNIFE ? KNIFE_DIR : GLOVE_DIR, big ? BIG_DIR : ICON_DIR, names[kind], number, s_exts[e] );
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

	if( m_icon[kind][number] )
		IconName( kind, number, g.file, sizeof( g.file ));
	else if( kind == INV_KNIFE )
		g.file[0] = 0;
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

// the scissor does not hold for filled boxes: keep them inside the list
void CMenuPCGloves::ListFill( int x, int y, int w, int h, unsigned int color )
{
	const int top = Q_max( y, Y( INV_TOP ));
	const int bottom = Q_min( y + h, Y( INV_TOP ) + U( INV_H ));
	if( bottom > top ) UI_FillRect( x, top, w, bottom - top, color );
}

// rows of both columns
void CMenuPCGloves::DrawListRow( int listId, int row, int x, int y, int w, int h, bool selected )
{
	const pcScheme_t &s = g_pcScheme;
	if( listId == INV_ID_KINDS )
	{
		const int gap = U( 7 ), bx = x + U( 5 ), by = y + gap, bw = w - U( 5 ), bh = h - gap;
		selected = row == m_iTab;
		ListFill( bx, by, bw, bh, selected ? s.selBg : PackRGBA( 52, 59, 46, 255 ));
		PC_Text( Font(), bx, by, bw, bh, L( s_invTabs[row] ), selected ? s.textBright : s.text, QM_CENTER );
		return;
	}
	selected = row == m_iRow;
	if( selected ) ListFill( x, y, w, h, s.selBg );
	PC_Text( Font(), x + U( 12 ), y, w - U( 13 ), h, Item( row ).name, selected ? s.textBright : s.text, QM_LEFT );
}

// List() on a dark column, with a thin bar in place of its wide one
int CMenuPCGloves::DarkList( int id, float fx, float fw, int rows, float rowH, pcListState_t &st )
{
	const pcScheme_t saved = g_pcScheme;
	const unsigned int dark = PackRGBA( 30, 34, 28, 255 );
	const int x = X( fx ), y = Y( INV_TOP ), w = U( fw ), h = U( INV_H ), strip = U( 16 ) + 1;
	bool twice;

	g_pcScheme.bg = g_pcScheme.bgDark = g_pcScheme.borderLight = g_pcScheme.borderDark = dark;
	const int row = List( id, fx, INV_TOP, fw, INV_H, rows, rowH, -1, st, twice );
	g_pcScheme = saved;

	const int total = rows * U( rowH );
	UI_FillRect( x + w - strip, y, strip, h, dark );
	if( total > h )
	{
		const int barH = Q_max( h * h / total, U( 20 )), maxScroll = total - h + 2;
		UI_FillRect( x + w - U( 9 ), y + (int)(( h - barH ) * ( st.scroll / maxScroll )), U( 5 ), barH, saved.borderLight );
	}
	return row;
}

// the chosen one: large picture, name and number
void CMenuPCGloves::DrawLarge( int row )
{
	const pcScheme_t &s = g_pcScheme;
	const int x = X( INV_BOX_X ), y = Y( INV_TOP ), w = X( INV_BOX_X + INV_BOX_W ) - x, h = U( INV_H );
	item_t &g = Item( row );

	UI_FillRect( x, y, w, h, PackRGBA( 46, 48, 52, 255 ));

	if( m_iLargeTab != m_iTab || m_large.number != g.number )
	{
		FreeItem( m_large );
		m_iLargeTab = m_iTab;
		m_large.number = g.number;
		m_large.file[0] = 0;
		if( m_big[m_iTab][g.number] )
			IconName( m_iTab, g.number, m_large.file, sizeof( m_large.file ), true );
	}
	if( m_large.file[0] && !m_large.loaded )
	{
		m_large.loaded = true;
		m_large.pic = EngFuncs::PIC_Load( m_large.file );
	}
	if( !m_large.pic && !g.loaded )
	{
		g.loaded = true;
		if( g.file[0] ) g.pic = EngFuncs::PIC_Load( g.file );
	}

	const HIMAGE pic = m_large.pic ? m_large.pic : g.pic;
	if( pic )
	{
		// not stretched: hands fill the panel (a bit is cut off if the shape differs), knives stay whole
		const int iw = EngFuncs::PIC_Width( pic ), ih = EngFuncs::PIC_Height( pic );
		if( iw > 0 && ih > 0 )
		{
			const float kw = (float)w / iw, kh = (float)h / ih;
			const float k = m_large.pic && ( m_iTab != INV_KNIFE || fabs( kw / kh - 1.0f ) < 0.02f ) ? Q_max( kw, kh ) : Q_min( kw, kh );
			const int pw = Q_min( w, (int)( iw * k + 0.5f )), ph = Q_min( h, (int)( ih * k + 0.5f ));
			wrect_t rc;
			rc.left = Q_max( 0, (int)(( iw - pw / k ) / 2 ));
			rc.right = iw - rc.left;
			rc.top = Q_max( 0, (int)(( ih - ph / k ) / 2 ));
			rc.bottom = ih - rc.top;
			EngFuncs::PIC_Set( pic, 255, 255, 255 );
			EngFuncs::PIC_Draw( x + ( w - pw ) / 2, y + ( h - ph ) / 2, pw, ph, &rc );
		}
	}
	else
		PC_Text( Font(), x, y, w, h - U( INV_CAP_H ), "No picture", s.textDim, QM_CENTER );

	// the buttons are on the right of the strip
	const int capH = U( INV_CAP_H ), ty = y + h - capH, tw = U( 340 );
	UI_FillRect( x, ty, w, capH, PackRGBA( 20, 24, 18, 160 ));
	if( row > 0 )
	{
		char txt[32];
		snprintf( txt, sizeof( txt ), "%d / %d", row, m_iCount[m_iTab] );
		PC_Text( Font(), x + U( 14 ), ty + U( 29 ), tw, U( 18 ), txt, s.textDim, QM_LEFT );
	}
	PC_Text( m_fName.GetPx( s.titleFont, U( 18 )), x + U( 14 ), ty + ( row > 0 ? U( 3 ) : 0 ), tw, row > 0 ? U( 28 ) : capH, g.name, s.textBright, QM_LEFT );
}

void CMenuPCGloves::Page( void )
{
	const int kind = m_iTab;
	int sel = 0;
	for( int i = 0; i < m_iCount[kind]; i++ )
		if( m_list[kind][i].number == m_iPick[kind] ) sel = i + 1;

	m_iRow = sel; // DrawListRow marks it, not List()
	const int row = DarkList( INV_ID_LIST + kind, INV_LIST_X, INV_LIST_W, m_iCount[kind] + 1, INV_ROW_H, m_scroll[kind] );
	if( row >= 0 )
	{
		sel = row;
		m_iPick[kind] = Item( row ).number;
	}
	DrawLarge( sel );

	if( m_iCount[kind] > 0 )
		return;

	// how to add some, on top of the empty picture
	const float x = INV_BOX_X + 20, w = INV_BOX_W - 40;
	UI_FillRect( X( INV_BOX_X ), Y( INV_TOP ), U( INV_BOX_W ), U( INV_H - INV_CAP_H ), g_pcScheme.bgDark );
	if( kind == INV_KNIFE )
	{
		LabelWrap( x, 100, w, 60, "No knives in the list. The models are models/knife/v_knife_1.mdl, v_knife_2.mdl..." );
		LabelWrap( x, 160, w, 60, "Only knives written in knife.txt in the same folder are shown, for example: 1 Bayonet" );
		return;
	}
	LabelWrap( x, 100, w, 60, kind == INV_FEMALE ? "No gloves in the list. The pictures are models/texture/hands/#F_S_1.bmp, #F_S_2.bmp..."
		: "No gloves in the list. The pictures are models/texture/hands/#M_S_1.bmp, #M_S_2.bmp..." );
	LabelWrap( x, 160, w, 60, "Only gloves written in hands.txt in the same folder are shown, for example: 1 Red black" );
}

void CMenuPCGloves::DrawContents( void )
{
	const int kind = DarkList( INV_ID_KINDS, 1, INV_KIND_W, INV_COUNT, INV_KIND_H, m_kindScroll );
	if( kind >= 0 ) m_iTab = kind;

	if( !HasCvar( s_invCvar[m_iTab] ))
		LabelWrap( INV_LIST_X + 20, 100, 640, 60, "This needs the new client library." );
	else Page();

	if( Button( 901, 712, 443, 114, 34, "OK", true ))
	{
		for( int k = 0; k < INV_COUNT; k++ )
			if( HasCvar( s_invCvar[k] ) && m_iPick[k] != (int)EngFuncs::GetCvarFloat( s_invCvar[k] ))
				SetCvarValue( s_invCvar[k], (float)m_iPick[k] );
		EngFuncs::ClientCmd( false, "host_writeconfig\n" );
		ForgetSavedCvars();
		Leave();
	}
	else if( Button( 902, 834, 443, 114, 34, "Cancel" )) OnClose();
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
