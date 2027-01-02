/*
BuyMenuWheel.cpp - [buyteams] buy menu like Counter-Strike: Global Offensive, the guns of BOTH teams

Left:   a wheel with 6 parts, clockwise from the top: 1 Rifles and snipers, 2 SMG, 3 Shotguns,
        4 Machine guns, 5 Pistols, 6 Equipment
Middle: "Select weapon", or "Back" when a part is chosen
Right:  what the player carries, or the guns of the chosen part. One press on a row buys,
        the window stays open. Orange / blue mark = gun of T / CT, red price = no money
Below:  Auto buy, Re-buy, Close. Under the list: ammo
Keys:   1-6 = part, then 1-9 = row, 0 / Esc = back / close

Money: cvar cscl_currentmoney. Carried things: _buy_inv "<weapon bits> <armor> <items>".
Time left: _buy_left, seconds, sent by the server (regamedll_patch/patch_buyteams.py) when
the menu opens, -1 = unknown or no limit (all three are cvars of the client, hud.cpp).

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

// ---------------------------------------------------------------------------
// layout: made for a screen of 1080 lines, X from the middle of the wheel
// ---------------------------------------------------------------------------
#define WH_PANEL_R   439.0f  // the round left side of the panel
#define WH_RIM       13.0f
#define WH_RING_OUT  378.0f
#define WH_RING_IN   361.0f
#define WH_FILL_OUT  352.0f
#define WH_FILL_IN   134.0f
#define WH_SMALL_OUT 109.0f
#define WH_SMALL_IN  93.0f
#define WH_MIDDLE    89.0f
#define WH_GAP       11.0f   // half of the space between two parts
#define WH_LIST_X    400.0f
#define WH_LIST_W    608.0f
#define WH_RIGHT     1020.0f
#define WH_PARTS     6
#define WH_SLICE     1.0471976f // 2 pi / WH_PARTS, the middle of part 0 is at the top
#define WH_MAX_ROWS  ( BM_NUM_BASE + BM_MAX_PLUGINS )
#define WH_FIT_ROWS  10 // more rows than this in one part: the list is scrolled

static const unsigned int WH_BLUE  = PackRGBA( 150, 172, 192, 235 );
static const unsigned int WH_LIGHT = PackRGBA( 214, 230, 244, 255 );
static const unsigned int WH_ORANGE = PackRGBA( 255, 206, 166, 255 );
static const unsigned int WH_RED   = PackRGBA( 255, 110, 90, 255 );

struct whPart_t
{
	int cats[3];         // BM_* or -1
	const char *key, *title; // old localized name (or "") and ours
	const char *pics[2]; // buy commands of the guns that are drawn on it
	float nx, ny, px, py, pw, ph; // number and picture, from the middle
};

static const whPart_t s_whParts[WH_PARTS] =
{
	{ { BM_RIFLES, BM_SNIPERS, -1 }, "", "Rifles and snipers",                    { "m4a1", NULL },       0, -322,    0, -244, 170, 80 },
	{ { BM_SMG, -1, -1 },       "Cstrike_SubMachineGuns", "Submachine guns",       { "ump45", NULL },    202, -232,  218, -120, 150, 84 },
	{ { BM_SHOTGUNS, -1, -1 },  "Cstrike_Shotguns", "Shotguns",                    { "xm1014", NULL },   202,  232,  218,  120, 150, 84 },
	{ { BM_MG, -1, -1 },        "Cstrike_MachineGuns", "Machine guns",             { "m249", NULL },       0,  322,    0,  244, 160, 80 },
	{ { BM_PISTOLS, -1, -1 },   "Cstrike_Pistols", "Pistols",                      { "deagle", NULL },  -202,  232, -218,  120, 130, 80 },
	{ { BM_EQUIPMENT, -1, -1 }, "Cstrike_Equipment", "Equipment",                  { "sgren", "hegren" }, -202, -232, -218, -120, 150, 84 },
};

enum
{
	WHH_NONE = -1,
	WHH_PART = 0,
	WHH_MIDDLE = 10,
	WHH_AUTOBUY,
	WHH_REBUY,
	WHH_CLOSE,
	WHH_AUTOFILL,
	WHH_PRIMAMMO,
	WHH_SECAMMO,
	WHH_STYLE,
	WHH_ROW = 30
};

// ---------------------------------------------------------------------------
// pictures of the wheel, made once in the size of the screen
// ---------------------------------------------------------------------------
static inline float WH_Cover( float d ) { return bound( 0.0f, d + 0.5f, 1.0f ); }

struct whColor_t { float r, g, b, a; };

// puts one color over the other
static void WH_Over( whColor_t &dst, float r, float g, float b, float a )
{
	const float out = a + dst.a * ( 1.0f - a );
	if( out <= 0.0f ) return;
	dst.r = ( r * a + dst.r * dst.a * ( 1.0f - a )) / out;
	dst.g = ( g * a + dst.g * dst.a * ( 1.0f - a )) / out;
	dst.b = ( b * a + dst.b * dst.a * ( 1.0f - a )) / out;
	dst.a = out;
}

// part of the wheel at this point, away = how far from the middle line of the part (radians)
static int WH_PartAt( float x, float y, float *away )
{
	const float turn = atan2f( x, -y ) / WH_SLICE; // clockwise from the top
	const float part = floorf( turn + 0.5f );
	if( away ) *away = fabsf( turn - part ) * WH_SLICE;
	return ( (int)part + WH_PARTS ) % WH_PARTS;
}

// one point of the wheel, x y from the middle in pixels, s = pixels per unit
// lit = the part that is chosen (only this one is drawn then), -1 = the whole wheel
static whColor_t WH_WheelPoint( float x, float y, float s, int lit )
{
	whColor_t c = { 0, 0, 0, 0 };
	const float r = sqrtf( x * x + y * y );
	float away;
	const int here = WH_PartAt( x, y, &away );
	if( lit >= 0 && here != lit ) return c;
	const float side = r * sinf( WH_SLICE * 0.5f - away ) - WH_GAP * s; // from the space between two parts

	const float part = Q_min( Q_min( WH_FILL_OUT * s - r, r - WH_FILL_IN * s ), side );
	const float ring = Q_min( Q_min( WH_RING_OUT * s - r, r - WH_RING_IN * s ), side );
	const float small = Q_min( Q_min( WH_SMALL_OUT * s - r, r - WH_SMALL_IN * s ), side );
	const float line = Q_max( 1.0f, 1.8f * s );

	if( lit >= 0 )
	{
		WH_Over( c, 190, 116, 66, 0.62f * WH_Cover( part ));
		WH_Over( c, 255, 206, 166, 0.95f * WH_Cover( part ) * ( 1.0f - WH_Cover( part - line )));
		WH_Over( c, 255, 206, 166, WH_Cover( ring ));
		WH_Over( c, 255, 206, 166, WH_Cover( small ));
		return c;
	}

	const float middle = WH_MIDDLE * s - r;
	WH_Over( c, 8, 9, 10, 0.66f * WH_Cover( part ));
	WH_Over( c, 150, 172, 192, 0.70f * WH_Cover( part ) * ( 1.0f - WH_Cover( part - line )));
	WH_Over( c, 150, 172, 192, 0.90f * WH_Cover( ring ));
	WH_Over( c, 150, 172, 192, 0.85f * WH_Cover( small ));
	WH_Over( c, 8, 9, 10, 0.66f * WH_Cover( middle ));
	WH_Over( c, 150, 172, 192, 0.70f * WH_Cover( middle ) * ( 1.0f - WH_Cover( middle - line )));
	return c;
}

// the left half of the panel
static whColor_t WH_PanelPoint( float x, float y, float s, int )
{
	whColor_t c = { 0, 0, 0, 0 };
	const float in = WH_PANEL_R * s - sqrtf( x * x + y * y );
	const float rim = WH_Cover( in - WH_RIM * s );
	const float v = 84.0f + ( 40.0f - 84.0f ) * rim;
	WH_Over( c, v, v + 1, v + 3, 0.82f * WH_Cover( in ));
	return c;
}

// x0 y0 = left top corner from the middle, pixels
static HIMAGE WH_Make( const char *what, int x0, int y0, int w, int h, float s, int lit, whColor_t (*point)( float, float, float, int ))
{
	char name[64];
	snprintf( name, sizeof( name ), "#buywheel_%s_%dx%d.tga", what, w, h );

	const int size = BM_PicSize( w, h );
	unsigned char *buf = new unsigned char[size];
	unsigned char *px = BM_PicPixels( buf, w, h );
	for( int y = 0; y < h; y++ )
	{
		for( int x = 0; x < w; x++, px += 4 )
		{
			const whColor_t c = point( x0 + x + 0.5f, y0 + y + 0.5f, s, lit );
			px[0] = (unsigned char)c.b;
			px[1] = (unsigned char)c.g;
			px[2] = (unsigned char)c.r;
			px[3] = (unsigned char)( c.a * 255.0f );
		}
	}
	HIMAGE img = EngFuncs::PIC_Load( name, buf, size, 0 );
	delete[] buf;
	return img;
}

// ---------------------------------------------------------------------------
// window
// ---------------------------------------------------------------------------
#define WH_SLACK 22 // a finger may shake this much and it is still a tap

class CClientBuyWheel : public CClientWindow
{
public:
	typedef CClientWindow BaseClass;
	CClientBuyWheel() : BaseClass( "CClientBuyWheel" )
	{
		m_iTeam = 1;
		m_iPart = -1;
		m_iNumRows = 0;
		m_iPressed = m_iFlash = WHH_NONE;
		m_flFlashEnd = m_flLeftBase = m_flLeft = 0;
		m_iBuiltW = m_iBuiltH = 0;
		m_hWheel = m_hPanel = 0;
		m_fTitle = m_fText = m_fSmall = m_fTiny = 0;
		memset( m_hLit, 0, sizeof( m_hLit ));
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
		m_iPart = -1;
		for( int p = 0; p < WH_PARTS && cat >= 0; p++ )
			for( int i = 0; i < 3; i++ )
				if( s_whParts[p].cats[i] == cat ) m_iPart = p;
		Show();
	}

private:
	int m_iTeam;     // 1 T, 2 CT
	int m_iPart;     // chosen part of the wheel, -1 = none (the carried things are shown)
	int m_iRow[WH_MAX_ROWS], m_iNumRows; // index in s_bmWeapons
	bmScroll_t m_scroll; // more rows than places
	int m_iPressed;  // WHH_*, the finger went down here
	int m_iFlash;    // WHH_*, lit for a moment after a purchase
	float m_flFlashEnd;
	float m_flLeft, m_flLeftBase; // _buy_left and when it came

	int m_iBuiltW, m_iBuiltH;     // screen size of the pictures
	HIMAGE m_hWheel, m_hPanel, m_hLit[WH_PARTS];
	HFont m_fTitle, m_fText, m_fSmall, m_fTiny;

	// layout in screen pixels
	float m_s;       // pixels per unit
	int m_cx, m_cy;  // middle of the wheel
	int m_right;     // right side of the panel
	bmRect_t rList, rHead, rFoot, rFill, rPrim, rSec, rAuto, rRebuy, rClose, rStyle;

	static float Now( void ) { return gpGlobals->time; }
	int U( float units ) const { return (int)( units * m_s + ( units < 0 ? -0.5f : 0.5f )); }
	bool CanUse( int w ) const { return !s_bmWeapons[w].teamOnly || s_bmWeapons[w].team == m_iTeam; }

	void Layout( void );
	bmRect_t LitRect( int part ) const;
	void FillRows( void );
	void ListRows( void );
	int RowStep( void ) const;
	bmRect_t RowRect( int i ) const;
	int HitTest( void ) const;
	void Press( int hit );
	void BuyRow( int i );

	void Text( const bmRect_t &r, const char *text, unsigned int color, unsigned int justify, bool big = false );
	void Box( const bmRect_t &r, unsigned int color );
	void DrawButton( const bmRect_t &r, const char *text, int hit );
	void DrawPart( int p );
	void DrawRow( int i );
	void DrawList( void );
};

void CClientBuyWheel::Layout( void )
{
	// 10 % larger than the original (fingers), smaller when the screen is not wide enough
	const float perLine = ScreenHeight / 1080.0f;
	const float full = WH_PANEL_R + WH_RIGHT;
	m_s = Q_min( perLine * 1.1f, ScreenWidth * 0.98f / full );

	// a longer list on wide screens
	const float spare = ScreenWidth * 0.96f / m_s - full;
	const float extra = bound( 0.0f, spare, 110.0f );
	const int width = U( full + extra );
	m_cx = ( ScreenWidth - width ) / 2 + U( WH_PANEL_R );
	m_cy = ScreenHeight / 2;
	m_right = m_cx + U( WH_RIGHT + extra );

	#define WH_R( X, Y, W, H ) { m_cx + U( X ), m_cy + U( Y ), U( W ), U( H ) }
	const float lw = WH_LIST_W + extra;
	const bmRect_t list = WH_R( WH_LIST_X, -372, lw, 738 );
	const bmRect_t head = WH_R( WH_LIST_X, -372, lw, 50 );
	const bmRect_t foot = WH_R( WH_LIST_X, 310, lw, 56 );
	const float third = lw / 3.0f;
	const bmRect_t fill = WH_R( WH_LIST_X, 310, third, 56 );
	const bmRect_t prim = WH_R( WH_LIST_X + third, 310, third, 56 );
	const bmRect_t sec = WH_R( WH_LIST_X + third * 2, 310, third, 56 );
	const bmRect_t view = { list.x, head.y + head.h + U( 4 ), list.w, foot.y - head.y - head.h - U( 8 ) };
	m_scroll.view = view;
	rList = list; rHead = head; rFoot = foot; rFill = fill; rPrim = prim; rSec = sec;

	const float end = WH_LIST_X + lw;
	const bmRect_t aut = WH_R( 100, 375, 330, 52 ), re = WH_R( 442, 375, end - 442 - 212, 52 ), cl = WH_R( end - 200, 375, 200, 52 );
	const bmRect_t style = WH_R( 0, -424, 220, 42 );
	rAuto = aut; rRebuy = re; rClose = cl; rStyle = style;
	#undef WH_R
}

// the rectangle around a part, from the middle of the wheel
bmRect_t CClientBuyWheel::LitRect( int part ) const
{
	const float out = WH_RING_OUT * m_s, in = WH_SMALL_IN * m_s * 0.8f;
	float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
	for( int i = 0; i < 6; i++ ) // both sides and the middle line, outside and inside
	{
		const float turn = ( part + ( i % 3 - 1 ) * 0.5f ) * WH_SLICE, r = i < 3 ? out : in;
		const float x = sinf( turn ) * r, y = -cosf( turn ) * r;
		x0 = Q_min( x0, x ); x1 = Q_max( x1, x );
		y0 = Q_min( y0, y ); y1 = Q_max( y1, y );
	}
	const int left = (int)floorf( x0 ) - 2, top = (int)floorf( y0 ) - 2;
	const bmRect_t rect = { left, top, (int)ceilf( x1 ) + 2 - left, (int)ceilf( y1 ) + 2 - top };
	return rect;
}

void CClientBuyWheel::VidInit()
{
	BaseClass::VidInit();

	// the whole screen, so every touch comes here
	m_scPos = Point( 0, 0 );
	m_scSize = Size( ScreenWidth, ScreenHeight );
	Layout();

	// FiraSans like the team menu: the tahoma.ttf of the engine has no Vietnamese letters
	const char *face = "Trebuchet MS";
	m_fTitle = CFontBuilder( face, U( 36 ), 400 ).Create();
	m_fText = CFontBuilder( face, U( 32 ), 400 ).Create();
	m_fSmall = CFontBuilder( face, U( 26 ), 400 ).Create();
	m_fTiny = CFontBuilder( face, U( 21 ), 400 ).Create();

	if( m_iBuiltW != ScreenWidth || m_iBuiltH != ScreenHeight )
	{
		const int r = U( WH_RING_OUT ) + 2, pr = U( WH_PANEL_R );
		m_hWheel = WH_Make( "wheel", -r, -r, r * 2, r * 2, m_s, -1, WH_WheelPoint );
		m_hPanel = WH_Make( "panel", -pr, -pr, pr, pr * 2, m_s, -1, WH_PanelPoint );
		for( int p = 0; p < WH_PARTS; p++ )
		{
			char name[16];
			snprintf( name, sizeof( name ), "lit%d", p );
			const bmRect_t q = LitRect( p );
			m_hLit[p] = WH_Make( name, q.x, q.y, q.w, q.h, m_s, p, WH_WheelPoint );
		}
		m_iBuiltW = ScreenWidth;
		m_iBuiltH = ScreenHeight;
	}
}

void CClientBuyWheel::Reload()
{
	m_iPressed = m_iFlash = WHH_NONE;
	m_flLeft = EngFuncs::GetCvarFloat( "_buy_left" );
	m_flLeftBase = Now();
	BM_ForgetPictures();
	m_scroll.Reset();
	FillRows();
}

void CClientBuyWheel::FillRows( void )
{
	ListRows();
	m_scroll.total = m_iNumRows > WH_FIT_ROWS ? m_iNumRows * RowStep() : 0;
	m_scroll.Clamp();
}

void CClientBuyWheel::ListRows( void )
{
	m_iNumRows = 0;

	if( m_iPart >= 0 )
	{
		for( int c = 0; c < 3; c++ )
		{
			for( int w = 0; w < g_bmNumWeapons && m_iNumRows < WH_MAX_ROWS; w++ )
				if( s_bmWeapons[w].cat == s_whParts[m_iPart].cats[c] && CanUse( w ))
					m_iRow[m_iNumRows++] = w;
		}
		return;
	}

	// what the player carries: guns, pistol, equipment
	unsigned int bits = 0;
	int armor = 0, items = 0;
	const char *inv = EngFuncs::GetCvarString( "_buy_inv" );
	if( inv )
		sscanf( inv, "%u %d %d", &bits, &armor, &items );

	for( int pass = 0; pass < 3; pass++ )
	{
		for( int w = 0; w < g_bmNumWeapons && m_iNumRows < WH_MAX_ROWS; w++ )
		{
			const bmWeapon_t &wp = s_bmWeapons[w];
			if( pass != ( wp.cat == BM_PISTOLS ? 1 : wp.cat == BM_EQUIPMENT ? 2 : 0 ))
				continue;

			bool have = wp.id && ( bits & ( 1u << wp.id ));
			if( !strcmp( wp.command, "vest" )) have = armor == 1;
			else if( !strcmp( wp.command, "vesthelm" )) have = armor == 2;
			else if( !strcmp( wp.command, "nvgs" )) have = ( items & 1 ) != 0;
			else if( !strcmp( wp.command, "defuser" )) have = ( items & 2 ) != 0;
			if( have )
				m_iRow[m_iNumRows++] = w;
		}
	}
}

// up to WH_FIT_ROWS rows get smaller until they fit, more rows are scrolled:
// then one is always cut in the middle, which shows that the list goes on
int CClientBuyWheel::RowStep( void ) const
{
	if( m_iNumRows > WH_FIT_ROWS )
		return (int)( m_scroll.view.h / ( WH_FIT_ROWS - 0.5f ));
	return Q_min( U( 78 ), m_scroll.view.h / Q_max( m_iNumRows, 1 ));
}

bmRect_t CClientBuyWheel::RowRect( int i ) const
{
	const int step = RowStep();
	const int bar = m_scroll.Most() > 0 ? U( 16 ) : 0;
	const bmRect_t r = { rList.x + U( 8 ), m_scroll.view.y + i * step - m_scroll.Pos(), rList.w - U( 16 ) - bar, step - Q_max( 2, step / 9 ) };
	return r;
}

int CClientBuyWheel::HitTest( void ) const
{
	const float x = uiStatic.cursorX - m_cx, y = uiStatic.cursorY - m_cy, r = sqrtf( x * x + y * y );
	if( r <= WH_SMALL_OUT * m_s ) return WHH_MIDDLE;
	if( r <= WH_RING_OUT * m_s )
		return WHH_PART + WH_PartAt( x, y, NULL );

	if( m_iPart >= 0 && BM_In( m_scroll.view ))
	{
		for( int i = 0; i < m_iNumRows; i++ )
			if( BM_In( RowRect( i ))) return WHH_ROW + i;
	}
	if( BM_In( rFill )) return WHH_AUTOFILL;
	if( BM_In( rPrim )) return WHH_PRIMAMMO;
	if( BM_In( rSec )) return WHH_SECAMMO;
	if( BM_In( rAuto )) return WHH_AUTOBUY;
	if( BM_In( rRebuy )) return WHH_REBUY;
	if( BM_In( rClose )) return WHH_CLOSE;
	if( BM_In( rStyle )) return WHH_STYLE;
	return WHH_NONE;
}

void CClientBuyWheel::BuyRow( int i )
{
	const int w = m_iRow[i];
	// a purchase without enough money is still sent: the server knows the real money
	if( s_bmWeapons[w].price <= BM_Money( ))
	{
		m_iFlash = WHH_ROW + i;
		m_flFlashEnd = Now() + 0.35f;
	}
	EngFuncs::PlayLocalSound( uiStatic.sounds[SND_LAUNCH] );
	BM_SendBuy( w );
}

void CClientBuyWheel::Press( int hit )
{
	if( hit >= WHH_ROW )
	{
		if( m_iPart >= 0 && hit - WHH_ROW < m_iNumRows )
			BuyRow( hit - WHH_ROW );
		return;
	}

	if( hit >= WHH_PART && hit < WHH_PART + WH_PARTS )
	{
		m_iPart = hit - WHH_PART;
		m_iFlash = WHH_NONE;
		m_scroll.Reset();
		FillRows();
		EngFuncs::PlayLocalSound( uiStatic.sounds[SND_GLOW] );
		return;
	}

	const char *cmd = NULL;
	switch( hit )
	{
	case WHH_MIDDLE:
		if( m_iPart < 0 )
			return;
		m_iPart = -1;
		m_iFlash = WHH_NONE;
		m_scroll.Reset();
		FillRows();
		EngFuncs::PlayLocalSound( uiStatic.sounds[SND_GLOW] );
		return;
	case WHH_AUTOFILL:
		EngFuncs::CvarSetValue( "ui_cs_autofill", EngFuncs::GetCvarFloat( "ui_cs_autofill" ) ? 0.0f : 1.0f );
		EngFuncs::PlayLocalSound( uiStatic.sounds[SND_GLOW] );
		return;
	case WHH_STYLE:
		EngFuncs::PlayLocalSound( uiStatic.sounds[SND_LAUNCH] );
		Hide();
		BM_SwitchStyle( m_iTeam );
		return;
	case WHH_CLOSE:
		EngFuncs::PlayLocalSound( uiStatic.sounds[SND_OUT] );
		UI_CloseClientMenu();
		return;
	case WHH_AUTOBUY: cmd = "autobuy"; break;
	case WHH_REBUY: cmd = "rebuy"; break;
	case WHH_PRIMAMMO: cmd = "primammo"; break;
	case WHH_SECAMMO: cmd = "secammo"; break;
	default: return;
	}
	EngFuncs::PlayLocalSound( uiStatic.sounds[SND_LAUNCH] );
	EngFuncs::ClientCmd( false, cmd );
}

bool CClientBuyWheel::KeyDown( int key )
{
	if( eTransitionType == ANIM_CLOSING )
		return false;

	if( key == K_MOUSE1 )
	{
		m_iPressed = HitTest();
		m_scroll.Down( Now( ));
		return true;
	}

	if( key == '0' || UI::Key::IsEscape( key )) Press( m_iPart >= 0 ? WHH_MIDDLE : WHH_CLOSE );
	else if( key >= '1' && key <= '9' )
	{
		const int n = key - '1';
		if( m_iPart >= 0 ) Press( WHH_ROW + n );
		else if( n < WH_PARTS ) Press( WHH_PART + n );
	}
	else if( key == K_MWHEELUP || key == K_UPARROW ) m_scroll.Step( -RowStep( ));
	else if( key == K_MWHEELDOWN || key == K_DOWNARROW ) m_scroll.Step( RowStep( ));
	else if( key == 'a' || key == 'A' ) Press( WHH_AUTOBUY );
	else if( key == 'r' || key == 'R' ) Press( WHH_REBUY );
	else return BaseClass::KeyDown( key );
	return true;
}

bool CClientBuyWheel::KeyUp( int key )
{
	if( key == K_MOUSE1 )
	{
		if( m_scroll.Frame( Now(), U( WH_SLACK )))
			m_iPressed = WHH_NONE; // the list was dragged
		m_scroll.Up();
		const int hit = m_iPressed;
		m_iPressed = WHH_NONE;
		// the finger must go up on the same button
		if( hit != WHH_NONE && hit == HitTest( ))
			Press( hit );
		return true;
	}
	return BaseClass::KeyUp( key );
}

// ---------------------------------------------------------------------------
// drawing
// ---------------------------------------------------------------------------
void CClientBuyWheel::Box( const bmRect_t &r, unsigned int color )
{
	if( r.w > 0 && r.h > 0 )
		UI_FillRect( r.x, r.y, r.w, r.h, color );
}

// one line, a smaller font when it is too long
void CClientBuyWheel::Text( const bmRect_t &r, const char *text, unsigned int color, unsigned int justify, bool big )
{
	HFont f = big ? m_fTitle : m_fText;
	if( PC_TextW( f, text ) > r.w || PC_FontH( f ) > r.h ) f = m_fSmall;
	if( PC_TextW( f, text ) > r.w || PC_FontH( f ) > r.h ) f = m_fTiny;
	PC_Text( f, r.x, r.y, r.w, r.h, text, color, justify );
}

void CClientBuyWheel::DrawButton( const bmRect_t &r, const char *text, int hit )
{
	Box( r, m_iPressed == hit ? PackRGBA( 190, 116, 66, 200 ) : PackRGBA( 14, 15, 16, 170 ));
	Text( r, text, PackRGBA( 225, 228, 230, 255 ), QM_CENTER );
}

void CClientBuyWheel::DrawPart( int p )
{
	const whPart_t &part = s_whParts[p];
	const bool lit = m_iPart == p || m_iPressed == WHH_PART + p;
	if( lit && m_hLit[p] )
	{
		const bmRect_t q = LitRect( p );
		EngFuncs::PIC_Set( m_hLit[p], 255, 255, 255, 255 );
		EngFuncs::PIC_DrawTrans( m_cx + q.x, m_cy + q.y, q.w, q.h );
	}
	const unsigned int color = lit ? WH_ORANGE : WH_BLUE;

	char num[16];
	snprintf( num, sizeof( num ), "%d", p + 1 );
	const bmRect_t n = { m_cx + U( part.nx - 30 ), m_cy + U( part.ny - 20 ), U( 60 ), U( 40 ) };
	PC_Text( m_fText, n.x, n.y, n.w, n.h, num, color, QM_CENTER );

	const int count = part.pics[1] ? 2 : 1;
	for( int i = 0; i < count; i++ )
	{
		for( int w = 0; w < g_bmNumWeapons; w++ )
		{
			if( strcmp( s_bmWeapons[w].command, part.pics[i] ))
				continue;
			// the pictures are wide with much empty space, so two of them overlap
			const float px = part.px + ( count == 2 ? ( i ? 34.0f : -34.0f ) : 0.0f );
			const bmRect_t pic = { m_cx + U( px - part.pw * 0.5f ), m_cy + U( part.py - part.ph * 0.5f ), U( part.pw ), U( part.ph ) };
			BM_DrawPicture( w, pic, color, false );
			break;
		}
	}
}

void CClientBuyWheel::DrawRow( int i )
{
	const bmRect_t r = RowRect( i );
	const int w = m_iRow[i], line = Q_max( 1, U( 1.5f ));
	const bmWeapon_t &wp = s_bmWeapons[w];
	const bool shop = m_iPart >= 0;
	const bool poor = shop && wp.price > BM_Money();
	const bool lit = shop && ( m_iPressed == WHH_ROW + i || ( m_iFlash == WHH_ROW + i && Now() < m_flFlashEnd ));

	const bmRect_t &view = m_scroll.view;
	BM_FillClipped( r, lit ? PackRGBA( 190, 116, 66, 170 ) : PackRGBA( 0, 0, 0, 70 ), view );
	const unsigned int edge = lit ? WH_ORANGE : PackRGBA( 150, 172, 192, 130 );
	BM_FillClipped( { r.x - line, r.y - line, line, r.h + line * 2 }, edge, view );
	BM_FillClipped( { r.x + r.w, r.y - line, line, r.h + line * 2 }, edge, view );
	BM_FillClipped( { r.x, r.y - line, r.w, line }, edge, view );
	BM_FillClipped( { r.x, r.y + r.h, r.w, line }, edge, view );
	if( wp.team != BM_BOTH )
	{
		const bmRect_t mark = { r.x + line, r.y + line, U( 7 ), r.h - line * 2 };
		BM_FillClipped( mark, wp.team == BM_T ? PackRGBA( 240, 110, 50, 255 ) : PackRGBA( 80, 150, 255, 255 ), view );
	}

	const int alpha = poor ? 90 : 255;
	const int picW = U( 150 ), pad = U( 12 );
	const bmRect_t pic = { r.x + r.w - pad - picW, r.y + line * 2, picW, r.h - line * 4 };
	BM_DrawPicture( w, pic, lit ? WH_ORANGE : PackRGBA( 176, 196, 214, alpha ), true );

	int nameEnd = pic.x - pad;
	if( shop )
	{
		char price[16];
		snprintf( price, sizeof( price ), "$%d", wp.price );
		const bmRect_t p = { pic.x - pad - U( 92 ), r.y, U( 92 ), r.h };
		Text( p, price, poor ? WH_RED : PackRGBA( 176, 214, 160, 255 ), QM_RIGHT );
		nameEnd = p.x - pad;
	}
	const bmRect_t name = { r.x + U( 18 ), r.y, nameEnd - r.x - U( 18 ), r.h };
	Text( name, wp.name, lit ? WH_ORANGE : PackRGBA( 190, 206, 220, poor ? 120 : 255 ), QM_LEFT );
}

void CClientBuyWheel::DrawList( void )
{
	const unsigned int bar = PackRGBA( 124, 144, 164, 225 );
	const bmRect_t body = { rList.x, rHead.y + rHead.h, rList.w, rFoot.y - rHead.y - rHead.h };
	Box( body, PackRGBA( 6, 7, 8, 170 ));
	Box( rHead, bar );
	Box( rFoot, bar );
	UI_DrawRectangleExt( rList.x, rList.y, rList.w, rList.h, PackRGBA( 176, 200, 222, 200 ), Q_max( 1, U( 1.5f )));

	const bmRect_t title = { rHead.x + U( 12 ), rHead.y, rHead.w - U( 24 ), rHead.h };
	char text[96];
	Text( title, m_iPart >= 0 ? BM_Localized( s_whParts[m_iPart].key, s_whParts[m_iPart].title, text, sizeof( text )) : "Current inventory", WH_LIGHT, QM_LEFT, true );

	const bmRect_t &view = m_scroll.view;
	EngFuncs::PIC_EnableScissor( view.x, view.y, view.w, view.h );
	for( int i = 0; i < m_iNumRows; i++ )
	{
		const bmRect_t r = RowRect( i );
		if( r.y < view.y + view.h && r.y + r.h > view.y )
			DrawRow( i );
	}
	EngFuncs::PIC_DisableScissor();
	m_scroll.DrawBar( { rList.x + rList.w - U( 15 ), view.y + U( 4 ), U( 9 ), view.h - U( 8 ) }, PackRGBA( 0, 0, 0, 120 ), PackRGBA( 176, 200, 222, 230 ));

	// ammo
	const int hits[3] = { WHH_AUTOFILL, WHH_PRIMAMMO, WHH_SECAMMO };
	const bmRect_t *rects[3] = { &rFill, &rPrim, &rSec };
	for( int i = 0; i < 3; i++ )
		if( m_iPressed == hits[i] ) Box( *rects[i], PackRGBA( 190, 116, 66, 200 ));
	Box( { rPrim.x, rFoot.y + U( 10 ), Q_max( 1, U( 2 )), rFoot.h - U( 20 ) }, PackRGBA( 20, 26, 32, 140 ));
	Box( { rSec.x, rFoot.y + U( 10 ), Q_max( 1, U( 2 )), rFoot.h - U( 20 ) }, PackRGBA( 20, 26, 32, 140 ));

	const int box = U( 26 ), pad = U( 10 );
	const bmRect_t check = { rFill.x + pad, rFill.y + ( rFill.h - box ) / 2, box, box };
	Box( check, PackRGBA( 14, 18, 22, 220 ));
	if( EngFuncs::GetCvarFloat( "ui_cs_autofill" ))
		Box( { check.x + box / 4, check.y + box / 4, box - box / 4 * 2, box - box / 4 * 2 }, WH_ORANGE );

	const bmRect_t t1 = { check.x + box + pad, rFill.y, rFill.w - box - pad * 3, rFill.h };
	const bmRect_t t2 = { rPrim.x + pad, rPrim.y, rPrim.w - pad * 2, rPrim.h }, t3 = { rSec.x + pad, rSec.y, rSec.w - pad * 2, rSec.h };
	const unsigned int white = PackRGBA( 240, 246, 250, 255 );
	char text2[96];
	BM_Localized( "Cstrike_Prim_Ammo", "Primary ammo", text, sizeof( text ));
	BM_Localized( "Cstrike_Sec_Ammo", "Secondary ammo", text2, sizeof( text2 ));
	const bool fits = PC_TextW( m_fSmall, "Auto buy ammo" ) <= t1.w && PC_TextW( m_fSmall, text ) <= t2.w && PC_TextW( m_fSmall, text2 ) <= t3.w;
	HFont f = fits ? m_fSmall : m_fTiny; // one size for the three
	PC_Text( f, t1.x, t1.y, t1.w, t1.h, "Auto buy ammo", white, QM_LEFT );
	PC_Text( f, t2.x, t2.y, t2.w, t2.h, text, white, QM_CENTER );
	PC_Text( f, t3.x, t3.y, t3.w, t3.h, text2, white, QM_CENTER );
}

void CClientBuyWheel::Draw()
{
	char text[128];

	// the carried things change while the window is open
	if( m_iPart < 0 )
		FillRows();
	if( m_scroll.Frame( Now(), U( WH_SLACK )))
		m_iPressed = WHH_NONE; // a drag buys nothing

	UI_FillRect( 0, 0, ScreenWidth, ScreenHeight, PackRGBA( 40, 42, 44, 110 ));

	// panel: round on the left, two cut corners on the right
	const int pr = U( WH_PANEL_R ), top = m_cy - pr, h = pr * 2, rim = U( WH_RIM ), cut = U( 14 );
	const unsigned int dark = PackRGBA( 40, 41, 43, 209 ), light = PackRGBA( 84, 85, 87, 209 );
	if( m_hPanel )
	{
		EngFuncs::PIC_Set( m_hPanel, 255, 255, 255, 255 );
		EngFuncs::PIC_DrawTrans( m_cx - pr, top, pr, h );
	}
	Box( { m_cx, top + rim, m_right - rim - m_cx, h - rim * 2 }, dark );
	Box( { m_cx, top, m_right - cut - m_cx, rim }, light );
	Box( { m_cx, top + h - rim, m_right - cut - m_cx, rim }, light );
	Box( { m_right - rim, top + cut, rim, h - cut * 2 }, light );

	// time and money
	snprintf( text, sizeof( text ), "$%d", BM_Money( ));
	const int head = m_cy - U( 426 ), headH = U( 46 ), end = rList.x + rList.w;
	const int mw = PC_TextW( m_fTitle, text );
	const unsigned int gray = PackRGBA( 170, 186, 200, 255 );
	PC_Text( m_fTitle, end - mw - U( 10 ), head, mw + U( 4 ), headH, text, PackRGBA( 176, 214, 160, 255 ), QM_LEFT );

	const float left = EngFuncs::GetCvarFloat( "_buy_left" );
	if( left != m_flLeft ) // the answer of the server comes a moment after the window
	{
		m_flLeft = left;
		m_flLeftBase = Now();
	}
	if( m_flLeft >= 0 )
	{
		const int sec = Q_max( 0, (int)ceilf( m_flLeft - ( Now() - m_flLeftBase )));
		if( sec < 100 ) snprintf( text, sizeof( text ), "%s: %d", L( "Buy time left" ), sec );
		else snprintf( text, sizeof( text ), "%s: %d:%02d", L( "Buy time left" ), sec / 60, sec % 60 );
		const int tw = PC_TextW( m_fTitle, text );
		PC_Text( m_fTitle, end - mw - U( 50 ) - tw, head, tw + U( 4 ), headH, text, sec > 5 ? gray : WH_RED, QM_LEFT );
	}
	DrawButton( rStyle, "Other style", WHH_STYLE );

	// wheel
	if( m_hWheel )
	{
		const int r = U( WH_RING_OUT ) + 2;
		EngFuncs::PIC_Set( m_hWheel, 255, 255, 255, 255 );
		EngFuncs::PIC_DrawTrans( m_cx - r, m_cy - r, r * 2, r * 2 );
	}
	for( int p = 0; p < WH_PARTS; p++ )
		DrawPart( p );

	const unsigned int midColor = m_iPressed == WHH_MIDDLE ? WH_ORANGE : WH_BLUE;
	const int mid = U( 78 );
	if( m_iPart >= 0 )
		Text( { m_cx - mid, m_cy - U( 24 ), mid * 2, U( 48 ) }, "Go back", midColor, QM_CENTER );
	else
	{
		Text( { m_cx - mid, m_cy - U( 40 ), mid * 2, U( 40 ) }, "Select", midColor, QM_CENTER );
		Text( { m_cx - mid, m_cy, mid * 2, U( 40 ) }, "Weapon", midColor, QM_CENTER );
	}

	DrawList();
	DrawButton( rAuto, BM_Localized( "Cstrike_BuyMenuAutobuy", "Auto-buy", text, sizeof( text )), WHH_AUTOBUY );
	DrawButton( rRebuy, "Re-buy previous", WHH_REBUY );
	DrawButton( rClose, "Close", WHH_CLOSE );
}

void BM_OpenWheel( int team, int cat )
{
	static CClientBuyWheel menu;
	BM_LoadPlugins(); // [sungmua] guns of AMXX plugins
	menu.Open( team, cat );
}
