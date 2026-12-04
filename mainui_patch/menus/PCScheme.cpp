/*
PCScheme.cpp -- [cs16-pcmenu] scheme loader and VGUI style drawing helpers

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "PCScheme.h"
#include "FontManager.h"
#include "FontRenderer.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>

pcScheme_t g_pcScheme;

static bool s_bSchemeTried = false;

// ---------------------------------------------------------------------------
// tiny key/value store filled from TrackerScheme.res
// ---------------------------------------------------------------------------
#define PCS_MAX_PAIRS 768
#define PCS_MAX_FONTS 96

struct pcPair_t
{
	char key[64];
	char value[64];
	bool isColorTable; // from the "Colors" section
};

struct pcFontDef_t
{
	char key[64];
	char name[64];
	int tall;
};

static pcPair_t s_pairs[PCS_MAX_PAIRS];
static int s_numPairs = 0;
static pcFontDef_t s_fonts[PCS_MAX_FONTS];
static int s_numFonts = 0;

static const char *PCS_Find( const char *key, bool colorTable )
{
	for( int i = 0; i < s_numPairs; i++ )
	{
		if( s_pairs[i].isColorTable == colorTable && !stricmp( s_pairs[i].key, key ))
			return s_pairs[i].value;
	}
	return NULL;
}

static bool PCS_ParseColor( const char *value, unsigned int &out, int depth = 0 )
{
	if( !value || !value[0] || depth > 6 )
		return false;

	if( isdigit( (unsigned char)value[0] ))
	{
		int c[4] = { 0, 0, 0, 255 };
		int n = sscanf( value, "%d %d %d %d", &c[0], &c[1], &c[2], &c[3] );
		if( n < 3 )
			return false;
		for( int i = 0; i < 4; i++ )
		{
			if( c[i] < 0 ) c[i] = 0;
			if( c[i] > 255 ) c[i] = 255;
		}
		out = PackRGBA( c[0], c[1], c[2], c[3] );
		return true;
	}

	// a name from the Colors table
	const char *v = PCS_Find( value, true );
	if( !v ) v = PCS_Find( value, false );
	return PCS_ParseColor( v, out, depth + 1 );
}

unsigned int PCScheme_GetColor( const char *key, unsigned int def )
{
	unsigned int c;
	const char *v = PCS_Find( key, false );
	if( v && PCS_ParseColor( v, c ))
		return c;
	v = PCS_Find( key, true );
	if( v && PCS_ParseColor( v, c ))
		return c;
	return def;
}

// first key of the list that exists wins
static unsigned int PCS_Pick( unsigned int def, const char *k1, const char *k2 = NULL, const char *k3 = NULL, const char *k4 = NULL )
{
	const char *keys[4] = { k1, k2, k3, k4 };
	for( int i = 0; i < 4; i++ )
	{
		if( !keys[i] ) continue;
		unsigned int c;
		const char *v = PCS_Find( keys[i], false );
		if( !v ) v = PCS_Find( keys[i], true );
		if( v && PCS_ParseColor( v, c ))
			return c;
	}
	return def;
}

static const pcFontDef_t *PCS_FindFont( const char *k1, const char *k2 = NULL, const char *k3 = NULL )
{
	const char *keys[3] = { k1, k2, k3 };
	for( int k = 0; k < 3; k++ )
	{
		if( !keys[k] ) continue;
		for( int i = 0; i < s_numFonts; i++ )
			if( !stricmp( s_fonts[i].key, keys[k] ) && s_fonts[i].name[0] )
				return &s_fonts[i];
	}
	return NULL;
}

// ---------------------------------------------------------------------------
// KeyValues tokenizer: "quoted", bare words, { }, // comments, [$CONDITIONS]
// ---------------------------------------------------------------------------
static const char *PCS_Token( const char *p, char *tok, int size )
{
	tok[0] = 0;
	if( !p ) return NULL;

	for( ;; )
	{
		while( *p && (unsigned char)*p <= ' ' ) p++;
		if( !*p ) return NULL;

		if( p[0] == '/' && p[1] == '/' )
		{
			while( *p && *p != '\n' ) p++;
			continue;
		}
		break;
	}

	int n = 0;
	if( *p == '{' || *p == '}' )
	{
		tok[0] = *p++;
		tok[1] = 0;
		return p;
	}

	if( *p == '"' )
	{
		p++;
		while( *p && *p != '"' )
		{
			if( n < size - 1 ) tok[n++] = *p;
			p++;
		}
		if( *p == '"' ) p++;
		tok[n] = 0;
		return p;
	}

	while( *p && (unsigned char)*p > ' ' && *p != '{' && *p != '}' && *p != '"' )
	{
		if( n < size - 1 ) tok[n++] = *p;
		p++;
	}
	tok[n] = 0;
	return p;
}

static void PCS_Parse( const char *buf )
{
	char tok[256], key[256];
	const char *p = buf;

	// section path: [0] = "Scheme", [1] = Colors/BaseSettings/Fonts, [2] = font name, [3] = "1"
	char path[8][64];
	int depth = 0;
	key[0] = 0;
	bool haveKey = false;
	pcFontDef_t *curFont = NULL;

	while(( p = PCS_Token( p, tok, sizeof( tok ))))
	{
		if( tok[0] == '[' ) // platform condition, ignore
			continue;

		if( !strcmp( tok, "{" ))
		{
			if( depth < 8 )
				Q_strncpy( path[depth], haveKey ? key : "", sizeof( path[0] ));
			depth++;
			haveKey = false;

			// Fonts / <name> / "1"
			if( depth == 4 && !stricmp( path[1], "Fonts" ) && !strcmp( path[3], "1" ) && s_numFonts < PCS_MAX_FONTS )
			{
				curFont = &s_fonts[s_numFonts++];
				memset( curFont, 0, sizeof( *curFont ));
				Q_strncpy( curFont->key, path[2], sizeof( curFont->key ));
			}
			continue;
		}

		if( !strcmp( tok, "}" ))
		{
			if( depth == 4 ) curFont = NULL;
			if( depth > 0 ) depth--;
			haveKey = false;
			continue;
		}

		if( !haveKey )
		{
			Q_strncpy( key, tok, sizeof( key ));
			haveKey = true;
			continue;
		}

		// key + value
		haveKey = false;

		if( depth == 2 && ( !stricmp( path[1], "Colors" ) || !stricmp( path[1], "BaseSettings" )) && s_numPairs < PCS_MAX_PAIRS )
		{
			pcPair_t &pr = s_pairs[s_numPairs++];
			Q_strncpy( pr.key, key, sizeof( pr.key ));
			Q_strncpy( pr.value, tok, sizeof( pr.value ));
			pr.isColorTable = !stricmp( path[1], "Colors" );
		}
		else if( depth == 4 && curFont )
		{
			if( !stricmp( key, "name" )) Q_strncpy( curFont->name, tok, sizeof( curFont->name ));
			else if( !stricmp( key, "tall" )) curFont->tall = atoi( tok );
		}
	}
}

void PCScheme_Load( bool force )
{
	if( s_bSchemeTried && !force )
		return;
	s_bSchemeTried = true;

	s_numPairs = 0;
	s_numFonts = 0;

	char *afile = (char *)EngFuncs::COM_LoadFile( "resource/TrackerScheme.res" );
	g_pcScheme.loaded = afile != NULL;
	if( afile )
	{
		PCS_Parse( afile );
		EngFuncs::COM_FreeFile( afile );
	}

	pcScheme_t &s = g_pcScheme;

	// classic CS 1.6 olive green, used when the file has no value
	s.bg           = PCS_Pick( PackRGBA(  76,  88,  68, 255 ), "Frame.BgColor", "BgColor", "ControlBG" );
	s.bgDark       = PCS_Pick( PackRGBA(  62,  70,  55, 255 ), "TextEntry.BgColor", "ListPanel.BgColor", "ControlDarkBG", "WindowBG" );
	s.borderLight  = PCS_Pick( PackRGBA( 136, 145, 128, 255 ), "Border.Bright", "BorderBright" );
	s.borderDark   = PCS_Pick( PackRGBA(  40,  46,  34, 255 ), "Border.Dark", "BorderDark" );
	s.borderOuter  = PCS_Pick( PackRGBA(  27,  32,  22, 255 ), "Frame.OutlineColor", "Border.Black" );
	s.borderSel    = PCS_Pick( PackRGBA( 196, 181,  80, 255 ), "Border.Selection", "BorderSelection", "Orange" );
	s.text         = PCS_Pick( PackRGBA( 216, 222, 211, 255 ), "Label.TextColor", "Button.TextColor", "FgColor", "OffWhite" );
	s.textDim      = PCS_Pick( PackRGBA( 160, 170, 152, 255 ), "Label.TextDullColor", "DullWhite" );
	s.textBright   = PCS_Pick( PackRGBA( 255, 255, 255, 255 ), "Frame.TitleTextColor", "Button.ArmedTextColor", "White" );
	s.textDisabled = PCS_Pick( PackRGBA( 117, 128, 111, 255 ), "Label.DisabledFgColor1", "Button.DisabledFgColor1" );
	s.selBg        = PCS_Pick( PackRGBA( 149, 136,  49, 255 ), "ListPanel.SelectedBgColor", "SelectionBG" );
	s.selText      = PCS_Pick( PackRGBA( 255, 255, 255, 255 ), "ListPanel.SelectedTextColor", "White" );
	s.accent       = PCS_Pick( PackRGBA( 196, 181,  80, 255 ), "Orange", "Border.Selection", "BorderSelection" );
	s.menuText     = PCS_Pick( s.text, "MainMenu.TextColor", "Menu.TextColor" );
	s.menuTextHot  = PCS_Pick( s.textBright, "MainMenu.ArmedTextColor", "Menu.ArmedTextColor" );
	s.menuTextDim  = PCS_Pick( PackRGBA( 143, 152, 135, 255 ), "MainMenu.DisabledFgColor1", "DullWhite" );

	const pcFontDef_t *f;
	f = PCS_FindFont( "MainMenuFont", "MenuLarge", "EngineFont" );
	Q_strncpy( s.menuFont, f ? f->name : "Verdana", sizeof( s.menuFont ));
	s.menuTall = ( f && f->tall > 0 ) ? f->tall : 18;

	f = PCS_FindFont( "Default", "DefaultSmall" );
	Q_strncpy( s.font, f ? f->name : "Tahoma", sizeof( s.font ));
	s.tall = ( f && f->tall > 0 ) ? f->tall : 13;

	f = PCS_FindFont( "UiBold", "DefaultLarge", "Default" );
	Q_strncpy( s.titleFont, f ? f->name : s.font, sizeof( s.titleFont ));
	s.titleTall = ( f && f->tall > 0 ) ? f->tall : s.tall + 1;

	// readable minimum on phones
	if( s.menuTall < 14 ) s.menuTall = 14;
	if( s.tall < 11 ) s.tall = 11;
	if( s.titleTall < 11 ) s.titleTall = 11;

	Con_Printf( "PC menu scheme: %s (%d colors, %d fonts)\n",
		afile ? "resource/TrackerScheme.res" : "built-in", s_numPairs, s_numFonts );
}

float PCScheme_Scale( void )
{
	float user = EngFuncs::GetCvarFloat( "ui_pc_scale" );
	if( user <= 0.1f ) user = 1.0f;
	return ScreenHeight / 600.0f * user;
}

// ---------------------------------------------------------------------------
// fonts
// ---------------------------------------------------------------------------
static void PCS_FontName( const char *face, char *out, size_t size )
{
	char lower[64];
	int i;
	for( i = 0; face[i] && i < 62; i++ )
		lower[i] = tolower( (unsigned char)face[i] );
	lower[i] = 0;

	char path[128];
	snprintf( path, sizeof( path ), "gfx/fonts/%s.ttf", lower );
	if( EngFuncs::FileExists( path, false ))
	{
		// "pc_<file>" is turned into gfx/fonts/<file>.ttf by the patched FindFontDataFile
		snprintf( out, size, "pc_%s", lower );
		return;
	}

	// fallbacks: tahoma.ttf, then the menu's default font
	if( EngFuncs::FileExists( "gfx/fonts/tahoma.ttf", false ))
		Q_strncpy( out, "Tahoma", size );
	else
		Q_strncpy( out, "Trebuchet MS", size );
}

HFont pcFont_t::Get( const char *f, int tall600, bool bold )
{
	float sc = PCScheme_Scale();
	int px = (int)( tall600 * sc + 0.5f );
	if( px < 8 ) px = 8;

	if( handle && fabs( sc - scale ) < 0.01f && px == tall && !strcmp( face, f ) && g_FontMgr->GetFontTall( handle ) > 0 )
		return handle;

	char name[80];
	PCS_FontName( f, name, sizeof( name ));

	handle = CFontBuilder( name, px, bold ? 700 : 400 ).Create();
	scale = sc;
	tall = px;
	Q_strncpy( face, f, sizeof( face ));
	return handle;
}

// ---------------------------------------------------------------------------
// drawing
// ---------------------------------------------------------------------------
void PC_Bevel( int x, int y, int w, int h, bool sunken )
{
	const pcScheme_t &s = g_pcScheme;
	unsigned int tl = sunken ? s.borderDark : s.borderLight;
	unsigned int br = sunken ? s.borderLight : s.borderDark;
	int t = (int)( PCScheme_Scale() * 0.75f + 0.5f );
	if( t < 1 ) t = 1;

	UI_FillRect( x, y, w, t, tl );           // top
	UI_FillRect( x, y, t, h, tl );           // left
	UI_FillRect( x, y + h - t, w, t, br );   // bottom
	UI_FillRect( x + w - t, y, t, h, br );   // right
}

void PC_Box( int x, int y, int w, int h, unsigned int fill, bool sunken )
{
	UI_FillRect( x, y, w, h, fill );
	PC_Bevel( x, y, w, h, sunken );
}

int PC_FontH( HFont f )
{
	return f ? g_FontMgr->GetFontTall( f ) : 0;
}

int PC_TextW( HFont f, const char *s )
{
	if( !f || !s ) return 0;
	return g_FontMgr->GetTextWideScaled( f, s, PC_FontH( f ));
}

void PC_Text( HFont f, int x, int y, int w, int h, const char *s, unsigned int col, unsigned int justify, bool shadow )
{
	int ch = PC_FontH( f );
	if( ch <= 0 || !s ) return;

	if( shadow )
	{
		int o = (int)( PCScheme_Scale() + 0.5f );
		if( o < 1 ) o = 1;
		UI_DrawString( f, x + o, y + o, w, h, s, PackRGBA( 0, 0, 0, 200 ), ch, justify, ETF_NO_WRAP | ETF_NOSIZELIMIT | ETF_FORCECOL );
	}
	UI_DrawString( f, x, y, w, h, s, col, ch, justify, ETF_NO_WRAP | ETF_NOSIZELIMIT | ETF_FORCECOL );
}

void PC_Window( int x, int y, int w, int h, const char *title, HFont titleFont, int titleH )
{
	const pcScheme_t &s = g_pcScheme;
	float sc = PCScheme_Scale();
	int sh = (int)( 6 * sc );

	// drop shadow + outline
	UI_FillRect( x + sh, y + sh, w, h, PackRGBA( 0, 0, 0, 110 ));
	UI_FillRect( x - 1, y - 1, w + 2, h + 2, s.borderOuter );
	PC_Box( x, y, w, h, s.bg, false );

	if( title )
	{
		int pad = (int)( 8 * sc );
		int icon = (int)( 10 * sc );
		int iy = y + ( titleH - icon ) / 2;
		UI_FillRect( x + pad, iy, icon, icon, s.accent );
		UI_DrawRectangleExt( x + pad, iy, icon, icon, s.borderDark, 1 );
		PC_Text( titleFont, x + pad + icon + (int)( 6 * sc ), y, w - pad * 2 - icon, titleH, title, s.textBright, QM_LEFT );
	}
}
