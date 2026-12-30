/*
nametags.cpp -- [nametags] cs16client patch

1) Name above the head of every player, seen through walls:
       [BOT] Name      (bots, "*bot" key of the player info)
       [PLAYER] Name   (real players)
   [BOT] / [PLAYER] are yellow / green, the name has the color of the team
   (red = Terrorists, blue = Counter-Terrorists). Far away the text gets smaller.

   Cvars (saved in config.cfg):
     cl_nametags        1    0 = off
     cl_nametags_wall   1    1 = also behind walls, 0 = only players you can see
     cl_nametags_enemy  1    1 = enemies too, 0 = only teammates
     cl_nametags_dist   0    longest distance in units (0 = no limit)
     cl_nametags_size   1.6  size of the text (0.5 .. 3)
     cl_nametags_bg     110  opacity of the black box behind the text (0 = no box)
     cl_nametags_height 44   height above the player origin (20 .. 80)
   In free for all modes (mp_freeforall 1) no names are drawn.

   A normal server sends only the players that are near you: players far away behind
   many walls are not sent, so their names cannot be drawn. regamedll_patch/patch_nametags.py
   (cvar mp_nametags_all 1) makes the server send all players.

2) Information for the menus (the menu cannot read it itself), once every half second:
     _cl_team_t / _cl_team_ct   members of the team: "b|name|frags|deaths;p|name|...;"
                                (b = bot, p = player)
     _cl_score                  "<T wins> <CT wins>"
   (the buy menu reads the money from cscl_currentmoney, already set by the client)

3) Auto join (Create Server window, tab "Player"): the menu sets _ui_autojoin "<team> <class>"
   when the game is started. The first team menu then sends "jointeam <team>" and the class
   menu "joinclass <class>" without showing them. team: 1 T, 2 CT, 5 auto, 6 spectator;
   class: 0 random, 1..4 normal classes, 5..8 their female versions (joinclass 11..14).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "hud.h"
#include "cl_util.h"
#include "draw_util.h"
#include "pm_defs.h"
#include "event_api.h"
#include "triangleapi.h"
#include "cdll_dll.h"
#include "pm_shared.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

extern vec3_t v_origin;
float Giant_PlayerScale( int entindex, bool local ); // view.cpp

static cvar_t *s_pTags, *s_pTagsWall, *s_pTagsEnemy, *s_pTagsDist, *s_pTagsSize, *s_pTagsBg, *s_pTagsHeight;

static void NameTags_Cvars( void )
{
	if( s_pTags )
		return;
	s_pTags      = CVAR_CREATE( "cl_nametags", "1", FCVAR_ARCHIVE );
	s_pTagsWall  = CVAR_CREATE( "cl_nametags_wall", "1", FCVAR_ARCHIVE );
	s_pTagsEnemy = CVAR_CREATE( "cl_nametags_enemy", "1", FCVAR_ARCHIVE );
	s_pTagsDist  = CVAR_CREATE( "cl_nametags_dist", "0", FCVAR_ARCHIVE );
	s_pTagsSize  = CVAR_CREATE( "cl_nametags_size", "1.6", FCVAR_ARCHIVE );
	s_pTagsBg     = CVAR_CREATE( "cl_nametags_bg", "110", FCVAR_ARCHIVE );
	s_pTagsHeight = CVAR_CREATE( "cl_nametags_height", "44", FCVAR_ARCHIVE );
}

// ---------------------------------------------------------------------------
// scaled text. DrawUtils::DrawHudString divides the advance of a scaled
// character by the HUD scale, so with a HUD scale above 1 the letters of the
// scaled font (cls.creditsFont, the same font as the touch buttons) were drawn
// on top of each other. Here the engine's own advance is used as it is.
// ---------------------------------------------------------------------------
static int NT_Spacing( float scale )
{
	int sp = (int)( scale + 0.5f ); // a little air between the condensed letters
	return sp < 1 ? 1 : sp;
}

static int NT_StringWidth( const char *s, float scale )
{
	if( !g_iMobileAPIVersion )
		return (int)( DrawUtils::HudStringLen( s ) * scale );

	// measure by drawing far outside the screen
	int w = 0;
	for( ; *s; s++ )
		w += gMobileAPI.pfnDrawScaledCharacter( -8192, 0, (unsigned char)*s, 0, 0, 0, scale ) + NT_Spacing( scale );
	return w;
}

static int NT_DrawString( int x, int y, const char *s, int r, int g, int b, float scale )
{
	if( !g_iMobileAPIVersion )
		return DrawUtils::DrawHudString( x, y, ScreenWidth * 2, s, r, g, b, 0.0f );

	for( ; *s; s++ )
		x += gMobileAPI.pfnDrawScaledCharacter( x, y, (unsigned char)*s, r, g, b, scale ) + NT_Spacing( scale );
	return x;
}

bool CL_PlayerIsBot( int idx )
{
	const char *value = gEngfuncs.PlayerInfo_ValueForKey( idx, "*bot" );
	return value && atoi( value ) > 0;
}

// ---------------------------------------------------------------------------
// 1. name tags
// ---------------------------------------------------------------------------
// [gamemodes] free for all (DM, Gun Random / Knife solo): the server cvar mp_freeforall.
// It can be read on a listen server (Create Server): server and client share the cvars.
bool CL_IsFreeForAll( void )
{
	static cvar_t *s_pFFA = NULL;
	if( !s_pFFA )
		s_pFFA = gEngfuncs.pfnGetCvarPointer( "mp_freeforall" );
	return s_pFFA && s_pFFA->value != 0.0f;
}

bool ZSkill_Hidden( int id ); // [zskill] zskill_hud.cpp

void NameTags_Draw( void )
{
	NameTags_Cvars();

	if( !s_pTags->value || gHUD.m_iIntermission )
		return;

	// [gamemodes] solo modes: no names above the heads at all
	if( CL_IsFreeForAll( ))
		return;

	cl_entity_t *local = gEngfuncs.GetLocalPlayer();
	if( !local )
		return;

	const int localIdx = local->index;
	const int myTeam = g_PlayerExtraInfo[localIdx].teamnumber;
	const bool spectator = ( myTeam != TEAM_TERRORIST && myTeam != TEAM_CT ) || g_iUser1;
	const float maxDist = s_pTagsDist->value;
	float size = s_pTagsSize->value;
	if( size < 0.5f ) size = 0.5f;
	if( size > 3.0f ) size = 3.0f;
	int bgAlpha = (int)s_pTagsBg->value;
	if( bgAlpha < 0 ) bgAlpha = 0;
	if( bgAlpha > 255 ) bgAlpha = 255;
	float height = s_pTagsHeight->value;
	if( height < 20.0f ) height = 20.0f;
	if( height > 80.0f ) height = 80.0f;

	for( int i = 1; i <= gEngfuncs.GetMaxClients() && i <= MAX_PLAYERS; i++ )
	{
		if( i == localIdx )
			continue;
		if( spectator && i == g_iUser2 && g_iUser1 == OBS_IN_EYE )
			continue; // we look through his eyes

		cl_entity_t *ent = gEngfuncs.GetEntityByIndex( i );
		if( !ent || !ent->model || !ent->player )
			continue;

		// not in this frame's packet: the server did not send him (too far / not in the PVS)
		if( ent->curstate.messagenum < local->curstate.messagenum )
			continue;
		if( ent->curstate.effects & EF_NODRAW )
			continue;
		if( ZSkill_Hidden( i )) // [zskill] invisible zombie or behind black smoke
			continue;

		extra_player_info_t &info = g_PlayerExtraInfo[i];
		if( info.dead )
			continue;
		if( info.teamnumber != TEAM_TERRORIST && info.teamnumber != TEAM_CT )
			continue;
		if( !spectator && !s_pTagsEnemy->value && info.teamnumber != myTeam )
			continue;

		hud_player_info_t pinfo;
		memset( &pinfo, 0, sizeof( pinfo ));
		gEngfuncs.pfnGetPlayerInfo( i, &pinfo );
		if( !pinfo.name || !pinfo.name[0] )
			continue;

		Vector org = ent->origin;
		float dist = ( org - Vector( v_origin )).Length();
		if( maxDist > 0.0f && dist > maxDist )
			continue;

		// above the head (bigger players of the giant mode: higher)
		float gs = Giant_PlayerScale( i, false );
		Vector top = org + Vector( 0.0f, 0.0f, height * ( gs > 0.0f ? gs : 1.0f ));

		if( !s_pTagsWall->value )
		{
			// only when nothing of the map is between the eye and the head
			pmtrace_t tr;
			gEngfuncs.pEventAPI->EV_SetUpPlayerPrediction( false, true );
			gEngfuncs.pEventAPI->EV_PushPMStates();
			gEngfuncs.pEventAPI->EV_SetSolidPlayers( -1 );
			gEngfuncs.pEventAPI->EV_SetTraceHull( 2 );
			gEngfuncs.pEventAPI->EV_PlayerTrace( v_origin, top - Vector( 0.0f, 0.0f, 12.0f ), PM_WORLD_ONLY, -1, &tr );
			gEngfuncs.pEventAPI->EV_PopPMStates();
			if( tr.fraction < 0.98f )
				continue;
		}

		vec3_t screen;
		if( gEngfuncs.pTriAPI->WorldToScreen( top, screen ))
			continue; // behind us

		int sx = (int)XPROJECT( screen[0] );
		int sy = (int)YPROJECT( screen[1] );
		if( sx < -200 || sx > ScreenWidth + 200 || sy < -50 || sy > ScreenHeight + 50 )
			continue;

		// smaller far away: full size up to 512 units, 60% at 2048 and more
		float scale = 1.0f;
		if( dist > 512.0f )
			scale = 1.0f - 0.4f * (( dist - 512.0f ) / 1536.0f );
		if( scale < 0.6f ) scale = 0.6f;
		scale *= size;

		const bool bot = CL_PlayerIsBot( i );
		const char *tag = bot ? "[BOT] " : "[PLAYER] ";

		char name[64];
		strncpy( name, pinfo.name, sizeof( name ) - 1 );
		name[sizeof( name ) - 1] = 0;
		// no color codes ("^1") inside the name
		for( char *c = name; *c; c++ )
			if( *c == '^' && c[1] >= '0' && c[1] <= '9' ) c[0] = c[1] = ' ';

		int wTag = NT_StringWidth( tag, scale );
		int wName = NT_StringWidth( name, scale );
		int h = (int)( gHUD.GetCharHeight() * scale );
		int x = sx - ( wTag + wName ) / 2;
		int y = sy - h;

		// darker box behind the text, so it can be read on bright walls
		int pad = (int)( 3 * scale ) + 1;
		if( bgAlpha > 0 )
			FillRGBABlend( x - pad, y - pad / 2, wTag + wName + pad * 2, h + pad, 0, 0, 0, bgAlpha );

		if( bot )
			NT_DrawString( x, y, tag, 255, 210, 60, scale );
		else
			NT_DrawString( x, y, tag, 110, 255, 140, scale );

		if( info.teamnumber == TEAM_TERRORIST )
			NT_DrawString( x + wTag, y, name, 255, 90, 70, scale );
		else
			NT_DrawString( x + wTag, y, name, 90, 170, 255, scale );
	}
}

// ---------------------------------------------------------------------------
// 2. information for the menus
// ---------------------------------------------------------------------------
static void SetMenuString( const char *name, const char *value )
{
	if( !gEngfuncs.pfnGetCvarPointer( name ))
		gEngfuncs.pfnRegisterVariable( (char *)name, (char *)"", 0 );
	const char *cur = gEngfuncs.pfnGetCvarString( name );
	if( !cur || strcmp( cur, value ))
		gEngfuncs.Cvar_Set( (char *)name, (char *)value );
}

void CL_UpdateMenuTeamInfo( void )
{
	static float lastTime = -100.0f;
	float now = gEngfuncs.GetClientTime();
	if( now >= lastTime && now - lastTime < 0.5f )
		return;
	lastTime = now;

	char list[2][1600];
	int len[2] = { 0, 0 };
	list[0][0] = list[1][0] = 0;

	for( int i = 1; i <= gEngfuncs.GetMaxClients() && i <= MAX_PLAYERS; i++ )
	{
		const int team = g_PlayerExtraInfo[i].teamnumber;
		if( team != TEAM_TERRORIST && team != TEAM_CT )
			continue;

		hud_player_info_t pinfo;
		memset( &pinfo, 0, sizeof( pinfo ));
		gEngfuncs.pfnGetPlayerInfo( i, &pinfo );
		if( !pinfo.name || !pinfo.name[0] )
			continue;

		char name[40];
		int n = 0;
		for( const char *c = pinfo.name; *c && n < (int)sizeof( name ) - 1; c++ )
			name[n++] = ( *c == '|' || *c == ';' || *c == '"' ) ? '_' : *c;
		name[n] = 0;

		const int t = team == TEAM_TERRORIST ? 0 : 1;
		if( len[t] > (int)sizeof( list[0] ) - 64 )
			continue;
		len[t] += snprintf( list[t] + len[t], sizeof( list[0] ) - len[t], "%c|%s|%d|%d;",
			CL_PlayerIsBot( i ) ? 'b' : 'p', name, g_PlayerExtraInfo[i].frags, g_PlayerExtraInfo[i].deaths );
	}

	SetMenuString( "_cl_team_t", list[0] );
	SetMenuString( "_cl_team_ct", list[1] );

	// team wins (TeamScore message)
	extern team_info_t g_TeamInfo[MAX_TEAMS + 1];
	int winsT = 0, winsCT = 0;
	for( int j = 0; j <= MAX_TEAMS; j++ )
	{
		if( !g_TeamInfo[j].name[0] )
			continue;
		if( !stricmp( g_TeamInfo[j].name, "TERRORIST" )) winsT = g_TeamInfo[j].frags;
		else if( !stricmp( g_TeamInfo[j].name, "CT" )) winsCT = g_TeamInfo[j].frags;
	}
	char buf[64];
	snprintf( buf, sizeof( buf ), "%d %d", winsT, winsCT );
	SetMenuString( "_cl_score", buf );
}

// ---------------------------------------------------------------------------
// 3. auto join
// ---------------------------------------------------------------------------
// returns true when the menu must not be shown (the choice was sent)
bool CL_AutoJoinMenu( int menuType )
{
	static int state = 0; // 0 off, 1 team to send, 2 class to send
	static int team = 0, cls = 0;

	const char *v = gEngfuncs.pfnGetCvarString( "_ui_autojoin" );
	if( v && v[0] && strcmp( v, "0" ))
	{
		team = 0; cls = 0;
		sscanf( v, "%d %d", &team, &cls );
		gEngfuncs.Cvar_Set( (char *)"_ui_autojoin", (char *)"0" ); // only once
		state = ( team == 1 || team == 2 || team == 5 || team == 6 ) ? 1 : 0;
	}

	if( !state )
		return false;

	char cmd[64];
	switch( menuType )
	{
	case MENU_TEAM:
		if( state != 1 )
		{
			state = 0; // the server showed the team menu again (team full...): the player chooses
			return false;
		}
		snprintf( cmd, sizeof( cmd ), "jointeam %d\n", team );
		ClientCmd( cmd );
		state = team == 6 ? 0 : 2;
		return true;

	case MENU_CLASS_T:
	case MENU_CLASS_CT:
	{
		if( state != 2 )
			return false;
		int jc;
		if( cls >= 1 && cls <= 4 ) jc = cls;
		else if( cls >= 5 && cls <= 8 ) jc = cls - 4 + 10; // female versions: joinclass 11..14
		else jc = gHUD.GetGameType() == GAME_CZERO ? 6 : 5; // random
		snprintf( cmd, sizeof( cmd ), "joinclass %d\n", jc );
		ClientCmd( cmd );
		state = 0;
		return true;
	}
	default:
		return false;
	}
}
