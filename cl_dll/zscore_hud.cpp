/*
zscore_hud.cpp -- board at the top of the screen + health, armor and ammo in the same look

  gas mask   HUMANS  |  2:02  |  ZOMBIES   biohazard
                8    | =====  |     8
                     ROUND 8 . Survive

Zombie mode: the numbers are the living humans and zombies, the bar is the time that is left.
Team deathmatch: kills of the CTs and of the Ts, "First to 50".
Deathmatch: your kills and those of the leader (of the second one while you lead), your rank.
Without a time limit the clock of the last two counts up and the bar shows how near the best
one is to the kill limit. Other games (hud_zscore 2): rounds won by the two teams.
It takes the place of the stock clock (timer.cpp) and of the CrossFire board (cfl.cpp).
The deathmatch modes are known from the server cvars (mp_freeforall, mp_round_infinite,
mp_gm_teamfrags): they can only be read on the device that runs the game (Create Server).

Pictures: cstrike/resource/hud/*.png (or .tga, .bmp), any size, see s_file. White ones are coloured
by the HUD. font.png holds the digits and words: its layout must stay. A missing file is
replaced by the picture in zscore_art.h.

Console:
  zscore_reload        read the picture files again
  hud_zscore 1         0 = off (old clock), 1 = zombie mode, TDM and DM, 2 = always
  hud_zscore_count 0   zombie mode: 0 = living players, 1 = rounds won
  hud_zscore_x 0.5     middle, fraction of the screen width
  hud_zscore_y 0       top, fraction of the screen height
  hud_zscore_scale 1   size
  hud_zscore_alpha 1   1 = solid, 0 = not visible
  hud_zscore_back 1    dark shade behind it, 0 = none
  hud_zvital 1         health, armor and ammo in this look, 0 = the old ones
  hud_zvital_scale 1   size of both
  hud_zvital_hp_scale 1, hud_zvital_ammo_scale 1   size of each, on top of hud_zvital_scale
  hud_zvital_hp_x 0.01, _hp_y 0.985      lower left corner of health + armor
  hud_zvital_ammo_x 0.99, _ammo_y 0.985  lower right corner of the ammo
  hud_zmoney 1          money under the minimap in the same look, 0 = the old one
  hud_zmoney_x 0.01, hud_zmoney_y -1  upper left corner, y -1 = right under the minimap
  hud_zmoney_scale 1, hud_zmoney_alpha 1   (picture: resource/hud/money.png)
  hud_zvital_hp_alpha 1, hud_zvital_ammo_alpha 1
  zhud_move score|hp|ammo ...  moves them (zcoin_hud.cpp)

This program is free software; you can redistribute it and/or modify it
under the terms of the GNU General Public License as published by the
Free Software Foundation; either version 2 of the License, or (at
your option) any later version.
*/

#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

#include "hud.h"
#include "cl_util.h"
#include "triangleapi.h"
#include "zscore_art.h"
#include "zmoney_art.h"

#if !defined( ZSCORE_ART_VERSION ) || ZSCORE_ART_VERSION != 2
#error zscore_art.h is an old copy: take the one that came in the same zip as this file
#endif

// all places are in pixels of the drawing: 1530 x 272, x = 0 is the middle of the clock
#define ZS_W      1530.0f
#define ZS_H      290.0f
#define ZS_ART    88.0f   // height of a digit in the picture
#define ZS_TOP    70.0f   // y of the drawing at the top of the screen

bool ZMove_Preview( void ); // zcoin_hud.cpp

enum { MODE_ZOMBIE, MODE_TEAM, MODE_SOLO, MODE_ROUNDS };

static cvar_t *s_pMoney, *s_pMoneyX, *s_pMoneyY, *s_pMoneyScale, *s_pMoneyAlpha;
static int     s_iMoneyTex, s_iMoneyIcon;
static float   s_flMoneyAspect = 1.0f;
static cvar_t *s_pVital, *s_pVitalScale, *s_pHpX, *s_pHpY, *s_pHpAlpha, *s_pHpScale, *s_pAmmoX, *s_pAmmoY, *s_pAmmoAlpha, *s_pAmmoScale;
// of the server, NULL when it runs on another device
static cvar_t *s_pFFA, *s_pInfinite, *s_pTeamFrags, *s_pFragLimit, *s_pTimeLimit, *s_pTimeLeft, *s_pKnives, *s_pRandomGuns;
static float   s_flMatch;               // start of the deathmatch, for the clock that counts up
static int     s_iKills;                // all kills, less = new game

static cvar_t *s_pOn, *s_pCount, *s_pX, *s_pY, *s_pScale, *s_pAlpha, *s_pBack;
static int     s_iTex;                  // digits and words: font.png or the built-in picture
static int     s_iBuiltIn;              // the built-in picture

static struct { const char *name; int art, tex; float aspect; } s_file[] =
{
	{ "human",  ZS_MASK },   { "zombie", ZS_BIO },    { "ct",   ZS_CTICON }, { "t", ZS_TICON },
	{ "you",    ZS_YOUICON }, { "leader", ZS_CROWN }, { "health", ZS_CROSS }, { "armor", ZS_SHIELD },
	{ "ammo",   ZS_BULLETS },
};
#define ZS_FILES (int)( sizeof( s_file ) / sizeof( s_file[0] ))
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

static void ZVital_Reset( void );

static void ZScore_Forget( void )
{
	s_iTex = s_iBuiltIn = s_iMoneyTex = s_iMoneyIcon = 0;
	for( int i = 0; i < ZS_FILES; i++ )
		s_file[i].tex = 0;
}

static void ZScore_Reload_f( void )
{
	if( !g_iXash )
		return;
	if( s_iTex )
		gRenderAPI.GL_FreeTexture( s_iTex );
	if( s_iBuiltIn && s_iBuiltIn != s_iTex )
		gRenderAPI.GL_FreeTexture( s_iBuiltIn );
	if( s_iMoneyTex )
		gRenderAPI.GL_FreeTexture( s_iMoneyTex );
	if( s_iMoneyIcon )
		gRenderAPI.GL_FreeTexture( s_iMoneyIcon );
	for( int i = 0; i < ZS_FILES; i++ )
	{
		if( s_file[i].tex )
			gRenderAPI.GL_FreeTexture( s_file[i].tex );
	}
	ZScore_Forget(); // the next frame loads them
}

void ZScoreHud_Init( void )
{
	s_pOn    = CVAR_CREATE( "hud_zscore", "1", FCVAR_ARCHIVE );
	s_pCount = CVAR_CREATE( "hud_zscore_count", "0", FCVAR_ARCHIVE );
	s_pX     = CVAR_CREATE( "hud_zscore_x", "0.5", FCVAR_ARCHIVE );
	s_pY     = CVAR_CREATE( "hud_zscore_y", "0", FCVAR_ARCHIVE );
	s_pScale = CVAR_CREATE( "hud_zscore_scale", "1", FCVAR_ARCHIVE );
	s_pAlpha = CVAR_CREATE( "hud_zscore_alpha", "1", FCVAR_ARCHIVE );
	s_pBack  = CVAR_CREATE( "hud_zscore_back", "1", FCVAR_ARCHIVE );

	gEngfuncs.pfnAddCommand( "zscore_reload", ZScore_Reload_f );

	s_pVital      = CVAR_CREATE( "hud_zvital", "1", FCVAR_ARCHIVE );
	s_pVitalScale = CVAR_CREATE( "hud_zvital_scale", "1", FCVAR_ARCHIVE );
	s_pHpX        = CVAR_CREATE( "hud_zvital_hp_x", "0.01", FCVAR_ARCHIVE );
	s_pHpY        = CVAR_CREATE( "hud_zvital_hp_y", "0.985", FCVAR_ARCHIVE );
	s_pHpAlpha    = CVAR_CREATE( "hud_zvital_hp_alpha", "1", FCVAR_ARCHIVE );
	s_pHpScale    = CVAR_CREATE( "hud_zvital_hp_scale", "1", FCVAR_ARCHIVE );
	s_pAmmoX      = CVAR_CREATE( "hud_zvital_ammo_x", "0.99", FCVAR_ARCHIVE );
	s_pAmmoY      = CVAR_CREATE( "hud_zvital_ammo_y", "0.985", FCVAR_ARCHIVE );
	s_pAmmoAlpha  = CVAR_CREATE( "hud_zvital_ammo_alpha", "1", FCVAR_ARCHIVE );
	s_pAmmoScale  = CVAR_CREATE( "hud_zvital_ammo_scale", "1", FCVAR_ARCHIVE );
	s_pMoney      = CVAR_CREATE( "hud_zmoney", "1", FCVAR_ARCHIVE );
	s_pMoneyX     = CVAR_CREATE( "hud_zmoney_x", "0.01", FCVAR_ARCHIVE );
	s_pMoneyY     = CVAR_CREATE( "hud_zmoney_y", "-1", FCVAR_ARCHIVE );
	s_pMoneyScale = CVAR_CREATE( "hud_zmoney_scale", "1", FCVAR_ARCHIVE );
	s_pMoneyAlpha = CVAR_CREATE( "hud_zmoney_alpha", "1", FCVAR_ARCHIVE );
}

void ZScoreHud_VidInit( void )
{
	ZScore_Forget();
	s_flNextCount = s_flClock = 0.0f;
	s_iClock = 0;
	s_bNewClock = true;
	s_iBaseCT = s_iBaseT = s_iFull = s_iRound = s_iWinsSeen = 0;
	s_bCountdown = s_bLooked = false;
	s_iShown[0] = s_iShown[1] = -1;
	s_flChanged[0] = s_flChanged[1] = -10.0f;
	s_flMatch = 0.0f;
	s_iKills = 0;
	ZVital_Reset();

	// again on every map: they go away with the game library of the server
	s_pFFA        = gEngfuncs.pfnGetCvarPointer( "mp_freeforall" );
	s_pInfinite   = gEngfuncs.pfnGetCvarPointer( "mp_round_infinite" );
	s_pTeamFrags  = gEngfuncs.pfnGetCvarPointer( "mp_gm_teamfrags" );
	s_pFragLimit  = gEngfuncs.pfnGetCvarPointer( "mp_fraglimit" );
	s_pTimeLimit  = gEngfuncs.pfnGetCvarPointer( "mp_timelimit" );
	s_pTimeLeft   = gEngfuncs.pfnGetCvarPointer( "mp_timeleft" );
	s_pKnives     = gEngfuncs.pfnGetCvarPointer( "bot_knives_only" );
	s_pRandomGuns = gEngfuncs.pfnGetCvarPointer( "mp_default_weapons_random" );
}

static float ZScore_Cvar( const cvar_t *cvar )
{
	return cvar ? cvar->value : 0.0f;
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

static int ZScore_Mode( void )
{
	// keys of the plugins: zp_sub_hud_lord, zp_sub_zombie_hero, zombie_plague40
	if( ZScore_Key( "zwp" ) || ZScore_Key( "zhl" ) || ZScore_Key( "zcl" ))
		return MODE_ZOMBIE;
	if( ZScore_Cvar( s_pFFA ))
		return MODE_SOLO;
	if( ZScore_Cvar( s_pTeamFrags ) > 0.0f || ZScore_Cvar( s_pInfinite ))
		return MODE_TEAM;
	return MODE_ROUNDS;
}

// also for timer.cpp and cfl.cpp: they draw nothing then
bool ZScoreHud_Active( void )
{
	if( !s_pOn || !s_pOn->value || !g_iXash )
		return false;
	return s_pOn->value >= 2.0f || ZScore_Mode() != MODE_ROUNDS;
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
	return c == ':' ? ZS_DIGIT_COLON : c == '/' ? ZS_DIGIT_SLASH : ZS_DIGIT_0 + ( c - '0' );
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
	snprintf( text, sizeof( text ), "%d", max( 0, min( number, 9999 )));
	ZScore_Num( text, x - ZScore_NumWidth( text, h ) * 0.5f, 274.0f + ( h - 104.0f ) * 0.5f, h, side ? s_orange : s_white );
}

static bool ZScore_Load( void )
{
	if( s_iTex )
		return true;

	bool missing = false;
	for( int i = 0; i < ZS_FILES; i++ )
	{
		char name[64];
		snprintf( name, sizeof( name ), "resource/hud/%s", s_file[i].name );
		s_file[i].tex = gRenderAPI.GL_LoadTexture( name, NULL, 0, TF_CLAMP );
		const float w = s_file[i].tex ? (float)gRenderAPI.RenderGetParm( PARM_TEX_SRC_WIDTH, s_file[i].tex ) : 0.0f;
		const float h = s_file[i].tex ? (float)gRenderAPI.RenderGetParm( PARM_TEX_SRC_HEIGHT, s_file[i].tex ) : 0.0f;
		s_file[i].aspect = w > 0.0f && h > 0.0f ? w / h : 1.0f;
		if( !s_file[i].tex )
			missing = true;
	}
	s_iTex = gRenderAPI.GL_LoadTexture( "resource/hud/font", NULL, 0, TF_CLAMP );
	if( !s_iTex || missing ) // "#": the picture is in the memory
		s_iBuiltIn = gRenderAPI.GL_LoadTexture( "#zscore_art.png", s_artPng, sizeof( s_artPng ), TF_CLAMP );
	if( !s_iTex )
		s_iTex = s_iBuiltIn;
	return s_iTex != 0;
}

static void ZScore_Begin( void )
{
	gEngfuncs.pTriAPI->RenderMode( kRenderTransAlpha );
	gEngfuncs.pTriAPI->CullFace( TRI_NONE );
	gEngfuncs.pTriAPI->Brightness( 1 );
	gRenderAPI.GL_SelectTexture( 0 );
	gRenderAPI.GL_Bind( 0, s_iTex );
}

static void ZScore_End( void )
{
	gEngfuncs.pTriAPI->RenderMode( kRenderNormal );
	gEngfuncs.pTriAPI->Color4ub( 255, 255, 255, 255 );
}

static void ZScore_File( float x, float y, float w, float h )
{
	triangleapi_t *tri = gEngfuncs.pTriAPI;
	x = s_flX + x * s_flK;
	y = s_flY + y * s_flK;
	w *= s_flK;
	h *= s_flK;
	tri->Begin( TRI_QUADS );
	tri->TexCoord2f( 0, 0 ); tri->Vertex3f( x, y, 0 );
	tri->TexCoord2f( 0, 1 ); tri->Vertex3f( x, y + h, 0 );
	tri->TexCoord2f( 1, 1 ); tri->Vertex3f( x + w, y + h, 0 );
	tri->TexCoord2f( 1, 0 ); tri->Vertex3f( x + w, y, 0 );
	tri->End();
}

// a picture in the middle of a box, as large as it fits
static void ZScore_Icon( int art, float cx, float cy, float boxW, float boxH, const zscolor_t &c )
{
	int tex = 0;
	float aspect = s_art[art].w / s_art[art].h;
	for( int i = 0; i < ZS_FILES; i++ )
	{
		if( s_file[i].art == art && s_file[i].tex )
		{
			tex = s_file[i].tex;
			aspect = s_file[i].aspect;
		}
	}

	const float h = min( boxH, boxW / aspect ), w = h * aspect;
	const float x = cx - w * 0.5f, y = cy - h * 0.5f;
	gRenderAPI.GL_Bind( 0, tex ? tex : s_iBuiltIn );
	if( tex )
	{
		ZScore_Color( s_black, 0.55f );
		ZScore_File( x + 3.0f, y + 3.0f, w, h );
		ZScore_Color( c, 1.0f );
		ZScore_File( x, y, w, h );
	}
	else
		ZScore_Art( art, x, y, w, h, c );
	gRenderAPI.GL_Bind( 0, s_iTex );
}

// kills: [0] CT or the own ones, [1] T or the best other player
static void ZScore_Kills( bool solo, int *number, int *rank, int *players )
{
	const cl_entity_t *local = gEngfuncs.GetLocalPlayer();
	const int me = local ? local->index : 0;
	int all = 0;

	number[0] = number[1] = 0;
	*players = 0;
	*rank = 1;
	const int mine = me >= 1 && me <= MAX_PLAYERS ? g_PlayerExtraInfo[me].frags : 0;
	for( int i = 1; i <= MAX_PLAYERS; i++ )
	{
		const int team = g_PlayerExtraInfo[i].teamnumber, kills = g_PlayerExtraInfo[i].frags;
		if( !g_PlayerInfoList[i].name || !g_PlayerInfoList[i].name[0] || ( team != TEAM_CT && team != TEAM_TERRORIST ))
			continue;
		all += max( 0, kills );
		( *players )++;
		if( !solo )
			number[team == TEAM_CT ? 0 : 1] += kills;
		else if( i != me )
		{
			number[1] = max( number[1], kills );
			if( kills > mine )
				( *rank )++;
		}
	}
	if( solo )
		number[0] = mine;
	else if( ZScore_Cvar( s_pTeamFrags ) > 0.0f ) // the server counts them, also those of players that left
	{
		number[0] = gHUD.m_CFL.m_iWinsCT;
		number[1] = gHUD.m_CFL.m_iWinsT;
	}
	// a player that leaves takes some kills away, a new game all of them
	if( s_iKills > 0 && all == 0 )
		s_flMatch = gHUD.m_flTime;
	s_iKills = all;
}

// "12:34"
static float ZScore_TimeLeft( void )
{
	const char *text = s_pTimeLeft ? s_pTimeLeft->string : NULL;
	const char *colon = text ? strchr( text, ':' ) : NULL;
	return colon ? atoi( text ) * 60.0f + atoi( colon + 1 ) : 0.0f;
}

// called twice in a frame: zdmg_hud.cpp (over = false, under the rest of the HUD) and zhero_hud.cpp (over = true).
// The bar of the spectators covers the board, so it is drawn over that bar; the table of the players stays on top
void ZScoreHud_Draw( bool over )
{
	const float now = gHUD.m_flTime;
	const int mode = ZScore_Mode();
	const bool table = gHUD.m_Scoreboard.m_bForceDraw || gHUD.m_Scoreboard.m_bShowscoresHeld;

	if( over != ( g_iUser1 != 0 && !table ))
		return;

	if( !ZScoreHud_Active( ) && !( g_iXash && s_pOn->value && ZMove_Preview( )))
		return;

	s_flAlpha = max( 0.0f, min( s_pAlpha->value, 1.0f ));
	if( s_flAlpha <= 0.0f )
		return;

	if( !ZScore_Load( ))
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

	const bool countdown = mode == MODE_ZOMBIE && ZScore_Countdown();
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

	float left = s_iClock > 0 ? max( 0.0f, s_iClock + s_flClock - now ) : 0.0f;

	int number[2], rank = 1, players = 0, limit = 0;
	bool red = left <= 20.0f && s_iClock > 0 && !countdown;
	float part = s_iFull > 0 ? min( left / s_iFull, 1.0f ) : 0.0f;
	ZScore_Count( countdown, number );
	const bool humansGone = !countdown && number[0] == 0 && number[1] > 0;
	if( mode == MODE_ROUNDS || ( mode == MODE_ZOMBIE && s_pCount->value ))
	{
		number[0] = winsCT;
		number[1] = winsT;
	}
	else if( mode != MODE_ZOMBIE )
	{
		ZScore_Kills( mode == MODE_SOLO, number, &rank, &players );
		limit = (int)ZScore_Cvar( mode == MODE_SOLO ? s_pFragLimit : s_pTeamFrags );
		if( ZScore_Cvar( s_pTimeLimit ) > 0.0f )
		{
			left = ZScore_TimeLeft();
			part = min( left / ( s_pTimeLimit->value * 60.0f ), 1.0f );
			red = left <= 20.0f;
		}
		else
		{
			// no end: time since the start, the bar is the way to the kill limit
			if( s_flMatch > now )
				s_flMatch = 0.0f;
			left = now - s_flMatch;
			part = limit > 0 ? max( 0.0f, min( (float)max( number[0], number[1] ) / limit, 1.0f )) : 0.0f;
			red = false;
		}
	}

	// 38% of the width, less on narrow screens
	const float width = min( TrueWidth * 0.38f, TrueHeight * 0.83f ) * max( 0.3f, min( s_pScale->value, 3.0f ))
		* ( g_iUser1 ? 0.86f : 1.0f ); // the names of the teams stand beside it
	s_flK = width / ZS_W;
	const float half = min( width * 0.5f, TrueWidth * 0.5f );
	s_flX = max( half, min( TrueWidth * s_pX->value, TrueWidth - half ));
	s_flY = max( 0.0f, min( TrueHeight * s_pY->value, TrueHeight - ZS_H * s_flK )) - ZS_TOP * s_flK;

	ZScore_Begin();

	if( s_pBack->value > 0.0f )
	{
		ZScore_Color( s_black, 0.62f * min( s_pBack->value, 1.0f ));
		ZScore_Quad( ZS_BACK, -900.0f, ZS_TOP, 1800.0f, 320.0f, 0.0f );
		if( s_flY + ZS_TOP * s_flK > 1.0f ) // moved down: soft above too
			ZScore_Quad( ZS_BACK, -900.0f, ZS_TOP, 1800.0f, -90.0f, 0.0f );
	}

	// icons
	static const struct { int icon[2], name[2]; } s_side[] = // MODE_*
	{
		{ { ZS_MASK, ZS_BIO }, { ZS_HUMANS, ZS_ZOMBIES } },
		{ { ZS_CTICON, ZS_TICON }, { ZS_CTTEAM, ZS_TTEAM } },
		{ { ZS_YOUICON, ZS_CROWN }, { ZS_YOU, ZS_LEADER } },
		{ { ZS_CTICON, ZS_TICON }, { ZS_CTTEAM, ZS_TTEAM } },
	};
	const float ih = 168.0f;
	for( int i = 0; i < 2; i++ )
	{
		const int icon = s_side[mode].icon[i];
		ZScore_Icon( icon, i ? 664.0f : -664.0f, 98.0f + ih * 0.5f, 190.0f, icon == ZS_CROWN ? 132.0f : ih, s_white );
	}

	// names and numbers
	const float word = 1.28f;
	const int nameL = s_side[mode].name[0], nameR = mode == MODE_SOLO && number[0] > number[1] ? ZS_SECOND : s_side[mode].name[1];
	ZScore_Word( nameL, -416.0f - s_art[nameL].w * word * 0.5f, 124.0f, word, s_light );
	ZScore_Word( nameR, 416.0f - s_art[nameR].w * word * 0.5f, 124.0f, word, s_gray );
	ZScore_Side( 0, number[0], -416.0f, now );
	ZScore_Side( 1, number[1], 416.0f, now );

	// slanted lines
	ZScore_Color( s_gray, 0.65f );
	ZScore_Quad( ZS_WHITE, -282.0f, 98.0f, 4.0f, 127.0f, 32.0f );
	ZScore_Quad( ZS_WHITE, 246.0f, 98.0f, 4.0f, 127.0f, 32.0f );

	// clock, every digit in a place of the same width: it does not shake
	char text[16];
	const int seconds = (int)left;
	const zscolor_t &clock = red ? s_red : s_white;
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
	ZScore_Color( s_black, 0.35f );
	ZScore_Quad( ZS_WHITE, -230.0f, 256.0f, 460.0f, 9.0f, 0.0f );
	ZScore_Color( s_white, 0.22f );
	ZScore_Quad( ZS_WHITE, -228.0f, 257.0f, 456.0f, 7.0f, 0.0f );
	if( part > 0.0f )
	{
		ZScore_Color( clock, 0.95f );
		ZScore_Quad( ZS_WHITE, -228.0f, 257.0f, 456.0f * part, 7.0f, 0.0f );
	}

	// ROUND 8 . Survive   TDM . First to 50   RANK 2/12 . First to 30
	int head = ZS_ROUND;
	char tail[8] = "";
	const char *hero = gEngfuncs.PhysInfo_ValueForKey( "zhl" ); // 3 and 4 = zombie
	int state = ZS_SURVIVE;
	const char *phase = gEngfuncs.PhysInfo_ValueForKey( "zwp" ); // 1 countdown, 0 game, 2 humans, 3 zombies, 4 nobody won
	const char end = phase ? phase[0] : 0;
	if( mode == MODE_TEAM || mode == MODE_SOLO )
	{
		head = ZScore_Cvar( s_pKnives ) ? ZS_KNIFE : ZScore_Cvar( s_pRandomGuns ) ? ZS_GUNRANDOM : ZS_TDM;
		if( mode == MODE_SOLO )
			head = ZS_RANK;
		state = mode == MODE_SOLO ? ZS_DM : number[0] > number[1] ? ZS_CTLEAD : number[0] < number[1] ? ZS_TLEAD : ZS_TIED;
		if( limit > 0 )
		{
			state = ZS_FIRSTTO;
			snprintf( tail, sizeof( tail ), "%d", min( limit, 9999 ));
		}
	}
	else if( mode == MODE_ROUNDS )
		state = number[0] > number[1] ? ZS_CTLEAD : number[0] < number[1] ? ZS_TLEAD : ZS_TIED;
	else if( end == '2' )                 state = ZS_HWIN;
	else if( end == '3' || humansGone )   state = ZS_ZWIN;
	else if( end == '4' )                 state = ZS_DRAW;
	else if( countdown )                  state = ZS_READY;
	else if( s_iClock > 0 && left <= 0.0f ) state = ZS_TIMEUP;
	else if( hero && ( hero[0] == '3' || hero[0] == '4' ) && !g_iUser1 ) state = ZS_INFECT;

	snprintf( text, sizeof( text ), "%d", min( s_iRound ? s_iRound : s_iBaseCT + s_iBaseT + 1, 999 ));
	if( mode == MODE_TEAM )
		text[0] = 0;
	else if( mode == MODE_SOLO )
		snprintf( text, sizeof( text ), "%d/%d", rank, max( rank, players ));
	const float dh = 34.0f, gap = 11.0f, dot = 11.0f, space = 26.0f, small = 1.25f;
	const float w0 = s_art[head].w * small, w1 = text[0] ? gap + ZScore_NumWidth( text, dh ) : 0.0f;
	const float w2 = s_art[state].w * small, w3 = tail[0] ? gap + ZScore_NumWidth( tail, dh ) : 0.0f;
	float x = -( w0 + w1 + space + dot + space + w2 + w3 ) * 0.5f;
	ZScore_Word( head, x, 336.0f, small, s_gray );
	x += w0;
	ZScore_Num( text, x + gap, 336.0f, dh, s_gray );
	x += w1 + space;
	ZScore_Art( ZS_DOT, x, 314.0f, dot, dot, s_light );
	x += dot + space;
	ZScore_Word( state, x, 336.0f, small, s_light );
	ZScore_Num( tail, x + w2 + gap, 336.0f, dh, s_light );

	ZScore_End();
}

/* ---------------------------------------------------------------- health, armor, ammo */

typedef struct
{
	int   shown;
	float changed;
	bool  down;
} zvnum_t;

static zvnum_t s_hp, s_armor, s_clip, s_money;
static int     s_iMaxHp, s_iArmor;
static float   s_flHpTop;
static float   s_flHpRight, s_flHpDown, s_flHpK; // corner of the health + armor, for the skill boxes (zskill_hud.cpp)
static float   s_flHpSeen = -10.0f;
static int     s_iNotice; // height of the text of Zombie Plague
static char    s_cRole;
static char    s_szGun[32];
static int     s_iMaxClip;

#define ZV_H      166.0f // height of a part
#define ZV_BASE   140.0f // base line of the numbers

static void ZVital_Reset( void )
{
	s_hp.shown = s_armor.shown = s_clip.shown = s_money.shown = -1;
	s_hp.changed = s_armor.changed = s_clip.changed = s_money.changed = -10.0f;
	s_hp.down = s_armor.down = s_clip.down = s_money.down = false;
	s_flHpTop = 99999.0f; // not drawn yet
	s_iNotice = 0;
	s_iMaxHp = 100;
	s_iMaxClip = 0;
	s_cRole = 0;
	s_szGun[0] = 0;
}

// for health.cpp, battery.cpp, ammo.cpp and cfl.cpp: they do not draw their own numbers then
bool ZVital_Active( void )
{
	return s_pVital && s_pVital->value && g_iXash && ZScore_Load();
}

// for statusbar.cpp and saytext.cpp: the name of the player under the crosshair and the chat stand above the
// health, in units of the HUD
int ZVital_StatusY( int y, int textHeight )
{
	if( !ZVital_Active() || g_iUser1 || s_pHpX->value > 0.3f || s_pHpY->value < 0.8f || s_pHpAlpha->value <= 0.0f )
		return y;
	return min( y, (int)( s_flHpTop / gHUD.m_flScale ) - textHeight - ( ZScore_Mode() == MODE_ZOMBIE ? s_iNotice : 0 ));
}

// for zskill_hud.cpp: lower right corner of the health + armor in pixels, and their size. false = not drawn
bool ZVital_Corner( float *x, float *y, float *k )
{
	if( fabs( gEngfuncs.GetAbsoluteTime() - s_flHpSeen ) > 0.5 )
		return false;
	*x = s_flHpRight;
	*y = s_flHpDown;
	*k = s_flHpK;
	return true;
}

bool ZScoreHud_ZombieMode( void )
{
	return ZScore_Mode() == MODE_ZOMBIE;
}

// for message.cpp: Zombie Plague writes health, class and ammo packs to 0.02 0.9, on the health. It goes above it
int ZVital_MessageY( float x, float y, int pos, int height )
{
	if( fabs( x - 0.02f ) > 0.004f || fabs( y - 0.9f ) > 0.004f || ZScore_Mode() != MODE_ZOMBIE )
		return pos;
	s_iNotice = 0;
	const int top = ZVital_StatusY( pos, height + 6 );
	if( top != pos )
		s_iNotice = height + 12; // the chat stays above the text
	return top;
}

static float ZVital_Pop( zvnum_t *n, int value )
{
	if( value != n->shown )
	{
		if( n->shown >= 0 )
		{
			n->changed = gHUD.m_flTime;
			n->down = value < n->shown;
		}
		n->shown = value;
	}
	const float age = gHUD.m_flTime - n->changed;
	return age >= 0.0f && age < 0.3f ? 1.0f - age / 0.3f : 0.0f;
}

// width of the whole drawing; the corner is a fraction of the screen
static void ZVital_Place( const cvar_t *x, const cvar_t *y, const cvar_t *alpha, const cvar_t *scale, float width, bool right )
{
	s_flAlpha = max( 0.0f, min( alpha->value, 1.0f ));
	s_flK = min( TrueWidth * 0.38f, TrueHeight * 0.83f ) / ZS_W * max( 0.3f, min( s_pVitalScale->value * scale->value, 3.0f ));
	width *= s_flK;
	s_flX = TrueWidth * x->value - ( right ? width : 0.0f );
	s_flX = max( 0.0f, min( s_flX, TrueWidth - width ));
	s_flY = max( 0.0f, min( TrueHeight * y->value, (float)TrueHeight ) - ZV_H * s_flK );
}

static void ZVital_Bar( float x, float w, float part, const zscolor_t &c )
{
	ZScore_Color( s_black, 0.35f );
	ZScore_Quad( ZS_WHITE, x - 2.0f, 153.0f, w + 4.0f, 11.0f, 0.0f );
	ZScore_Color( s_white, 0.22f );
	ZScore_Quad( ZS_WHITE, x, 154.0f, w, 9.0f, 0.0f );
	part = max( 0.0f, min( part, 1.0f ));
	if( part > 0.0f )
	{
		ZScore_Color( c, 0.95f );
		ZScore_Quad( ZS_WHITE, x, 154.0f, w * part, 9.0f, 0.0f );
	}
}

static void ZVital_Slash( float x )
{
	ZScore_Color( s_gray, 0.65f );
	ZScore_Quad( ZS_WHITE, x, 34.0f, 4.0f, 112.0f, 28.0f );
}

// the shade of the board: its picture goes from solid (above) to nothing (below)
static void ZVital_Back( float w )
{
	if( s_pBack->value <= 0.0f )
		return;
	ZScore_Color( s_black, 0.55f * min( s_pBack->value, 1.0f ));
	if( s_flY + ( ZV_H + 50.0f ) * s_flK >= TrueHeight )
		ZScore_Quad( ZS_BACK, -w * 0.38f, ZV_H + 50.0f, w * 1.76f, -( ZV_H + 160.0f ), 0.0f );
	else // moved up: soft below too
	{
		ZScore_Quad( ZS_BACK, -w * 0.38f, ZV_H * 0.55f, w * 1.76f, -190.0f, 0.0f );
		ZScore_Quad( ZS_BACK, -w * 0.38f, ZV_H * 0.55f, w * 1.76f, 140.0f, 0.0f );
	}
}

static bool ZVital_Hidden( void )
{
	return !( gHUD.m_iWeaponBits & ( 1 << WEAPON_SUIT )) || gEngfuncs.IsSpectateOnly() || g_iUser1;
}

// icon, name, number, bar
static void ZVital_Part( int icon, int name, zvnum_t *num, int value, int full, bool low, float x, float w )
{
	char text[16];
	const float pop = ZVital_Pop( num, value ), h = 84.0f * ( 1.0f + 0.2f * pop );
	const zscolor_t &c = low || ( pop > 0.0f && num->down ) ? s_red : s_white;

	ZScore_Icon( icon, x + 48.0f, 90.0f, 100.0f, 100.0f, low ? s_red : s_white );
	ZScore_Word( name, x + 116.0f, 40.0f, 1.12f, s_light );
	snprintf( text, sizeof( text ), "%d", value );
	ZScore_Num( text, x + 114.0f, ZV_BASE + ( h - 84.0f ) * 0.5f, h, c );
	ZVital_Bar( x, w, (float)value / max( full, 1 ), low ? s_red : s_white );
}

static float ZVital_PartWidth( int value )
{
	char text[16];
	snprintf( text, sizeof( text ), "%d", value );
	return 114.0f + max( 160.0f, ZScore_NumWidth( text, 84.0f )) + 8.0f;
}

// battery.cpp
void ZVital_Armor( int armor )
{
	s_iArmor = armor;
}

// health.cpp
void ZVital_DrawHealth( void )
{
	const cl_entity_t *local = gEngfuncs.GetLocalPlayer();
	const char *role = gEngfuncs.PhysInfo_ValueForKey( "zhl" );
	int hp = gHUD.m_Health.m_iHealth;

	// more than 255 comes with the table of the players
	if( local && local->index >= 1 && local->index <= MAX_PLAYERS && g_PlayerExtraInfo[local->index].sb_health > 255 )
		hp = g_PlayerExtraInfo[local->index].sb_health;
	hp = max( 0, min( hp, 999999 ));

	// the highest health of this life is the full bar
	const char now = role ? role[0] : 0;
	if( hp <= 0 || now != s_cRole || g_iUser1 )
		s_iMaxHp = 100;
	s_cRole = now;
	s_iMaxHp = max( s_iMaxHp, hp );

	if( ZVital_Hidden() || !ZScore_Load( ))
		return;

	const int armor = max( 0, min( s_iArmor, 9999 ));
	const float w0 = ZVital_PartWidth( hp ), w1 = ZVital_PartWidth( armor ), width = w0 + 64.0f + w1;
	ZVital_Place( s_pHpX, s_pHpY, s_pHpAlpha, s_pHpScale, width, false );
	s_flHpTop = s_flY;
	s_flHpRight = s_flX + width * s_flK;
	s_flHpDown = s_flY + ZV_H * s_flK;
	s_flHpK = s_flK;
	s_flHpSeen = (float)gEngfuncs.GetAbsoluteTime();
	if( s_flAlpha <= 0.0f )
		return;

	ZScore_Begin();
	ZVital_Back( width );
	ZVital_Part( ZS_CROSS, ZS_HEALTH, &s_hp, hp, s_iMaxHp, hp <= s_iMaxHp / 4, 0.0f, w0 );
	ZVital_Slash( w0 + 16.0f );
	ZVital_Part( ZS_SHIELD, ZS_ARMOR, &s_armor, armor, 100, false, w0 + 64.0f, w1 );
	ZScore_End();
}

// ammo.cpp; clip < 0: the weapon has none (grenades)
void ZVital_DrawAmmo( const char *weapon, int clip, int ammo )
{
	static const struct { const char *name; int clip; } s_size[] =
	{
		{ "weapon_p228", 13 }, { "weapon_scout", 10 }, { "weapon_xm1014", 7 }, { "weapon_mac10", 30 }, { "weapon_aug", 30 },
		{ "weapon_elite", 30 }, { "weapon_fiveseven", 20 }, { "weapon_ump45", 25 }, { "weapon_sg550", 30 }, { "weapon_galil", 35 },
		{ "weapon_famas", 25 }, { "weapon_usp", 12 }, { "weapon_glock18", 20 }, { "weapon_awp", 10 }, { "weapon_mp5navy", 30 },
		{ "weapon_m249", 100 }, { "weapon_m3", 8 }, { "weapon_m4a1", 30 }, { "weapon_tmp", 30 }, { "weapon_g3sg1", 20 },
		{ "weapon_deagle", 7 }, { "weapon_sg552", 30 }, { "weapon_ak47", 30 }, { "weapon_p90", 50 },
	};

	if( ZVital_Hidden() || !ZScore_Load( ))
		return;

	if( strncmp( s_szGun, weapon, sizeof( s_szGun ) - 1 ))
	{
		snprintf( s_szGun, sizeof( s_szGun ), "%s", weapon );
		s_clip.shown = -1;
		s_iMaxClip = 0;
		for( size_t i = 0; i < sizeof( s_size ) / sizeof( s_size[0] ); i++ )
		{
			if( !strcmp( weapon, s_size[i].name ))
				s_iMaxClip = s_size[i].clip;
		}
	}
	s_iMaxClip = max( s_iMaxClip, clip ); // plugins make larger ones

	int name = ZS_AMMO; // a gun of a plugin
	for( size_t i = 0; i < sizeof( s_gun ) / sizeof( s_gun[0] ); i++ )
	{
		if( !strcmp( weapon, s_gun[i].name ))
			name = s_gun[i].art;
	}

	char text[16], rest[16];
	const int big = max( 0, min( clip >= 0 ? clip : ammo, 9999 ));
	const float pop = clip >= 0 ? ZVital_Pop( &s_clip, clip ) * ( s_clip.down ? 0.35f : 1.0f ) : 0.0f;
	snprintf( text, sizeof( text ), "%d", big );
	snprintf( rest, sizeof( rest ), "%d", max( 0, min( ammo, 9999 )));

	const float numW = max( ZScore_NumWidth( text, 96.0f ), ZScore_NumWidth( "00", 96.0f )), restW = clip >= 0 ? max( ZScore_NumWidth( rest, 58.0f ), ZScore_NumWidth( "00", 58.0f )) : 0.0f;
	const float textX = 116.0f, width = max( textX + numW + ( clip >= 0 ? 62.0f + restW : 0.0f ), textX + s_art[name].w * 1.12f ) + 6.0f;
	ZVital_Place( s_pAmmoX, s_pAmmoY, s_pAmmoAlpha, s_pAmmoScale, width, true );
	if( s_flAlpha <= 0.0f )
		return;

	const bool low = clip >= 0 && clip * 5 <= s_iMaxClip;
	const float h = 96.0f * ( 1.0f + 0.2f * pop );
	ZScore_Begin();
	ZVital_Back( width );
	ZScore_Icon( ZS_BULLETS, 48.0f, 90.0f, 100.0f, 100.0f, low ? s_red : s_white );
	ZScore_Word( name, textX, 32.0f, 1.12f, s_light );
	ZScore_Num( text, textX + numW - ZScore_NumWidth( text, h ), ZV_BASE + ( h - 96.0f ) * 0.5f, h, low ? s_red : s_white );
	if( clip >= 0 )
	{
		ZScore_Color( s_gray, 0.65f );
		ZScore_Quad( ZS_WHITE, textX + numW + 14.0f, 52.0f, 4.0f, 88.0f, 22.0f );
		ZScore_Num( rest, textX + numW + 48.0f, ZV_BASE, 58.0f, s_gray );
	}
	ZVital_Bar( 0.0f, width - 6.0f, clip >= 0 ? (float)clip / max( s_iMaxClip, 1 ) : 1.0f, low ? s_red : s_white );
	ZScore_End();
}

/* ---------------------------------------------------------------- money */

#define ZV_MONEY  16000.0f // full bar

// upper edge, fraction of the screen height; also for zcoin_hud.cpp (zhud_move money)
float ZMoney_Y( void )
{
	if( s_pMoneyY->value >= 0.0f )
		return min( s_pMoneyY->value, 1.0f );
	// under the minimap or the old radar and the name of the place there
	const int size = gHUD.m_Radar.GetWidth(); // as high as wide
	return (( size > 0 ? size : 128 ) + 12.0f + gHUD.GetCharHeight( )) * gHUD.m_flScale / TrueHeight;
}

static void ZMoney_Quad( int art, float x, float y, float w, float h )
{
	triangleapi_t *tri = gEngfuncs.pTriAPI;
	const float u0 = s_moneyArt[art].x / ZMONEY_ART_W, u1 = u0 + s_moneyArt[art].w / ZMONEY_ART_W;
	const float v0 = s_moneyArt[art].y / ZMONEY_ART_H, v1 = v0 + s_moneyArt[art].h / ZMONEY_ART_H;

	x = s_flX + x * s_flK;
	y = s_flY + y * s_flK;
	w *= s_flK;
	h *= s_flK;
	tri->Begin( TRI_QUADS );
	tri->TexCoord2f( u0, v0 ); tri->Vertex3f( x, y, 0 );
	tri->TexCoord2f( u0, v1 ); tri->Vertex3f( x, y + h, 0 );
	tri->TexCoord2f( u1, v1 ); tri->Vertex3f( x + w, y + h, 0 );
	tri->TexCoord2f( u1, v0 ); tri->Vertex3f( x + w, y, 0 );
	tri->End();
}

// x = left edge, y = base line, k = size of the picture
static void ZMoney_Art( int art, float x, float y, float k, const zscolor_t &c, float alpha )
{
	const float w = s_moneyArt[art].w * k, h = s_moneyArt[art].h * k;
	x += s_moneyArt[art].ox * k;
	y += s_moneyArt[art].oy * k;
	gRenderAPI.GL_Bind( 0, s_iMoneyTex );
	ZScore_Color( s_black, 0.55f * alpha );
	ZMoney_Quad( art, x + 3.0f, y + 3.0f, w, h );
	ZScore_Color( c, alpha );
	ZMoney_Quad( art, x, y, w, h );
	gRenderAPI.GL_Bind( 0, s_iTex );
}

static bool ZMoney_Load( void )
{
	if( s_iMoneyTex )
		return true;
	s_iMoneyTex = gRenderAPI.GL_LoadTexture( "#zmoney_art.png", s_moneyPng, sizeof( s_moneyPng ), TF_CLAMP );
	s_iMoneyIcon = gRenderAPI.GL_LoadTexture( "resource/hud/money", NULL, 0, TF_CLAMP );
	if( s_iMoneyIcon )
	{
		const float w = (float)gRenderAPI.RenderGetParm( PARM_TEX_SRC_WIDTH, s_iMoneyIcon ), h = (float)gRenderAPI.RenderGetParm( PARM_TEX_SRC_HEIGHT, s_iMoneyIcon );
		s_flMoneyAspect = w > 0.0f && h > 0.0f ? w / h : 1.0f;
	}
	return s_iMoneyTex != 0;
}

// hud/money.cpp. delta: last change, fade: 1 just now, 0 long ago; red: not enough for the thing he wanted
bool ZMoney_Draw( int money, int delta, float fade, bool red )
{
	static const zscolor_t green = { 120, 226, 96 };

	if( !s_pMoney || !s_pMoney->value || !ZVital_Active() || !ZMoney_Load( ))
		return false;
	if( ZVital_Hidden( ))
		return true;

	char text[16], more[16];
	const float pop = ZVital_Pop( &s_money, money ), h = 84.0f * ( 1.0f + 0.15f * pop ), k = h / ZS_ART;
	snprintf( text, sizeof( text ), "%d", money );
	snprintf( more, sizeof( more ), "%d", abs( delta ));

	const float wide = 114.0f + max( 236.0f, ( s_moneyArt[ZM_DOLLAR].step + 2.0f ) * 84.0f / ZS_ART + ZScore_NumWidth( text, 84.0f )) + 8.0f;
	s_flAlpha = max( 0.0f, min( s_pMoneyAlpha->value, 1.0f ));
	if( s_flAlpha <= 0.0f )
		return true;
	s_flK = min( TrueWidth * 0.38f, TrueHeight * 0.83f ) / ZS_W * 0.85f * max( 0.3f, min( s_pMoneyScale->value, 3.0f ));
	s_flX = max( 0.0f, min( TrueWidth * s_pMoneyX->value, TrueWidth - wide * s_flK ));
	s_flY = max( 0.0f, min( TrueHeight * ZMoney_Y(), TrueHeight - ZV_H * s_flK ));

	const zscolor_t &c = red ? s_red : s_white;
	ZScore_Begin();
	ZVital_Back( wide );
	if( s_iMoneyIcon )
	{
		const float ih = min( 88.0f, 104.0f / s_flMoneyAspect ), iw = ih * s_flMoneyAspect;
		gRenderAPI.GL_Bind( 0, s_iMoneyIcon );
		ZScore_Color( s_black, 0.55f );
		ZScore_File( 51.0f - iw * 0.5f, 93.0f - ih * 0.5f, iw, ih );
		ZScore_Color( c, 1.0f );
		ZScore_File( 48.0f - iw * 0.5f, 90.0f - ih * 0.5f, iw, ih );
		gRenderAPI.GL_Bind( 0, s_iTex );
	}
	else
	{
		const float size = min( 88.0f / s_moneyArt[ZM_ICON].h, 104.0f / s_moneyArt[ZM_ICON].w );
		ZMoney_Art( ZM_ICON, 48.0f - s_moneyArt[ZM_ICON].w * size * 0.5f, 90.0f - s_moneyArt[ZM_ICON].h * size * 0.5f, size, c, 1.0f );
	}
	ZMoney_Art( ZM_WORD, 116.0f, 40.0f, 1.12f, s_light, 1.0f );
	const float base = ZV_BASE + ( h - 84.0f ) * 0.5f, dollar = ( s_moneyArt[ZM_DOLLAR].step + 2.0f ) * k;
	ZMoney_Art( ZM_DOLLAR, 114.0f, base, k, c, 1.0f );
	ZScore_Num( text, 114.0f + dollar, base, h, c );
	ZVital_Bar( 0.0f, wide - 8.0f, money / ZV_MONEY, c );

	if( delta && fade > 0.0f ) // + 300 or - 2700 beside it, goes away
	{
		const float dh = 56.0f, dk = dh / ZS_ART, x = wide + 40.0f, full = s_flAlpha;
		const int sign = delta > 0 ? ZM_PLUS : ZM_MINUS;
		s_flAlpha *= min( fade * 2.0f, 1.0f );
		ZMoney_Art( sign, x, ZV_BASE, dk, delta > 0 ? green : s_red, 1.0f );
		ZScore_Num( more, x + ( s_moneyArt[sign].step + 3.0f ) * dk, ZV_BASE, dh, delta > 0 ? green : s_red );
		s_flAlpha = full;
	}
	ZScore_End();
	return true;
}
