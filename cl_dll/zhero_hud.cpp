/*
zhero_hud.cpp -- level bar and attack bar of the Zombie Hero plugin

The AMXX plugin zp_sub_zombie_hero sends its numbers with the physinfo key "zhl":
  "<role> <level> <max level> <progress %> <attack %>"
  role: 1 human, 2 hero, 3 zombie, 4 zombie lord
The key is empty outside a Zombie Hero round, then nothing is drawn.

This draws, at the bottom in the middle:
  * the role and "LV 3/10"
  * LV  bar: one box per level, the next box fills up with the damage dealt (humans)
  * ATK bar: attack power, 100% (level 1) to 100 + 10 * (max level - 1) %
Both bars light up for a moment on a new level.

Console:
  cl_zhud 1/0          enable / disable (0: the plugin shows its old text line). It is
                       a userinfo cvar, so the plugin knows that we draw the bars.
  hud_zhero_x 0.5      middle of the panel, fraction of the screen width
  hud_zhero_y 0.80     top of the panel, fraction of the screen height
  hud_zhero_scale 1    size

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

static cvar_t *s_pOn, *s_pX, *s_pY, *s_pScale;

static int   s_iLastRole, s_iLastLevel;
static float s_flLevelUp = -10.0f; // time of the last new level
static float s_flShown;            // the bars slide to the new value
static float s_flAttack;

// from hud.cpp (CHud::Init): the server must know cl_zhud from the connect on
void ZHeroHud_Init( void )
{
	s_pOn    = CVAR_CREATE( "cl_zhud", "1", FCVAR_ARCHIVE | FCVAR_USERINFO );
	s_pX     = CVAR_CREATE( "hud_zhero_x", "0.5", FCVAR_ARCHIVE );
	s_pY     = CVAR_CREATE( "hud_zhero_y", "0.80", FCVAR_ARCHIVE );
	s_pScale = CVAR_CREATE( "hud_zhero_scale", "1", FCVAR_ARCHIVE );
}

// text with the scaled font of the touch buttons (same way as respawn_hud.cpp)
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

// a row of boxes, "filled" of them (with a fraction) are lit
static void ZH_Boxes( int x, int y, int w, int h, int count, float filled, const int *from, const int *to, float flash )
{
	const int gap = max( 1, h / 5 );

	for( int i = 0; i < count; i++ )
	{
		// from the total width, so the rounding does not add up
		const int x0 = x + ( w + gap ) * i / count;
		const int x1 = x + ( w + gap ) * ( i + 1 ) / count - gap;
		if( x1 <= x0 )
			continue;

		FillRGBABlend( x0, y, x1 - x0, h, 70, 74, 80, 130 );

		float part = filled - i;
		if( part <= 0.0f )
			continue;
		if( part > 1.0f )
			part = 1.0f;

		const float f = count > 1 ? (float)i / ( count - 1 ) : 1.0f;
		const int r = ZH_Mix( ZH_Mix( from[0], to[0], f ), 255, flash );
		const int g = ZH_Mix( ZH_Mix( from[1], to[1], f ), 255, flash );
		const int b = ZH_Mix( ZH_Mix( from[2], to[2], f ), 255, flash );
		const int lit = max( 1, (int)(( x1 - x0 ) * part + 0.5f ));

		FillRGBABlend( x0, y, lit, h, r, g, b, 235 );
		// light edge on top
		FillRGBABlend( x0, y, lit, max( 1, h / 4 ), 255, 255, 255, 60 );
	}
}

static float ZH_Slide( float now, float target, float dt )
{
	const float step = dt * 6.0f;
	if( step >= 1.0f || fabs( target - now ) < 0.005f )
		return target;
	return now + ( target - now ) * step;
}

// hud_redraw.cpp, after the HUD
void ZHeroHud_Draw( float flTime )
{
	if( !s_pOn || !s_pOn->value )
		return;

	int role = 0, level = 0, maxLevel = 0, progress = 0, attack = 0;
	const char *data = gEngfuncs.PhysInfo_ValueForKey( "zhl" );
	const cl_entity_t *local = gEngfuncs.GetLocalPlayer();

	if( !data || !data[0] || g_iUser1 || !local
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

	const int maxAttack = 100 + 10 * ( maxLevel - 1 );
	// 10% = level 1 has one lit box, the top level has all of them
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
	static const int s_atkFrom[3] = { 255, 190, 50 }, s_atkTo[3] = { 255, 60, 30 };
	const int *col = s_color[role];

	// layout, from the height of the screen: the same look on wide and narrow screens
	float size = s_pScale->value;
	size = max( 0.4f, min( size, 3.0f ));
	const float u = ScreenHeight * 0.01f * size;
	const float textScale = u * 2.9f / gHUD.GetCharHeight();
	const int textH = g_iMobileAPIVersion ? (int)( u * 2.9f ) : gHUD.GetCharHeight();

	const int pad = max( 2, (int)( u * 0.9f ));
	const int rowH = max( textH, (int)( u * 1.5f )) + max( 1, (int)( u * 0.5f ));
	const int barH = max( 3, (int)( u * 1.5f ));

	char num[32], atk[32];
	snprintf( num, sizeof( num ), "%d/%d", level, maxLevel );
	snprintf( atk, sizeof( atk ), "%d%%", attack );
	// room for the longest texts, so the panel keeps its width
	char widestNum[32], widestAtk[32];
	snprintf( widestNum, sizeof( widestNum ), "%d/%d", maxLevel, maxLevel );
	snprintf( widestAtk, sizeof( widestAtk ), "%d%%", max( maxAttack, attack ));

	const int labelW = max( ZH_TextWidth( "ATK", textScale ), ZH_TextWidth( "LV", textScale )) + pad;
	const int valueW = max( ZH_TextWidth( widestAtk, textScale ), ZH_TextWidth( widestNum, textScale )) + pad;
	const int barW = (int)( u * 36.0f );
	const int w = pad + labelW + barW + valueW + pad;
	const int h = pad + rowH * 3 + pad / 2;

	int x = (int)( ScreenWidth * s_pX->value ) - w / 2;
	int y = (int)( ScreenHeight * s_pY->value );
	x = max( 0, min( x, ScreenWidth - w ));
	y = max( 0, min( y, ScreenHeight - h ));

	FillRGBABlend( x, y, w, h, 8, 10, 14, 120 );
	FillRGBABlend( x, y, w, max( 1, (int)( u * 0.35f )), col[0], col[1], col[2], 220 );

	int ty = y + pad;
	ZH_Text( x + w / 2 - ZH_TextWidth( s_names[role], textScale ) / 2, ty, s_names[role], col[0], col[1], col[2], textScale );
	ty += rowH;

	const int bx = x + pad + labelW;
	const int by = ( textH - barH ) / 2;

	ZH_Text( x + pad, ty, "LV", 235, 235, 235, textScale );
	ZH_Boxes( bx, ty + by, barW, barH, maxLevel, s_flShown, s_dark[role], col, flash );
	ZH_Text( bx + barW + pad, ty, num, 235, 235, 235, textScale );
	ty += rowH;

	ZH_Text( x + pad, ty, "ATK", 235, 235, 235, textScale );
	ZH_Boxes( bx, ty + by, barW, barH, maxLevel, s_flAttack, s_atkFrom, s_atkTo, flash );
	ZH_Text( bx + barW + pad, ty, atk, 255, 200, 90, textScale );
}
