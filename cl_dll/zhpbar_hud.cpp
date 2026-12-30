/*
zhpbar_hud.cpp -- one health bar, above the head of the zombie that we aim at

The AMXX plugin zombie_plague40 sends the health with the user message
  "ZHp"  byte player, byte part of the full health 1-255 (0 = no bar)
to clients with the userinfo key cl_zhpbar 1: on every change, and all bars again every second.

Only for humans, and never more than one bar: of the zombie that is nearest to the crosshair,
or, when the crosshair is not near any zombie, of the last one that we hurt.
The bar is above the name tag (nametags.cpp). Green, yellow below 60%, red below 30%; the part
that was just shot away stays white for a moment and then runs out.

Console:
  cl_zhpbar 1/0        on, off
  hud_zhpbar_scale 1   size
  hud_zhpbar_aim 0.1   how near the crosshair must be, in screen heights (0 = on the body)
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
#define ZB_HURT   2.0f  // the zombie that we hurt keeps its bar this long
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
} zhpbar_t;

static cvar_t  *s_pOn, *s_pWall;
static zhpbar_t s_bar[MAX_PLAYERS + 1];
static float    s_flLast;
static int      s_iShown;          // zombie with the bar
static float    s_flShown = -10.0f; // last time that he was aimed at or hurt
static int      s_iHurt;           // last zombie that we hurt
static float    s_flHurt = -10.0f;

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
	CVAR_CREATE( "hud_zhpbar_scale", "1", FCVAR_ARCHIVE );
	s_pWall  = CVAR_CREATE( "hud_zhpbar_wall", "0", FCVAR_ARCHIVE );
	CVAR_CREATE( "hud_zhpbar_aim", "0.1", FCVAR_ARCHIVE );
	gEngfuncs.pfnHookUserMsg( "ZHp", ZHpBar_Msg );
}

void ZHpBar_VidInit( void )
{
	memset( s_bar, 0, sizeof( s_bar ));
	s_iShown = s_iHurt = 0;
	s_flShown = s_flHurt = -10.0f;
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

// distance from the crosshair to the body of the player in screen heights, 0 = on the body
static float ZHpBar_AimDistance( cl_entity_t *ent, float scale )
{
	Vector head = ent->origin + Vector( 0.0f, 0.0f, 32.0f * scale );
	Vector feet = ent->origin - Vector( 0.0f, 0.0f, 34.0f * scale );
	vec3_t a, b;
	if( gEngfuncs.pTriAPI->WorldToScreen( head, a ) || gEngfuncs.pTriAPI->WorldToScreen( feet, b ))
		return ( ent->origin - Vector( v_origin )).Length() < 80.0f ? 0.0f : 10.0f; // a part of him is behind the eye

	const float x1 = XPROJECT( a[0] ), y1 = YPROJECT( a[1] );
	const float x2 = XPROJECT( b[0] ), y2 = YPROJECT( b[1] );
	const float cx = ScreenWidth * 0.5f, cy = ScreenHeight * 0.5f;

	// from the middle of the screen to the line head - feet, minus half the body width
	const float dx = x2 - x1, dy = y2 - y1;
	const float len2 = dx * dx + dy * dy;
	float t = len2 > 0.0f ? (( cx - x1 ) * dx + ( cy - y1 ) * dy ) / len2 : 0.0f;
	t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
	const float ex = x1 + dx * t - cx, ey = y1 + dy * t - cy;
	const float away = ( sqrtf( ex * ex + ey * ey ) - sqrtf( len2 ) * 0.2f ) / ScreenHeight;
	return away > 0.0f ? away : 0.0f;
}

static float ZHpBar_Cvar( const char *name, float def, float lo, float hi )
{
	cvar_t *cv = gEngfuncs.pfnGetCvarPointer( name );
	const float v = cv ? cv->value : def;
	return v < lo ? lo : v > hi ? hi : v;
}

static float ZHpBar_Height( int player )
{
	const float gs = Giant_PlayerScale( player, false );
	return ZHpBar_Cvar( "cl_nametags_height", 44.0f, 20.0f, 80.0f ) * ( gs > 0.0f ? gs : 1.0f );
}

// smaller far away, like the name tag
static float ZHpBar_Far( float dist )
{
	const float f = dist > 512.0f ? 1.0f - 0.4f * (( dist - 512.0f ) / 1536.0f ) : 1.0f;
	return f < 0.6f ? 0.6f : f;
}

static int ZHpBar_BarHeight( float far_ )
{
	const int h = (int)( ScreenHeight * 0.016f * far_ * ZHpBar_Cvar( "hud_zhpbar_scale", 1.0f, 0.4f, 3.0f ) + 0.5f );
	return h < 4 ? 4 : h;
}

// room that the name tag takes above the place over the head
static int ZHpBar_TagHeight( float far_ )
{
	if( ZHpBar_Cvar( "cl_nametags", 1.0f, 0.0f, 1.0f ) == 0.0f || CL_IsFreeForAll( ))
		return 0;
	const float size = ZHpBar_Cvar( "cl_nametags_size", 1.6f, 0.5f, 3.0f ) * far_;
	return (int)( gHUD.GetCharHeight() * size ) + (int)( 3 * size ) / 2 + 2;
}

// for zlord_hud.cpp: name tag + bar
int ZHpBar_AboveHead( float dist )
{
	const float far_ = ZHpBar_Far( dist );
	return ZHpBar_TagHeight( far_ ) + ZHpBar_BarHeight( far_ ) + 7;
}

// from zdmg_hud.cpp: we hurt the zombie at this place
void ZHpBar_Hit( const vec3_t &origin )
{
	float best = 120.0f;
	for( int i = 1; i <= gEngfuncs.GetMaxClients() && i <= MAX_PLAYERS; i++ )
	{
		cl_entity_t *ent = s_bar[i].part > 0.0f ? gEngfuncs.GetEntityByIndex( i ) : NULL;
		if( !ent || !ent->player )
			continue;
		const float dist = ( ent->origin - Vector( origin )).Length();
		if( dist < best )
		{
			best = dist;
			s_iHurt = i;
			s_flHurt = gEngfuncs.GetClientTime();
		}
	}
}

bool ZSkill_Hidden( int id ); // [zskill] zskill_hud.cpp

// can this player have the bar now?
static bool ZHpBar_Usable( int i, cl_entity_t *local )
{
	cl_entity_t *ent = gEngfuncs.GetEntityByIndex( i );
	if( s_bar[i].part <= 0.0f || i == local->index || !ent || !ent->model || !ent->player || g_PlayerExtraInfo[i].dead )
		return false;
	if( ent->curstate.messagenum < local->curstate.messagenum || ( ent->curstate.effects & EF_NODRAW ))
		return false;
	if( ZSkill_Hidden( i )) // [zskill] invisible or behind black smoke
		return false;
	return s_pWall->value || ZHpBar_Visible( ent->origin + Vector( 0.0f, 0.0f, ZHpBar_Height( i ) - 12.0f ));
}

void ZHpBar_Draw( void )
{
	const float now = gEngfuncs.GetClientTime();
	float dt = now - s_flLast;
	s_flLast = now;
	if( dt < 0.0f || dt > 0.25f )
		dt = 0.0f;

	for( int i = 1; i <= MAX_PLAYERS; i++ )
	{
		zhpbar_t *b = &s_bar[i];
		if( now - b->updated > ZB_EXPIRE || now < b->updated - 1.0f )
			b->part = 0.0f;
		if( b->trail > b->part && now - b->hit > ZB_WAIT )
			b->trail -= ZB_FALL * dt;
		if( b->trail < b->part )
			b->trail = b->part;
	}

	// only for living humans: in Zombie Plague they are the Counter-Terrorists
	cl_entity_t *local = gEngfuncs.GetLocalPlayer();
	if( !s_pOn->value || gHUD.m_iIntermission || !local || g_iUser1
		|| g_PlayerExtraInfo[local->index].teamnumber != TEAM_CT || g_PlayerExtraInfo[local->index].dead )
	{
		s_iShown = 0;
		return;
	}

	// the zombie nearest to the crosshair, the front one when it is on several
	int best = 0;
	float bestAway = ZHpBar_Cvar( "hud_zhpbar_aim", 0.1f, 0.0f, 1.0f ) + 0.001f, bestDist = 0.0f;
	for( int i = 1; i <= gEngfuncs.GetMaxClients() && i <= MAX_PLAYERS; i++ )
	{
		if( s_bar[i].part <= 0.0f )
			continue;
		cl_entity_t *ent = gEngfuncs.GetEntityByIndex( i );
		if( !ent )
			continue;
		const float gs = Giant_PlayerScale( i, false );
		const float away = ZHpBar_AimDistance( ent, gs > 0.0f ? gs : 1.0f );
		const float dist = ( ent->origin - Vector( v_origin )).Length();
		if( away > bestAway || ( away == bestAway && dist >= bestDist ) || !ZHpBar_Usable( i, local ))
			continue;
		best = i;
		bestAway = away;
		bestDist = dist;
	}
	if( !best && s_iHurt && now >= s_flHurt && now - s_flHurt < ZB_HURT && ZHpBar_Usable( s_iHurt, local ))
		best = s_iHurt;

	if( best )
	{
		s_iShown = best;
		s_flShown = now;
	}
	const float gone = now - s_flShown - ZB_KEEP;
	if( !s_iShown || gone >= ZB_FADE || now < s_flShown || !ZHpBar_Usable( s_iShown, local ))
	{
		s_iShown = 0;
		return;
	}
	const float alpha = gone > 0.0f ? 1.0f - gone / ZB_FADE : 1.0f;

	const zhpbar_t *b = &s_bar[s_iShown];
	cl_entity_t *ent = gEngfuncs.GetEntityByIndex( s_iShown );
	Vector top = ent->origin + Vector( 0.0f, 0.0f, ZHpBar_Height( s_iShown ));
	vec3_t screen;
	if( gEngfuncs.pTriAPI->WorldToScreen( top, screen ))
		return; // behind us

	const float far_ = ZHpBar_Far(( ent->origin - Vector( v_origin )).Length());
	const int h = ZHpBar_BarHeight( far_ );
	int w = (int)( ScreenHeight * 0.20f * far_ * ZHpBar_Cvar( "hud_zhpbar_scale", 1.0f, 0.4f, 3.0f ));
	if( w < 24 ) w = 24;
	const int x = (int)XPROJECT( screen[0] ) - w / 2;
	const int y = (int)YPROJECT( screen[1] ) - ZHpBar_TagHeight( far_ ) - h - 3;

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
