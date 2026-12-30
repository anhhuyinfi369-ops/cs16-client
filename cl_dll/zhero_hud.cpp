/*
zhero_hud.cpp -- level bar and attack bar of the Zombie Hero plugin

The AMXX plugin zp_sub_zombie_hero sends its numbers with the physinfo key "zhl":
  "<role> <level> <max level> <progress %> <attack %>"
  role: 1 human, 2 hero, 3 zombie, 4 zombie lord
The key is empty outside a Zombie Hero round, then nothing is drawn.

This draws, at the bottom in the middle, the role, the level bar (the next level fills up with
the damage dealt) and the attack power, 100% (level 1) to 100 + 10 * (max level - 1) %.
Everything lights up for a moment on a new level.

Three looks (hud_zhero_style):
  1  badge with the level on the left, slanted level bar and attack bar beside it
  2  one classic line: black box, amber text
  3  badge in the middle, level bar to the left, attack bar to the right, soft shadow

Console:
  cl_zhud 1/0          enable / disable (0: the plugin shows its old text line). It is
                       a userinfo cvar, so the plugin knows that we draw the bars.
  hud_zhero_style 1    look, 1 to 3
  hud_zhero_x 0.5      middle of the panel, fraction of the screen width
  hud_zhero_y 0.80     top of the panel, fraction of the screen height
  hud_zhero_scale 1    size
  hud_zhero_alpha 1    1 = solid, 0 = not visible
  zhud_move lv ...     moves it (zcoin_hud.cpp)

This program is free software; you can redistribute it and/or modify it
under the terms of the GNU General Public License as published by the
Free Software Foundation; either version 2 of the License, or (at
your option) any later version.
*/

#include <string.h>
#include <stdio.h>
#include <math.h>

#include "hud.h"
#include "cl_util.h"
#include "draw_util.h"
#include "triangleapi.h"

bool ZMove_Preview( void ); // zcoin_hud.cpp

static cvar_t *s_pOn, *s_pX, *s_pY, *s_pScale, *s_pStyle, *s_pAlpha;
static float  s_flAlpha = 1.0f; // of the whole panel
static int     s_iTex; // white

static int   s_iLastRole, s_iLastLevel;
static float s_flLevelUp = -10.0f; // time of the last new level
static float s_flShown;            // the bars slide to the new value
static float s_flAttack;

// from hud.cpp (CHud::Init): the server must know cl_zhud from the connect on
void ZHeroHud_Init( void )
{
	s_pOn    = CVAR_CREATE( "cl_zhud", "1", FCVAR_ARCHIVE | FCVAR_USERINFO );
	s_pStyle = CVAR_CREATE( "hud_zhero_style", "1", FCVAR_ARCHIVE );
	s_pX     = CVAR_CREATE( "hud_zhero_x", "0.5", FCVAR_ARCHIVE );
	s_pY     = CVAR_CREATE( "hud_zhero_y", "0.80", FCVAR_ARCHIVE );
	s_pScale = CVAR_CREATE( "hud_zhero_scale", "1", FCVAR_ARCHIVE );
	s_pAlpha = CVAR_CREATE( "hud_zhero_alpha", "1", FCVAR_ARCHIVE );
}

// from zdmg_hud.cpp: new map, the texture is gone
void ZHeroHud_VidInit( void )
{
	s_iTex = 0;
	s_iLastRole = 0;
}

// text with the scaled font of the touch buttons (same way as respawn_hud.cpp)
static void ZH_Fill( int x, int y, int w, int h, int r, int g, int b, int a )
{
	FillRGBABlend( x, y, w, h, r, g, b, (int)( a * s_flAlpha ));
}

static int ZH_TextWidth( const char *s, float scale )
{
	if( !g_iMobileAPIVersion )
		return DrawUtils::HudStringLen( s );

	int w = 0;
	for( ; *s; s++ )
		w += gMobileAPI.pfnDrawScaledCharacter( -8192, 0, (unsigned char)*s, 0, 0, 0, scale ) + 1;
	return w;
}

static void ZH_Text( int x, int y, const char *s, int r, int g, int b, float scale )
{
	// the letters are added to the picture: darker = more transparent
	r = (int)( r * s_flAlpha );
	g = (int)( g * s_flAlpha );
	b = (int)( b * s_flAlpha );

	if( !g_iMobileAPIVersion )
	{
		DrawUtils::DrawHudString( x, y, ScreenWidth * 2, s, r, g, b, 0.0f );
		return;
	}

	int sx = x + 1;
	for( const char *c = s; *c; c++ ) // dark copy under it
		sx += gMobileAPI.pfnDrawScaledCharacter( sx, y + 1, (unsigned char)*c, 0, 0, 0, scale ) + 1;
	for( ; *s; s++ )
		x += gMobileAPI.pfnDrawScaledCharacter( x, y, (unsigned char)*s, r, g, b, scale ) + 1;
}

static int ZH_Mix( int a, int b, float f )
{
	return (int)( a + ( b - a ) * f + 0.5f );
}

typedef struct
{
	int   level, maxLevel, attack;
	float level01, attack01; // 0..1, slide to the new values
	float flash;             // 0..1 after a new level
	float since;             // seconds after a new level
	const char *name;
	const int  *col, *dark;
} zhero_t;

static const int s_white[3] = { 245, 245, 245 }, s_amber[3] = { 255, 176, 48 }, s_back[3] = { 8, 10, 14 };
static const int s_atkFrom[3] = { 255, 185, 50 }, s_atkTo[3] = { 255, 70, 35 };

/* ---------------------------------------------------------------- slanted shapes (TriAPI) */

static bool ZH_Begin( void )
{
	if( !g_iXash )
		return false;
	if( !s_iTex )
	{
		static byte white[4 * 4 * 4];
		memset( white, 255, sizeof( white ));
		s_iTex = gRenderAPI.GL_CreateTexture( "*zhero_white", 4, 4, white, (texFlags_t)( TF_NOMIPMAP | TF_CLAMP | TF_HAS_ALPHA ));
	}
	if( !s_iTex )
		return false;

	gEngfuncs.pTriAPI->RenderMode( kRenderTransAlpha );
	gEngfuncs.pTriAPI->CullFace( TRI_NONE );
	gEngfuncs.pTriAPI->Brightness( 1 );
	gRenderAPI.GL_SelectTexture( 0 );
	gRenderAPI.GL_Bind( 0, s_iTex );
	return true;
}

static void ZH_End( void )
{
	gEngfuncs.pTriAPI->RenderMode( kRenderNormal );
	gEngfuncs.pTriAPI->Color4ub( 255, 255, 255, 255 );
}

static void ZH_Color( const int *a, const int *b, float f, float flash, float alpha )
{
	int c[3];
	for( int i = 0; i < 3; i++ )
		c[i] = ZH_Mix( ZH_Mix( a[i], b[i], f ), 255, flash );
	// Color4ub ignores the alpha in Xash, Color4f does not (kRenderTransAlpha)
	gEngfuncs.pTriAPI->Color4f( c[0] / 255.0f, c[1] / 255.0f, c[2] / 255.0f, s_flAlpha * max( 0.0f, min( alpha, 1.0f )));
}

// HUD units, x of the upper and of the lower edge
static void ZH_Quad( float top0, float top1, float bottom0, float bottom1, float y0, float y1 )
{
	const float kx = (float)TrueWidth / ScreenWidth, ky = (float)TrueHeight / ScreenHeight;
	triangleapi_t *tri = gEngfuncs.pTriAPI;

	tri->Begin( TRI_QUADS );
	tri->TexCoord2f( 0, 0 ); tri->Vertex3f( top0 * kx, y0 * ky, 0 );
	tri->TexCoord2f( 0, 1 ); tri->Vertex3f( bottom0 * kx, y1 * ky, 0 );
	tri->TexCoord2f( 1, 1 ); tri->Vertex3f( bottom1 * kx, y1 * ky, 0 );
	tri->TexCoord2f( 1, 0 ); tri->Vertex3f( top1 * kx, y0 * ky, 0 );
	tri->End();
}

// slanted bar in "count" pieces, dir -1 = from the right to the left
static void ZH_Slant( float x, float y, float w, float h, int count, float part, float lean, int dir, const int *from, const int *to, float flash )
{
	const float gap = max( 1.0f, h * 0.22f );
	const float one = ( w + gap ) / count;

	for( int i = 0; i < count; i++ )
	{
		const float a = i * one, b = a + one - gap;
		const float lit = max( 0.0f, min( part * count - i, 1.0f ));
		const float m = a + ( b - a ) * lit;
		const float f = count > 1 ? (float)i / ( count - 1 ) : 1.0f;

		ZH_Color( s_back, s_white, 0.22f, 0.0f, 1.0f );
		if( dir > 0 ) ZH_Quad( x + a + lean, x + b + lean, x + a, x + b, y, y + h );
		else          ZH_Quad( x + w - a - lean, x + w - b - lean, x + w - a, x + w - b, y, y + h );
		if( lit <= 0.0f )
			continue;

		// two tones: light upper half
		for( int half = 0; half < 2; half++ )
		{
			const float y0 = y + h * 0.5f * half, y1 = y0 + h * 0.5f;
			const float l0 = lean * ( 1.0f - 0.5f * half ), l1 = l0 - lean * 0.5f;
			ZH_Color( from, to, f, half ? flash : flash + ( 1.0f - flash ) * 0.28f, 0.96f );
			if( dir > 0 ) ZH_Quad( x + a + l0, x + m + l0, x + a + l1, x + m + l1, y0, y1 );
			else          ZH_Quad( x + w - a - l0, x + w - m - l0, x + w - a - l1, x + w - m - l1, y0, y1 );
		}
	}
}

// six corners: cut off at the four edges
static void ZH_Hex( float cx, float cy, float w, float h )
{
	const float in = w * 0.27f;
	ZH_Quad( cx - w * 0.5f + in, cx + w * 0.5f - in, cx - w * 0.5f, cx + w * 0.5f, cy - h * 0.5f, cy );
	ZH_Quad( cx - w * 0.5f, cx + w * 0.5f, cx - w * 0.5f + in, cx + w * 0.5f - in, cy, cy + h * 0.5f );
}

static void ZH_Badge( float cx, float cy, float size, const zhero_t &z )
{
	if( z.since >= 0.0f && z.since < 0.6f ) // wave on a new level
	{
		const float t = z.since / 0.6f;
		ZH_Color( z.col, z.col, 0.0f, 0.3f, 0.55f * ( 1.0f - t ));
		ZH_Hex( cx, cy, size * ( 1.15f + 0.8f * t ), size * ( 1.0f + 0.8f * t ));
	}
	ZH_Color( s_back, s_back, 0.0f, 0.0f, 1.0f );
	ZH_Hex( cx, cy, size * 1.15f, size );
	ZH_Color( z.col, z.col, 0.0f, z.flash, 1.0f );
	ZH_Hex( cx, cy, size * 1.03f, size * 0.90f );
	ZH_Color( z.dark, s_back, 0.55f, z.flash * 0.5f, 1.0f );
	ZH_Hex( cx, cy, size * 0.87f, size * 0.76f );
}

/* ---------------------------------------------------------------- the three looks */

// "th": height of the letters, align 0 left, 1 middle, 2 right; y = middle of the line
static void ZH_Label( float x, float y, const char *text, const int *col, float th, int align )
{
	const float scale = th / max( 1, gHUD.GetCharHeight( ));
	const float h = g_iMobileAPIVersion ? th : gHUD.GetCharHeight();
	if( align )
		x -= ZH_TextWidth( text, scale ) * ( align == 1 ? 0.5f : 1.0f );
	ZH_Text( (int)x, (int)( y - h * 0.5f ), text, col[0], col[1], col[2], scale );
}

static void ZH_BadgeText( float cx, float cy, float size, const char *level )
{
	ZH_Label( cx, cy - size * 0.21f, "LV", s_white, size * 0.22f, 1 );
	ZH_Label( cx, cy + size * 0.08f, level, s_white, size * 0.46f, 1 );
}

static void ZH_LevelUp( float cx, float y, float u, const zhero_t &z )
{
	if( z.since < 0.0f || z.since > 1.2f )
		return;
	// the letters are added to the picture: they need something dark behind them
	const float ty = y - u * ( 1.5f + 2.5f * min( 1.0f, z.since * 3.0f ));
	const int w = (int)( ZH_TextWidth( "LEVEL UP!", u * 3.4f / max( 1, gHUD.GetCharHeight( ))) + u * 3.0f );
	ZH_Fill( (int)( cx - w * 0.5f ), (int)( ty - u * 2.0f ), w, (int)( u * 4.0f ), 0, 0, 0, 170 );
	ZH_Label( cx, ty, "LEVEL UP!", s_atkFrom, u * 3.4f, 1 );
}

static void ZH_StyleBadge( const zhero_t &z, float cx, float y, float u )
{
	const float w = u * 56.0f, h = u * 9.4f, size = u * 10.4f;
	const float x = max( 0.0f, min( cx - w * 0.5f, ScreenWidth - w ));
	y = max( u, min( y, ScreenHeight - h - u * 0.5f ));
	const float bx = x + size * 0.56f, by = y + h * 0.5f;      // badge
	const float x0 = x + size * 1.22f, barW = w - size * 1.22f - u * 2.2f;
	char num[16], atk[24];
	snprintf( num, sizeof( num ), "%d", z.level );
	snprintf( atk, sizeof( atk ), "ATK %d%%", z.attack );

	if( !ZH_Begin( ))
		return;
	// back, fades out to the right
	const int slices = 12;
	for( int i = 0; i < slices; i++ )
	{
		const float a = bx + ( x + w - bx ) * i / slices, b = bx + ( x + w - bx ) * ( i + 1 ) / slices;
		ZH_Color( z.dark, s_back, 0.72f, 0.0f, 1.0f);
		ZH_Quad( a + u, b + u, a, b, y + u * 0.4f, y + h - u * 0.4f );
	}
	ZH_Slant( x0, y + u * 4.1f, barW, u * 2.1f, z.maxLevel, z.level01, u * 0.8f, 1, z.dark, z.col, z.flash );
	ZH_Slant( x0 - u * 0.55f, y + u * 6.9f, barW, u * 1.1f, 1, z.attack01, u * 0.4f, 1, s_atkTo, s_atkFrom, z.flash );
	ZH_Badge( bx, by, size, z );
	ZH_End();

	ZH_BadgeText( bx, by, size, num );
	ZH_Label( x0 + u, y + u * 2.2f, z.name, z.col, u * 2.9f, 0 );
	ZH_Label( x0 + barW, y + u * 2.2f, atk, s_atkFrom, u * 2.9f, 2 );
	ZH_LevelUp( x0 + barW * 0.5f, y, u, z );
}

static void ZH_StyleClassic( const zhero_t &z, float cx, float y, float u )
{
	const float w = u * 84.0f, h = u * 5.2f;
	const int x = (int)max( 0.0f, min( cx - w * 0.5f, ScreenWidth - w ));
	y = max( 0.0f, min( y, ScreenHeight - h ));
	const float my = y + h * 0.5f, th = u * 2.9f;
	const int line = max( 1, (int)( u * 0.2f ));
	char num[24], atk[16];
	snprintf( num, sizeof( num ), "LV %d/%d", z.level, z.maxLevel );
	snprintf( atk, sizeof( atk ), "%d%%", z.attack );

	ZH_Fill( x, (int)y, (int)w, (int)h, 0, 0, 0, 165 );
	ZH_Fill( x, (int)y, (int)w, line, s_amber[0], s_amber[1], s_amber[2], 150 );
	ZH_Fill( x, (int)( y + h ) - line, (int)w, line, s_amber[0], s_amber[1], s_amber[2], 150 );
	ZH_Fill( (int)( x + u * 19.0f ), (int)( y + u ), line, (int)( h - u * 2.0f ), s_amber[0], s_amber[1], s_amber[2], 90 );
	ZH_Fill( (int)( x + u * 64.0f ), (int)( y + u ), line, (int)( h - u * 2.0f ), s_amber[0], s_amber[1], s_amber[2], 90 );

	ZH_Label( x + u * 9.5f, my, z.name, z.col, th, 1 );
	ZH_Label( x + u * 20.8f, my, num, s_amber, th, 0 );

	const int bx = (int)( x + u * 34.0f ), bw = (int)( u * 28.0f ), bh = max( 3, (int)( u * 1.7f )), by = (int)( my - bh * 0.5f );
	ZH_Fill( bx, by, bw, bh, 255, 176, 48, 45 );
	ZH_Fill( bx, by, (int)( bw * z.level01 ), bh, ZH_Mix( 255, 255, z.flash ), ZH_Mix( 176, 255, z.flash ), ZH_Mix( 48, 255, z.flash ), 235 );
	for( int i = 1; i < z.maxLevel; i++ )
		ZH_Fill( bx + bw * i / z.maxLevel, by, line, bh, 0, 0, 0, 220 );

	ZH_Label( x + u * 66.0f, my, "ATK", s_amber, th, 0 );
	ZH_Label( x + w - u * 1.8f, my, atk, s_white, th, 2 );
	ZH_LevelUp( x + w * 0.5f, y, u, z );
}

static void ZH_StyleWings( const zhero_t &z, float cx, float y, float u )
{
	const float size = u * 9.6f, wing = u * 27.0f, w = wing * 2.0f + size * 1.3f, h = size;
	cx = max( w * 0.5f, min( cx, ScreenWidth - w * 0.5f ));
	y = max( u, min( y, ScreenHeight - h - u ));
	const float my = y + h * 0.5f, left = cx - w * 0.5f, right = cx + size * 0.65f;
	char num[16], text[24], atk[16];
	snprintf( num, sizeof( num ), "%d", z.level );
	if( z.level >= z.maxLevel )
		snprintf( text, sizeof( text ), "MAX" );
	else
		snprintf( text, sizeof( text ), "%d/%d", z.level, z.maxLevel );
	snprintf( atk, sizeof( atk ), "%d%%", z.attack );

	if( !ZH_Begin( ))
		return;
	// dark behind the text, strong at the badge and gone at the ends
	for( int i = 0; i < 12; i++ )
	{
		const float a = i / 12.0f * ( w * 0.5f + u ), b = ( i + 1 ) / 12.0f * ( w * 0.5f + u );
		ZH_Color( s_back, s_back, 0.0f, 0.0f, 1.0f );
		ZH_Quad( cx + a, cx + b, cx + a, cx + b, my - u * 4.0f, my + u * 2.5f );
		ZH_Quad( cx - b, cx - a, cx - b, cx - a, my - u * 4.0f, my + u * 2.5f );
	}
	ZH_Slant( left, my, wing, u * 1.9f, z.maxLevel, z.level01, u * 0.9f, -1, z.dark, z.col, z.flash );
	ZH_Slant( right, my, wing, u * 1.9f, z.maxLevel, z.attack01, u * 0.9f, 1, s_atkTo, s_atkFrom, z.flash );
	ZH_Badge( cx, my, size, z );
	ZH_End();

	ZH_BadgeText( cx, my, size, num );
	ZH_Label( left + wing - u, my - u * 2.0f, z.name, z.col, u * 2.9f, 2 );
	ZH_Label( left, my - u * 2.0f, text, s_white, u * 2.5f, 0 );
	ZH_Label( right + u, my - u * 2.0f, "ATK", s_atkFrom, u * 2.9f, 0 );
	ZH_Label( right + wing, my - u * 2.0f, atk, s_white, u * 2.9f, 2 );
	ZH_LevelUp( cx, y, u, z );
}

static float ZH_Slide( float now, float target, float dt )
{
	const float step = dt * 6.0f;
	if( step >= 1.0f || fabs( target - now ) < 0.005f )
		return target;
	return now + ( target - now ) * step;
}

// hud_redraw.cpp, after the HUD
void ZScoreHud_Draw( bool over ); // zscore_hud.cpp
void ZSkillHud_Draw( void );      // zskill_hud.cpp

void ZHeroHud_Draw( float flTime )
{
	ZScoreHud_Draw( true ); // board of the zombie mode, over the bar of the spectators
	ZSkillHud_Draw(); // zombie skills, YOU WIN

	if( !s_pOn || !s_pOn->value )
		return;

	int role = 0, level = 0, maxLevel = 0, progress = 0, attack = 0;
	const char *data = gEngfuncs.PhysInfo_ValueForKey( "zhl" );
	const cl_entity_t *local = gEngfuncs.GetLocalPlayer();

	// zhud_move while the plugin shows nothing (countdown, dead): an example
	if(( !data || !data[0] || g_iUser1 ) && local && ZMove_Preview( ))
		data = "1 3 10 60 120";
	else if( g_iUser1 )
		data = NULL;

	if( !data || !data[0] || !local
		|| sscanf( data, "%d %d %d %d %d", &role, &level, &maxLevel, &progress, &attack ) != 5
		|| role < 1 || role > 4 || maxLevel < 2 || maxLevel > 50 )
	{
		s_iLastRole = 0;
		return;
	}

	level = max( 1, min( level, maxLevel ));
	progress = max( 0, min( progress, 100 ));
	attack = max( 0, min( attack, 9999 ));

	float lit = (float)level;
	if( level < maxLevel )
		lit += progress / 100.0f;

	// level 1 has one lit piece, the top level has all of them
	const float litAttack = max( 1.0f, min( 1.0f + ( attack - 100 ) / 10.0f, (float)maxLevel ));

	if( role != s_iLastRole || flTime < s_flLevelUp )
	{
		s_flShown = lit;
		s_flAttack = litAttack;
		s_flLevelUp = -10.0f;
	}
	else if( level > s_iLastLevel )
		s_flLevelUp = flTime;
	s_iLastRole = role;
	s_iLastLevel = level;

	s_flShown = ZH_Slide( s_flShown, lit, gHUD.m_flTimeDelta );
	s_flAttack = ZH_Slide( s_flAttack, litAttack, gHUD.m_flTimeDelta );

	float flash = 1.0f - ( flTime - s_flLevelUp ) / 0.8f;
	flash = max( 0.0f, min( flash, 1.0f )) * 0.8f;

	static const char *s_names[] = { "", "HUMAN", "HERO", "ZOMBIE", "ZOMBIE LORD" };
	static const int s_color[][3] = { { 0, 0, 0 }, { 70, 185, 255 }, { 255, 205, 60 }, { 255, 80, 70 }, { 90, 240, 90 } };
	static const int s_dark[][3]  = { { 0, 0, 0 }, { 30, 105, 200 }, { 205, 130, 20 }, { 165, 25, 25 }, { 25, 145, 45 } };
	s_flAlpha = max( 0.0f, min( s_pAlpha->value, 1.0f ));
	if( s_flAlpha <= 0.0f )
		return;
	const float size = max( 0.4f, min( s_pScale->value, 3.0f ));
	const float u = ScreenHeight * 0.01f * size; // the same look on wide and narrow screens

	zhero_t z;
	z.level = level;
	z.maxLevel = maxLevel;
	z.attack = attack;
	z.level01 = s_flShown / maxLevel;
	z.attack01 = s_flAttack / maxLevel;
	z.flash = flash;
	z.since = flTime - s_flLevelUp;
	z.name = s_names[role];
	z.col = s_color[role];
	z.dark = s_dark[role];

	const float x = ScreenWidth * s_pX->value, y = ScreenHeight * s_pY->value;
	const int style = (int)s_pStyle->value;
	if( style == 2 || !g_iXash )
		ZH_StyleClassic( z, x, y, u );
	else if( style == 3 )
		ZH_StyleWings( z, x, y, u );
	else
		ZH_StyleBadge( z, x, y, u );
}
