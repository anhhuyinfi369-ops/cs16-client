/*
zscore_hud.cpp -- board of the zombie mode at the top of the screen

  gas mask   HUMANS  |  2:02  |  ZOMBIES   biohazard
                8    | =====  |     8
                     ROUND 8 . Survive

The numbers are the living humans and zombies. The bar under the clock is the time that is
left. It takes the place of the stock clock (timer.cpp) and of the CrossFire board (cfl.cpp)
while a Zombie Plague game runs; everything comes from messages that the client already gets.

Console:
  hud_zscore 1         0 = off (old clock), 1 = in the zombie mode, 2 = always
  hud_zscore_count 0   0 = living players, 1 = rounds won
  hud_zscore_x 0.5     middle, fraction of the screen width
  hud_zscore_y 0       top, fraction of the screen height
  hud_zscore_scale 1   size
  hud_zscore_alpha 1   1 = solid, 0 = not visible
  hud_zscore_back 1    dark shade behind it, 0 = none
  zhud_move score ...  moves it (zcoin_hud.cpp)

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
#include "triangleapi.h"
#include "zscore_art.h"

// all places are in pixels of the drawing: 1530 x 272, x = 0 is the middle of the clock
#define ZS_W      1530.0f
#define ZS_H      290.0f
#define ZS_ART    88.0f   // height of a digit in the picture
#define ZS_TOP    70.0f   // y of the drawing at the top of the screen

bool ZMove_Preview( void ); // zcoin_hud.cpp

static cvar_t *s_pOn, *s_pCount, *s_pX, *s_pY, *s_pScale, *s_pAlpha, *s_pBack;
static int     s_iTex;
static float   s_flAlpha = 1.0f, s_flK = 1.0f, s_flX, s_flY; // size and place of the drawing now

static float s_flNextCount;
static int   s_iClock;                  // the last clock message: seconds
static float s_flClock;                 // and when it came
static bool  s_bNewClock;
static int   s_iBaseCT, s_iBaseT;       // rounds won before this one
static int   s_iRound;                  // counted here, the server does not tell the rounds that nobody won; 0 = not yet
static int   s_iWinsSeen;
static bool  s_bCountdown, s_bLooked;
static int   s_iFull;                   // seconds of a whole round
static int   s_iShown[2] = { -1, -1 };  // numbers, for the jump when they change
static float s_flChanged[2];

typedef struct { int r, g, b; } zscolor_t;
static const zscolor_t s_white = { 248, 247, 240 }, s_light = { 228, 228, 222 }, s_gray = { 168, 168, 166 };
static const zscolor_t s_orange = { 255, 92, 48 }, s_red = { 255, 64, 48 }, s_black = { 0, 0, 0 };

void ZScoreHud_Init( void )
{
	s_pOn    = CVAR_CREATE( "hud_zscore", "1", FCVAR_ARCHIVE );
	s_pCount = CVAR_CREATE( "hud_zscore_count", "0", FCVAR_ARCHIVE );
	s_pX     = CVAR_CREATE( "hud_zscore_x", "0.5", FCVAR_ARCHIVE );
	s_pY     = CVAR_CREATE( "hud_zscore_y", "0", FCVAR_ARCHIVE );
	s_pScale = CVAR_CREATE( "hud_zscore_scale", "1", FCVAR_ARCHIVE );
	s_pAlpha = CVAR_CREATE( "hud_zscore_alpha", "1", FCVAR_ARCHIVE );
	s_pBack  = CVAR_CREATE( "hud_zscore_back", "1", FCVAR_ARCHIVE );
}

void ZScoreHud_VidInit( void )
{
	s_iTex = 0;
	s_flNextCount = s_flClock = 0.0f;
	s_iClock = 0;
	s_bNewClock = true;
	s_iBaseCT = s_iBaseT = s_iFull = s_iRound = s_iWinsSeen = 0;
	s_bCountdown = s_bLooked = false;
	s_iShown[0] = s_iShown[1] = -1;
	s_flChanged[0] = s_flChanged[1] = -10.0f;
}

// from timer.cpp, message RoundTime
void ZScoreHud_Clock( int seconds )
{
	s_iClock = seconds;
	s_flClock = gHUD.m_flTime;
	s_bNewClock = true;
}

static bool ZScore_Key( const char *key )
{
	const char *value = gEngfuncs.PhysInfo_ValueForKey( key );
	return value && value[0];
}

// also for timer.cpp and cfl.cpp: they draw nothing then
bool ZScoreHud_Active( void )
{
	if( !s_pOn || !s_pOn->value || !g_iXash )
		return false;
	// keys of the plugins: zp_sub_hud_lord, zp_sub_zombie_hero, zombie_plague40
	return s_pOn->value >= 2.0f || ZScore_Key( "zwp" ) || ZScore_Key( "zhl" ) || ZScore_Key( "zcl" );
}

/* ---------------------------------------------------------------- drawing */

static void ZScore_Color( const zscolor_t &c, float alpha )
{
	// Color4ub ignores the alpha in Xash, Color4f does not (kRenderTransAlpha)
	gEngfuncs.pTriAPI->Color4f( c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, s_flAlpha * max( 0.0f, min( alpha, 1.0f )));
}

// lean: the upper edge is moved to the right
static void ZScore_Quad( int art, float x, float y, float w, float h, float lean )
{
	triangleapi_t *tri = gEngfuncs.pTriAPI;
	float u0 = s_art[art].x, u1 = u0 + s_art[art].w, v0 = s_art[art].y, v1 = v0 + s_art[art].h;

	if( art == ZS_WHITE ) // away from its edge
	{
		u0 += 3.0f; u1 -= 3.0f; v0 += 3.0f; v1 -= 3.0f;
	}
	u0 /= ZSCORE_ART_W; u1 /= ZSCORE_ART_W; v0 /= ZSCORE_ART_H; v1 /= ZSCORE_ART_H;

	x = s_flX + x * s_flK;
	y = s_flY + y * s_flK;
	w *= s_flK;
	h *= s_flK;
	lean *= s_flK;
	tri->Begin( TRI_QUADS );
	tri->TexCoord2f( u0, v0 ); tri->Vertex3f( x + lean, y, 0 );
	tri->TexCoord2f( u0, v1 ); tri->Vertex3f( x, y + h, 0 );
	tri->TexCoord2f( u1, v1 ); tri->Vertex3f( x + w, y + h, 0 );
	tri->TexCoord2f( u1, v0 ); tri->Vertex3f( x + w + lean, y, 0 );
	tri->End();
}

// with a soft dark copy, readable in front of a bright sky
static void ZScore_Art( int art, float x, float y, float w, float h, const zscolor_t &c, float alpha = 1.0f )
{
	ZScore_Color( s_black, 0.55f * alpha );
	ZScore_Quad( art, x + 3.0f, y + 3.0f, w, h, 0.0f );
	ZScore_Color( c, alpha );
	ZScore_Quad( art, x, y, w, h, 0.0f );
}

// a word, x = left edge, y = base line, k = size of the picture
static void ZScore_Word( int art, float x, float y, float k, const zscolor_t &c )
{
	ZScore_Art( art, x, y + s_art[art].oy * k, s_art[art].w * k, s_art[art].h * k, c );
}

static int ZScore_Glyph( char c )
{
	return c == ':' ? ZS_DIGIT_COLON : ZS_DIGIT_0 + ( c - '0' );
}

static float ZScore_NumWidth( const char *s, float h )
{
	float w = 0.0f;
	for( ; *s; s++ )
		w += s_art[ZScore_Glyph( *s )].step;
	return w * h / ZS_ART;
}

// x = left edge, y = base line, h = height of the digits
static void ZScore_Num( const char *s, float x, float y, float h, const zscolor_t &c )
{
	const float k = h / ZS_ART;
	for( ; *s; s++ )
	{
		const int art = ZScore_Glyph( *s );
		ZScore_Art( art, x + s_art[art].ox * k, y + s_art[art].oy * k, s_art[art].w * k, s_art[art].h * k, c );
		x += s_art[art].step * k;
	}
}

/* ---------------------------------------------------------------- numbers */

static bool ZScore_Countdown( void )
{
	const char *state = gEngfuncs.PhysInfo_ValueForKey( "zwp" ); // zp_sub_hud_lord
	if( state && state[0] )
		return state[0] == '1';
	return ( ZScore_Key( "zcl" ) && !ZScore_Key( "zhl" )) && !g_iUser1;
}

static void ZScore_Count( bool countdown, int *alive )
{
	alive[0] = alive[1] = 0;
	for( int i = 1; i <= MAX_PLAYERS; i++ )
	{
		if( !g_PlayerInfoList[i].name || !g_PlayerInfoList[i].name[0] || g_PlayerExtraInfo[i].dead )
			continue;
		if( g_PlayerExtraInfo[i].teamnumber == TEAM_CT )
			alive[0]++;
		else if( g_PlayerExtraInfo[i].teamnumber == TEAM_TERRORIST )
			alive[countdown ? 0 : 1]++; // everybody is human before the first zombie
	}
}

static void ZScore_Side( int side, int number, float x, float now )
{
	if( number != s_iShown[side] )
	{
		if( s_iShown[side] >= 0 )
			s_flChanged[side] = now;
		s_iShown[side] = number;
	}

	const float age = now - s_flChanged[side];
	const float pop = age >= 0.0f && age < 0.3f ? 1.0f - age / 0.3f : 0.0f;
	const float h = 104.0f * ( 1.0f + 0.25f * pop );
	char text[8];
	snprintf( text, sizeof( text ), "%d", max( 0, min( number, 999 )));
	ZScore_Num( text, x - ZScore_NumWidth( text, h ) * 0.5f, 274.0f + ( h - 104.0f ) * 0.5f, h, side ? s_orange : s_white );
}

// called twice in a frame: zdmg_hud.cpp (over = false, under the rest of the HUD) and zhero_hud.cpp (over = true).
// The bar of the spectators covers the board, so it is drawn over that bar; the table of the players stays on top
void ZScoreHud_Draw( bool over )
{
	const float now = gHUD.m_flTime;
	const bool table = gHUD.m_Scoreboard.m_bForceDraw || gHUD.m_Scoreboard.m_bShowscoresHeld;

	if( over != ( g_iUser1 != 0 && !table ))
		return;

	if( !ZScoreHud_Active( ) && !( g_iXash && s_pOn->value && ZMove_Preview( )))
		return;

	s_flAlpha = max( 0.0f, min( s_pAlpha->value, 1.0f ));
	if( s_flAlpha <= 0.0f )
		return;

	if( !s_iTex ) // "#": the picture is in the memory
		s_iTex = gRenderAPI.GL_LoadTexture( "#zscore_art.png", s_artPng, sizeof( s_artPng ), TF_CLAMP );
	if( !s_iTex )
		return;

	if( now >= s_flNextCount || s_flNextCount > now + 1.0f )
	{
		gHUD.m_Scoreboard.GetAllPlayersInfo();
		s_flNextCount = now + 0.5f;
	}

	// a clock message starts the round, the wins change at its end
	const int winsCT = gHUD.m_CFL.m_iWinsCT, winsT = gHUD.m_CFL.m_iWinsT;
	if( s_bNewClock || winsCT < s_iBaseCT || winsT < s_iBaseT )
	{
		s_bNewClock = false;
		s_iBaseCT = winsCT;
		s_iBaseT = winsT;
		s_iFull = max( s_iFull, s_iClock );
	}

	const bool countdown = ZScore_Countdown();
	if( winsCT + winsT < s_iWinsSeen ) // new game
		s_iRound = 0;
	s_iWinsSeen = winsCT + winsT;
	if( ZScore_Key( "zwp" ))
	{
		// every countdown after the first look is a new round
		if( countdown && !s_bCountdown && s_bLooked )
			s_iRound = ( s_iRound ? s_iRound : s_iBaseCT + s_iBaseT + 1 ) + 1;
		s_bCountdown = countdown;
		s_bLooked = true;
	}

	const float left = s_iClock > 0 ? max( 0.0f, s_iClock + s_flClock - now ) : 0.0f;

	int number[2];
	ZScore_Count( countdown, number );
	const bool humansGone = !countdown && number[0] == 0 && number[1] > 0;
	if( s_pCount->value )
	{
		number[0] = winsCT;
		number[1] = winsT;
	}

	// 38% of the width, less on narrow screens
	const float width = min( TrueWidth * 0.38f, TrueHeight * 0.83f ) * max( 0.3f, min( s_pScale->value, 3.0f ))
		* ( g_iUser1 ? 0.86f : 1.0f ); // the names of the teams stand beside it
	s_flK = width / ZS_W;
	const float half = min( width * 0.5f, TrueWidth * 0.5f );
	s_flX = max( half, min( TrueWidth * s_pX->value, TrueWidth - half ));
	s_flY = max( 0.0f, min( TrueHeight * s_pY->value, TrueHeight - ZS_H * s_flK )) - ZS_TOP * s_flK;

	triangleapi_t *tri = gEngfuncs.pTriAPI;
	tri->RenderMode( kRenderTransAlpha );
	tri->CullFace( TRI_NONE );
	tri->Brightness( 1 );
	gRenderAPI.GL_SelectTexture( 0 );
	gRenderAPI.GL_Bind( 0, s_iTex );

	if( s_pBack->value > 0.0f )
	{
		ZScore_Color( s_black, 0.62f * min( s_pBack->value, 1.0f ));
		ZScore_Quad( ZS_BACK, -900.0f, ZS_TOP, 1800.0f, 320.0f, 0.0f );
	}

	// icons
	const float ih = 168.0f, mw = ih * s_art[ZS_MASK].w / s_art[ZS_MASK].h, bw = ih * s_art[ZS_BIO].w / s_art[ZS_BIO].h;
	ZScore_Art( ZS_MASK, -664.0f - mw * 0.5f, 98.0f, mw, ih, s_white );
	ZScore_Art( ZS_BIO, 664.0f - bw * 0.5f, 98.0f, bw, ih, s_white );

	// names and numbers
	const float word = 1.28f;
	ZScore_Word( ZS_HUMANS, -416.0f - s_art[ZS_HUMANS].w * word * 0.5f, 124.0f, word, s_light );
	ZScore_Word( ZS_ZOMBIES, 416.0f - s_art[ZS_ZOMBIES].w * word * 0.5f, 124.0f, word, s_gray );
	ZScore_Side( 0, number[0], -416.0f, now );
	ZScore_Side( 1, number[1], 416.0f, now );

	// slanted lines
	ZScore_Color( s_gray, 0.65f );
	ZScore_Quad( ZS_WHITE, -282.0f, 98.0f, 4.0f, 127.0f, 32.0f );
	ZScore_Quad( ZS_WHITE, 246.0f, 98.0f, 4.0f, 127.0f, 32.0f );

	// clock, every digit in a place of the same width: it does not shake
	char text[16];
	const int seconds = (int)left;
	const zscolor_t &clock = seconds <= 20 && s_iClock > 0 && !countdown ? s_red : s_white;
	snprintf( text, sizeof( text ), "%d:%02d", min( seconds / 60, 99 ), seconds % 60 );
	{
		const float h = 118.0f, one = s_art[ZS_DIGIT_0].step * h / ZS_ART, colon = s_art[ZS_DIGIT_COLON].step * h / ZS_ART;
		float x = -(( strlen( text ) - 1 ) * one + colon ) * 0.5f;
		for( const char *c = text; *c; c++ )
		{
			const char part[2] = { *c, 0 };
			const float place = *c == ':' ? colon : one;
			ZScore_Num( part, x + ( place - ZScore_NumWidth( part, h )) * 0.5f, 219.0f, h, clock );
			x += place;
		}
	}

	// time left
	const float part = s_iFull > 0 ? min( left / s_iFull, 1.0f ) : 0.0f;
	ZScore_Color( s_black, 0.35f );
	ZScore_Quad( ZS_WHITE, -230.0f, 256.0f, 460.0f, 9.0f, 0.0f );
	ZScore_Color( s_white, 0.22f );
	ZScore_Quad( ZS_WHITE, -228.0f, 257.0f, 456.0f, 7.0f, 0.0f );
	if( part > 0.0f )
	{
		ZScore_Color( clock, 0.95f );
		ZScore_Quad( ZS_WHITE, -228.0f, 257.0f, 456.0f * part, 7.0f, 0.0f );
	}

	// ROUND 8 . Survive
	const char *hero = gEngfuncs.PhysInfo_ValueForKey( "zhl" ); // 3 and 4 = zombie
	int state = ZS_SURVIVE;
	const char *phase = gEngfuncs.PhysInfo_ValueForKey( "zwp" ); // 1 countdown, 0 game, 2 humans, 3 zombies, 4 nobody won
	const char end = phase ? phase[0] : 0;
	if( end == '2' )                      state = ZS_HWIN;
	else if( end == '3' || humansGone )   state = ZS_ZWIN;
	else if( end == '4' )                 state = ZS_DRAW;
	else if( countdown )                  state = ZS_READY;
	else if( s_iClock > 0 && left <= 0.0f ) state = ZS_TIMEUP;
	else if( hero && ( hero[0] == '3' || hero[0] == '4' ) && !g_iUser1 ) state = ZS_INFECT;

	snprintf( text, sizeof( text ), "%d", min( s_iRound ? s_iRound : s_iBaseCT + s_iBaseT + 1, 999 ));
	const float dh = 34.0f, gap = 11.0f, dot = 11.0f, space = 26.0f, small = 1.25f;
	const float w0 = s_art[ZS_ROUND].w * small, w1 = ZScore_NumWidth( text, dh ), w2 = s_art[state].w * small;
	float x = -( w0 + gap + w1 + space + dot + space + w2 ) * 0.5f;
	ZScore_Word( ZS_ROUND, x, 336.0f, small, s_gray );
	x += w0 + gap;
	ZScore_Num( text, x, 336.0f, dh, s_gray );
	x += w1 + space;
	ZScore_Art( ZS_DOT, x, 314.0f, dot, dot, s_light );
	x += dot + space;
	ZScore_Word( state, x, 336.0f, small, s_light );

	tri->RenderMode( kRenderNormal );
	tri->Color4ub( 255, 255, 255, 255 );
}
