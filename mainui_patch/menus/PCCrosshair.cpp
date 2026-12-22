/*
PCCrosshair.cpp -- [cs16-xhairmenu] crosshair window in the style of CS 1.6 PC

Big live preview (same size as in the game), ready-made styles, shape / color /
movement settings, and the classic CS 1.6 crosshair. Replaces menus/Crosshair.cpp
while ui_pcmenu is 1.

Cvars (cl_dll/ammo.cpp): xhair_enable, xhair_size, xhair_gap, xhair_thick,
xhair_pad, xhair_dot, xhair_t, xhair_color, xhair_additive, xhair_dynamic_*,
new: xhair_lines (0 none, 1 cross, 2 X), xhair_circle (radius, 0 = off),
xhair_dotsize (0 = same as the lines).
OK = keep and save, Cancel = put the old values back.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "PCWindow.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>


struct xhair_t
{
	int lines;   // 0 none, 1 cross, 2 X
	int tshape;  // no upper line (cross only)
	int dot;
	float size, gap, thick, pad, circle, dotsize;
	int c[4];
	bool additive;
};

// ready-made styles: shape only, the color stays
static const xhair_t s_styles[] =
{
	// lines t dot size gap thick pad circle dotsize
	{ 1, 0, 0, 6, 0, 1, 1, 0, 0, { 0 }, false },     // normal cross
	{ 1, 0, 0, 3, -2, 1, 1, 0, 0, { 0 }, false },    // small and tight
	{ 1, 0, 1, 5, 1, 1, 1, 0, 2, { 0 }, false },     // cross + dot
	{ 1, 1, 0, 6, 0, 1, 1, 0, 0, { 0 }, false },     // T
	{ 0, 0, 1, 0, 0, 1, 1, 0, 3, { 0 }, false },     // dot only
	{ 0, 0, 1, 0, 0, 1, 1, 9, 2, { 0 }, false },     // circle + dot
	{ 1, 0, 0, 4, 4, 1, 1, 8, 0, { 0 }, false },     // circle with lines outside
	{ 2, 0, 0, 6, -1, 1, 1, 0, 0, { 0 }, false },    // X
	{ 1, 0, 0, 7, 1, 3, 1, 0, 0, { 0 }, false },     // thick
	{ 1, 0, 0, 12, -4, 0, 0, 0, 0, { 0 }, false },   // long thin lines
};
#define NUM_STYLES ( (int)( sizeof( s_styles ) / sizeof( s_styles[0] )))

static const int s_colors[][3] =
{
	{ 0, 255, 0 }, { 50, 250, 50 }, { 0, 255, 255 }, { 255, 255, 0 }, { 255, 140, 0 },
	{ 255, 40, 40 }, { 255, 0, 255 }, { 80, 140, 255 }, { 255, 255, 255 }, { 0, 0, 0 },
};
#define NUM_COLORS ( (int)( sizeof( s_colors ) / sizeof( s_colors[0] )))

static bool HaveCvar( const char *name )
{
	return EngFuncs::GetCvarString( name )[0] != 0;
}

static int ClampI( int v, int a, int b ) { return v < a ? a : ( v > b ? b : v ); }

static void ReadColor( int c[4] )
{
	c[0] = 0; c[1] = 255; c[2] = 0; c[3] = 255;
	sscanf( EngFuncs::GetCvarString( "xhair_color" ), "%d %d %d %d", &c[0], &c[1], &c[2], &c[3] );
	for( int i = 0; i < 4; i++ ) c[i] = ClampI( c[i], 0, 255 );
}

static void ReadCvars( xhair_t &x )
{
	x.lines = HaveCvar( "xhair_lines" ) ? (int)EngFuncs::GetCvarFloat( "xhair_lines" ) : 1;
	x.tshape = EngFuncs::GetCvarFloat( "xhair_t" ) != 0.0f;
	x.dot = EngFuncs::GetCvarFloat( "xhair_dot" ) != 0.0f;
	x.size = EngFuncs::GetCvarFloat( "xhair_size" );
	x.gap = EngFuncs::GetCvarFloat( "xhair_gap" );
	x.thick = EngFuncs::GetCvarFloat( "xhair_thick" );
	x.pad = EngFuncs::GetCvarFloat( "xhair_pad" );
	x.circle = EngFuncs::GetCvarFloat( "xhair_circle" );
	x.dotsize = EngFuncs::GetCvarFloat( "xhair_dotsize" );
	x.additive = EngFuncs::GetCvarFloat( "xhair_additive" ) != 0.0f;
	ReadColor( x.c );
}

// ---------------------------------------------------------------------------
// drawing: the same sizes as CHudAmmo::DrawCrosshair in cl_dll/ammo.cpp
// ---------------------------------------------------------------------------
static int Scaled( float v, float scale )
{
	return (int)rint( v * scale );
}

static void Fill( const xhair_t &x, int x0, int y0, int x1, int y1 )
{
	if( x1 <= x0 || y1 <= y0 ) return;
	static HIMAGE white = 0;
	if( x.additive )
	{
		if( !white ) white = EngFuncs::PIC_Load( "*white" );
		if( white )
		{
			EngFuncs::PIC_Set( white, x.c[0], x.c[1], x.c[2], x.c[3] );
			EngFuncs::PIC_DrawAdditive( x0, y0, x1 - x0, y1 - y0 );
			return;
		}
	}
	UI_FillRect( x0, y0, x1 - x0, y1 - y0, PackRGBA( x.c[0], x.c[1], x.c[2], x.c[3] ));
}

static void Outline( const xhair_t &x, int pad, int x0, int y0, int x1, int y1 )
{
	if( pad <= 0 ) return;
	unsigned int c = PackRGBA( 0, 0, 0, x.c[3] );
	UI_FillRect( x0 - pad, y0 - pad, x1 - x0 + pad * 2, pad, c );
	UI_FillRect( x0 - pad, y1, x1 - x0 + pad * 2, pad, c );
	UI_FillRect( x0 - pad, y0, pad, y1 - y0, c );
	UI_FillRect( x1, y0, pad, y1 - y0, c );
}

static void Part( const xhair_t &x, int pad, int x0, int y0, int x1, int y1 )
{
	if( x1 <= x0 || y1 <= y0 ) return;
	Fill( x, x0, y0, x1, y1 );
	Outline( x, pad, x0, y0, x1, y1 );
}

// scale = pixels of one crosshair unit (screen height / 480 in the game)
static void DrawXhair( const xhair_t &x, int cx, int cy, float scale, float padScale )
{
	int gap = Scaled( 4 + x.gap, scale );
	int len = Scaled( x.size, scale );
	int th = Scaled( x.thick, scale );
	if( th < 1 ) th = 1;
	int pad = (int)x.pad;
	if( pad > 0 && padScale < 1.0f )
	{
		pad = (int)( pad * padScale + 0.5f );
		if( pad < 1 ) pad = 1;
	}

	int inL = cx - gap - th / 2, inR = inL + 2 * gap + th;
	int inT = cy - gap - th / 2, inB = inT + 2 * gap + th;
	int x0 = cx - th / 2, y0 = cy - th / 2, x1 = x0 + th, y1 = y0 + th;

	if( x.lines == 1 && len > 0 )
	{
		if( !x.tshape ) Part( x, pad, x0, inT - len, x1, inT );
		Part( x, pad, x0, inB, x1, inB + len );
		Part( x, pad, inL - len, y0, inL, y1 );
		Part( x, pad, inR, y0, inR + len, y1 );
	}

	// X and circle: row by row, every run of the same color is one rectangle
	int rad = x.circle > 0 ? Scaled( x.circle, scale ) : 0;
	bool diag = x.lines == 2 && len > 0;
	if( rad > 0 || diag )
	{
		float r0 = rad - th * 0.5f, r1 = r0 + th;
		float d0 = gap + th * 0.5f, d1 = d0 + len, half = th * 0.5f;
		int ext = 0;
		if( rad > 0 ) ext = (int)r1 + pad + 2;
		if( diag && (int)( d1 * 0.7072f ) + th + pad + 2 > ext ) ext = (int)( d1 * 0.7072f ) + th + pad + 2;
		unsigned int black = PackRGBA( 0, 0, 0, x.c[3] );
		for( int py = -ext; py <= ext; py++ )
		{
			int runStart = 0, runKind = 0;
			for( int px = -ext; px <= ext + 1; px++ )
			{
				int kind = 0;
				if( px <= ext )
				{
					float fx = px + 0.5f, fy = py + 0.5f;
					if( rad > 0 )
					{
						float d = sqrtf( fx * fx + fy * fy );
						if( d >= r0 && d < r1 ) kind = 1;
						else if( pad > 0 && d >= r0 - pad && d < r1 + pad ) kind = 2;
					}
					if( diag && kind != 1 )
					{
						// along / across the nearest diagonal
						float a = ( fabsf( fx ) + fabsf( fy )) * 0.70711f;
						float b = fabsf( fabsf( fx ) - fabsf( fy )) * 0.70711f;
						if( a >= d0 && a < d1 && b < half ) kind = 1;
						else if( pad > 0 && a >= d0 - pad && a < d1 + pad && b < half + pad ) kind = 2;
					}
				}
				if( kind != runKind )
				{
					if( runKind == 1 ) Fill( x, cx + runStart, cy + py, cx + px, cy + py + 1 );
					else if( runKind == 2 ) UI_FillRect( cx + runStart, cy + py, px - runStart, 1, black );
					runKind = kind;
					runStart = px;
				}
			}
		}
	}

	if( x.dot )
	{
		int ds = x.dotsize > 0 ? Scaled( x.dotsize, scale ) : th;
		if( ds < 1 ) ds = 1;
		Part( x, pad, cx - ds / 2, cy - ds / 2, cx - ds / 2 + ds, cy - ds / 2 + ds );
	}
}

// the CS 1.6 crosshair (cl_crosshair_*), standing still
static void DrawClassic( int cx, int cy )
{
	int c[3] = { 50, 250, 50 };
	sscanf( EngFuncs::GetCvarString( "cl_crosshair_color" ), "%d %d %d", &c[0], &c[1], &c[2] );
	bool trans = EngFuncs::GetCvarFloat( "cl_crosshair_translucent" ) != 0.0f;
	const char *size = EngFuncs::GetCvarString( "cl_crosshair_size" );
	float base = 640.0f;
	if( !stricmp( size, "small" )) base = 1024.0f;
	else if( !stricmp( size, "medium" )) base = 800.0f;
	int gap = (int)( ScreenWidth * 4 / base ), len = (int)( ScreenWidth * 5 / base );
	int th = ScreenHeight > 700 ? 2 : 1;
	unsigned int col = PackRGBA( ClampI( c[0], 0, 255 ), ClampI( c[1], 0, 255 ), ClampI( c[2], 0, 255 ), trans ? 170 : 255 );
	UI_FillRect( cx - gap - len, cy, len, th, col );
	UI_FillRect( cx + gap, cy, len, th, col );
	UI_FillRect( cx, cy - gap - len, th, len, col );
	UI_FillRect( cx, cy + gap, th, len, col );
}

// current crosshair in a box, used here and in Options
void PC_DrawCrosshairPreview( int x, int y, int w, int h, int background )
{
	const pcScheme_t &s = g_pcScheme;
	PC_Box( x, y, w, h, s.bgDark, true );
	EngFuncs::PIC_EnableScissor( x + 1, y + 1, w - 2, h - 2 );

	// simple scene: wall, floor and a crate, in four brightness levels
	static const int wall[4][3] = { { 58, 60, 62 }, { 176, 158, 122 }, { 214, 222, 230 }, { 16, 18, 24 } };
	static const int floor_[4][3] = { { 38, 39, 40 }, { 134, 116, 84 }, { 168, 176, 182 }, { 8, 9, 12 } };
	static const int crate[4][3] = { { 78, 70, 56 }, { 120, 88, 50 }, { 150, 128, 96 }, { 26, 24, 22 } };
	int b = ClampI( background, 0, 3 );
	int fy = y + h * 66 / 100;
	UI_FillRect( x + 1, y + 1, w - 2, fy - y, PackRGBA( wall[b][0], wall[b][1], wall[b][2], 255 ));
	UI_FillRect( x + 1, fy, w - 2, y + h - fy - 1, PackRGBA( floor_[b][0], floor_[b][1], floor_[b][2], 255 ));
	int cs = h * 30 / 100;
	UI_FillRect( x + w * 72 / 100, fy - cs * 7 / 10, cs, cs, PackRGBA( crate[b][0], crate[b][1], crate[b][2], 255 ));
	UI_DrawRectangleExt( x + w * 72 / 100, fy - cs * 7 / 10, cs, cs, PackRGBA( 0, 0, 0, 90 ), 2 );

	if( EngFuncs::GetCvarFloat( "xhair_enable" ) != 0.0f )
	{
		xhair_t xh;
		ReadCvars( xh );
		DrawXhair( xh, x + w / 2, y + h / 2, ScreenHeight / 480.0f, 1.0f );
	}
	else DrawClassic( x + w / 2, y + h / 2 );
	EngFuncs::PIC_DisableScissor();
}

// ---------------------------------------------------------------------------
enum { XTAB_SHAPE = 0, XTAB_COLOR, XTAB_MOVE, XTAB_COUNT };
static const char *s_xtabs[XTAB_COUNT] = { "Shape", "Color", "Movement" };
static const char *s_typeL[2] = { "Classic CS 1.6 crosshair", "Custom crosshair" };
static const char *s_linesL[4] = { "Cross", "T shape", "X shape", "No lines" };
static const char *s_bgL[4] = { "Dark wall", "Sand wall", "Bright wall", "Night" };
static const char *s_cSizeL[] = { "Auto size", "Small", "Medium", "Large" };
static const char *s_cSizeV[] = { "auto", "small", "medium", "large" };
static const char *s_cColorL[] = { "Green", "Red", "Blue", "Yellow", "Light blue" };
static const char *s_cColorV[] = { "50 250 50", "250 50 50", "50 50 250", "250 250 50", "50 250 250" };

class CMenuPCCrosshair : public CPCWindow
{
public:
	CMenuPCCrosshair() : CPCWindow( "CMenuPCCrosshair", "Customize crosshair", 700, 430 ), m_iTab( 0 ), m_iBack( 0 ) {}

	void Show() override { ForgetSavedCvars(); CPCWindow::Show(); }
	void DrawContents( void ) override;
	void OnClose( void ) override { RestoreCvars(); Hide(); }

private:
	void Step( int id, float x, float y, float w, const char *label, const char *cvar, float mn, float mx, float step, int decimals = 0 );
	bool StepValue( int id, float x, float y, float w, const char *label, float &v, float mn, float mx, float step, int decimals );
	void ApplyStyle( const xhair_t &x );
	void SetColor( const int c[4] );
	void Defaults( void );
	void PageShape( void );
	void PageColor( void );
	void PageMove( void );
	void PageClassic( void );

	int m_iTab, m_iBack;
};

// slider with - and + at the ends: exact steps for fingers
bool CMenuPCCrosshair::StepValue( int id, float x, float y, float w, const char *label, float &v, float mn, float mx, float step, int decimals )
{
	char txt[32];
	bool changed = false;
	snprintf( txt, sizeof( txt ), "%.*f", decimals, v );
	if( Button( id, x, y - 2, 26, 24, "-" )) { v -= step; changed = true; }
	if( Button( id + 1, x + w - 26, y - 2, 26, 24, "+" )) { v += step; changed = true; }
	if( Slider( id + 2, x + 38, y, w - 76, label, v, mn, mx, step, txt )) changed = true;
	if( v < mn ) v = mn;
	if( v > mx ) v = mx;
	return changed;
}

void CMenuPCCrosshair::Step( int id, float x, float y, float w, const char *label, const char *cvar, float mn, float mx, float step, int decimals )
{
	float v = EngFuncs::GetCvarFloat( cvar );
	if( StepValue( id, x, y, w, label, v, mn, mx, step, decimals ))
	{
		if( decimals == 0 ) v = rint( v );
		SetCvarValue( cvar, v );
	}
}

void CMenuPCCrosshair::ApplyStyle( const xhair_t &x )
{
	SetCvarValue( "xhair_enable", 1 );
	SetCvarValue( "xhair_lines", (float)x.lines );
	SetCvarValue( "xhair_t", (float)x.tshape );
	SetCvarValue( "xhair_dot", (float)x.dot );
	SetCvarValue( "xhair_size", x.size );
	SetCvarValue( "xhair_gap", x.gap );
	SetCvarValue( "xhair_thick", x.thick );
	SetCvarValue( "xhair_pad", x.pad );
	SetCvarValue( "xhair_circle", x.circle );
	SetCvarValue( "xhair_dotsize", x.dotsize );
}

void CMenuPCCrosshair::SetColor( const int c[4] )
{
	char b[48];
	snprintf( b, sizeof( b ), "%d %d %d %d", c[0], c[1], c[2], c[3] );
	SetCvarString( "xhair_color", b );
}

void CMenuPCCrosshair::Defaults( void )
{
	if( EngFuncs::GetCvarFloat( "xhair_enable" ) == 0.0f )
	{
		SetCvarString( "cl_crosshair_size", "auto" );
		SetCvarString( "cl_crosshair_color", "50 250 50" );
		SetCvarValue( "cl_crosshair_translucent", 1 );
		SetCvarValue( "cl_dynamiccrosshair", 1 );
		return;
	}
	const int green[4] = { 0, 255, 0, 255 };
	ApplyStyle( s_styles[0] );
	SetColor( green );
	SetCvarValue( "xhair_additive", 0 );
	SetCvarValue( "xhair_dynamic_move", 1 );
	SetCvarValue( "xhair_dynamic_scale", 0 );
	SetCvarValue( "xhair_gap_useweaponvalue", 0 );
}

void CMenuPCCrosshair::PageShape( void )
{
	xhair_t x;
	ReadCvars( x );
	bool newCvars = HaveCvar( "xhair_lines" ); // client library with this update

	int sel = x.lines == 2 ? 2 : ( x.lines == 0 ? 3 : ( x.tshape ? 1 : 0 ));
	if( Drop( 20, 330, 122, 170, "Lines", s_linesL, newCvars ? 4 : 2, sel ))
	{
		if( newCvars ) SetCvarValue( "xhair_lines", sel == 2 ? 2.0f : ( sel == 3 ? 0.0f : 1.0f ));
		SetCvarValue( "xhair_t", sel == 1 ? 1.0f : 0.0f );
	}
	CheckCvar( 21, 520, 126, "Center dot", "xhair_dot" );

	Step( 30, 330, 176, 170, "Line length", "xhair_size", 0, 32, 1 );
	Step( 34, 516, 176, 170, "Gap", "xhair_gap", -6, 15, 1 );
	Step( 38, 330, 228, 170, "Thickness", "xhair_thick", 0, 32, 1 );
	Step( 42, 516, 228, 170, "Black outline", "xhair_pad", 0, 16, 1 );
	if( newCvars )
	{
		Step( 46, 330, 280, 170, "Circle radius", "xhair_circle", 0, 40, 1 );
		Step( 50, 516, 280, 170, "Dot size", "xhair_dotsize", 0, 12, 1 );
	}
	else LabelWrap( 330, 262, 350, 34, "Circle, X shape and dot size need the new client library." );
}

void CMenuPCCrosshair::PageColor( void )
{
	int c[4];
	ReadColor( c );

	Label( 330, 104, "Quick colors" );
	for( int i = 0; i < NUM_COLORS; i++ )
	{
		float fx = 330 + i * 35.6f;
		int x = X( fx ), y = Y( 124 ), w = U( 30 ), h = U( 26 );
		bool on = c[0] == s_colors[i][0] && c[1] == s_colors[i][1] && c[2] == s_colors[i][2];
		PC_Box( x, y, w, h, PackRGBA( s_colors[i][0], s_colors[i][1], s_colors[i][2], 255 ), true );
		if( on ) UI_DrawRectangleExt( x - 2, y - 2, w + 4, h + 4, g_pcScheme.textBright, 2 );
		if( !Modal() && ClickedIn( x, y, w, h ))
		{
			in.released = false;
			int n[4] = { s_colors[i][0], s_colors[i][1], s_colors[i][2], c[3] };
			SetColor( n );
			EngFuncs::PlayLocalSound( uiStatic.sounds[SND_LAUNCH] );
			return;
		}
	}

	static const char *names[4] = { "Red", "Green", "Blue", "Opacity" };
	for( int i = 0; i < 4; i++ )
	{
		float v = (float)c[i];
		if( StepValue( 60 + i * 4, ( i & 1 ) ? 516 : 330, i < 2 ? 184 : 236, 170, names[i], v, 0.0f, 255, 5, 0 ))
		{
			c[i] = ClampI( (int)( v + 0.5f ), 0, 255 );
			SetColor( c );
		}
	}
	CheckCvar( 78, 330, 280, "Glow (add to the background)", "xhair_additive" );
}

void CMenuPCCrosshair::PageMove( void )
{
	Step( 80, 330, 126, 356, "Spread while shooting (0 = never moves)", "xhair_dynamic_scale", 0, 3, 0.1f, 1 );
	CheckCvar( 84, 330, 172, "Also spread when running and jumping", "xhair_dynamic_move" );
	CheckCvar( 85, 330, 200, "Each weapon has its own gap", "xhair_gap_useweaponvalue" );
	LabelWrap( 330, 232, 350, 50, "The preview shows the crosshair while standing still." );
}

void CMenuPCCrosshair::PageClassic( void )
{
	DropCvar( 90, 330, 100, 170, "Size", s_cSizeL, s_cSizeV, 4, "cl_crosshair_size" );
	DropCvar( 91, 516, 100, 170, "Color", s_cColorL, s_cColorV, 5, "cl_crosshair_color" );
	CheckCvar( 92, 330, 142, "Translucent", "cl_crosshair_translucent" );
	CheckCvar( 93, 330, 170, "Spread when moving and shooting", "cl_dynamiccrosshair" );
	LabelWrap( 330, 210, 350, 60, "Tap a style below to switch to the custom crosshair." );
}

void CMenuPCCrosshair::DrawContents( void )
{
	const pcScheme_t &s = g_pcScheme;
	bool custom = EngFuncs::GetCvarFloat( "xhair_enable" ) != 0.0f;

	// left: preview
	PC_DrawCrosshairPreview( X( 14 ), Y( 38 ), U( 300 ), U( 232 ), m_iBack );
	Label( 14, 281, "Background" );
	Drop( 10, 144, 278, 170, NULL, s_bgL, 4, m_iBack );

	// right: type + settings
	int type = custom ? 1 : 0;
	if( Drop( 11, 330, 38, 220, NULL, s_typeL, 2, type ))
		SetCvarValue( "xhair_enable", (float)type );

	if( custom )
	{
		m_iTab = Tabs( 330, 68, s_xtabs, XTAB_COUNT, m_iTab );
		UI_FillRect( X( 330 ), Y( 93 ), U( 356 ), 1, s.borderLight );
		if( m_iTab == XTAB_SHAPE ) PageShape();
		else if( m_iTab == XTAB_COLOR ) PageColor();
		else PageMove();
	}
	else PageClassic();

	// styles
	Label( 14, 308, "Ready-made styles" );
	xhair_t cur;
	ReadCvars( cur );
	for( int i = 0; i < NUM_STYLES; i++ )
	{
		xhair_t st = s_styles[i];
		bool on = custom && st.lines == cur.lines && st.tshape == cur.tshape && st.dot == cur.dot
			&& st.size == cur.size && st.gap == cur.gap && st.thick == cur.thick && st.pad == cur.pad
			&& st.circle == cur.circle && st.dotsize == cur.dotsize;
		int x = X( 14 + i * 67.6f ), y = Y( 326 ), w = U( 63 ), h = U( 56 );
		PC_Box( x, y, w, h, PackRGBA( 58, 60, 62, 255 ), !on );
		if( on ) UI_DrawRectangleExt( x - 1, y - 1, w + 2, h + 2, s.accent, U( 1.5f ) < 2 ? 2 : U( 1.5f ));
		for( int j = 0; j < 4; j++ ) st.c[j] = cur.c[j];
		st.c[3] = 255;
		EngFuncs::PIC_EnableScissor( x + 1, y + 1, w - 2, h - 2 );
		DrawXhair( st, x + w / 2, y + h / 2, k * 1.25f, 1.0f );
		EngFuncs::PIC_DisableScissor();
		if( !Modal() && ClickedIn( x, y, w, h ))
		{
			in.released = false;
			ApplyStyle( s_styles[i] );
			EngFuncs::PlayLocalSound( uiStatic.sounds[SND_LAUNCH] );
		}
	}

	if( Button( 900, 14, 394, 110, 26, "Defaults" )) Defaults();
	if( Button( 901, 496, 394, 90, 26, "OK", true ))
	{
		EngFuncs::ClientCmd( false, "host_writeconfig\n" );
		ForgetSavedCvars();
		Hide();
	}
	else if( Button( 902, 596, 394, 90, 26, "Cancel" )) OnClose();
}

// ---------------------------------------------------------------------------
static CMenuPCCrosshair *s_pPCCrosshair = NULL;

static void PCCrosshair_Precache( void ) { s_pPCCrosshair = new CMenuPCCrosshair(); }
static void PCCrosshair_Shutdown( void ) { delete s_pPCCrosshair; s_pPCCrosshair = NULL; }

ADD_MENU4( ui_crosshair, PCCrosshair_Precache, UI_Crosshair_Menu, PCCrosshair_Shutdown );

void UI_Crosshair_Menu( void )
{
	if( s_pPCCrosshair )
		s_pPCCrosshair->Show();
}

ADD_COMMAND( menu_crosshair, UI_Crosshair_Menu ); // name of the old page
