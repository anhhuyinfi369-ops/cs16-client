/*
zlord_hud.cpp -- mark above the head of the zombie lord, seen through walls

The AMXX plugin zp_sub_hud_lord sends the place of the lord five times a second:
  "ZLord"  byte player, byte 1 = is the lord / 0 = no more, 3 shorts place
to clients with the userinfo key cl_zlord 1. So the mark also works when the server does not
send the player himself (far away, not in the PVS).

The mark is above the name tag (nametags.cpp) and the health bar (zhpbar_hud.cpp).

Console:
  cl_zlord 1/0         on, off
  hud_zlord_scale 1    size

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
#include "cdll_dll.h"
#include "pm_shared.h"
#include "zlord_art.h"

#define ZL_EXPIRE 1.5f // seconds without a message

extern vec3_t v_origin;
float Giant_PlayerScale( int entindex, bool local ); // view.cpp
int ZHpBar_AboveHead( float dist );                  // zhpbar_hud.cpp

typedef struct
{
	bool   on;
	float  updated;
	vec3_t place; // from the message
	vec3_t shown; // follows it smoothly
} zlord_t;

static cvar_t *s_pOn, *s_pScale;
static zlord_t s_lord[MAX_PLAYERS + 1];
static int     s_iTex;

static int ZLord_Msg( const char *pszName, int iSize, void *pbuf )
{
	BufferReader reader( pszName, pbuf, iSize );
	const int id = reader.ReadByte();
	const bool on = reader.ReadByte() != 0;
	const float x = reader.ReadShort(), y = reader.ReadShort(), z = reader.ReadShort();

	if( id < 1 || id > MAX_PLAYERS )
		return 1;

	zlord_t *l = &s_lord[id];
	l->place = Vector( x, y, z );
	if( !l->on || ( l->place - l->shown ).Length() > 300.0f )
		l->shown = l->place;
	l->on = on;
	l->updated = gEngfuncs.GetClientTime();
	return 1;
}

// from zdmg_hud.cpp: the server must know cl_zlord from the connect on
void ZLordHud_Init( void )
{
	s_pOn    = CVAR_CREATE( "cl_zlord", "1", FCVAR_ARCHIVE | FCVAR_USERINFO );
	s_pScale = CVAR_CREATE( "hud_zlord_scale", "1", FCVAR_ARCHIVE );
	gEngfuncs.pfnHookUserMsg( "ZLord", ZLord_Msg );
}

void ZLordHud_VidInit( void )
{
	memset( s_lord, 0, sizeof( s_lord ));
	s_iTex = 0;
}

void ZLordHud_Draw( void )
{
	const float now = gEngfuncs.GetClientTime();
	cl_entity_t *local = gEngfuncs.GetLocalPlayer();

	if( !s_pOn->value || !g_iXash || !local || gHUD.m_iIntermission )
		return;

	for( int i = 1; i <= MAX_PLAYERS; i++ )
	{
		zlord_t *l = &s_lord[i];
		if( !l->on )
			continue;
		if( now - l->updated > ZL_EXPIRE || now < l->updated - 1.0f )
		{
			l->on = false;
			continue;
		}
		if( i == local->index || ( g_iUser1 == OBS_IN_EYE && i == g_iUser2 ))
			continue;

		// the player himself moves more smoothly than the messages
		cl_entity_t *ent = gEngfuncs.GetEntityByIndex( i );
		if( ent && ent->model && ent->player && ent->curstate.messagenum >= local->curstate.messagenum )
			l->shown = ent->origin;
		else
			l->shown = l->shown + ( l->place - l->shown ) * min( 1.0f, gHUD.m_flTimeDelta * 8.0f );

		cvar_t *height = gEngfuncs.pfnGetCvarPointer( "cl_nametags_height" );
		const float gs = Giant_PlayerScale( i, false );
		Vector top = l->shown + Vector( 0.0f, 0.0f, ( height ? height->value : 44.0f ) * ( gs > 0.0f ? gs : 1.0f ));
		vec3_t screen;
		if( gEngfuncs.pTriAPI->WorldToScreen( top, screen ))
			continue; // behind us

		if( !s_iTex ) // "#": the picture is in the memory
			s_iTex = gRenderAPI.GL_LoadTexture( "#zlord_art.png", s_lordPng, sizeof( s_lordPng ), TF_CLAMP );
		if( !s_iTex )
			return;

		const float dist = ( l->shown - Vector( v_origin )).Length();
		float far_ = dist > 512.0f ? 1.0f - 0.35f * ( dist - 512.0f ) / 1536.0f : 1.0f;
		far_ = max( 0.65f, far_ );

		const float k = (float)TrueHeight / ScreenHeight;
		const float pulse = 1.0f + 0.05f * sinf( now * 4.0f );
		const float size = TrueHeight * 0.085f * far_ * max( 0.3f, min( s_pScale->value, 4.0f ));
		const float x = ( 1.0f + screen[0] ) * TrueWidth * 0.5f;
		const float y = ( 1.0f - screen[1] ) * TrueHeight * 0.5f - ZHpBar_AboveHead( dist ) * k - size * 0.55f;
		const float r = size * 0.5f * pulse;

		triangleapi_t *tri = gEngfuncs.pTriAPI;
		tri->RenderMode( kRenderTransAlpha );
		tri->CullFace( TRI_NONE );
		tri->Brightness( 1 );
		gRenderAPI.GL_SelectTexture( 0 );
		gRenderAPI.GL_Bind( 0, s_iTex );
		tri->Color4ub( 255, 255, 255, 255 );
		tri->Begin( TRI_QUADS );
		tri->TexCoord2f( 0, 0 ); tri->Vertex3f( x - r, y - r, 0 );
		tri->TexCoord2f( 0, 1 ); tri->Vertex3f( x - r, y + r, 0 );
		tri->TexCoord2f( 1, 1 ); tri->Vertex3f( x + r, y + r, 0 );
		tri->TexCoord2f( 1, 0 ); tri->Vertex3f( x + r, y - r, 0 );
		tri->End();
		tri->RenderMode( kRenderNormal );
	}
}
