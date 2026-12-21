/*
respawn_hud.cpp -- respawn countdown (TDM / DM / Gun Random / Knife modes)

When the local player dies and the server respawns players automatically,
this draws:
  * "RESPAWN" (gold, small caps) with a gold bar under it that fills up until
    the moment of the respawn, on a dark strip that fades out to the right
  * "You will not receive any damage for N seconds after respawn."
    (only when the server has spawn protection, mp_respawn_immunitytime)
  * next to the killer: Enemy / Distance / Hurt (Use: weapon)

Respawn delay: the ReGameDLL cvar mp_forcerespawn (seconds). It can be read on a
listen server (Create Server), server and client share the cvars there.
On other servers set hud_respawn_time by hand.

Console:
  hud_respawn 1/0         enable / disable
  hud_respawn_time 0      respawn delay in seconds, 0 = take mp_forcerespawn
  hud_respawn_enemy 1/0   show the killer info (Enemy / Distance / Hurt)
  hud_respawn_y 0.615     top of the strip, fraction of the screen height

Images: gfx/respawn/title.tga, bar.tga, strip.tga (32-bit with alpha,
cs16client-extras), can be replaced. Without them the text font is used.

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
#include "draw_util.h"

static cvar_t *s_pOn, *s_pTime, *s_pEnemy, *s_pPosY;
static cvar_t *s_pSvRespawn, *s_pSvImmunity;

// textures
#define TITLE_W 670.0f   // gfx/respawn/title.tga
#define TITLE_H 131.0f
static int  s_hTitle, s_hBar, s_hStrip;
static bool s_bTexTried, s_bTexOk;

// state of the current death
static bool  s_bActive;
static float s_flDeathTime;   // gHUD.m_flTime of the death
static float s_flDelay;       // seconds until the respawn
static int   s_iKiller;       // player index, 0 = no player (world, suicide)
static char  s_szKiller[64];
static char  s_szWeapon[32];
static vec3_t s_vecKiller;    // last known position of the killer
static vec3_t s_vecDeath;     // where we died
static bool  s_bKillerPos;
static int   s_iHurt;         // damage taken (health + armor) in this life

static void RespawnHud_Cvars( void )
{
	if( s_pOn )
		return;
	s_pOn    = CVAR_CREATE( "hud_respawn", "1", FCVAR_ARCHIVE );
	s_pTime  = CVAR_CREATE( "hud_respawn_time", "0", FCVAR_ARCHIVE );
	s_pEnemy = CVAR_CREATE( "hud_respawn_enemy", "1", FCVAR_ARCHIVE );
	s_pPosY  = CVAR_CREATE( "hud_respawn_y", "0.615", FCVAR_ARCHIVE );
}

// server cvars, only visible on a listen server; looked up again until found
// (the server is started after the client dll is loaded)
static float RespawnHud_ServerCvar( cvar_t **pp, const char *name )
{
	if( !*pp )
		*pp = gEngfuncs.pfnGetCvarPointer( name );
	return *pp ? (*pp)->value : 0.0f;
}

static float RespawnHud_Delay( void )
{
	if( s_pTime->value > 0.0f )
		return s_pTime->value;
	return RespawnHud_ServerCvar( &s_pSvRespawn, "mp_forcerespawn" );
}

// "ak47" -> "AK-47"
static const char *RespawnHud_WeaponName( const char *w )
{
	static const char *s_names[][2] =
	{
		{ "p228", "P228" }, { "glock18", "Glock-18" }, { "glock", "Glock-18" },
		{ "scout", "Scout" }, { "hegrenade", "HE Grenade" }, { "grenade", "HE Grenade" },
		{ "xm1014", "XM1014" }, { "mac10", "MAC-10" }, { "aug", "AUG" },
		{ "elite", "Dual Elites" }, { "fiveseven", "Five-SeveN" }, { "ump45", "UMP45" },
		{ "sg550", "SG550" }, { "galil", "Galil" }, { "famas", "FAMAS" },
		{ "usp", "USP" }, { "awp", "AWP" }, { "mp5navy", "MP5" }, { "m249", "M249" },
		{ "m3", "M3" }, { "m4a1", "M4A1" }, { "tmp", "TMP" }, { "g3sg1", "G3SG1" },
		{ "deagle", "Desert Eagle" }, { "sg552", "SG552" }, { "ak47", "AK-47" },
		{ "knife", "Knife" }, { "p90", "P90" }, { "kick", "Kick" },
	};

	for( size_t i = 0; i < sizeof( s_names ) / sizeof( s_names[0] ); i++ )
		if( !strcmp( w, s_names[i][0] ))
			return s_names[i][1];
	return w;
}

// ---------------------------------------------------------------------------
// called from the other parts of the HUD
// ---------------------------------------------------------------------------

// death.cpp, MsgFunc_DeathMsg. weapon without the "d_" prefix
void RespawnHud_OnDeathMsg( int killer, int victim, const char *weapon )
{
	RespawnHud_Cvars();

	cl_entity_t *local = gEngfuncs.GetLocalPlayer();
	if( !local || victim != local->index )
		return;

	s_flDelay = RespawnHud_Delay();
	if( !s_pOn->value || s_flDelay <= 0.0f )
	{
		s_bActive = false;
		return;
	}

	s_bActive = true;
	s_flDeathTime = gHUD.m_flTime;
	VectorCopy( local->origin, s_vecDeath );

	s_iKiller = 0;
	s_szKiller[0] = s_szWeapon[0] = 0;
	s_bKillerPos = false;

	if( killer >= 1 && killer <= MAX_PLAYERS && killer != victim )
	{
		hud_player_info_t info = {};
		gEngfuncs.pfnGetPlayerInfo( killer, &info );
		if( info.name && info.name[0] )
		{
			s_iKiller = killer;
			strncpy( s_szKiller, info.name, sizeof( s_szKiller ) - 1 );
			s_szKiller[sizeof( s_szKiller ) - 1] = 0;
			// no color codes ("^1") inside the name
			for( char *c = s_szKiller; *c; c++ )
				if( *c == '^' && c[1] >= '0' && c[1] <= '9' ) c[0] = c[1] = ' ';

			cl_entity_t *ent = gEngfuncs.GetEntityByIndex( killer );
			if( ent )
			{
				VectorCopy( ent->origin, s_vecKiller );
				s_bKillerPos = true;
			}
		}
	}

	if( weapon )
	{
		strncpy( s_szWeapon, RespawnHud_WeaponName( weapon ), sizeof( s_szWeapon ) - 1 );
		s_szWeapon[sizeof( s_szWeapon ) - 1] = 0;
	}
}

// health.cpp, MsgFunc_Damage. The damage of the last hit can come a frame
// after the death message, so it is still added for a moment after the death.
void RespawnHud_OnDamage( int armor, int health )
{
	if( s_bActive && gHUD.m_flTime - s_flDeathTime > 0.5f )
		return;
	s_iHurt += armor + health;
}

// ---------------------------------------------------------------------------
// drawing
// ---------------------------------------------------------------------------
static void RespawnHud_LoadTextures( void )
{
	if( s_bTexTried )
		return;
	s_bTexTried = true;

	s_hTitle = gRenderAPI.GL_LoadTexture( "gfx/respawn/title.tga", NULL, 0, TF_NOMIPMAP | TF_CLAMP );
	s_hBar   = gRenderAPI.GL_LoadTexture( "gfx/respawn/bar.tga", NULL, 0, TF_NOMIPMAP | TF_CLAMP );
	s_hStrip = gRenderAPI.GL_LoadTexture( "gfx/respawn/strip.tga", NULL, 0, TF_NOMIPMAP | TF_CLAMP );
	s_bTexOk = s_hTitle && s_hBar && s_hStrip;

	if( !s_bTexOk )
		gEngfuncs.Con_Printf( "^3Warning^7: hud_respawn: gfx/respawn/*.tga not found, using the text font\n" );
}

// whole texture (or the left part s1 of it) into a rectangle, real screen pixels
static void RespawnHud_Tex( int tex, float x, float y, float w, float h, float s1, int a )
{
	gRenderAPI.GL_Bind( 0, tex );
	gEngfuncs.pTriAPI->Color4ub( 255, 255, 255, a );
	gEngfuncs.pTriAPI->Begin( TRI_QUADS );
		gEngfuncs.pTriAPI->TexCoord2f( 0, 0 );  gEngfuncs.pTriAPI->Vertex3f( x, y, 0 );
		gEngfuncs.pTriAPI->TexCoord2f( 0, 1 );  gEngfuncs.pTriAPI->Vertex3f( x, y + h, 0 );
		gEngfuncs.pTriAPI->TexCoord2f( s1, 1 ); gEngfuncs.pTriAPI->Vertex3f( x + w, y + h, 0 );
		gEngfuncs.pTriAPI->TexCoord2f( s1, 0 ); gEngfuncs.pTriAPI->Vertex3f( x + w, y, 0 );
	gEngfuncs.pTriAPI->End();
}

// text with the scaled font of the touch buttons (same way as nametags.cpp),
// coordinates in HUD units
static int RH_Spacing( float scale )
{
	int sp = (int)( scale + 0.5f );
	return sp < 1 ? 1 : sp;
}

static int RH_StringWidth( const char *s, float scale )
{
	if( !g_iMobileAPIVersion )
		return DrawUtils::HudStringLen( s );

	int w = 0;
	for( ; *s; s++ )
		w += gMobileAPI.pfnDrawScaledCharacter( -8192, 0, (unsigned char)*s, 0, 0, 0, scale ) + RH_Spacing( scale );
	return w;
}

static void RH_DrawString( int x, int y, const char *s, int r, int g, int b, float scale )
{
	if( !g_iMobileAPIVersion )
	{
		DrawUtils::DrawHudString( x, y, ScreenWidth * 2, s, r, g, b, 0.0f );
		return;
	}
	for( ; *s; s++ )
		x += gMobileAPI.pfnDrawScaledCharacter( x, y, (unsigned char)*s, r, g, b, scale ) + RH_Spacing( scale );
}

// with a dark copy under it, so it can be read on bright walls
static void RH_DrawShadowed( int x, int y, const char *s, int r, int g, int b, float scale, float fade )
{
	int off = (int)( scale + 0.5f );
	if( off < 1 ) off = 1;
	RH_DrawString( x + off, y + off, s, 0, 0, 0, scale );
	RH_DrawString( x, y, s, (int)( r * fade ), (int)( g * fade ), (int)( b * fade ), scale );
}

static void RespawnHud_DrawEnemy( float fade )
{
	if( !s_pEnemy->value || !s_iKiller )
		return;

	// follow the killer while the server sends him to us
	cl_entity_t *local = gEngfuncs.GetLocalPlayer();
	cl_entity_t *ent = gEngfuncs.GetEntityByIndex( s_iKiller );
	if( local && ent && ent->curstate.messagenum == local->curstate.messagenum )
	{
		VectorCopy( ent->origin, s_vecKiller );
		s_bKillerPos = true;
	}

	char line[3][96];
	snprintf( line[0], sizeof( line[0] ), "Enemy: %s", s_szKiller );
	if( s_bKillerPos )
	{
		const float dist = ( Vector( s_vecKiller ) - Vector( s_vecDeath )).Length();
		snprintf( line[1], sizeof( line[1] ), "Distance:  %d", (int)( dist * 0.0254f + 0.5f )); // units -> meters
	}
	else
		line[1][0] = 0;
	if( s_szWeapon[0] )
		snprintf( line[2], sizeof( line[2] ), "Hurt (Use: %s): %d", s_szWeapon, s_iHurt );
	else
		snprintf( line[2], sizeof( line[2] ), "Hurt: %d", s_iHurt );

	const float scale = ScreenHeight * 0.03f / gHUD.GetCharHeight();
	const int lineH = (int)( ScreenHeight * 0.041f );

	// next to the killer on the screen, else above the RESPAWN strip
	int x = (int)( ScreenWidth * 0.285f ), y = (int)( ScreenHeight * ( s_pPosY->value - 0.16f ));
	if( s_bKillerPos )
	{
		vec3_t pos, screen;
		VectorCopy( s_vecKiller, pos );
		pos[2] += 8.0f;
		if( !gEngfuncs.pTriAPI->WorldToScreen( pos, screen ))
		{
			int sx = (int)XPROJECT( screen[0] ) + (int)( ScreenWidth * 0.015f );
			int sy = (int)YPROJECT( screen[1] );
			if( sx > 0 && sx < ScreenWidth * 0.8f && sy > ScreenHeight * 0.1f && sy < ScreenHeight * ( s_pPosY->value - 0.02f ) - lineH * 3 )
			{
				x = sx;
				y = sy;
			}
		}
	}

	for( int i = 0; i < 3; i++ )
	{
		if( !line[i][0] )
			continue;
		RH_DrawShadowed( x, y, line[i], 235, 225, 205, scale, fade );
		y += lineH;
	}
}

// hud_redraw.cpp, after the HUD
void RespawnHud_Draw( float flTime )
{
	RespawnHud_Cvars();

	cl_entity_t *local = gEngfuncs.GetLocalPlayer();
	const bool alive = local && local->index >= 1 && local->index <= MAX_PLAYERS && !g_PlayerExtraInfo[local->index].dead;

	// a new life: count the damage from zero
	static bool s_bWasDead;
	if( alive && s_bWasDead && !s_bActive )
		s_iHurt = 0;
	s_bWasDead = !alive;

	if( !s_bActive )
		return;

	const float t = flTime - s_flDeathTime;

	// map change, respawned, or the respawn did not happen (round end, team change...)
	if( t < 0.0f || ( alive && t > 0.5f ) || t > s_flDelay + 3.0f || !s_pOn->value || gHUD.m_iIntermission )
	{
		s_bActive = false;
		if( alive )
			s_iHurt = 0;
		return;
	}

	float progress = t / s_flDelay;
	if( progress > 1.0f ) progress = 1.0f;
	float fade = t / 0.3f; // fade in
	if( fade > 1.0f ) fade = 1.0f;
	const int a = (int)( 255 * fade );

	RespawnHud_LoadTextures();

	// layout, fractions of the screen
	const float W = TrueWidth, H = TrueHeight;
	const float bx0 = W * 0.285f, bx1 = W * 0.725f;
	const float ty = H * s_pPosY->value;
	const float barLen = ( bx1 - bx0 ) * 0.72f;

	if( s_bTexOk )
	{
		gEngfuncs.pTriAPI->RenderMode( kRenderTransTexture );
		gEngfuncs.pTriAPI->CullFace( TRI_NONE );
		gEngfuncs.pTriAPI->Brightness( 1 );
		gRenderAPI.GL_SelectTexture( 0 );

		RespawnHud_Tex( s_hStrip, bx0 - W * 0.011f, ty, bx1 - bx0 + W * 0.011f, H * 0.085f, 1.0f, a );

		// faint track, then the gold part
		RespawnHud_Tex( s_hStrip, bx0, ty + H * 0.063f, barLen, H * 0.0126f, 0.02f, a / 3 );
		if( progress > 0.0f )
			RespawnHud_Tex( s_hBar, bx0, ty + H * 0.063f, barLen * progress, H * 0.0126f, 1.0f, a );

		const float th = H * 0.052f;
		RespawnHud_Tex( s_hTitle, bx0, ty + H * 0.011f, th * TITLE_W / TITLE_H, th, 1.0f, a );

		gEngfuncs.pTriAPI->RenderMode( kRenderNormal );
		gEngfuncs.pTriAPI->Color4ub( 255, 255, 255, 255 );
	}
	else
	{
		// no images: plain text and boxes, HUD units
		const float k = (float)ScreenWidth / W;
		const float scale = ScreenHeight * 0.05f / gHUD.GetCharHeight();
		RH_DrawShadowed( (int)( bx0 * k ), (int)(( ty + H * 0.005f ) * k ), "RESPAWN", 255, 215, 120, scale, fade );
		int bx = (int)( bx0 * k ), by = (int)(( ty + H * 0.063f ) * k ), bl = (int)( barLen * k ), bh = (int)( H * 0.0126f * k ) + 1;
		FillRGBABlend( bx, by, bl, bh, 0, 0, 0, a / 2 );
		FillRGBABlend( bx, by, (int)( bl * progress ), bh, 235, 200, 90, a );
	}

	// spawn protection line, centered under the strip
	const int immunity = (int)( RespawnHud_ServerCvar( &s_pSvImmunity, "mp_respawn_immunitytime" ) + 0.5f );
	if( immunity > 0 )
	{
		char sub[128];
		snprintf( sub, sizeof( sub ), "You will not receive any damage for %d second%s after respawn.", immunity, immunity == 1 ? "" : "s" );
		const float scale = ScreenHeight * 0.032f / gHUD.GetCharHeight();
		const int w = RH_StringWidth( sub, scale );
		const int y = (int)( ScreenHeight * ( s_pPosY->value + 0.108f ));
		RH_DrawShadowed( ScreenWidth / 2 - w / 2, y, sub, 225, 225, 215, scale, fade );
	}

	RespawnHud_DrawEnemy( fade );
}
