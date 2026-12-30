/*
zdmg_hud.cpp -- damage that we do to zombies: message of the plugin, optional numbers

The AMXX plugin zombie_plague40 sends the damage that was really taken with the user message
  "ZDmg"  byte flags (1 head shot, 2 killed), long damage, short x, y, z (place of the hit)
only to clients with the userinfo key cl_zdmg 1.

The effect that is shown is in zcoin_hud.cpp: coins, badges and the KILL medal.

This file also has plain numbers, off by default (hud_zdmg_numbers 1): every hit throws its
number out of the place of the hit. Yellow: body, orange with "HEADSHOT": head, red with
"KILL": the last hit. A small cross on the crosshair belongs to them.

Console:
  cl_zdmg 1/0            the plugin sends the damage at all (coins and numbers)
  hud_zdmg_numbers 0/1   the numbers
  hud_zdmg_scale 1       size of the numbers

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
#include "parsemsg.h"
#include "triangleapi.h"
#include "zdmg_atlas.h"

#define ZD_MAX       32
#define ZD_LIFE      0.95f
#define ZD_LIFE_KILL 1.5f
#define ZD_MARK      0.22f
#define ZD_MARK_KILL 0.45f

enum { ZD_HEAD = 1, ZD_KILL = 2 };
enum { CELL_HEADSHOT = 10, CELL_KILL = 11 };

typedef struct
{
	float  start, life;
	int    flags;
	int    damage;
	vec3_t origin;
	float  vx, vy; // of the screen height per second, up is negative
} zdmg_t;

void ZCoinHud_Init( void ); // zcoin_hud.cpp
void ZCoinHud_VidInit( void );
void ZCoinHud_Hit( int damage, bool killed, const vec3_t &origin );
void ZCoinHud_Draw( void );

void ZHpBar_Init( void ); // zhpbar_hud.cpp
void ZHpBar_VidInit( void );
void ZHpBar_Draw( void );
void ZHpBar_Hit( const vec3_t &origin );

void ZLordHud_Init( void ); // zlord_hud.cpp
void ZLordHud_VidInit( void );
void ZLordHud_Draw( void );
void ZHeroHud_VidInit( void ); // zhero_hud.cpp
void ZScoreHud_Init( void );   // zscore_hud.cpp
void ZScoreHud_VidInit( void );
void ZScoreHud_Draw( bool over );
void ZSkillHud_Init( void );   // zskill_hud.cpp
void ZSkillHud_VidInit( void );
void ZSkillHud_DrawUnder( void );

static cvar_t *s_pOn, *s_pScale, *s_pNumbers;
static zdmg_t  s_num[ZD_MAX];
static int     s_iNext, s_iSide;
static float   s_flMark = -10.0f;
static int     s_iMarkFlags;
static int     s_iTex;

static int ZDmg_Msg( const char *pszName, int iSize, void *pbuf )
{
	BufferReader reader( pszName, pbuf, iSize );
	const float now = gEngfuncs.GetClientTime();

	const int flags = reader.ReadByte();
	const int damage = reader.ReadLong();
	const float x = reader.ReadShort(), y = reader.ReadShort(), z = reader.ReadShort();

	if( damage <= 0 )
		return 1;

	ZHpBar_Hit( Vector( x, y, z ));
	ZCoinHud_Hit( damage, ( flags & ZD_KILL ) != 0, Vector( x, y, z ));
	if( !s_pNumbers->value )
		return 1;

	zdmg_t *n = &s_num[s_iNext];
	s_iNext = ( s_iNext + 1 ) % ZD_MAX;

	n->start = now;
	n->life = ( flags & ZD_KILL ) ? ZD_LIFE_KILL : ZD_LIFE;
	n->flags = flags;
	n->damage = damage;
	n->origin = Vector( x, y, z );

	// left and right in turn, so the numbers of an automatic gun do not cover each other
	s_iSide = !s_iSide;
	n->vx = gEngfuncs.pfnRandomFloat( 0.10f, 0.42f ) * ( s_iSide ? 1.0f : -1.0f );
	n->vy = -gEngfuncs.pfnRandomFloat( 0.28f, 0.56f );
	if( flags & ZD_KILL )
	{
		n->vx *= 0.3f;
		n->vy = -0.40f;
	}

	// a kill mark is not replaced by the next normal hit
	if( ( flags & ZD_KILL ) || !( s_iMarkFlags & ZD_KILL ) || now - s_flMark > ZD_MARK_KILL || now < s_flMark )
	{
		s_flMark = now;
		s_iMarkFlags = flags;
	}
	return 1;
}

// from hud.cpp (CHud::Init): the server must know cl_zdmg from the connect on
void ZDmgHud_Init( void )
{
	s_pOn     = CVAR_CREATE( "cl_zdmg", "1", FCVAR_ARCHIVE | FCVAR_USERINFO );
	s_pScale  = CVAR_CREATE( "hud_zdmg_scale", "1", FCVAR_ARCHIVE );
	s_pNumbers = CVAR_CREATE( "hud_zdmg_numbers", "0", FCVAR_ARCHIVE );
	ZCoinHud_Init();
	ZHpBar_Init();
	ZLordHud_Init();
	ZScoreHud_Init();
	ZSkillHud_Init();
	gEngfuncs.pfnHookUserMsg( "ZDmg", ZDmg_Msg );
}

// from hud.cpp (CHud::VidInit): new map or server
void ZDmgHud_VidInit( void )
{
	memset( s_num, 0, sizeof( s_num ));
	s_flMark = -10.0f;
	s_iMarkFlags = 0;
	s_iTex = 0;
	ZCoinHud_VidInit();
	ZHpBar_VidInit();
	ZLordHud_VidInit();
	ZHeroHud_VidInit();
	ZScoreHud_VidInit();
	ZSkillHud_VidInit();
}

static bool ZDmg_LoadTexture( void )
{
	if( s_iTex )
		return true;

	// white with the alpha of the letter in the left half, of its outline in the right half
	const int w = ZD_ATLAS_W, h = ZD_ATLAS_H;
	byte *rgba = new byte[w * 2 * h * 4];
	int at = 0;

	memset( rgba, 255, w * 2 * h * 4 );
	for( size_t i = 0; i + 1 < sizeof( s_atlas ); i += 2 )
	{
		for( int k = 0; k < s_atlas[i] && at < w * h; k++, at++ )
		{
			byte *row = rgba + ( at / w ) * w * 2 * 4;
			row[( at % w ) * 4 + 3] = ( s_atlas[i + 1] >> 4 ) * 17;
			row[( w + at % w ) * 4 + 3] = ( s_atlas[i + 1] & 15 ) * 17;
		}
	}

	s_iTex = gRenderAPI.GL_CreateTexture( "*zdmg_font", w * 2, h, rgba, (texFlags_t)( TF_NOMIPMAP | TF_CLAMP | TF_HAS_ALPHA ));
	delete[] rgba;
	return s_iTex != 0;
}

static void ZDmg_Color( const int *c, float alpha )
{
	gEngfuncs.pTriAPI->Color4ub( c[0], c[1], c[2], (byte)( 255.0f * max( 0.0f, min( alpha, 1.0f ))));
}

// x, y: top left corner of the letter with its border, k: screen pixels for one pixel of the atlas.
// The engine draws with flat shading, so a color ramp is made of slices.
static void ZDmg_Cell( int cell, float x, float y, float k, bool outline, const int *top, const int *bottom, float alpha )
{
	triangleapi_t *tri = gEngfuncs.pTriAPI;
	const int slices = outline ? 1 : 8;
	const int u = s_cell[cell].x + ( outline ? ZD_ATLAS_W : 0 );
	const float u0 = u / (float)( ZD_ATLAS_W * 2 ), u1 = ( u + s_cell[cell].w ) / (float)( ZD_ATLAS_W * 2 );
	const float x1 = x + s_cell[cell].w * k;

	for( int i = 0; i < slices; i++ )
	{
		const float a = s_cell[cell].h * i / (float)slices, b = s_cell[cell].h * ( i + 1 ) / (float)slices;
		const float v0 = ( s_cell[cell].y + a ) / ZD_ATLAS_H, v1 = ( s_cell[cell].y + b ) / ZD_ATLAS_H;
		const float f = slices > 1 ? i / (float)( slices - 1 ) : 0.0f;
		int c[3];
		for( int j = 0; j < 3; j++ )
			c[j] = (int)( top[j] + ( bottom[j] - top[j] ) * f );

		ZDmg_Color( c, alpha );
		tri->TexCoord2f( u0, v0 ); tri->Vertex3f( x, y + a * k, 0 );
		tri->TexCoord2f( u0, v1 ); tri->Vertex3f( x, y + b * k, 0 );
		tri->TexCoord2f( u1, v1 ); tri->Vertex3f( x1, y + b * k, 0 );
		tri->TexCoord2f( u1, v0 ); tri->Vertex3f( x1, y + a * k, 0 );
	}
}

static const int s_dark[3] = { 24, 10, 4 };

static void ZDmg_DrawNumber( const zdmg_t *n, float age, float sx, float sy, float height )
{
	static const int body[2][3] = { { 255, 250, 180 }, { 255, 160, 0 } };
	static const int head[2][3] = { { 255, 214, 70 }, { 255, 60, 0 } };
	static const int kill[2][3] = { { 255, 120, 80 }, { 215, 0, 0 } };
	const int ( *col )[3] = ( n->flags & ZD_KILL ) ? kill : ( n->flags & ZD_HEAD ) ? head : body;

	char text[16];
	snprintf( text, sizeof( text ), "%d", n->damage );

	// pops up big, then its own size
	float size = ( n->flags & ZD_KILL ) ? 0.068f : ( n->flags & ZD_HEAD ) ? 0.062f : 0.048f;
	const float pop = age < 0.14f ? 1.0f - age / 0.14f : 0.0f;
	size *= 1.0f + 0.7f * pop * pop;
	const float k = size * height * max( 0.3f, min( s_pScale->value, 3.0f )) / 72.0f;

	const float left = n->life - age;
	const float alpha = left < 0.35f ? left / 0.35f : 1.0f;

	int width = 0;
	for( const char *c = text; *c; c++ )
		width += s_cell[*c - '0'].advance;

	const float x0 = sx - width * k * 0.5f, y0 = sy - s_cell[0].h * k * 0.5f;

	gEngfuncs.pTriAPI->Begin( TRI_QUADS );
	for( int pass = 0; pass < 2; pass++ )
	{
		float x = x0;
		for( const char *c = text; *c; c++ )
		{
			const int i = *c - '0';
			ZDmg_Cell( i, x, y0, k, !pass, pass ? col[0] : s_dark, pass ? col[1] : s_dark, alpha );
			x += s_cell[i].advance * k;
		}

		if( n->flags & ( ZD_KILL | ZD_HEAD ))
		{
			const int i = ( n->flags & ZD_KILL ) ? CELL_KILL : CELL_HEADSHOT;
			const float kl = k * (( n->flags & ZD_KILL ) ? 0.8f : 0.55f );
			ZDmg_Cell( i, sx - s_cell[i].w * kl * 0.5f, y0 - ( s_cell[i].h - 6 ) * kl, kl, !pass, pass ? col[0] : s_dark, pass ? col[1] : s_dark, alpha );
		}
	}
	gEngfuncs.pTriAPI->End();
}

// four short strokes around the middle of the screen
static void ZDmg_DrawMarker( float age, float life, float w, float h )
{
	static const int white[3] = { 255, 255, 255 }, orange[3] = { 255, 150, 20 }, red[3] = { 255, 40, 25 };
	const int *col = ( s_iMarkFlags & ZD_KILL ) ? red : ( s_iMarkFlags & ZD_HEAD ) ? orange : white;
	triangleapi_t *tri = gEngfuncs.pTriAPI;
	const float f = age / life, alpha = 1.0f - f * f;
	const float big = ( s_iMarkFlags & ZD_KILL ) ? 1.5f : 1.0f;
	const float in = h * 0.011f * big * ( 1.0f + 0.5f * f ), out = in + h * 0.016f * big;
	const float u = ( ZD_ATLAS_W - 6 ) / (float)( ZD_ATLAS_W * 2 ), v = ( ZD_ATLAS_H - 6 ) / (float)ZD_ATLAS_H;

	tri->Begin( TRI_QUADS );
	for( int pass = 0; pass < 2; pass++ )
	{
		const float t = max( 0.75f, h * 0.0014f ) * big + ( pass ? 0.0f : max( 1.0f, h * 0.0011f )); // half width
		const float a = in - ( pass ? 0.0f : t * 0.5f ), b = out + ( pass ? 0.0f : t * 0.5f );

		ZDmg_Color( pass ? col : s_dark, pass ? alpha : alpha * 0.7f );
		for( int i = 0; i < 4; i++ )
		{
			const float dx = ( i & 1 ) ? 0.7071f : -0.7071f, dy = ( i & 2 ) ? 0.7071f : -0.7071f;
			const float x = w * 0.5f, y = h * 0.5f;

			tri->TexCoord2f( u, v ); tri->Vertex3f( x + dx * a - dy * t, y + dy * a + dx * t, 0 );
			tri->TexCoord2f( u, v ); tri->Vertex3f( x + dx * b - dy * t, y + dy * b + dx * t, 0 );
			tri->TexCoord2f( u, v ); tri->Vertex3f( x + dx * b + dy * t, y + dy * b - dx * t, 0 );
			tri->TexCoord2f( u, v ); tri->Vertex3f( x + dx * a + dy * t, y + dy * a - dx * t, 0 );
		}
	}
	tri->End();
}

// hud_redraw.cpp, under the HUD
void ZDmgHud_Draw( float flTime )
{
	ZSkillHud_DrawUnder(); // smoke before the eyes
	ZHpBar_Draw(); // under the coins
	ZLordHud_Draw();
	ZScoreHud_Draw( false );

	if( !s_pOn || !s_pOn->value || !g_iXash )
		return;

	ZCoinHud_Draw();

	const float now = gEngfuncs.GetClientTime();
	const float markLife = ( s_iMarkFlags & ZD_KILL ) ? ZD_MARK_KILL : ZD_MARK;
	const bool mark = now >= s_flMark && now - s_flMark < markLife;
	bool any = mark;

	for( int i = 0; i < ZD_MAX && !any; i++ )
		any = s_num[i].life > 0.0f;
	if( !any || !ZDmg_LoadTexture( ))
		return;

	const float w = TrueWidth, h = TrueHeight;

	gEngfuncs.pTriAPI->RenderMode( kRenderTransAlpha );
	gEngfuncs.pTriAPI->CullFace( TRI_NONE );
	gEngfuncs.pTriAPI->Brightness( 1 );
	gRenderAPI.GL_SelectTexture( 0 );
	gRenderAPI.GL_Bind( 0, s_iTex );

	// the oldest first, the newest lies on top
	for( int i = 0; i < ZD_MAX; i++ )
	{
		zdmg_t *n = &s_num[( s_iNext + i ) % ZD_MAX];
		if( n->life <= 0.0f )
			continue;

		const float age = now - n->start;
		if( age < 0.0f || age >= n->life )
		{
			n->life = 0.0f;
			continue;
		}

		vec3_t screen;
		if( gEngfuncs.pTriAPI->WorldToScreen( n->origin, screen ))
			continue; // behind us

		const float gravity = ( n->flags & ZD_KILL ) ? 0.42f : 0.95f;
		const float x = ( 1.0f + screen[0] ) * w * 0.5f + n->vx * age * h;
		const float y = ( 1.0f - screen[1] ) * h * 0.5f + ( n->vy * age + 0.5f * gravity * age * age ) * h;
		if( x < -h || x > w + h || y < -h || y > h * 2.0f )
			continue;
		ZDmg_DrawNumber( n, age, x, y, h );
	}

	if( mark )
		ZDmg_DrawMarker( now - s_flMark, markLife, w, h );

	gEngfuncs.pTriAPI->RenderMode( kRenderNormal );
	gEngfuncs.pTriAPI->Color4ub( 255, 255, 255, 255 );
}
