/*
PCGloves.cpp -- [cs16-gloves] choose the gloves of the view model hands (console: ui_gloves)

Pictures (.bmp, .tga or .png), numbers 1 to 99:
  models/texture/hands/#M_S_<number>.bmp   male hands
  models/texture/hands/#F_S_<number>.bmp   female hands
Names (optional, UTF-8): models/texture/hands/hands.txt, one glove per line:
  1 Red black            glove 1, male and female
  M 2 Snake              male glove 2 only
  F 2 Flowers            female glove 2 only
  #M_S_3.bmp Brown       the same with the name of the picture
  // comment
The choice is kept in cl_glove_male / cl_glove_female (0 = the usual hands), the client library
puts the picture on the hands.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include "PCWindow.h"

void UI_Gloves_Menu( void );

#define GLOVE_DIR  "models/texture/hands/"
#define GLOVE_MAX  99
#define GLOVE_COLS 5
#define GLOVE_PAGE ( GLOVE_COLS * 2 )

static const char *s_handTabs[2] = { "Male hands", "Female hands" };
static const char *s_handFile[2] = { "M_S", "F_S" };
static const char *s_handCvar[2] = { "cl_glove_male", "cl_glove_female" };

class CMenuPCGloves : public CPCWindow
{
public:
	CMenuPCGloves() : CPCWindow( "CMenuPCGloves", "Gloves", 700, 430 ), m_iTab( 0 )
	{
		m_iPage[0] = m_iPage[1] = 0;
		m_iCount[0] = m_iCount[1] = 0;
	}
	void Show() override;
	void DrawContents( void ) override;
	void OnClose( void ) override { RestoreCvars(); Leave(); }

private:
	struct glove_t
	{
		int number;
		char file[64];
		char name[48];
		HIMAGE pic;
		bool loaded;
	};

	void FindGloves( void );
	void ReadNames( void );
	void SetName( int hand, int number, const char *name );
	void Card( int slot, int number, const char *name, glove_t *g );
	void FreePictures( void );
	void Leave( void ) { FreePictures(); Hide(); }
	int Chosen( int hand ) const { return (int)EngFuncs::GetCvarFloat( s_handCvar[hand] ); }

	glove_t m_list[2][GLOVE_MAX];
	int m_iCount[2];
	int m_iPage[2];
	int m_iTab;
};

void CMenuPCGloves::Show( void )
{
	ForgetSavedCvars();
	FreePictures();
	FindGloves();
	ReadNames();
	CPCWindow::Show();
}

void CMenuPCGloves::FreePictures( void )
{
	for( int h = 0; h < 2; h++ )
	{
		for( int i = 0; i < m_iCount[h]; i++ )
		{
			glove_t &g = m_list[h][i];
			if( g.pic )
				EngFuncs::PIC_Free( g.file );
			g.pic = 0;
			g.loaded = false;
		}
	}
}

void CMenuPCGloves::FindGloves( void )
{
	static const char *exts[] = { "bmp", "tga", "png" };

	for( int h = 0; h < 2; h++ )
	{
		m_iCount[h] = 0;
		for( int n = 1; n <= GLOVE_MAX; n++ )
		{
			// the same order as the client library: with '#' first
			char path[64];
			bool found = false;
			for( int t = 0; t < 6 && !found; t++ )
			{
				snprintf( path, sizeof( path ), GLOVE_DIR "%s%s_%d.%s", t < 3 ? "#" : "", s_handFile[h], n, exts[t % 3] );
				found = EngFuncs::FileExists( path ) != 0;
			}
			if( !found )
				continue;

			glove_t &g = m_list[h][m_iCount[h]++];
			g.number = n;
			Q_strncpy( g.file, path, sizeof( g.file ));
			snprintf( g.name, sizeof( g.name ), "%s %d", L( "Glove" ), n );
			g.pic = 0;
			g.loaded = false;
		}

		// open the page with the chosen glove
		m_iPage[h] = 0;
		for( int i = 0; i < m_iCount[h]; i++ )
			if( m_list[h][i].number == Chosen( h ))
				m_iPage[h] = ( i + 1 ) / GLOVE_PAGE;
	}
}

void CMenuPCGloves::SetName( int hand, int number, const char *name )
{
	for( int i = 0; i < m_iCount[hand]; i++ )
	{
		glove_t &g = m_list[hand][i];
		if( g.number != number )
			continue;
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
}

void CMenuPCGloves::ReadNames( void )
{
	int size = 0;
	byte *file = EngFuncs::COM_LoadFile( GLOVE_DIR "hands.txt", &size );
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

		// "M 2 name", "#M_S_2.bmp name", "M_S_2 name" or "2 name"
		int hand = -1;
		if( *s == '#' ) s++;
		const char c = (char)toupper( (unsigned char)*s );
		if( c == 'M' || c == 'F' )
		{
			hand = c == 'F' ? 1 : 0;
			s++;
			if( !strnicmp( s, "_S_", 3 )) s += 3;
			while( *s == ' ' ) s++;
		}
		if( !isdigit( (unsigned char)*s )) continue;
		const int number = (int)strtol( s, &s, 10 );
		if( !strnicmp( s, ".bmp", 4 ) || !strnicmp( s, ".tga", 4 ) || !strnicmp( s, ".png", 4 )) s += 4;
		while( *s == ' ' || *s == '.' || *s == ':' || *s == '-' || *s == '|' ) s++;
		if( !*s ) continue;

		if( hand != 1 ) SetName( 0, number, s );
		if( hand != 0 ) SetName( 1, number, s );
	}
	EngFuncs::COM_FreeFile( file );
}

// one glove: picture + name, a tap chooses it
void CMenuPCGloves::Card( int slot, int number, const char *name, glove_t *g )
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
	if( g && !g->loaded )
	{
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
		PC_Text( Font(), px, py, pic, pic, g ? "No picture" : "X", s.textDim, QM_CENTER );
	}

	EngFuncs::PIC_EnableScissor( x + 2, y, w - 4, h );
	PC_Text( Font(), x + 2, y + h - nameH - U( 1 ), w - 4, nameH, name, on ? s.textBright : s.text, QM_CENTER );
	EngFuncs::PIC_DisableScissor();

	if( !Modal() && ClickedIn( x, y, w, h ))
	{
		in.released = false;
		SetCvarValue( s_handCvar[m_iTab], (float)number );
		EngFuncs::PlayLocalSound( uiStatic.sounds[SND_LAUNCH] );
	}
}

void CMenuPCGloves::DrawContents( void )
{
	const pcScheme_t &s = g_pcScheme;

	m_iTab = Tabs( 14, 38, s_handTabs, 2, m_iTab );
	UI_FillRect( X( 14 ), Y( 63 ), U( 672 ), 1, s.borderLight );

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

	if( EngFuncs::GetCvarString( s_handCvar[0] )[0] == 0 )
		LabelWrap( 160, 240, 520, 60, "The gloves need the new client library." );
	else if( total == 1 )
		LabelWrap( 160, 110, 520, 100, m_iTab ? "No pictures found. Put them into models/texture/hands/ as #F_S_1.bmp, #F_S_2.bmp..."
			: "No pictures found. Put them into models/texture/hands/ as #M_S_1.bmp, #M_S_2.bmp..." );

	if( pages > 1 )
	{
		char txt[32];
		snprintf( txt, sizeof( txt ), "%d / %d", page + 1, pages );
		if( Button( 10, 14, 392, 44, 28, "<", false, page > 0 )) page--;
		PC_Text( Font(), X( 62 ), Y( 392 ), U( 70 ), U( 28 ), txt, s.text, QM_CENTER );
		if( Button( 11, 136, 392, 44, 28, ">", false, page < pages - 1 )) page++;
	}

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

ADD_MENU4( ui_gloves, PCGloves_Precache, UI_Gloves_Menu, PCGloves_Shutdown );

void UI_Gloves_Menu( void )
{
	if( s_pPCGloves )
		s_pPCGloves->Show();
}
