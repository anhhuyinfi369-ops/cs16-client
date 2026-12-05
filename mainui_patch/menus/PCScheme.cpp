/*
PCScheme.cpp -- [cs16-pcmenu] scheme loader and VGUI style drawing helpers

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "PCScheme.h"
#include "Utils.h"
#include "FontManager.h"
#include "FontRenderer.h"
#include "keydefs.h"
#include "net_api.h"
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

// separate sizes: main menu (ui_pc_menuscale) and windows (ui_pc_winscale),
// both on top of ui_pc_scale
static float PCS_UserScale( const char *cvar )
{
	float v = EngFuncs::GetCvarFloat( cvar );
	if( v <= 0.1f ) v = 1.0f;
	if( v > 3.0f ) v = 3.0f;
	return v;
}

float PCMain_Scale( void )
{
	return PCScheme_Scale() * PCS_UserScale( "ui_pc_menuscale" );
}

float PCWin_Scale( void )
{
	float user = EngFuncs::GetCvarFloat( "ui_pc_scale" );
	if( user <= 0.1f ) user = 1.0f;
	return user * PCS_UserScale( "ui_pc_winscale" );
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
	return GetPx( f, (int)( tall600 * PCScheme_Scale() + 0.5f ), bold );
}

HFont pcFont_t::GetPx( const char *f, int px, bool bold )
{
	float sc = PCScheme_Scale();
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
	s = L( s ); // translated (ui_language), same as PC_Text draws it
	return g_FontMgr->GetTextWideScaled( f, s, PC_FontH( f ));
}

void PC_Text( HFont f, int x, int y, int w, int h, const char *s, unsigned int col, unsigned int justify, bool shadow )
{
	int ch = PC_FontH( f );
	if( ch <= 0 || !s ) return;
	if( s[0] ) s = L( s ); // every PC window text goes through the translation (ui_language)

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

// ===========================================================================
// skin for the other mainui pages
// ===========================================================================
static pcFont_t s_fFrameTitle, s_fButton, s_fSmall;

bool PC_Active( void )
{
	return EngFuncs::GetCvarFloat( "ui_pcmenu" ) != 0.0f;
}

HIMAGE PC_ClearPic( void )
{
	static HIMAGE pic = 0;
	if( pic ) return pic;
	// 4x4 32 bit TGA, all pixels transparent
	unsigned char buf[18 + 4 * 4 * 4];
	memset( buf, 0, sizeof( buf ));
	buf[2] = 2;                 // uncompressed true color
	buf[12] = 4; buf[14] = 4;   // width, height
	buf[16] = 32;               // bits per pixel
	buf[17] = 0x28;             // alpha bits, top left origin
	pic = EngFuncs::PIC_Load( "#pc_clear.tga", buf, sizeof( buf ), 0 );
	return pic;
}

unsigned int PC_SelColor( void )
{
	PCScheme_Load();
	return g_pcScheme.selBg;
}

void PC_ApplyGlobalColors( void )
{
	if( !PC_Active( ))
		return;

	PCScheme_Load();
	const pcScheme_t &s = g_pcScheme;
	int r, g, b, a;

	uiColorHelp        = s.textDim;
	uiPromptBgColor    = s.bg;
	uiPromptTextColor  = s.text;
	uiPromptFocusColor = s.textBright;
	uiInputTextColor   = s.textBright;
	UnpackRGBA( r, g, b, a, s.bgDark );
	uiInputBgColor     = PackRGBA( r, g, b, 235 );
	uiInputFgColor     = s.borderDark;
	uiColorBlack       = PackRGBA( r, g, b, 235 ); // tables, drop downs
}

// ---- windows that must not get a frame
#define PC_MAX_NOFRAME 16
static const void *s_noFrame[PC_MAX_NOFRAME];
static int s_numNoFrame = 0;

void PC_SetNoFrame( const void *window )
{
	for( int i = 0; i < s_numNoFrame; i++ )
		if( s_noFrame[i] == window ) return;
	if( s_numNoFrame < PC_MAX_NOFRAME )
		s_noFrame[s_numNoFrame++] = window;
}

// ---- page titles from the banner art name (gfx/shell/head_xxx)
#define PC_MAX_BANNERS 64
struct pcBanner_t { const void *banner; char title[48]; };
static pcBanner_t s_banners[PC_MAX_BANNERS];
static int s_numBanners = 0;

static const char *PC_TitleFromArt( const char *pic )
{
	static const char *table[][2] = {
		{ "inetgames", "Servers" },           { "lan", "LAN Servers" },
		{ "config", "Options" },              { "creategame", "Create Server" },
		{ "newgame", "New Game" },            { "multi", "Multiplayer" },
		{ "customize", "Player Setup" },      { "audio", "Audio" },
		{ "video", "Video" },                 { "vidoptions", "Video Options" },
		{ "vidmodes", "Video Modes" },        { "controls", "Keyboard" },
		{ "advanced", "Mouse" },              { "advoptions", "Advanced Options" },
		{ "gameopts", "Game Options" },       { "touch", "Touch" },
		{ "touchoptions", "Touch Options" },  { "touch_options", "Touch Options" },
		{ "touch_buttons", "Touch Buttons" }, { "gamepad", "Gamepad" },
		{ "gyro", "Gyroscope" },              { "custom", "Change Game" },
		{ "load", "Load Game" },              { "save", "Save Game" },
		{ "saveload", "Save / Load" },        { "xhair", "Crosshair" },
	};
	const char *p = strrchr( pic, '/' );
	p = p ? p + 1 : pic;
	if( !strnicmp( p, "head_", 5 )) p += 5;
	for( size_t i = 0; i < sizeof( table ) / sizeof( table[0] ); i++ )
		if( !stricmp( p, table[i][0] ))
			return table[i][1];
	return NULL;
}

void PC_BannerPicture( const void *banner, const char *pic )
{
	if( !pic ) return;
	const char *t = PC_TitleFromArt( pic );
	if( !t ) return;

	for( int i = 0; i < s_numBanners; i++ )
	{
		if( s_banners[i].banner == banner )
		{
			Q_strncpy( s_banners[i].title, t, sizeof( s_banners[i].title ));
			return;
		}
	}
	if( s_numBanners < PC_MAX_BANNERS )
	{
		s_banners[s_numBanners].banner = banner;
		Q_strncpy( s_banners[s_numBanners].title, t, sizeof( s_banners[0].title ));
		s_numBanners++;
	}
}

static inline int PC_VX( float x ) { return (int)( uiStatic.xOffset + x * uiStatic.scaleX ); }
static inline int PC_VY( float y ) { return (int)( uiStatic.yOffset + y * uiStatic.scaleY ); }

// ---- movable dialogs for some old pages
bool PC_DialogRect( const char *windowName, int *x, int *y, int *w, int *h )
{
	if( !windowName || !PC_Active( ))
		return false;

	if( !strcmp( windowName, "CMenuServerBrowser" ))
	{
		// items are placed from 0,0; the window itself is moved (see PC_FrameworkDrag)
		int dw = uiStatic.width - 80;
		if( dw > 1180 ) dw = 1180;
		*w = dw;
		*h = 620;
		*x = 0;
		*y = 0;
		return true;
	}
	return false;
}

struct pcDrag_t
{
	char name[48];
	int offX, offY;     // menu units
	bool dragging;
	int startX, startY; // cursor
	int startOffX, startOffY;
	bool closePressed;
};
static const void *s_closeWindow = NULL;

bool PC_TakeClose( const void *window )
{
	if( window && s_closeWindow == window )
	{
		s_closeWindow = NULL;
		return true;
	}
	return false;
}
static pcDrag_t s_drag[8];
static int s_numDrag = 0;

static pcDrag_t *PC_GetDrag( const char *name )
{
	for( int i = 0; i < s_numDrag; i++ )
		if( !strcmp( s_drag[i].name, name )) return &s_drag[i];
	if( s_numDrag >= 8 ) return NULL;
	pcDrag_t *d = &s_drag[s_numDrag++];
	memset( d, 0, sizeof( *d ));
	Q_strncpy( d->name, name, sizeof( d->name ));
	return d;
}

static int PC_TitleH( void )
{
	return (int)( 26 * PCScheme_Scale());
}

bool PC_FrameworkDrag( const void *window, const char *windowName, Point *pos )
{
	int x, y, w, h;
	if( !PC_DialogRect( windowName, &x, &y, &w, &h ))
		return false;
	pcDrag_t *d = PC_GetDrag( windowName );
	if( !d ) return false;

	// home position: centered, near the top
	int homeX = ( uiStatic.width - w ) / 2;
	int homeY = ( 768 - h ) / 2;
	if( homeY < 0 ) homeY = 0;

	if( d->dragging )
	{
		if( !EngFuncs::KEY_IsDown( K_MOUSE1 ))
			d->dragging = false;
		d->offX = d->startOffX + (int)(( uiStatic.cursorX - d->startX ) / uiStatic.scaleX );
		d->offY = d->startOffY + (int)(( uiStatic.cursorY - d->startY ) / uiStatic.scaleY );
	}

	// mainui reads negative positions from the right / bottom, so stay >= 0
	if( homeX + d->offX < 0 ) d->offX = -homeX;
	if( homeY + d->offY < 0 ) d->offY = -homeY;
	if( homeX + d->offX > uiStatic.width - 80 ) d->offX = uiStatic.width - 80 - homeX;
	if( homeY + d->offY > 768 - 40 ) d->offY = 768 - 40 - homeY;

	int wantX = uiStatic.xOffset + homeX + d->offX;
	int wantY = uiStatic.yOffset + homeY + d->offY;
	if( pos->x != wantX || pos->y != wantY )
	{
		pos->x = wantX;
		pos->y = wantY;
		return true;
	}
	return false;
}

int PC_WindowKey( const void *window, const char *windowName, int key, bool down, Point off )
{
	if( key != K_MOUSE1 )
		return 0;
	int x, y, w, h;
	if( !PC_DialogRect( windowName, &x, &y, &w, &h ))
		return 0;
	pcDrag_t *d = PC_GetDrag( windowName );
	if( !d ) return 0;

	float sc = PCScheme_Scale();
	int sx = off.x + (int)( x * uiStatic.scaleX ), sy = off.y + (int)( y * uiStatic.scaleY );
	int sw = (int)( w * uiStatic.scaleX );
	int cs = (int)( 16 * sc ), cx = sx + sw - (int)( 8 * sc ) - cs, cy = sy + ( PC_TitleH() - cs ) / 2;
	bool onClose = uiStatic.cursorX >= cx && uiStatic.cursorX < cx + cs && uiStatic.cursorY >= cy && uiStatic.cursorY < cy + cs;

	if( down && onClose )
	{
		d->closePressed = true;
		return 1;
	}
	if( !down && d->closePressed )
	{
		d->closePressed = false;
		if( onClose ) s_closeWindow = window;
		return 1;
	}

	if( down )
	{
		if( uiStatic.cursorX >= sx && uiStatic.cursorX < sx + sw && uiStatic.cursorY >= sy && uiStatic.cursorY < sy + PC_TitleH() )
		{
			d->dragging = true;
			d->startX = uiStatic.cursorX;
			d->startY = uiStatic.cursorY;
			d->startOffX = d->offX;
			d->startOffY = d->offY;
			return 1;
		}
	}
	else if( d->dragging )
	{
		d->dragging = false;
		return 1;
	}
	return 0;
}

void PC_FrameworkBackground( const void *window, const char *windowName, const char *bannerName, const void *banner, Point off )
{
	if( !PC_Active( ))
		return;
	for( int i = 0; i < s_numNoFrame; i++ )
		if( s_noFrame[i] == window ) return;
	// windows that draw their own panel
	if( windowName && ( !strcmp( windowName, "CMenuPCMain" ) || !strcmp( windowName, "CMenuAdvSettings" )))
		return;

	PCScheme_Load();
	const pcScheme_t &s = g_pcScheme;

	const char *title = NULL;
	for( int i = 0; i < s_numBanners; i++ )
		if( s_banners[i].banner == banner )
			title = s_banners[i].title;
	if( bannerName && bannerName[0] )
		title = bannerName;

	float sc = PCScheme_Scale();
	int titleH = PC_TitleH();
	HFont ft = s_fFrameTitle.Get( s.titleFont, s.titleTall );

	int dx, dy, dw, dh;
	if( PC_DialogRect( windowName, &dx, &dy, &dw, &dh ))
	{
		// movable dialog
		int x = off.x + (int)( dx * uiStatic.scaleX ), y = off.y + (int)( dy * uiStatic.scaleY );
		int w = (int)( dw * uiStatic.scaleX ), h = (int)( dh * uiStatic.scaleY );
		PC_Window( x, y, w, h, title ? title : "", ft, titleH );

		// close button look (the page's own Done / Cancel buttons close it)
		int cs = (int)( 16 * sc ), cx = x + w - (int)( 8 * sc ) - cs, cy = y + ( titleH - cs ) / 2;
		PC_Box( cx, cy, cs, cs, s.bg, false );
		int c = cs / 4, t = (int)( 1.4f * sc ) < 1 ? 1 : (int)( 1.4f * sc );
		for( int i = c; i < cs - c; i++ )
		{
			UI_FillRect( cx + i, cy + i, t, t, s.text );
			UI_FillRect( cx + cs - 1 - i, cy + i, t, t, s.text );
		}
		return;
	}

	int x = PC_VX( 40 ), y = PC_VY( 168 );
	int w = PC_VX( uiStatic.width - 20 ) - x;
	int h = PC_VY( 754 ) - y;

	PC_Window( x, y, w, h, title ? title : "", ft, titleH );

	// inner sunken panel like a VGUI property page
	int pad = (int)( 8 * sc );
	PC_Bevel( x + pad, y + titleH + pad / 2, w - pad * 2, h - titleH - pad * 3 / 2, true );
}

bool PC_DrawPicButton( Point pos, Size sz, const char *name, int flags, bool focused, bool pressed )
{
	if( !PC_Active( ))
		return false;

	PCScheme_Load();
	const pcScheme_t &s = g_pcScheme;

	int bh = (int)( sz.h * 0.8f );
	int by = pos.y + ( sz.h - bh ) / 2;
	int bw = (int)( sz.w * 0.86f );

	bool grayed = ( flags & QMF_GRAYED ) != 0;
	PC_Box( pos.x, by, bw, bh, s.bg, pressed && !grayed );
	if( focused && !grayed )
		UI_DrawRectangleExt( pos.x - 1, by - 1, bw + 2, bh + 2, s.borderSel, 1 );

	HFont f = s_fButton.Get( s.font, s.tall + 1 );
	unsigned int col = grayed ? s.textDisabled : ( focused ? s.textBright : s.text );
	PC_Text( f, pos.x, by, bw, bh, name, col, QM_CENTER );
	return true;
}

bool PC_DrawCheckBox( Point pos, Size sz, Point textPos, Size textSize, const char *name, HFont font, int chSize, bool checked, int flags, bool focused, bool pressed )
{
	if( !PC_Active( ))
		return false;

	PCScheme_Load();
	const pcScheme_t &s = g_pcScheme;
	bool grayed = ( flags & QMF_GRAYED ) != 0;

	// label in the scheme color
	if( name && name[0] )
		UI_DrawString( font, textPos, textSize, name, grayed ? s.textDisabled : s.text, chSize, QM_LEFT, ETF_NOSIZELIMIT | ETF_FORCECOL );

	// small sunken square like VGUI, centered in the old checkbox picture
	int box = (int)( ( sz.h < sz.w ? sz.h : sz.w ) * 0.62f );
	int bx = pos.x + ( sz.w - box ) / 2;
	int by = pos.y + ( sz.h - box ) / 2;
	PC_Box( bx, by, box, box, pressed ? s.bg : s.bgDark, true );
	if( focused && !grayed )
		UI_DrawRectangleExt( bx - 1, by - 1, box + 2, box + 2, s.borderSel, 1 );

	if( checked )
	{
		// check mark: two thick strokes made of small squares
		int t = box / 7 + 1;
		unsigned int c = grayed ? s.textDisabled : s.accent;
		for( int i = 0; i <= box / 3; i++ ) // short stroke down-right
			UI_FillRect( bx + box / 5 + i, by + box / 2 + i - t / 2, t, t, c );
		for( int i = 0; i <= box / 2; i++ ) // long stroke up-right
			UI_FillRect( bx + box / 5 + box / 3 + i, by + box / 2 + box / 3 - i - t / 2, t, t, c );
	}
	return true;
}

bool PC_DrawSlider( Point pos, Size sz, int thumbX, int thumbW, const char *name, HFont font, int chSize, bool focused )
{
	if( !PC_Active( ))
		return false;

	PCScheme_Load();
	const pcScheme_t &s = g_pcScheme;
	float sc = PCScheme_Scale();

	// label above
	int ty = pos.y - (int)( chSize * 1.5f );
	UI_DrawString( font, pos.x, ty, sz.w, chSize, name, s.text, chSize, QM_LEFT, ETF_FORCECOL );

	// groove
	int gh = (int)( 4 * sc ); if( gh < 3 ) gh = 3;
	int gy = pos.y + sz.h / 2 - gh / 2;
	PC_Box( pos.x, gy, sz.w, gh, s.borderDark, true );

	// thumb
	int tw = (int)( 10 * sc ); if( tw < 6 ) tw = 6;
	int cx = thumbX + thumbW / 2;
	PC_Box( cx - tw / 2, pos.y, tw, sz.h, s.bg, false );
	if( focused )
		UI_DrawRectangleExt( cx - tw / 2 - 1, pos.y - 1, tw + 2, sz.h + 2, s.borderSel, 1 );

	// ticks
	for( int i = 0; i <= 10; i++ )
	{
		int x = pos.x + ( sz.w - 1 ) * i / 10;
		UI_FillRect( x, pos.y + sz.h + (int)( 2 * sc ), 1, (int)( 4 * sc ), s.textDim );
	}
	return true;
}

void PC_DrawTab( Point pos, Size sz, const char *name, HFont font, int chSize, bool selected, bool hover, bool grayed )
{
	PCScheme_Load();
	const pcScheme_t &s = g_pcScheme;
	float sc = PCScheme_Scale();

	int gap = (int)( 2 * sc );
	int x = pos.x + gap / 2, w = sz.w - gap;
	int y = pos.y, h = sz.h;
	if( !selected )
	{
		y += (int)( 3 * sc );
		h -= (int)( 3 * sc );
	}

	UI_FillRect( x, y, w, h, selected ? s.bg : s.bgDark );
	// raised border without the bottom line for the selected tab
	int t = (int)( sc * 0.75f + 0.5f ); if( t < 1 ) t = 1;
	UI_FillRect( x, y, w, t, s.borderLight );
	UI_FillRect( x, y, t, h, s.borderLight );
	UI_FillRect( x + w - t, y, t, h, s.borderDark );
	if( !selected )
		UI_FillRect( x, y + h - t, w, t, s.borderLight );

	unsigned int col = grayed ? s.textDisabled : ( selected ? s.textBright : ( hover ? s.text : s.textDim ));
	UI_DrawString( font, x, y, w, h, name, col, chSize, QM_CENTER, ETF_NOSIZELIMIT | ETF_FORCECOL );
}

// ---- loading progress ----
// The engine (FWGS) only resets scr_loading, it never moves it. So while a map
// loads the bar is driven by time: it moves fast first, then slower and slower
// (never past 95 percent) until the game starts; a real value is used when bigger.
// Server downloads use scr_download (0..100 for the file being downloaded).
static int s_iLoadStart = 0;

void PC_LoadingStart( void )
{
	if( !s_iLoadStart )
		s_iLoadStart = uiStatic.realTime ? uiStatic.realTime : 1;
}

void PC_LoadingStop( void )
{
	s_iLoadStart = 0;
}

static float PC_LoadingFraction( float real )
{
	if( !s_iLoadStart )
		return real;
	float t = ( uiStatic.realTime - s_iLoadStart ) * 0.001f;
	if( t < 0.0f ) t = 0.0f;
	float fake = 0.95f * ( 1.0f - expf( -t / 9.0f ));
	return fake > real ? fake : real;
}

static bool PC_Connected( void )
{
	if( !EngFuncs::textfuncs.pNetAPI || !EngFuncs::textfuncs.pNetAPI->Status )
		return false;
	net_status_t st;
	memset( &st, 0, sizeof( st ));
	EngFuncs::textfuncs.pNetAPI->Status( &st );
	return st.connected != 0;
}

bool PC_DrawProgress( Point pos, Size sz, float progress, const char *cvar )
{
	if( !PC_Active( ))
		return false;
	PCScheme_Load();
	const pcScheme_t &s = g_pcScheme;

	const bool loadingBar = cvar && !strcmp( cvar, "scr_loading" );
	if( loadingBar )
		progress = PC_LoadingFraction( progress );

	if( progress < 0 ) progress = 0;
	if( progress > 1 ) progress = 1;

	PC_Box( pos.x, pos.y, sz.w, sz.h, s.bgDark, true );

	// blocks like the Steam loading bar
	int pad = sz.h / 5 + 1;
	int bh = sz.h - pad * 2;
	int bw = (int)( bh * 0.55f ); if( bw < 3 ) bw = 3;
	int gap = bh / 4 + 1;
	int inner = sz.w - pad * 2;
	int total = ( inner + gap ) / ( bw + gap );
	int filled = (int)( total * progress + 0.001f );
	for( int i = 0; i < filled; i++ )
		UI_FillRect( pos.x + pad + i * ( bw + gap ), pos.y + pad, bw, bh, s.accent );

	// still working: a dim block runs over the empty part
	if( loadingBar && s_iLoadStart && filled < total )
	{
		int left = total - filled;
		int i = filled + ( uiStatic.realTime / 90 ) % left;
		unsigned int c = ( s.accent & 0x00FFFFFF ) | 0x60000000;
		UI_FillRect( pos.x + pad + i * ( bw + gap ), pos.y + pad, bw, bh, c );
	}
	return true;
}

// third row of the loading window: what is going on, with the download bar
static pcFont_t s_fLoadStatus;
static void PC_DrawLoadingStatus( int x, int y, int w, int h )
{
	const pcScheme_t &s = g_pcScheme;
	const float sx = uiStatic.scaleX, sy = uiStatic.scaleY;
	HFont f = s_fLoadStatus.GetPx( s.font, (int)( 15 * sy + 0.5f ));

	int tx = x + (int)( 18 * sx ), tw = w - (int)( 36 * sx );
	int ty = y + (int)( 104 * sy ), th = (int)( 20 * sy );

	char text[128];
	const float dl = EngFuncs::GetCvarFloat( "scr_download" );
	if( dl >= 0.0f )
	{
		snprintf( text, sizeof( text ), "%s %d%%", L( "Downloading from the server:" ), (int)dl );
		PC_Text( f, tx, ty, tw, th, text, s.text, QM_LEFT );

		Point bp; Size bs;
		bp.x = tx; bp.y = y + (int)( 128 * sy );
		bs.w = w - (int)( 140 * sx ); bs.h = (int)( 18 * sy );
		PC_DrawProgress( bp, bs, dl / 100.0f, "scr_download" );
	}
	else
	{
		int secs = s_iLoadStart ? ( uiStatic.realTime - s_iLoadStart ) / 1000 : 0;
		if( secs < 0 ) secs = 0;
		const char *what = PC_Connected() ? L( "Receiving data from the server" ) : L( "Waiting for the server" );
		static const char *dots[4] = { "", ".", "..", "..." };
		snprintf( text, sizeof( text ), "%s%s  (%d s)", what, dots[( uiStatic.realTime / 400 ) % 4], secs );
		PC_Text( f, tx, ty, tw, th, text, s.textDim, QM_LEFT );
	}
}

void PC_DrawLoadingFrame( int x, int y, int w, int h, bool after )
{
	PCScheme_Load();
	const pcScheme_t &s = g_pcScheme;
	HFont ft = s_fFrameTitle.Get( s.titleFont, s.titleTall );
	const char *title = L( "GameUI_Loading" );
	if( !title || !strcmp( title, "GameUI_Loading" )) title = "Loading...";

	if( !after )
	{
		PC_Window( x, y, w, h, NULL, ft, PC_TitleH() ); // shadow + outline, the window fills itself
		return;
	}

	// the window background was drawn over the frame: border and title again
	float sc = PCScheme_Scale();
	PC_Bevel( x, y, w, h, false );
	int pad = (int)( 8 * sc ), icon = (int)( 10 * sc ), titleH = PC_TitleH();
	int iy = y + ( titleH - icon ) / 2;
	UI_FillRect( x + pad, iy, icon, icon, s.accent );
	UI_DrawRectangleExt( x + pad, iy, icon, icon, s.borderDark, 1 );
	PC_Text( ft, x + pad + icon + (int)( 6 * sc ), y, w - pad * 2 - icon, titleH, title, s.textBright, QM_LEFT );

	PC_DrawLoadingStatus( x, y, w, h );
}
