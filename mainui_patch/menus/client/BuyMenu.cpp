/*
BuyMenu.cpp - Counter-Strike buy menu UI implementation
Copyright (C) 2018 a1batross
Copyright (C) 2026 $_Vladislav
[buyteams] cs16client patch: buy menu like Counter-Strike Online, the guns of BOTH teams

Left:   T / CT buttons (only the guns of that team, press again = both teams), the
        categories 1..7, 8 Primary ammo, 9 Secondary ammo, 0 Exit
Right:  tiles with the picture gfx/vgui/<weapon>.tga, name and price. One press buys, the
        window stays open. Red price = not enough money. Orange / blue line = gun of T / CT
Bottom: the last primary gun, pistol and item that were bought (cvar ui_buy_set, saved).
        Press one = buy it again, "Buy" = buy all three, "Clear" = forget them.
        Auto-buy (A) and Re-buy (R).
Top:    "Auto buy ammo" (cvar ui_cs_autofill): a gun is bought with its ammo
Money: cvar cscl_currentmoney (set by the client).

Guns of AMXX plugins ([sungmua]): every line of addons/amxmodx/configs/plugins-sungmua.ini
  file.amxx ; | +smg | 2350 | Name | give_function
is one more tile in that category (+pistol +shotgun +smg +rifle +sniper +mg +equip), picture
gfx/vgui/<file>.tga. It is bought with the command buy_plugin "Name" (buy_sung_plugin.amxx).
A line with a gun of the game instead (p90) changes the name and the price of that tile.

The server must allow the guns of the other team: regamedll_patch/patch_buyteams.py,
cvar mp_buy_anyteam 1. Other servers answer that the gun is not available.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.
*/

#include "BaseMenu.h"
#include "ClientWindow.h"
#include "PCScheme.h"
#include "BuyMenu.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const bmWeapon_t s_bmBase[] =
{
	{ BM_PISTOLS, BM_BOTH, "Glock 18", "glock18", "glock", 400, 17 },
	{ BM_PISTOLS, BM_BOTH, "USP .45", "usp45", "usp", 500, 16 },
	{ BM_PISTOLS, BM_BOTH, "P228", "p228", "p228", 600, 1 },
	{ BM_PISTOLS, BM_BOTH, "Desert Eagle", "deserteagle", "deagle", 650, 26 },
	{ BM_PISTOLS, BM_T, "Dual Elites", "elites", "elites", 800, 10 },
	{ BM_PISTOLS, BM_CT, "Five-SeveN", "fiveseven", "fiveseven", 750, 11 },

	{ BM_SHOTGUNS, BM_BOTH, "M3 Super 90", "m3", "m3", 1700, 21 },
	{ BM_SHOTGUNS, BM_BOTH, "XM1014", "xm1014", "xm1014", 3000, 5 },

	{ BM_SMG, BM_T, "MAC-10", "mac10", "mac10", 1400, 7 },
	{ BM_SMG, BM_CT, "TMP", "tmp", "tmp", 1250, 23 },
	{ BM_SMG, BM_BOTH, "MP5 Navy", "mp5", "mp5", 1500, 19 },
	{ BM_SMG, BM_BOTH, "UMP .45", "ump45", "ump45", 1700, 12 },
	{ BM_SMG, BM_BOTH, "P90", "p90", "p90", 2350, 30 },

	{ BM_RIFLES, BM_T, "AK-47", "ak47", "ak47", 2500, 28 },
	{ BM_RIFLES, BM_CT, "M4A1", "m4a1", "m4a1", 3100, 22 },
	{ BM_RIFLES, BM_T, "Galil", "galil", "galil", 2000, 14 },
	{ BM_RIFLES, BM_CT, "FAMAS", "famas", "famas", 2250, 15 },
	{ BM_RIFLES, BM_T, "SG 552", "sg552", "sg552", 3500, 27 },
	{ BM_RIFLES, BM_CT, "AUG", "aug", "aug", 3500, 8 },

	{ BM_SNIPERS, BM_BOTH, "Scout", "scout", "scout", 2750, 3 },
	{ BM_SNIPERS, BM_BOTH, "AWP", "awp", "awp", 4750, 18 },
	{ BM_SNIPERS, BM_T, "G3SG1", "g3sg1", "g3sg1", 5000, 24 },
	{ BM_SNIPERS, BM_CT, "SG 550", "sg550", "sg550", 4200, 13 },

	{ BM_MG, BM_BOTH, "M249", "m249", "m249", 5750, 20 },

	{ BM_EQUIPMENT, BM_BOTH, "Kevlar", "kevlar", "vest", 650, 0 },
	{ BM_EQUIPMENT, BM_BOTH, "Kevlar + Helmet", "kevlar_helmet", "vesthelm", 1000, 0 },
	{ BM_EQUIPMENT, BM_BOTH, "HE Grenade", "hegrenade", "hegren", 300, 4 },
	{ BM_EQUIPMENT, BM_BOTH, "Flashbang", "flashbang", "flash", 200, 25 },
	{ BM_EQUIPMENT, BM_BOTH, "Smoke Grenade", "smokegrenade", "sgren", 300, 9 },
	{ BM_EQUIPMENT, BM_BOTH, "Night Vision", "nightvision", "nvgs", 1250, 0 },
	{ BM_EQUIPMENT, BM_CT, "Defuse Kit", "defuser", "defuser", 200, 0, true },
	{ BM_EQUIPMENT, BM_CT, "Tactical Shield", "shield", "shield", 2200, 0, true },
};

static_assert( sizeof( s_bmBase ) / sizeof( s_bmBase[0] ) == BM_NUM_BASE, "BM_NUM_BASE in BuyMenu.h" );

bmWeapon_t s_bmWeapons[BM_NUM_BASE + BM_MAX_PLUGINS];
int g_bmNumWeapons = 0;

// ---------------------------------------------------------------------------
// [sungmua] guns of AMXX plugins
// ---------------------------------------------------------------------------
struct bmPluginText_t { char name[32], image[64], command[48]; };
static bmPluginText_t s_bmPluginText[BM_MAX_PLUGINS];

// copies the text between two places without the spaces around it
static void BM_CopyPart( char *out, int size, const char *from, const char *to )
{
	while( from < to && (unsigned char)*from <= ' ' ) from++;
	while( to > from && (unsigned char)to[-1] <= ' ' ) to--;
	const int n = Q_min( (int)( to - from ), size - 1 );
	memcpy( out, from, n );
	out[n] = 0;
}

static void BM_PluginLine( const char *line, const char *end, int *count )
{
	static const struct { const char *name; int cat; } cats[] =
	{
		{ "+pistol", BM_PISTOLS }, { "+shotgun", BM_SHOTGUNS }, { "+smg", BM_SMG },
		{ "+rifle", BM_RIFLES }, { "+sniper", BM_SNIPERS }, { "+mg", BM_MG },
		{ "+equip", BM_EQUIPMENT }, // a knife or sword
	};

	const char *semi = (const char *)memchr( line, ';', end - line );
	if( !semi || *count >= BM_MAX_PLUGINS )
		return;

	// file.amxx [debug]
	bmPluginText_t &t = s_bmPluginText[*count];
	char file[64], part[4][32];
	BM_CopyPart( file, sizeof( file ), line, semi );
	if( !file[0] || strstr( file, "disabled" ))
		return;
	file[strcspn( file, " \t" )] = 0;
	char *ext = strstr( file, ".amxx" );
	if( ext ) *ext = 0;

	// | tile | price | name
	memset( part, 0, sizeof( part ));
	const char *p = semi + 1;
	for( int i = 0; i < 4; i++ )
	{
		const char *bar = (const char *)memchr( p, '|', end - p );
		BM_CopyPart( part[i], sizeof( part[i] ), p, bar ? bar : end );
		if( !bar )
			break;
		p = bar + 1;
	}
	if( !part[3][0] || strpbrk( part[3], "\";" ))
		return;

	const int price = Q_max( 0, atoi( part[2] ));
	for( size_t c = 0; c < sizeof( cats ) / sizeof( cats[0] ); c++ )
	{
		if( stricmp( part[1], cats[c].name ))
			continue;

		Q_strncpy( t.name, part[3], sizeof( t.name ));
		Q_strncpy( t.image, file, sizeof( t.image ));
		snprintf( t.command, sizeof( t.command ), "buy_plugin \"%s\"", t.name );
		const bmWeapon_t w = { cats[c].cat, BM_BOTH, t.name, t.image, t.command, price, 0, false, true };
		s_bmWeapons[g_bmNumWeapons++] = w;
		( *count )++;
		return;
	}

	// the tile of a gun of the game: the plugin answers to its command
	for( int w = 0; w < BM_NUM_BASE; w++ )
	{
		if( s_bmBase[w].cat == BM_EQUIPMENT || s_bmWeapons[w].plugin || stricmp( part[1], s_bmBase[w].command ))
			continue;
		Q_strncpy( t.name, part[3], sizeof( t.name ));
		s_bmWeapons[w].name = t.name;
		s_bmWeapons[w].price = price;
		s_bmWeapons[w].plugin = true;
		( *count )++;
		return;
	}
}

void BM_LoadPlugins( void )
{
	memcpy( s_bmWeapons, s_bmBase, sizeof( s_bmBase ));
	g_bmNumWeapons = BM_NUM_BASE;

	int size = 0, count = 0;
	char *text = (char *)EngFuncs::COM_LoadFile( "addons/amxmodx/configs/plugins-sungmua.ini", &size );
	if( !text )
		return;

	for( const char *line = text, *last = text + size; line < last; )
	{
		const char *end = (const char *)memchr( line, '\n', last - line );
		if( !end ) end = last;
		BM_PluginLine( line, end, &count );
		line = end + 1;
	}
	EngFuncs::COM_FreeFile( text );
}

#define BM_COLS 5
#define BM_ROWS 4
#define BM_TILES ( BM_COLS * BM_ROWS )
#define BM_SLOTS 3

// what is under the finger
enum
{
	BMH_NONE = -1,
	BMH_CAT = 0,       // + category
	BMH_PRIMAMMO = 20,
	BMH_SECAMMO,
	BMH_EXIT,
	BMH_TEAM_T,
	BMH_TEAM_CT,
	BMH_BUYSET,
	BMH_CLEAR,
	BMH_AUTOBUY,
	BMH_REBUY,
	BMH_AUTOFILL,
	BMH_STYLE,
	BMH_SLOT = 40,     // + slot
	BMH_TILE = 60      // + tile
};

// localized name without the old number ("&4 Rifles" -> "Rifles"), fallback when it is missing
const char *BM_Localized( const char *key, const char *fallback, char *out, size_t size )
{
	const char *p = L( key );
	if( p == key || !p[0] )
		p = L( fallback );
	if( *p == '&' ) p++;
	const char *q = p;
	while( *q >= '0' && *q <= '9' ) q++;
	if( q != p && ( *q == ' ' || *q == '.' || *q == ')' ))
	{
		while( *q == ' ' || *q == '.' || *q == ')' ) q++;
		p = q;
	}
	Q_strncpy( out, p, size );
	return out;
}

// ---------------------------------------------------------------------------
// shared with BuyMenuWheel.cpp
// ---------------------------------------------------------------------------
int BM_Money( void )
{
	return (int)EngFuncs::GetCvarFloat( "cscl_currentmoney" );
}

void BM_SendBuy( int w )
{
	const bmWeapon_t &wp = s_bmWeapons[w];
	EngFuncs::ClientCmd( false, wp.command );
	if( wp.cat != BM_EQUIPMENT && !wp.plugin && EngFuncs::GetCvarFloat( "ui_cs_autofill" ))
		EngFuncs::ClientCmd( false, wp.cat == BM_PISTOLS ? "secammo" : "primammo" );
}

static HIMAGE s_hPic[BM_NUM_BASE + BM_MAX_PLUGINS];
static bool s_bPicTried[BM_NUM_BASE + BM_MAX_PLUGINS];

// only when a menu is opened: searching a missing file is slow
void BM_ForgetPictures( void )
{
	memset( s_bPicTried, 0, sizeof( s_bPicTried ));
}

HIMAGE BM_Picture( int w )
{
	if( !s_bPicTried[w] )
	{
		char pic[96];
		snprintf( pic, sizeof( pic ), "gfx/vgui/%s.tga", s_bmWeapons[w].image );
		s_hPic[w] = EngFuncs::PIC_Load( pic );
		s_bPicTried[w] = true;
	}
	return s_hPic[w];
}

void BM_DrawPicture( int w, const bmRect_t &r, unsigned int color, bool right )
{
	HIMAGE img = BM_Picture( w );
	if( !img )
		return;

	const int iw = EngFuncs::PIC_Width( img ), ih = EngFuncs::PIC_Height( img );
	if( iw <= 0 || ih <= 0 )
		return;

	const float k = Q_min( (float)r.w / iw, (float)r.h / ih );
	const int dw = (int)( iw * k ), dh = (int)( ih * k );
	int cr, cg, cb, ca;
	UnpackRGBA( cr, cg, cb, ca, color );
	EngFuncs::PIC_Set( img, cr, cg, cb, ca );
	EngFuncs::PIC_DrawTrans( right ? r.x + r.w - dw : r.x + ( r.w - dw ) / 2, r.y + ( r.h - dh ) / 2, dw, dh );
}

// ---------------------------------------------------------------------------
// glossy boxes: made once in the size of the screen, no picture files needed
// ---------------------------------------------------------------------------
struct bmBox_t
{
	const char *name;
	unsigned int top, mid, bottom, border; // PackRGBA, "mid" starts in the middle (gloss)
	float radius;                          // menu units
};

enum { BMB_BUTTON = 0, BMB_BUTTON_ON, BMB_AMMO, BMB_EXIT, BMB_KEY, BMB_FRAME, BMB_TILE, BMB_TILE_ON, BMB_SLOT, BMB_GREY, BMB_RED, BMB_BLUE, BMB_PANEL, BMB_COUNT };

static const bmBox_t s_bmBoxes[BMB_COUNT] =
{
	{ "btn",    PackRGBA( 92, 92, 92, 225 ),   PackRGBA( 44, 44, 44, 225 ),  PackRGBA( 58, 58, 58, 225 ),   PackRGBA( 20, 20, 20, 255 ), 5 },
	{ "btnon",  PackRGBA( 128, 146, 152, 235 ),PackRGBA( 84, 100, 106, 235 ),PackRGBA( 112, 130, 136, 235 ),PackRGBA( 150, 175, 182, 255 ), 5 },
	{ "ammo",   PackRGBA( 140, 134, 46, 230 ), PackRGBA( 84, 80, 18, 230 ),  PackRGBA( 104, 98, 24, 230 ),  PackRGBA( 50, 46, 8, 255 ), 5 },
	{ "exit",   PackRGBA( 176, 40, 32, 230 ),  PackRGBA( 112, 18, 14, 230 ), PackRGBA( 136, 26, 20, 230 ),  PackRGBA( 60, 8, 6, 255 ), 5 },
	{ "key",    PackRGBA( 128, 128, 128, 235 ),PackRGBA( 76, 76, 76, 235 ),  PackRGBA( 92, 92, 92, 235 ),   PackRGBA( 40, 40, 40, 255 ), 4 },
	{ "frame",  PackRGBA( 26, 26, 26, 235 ),   PackRGBA( 20, 20, 20, 235 ),  PackRGBA( 26, 26, 26, 235 ),   PackRGBA( 122, 122, 122, 255 ), 9 },
	{ "tile",   PackRGBA( 34, 38, 42, 225 ),   PackRGBA( 66, 74, 80, 225 ),  PackRGBA( 100, 110, 118, 225 ),PackRGBA( 118, 122, 126, 255 ), 0 },
	{ "tileon", PackRGBA( 78, 88, 96, 240 ),   PackRGBA( 116, 130, 140, 240 ),PackRGBA( 150, 166, 176, 240 ),PackRGBA( 235, 240, 245, 255 ), 0 },
	{ "slot",   PackRGBA( 150, 146, 138, 120 ),PackRGBA( 118, 114, 108, 120 ),PackRGBA( 132, 128, 120, 120 ),PackRGBA( 160, 156, 148, 140 ), 7 },
	{ "grey",   PackRGBA( 126, 126, 126, 230 ),PackRGBA( 78, 78, 78, 230 ),  PackRGBA( 98, 98, 98, 230 ),   PackRGBA( 50, 50, 50, 255 ), 2 },
	{ "red",    PackRGBA( 206, 44, 34, 235 ),  PackRGBA( 142, 20, 14, 235 ), PackRGBA( 170, 30, 22, 235 ),  PackRGBA( 70, 8, 6, 255 ), 3 },
	{ "blue",   PackRGBA( 48, 62, 206, 235 ),  PackRGBA( 20, 28, 140, 235 ), PackRGBA( 30, 40, 168, 235 ),  PackRGBA( 8, 12, 66, 255 ), 3 },
	{ "panel",  PackRGBA( 0, 0, 0, 168 ),      PackRGBA( 0, 0, 0, 168 ),     PackRGBA( 0, 0, 0, 168 ),      PackRGBA( 0, 0, 0, 168 ), 22 },
};

// how much of the pixel is inside a w x h box with round corners (0..1)
static float BM_Inside( float px, float py, float w, float h, float r )
{
	if( w <= 0 || h <= 0 ) return 0.0f;
	const float cx = fabsf( px - w * 0.5f ) - ( w * 0.5f - r );
	const float cy = fabsf( py - h * 0.5f ) - ( h * 0.5f - r );
	const float ox = Q_max( cx, 0.0f ), oy = Q_max( cy, 0.0f );
	const float d = sqrtf( ox * ox + oy * oy ) + Q_min( Q_max( cx, cy ), 0.0f ) - r;
	return bound( 0.0f, 0.5f - d, 1.0f );
}

static HIMAGE BM_MakeBox( const bmBox_t &b, int w, int h )
{
	char name[64];
	snprintf( name, sizeof( name ), "#buymenu_%s_%dx%d.tga", b.name, w, h );

	const int size = BM_PicSize( w, h );
	unsigned char *buf = new unsigned char[size];
	unsigned char *px = BM_PicPixels( buf, w, h );

	const float r = b.radius * uiStatic.scaleY;
	const float t = Q_max( 1.0f, uiStatic.scaleY );
	int c[4][4];
	UnpackRGBA( c[0][0], c[0][1], c[0][2], c[0][3], b.top );
	UnpackRGBA( c[1][0], c[1][1], c[1][2], c[1][3], b.mid );
	UnpackRGBA( c[2][0], c[2][1], c[2][2], c[2][3], b.bottom );
	UnpackRGBA( c[3][0], c[3][1], c[3][2], c[3][3], b.border );

	for( int y = 0; y < h; y++ )
	{
		const float f = ( y + 0.5f ) / h;
		float col[4];
		for( int i = 0; i < 4; i++ )
			col[i] = f < 0.5f ? c[0][i] + ( c[1][i] - c[0][i] ) * f * 2.0f : c[1][i] + ( c[2][i] - c[1][i] ) * ( f - 0.5f ) * 2.0f;

		for( int x = 0; x < w; x++, px += 4 )
		{
			const float out = BM_Inside( x + 0.5f, y + 0.5f, w, h, r );
			const float in = BM_Inside( x + 0.5f - t, y + 0.5f - t, w - t * 2, h - t * 2, Q_max( r - t, 0.0f ));
			px[0] = (unsigned char)( c[3][2] + ( col[2] - c[3][2] ) * in );
			px[1] = (unsigned char)( c[3][1] + ( col[1] - c[3][1] ) * in );
			px[2] = (unsigned char)( c[3][0] + ( col[0] - c[3][0] ) * in );
			px[3] = (unsigned char)(( c[3][3] + ( col[3] - c[3][3] ) * in ) * out );
		}
	}

	HIMAGE img = EngFuncs::PIC_Load( name, buf, size, 0 );
	delete[] buf;
	return img;
}

// ---------------------------------------------------------------------------
// window
// ---------------------------------------------------------------------------
class CClientBuyMenu : public CClientWindow
{
public:
	typedef CClientWindow BaseClass;
	CClientBuyMenu() : BaseClass( "CClientBuyMenu" )
	{
		m_iTeam = 1;
		m_iCat = BM_RIFLES;
		m_iFilter = BM_BOTH;
		m_iNumShown = 0;
		m_iPressed = BMH_NONE;
		m_iFlash = BMH_NONE;
		m_flFlashEnd = 0;
		m_iBuiltW = m_iBuiltH = 0;
		m_fText = m_fSmall = m_fTiny = m_fBig = 0;
		memset( m_hBox, 0, sizeof( m_hBox ));
		for( int i = 0; i < BM_SLOTS; i++ ) m_iSlot[i] = -1;
	}

	void _Init() override {}
	void VidInit() override;
	void Reload() override;
	void Draw() override;
	bool KeyDown( int key ) override;
	bool KeyUp( int key ) override;

	void Open( int team, int cat )
	{
		m_iTeam = team;
		if( cat >= 0 )
			m_iCat = cat;
		Show();
	}

private:
	int m_iTeam;       // 1 T, 2 CT
	int m_iCat;
	int m_iFilter;     // BM_BOTH, BM_T, BM_CT
	int m_iShown[BM_NUM_BASE + BM_MAX_PLUGINS];
	int m_iNumShown;
	bmScroll_t m_scroll; // more guns than tiles
	int m_iSlot[BM_SLOTS]; // primary, pistol, item (index in s_bmWeapons or -1)
	int m_iPressed;    // BMH_*, the finger went down here
	int m_iFlash;      // BMH_*, lit for a moment after a purchase
	float m_flFlashEnd;

	int m_iBuiltW, m_iBuiltH; // screen size of the boxes
	HIMAGE m_hBox[BMB_COUNT];
	HFont m_fText, m_fSmall, m_fTiny, m_fBig;

	// layout in screen pixels
	bmRect_t rPanel, rFrame, rCat[BM_NUM_CATS], rPrim, rSec, rExit, rTeamT, rTeamCT, rLine;
	bmRect_t rTile[BM_TILES], rSlot[BM_SLOTS], rBuy, rClear, rAuto, rRebuy, rFill, rStyle;

	static float Now( void ) { return gpGlobals->time; }

	bool CanUse( int w ) const { return !s_bmWeapons[w].teamOnly || s_bmWeapons[w].team == m_iTeam; }

	static int SlotOf( int w )
	{
		const int cat = s_bmWeapons[w].cat;
		return cat == BM_PISTOLS ? 1 : cat == BM_EQUIPMENT ? 2 : 0;
	}

	void Layout( void );
	void FillTiles( void );
	int TileStep( void ) const { return rTile[BM_COLS].y - rTile[0].y; }
	bmRect_t TileRect( int i ) const;
	void DrawArrow( int y, bool down );
	void LoadSet( void );
	void SaveSet( void );
	void BuyWeapon( int w );
	void Command( const char *cmd );
	int HitTest( void ) const;
	void Press( int hit );

	void DrawBox( int box, const bmRect_t &r );
	void DrawButton( int box, const bmRect_t &r, const char *text, int hit );
	void DrawListButton( int box, const bmRect_t &r, int number, const char *text, int hit );
	void DrawTile( int i );
	void Text( const bmRect_t &r, const char *text, unsigned int color, unsigned int justify );
};

void CClientBuyMenu::Layout( void )
{
	const float s = uiStatic.scaleY;
	const float W = ScreenWidth / s;               // 1024 (4:3) .. 1700 (long phones), height is 768
	const float H = ScreenHeight / s;
	const float oy = Q_max( 0.0f, ( H - 768.0f ) * 0.5f ); // screens higher than 4:3
	#define BM_R( X, Y, WW, HH ) { (int)(( X ) * s ), (int)(( oy + ( Y )) * s ), (int)(( WW ) * s ), (int)(( HH ) * s ) }

	const float px = 38, pw = W - px * 2;
	const bmRect_t panel = BM_R( px, 18, pw, 732 );
	rPanel = panel;

	// left column
	const float lx = px + pw * 0.022f, lw = bound( 236.0f, pw * 0.225f, 356.0f );
	const bmRect_t team1 = BM_R( lx + 4, 98, lw * 0.5f - 12, 48 ), team2 = BM_R( lx + lw * 0.5f + 8, 98, lw * 0.5f - 12, 48 );
	rTeamT = team1;
	rTeamCT = team2;
	const bmRect_t frame = BM_R( lx, 160, lw, 478 );
	rFrame = frame;
	float y = 169;
	for( int i = 0; i < BM_NUM_CATS; i++, y += 50 )
	{
		const bmRect_t r = BM_R( lx + 9, y, lw - 18, 48 );
		rCat[i] = r;
	}
	y += 10;
	const bmRect_t p = BM_R( lx + 9, y, lw - 18, 48 ), q = BM_R( lx + 9, y + 50, lw - 18, 48 );
	rPrim = p;
	rSec = q;
	const bmRect_t e = BM_R( lx + 9, 660, lw - 18, 50 );
	rExit = e;

	const float dx = lx + lw + 13;
	const bmRect_t line = BM_R( dx, 98, 4, 612 );
	rLine = line;

	// tiles
	const float gx = dx + 16, gw = px + pw - pw * 0.012f - gx, step = gw / BM_COLS;
	for( int i = 0; i < BM_TILES; i++ )
	{
		const bmRect_t r = BM_R( gx + ( i % BM_COLS ) * step, 98 + ( i / BM_COLS ) * 124, step - 4, 121 );
		rTile[i] = r;
	}
	const bmRect_t &last = rTile[BM_TILES - 1];
	const bmRect_t view = { rTile[0].x, rTile[0].y, last.x + last.w - rTile[0].x, last.y + last.h - rTile[0].y };
	m_scroll.view = view;

	// bottom row
	for( int i = 0; i < BM_SLOTS; i++ )
	{
		const bmRect_t r = BM_R( gx + i * step, 610, step - 4, 100 );
		rSlot[i] = r;
	}
	const float bx = gx + BM_SLOTS * step + 6, bw = step - 10;
	const bmRect_t b1 = BM_R( bx, 610, bw, 47 ), b2 = BM_R( bx, 663, bw, 47 );
	const bmRect_t b3 = BM_R( bx + step, 610, bw, 47 ), b4 = BM_R( bx + step, 663, bw, 47 );
	rBuy = b1;
	rClear = b2;
	rAuto = b3;
	rRebuy = b4;
	const bmRect_t fill = BM_R( gx, 40, step * 2, 40 );
	rFill = fill;
	const bmRect_t style = BM_R( gx + step * 2 + 4, 38, step - 12, 44 );
	rStyle = style;
	#undef BM_R
}

void CClientBuyMenu::VidInit()
{
	BaseClass::VidInit();

	// the whole screen, so every touch comes here
	m_scPos = Point( 0, 0 );
	m_scSize = Size( ScreenWidth, ScreenHeight );
	Layout();
	// FiraSans like the team menu: the tahoma.ttf of the engine has no Vietnamese letters
	const char *face = "Trebuchet MS";
	m_fText = CFontBuilder( face, (int)( 25 * uiStatic.scaleY ), 400 ).Create();
	m_fSmall = CFontBuilder( face, (int)( 20 * uiStatic.scaleY ), 400 ).Create();
	m_fTiny = CFontBuilder( face, (int)( 16 * uiStatic.scaleY ), 400 ).Create();
	m_fBig = CFontBuilder( face, (int)( 32 * uiStatic.scaleY ), 400 ).Create();

	if( m_iBuiltW != ScreenWidth || m_iBuiltH != ScreenHeight )
	{
		const bmRect_t key = { 0, 0, (int)( 36 * uiStatic.scaleY ), (int)( 36 * uiStatic.scaleY ) };
		const bmRect_t *size[BMB_COUNT] = { &rCat[0], &rCat[0], &rPrim, &rExit, &key, &rFrame, &rTile[0], &rTile[0], &rSlot[0], &rBuy, &rTeamT, &rTeamT, &rPanel };
		for( int i = 0; i < BMB_COUNT; i++ )
		{
			int w = size[i]->w, h = size[i]->h;
			if( i == BMB_PANEL || i == BMB_FRAME ) { w = h = (int)( s_bmBoxes[i].radius * uiStatic.scaleY ) * 2 + 4; } // corners only
			m_hBox[i] = BM_MakeBox( s_bmBoxes[i], Q_max( w, 4 ), Q_max( h, 4 ));
		}
		m_iBuiltW = ScreenWidth;
		m_iBuiltH = ScreenHeight;
	}
}

void CClientBuyMenu::Reload()
{
	m_iPressed = m_iFlash = BMH_NONE;
	m_iFilter = BM_BOTH;
	BM_ForgetPictures();
	LoadSet();
	FillTiles();
}

void CClientBuyMenu::FillTiles( void )
{
	m_iNumShown = 0;
	for( int w = 0; w < g_bmNumWeapons; w++ )
	{
		const bmWeapon_t &wp = s_bmWeapons[w];
		if( wp.cat != m_iCat || !CanUse( w ))
			continue;
		if( m_iFilter != BM_BOTH && wp.team != BM_BOTH && wp.team != m_iFilter )
			continue;
		m_iShown[m_iNumShown++] = w;
	}

	// more than BM_ROWS rows: the tiles are scrolled
	m_iFlash = BMH_NONE;
	m_scroll.Reset();
	m_scroll.total = ( m_iNumShown + BM_COLS - 1 ) / BM_COLS * TileStep() - ( TileStep() - rTile[0].h );
}

bmRect_t CClientBuyMenu::TileRect( int i ) const
{
	bmRect_t r = rTile[i % BM_COLS];
	r.y += i / BM_COLS * TileStep() - m_scroll.Pos();
	return r;
}

// name of a gun in ui_buy_set: the buy command, "+Red_Dragon_Cannon" for a gun of a plugin
static const char *BM_SetName( int w, char *out, size_t size )
{
	if( w < 0 ) Q_strncpy( out, "-", size );
	else if( w < BM_NUM_BASE ) Q_strncpy( out, s_bmWeapons[w].command, size );
	else
	{
		snprintf( out, size, "+%s", s_bmWeapons[w].name );
		for( char *p = out; *p; p++ )
			if( *p == ' ' ) *p = '_';
	}
	return out;
}

// cvar ui_buy_set "ak47 deagle hegren": the three slots at the bottom ("-" = empty)
void CClientBuyMenu::LoadSet( void )
{
	for( int i = 0; i < BM_SLOTS; i++ ) m_iSlot[i] = -1;

	const char *set = EngFuncs::GetCvarString( "ui_buy_set" );
	if( !set )
		return;

	char cmd[BM_SLOTS][40] = { "", "", "" }, name[40];
	sscanf( set, "%39s %39s %39s", cmd[0], cmd[1], cmd[2] );
	for( int w = 0; w < g_bmNumWeapons; w++ )
	{
		const int s = SlotOf( w );
		if( !strcmp( cmd[s], BM_SetName( w, name, sizeof( name ))))
			m_iSlot[s] = w;
	}
}

void CClientBuyMenu::SaveSet( void )
{
	char set[128], name[BM_SLOTS][40];
	snprintf( set, sizeof( set ), "%s %s %s",
		BM_SetName( m_iSlot[0], name[0], sizeof( name[0] )),
		BM_SetName( m_iSlot[1], name[1], sizeof( name[1] )),
		BM_SetName( m_iSlot[2], name[2], sizeof( name[2] )));
	EngFuncs::CvarSetString( "ui_buy_set", set );
}

void CClientBuyMenu::Command( const char *cmd )
{
	EngFuncs::PlayLocalSound( uiStatic.sounds[SND_LAUNCH] );
	EngFuncs::ClientCmd( false, cmd );
}

void CClientBuyMenu::BuyWeapon( int w )
{
	if( w < 0 || !CanUse( w ))
		return;

	BM_SendBuy( w );
}

int CClientBuyMenu::HitTest( void ) const
{
	for( int i = 0; i < m_iNumShown && BM_In( m_scroll.view ); i++ )
		if( BM_In( TileRect( i ))) return BMH_TILE + i;
	for( int i = 0; i < BM_NUM_CATS; i++ )
		if( BM_In( rCat[i] )) return BMH_CAT + i;
	for( int i = 0; i < BM_SLOTS; i++ )
		if( m_iSlot[i] >= 0 && BM_In( rSlot[i] )) return BMH_SLOT + i;
	if( BM_In( rPrim )) return BMH_PRIMAMMO;
	if( BM_In( rSec )) return BMH_SECAMMO;
	if( BM_In( rExit )) return BMH_EXIT;
	if( BM_In( rTeamT )) return BMH_TEAM_T;
	if( BM_In( rTeamCT )) return BMH_TEAM_CT;
	if( BM_In( rBuy )) return BMH_BUYSET;
	if( BM_In( rClear )) return BMH_CLEAR;
	if( BM_In( rAuto )) return BMH_AUTOBUY;
	if( BM_In( rRebuy )) return BMH_REBUY;
	if( BM_In( rFill )) return BMH_AUTOFILL;
	if( BM_In( rStyle )) return BMH_STYLE;
	return BMH_NONE;
}

void CClientBuyMenu::Press( int hit )
{
	if( hit >= BMH_CAT && hit < BMH_CAT + BM_NUM_CATS )
	{
		m_iCat = hit - BMH_CAT;
		FillTiles();
		EngFuncs::PlayLocalSound( uiStatic.sounds[SND_GLOW] );
		return;
	}

	if( hit >= BMH_TILE && hit < BMH_TILE + m_iNumShown )
	{
		const int w = m_iShown[hit - BMH_TILE];
		// a purchase without enough money is still sent: the server knows the real money
		if( s_bmWeapons[w].price <= BM_Money( ))
		{
			m_iSlot[SlotOf( w )] = w;
			SaveSet();
			m_iFlash = hit;
			m_flFlashEnd = Now() + 0.35f;
		}
		EngFuncs::PlayLocalSound( uiStatic.sounds[SND_LAUNCH] );
		BuyWeapon( w );
		return;
	}

	if( hit >= BMH_SLOT && hit < BMH_SLOT + BM_SLOTS )
	{
		EngFuncs::PlayLocalSound( uiStatic.sounds[SND_LAUNCH] );
		BuyWeapon( m_iSlot[hit - BMH_SLOT] );
		m_iFlash = hit;
		m_flFlashEnd = Now() + 0.35f;
		return;
	}

	switch( hit )
	{
	case BMH_TEAM_T:
	case BMH_TEAM_CT:
	{
		const int team = hit == BMH_TEAM_T ? BM_T : BM_CT;
		m_iFilter = m_iFilter == team ? BM_BOTH : team;
		FillTiles();
		EngFuncs::PlayLocalSound( uiStatic.sounds[SND_GLOW] );
		break;
	}
	case BMH_PRIMAMMO: Command( "primammo" ); break;
	case BMH_SECAMMO: Command( "secammo" ); break;
	case BMH_AUTOBUY: Command( "autobuy" ); break;
	case BMH_REBUY: Command( "rebuy" ); break;
	case BMH_AUTOFILL:
		EngFuncs::CvarSetValue( "ui_cs_autofill", EngFuncs::GetCvarFloat( "ui_cs_autofill" ) ? 0.0f : 1.0f );
		EngFuncs::PlayLocalSound( uiStatic.sounds[SND_GLOW] );
		break;
	case BMH_STYLE:
		EngFuncs::PlayLocalSound( uiStatic.sounds[SND_LAUNCH] );
		Hide();
		BM_SwitchStyle( m_iTeam );
		break;
	case BMH_BUYSET:
		EngFuncs::PlayLocalSound( uiStatic.sounds[SND_LAUNCH] );
		for( int i = 0; i < BM_SLOTS; i++ )
			BuyWeapon( m_iSlot[i] );
		break;
	case BMH_CLEAR:
		for( int i = 0; i < BM_SLOTS; i++ ) m_iSlot[i] = -1;
		SaveSet();
		EngFuncs::PlayLocalSound( uiStatic.sounds[SND_OUT] );
		break;
	case BMH_EXIT:
		EngFuncs::PlayLocalSound( uiStatic.sounds[SND_OUT] );
		UI_CloseClientMenu();
		break;
	}
}

bool CClientBuyMenu::KeyDown( int key )
{
	if( eTransitionType == ANIM_CLOSING )
		return false;

	if( key == K_MOUSE1 )
	{
		m_iPressed = HitTest();
		m_scroll.Down( Now( ));
		return true;
	}

	if( key >= '1' && key < '1' + BM_NUM_CATS ) Press( BMH_CAT + key - '1' );
	else if( key == '8' ) Press( BMH_PRIMAMMO );
	else if( key == '9' ) Press( BMH_SECAMMO );
	else if( key == '0' || UI::Key::IsEscape( key )) Press( BMH_EXIT );
	else if( key == K_MWHEELUP || key == K_UPARROW ) m_scroll.Step( -TileStep( ));
	else if( key == K_MWHEELDOWN || key == K_DOWNARROW ) m_scroll.Step( TileStep( ));
	else if( key == 'a' || key == 'A' ) Press( BMH_AUTOBUY );
	else if( key == 'r' || key == 'R' ) Press( BMH_REBUY );
	else return BaseClass::KeyDown( key );
	return true;
}

bool CClientBuyMenu::KeyUp( int key )
{
	if( key == K_MOUSE1 )
	{
		if( m_scroll.Frame( Now(), (int)( 14 * uiStatic.scaleY )))
			m_iPressed = BMH_NONE; // the tiles were dragged
		m_scroll.Up();
		const int hit = m_iPressed;
		m_iPressed = BMH_NONE;
		// the finger must go up on the same button
		if( hit != BMH_NONE && hit == HitTest( ))
			Press( hit );
		return true;
	}
	return BaseClass::KeyUp( key );
}

// ---------------------------------------------------------------------------
// drawing
// ---------------------------------------------------------------------------
void CClientBuyMenu::DrawBox( int box, const bmRect_t &r )
{
	HIMAGE img = m_hBox[box];
	if( !img )
	{
		UI_FillRect( r.x, r.y, r.w, r.h, s_bmBoxes[box].mid );
		return;
	}

	EngFuncs::PIC_Set( img, 255, 255, 255, 255 );
	if( box != BMB_PANEL && box != BMB_FRAME )
	{
		EngFuncs::PIC_DrawTrans( r.x, r.y, r.w, r.h );
		return;
	}

	// big boxes: 4 corners, 4 sides and the middle of a small picture
	const int n = EngFuncs::PIC_Width( img ), c = n / 2 - 1;
	const int sx[4] = { 0, c, n - c, n }, dx[4] = { r.x, r.x + c, r.x + r.w - c, r.x + r.w };
	const int dy[4] = { r.y, r.y + c, r.y + r.h - c, r.y + r.h };
	for( int j = 0; j < 3; j++ )
	{
		for( int i = 0; i < 3; i++ )
		{
			wrect_t part;
			part.left = sx[i]; part.right = sx[i + 1];
			part.top = sx[j]; part.bottom = sx[j + 1];
			EngFuncs::PIC_DrawTrans( dx[i], dy[j], dx[i + 1] - dx[i], dy[j + 1] - dy[j], &part );
		}
	}
}

// one line, a smaller font when it is too long
void CClientBuyMenu::Text( const bmRect_t &r, const char *text, unsigned int color, unsigned int justify )
{
	HFont f = m_fText;
	if( PC_TextW( f, text ) > r.w ) f = m_fSmall;
	if( PC_TextW( f, text ) > r.w ) f = m_fTiny;
	PC_Text( f, r.x, r.y, r.w, r.h, text, color, justify, true );
}

void CClientBuyMenu::DrawButton( int box, const bmRect_t &r, const char *text, int hit )
{
	DrawBox( box, r );
	if( m_iPressed == hit )
		UI_FillRect( r.x, r.y, r.w, r.h, PackRGBA( 255, 255, 255, 50 ));
	Text( r, text, PackRGBA( 240, 240, 240, 255 ), QM_CENTER );
}

void CClientBuyMenu::DrawListButton( int box, const bmRect_t &r, int number, const char *text, int hit )
{
	DrawBox( box, r );
	if( m_iPressed == hit )
		UI_FillRect( r.x, r.y, r.w, r.h, PackRGBA( 255, 255, 255, 50 ));

	const int k = (int)( 36 * uiStatic.scaleY ), gap = ( r.h - k ) / 2;
	const bmRect_t key = { r.x + gap, r.y + gap, k, k };
	DrawBox( BMB_KEY, key );
	char num[4];
	snprintf( num, sizeof( num ), "%d", number );
	PC_Text( m_fSmall, key.x, key.y, key.w, key.h, num, PackRGBA( 235, 235, 235, 255 ), QM_CENTER );

	const bmRect_t t = { key.x + k + gap * 2, r.y, r.w - k - gap * 5, r.h };
	Text( t, text, PackRGBA( 245, 245, 245, 255 ), QM_LEFT );
}

void CClientBuyMenu::DrawTile( int i )
{
	const float s = uiStatic.scaleY;
	const bmRect_t r = TileRect( i ), &view = m_scroll.view;
	const int foot = (int)( 32 * s ), b = Q_max( 1, (int)( 3 * s ));

	if( i >= m_iNumShown )
	{
		DrawBox( BMB_TILE, r );
		BM_FillClipped( { r.x + b, r.y + r.h - foot, r.w - b * 2, foot - b }, PackRGBA( 24, 24, 24, 220 ), view );
		return;
	}

	const int w = m_iShown[i];
	const bmWeapon_t &wp = s_bmWeapons[w];
	const bool poor = wp.price > BM_Money();
	const bool lit = m_iPressed == BMH_TILE + i || ( m_iFlash == BMH_TILE + i && Now() < m_flFlashEnd );
	DrawBox( lit ? BMB_TILE_ON : BMB_TILE, r );
	BM_FillClipped( { r.x + b, r.y + r.h - foot, r.w - b * 2, foot - b }, PackRGBA( 24, 24, 24, 220 ), view );

	if( wp.team != BM_BOTH )
		BM_FillClipped( { r.x + b, r.y + r.h - foot - b, r.w - b * 2, b }, wp.team == BM_T ? PackRGBA( 240, 100, 40, 255 ) : PackRGBA( 70, 140, 255, 255 ), view );

	const int in = (int)( 12 * s );
	const bmRect_t pic = { r.x + in, r.y + b * 2, r.w - in * 2, r.h - foot - b * 4 };
	BM_DrawPicture( w, pic, PackRGBA( 255, 255, 255, poor ? 90 : 255 ), false );

	char price[16];
	snprintf( price, sizeof( price ), "$%d", wp.price );
	const int pad = (int)( 8 * s ), pw = PC_TextW( m_fSmall, price );
	const int ty = r.y + r.h - foot, th = foot - b;
	PC_Text( m_fSmall, r.x + r.w - pad - pw, ty, pw, th, price, poor ? PackRGBA( 255, 96, 76, 255 ) : PackRGBA( 140, 240, 120, 255 ), QM_LEFT );

	// long names: smaller, then cut before the price
	const char *name = L( wp.name );
	const int room = r.w - pad * 3 - pw;
	const HFont nameFont = PC_TextW( m_fSmall, name ) > room ? m_fTiny : m_fSmall;
	UI_DrawString( nameFont, r.x + pad, ty, room, th, name, poor ? PackRGBA( 150, 150, 150, 255 ) : PackRGBA( 240, 240, 240, 255 ),
		PC_FontH( nameFont ), QM_LEFT, ETF_NO_WRAP | ETF_FORCECOL );
}

// small triangle in the middle above / below the tiles: there are more
void CClientBuyMenu::DrawArrow( int y, bool down )
{
	const int h = Q_max( 4, (int)( 11 * uiStatic.scaleY )), x = m_scroll.view.x + m_scroll.view.w / 2;
	for( int i = 0; i < h; i++ )
	{
		const int half = ( down ? h - i : i + 1 ) * 3 / 2;
		UI_FillRect( x - half, y + i, half * 2, 1, PackRGBA( 240, 240, 240, 255 ));
	}
}

void CClientBuyMenu::Draw()
{
	if( m_scroll.Frame( Now(), (int)( 14 * uiStatic.scaleY )))
		m_iPressed = BMH_NONE; // a drag buys nothing

	const float s = uiStatic.scaleY;
	const unsigned int white = PackRGBA( 245, 245, 245, 255 );
	char text[96];

	DrawBox( BMB_PANEL, rPanel );

	// title and money
	const int ty = rPanel.y + (int)( 14 * s ), th = rTeamT.y - rPanel.y - (int)( 24 * s );
	PC_Text( m_fBig, rTeamT.x, ty, rPanel.w / 2, th, "Buy menu", white, QM_LEFT, true );
	snprintf( text, sizeof( text ), "$ %d", BM_Money( ));
	const int right = rTile[BM_COLS - 1].x + rTile[BM_COLS - 1].w;
	PC_Text( m_fBig, right - rTile[0].w * 2, ty, rTile[0].w * 2, th, text, PackRGBA( 140, 240, 120, 255 ), QM_RIGHT, true );

	// check box: ammo together with the gun
	const int box = (int)( 26 * s );
	const int by = rFill.y + ( rFill.h - box ) / 2;
	UI_FillRect( rFill.x, by, box, box, PackRGBA( 20, 20, 20, 220 ));
	UI_DrawRectangleExt( rFill.x, by, box, box, PackRGBA( 170, 170, 170, 255 ), Q_max( 1, (int)( 2 * s )));
	if( EngFuncs::GetCvarFloat( "ui_cs_autofill" ))
		UI_FillRect( rFill.x + box / 4, by + box / 4, box - box / 4 * 2, box - box / 4 * 2, PackRGBA( 140, 240, 120, 255 ));
	const bmRect_t fillText = { rFill.x + box + (int)( 12 * s ), rFill.y, rFill.w - box - (int)( 12 * s ), rFill.h };
	Text( fillText, "Auto buy ammo", white, QM_LEFT );

	DrawButton( BMB_GREY, rStyle, "Other style", BMH_STYLE );

	// left column
	DrawButton( BMB_RED, rTeamT, "TR", BMH_TEAM_T );
	DrawButton( BMB_BLUE, rTeamCT, "CT", BMH_TEAM_CT );
	if( m_iFilter != BM_BOTH )
	{
		const bmRect_t &on = m_iFilter == BM_T ? rTeamT : rTeamCT, &off = m_iFilter == BM_T ? rTeamCT : rTeamT;
		UI_FillRect( off.x, off.y, off.w, off.h, PackRGBA( 0, 0, 0, 150 ));
		UI_DrawRectangleExt( on.x, on.y, on.w, on.h, white, Q_max( 1, (int)( 2 * s )));
	}

	DrawBox( BMB_FRAME, rFrame );
	static const char *catNames[BM_NUM_CATS][2] = { { "Cstrike_Pistols", "Pistols" }, { "Cstrike_Shotguns", "Shotguns" },
		{ "Cstrike_SubMachineGuns", "SMG" }, { "Cstrike_Rifles", "Rifles" }, { "", "Snipers" },
		{ "Cstrike_MachineGuns", "Machine Guns" }, { "Cstrike_Equipment", "Equipment" } };
	for( int i = 0; i < BM_NUM_CATS; i++ )
		DrawListButton( i == m_iCat ? BMB_BUTTON_ON : BMB_BUTTON, rCat[i], i + 1,
			BM_Localized( catNames[i][0], catNames[i][1], text, sizeof( text )), BMH_CAT + i );
	DrawListButton( BMB_AMMO, rPrim, 8, BM_Localized( "Cstrike_Prim_Ammo", "Primary ammo", text, sizeof( text )), BMH_PRIMAMMO );
	DrawListButton( BMB_AMMO, rSec, 9, BM_Localized( "Cstrike_Sec_Ammo", "Secondary ammo", text, sizeof( text )), BMH_SECAMMO );
	DrawListButton( BMB_EXIT, rExit, 0, "Exit menu", BMH_EXIT );
	UI_FillRect( rLine.x, rLine.y, rLine.w, rLine.h, PackRGBA( 170, 170, 170, 200 ));

	const bmRect_t &view = m_scroll.view;
	const int places = Q_max( BM_TILES, ( m_iNumShown + BM_COLS - 1 ) / BM_COLS * BM_COLS );
	EngFuncs::PIC_EnableScissor( view.x, view.y, view.w, view.h );
	for( int i = 0; i < places; i++ )
	{
		const bmRect_t r = TileRect( i );
		if( r.y < view.y + view.h && r.y + r.h > view.y )
			DrawTile( i );
	}
	EngFuncs::PIC_DisableScissor();
	m_scroll.DrawBar( { view.x + view.w + (int)( 4 * s ), view.y, Q_max( 3, (int)( 9 * s )), view.h }, PackRGBA( 0, 0, 0, 150 ), PackRGBA( 200, 200, 200, 240 ));
	if( m_scroll.Pos() > 0 ) DrawArrow( view.y - (int)( 15 * s ), false );
	if( m_scroll.Pos() < m_scroll.Most( )) DrawArrow( view.y + view.h + (int)( 4 * s ), true );

	// what was bought last
	for( int i = 0; i < BM_SLOTS; i++ )
	{
		const bmRect_t &r = rSlot[i];
		DrawBox( BMB_SLOT, r );
		if( m_iPressed == BMH_SLOT + i || ( m_iFlash == BMH_SLOT + i && Now() < m_flFlashEnd ))
			UI_FillRect( r.x, r.y, r.w, r.h, PackRGBA( 255, 255, 255, 60 ));
		if( m_iSlot[i] < 0 )
			continue;
		const int in = (int)( 12 * s );
		const bmRect_t pic = { r.x + in, r.y + in, r.w - in * 2, r.h - in * 2 };
		const bool poor = !CanUse( m_iSlot[i] ) || s_bmWeapons[m_iSlot[i]].price > BM_Money();
		BM_DrawPicture( m_iSlot[i], pic, PackRGBA( 255, 255, 255, poor ? 90 : 255 ), false );
	}
	DrawButton( BMB_GREY, rBuy, "Buy", BMH_BUYSET );
	DrawButton( BMB_GREY, rClear, "Clear", BMH_CLEAR );
	DrawButton( BMB_GREY, rAuto, BM_Localized( "Cstrike_BuyMenuAutobuy", "Auto-buy", text, sizeof( text )), BMH_AUTOBUY );
	DrawButton( BMB_GREY, rRebuy, BM_Localized( "Cstrike_BuyMenuRebuy", "Re-buy", text, sizeof( text )), BMH_REBUY );
}

// made the first time it is opened (like the old menus), not when the library is loaded
void BM_OpenCSO( int team, int cat )
{
	static CClientBuyMenu menu;
	BM_LoadPlugins();
	menu.Open( team, cat );
}

// the cvars are registered in UI_Init (patch_mainui.py), so that config.cfg can set them
static void BM_Open( int param2, int cat )
{
	const int team = param2 == 2 ? 2 : 1; // TEAM_CT = 2, everything else: T
	if( EngFuncs::GetCvarFloat( "ui_buy_style" ) == 0.0f )
		BM_OpenCSO( team, cat );
	else BM_OpenWheel( team, cat );
}

// the old window is already hidden: hiding gives the touches back to the game, so take them again
void BM_SwitchStyle( int team )
{
	const bool wheel = EngFuncs::GetCvarFloat( "ui_buy_style" ) == 0.0f;
	EngFuncs::CvarSetValue( "ui_buy_style", wheel ? 1.0f : 0.0f );
	if( wheel ) BM_OpenWheel( team, -1 );
	else BM_OpenCSO( team, -1 );
	EngFuncs::ClientCmd( false, "touch_setclientonly 1" );
}

void UI_BuyMenu_Show( int param1, int param2 ) { BM_Open( param2, -1 ); }
void UI_BuyMenu_Pistol_Show( int param1, int param2 ) { BM_Open( param2, BM_PISTOLS ); }
void UI_BuyMenu_Shotgun_Show( int param1, int param2 ) { BM_Open( param2, BM_SHOTGUNS ); }
void UI_BuyMenu_Submachine_Show( int param1, int param2 ) { BM_Open( param2, BM_SMG ); }
void UI_BuyMenu_Rifle_Show( int param1, int param2 ) { BM_Open( param2, BM_RIFLES ); }
void UI_BuyMenu_Machinegun_Show( int param1, int param2 ) { BM_Open( param2, BM_MG ); }
void UI_BuyMenu_Item_Show( int param1, int param2 ) { BM_Open( param2, BM_EQUIPMENT ); }
