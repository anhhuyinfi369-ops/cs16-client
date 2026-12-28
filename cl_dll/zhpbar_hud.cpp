/*
zhpbar_hud.cpp -- health bar above the head of the zombie that we aim at

The AMXX plugin zombie_plague40 sends the health with the user message
  "ZHp"  byte player, byte part of the full health 1-255 (0 = no bar)
to clients with the userinfo key cl_zhpbar 1: on every change, and all bars again every second.

Only shown while the crosshair is on the zombie or near it, and a moment longer.
The bar is above the name tag (nametags.cpp). Green, yellow below 60%, red below 30%; the part
that was just shot away stays white for a moment and then runs out.

Console:
  cl_zhpbar 1/0        on, off
  hud_zhpbar_scale 1   size
  hud_zhpbar_aim 0.1   how near the crosshair must be, in screen heights (0 = every zombie in sight)
  hud_zhpbar_wall 0    1 = also behind walls

This program is free software; you can redistribute it and/or modify it
under the terms of the GNU General Public License as published by the
Free Software Foundation; either version 2 of the License, or (at
your option) any later version.
*/

#include <string.h>
#include <math.h>

#include "hud.h"
#include "cl_util.h"
#include "parsemsg.h"
#include "triangleapi.h"
#include "event_api.h"
#include "pm_defs.h"
#include "cdll_dll.h"
#include "pm_shared.h"

#define ZB_EXPIRE 3.5f  // seconds without a message (lost packet, plugin stopped)
#define ZB_WAIT   0.35f // the lost part stays white this long
#define ZB_KEEP   0.4f  // stays this long after the crosshair left the zombie
#define ZB_FADE   0.25f // and then fades out
#define ZB_FALL   0.9f  // and then gets shorter by this part of the bar per second

extern vec3_t v_origin;
float Giant_PlayerScale( int entindex, bool local ); // view.cpp
bool CL_IsFreeForAll( void );                        // nametags.cpp

typedef struct
{
	float part;    // 0..1, 0 = no bar
	float trail;   // end of the white part
	float hit;     // time of the last loss
	float updated; // time of the last message
	float aimed;   // last time the crosshair was near
} zhpbar_t;

static cvar_t  *s_pOn, *s_pScale, *s_pWall, *s_pAim;
static zhpbar_t s_bar[MAX_PLAYERS + 1];
static float    s_flLast;

static int ZHpBar_Msg( const char *pszName, int iSize, void *pbuf )
{
	BufferReader reader( pszName, pbuf, iSize );
	const int id = reader.ReadByte();
	const float part = reader.ReadByte() / 255.0f;

	if( id < 1 || id > MAX_PLAYERS )
		return 1;

	zhpbar_t *b = &s_bar[id];
	const float now = gEngfuncs.GetClientTime();

	if( part < b->part )
		b->hit = now;
	else if( b->part <= 0.0f || part > b->trail )
		b->trail = part;
	b->part = part;
	b->updated = now;
	return 1;
}

// the server must know cl_zhpbar from the connect on
void ZHpBar_Init( void )
{
	s_pOn    = CVAR_CREATE( "cl_zhpbar", "1", FCVAR_ARCHIVE | FCVAR_USERINFO );
	s_pScale = CVAR_CREATE( "hud_zhpbar_scale", "1", FCVAR_ARCHIVE );
	s_pWall  = CVAR_CREATE( "hud_zhpbar_wall", "0", FCVAR_ARCHIVE );
	s_pAim   = CVAR_CREATE( "hud_zhpbar_aim", "0.1", FCVAR_ARCHIVE );
	gEngfuncs.pfnHookUserMsg( "ZHp", ZHpBar_Msg );
}

void ZHpBar_VidInit( void )
{
	memset( s_bar, 0, sizeof( s_bar ));
	for( int i = 0; i <= MAX_PLAYERS; i++ )
		s_bar[i].aimed = -10.0f;
	s_flLast = 0.0f;
}

static bool ZHpBar_Visible( Vector point )
{
	pmtrace_t tr;
	gEngfuncs.pEventAPI->EV_SetUpPlayerPrediction( false, true );
	gEngfuncs.pEventAPI->EV_PushPMStates();
	gEngfuncs.pEventAPI->EV_SetSolidPlayers( -1 );
	gEngfuncs.pEventAPI->EV_SetTraceHull( 2 );
	gEngfuncs.pEventAPI->EV_PlayerTrace( v_origin, point, PM_WORLD_ONLY, -1, &tr );
	gEngfuncs.pEventAPI->EV_PopPMStates();
	return tr.fraction >= 0.98f;
}

// is the crosshair on the body of the player or near it?
static bool ZHpBar_Aimed( cl_entity_t *ent, float scale )
{
	if( s_pAim->value <= 0.0f )
		return true;

	Vector head = ent->origin + Vector( 0.0f, 0.0f, 32.0f * scale );
	Vector feet = ent->origin - Vector( 0.0f, 0.0f, 34.0f * scale );
	vec3_t a, b;
	if( gEngfuncs.pTriAPI->WorldToScreen( head, a ) || gEngfuncs.pTriAPI->WorldToScreen( feet, b ))
		return true; // so close that a part of him is behind the eye

	const float x1 = XPROJECT( a[0] ), y1 = YPROJECT( a[1] );
	const float x2 = XPROJECT( b[0] ), y2 = YPROJECT( b[1] );
	const float cx = ScreenWidth * 0.5f, cy = ScreenHeight * 0.5f;

	// distance from the middle of the screen to the line head - feet, minus half the body width
	const float dx = x2 - x1, dy = y2 - y1;
	const float len2 = dx * dx + dy * dy;
	float t = len2 > 0.0f ? (( cx - x1 ) * dx + ( cy - y1 ) * dy ) / len2 : 0.0f;
	t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
	const float ex = x1 + dx * t - cx, ey = y1 + dy * t - cy;
	const float reach = ScreenHeight * s_pAim->value + sqrtf( len2 ) * 0.2f;
	return ex * ex + ey * ey <= reach * reach;
}

static float ZHpBar_Cvar( const char *name, float def, float lo, float hi )
{
	cvar_t *cv = gEngfuncs.pfnGetCvarPointer( name );
	const float v = cv ? cv->value : def;
	return v < lo ? lo : v > hi ? hi : v;
}

void ZHpBar_Draw( void )
{
	const float now = gEngfuncs.GetClientTime();
	float dt = now - s_flLast;
	s_flLast = now;
	if( dt < 0.0f || dt > 0.25f )
		dt = 0.0f;

	cl_entity_t *local = gEngfuncs.GetLocalPlayer();
	if( !s_pOn->value || gHUD.m_iIntermission || !local )
		return;

	// the same place and size as the name tag, so the bar is always right above it
	const bool tags = ZHpBar_Cvar( "cl_nametags", 1.0f, 0.0f, 1.0f ) != 0.0f && !CL_IsFreeForAll();
	const float tagSize = ZHpBar_Cvar( "cl_nametags_size", 1.6f, 0.5f, 3.0f );
	const float height = ZHpBar_Cvar( "cl_nametags_height", 44.0f, 20.0f, 80.0f );
	const float size = s_pScale->value < 0.4f ? 0.4f : s_pScale->value > 3.0f ? 3.0f : s_pScale->value;

	for( int i = 1; i <= gEngfuncs.GetMaxClients() && i <= MAX_PLAYERS; i++ )
	{
		zhpbar_t *b = &s_bar[i];
		if( b->part <= 0.0f )
			continue;
		if( now - b->updated > ZB_EXPIRE || now < b->updated - 1.0f )
		{
			b->part = 0.0f;
			continue;
		}
		if( b->trail > b->part && now - b->hit > ZB_WAIT )
			b->trail -= ZB_FALL * dt;
		if( b->trail < b->part )
			b->trail = b->part;

		cl_entity_t *ent = gEngfuncs.GetEntityByIndex( i );
		if( i == local->index || !ent || !ent->model || !ent->player || g_PlayerExtraInfo[i].dead )
			continue;
		if( ent->curstate.messagenum < local->curstate.messagenum || ( ent->curstate.effects & EF_NODRAW ))
			continue;
		if( g_iUser1 == OBS_IN_EYE && i == g_iUser2 )
			continue; // we look through his eyes

		float gs = Giant_PlayerScale( i, false );
		if( gs <= 0.0f )
			gs = 1.0f;
		if( ZHpBar_Aimed( ent, gs ))
			b->aimed = now;
		const float gone = now - b->aimed - ZB_KEEP;
		if( gone >= ZB_FADE || now < b->aimed )
			continue;
		const float alpha = gone > 0.0f ? 1.0f - gone / ZB_FADE : 1.0f;

		Vector top = ent->origin + Vector( 0.0f, 0.0f, height * gs);
		vec3_t screen;
		if( gEngfuncs.pTriAPI->WorldToScreen( top, screen ))
			continue; // behind us
		const int sx = (int)XPROJECT( screen[0] ), sy = (int)YPROJECT( screen[1] );
		if( sx < -200 || sx > ScreenWidth + 200 || sy < -50 || sy > ScreenHeight + 50 )
			continue;
		if( !s_pWall->value && !ZHpBar_Visible( top - Vector( 0.0f, 0.0f, 12.0f )))
			continue;

		// smaller far away, like the name tag
		const float dist = ( ent->origin - Vector( v_origin )).Length();
		float far_ = dist > 512.0f ? 1.0f - 0.4f * (( dist - 512.0f ) / 1536.0f ) : 1.0f;
		if( far_ < 0.6f ) far_ = 0.6f;

		int w = (int)( ScreenHeight * 0.20f * far_ * size );
		int h = (int)( ScreenHeight * 0.016f * far_ * size + 0.5f );
		if( w < 24 ) w = 24;
		if( h < 4 ) h = 4;
		const int x = sx - w / 2;
		int y = sy - h - 3;
		if( tags )
			y -= (int)( gHUD.GetCharHeight() * tagSize * far_ ) + (int)( 3 * tagSize * far_ ) / 2 + 2;

		int r = 70, g = 215, bl = 60;
		if( b->part < 0.3f )      { r = 235; g = 45;  bl = 35; }
		else if( b->part < 0.6f ) { r = 250; g = 190; bl = 30; }

		int full = (int)( w * b->part + 0.5f );
		if( full < 1 ) full = 1;
		const int trail = (int)( w * b->trail + 0.5f );
		const int shade = h / 2;

		FillRGBABlend( x - 2, y - 2, w + 4, h + 4, 0, 0, 0, (int)( 200 * alpha ));
		FillRGBABlend( x, y, w, h, 70, 18, 18, (int)( 200 * alpha ));
		if( trail > full )
			FillRGBABlend( x + full, y, trail - full, h, 255, 245, 225, (int)( 240 * alpha ));
		FillRGBABlend( x, y, full, h, r, g, bl, (int)( 255 * alpha ));
		FillRGBABlend( x, y + h - shade, full, shade, 0, 0, 0, (int)( 70 * alpha )); // darker lower half
	}
}
