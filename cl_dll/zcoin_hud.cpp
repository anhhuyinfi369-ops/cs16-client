/*
zcoin_hud.cpp -- damage coins and the KILL medal of the zombie mode

Fed by zdmg_hud.cpp with the damage that a zombie took from us (user message "ZDmg"):
  * every 100 damage throws a gold coin from the place of the hit to the right side
  * there it becomes a badge "100 DAMAGE"; five of them become one "500 DAMAGE"
  * with 1000 damage the badges fold up and a white coin flies back to the middle, where the
    ring "1 KILL / 1000 DAMAGE" lights up
  * a zombie that we really kill gives the ring with a silver star and the number of kills
    in a row

Console:
  hud_zcoin 1/0           enable / disable
  hud_zcoin_x 0.955       badges, fraction of the screen width
  hud_zcoin_y 0.35        first badge, fraction of the screen height
  hud_zcoin_medal_x 0.5   ring, fraction of the screen width
  hud_zcoin_medal_y 0.62  ring, fraction of the screen height
  hud_zcoin_alpha 1       coins and badges: 1 = solid, 0 = not visible
  hud_zcoin_medal_alpha 1 the same for the ring
  hud_zcoin_scale 1       size of everything
  hud_zcoin_way 4         way of the coins: 4 = one of 3 drawn ways, at random; 3 = fan of 5 lanes;
                          1 = one bends up, the next one down; 2 = all on one wave; 0 = straight
  hud_zcoin_curve 0.28    how deep the way bends, fraction of the screen height
  zhud_move               move the ring, the badges or the LV + ATK panel (zhero_hud.cpp), see
                          ZMove_f; the parts are shown for some seconds after each call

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
#include "zcoin_art.h"

#define ZC_COINS     12
#define ZC_FLY       0.70f // gold coin
#define ZC_GAP       0.085f// between two coins
#define ZC_FOLD      0.22f // badges fold up
#define ZC_BACK      0.50f // white coin
#define ZC_IDLE      6.0f  // badges fade when nothing comes any more
#define ZC_MEDAL     2.6f
#define ZC_PREVIEW   5.0f  // zhud_move
#define ZC_STREAK    10.0f // seconds between two kills in a row

typedef struct
{
	bool   used;
	float  start;
	int    value;     // in units of 100 damage
	bool   projected; // x0, y0 are known
	vec3_t origin;
	float  x0, y0;
	int    number;    // of the coin, gives its lane
	int    way;       // random one of s_way
} zcoin_t;

static cvar_t *s_pOn, *s_pX, *s_pY, *s_pMedalX, *s_pMedalY, *s_pAlpha, *s_pMedalAlpha, *s_pScale, *s_pPath, *s_pCurve;

static zcoin_t s_coin[ZC_COINS];
static float   s_flNextCoin;
static int     s_iNumber;  // of the next coin
static int     s_iRest;    // damage below the next 100
static int     s_iWaiting; // units that did not get a coin yet
static vec3_t  s_vWaiting;
static int     s_iBank;    // units in the badges, 0-9
static float   s_flBank;   // last change
static int     s_iFold;    // badges that fold up now (units)
static float   s_flFold = -10.0f;
static float   s_flBack = -10.0f; // white coin started
static bool    s_bBack;
static float   s_flMedal = -10.0f;
static int     s_iMedal;   // number
static bool    s_bMedalStar, s_bMedalText;
static int     s_iStreak;
static float   s_flStreak = -100.0f;
static int     s_iTex;
static float   s_flAlpha = 1.0f; // of the part that is drawn now
static float   s_flPreview; // zhud_move: show the parts until then

// also for zhero_hud.cpp
float ZMoney_Y( void ); // zscore_hud.cpp

bool ZMove_Preview( void )
{
	const float left = s_flPreview - gEngfuncs.GetClientTime();
	return left > 0.0f && left <= ZC_PREVIEW; // the clock starts again on a new map
}

typedef struct
{
	const char *name, *cvarX, *cvarY, *cvarAlpha, *text;
	float x, y;                   // usual place
	float minX, maxX, minY, maxY; // still on the screen
} zmove_t;

static const zmove_t s_move[] =
{
	{ "lv",   "hud_zhero_x",       "hud_zhero_y",       "hud_zhero_alpha",       "LV + ATK",    0.5f,   0.80f, 0.15f, 0.85f, 0.03f, 0.92f },
	{ "kill", "hud_zcoin_medal_x", "hud_zcoin_medal_y", "hud_zcoin_medal_alpha", "KILL ring",   0.5f,   0.62f, 0.05f, 0.95f, 0.09f, 0.91f },
	{ "score", "hud_zscore_x",     "hud_zscore_y",      "hud_zscore_alpha",      "SCORE BOARD", 0.5f,   0.0f,  0.19f, 0.81f, 0.0f,  0.80f },
	{ "hp",   "hud_zvital_hp_x",   "hud_zvital_hp_y",   "hud_zvital_hp_alpha",   "HEALTH",      0.01f,  0.985f, 0.0f, 0.80f, 0.11f, 1.0f },
	{ "ammo", "hud_zvital_ammo_x", "hud_zvital_ammo_y", "hud_zvital_ammo_alpha", "AMMO",        0.99f,  0.985f, 0.12f, 1.0f, 0.11f, 1.0f },
	{ "money", "hud_zmoney_x",     "hud_zmoney_y",      "hud_zmoney_alpha",      "MONEY",       0.01f, -1.0f, 0.0f, 0.86f, 0.0f, 0.90f }, // y -1: under the minimap
	{ "skill", "hud_zskill_x",     "hud_zskill_y",      "hud_zskill_alpha",      "SKILL button", 0.745f, 0.545f, 0.04f, 0.96f, 0.08f, 0.92f },
	{ "coin", "hud_zcoin_x",       "hud_zcoin_y",       "hud_zcoin_alpha",       "DAMAGE list", 0.955f, 0.35f, 0.03f, 0.97f, 0.05f, 0.90f },
};

static void ZMove_Set( const zmove_t *m, float x, float y )
{
	gEngfuncs.Cvar_SetValue( m->cvarX, max( m->minX, min( x, m->maxX )));
	gEngfuncs.Cvar_SetValue( m->cvarY, y < 0.0f && y == m->y ? y : max( m->minY, min( y, m->maxY )));
}

/*
zhud_move                     show everything and print the places
zhud_move lv 0.5 0.8          place, fraction of the screen width and height
zhud_move kill up             left, right, up, down: a small step (0.02)
zhud_move kill up 0.1         a larger step
zhud_move lv alpha 0.5        1 = solid, 0 = not visible; 2 to 100 are percent
zhud_move coin reset          usual place, solid; "zhud_move reset" for all
*/
static void ZMove_f( void )
{
	const int argc = gEngfuncs.Cmd_Argc();
	const int count = sizeof( s_move ) / sizeof( s_move[0] );
	char name[16] = "", arg[32] = "", arg2[32] = "";

	// the engine uses one buffer for all of them
	if( argc > 1 ) snprintf( name, sizeof( name ), "%s", gEngfuncs.Cmd_Argv( 1 ));
	if( argc > 2 ) snprintf( arg, sizeof( arg ), "%s", gEngfuncs.Cmd_Argv( 2 ));
	if( argc > 3 ) snprintf( arg2, sizeof( arg2 ), "%s", gEngfuncs.Cmd_Argv( 3 ));

	const zmove_t *m = NULL;
	for( int i = 0; i < count; i++ )
	{
		if( !stricmp( name, s_move[i].name ))
			m = &s_move[i];
	}

	bool ok = argc < 2;
	if( !stricmp( name, "reset" ))
	{
		for( int i = 0; i < count; i++ )
		{
			ZMove_Set( &s_move[i], s_move[i].x, s_move[i].y );
			gEngfuncs.Cvar_SetValue( s_move[i].cvarAlpha, 1.0f );
		}
		ok = true;
	}
	else if( m && !stricmp( arg, "reset" ))
	{
		ZMove_Set( m, m->x, m->y );
		gEngfuncs.Cvar_SetValue( m->cvarAlpha, 1.0f );
		ok = true;
	}
	else if( m && !stricmp( arg, "alpha" ))
	{
		char *end;
		float alpha = (float)strtod( arg2, &end );
		ok = end != arg2 && ( !*end || !strcmp( end, "%" )) && alpha >= 0.0f && alpha <= 100.0f;
		if( ok )
			gEngfuncs.Cvar_SetValue( m->cvarAlpha, alpha > 1.0f || *end ? alpha * 0.01f : alpha );
	}
	else if( m && arg[0] )
	{
		float x = gEngfuncs.pfnGetCvarFloat( m->cvarX ), y = gEngfuncs.pfnGetCvarFloat( m->cvarY );
		if( y < 0.0f && m->y < 0.0f ) // has no fixed place yet
			y = ZMoney_Y();
		float step = arg2[0] ? (float)atof( arg2 ) : 0.02f;
		if( !( step > 0.0f && step <= 1.0f ))
			step = 0.02f;

		ok = true;
		if( !stricmp( arg, "left" ))       x -= step;
		else if( !stricmp( arg, "right" )) x += step;
		else if( !stricmp( arg, "up" ))    y -= step;
		else if( !stricmp( arg, "down" ))  y += step;
		else
		{
			char *endX, *endY;
			x = (float)strtod( arg, &endX );
			y = (float)strtod( arg2, &endY );
			ok = endX != arg && !*endX && endY != arg2 && !*endY && x == x && y == y;
		}
		if( ok )
			ZMove_Set( m, x, max( y, 0.0f ));
	}

	if( !ok )
		gEngfuncs.Con_Printf( "zhud_move <lv|kill|coin|score|hp|ammo|money|skill> <left|right|up|down> [0.02]\n"
			"zhud_move <lv|kill|coin|score|hp|ammo|money|skill> <x 0-1> <y 0-1>\nzhud_move <lv|kill|coin|score|hp|ammo|money|skill> alpha <0-1>\nzhud_move <lv|kill|coin|score|hp|ammo|money|skill> reset\nzhud_move reset\n" );
	for( int i = 0; i < count; i++ )
		gEngfuncs.Con_Printf( "  %-5s %.3f %.3f  alpha %.2f   %s\n", s_move[i].name, gEngfuncs.pfnGetCvarFloat( s_move[i].cvarX ),
			gEngfuncs.pfnGetCvarFloat( s_move[i].cvarY ), gEngfuncs.pfnGetCvarFloat( s_move[i].cvarAlpha ), s_move[i].text );
	s_flPreview = gEngfuncs.GetClientTime() + ZC_PREVIEW;
}

void ZCoinHud_Init( void )
{
	gEngfuncs.pfnAddCommand( "zhud_move", ZMove_f );
	s_pOn     = CVAR_CREATE( "hud_zcoin", "1", FCVAR_ARCHIVE );
	s_pX      = CVAR_CREATE( "hud_zcoin_x", "0.955", FCVAR_ARCHIVE );
	s_pY      = CVAR_CREATE( "hud_zcoin_y", "0.35", FCVAR_ARCHIVE );
	s_pMedalX = CVAR_CREATE( "hud_zcoin_medal_x", "0.5", FCVAR_ARCHIVE );
	s_pMedalY = CVAR_CREATE( "hud_zcoin_medal_y", "0.62", FCVAR_ARCHIVE );
	s_pAlpha  = CVAR_CREATE( "hud_zcoin_alpha", "1", FCVAR_ARCHIVE );
	s_pMedalAlpha = CVAR_CREATE( "hud_zcoin_medal_alpha", "1", FCVAR_ARCHIVE );
	s_pScale  = CVAR_CREATE( "hud_zcoin_scale", "1", FCVAR_ARCHIVE );
	s_pPath   = CVAR_CREATE( "hud_zcoin_way", "4", FCVAR_ARCHIVE );
	s_pCurve  = CVAR_CREATE( "hud_zcoin_curve", "0.28", FCVAR_ARCHIVE );
}

// new map or server
void ZCoinHud_VidInit( void )
{
	memset( s_coin, 0, sizeof( s_coin ));
	s_flNextCoin = 0.0f;
	s_iRest = s_iWaiting = s_iBank = s_iFold = s_iStreak = s_iMedal = s_iTex = 0;
	s_flBank = s_flFold = s_flBack = s_flMedal = -10.0f;
	s_flStreak = -100.0f;
	s_bBack = s_bMedalStar = s_bMedalText = false;
}

static void ZCoin_Medal( float now, int number, bool star, bool text )
{
	// both at the same time: one ring with everything
	if( now >= s_flMedal && now - s_flMedal < 1.0f )
	{
		number = max( number, s_iMedal );
		star = star || s_bMedalStar;
		text = text || s_bMedalText;
	}
	s_flMedal = now;
	s_iMedal = number;
	s_bMedalStar = star;
	s_bMedalText = text;
}

// from zdmg_hud.cpp
void ZCoinHud_Hit( int damage, bool killed, const vec3_t &origin )
{
	const float now = gEngfuncs.GetClientTime();

	if( !s_pOn->value )
		return;

	damage = min( damage, 1000000 ) + s_iRest;
	s_iRest = damage % 100;
	if( damage >= 100 )
	{
		s_iWaiting = min( s_iWaiting + damage / 100, 100000 );
		s_vWaiting = origin;
	}

	if( killed )
	{
		s_iStreak = ( now >= s_flStreak && now - s_flStreak < ZC_STREAK ) ? s_iStreak + 1 : 1;
		s_flStreak = now;
		ZCoin_Medal( now, s_iStreak, true, false );
	}
}

static void ZCoin_Fold( float now, int units )
{
	s_iFold = units;
	s_flFold = now;
}

// a gold coin came to the badges
static void ZCoin_Arrive( float now, int value )
{
	const int before = s_iBank;

	s_iBank += value;
	s_flBank = now;
	if( s_iBank >= 10 )
	{
		s_iBank %= 10;
		ZCoin_Fold( now, 10 );
		s_bBack = true;
		s_flBack = now + ZC_FOLD * 0.7f;
	}
	else if( before < 5 && s_iBank >= 5 )
		ZCoin_Fold( now, 5 );
}

static void ZCoin_Launch( float now )
{
	if( s_iWaiting <= 0 || now < s_flNextCoin )
		return;

	for( int i = 0; i < ZC_COINS; i++ )
	{
		zcoin_t *c = &s_coin[i];
		if( c->used )
			continue;

		// a very strong hit: more damage in one coin, so it does not rain coins for a minute
		c->value = ( s_iWaiting + 9 ) / 10;
		s_iWaiting -= c->value;
		c->used = true;
		c->projected = false;
		c->start = now;
		c->number = s_iNumber;
		c->way = gEngfuncs.pfnRandomLong( 0, 2 );
		s_iNumber = ( s_iNumber + 1 ) % 10; // 2 and 5 lanes
		c->origin = s_vWaiting;
		s_flNextCoin = now + ZC_GAP;
		return;
	}
}

/* ---------------------------------------------------------------- drawing */

// Three ways to the badges: a little down and then up, deeper, very deep. How far the coin is
// below the straight line, in screen heights, at even steps of the way.
#define ZC_WAYS  3
#define ZC_STEPS 20
static const float s_way[ZC_WAYS][ZC_STEPS + 1] =
{
	{ 0.000f, 0.007f, 0.013f, 0.020f, 0.026f, 0.032f, 0.037f, 0.043f, 0.046f, 0.040f, 0.020f, -0.008f, -0.038f, -0.071f, -0.100f, -0.111f, -0.097f, -0.073f, -0.049f, -0.024f, 0.000f },
	{ 0.000f, 0.014f, 0.028f, 0.042f, 0.058f, 0.076f, 0.096f, 0.116f, 0.131f, 0.133f, 0.123f, 0.110f, 0.094f, 0.072f, 0.048f, 0.026f, 0.014f, 0.010f, 0.006f, 0.003f, 0.000f },
	{ 0.000f, 0.028f, 0.057f, 0.086f, 0.117f, 0.149f, 0.181f, 0.216f, 0.253f, 0.289f, 0.317f, 0.325f, 0.311f, 0.277f, 0.230f, 0.179f, 0.128f, 0.084f, 0.051f, 0.025f, 0.000f }
};

static float ZCoin_Way( int way, float t )
{
	const float *p = s_way[way];
	const int i = max( 0, min( (int)( t * ZC_STEPS ), ZC_STEPS - 1 ));
	const float f = t * ZC_STEPS - i;
	const float a = p[max( i - 1, 0 )], b = p[i], c = p[i + 1], d = p[min( i + 2, ZC_STEPS )];

	// smooth curve through the points (Catmull-Rom)
	return b + 0.5f * f * ( c - a + f * ( 2.0f * a - 5.0f * b + 4.0f * c - d + f * ( 3.0f * ( b - c ) + d - a )));
}

static void ZCoin_Color( int r, int g, int b, float alpha )
{
	// Color4ub ignores the alpha in Xash, Color4f does not (kRenderTransAlpha)
	gEngfuncs.pTriAPI->Color4f( r / 255.0f, g / 255.0f, b / 255.0f, max( 0.0f, min( alpha, 1.0f )));
}

// a picture with its middle at x, y
static void ZCoin_Art( int art, float x, float y, float w, float h, float alpha )
{
	triangleapi_t *tri = gEngfuncs.pTriAPI;
	const float u0 = s_art[art].x / ZCOIN_ART_W, u1 = ( s_art[art].x + s_art[art].w ) / ZCOIN_ART_W;
	const float v0 = s_art[art].y / ZCOIN_ART_H, v1 = ( s_art[art].y + s_art[art].h ) / ZCOIN_ART_H;

	x -= w * 0.5f;
	y -= h * 0.5f;
	ZCoin_Color( 255, 255, 255, alpha * s_flAlpha );
	tri->Begin( TRI_QUADS );
	tri->TexCoord2f( u0, v0 ); tri->Vertex3f( x, y, 0 );
	tri->TexCoord2f( u0, v1 ); tri->Vertex3f( x, y + h, 0 );
	tri->TexCoord2f( u1, v1 ); tri->Vertex3f( x + w, y + h, 0 );
	tri->TexCoord2f( u1, v0 ); tri->Vertex3f( x + w, y, 0 );
	tri->End();
}

// k: screen pixels for one pixel of the picture
static void ZCoin_ArtK( int art, float x, float y, float k, float alpha )
{
	ZCoin_Art( art, x, y, s_art[art].w * k, s_art[art].h * k, alpha );
}

// "units" as badges from the top down, fold: 0 = a list, 1 = all on the first one
static void ZCoin_Badges( int units, bool allSmall, float x, float y, float step, float k, float fold, float pop, float alpha )
{
	const int big = allSmall ? 0 : units / 5;
	const int count = big + ( allSmall ? units : units % 5 );

	for( int i = 0; i < count; i++ )
	{
		const float size = i == count - 1 ? k * ( 1.0f + 0.6f * pop ) : k;
		ZCoin_ArtK( i < big ? ART_500 : ART_100, x, y + i * step * ( 1.0f - fold ), size, alpha );
	}
}

static void ZCoin_DrawMedal( float age, float x, float y, float h )
{
	const float in = min( age / 0.16f, 1.0f );
	const float left = ZC_MEDAL - age;
	const float alpha = in * ( left < 0.4f ? left / 0.4f : 1.0f );
	const float k = h * 0.150f / s_art[ART_RING].w * ( 1.0f + 0.55f * ( 1.0f - in ) * ( 1.0f - in ));

	if( s_bMedalStar )
		ZCoin_ArtK( ART_STAR, x, y, k, alpha );
	ZCoin_ArtK( ART_RING, x, y, k, alpha );

	// white flash in the ring
	if( age < 0.45f )
	{
		const float f = 1.0f - age / 0.45f;
		ZCoin_ArtK( ART_WHITE, x, y, k * ( 0.95f + 0.35f * ( 1.0f - f )), f );
	}

	char text[8];
	snprintf( text, sizeof( text ), "%d", max( 1, min( s_iMedal, 99 )));

	// the letters have a dark border of 5 pixels, they stand closer than their pictures
	const float close = 9.0f, space = 8.0f;
	float width = s_art[ART_KILL].w + space;
	for( const char *c = text; *c; c++ )
		width += s_art[ART_DIGIT + *c - '0'].w - close;

	const float ty = y - ( s_bMedalText ? 3.0f : 0.0f ) * k;
	float tx = x - width * k * 0.5f;
	for( const char *c = text; *c; c++ )
	{
		const int art = ART_DIGIT + *c - '0';
		ZCoin_ArtK( art, tx + s_art[art].w * k * 0.5f, ty, k, alpha );
		tx += ( s_art[art].w - close ) * k;
	}
	ZCoin_ArtK( ART_KILL, tx + ( space + s_art[ART_KILL].w * 0.5f ) * k, ty, k, alpha );

	if( s_bMedalText )
		ZCoin_ArtK( ART_TEXT, x, y + 39.0f * k, k, alpha );
}

static bool ZCoin_LoadTexture( void )
{
	if( !s_iTex ) // "#": the picture is in the memory
		s_iTex = gRenderAPI.GL_LoadTexture( "#zcoin_art.png", s_artPng, sizeof( s_artPng ), TF_CLAMP );
	return s_iTex != 0;
}

// from zdmg_hud.cpp
void ZCoinHud_Draw( void )
{
	const float now = gEngfuncs.GetClientTime();

	if( !s_pOn->value )
		return;

	ZCoin_Launch( now );

	bool any = s_iBank > 0 || s_bBack || s_flMedal > now - ZC_MEDAL || s_flFold > now - ZC_FOLD;
	const bool preview = ZMove_Preview();
	any = any || preview;
	for( int i = 0; i < ZC_COINS && !any; i++ )
		any = s_coin[i].used;
	if( !any || !ZCoin_LoadTexture( ))
		return;

	const float w = TrueWidth, h = TrueHeight;
	const float scale = max( 0.3f, min( s_pScale->value, 3.0f ));
	const float bk = h * 0.082f * scale / s_art[ART_100].w; // badges
	const float step = s_art[ART_100].h * bk * 0.97f;
	const float bx = w * s_pX->value, by = h * s_pY->value;
	const float mx = w * s_pMedalX->value, my = h * s_pMedalY->value;

	gEngfuncs.pTriAPI->RenderMode( kRenderTransAlpha );
	gEngfuncs.pTriAPI->CullFace( TRI_NONE );
	gEngfuncs.pTriAPI->Brightness( 1 );
	gRenderAPI.GL_SelectTexture( 0 );
	gRenderAPI.GL_Bind( 0, s_iTex );

	s_flAlpha = max( 0.0f, min( s_pAlpha->value, 1.0f ));

	// badges
	const float fold = ( now - s_flFold ) / ZC_FOLD;
	const bool folding = fold >= 0.0f && fold < 1.0f;
	if( folding )
		ZCoin_Badges( s_iFold, s_iFold == 5, bx, by, step, bk, fold, 0.0f, 1.0f - fold );
	if( s_iBank > 0 )
	{
		const float age = max( 0.0f, now - s_flBank );
		const float pop = age < 0.18f ? 1.0f - age / 0.18f : 0.0f;
		float alpha = age > ZC_IDLE ? 1.0f - ( age - ZC_IDLE ) / 0.6f : 1.0f;
		if( folding )
			alpha *= fold;
		if( alpha > 0.0f )
			ZCoin_Badges( s_iBank, false, bx, by, step, bk, 0.0f, pop, alpha );
	}

	else if( preview && !folding )
		ZCoin_Badges( 8, false, bx, by, step, bk, 0.0f, 0.0f, 1.0f );

	// gold coins
	for( int i = 0; i < ZC_COINS; i++ )
	{
		zcoin_t *c = &s_coin[i];
		if( !c->used )
			continue;

		const float t = ( now - c->start ) / ZC_FLY;
		if( t >= 1.0f || t < 0.0f )
		{
			c->used = false;
			ZCoin_Arrive( now, c->value );
			continue;
		}

		if( !c->projected )
		{
			vec3_t screen;
			c->x0 = w * 0.5f;
			c->y0 = h * 0.5f;
			if( !gEngfuncs.pTriAPI->WorldToScreen( c->origin, screen ))
			{
				c->x0 = max( 0.0f, min(( 1.0f + screen[0] ) * w * 0.5f, w ));
				c->y0 = max( 0.0f, min(( 1.0f - screen[1] ) * h * 0.5f, h ));
			}
			c->projected = true;
		}

		// steady speed, so the coins keep the same distance; the bend is 0 at both ends
		const int path = (int)s_pPath->value;
		const float curve = h * max( 0.0f, min( s_pCurve->value, 0.6f ));
		float bend = 0.0f;
		if( path == 1 )
			bend = curve * sinf( (float)M_PI * t ) * ( c->number % 2 ? -1.0f : 1.0f );
		else if( path == 2 )
			bend = curve * 0.6f * sinf( 2.0f * (float)M_PI * t );
		else if( path == 3 )
		{
			// neighbours in time are not neighbours in the fan
			static const float lane[5] = { 1.0f, -0.5f, 0.5f, -1.0f, 0.0f };
			bend = curve * sinf( (float)M_PI * t ) * lane[c->number % 5];
		}
		else if( path == 4 )
			bend = -h * ZCoin_Way( c->way, t ) * ( curve / ( h * 0.28f ));

		const float size = h * scale * ( 0.034f + 0.050f * t );
		const float x = c->x0 + ( bx - c->x0 ) * t;
		const float y = max( size * 0.5f, min( c->y0 + ( by - c->y0 ) * t - bend, h - size * 0.5f ));
		const float alpha = t > 0.8f ? 1.0f - 0.6f * ( t - 0.8f ) / 0.2f : min( 1.0f, t * 12.0f );
		ZCoin_Art( ART_COIN, x, y, size, size, alpha );
	}

	// white coin from the badges to the ring
	if( s_bBack )
	{
		const float t = ( now - s_flBack ) / ZC_BACK;
		if( t >= 1.0f || t < -1.0f )
		{
			s_bBack = false;
			ZCoin_Medal( now, 1, false, true );
		}
		else if( t >= 0.0f )
		{
			const float s = t * ( 0.6f + 0.4f * t );
			const float size = h * scale * ( 0.085f + 0.02f * s );
			ZCoin_Art( ART_WHITE, bx + ( mx - bx ) * s, by + ( my - by ) * s, size, size, min( 1.0f, t * 6.0f ));
		}
	}

	s_flAlpha = max( 0.0f, min( s_pMedalAlpha->value, 1.0f ));
	if( now >= s_flMedal && now - s_flMedal < ZC_MEDAL )
		ZCoin_DrawMedal( now - s_flMedal, mx, my, h * scale );
	else if( preview )
	{
		const bool text = s_bMedalText, star = s_bMedalStar;
		const int number = s_iMedal;
		s_bMedalText = true;
		s_bMedalStar = false;
		s_iMedal = 1;
		ZCoin_DrawMedal( 1.0f, mx, my, h * scale );
		s_bMedalText = text;
		s_bMedalStar = star;
		s_iMedal = number;
	}

	gEngfuncs.pTriAPI->RenderMode( kRenderNormal );
	gEngfuncs.pTriAPI->Color4ub( 255, 255, 255, 255 );
}
