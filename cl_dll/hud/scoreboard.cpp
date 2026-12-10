/***
*
*	Copyright (c) 1999, Valve LLC. All rights reserved.
*
*	This product contains software technology licensed from Id
*	Software, Inc. ("Id Technology").  Id Technology (c) 1996 Id Software, Inc.
*	All Rights Reserved.
*
*   Use, distribution, and modification of this source code and/or resulting
*   object code is restricted to non-commercial enhancements to products from
*   Valve LLC.  All other use, distribution, or modification is prohibited
*   without written permission from Valve LLC.
*
****/
//
// Scoreboard.cpp
//
// implementation of CHudScoreboard class
//
#include <string.h>
#include <stdio.h>
#include <ctype.h>
#include "hud.h"
#include "cl_util.h"
#include "parsemsg.h"
#include "triangleapi.h"
#include "com_weapons.h"
#include "cdll_dll.h"
#include "draw_util.h"
#include "vgui_parser.h"
#include "eventscripts.h"

hud_player_info_t   g_PlayerInfoList[MAX_PLAYERS+1]; // player info from the engine
extra_player_info_t	g_PlayerExtraInfo[MAX_PLAYERS+1]; // additional player info sent directly to the client dll
team_info_t         g_TeamInfo[MAX_TEAMS+1];
hostage_info_t      g_HostageInfo[MAX_HOSTAGES+1];
int g_iUser1;
int g_iUser2;
int g_iUser3;
int g_iTeamNumber;


// X positions

int xstart, xend;
int ystart, yend;

static void GetSafeAreaInsets( float insets[4] )
{
	insets[0] = insets[1] = insets[2] = insets[3] = 0.0f;

	if( !g_iMobileAPIVersion || !gMobileAPI.pfnGetNativeObject )
		return;

	cvar_t *touch_safearea = gEngfuncs.pfnGetCvarPointer( "touch_safearea" );
	if( touch_safearea && !touch_safearea->value )
		return;

	// older engines don't know this object and return NULL
	const float *native = (const float *)gMobileAPI.pfnGetNativeObject( "WindowInsets" );
	if( !native )
		return;

	for( int i = 0; i < 4; i++ )
	{
		// sanity check, a safe area can't take more than half of the screen
		if( native[i] > 0.0f )
			insets[i] = native[i] < 0.5f ? native[i] : 0.5f;
	}

	if( insets[0] + insets[2] >= 1.0f || insets[1] + insets[3] >= 1.0f )
		insets[0] = insets[1] = insets[2] = insets[3] = 0.0f;
}

// Safe area in pixels: x, y, width, height
static void GetSafeAreaRect( float rect[4] )
{
	float insets[4];

	GetSafeAreaInsets( insets );

	rect[0] = ScreenWidth * insets[0];
	rect[1] = ScreenHeight * insets[1];
	rect[2] = ScreenWidth * ( 1.0f - insets[0] - insets[2] );
	rect[3] = ScreenHeight * ( 1.0f - insets[1] - insets[3] );
}

enum
{
	COL_NAME = 0,
	COL_ATTRIB,
	COL_HP,
	COL_MONEY,
	COL_KILLS,
	COL_DEATHS,
	COL_PING,
	TOTAL_COLUMNS
};

static struct Column
{
	int start, end;
	const char *name;

	Column() :
	    start( 0 ), end( 0 ), name( nullptr ) { }

	Column( int s, const char *n = nullptr, bool reverse = true )
	{
		name = n;
		end = 0;
		start = 0;

		if ( reverse )
		{
			start = s;
			if ( n )
				end = start - DrawUtils::HudStringLen( n );
		}
		else
		{
			start = s;
			if ( n )
				end = start + DrawUtils::HudStringLen( n );
		}
	}
} g_Columns[TOTAL_COLUMNS];

//#include "vgui_TeamFortressViewport.h"

int CHudScoreboard :: Init( void )
{
	gHUD.AddHudElem( this );

	// Hook messages & commands here
	HOOK_COMMAND( gHUD.m_Scoreboard, "+showscores", ShowScores );
	HOOK_COMMAND( gHUD.m_Scoreboard, "-showscores", HideScores );
	HOOK_COMMAND( gHUD.m_Scoreboard, "showscoreboard2", ShowScoreboard2 );
	HOOK_COMMAND( gHUD.m_Scoreboard, "hidescoreboard2", HideScoreboard2 );

	HOOK_MESSAGE( gHUD.m_Scoreboard, ScoreInfo );
	HOOK_MESSAGE( gHUD.m_Scoreboard, TeamScore );
	HOOK_MESSAGE( gHUD.m_Scoreboard, TeamInfo );

	InitHUDData();

	cl_showpacketloss = CVAR_CREATE( "cl_showpacketloss", "0", FCVAR_ARCHIVE );
	cl_showplayerversion = CVAR_CREATE( "cl_showplayerversion", "0", 0 );
	cl_show_scoreboard_on_death = CVAR_CREATE( "cl_show_scoreboard_on_death", "0", FCVAR_ARCHIVE );
	cl_scoreboard_style = CVAR_CREATE( "cl_scoreboard_style", "1", FCVAR_ARCHIVE ); // 0 = classic list, 1 = side-by-side teams

	return 1;
}


int CHudScoreboard :: VidInit( void )
{
	xstart = ScreenWidth * 0.125f;
	xend = ScreenWidth - xstart;
	ystart = 100;
	yend = ScreenHeight - ystart;
	m_bForceDraw = false;
	memset( m_flForceRect, 0, sizeof( m_flForceRect ));

	// Load sprites here
	return 1;
}

void CHudScoreboard :: InitHUDData( void )
{
	memset( g_PlayerExtraInfo, 0, sizeof g_PlayerExtraInfo );
	m_iLastKilledBy = 0;
	m_fLastKillTime = 0;
	m_iPlayerNum = 0;
	m_iNumTeams = 0;
	memset( g_TeamInfo, 0, sizeof g_TeamInfo );

	for ( int i = 1; i <= MAX_PLAYERS; i++ )
	{
		// a1ba: get the cl.playernum from the engine
		// it shouldn't ever change during normal gameplay
		if( !m_iPlayerNum && EV_IsLocal( i ))
			m_iPlayerNum = i;

		g_PlayerExtraInfo[i].sb_health = -1;
		g_PlayerExtraInfo[i].sb_account = -1;
	}

	// always active, ShouldDrawScoreboard() decides: it used to wait for the first ScoreInfo of the server, and on
	// servers that never send it (their own score systems) Tab did nothing
	m_iFlags |= HUD_DRAW;

	m_iFlags |= HUD_INTERMISSION; // is always drawn during an intermission
}

bool CHudScoreboard :: ShouldDrawScoreboard() const
{
	if( m_bForceDraw )
		return true;

	if( m_bShowscoresHeld || gHUD.m_iIntermission )
		return true;

	if( cl_show_scoreboard_on_death && cl_show_scoreboard_on_death->value && gHUD.m_Health.m_iHealth <= 0 )
		return true;

	return false;
}

// Y positions
#define ROW_GAP  15

int CHudScoreboard :: Draw( float flTime )
{
	if( !ShouldDrawScoreboard( ))
		return 1;

	float safe[4];
	GetSafeAreaRect( safe );

	if( m_bForceDraw )
	{
		xstart = safe[0] + safe[2] * m_flForceRect[0] + 0.5f;
		xend   = safe[0] + safe[2] * m_flForceRect[1] + 0.5f;
		ystart = safe[1] + safe[3] * m_flForceRect[2] + 0.5f;
		yend   = safe[1] + safe[3] * m_flForceRect[3] + 0.5f;
	}
	else
	{
		xstart     = 0.125f * ScreenWidth;
		xend       = ScreenWidth - xstart;
		ystart     = 90;
		yend       = ScreenHeight - ystart;
		m_colors.r = 0;
		m_colors.g = 0;
		m_colors.b = 0;
		m_colors.a = 153;
		m_bDrawStroke = true;

		// don't let the default layout go under a display cutout
		if( xstart < safe[0] ) xstart = safe[0];
		if( xend > safe[0] + safe[2] ) xend = safe[0] + safe[2];
		if( ystart < safe[1] ) ystart = safe[1];
		if( yend > safe[1] + safe[3] ) yend = safe[1] + safe[3];
	}

	if( cl_scoreboard_style && cl_scoreboard_style->value && gHUD.m_Teamplay )
		return DrawSplit( flTime );

	return DrawScoreboard(flTime);
}

int CHudScoreboard :: DrawScoreboard( float fTime )
{
	GetAllPlayersInfo();
	char ServerName[90];

//	Packetloss removed on Kelly 'shipping nazi' Bailey's orders
//	if ( cl_showpacketloss && cl_showpacketloss->value && ( ScreenWidth >= 400 ) )
//	{
//		can_show_packetloss = 1;
//	}

	// just sort the list on the fly
	// list is sorted first by frags, then by deaths
	float list_slot = 0;

	// calculate columns sizes
	g_Columns[COL_PING] = Column( xend - 15, Localize( "#PlayerPing" ) );
	g_Columns[COL_PING].end = min( g_Columns[COL_PING].end, g_Columns[COL_PING].start - DrawUtils::HudStringLen( "9999" ) );

	g_Columns[COL_DEATHS] = Column( g_Columns[COL_PING].end - 10, Localize( "#PlayerDeath" ) );
	g_Columns[COL_DEATHS].end = min( g_Columns[COL_DEATHS].end, g_Columns[COL_DEATHS].start - DrawUtils::HudStringLen( "9999" ) );

	g_Columns[COL_KILLS] = Column( g_Columns[COL_DEATHS].end - 10, Localize( "#PlayerScore" ) );
	g_Columns[COL_KILLS].end = min( g_Columns[COL_KILLS].end, g_Columns[COL_KILLS].start - DrawUtils::HudStringLen( "9999" ) );

	g_Columns[COL_MONEY] = Column( g_Columns[COL_KILLS].end - 10, Localize( "#Cstrike_ACCOUNT" ) );
	g_Columns[COL_MONEY].end = min( g_Columns[COL_MONEY].end, g_Columns[COL_MONEY].start - DrawUtils::HudStringLen( "$999999" ) );

	g_Columns[COL_HP] = Column( g_Columns[COL_MONEY].end - 10, Localize( "#Cstrike_HEALTH" ) );
	g_Columns[COL_HP].end = min( g_Columns[COL_HP].end, g_Columns[COL_HP].start - DrawUtils::HudStringLen( "999999" ) );

	g_Columns[COL_ATTRIB] = Column( g_Columns[COL_HP].end - 10 );
	g_Columns[COL_ATTRIB].end = g_Columns[COL_ATTRIB].start - DrawUtils::HudStringLen( "#Cstrike_DEFUSE_KIT" );

	g_Columns[COL_NAME] = Column( xstart + 15, nullptr, false );
	g_Columns[COL_NAME].end = g_Columns[COL_ATTRIB].end - 10;

	// print the heading line

	DrawUtils::DrawRectangle(xstart, ystart, xend - xstart, yend - ystart,
		m_colors.r, m_colors.g, m_colors.b, m_colors.a, m_bDrawStroke);

	int ypos = ystart + (list_slot * ROW_GAP) + 5;

	if( gHUD.m_szServerName[0] )
		// snprintf( ServerName, 80, "%s", (char*)(gHUD.m_Teamplay ? "TEAMS" : "PLAYERS"), gHUD.m_szServerName );
		strncpy( ServerName, gHUD.m_szServerName, 80 );
	else
		strncpy( ServerName, gHUD.m_Teamplay ? "TEAMS" : "PLAYERS", 80 );

	DrawUtils::DrawHudString( g_Columns[COL_NAME].start, ypos, g_Columns[COL_NAME].end, ServerName, 255, 140, 0 );
	DrawUtils::DrawHudStringReverse( g_Columns[COL_HP].start, ypos, g_Columns[COL_HP].end, g_Columns[COL_HP].name, 255, 140, 0 );
	DrawUtils::DrawHudStringReverse( g_Columns[COL_MONEY].start, ypos, g_Columns[COL_MONEY].end, g_Columns[COL_MONEY].name, 255, 140, 0 );
	DrawUtils::DrawHudStringReverse( g_Columns[COL_KILLS].start, ypos, g_Columns[COL_KILLS].end, g_Columns[COL_KILLS].name, 255, 140, 0 );
	DrawUtils::DrawHudStringReverse( g_Columns[COL_DEATHS].start, ypos, g_Columns[COL_DEATHS].end, g_Columns[COL_DEATHS].name, 255, 140, 0 );
	DrawUtils::DrawHudStringReverse( g_Columns[COL_PING].start, ypos, g_Columns[COL_PING].end, g_Columns[COL_PING].name, 255, 140, 0 );

	list_slot += 2;
	ypos = ystart + (list_slot * ROW_GAP);
	FillRGBA( xstart, ypos, xend - xstart, 1, 255, 140, 0, 255);  // draw the separator line

	list_slot += 0.8;

	if ( gHUD.m_Teamplay )
	{
		DrawTeams( list_slot );
	}
	else
	{
		// it's not teamplay,  so just draw a simple player list
		DrawPlayers( list_slot );
	}
	return 1;
}

int CHudScoreboard :: DrawTeams( float list_slot )
{
	int j;
	int ypos = ystart + (list_slot * ROW_GAP) + 5;

	// clear out team scores
	for ( int i = 1; i <= m_iNumTeams; i++ )
	{
		if ( !g_TeamInfo[i].scores_overriden )
			g_TeamInfo[i].frags = g_TeamInfo[i].deaths = 0;
		g_TeamInfo[i].sumping = 0;
		g_TeamInfo[i].players = 0;
		g_TeamInfo[i].already_drawn = FALSE;
	}

	// recalc the team scores, then draw them
	for ( int i = 1; i < MAX_PLAYERS; i++ )
	{
		if ( !g_PlayerInfoList[i].name || !g_PlayerInfoList[i].name[0] )
			continue; // empty player slot, skip

		if ( g_PlayerExtraInfo[i].teamname[0] == 0 )
			continue; // skip over players who are not in a team

		// find what team this player is in
		for ( j = 1; j <= m_iNumTeams; j++ )
		{
			if ( !stricmp( g_PlayerExtraInfo[i].teamname, g_TeamInfo[j].name ) )
				break;
		}

		if ( j > m_iNumTeams )  // player is not in a team, skip to the next guy
			continue;

		if ( !g_TeamInfo[j].scores_overriden )
		{
			g_TeamInfo[j].frags += g_PlayerExtraInfo[i].frags;
			g_TeamInfo[j].deaths += g_PlayerExtraInfo[i].deaths;
		}

		g_TeamInfo[j].sumping += g_PlayerInfoList[i].ping;

		if ( g_PlayerInfoList[i].thisplayer )
			g_TeamInfo[j].ownteam = TRUE;
		else
			g_TeamInfo[j].ownteam = FALSE;

		g_TeamInfo[j].players++;
	}

	// Draw the teams
	int iSpectatorPos = -1;

	while( true )
	{
		int highest_frags = -99999; int lowest_deaths = 99999;
		int best_team = 0;

		for ( int i = 1; i <= m_iNumTeams; i++ )
		{
			// don't draw team without players
			if ( g_TeamInfo[i].players <= 0 )
				continue;

			if (!strnicmp(g_TeamInfo[i].name, "SPECTATOR", MAX_TEAM_NAME))
			{
				iSpectatorPos = i;
				continue;
			}

			if ( !g_TeamInfo[i].already_drawn && g_TeamInfo[i].frags >= highest_frags )
			{
				if ( g_TeamInfo[i].frags > highest_frags || g_TeamInfo[i].deaths < lowest_deaths )
				{
					best_team = i;
					lowest_deaths = g_TeamInfo[i].deaths;
					highest_frags = g_TeamInfo[i].frags;
				}
			}
		}

		// draw the best team on the scoreboard
		if ( !best_team )
		{
			// if spectators is found and still not drawn
			if( iSpectatorPos != -1 && g_TeamInfo[iSpectatorPos].already_drawn == FALSE )
				best_team = iSpectatorPos;
			else break;
		}
		// draw out the best team
		team_info_t *team_info = &g_TeamInfo[best_team];

		// don't draw team without players
		if ( team_info->players <= 0 )
			continue;

		ypos = ystart + (list_slot * ROW_GAP);

		// check we haven't drawn too far down
		if ( ypos > yend )  // don't draw to close to the lower border
			break;

		int r, g, b;
		char teamName[64];

		char numPlayers[16];
		sprintf( numPlayers, "%d", team_info->players );

		char fmtString[32];
		const char *fmtStringName = team_info->players == 1 ? "#Cstrike_ScoreBoard_Player" : "#Cstrike_ScoreBoard_Players";
		strncpy( fmtString, Localize( fmtStringName ), sizeof( fmtString ) );
		fmtString[sizeof( fmtString ) - 1] = 0;

		if ( !strcmp( fmtString, fmtStringName ) )
		{
			const char *fallback = team_info->players == 1 ? "%s1    -   %s2 player" : "%s1    -   %s2 players";
			strncpy( fmtString, fallback, sizeof( fmtString ) );
			fmtString[sizeof( fmtString ) - 1] = 0;
		}

		GetTeamColor( r, g, b, team_info->teamnumber );
		switch ( team_info->teamnumber )
		{
		case TEAM_TERRORIST:
		{
			const char *args[2] = { Localize( "#Cstrike_ScoreBoard_Ter" ), numPlayers };
			Localize_Format( teamName, sizeof( teamName ), fmtString, args, 2 );
			DrawUtils::DrawHudNumberString( g_Columns[COL_KILLS].start, ypos, g_Columns[COL_KILLS].end, team_info->frags, r, g, b );
			break;
		}
		case TEAM_CT:
		{
			const char *args[2] = { Localize( "#Cstrike_ScoreBoard_CT" ), numPlayers };
			Localize_Format( teamName, sizeof( teamName ), fmtString, args, 2 );
			DrawUtils::DrawHudNumberString( g_Columns[COL_KILLS].start, ypos, g_Columns[COL_KILLS].end, team_info->frags, r, g, b );
			break;
		}
		case TEAM_SPECTATOR:
		case TEAM_UNASSIGNED:
			strncpy( teamName, Localize( "#Spectators" ), sizeof( teamName ) );
			break;
		}

		DrawUtils::DrawHudString( g_Columns[COL_NAME].start, ypos, g_Columns[COL_NAME].end, teamName, r, g, b );
		DrawUtils::DrawHudNumberString( g_Columns[COL_PING].start, ypos, g_Columns[COL_PING].end, team_info->sumping / team_info->players, r, g, b );

		team_info->already_drawn = TRUE;  // set the already_drawn to be TRUE, so this team won't get drawn again

		// draw underline
		list_slot += 1.2f;
		FillRGBA( xstart, ystart + (list_slot * ROW_GAP), xend - xstart, 1, r, g, b, 255);

		list_slot += 0.4f;
		// draw all the players that belong to this team, indented slightly
		list_slot = DrawPlayers( list_slot, 10, team_info->name );
	}

	// draw all the players who are not in a team
	list_slot += 4.0f;
	DrawPlayers( list_slot, 0, "" );

	return 1;
}

// returns the ypos where it finishes drawing
int CHudScoreboard :: DrawPlayers( float list_slot, int nameoffset, const char *team )
{
	// draw the players, in order,  and restricted to team if set
	while ( 1 )
	{
		// Find the top ranking player
		int highest_frags = -99999;	int lowest_deaths = 99999;
		int best_player = 0;

		for ( int i = 1; i < MAX_PLAYERS; i++ )
		{
			if ( g_PlayerInfoList[i].name && g_PlayerExtraInfo[i].frags >= highest_frags )
			{
				if ( !(team && stricmp(g_PlayerExtraInfo[i].teamname, team)) )  // make sure it is the specified team
				{
					extra_player_info_t *pl_info = &g_PlayerExtraInfo[i];
					if ( pl_info->frags > highest_frags || pl_info->deaths < lowest_deaths )
					{
						best_player = i;
						lowest_deaths = pl_info->deaths;
						highest_frags = pl_info->frags;
					}
				}
			}
		}

		if ( !best_player )
			break;

		// draw out the best player
		hud_player_info_t *pl_info = &g_PlayerInfoList[best_player];

		int ypos = ystart + (list_slot * ROW_GAP);

		// check we haven't drawn too far down
		if ( ypos > yend )  // don't draw to close to the lower border
			break;

		int r = 255, g = 255, b = 255;
		float *colors = GetClientColor( best_player );
		r *= colors[0];
		g *= colors[1];
		b *= colors[2];

		if(pl_info->thisplayer) // hey, it's me!
		{
			FillRGBABlend( xstart, ypos, xend - xstart, ROW_GAP, 255, 255, 255, 15 );
		}

		DrawUtils::DrawHudString( g_Columns[COL_NAME].start + nameoffset, ypos, g_Columns[COL_NAME].start + 350, pl_info->name, r, g, b );

		if( cl_showplayerversion->value == 0.0f )
		{
			if( team && stricmp( team, "SPECTATOR" ))
			{
				// draw bomb( if player have the bomb )
				if( g_PlayerExtraInfo[best_player].dead )
					DrawUtils::DrawHudStringReverse( g_Columns[COL_ATTRIB].start, ypos, g_Columns[COL_ATTRIB].end, Localize( "#Cstrike_DEAD" ), r, g, b );
				else if( g_PlayerExtraInfo[best_player].has_c4 )
					DrawUtils::DrawHudStringReverse( g_Columns[COL_ATTRIB].start, ypos, g_Columns[COL_ATTRIB].end, Localize( "#Cstrike_BOMB" ), r, g, b );
				else if( g_PlayerExtraInfo[best_player].vip )
					DrawUtils::DrawHudStringReverse( g_Columns[COL_ATTRIB].start, ypos, g_Columns[COL_ATTRIB].end, Localize( "#Cstrike_VIP" ),  r, g, b );
				else if (g_PlayerExtraInfo[best_player].has_defuse_kit )
					DrawUtils::DrawHudStringReverse( g_Columns[COL_ATTRIB].start, ypos, g_Columns[COL_ATTRIB].end, Localize( "#Cstrike_DEFUSE_KIT" ),  r, g, b );
			}
		}
		else
		{
			DrawUtils::DrawHudStringReverse( g_Columns[COL_ATTRIB].start, ypos, g_Columns[COL_ATTRIB].end, gEngfuncs.PlayerInfo_ValueForKey( best_player, "cscl_ver" ),  r, g, b );
		}

		if ( g_PlayerExtraInfo[best_player].sb_health >= 0 && !g_PlayerExtraInfo[best_player].dead )
		{
			if ( gHUD.m_pShowHealth->value )
			{
				static char buf[64];
				sprintf( buf, "%d", g_PlayerExtraInfo[best_player].sb_health );
				DrawUtils::DrawHudStringReverse( g_Columns[COL_HP].start, ypos, g_Columns[COL_HP].end, buf, r, g, b );
			}
		}

		if ( g_PlayerExtraInfo[best_player].sb_account >= 0 )
		{
			if ( gHUD.m_pShowMoney->value )
			{
				static char buf[64];
				sprintf( buf, "$%d", g_PlayerExtraInfo[best_player].sb_account );
				DrawUtils::DrawHudStringReverse( g_Columns[COL_MONEY].start, ypos, g_Columns[COL_MONEY].end, buf, r, g, b );
			}
		}

		// draw kills (right to left)
		if( team && stricmp( team, "SPECTATOR" ) )
		{
			DrawUtils::DrawHudNumberString( g_Columns[COL_KILLS].start, ypos, g_Columns[COL_KILLS].end, g_PlayerExtraInfo[best_player].frags, r, g, b );

			// draw deaths
			DrawUtils::DrawHudNumberString( g_Columns[COL_DEATHS].start, ypos, g_Columns[COL_DEATHS].end, g_PlayerExtraInfo[best_player].deaths, r, g, b );
		}

		// draw ping & packetloss
		const char *value;
		if( pl_info->ping <= 5  // must be 0, until Xash's bug not fixed
			&& ( value = gEngfuncs.PlayerInfo_ValueForKey( best_player, "*bot" ) )
			&& atoi( value ) > 0 )
		{
			DrawUtils::DrawHudStringReverse( g_Columns[COL_PING].start, ypos, g_Columns[COL_PING].end, "BOT", r, g, b );
		}
		else
		{
			static char buf[64];
			sprintf( buf, "%d", pl_info->ping );
			DrawUtils::DrawHudStringReverse( g_Columns[COL_PING].start, ypos, g_Columns[COL_PING].end, buf, r, g, b );
		}

		pl_info->name = NULL;  // set the name to be NULL, so this client won't get drawn again
		list_slot++;
	}

	list_slot += 2.0f;

	return list_slot;
}


//
// Side-by-side scoreboard (cl_scoreboard_style 1)
// CT on the left (blue), T on the right (red), big team scores in the middle,
// map / server / time left on top, spectators and player count at the bottom.
//
static void SB_Outline( int x, int y, int w, int h, int r, int g, int b, int a )
{
	FillRGBA( x, y, w, 1, r, g, b, a );
	FillRGBA( x, y + h - 1, w, 1, r, g, b, a );
	FillRGBA( x, y + 1, 1, h - 2, r, g, b, a );
	FillRGBA( x + w - 1, y + 1, 1, h - 2, r, g, b, a );
}

static bool SB_IsBot( int idx )
{
	const char *value = gEngfuncs.PlayerInfo_ValueForKey( idx, "*bot" );
	return g_PlayerInfoList[idx].ping <= 5 && value && atoi( value ) > 0;
}

// players of one team, best first (frags desc, deaths asc)
static int SB_CollectTeam( int teamnumber, int *list )
{
	int count = 0;

	for( int i = 1; i < MAX_PLAYERS; i++ )
	{
		if( !g_PlayerInfoList[i].name || !g_PlayerInfoList[i].name[0] )
			continue;

		if( g_PlayerExtraInfo[i].teamnumber != teamnumber )
			continue;

		// insertion sort
		int pos = count;
		while( pos > 0 )
		{
			extra_player_info_t *a = &g_PlayerExtraInfo[list[pos - 1]];
			extra_player_info_t *b = &g_PlayerExtraInfo[i];

			if( a->frags > b->frags || ( a->frags == b->frags && a->deaths <= b->deaths ))
				break;

			list[pos] = list[pos - 1];
			pos--;
		}
		list[pos] = i;
		count++;
	}

	return count;
}

static int SB_TeamScore( int teamnumber, const int *list, int count )
{
	for( int j = 1; j <= MAX_TEAMS; j++ )
	{
		if( g_TeamInfo[j].teamnumber == teamnumber && g_TeamInfo[j].name[0] && g_TeamInfo[j].scores_overriden )
			return g_TeamInfo[j].frags;
	}

	// no TeamScore message: sum of the frags
	int frags = 0;
	for( int i = 0; i < count; i++ )
		frags += g_PlayerExtraInfo[list[i]].frags;
	return frags;
}

static const char *SB_Localize( const char *token, const char *fallback )
{
	const char *s = Localize( token );
	return ( !s || !s[0] || !strcmp( s, token )) ? fallback : s;
}

int CHudScoreboard :: DrawSplit( float fTime )
{
	GetAllPlayersInfo();

	const int ch = max( gHUD.GetCharHeight(), 10 );
	const int pad = 8;
	const int width = xend - xstart;
	const int height = yend - ystart;
	char buf[128];

	// --- frame
	FillRGBABlend( xstart, ystart, width, height, 20, 18, 10, 150 );
	SB_Outline( xstart, ystart, width, height, 200, 160, 60, 230 );
	SB_Outline( xstart + 3, ystart + 3, width - 6, height - 6, 200, 160, 60, 110 );

	// --- top line: map, server, time left
	int y = ystart + pad;

	char mapname[64] = "";
	const char *level = gEngfuncs.pfnGetLevelName();
	if( level && level[0] )
	{
		const char *slash = strrchr( level, '/' );
		strncpy( mapname, slash ? slash + 1 : level, sizeof( mapname ) - 1 );
		mapname[sizeof( mapname ) - 1] = 0;
		char *dot = strrchr( mapname, '.' );
		if( dot ) *dot = 0;
	}

	int x = DrawUtils::DrawHudString( xstart + pad * 2, y, xstart + width / 3, mapname, 235, 190, 70 );

	if( gHUD.m_szServerName[0] )
	{
		snprintf( buf, sizeof( buf ), "Server : %s", gHUD.m_szServerName );
		DrawUtils::DrawHudString( x + 30, y, xend - width / 4, buf, 235, 190, 70 );
	}

	int timeleft = (int)( gHUD.m_Timer.m_iTime + gHUD.m_Timer.m_fStartTime - gHUD.m_flTime );
	if( timeleft < 0 ) timeleft = 0;
	snprintf( buf, sizeof( buf ), "Time left : %d:%02d", timeleft / 60, timeleft % 60 );
	DrawUtils::DrawHudStringReverse( xend - pad * 2, y, xend - width / 4, buf, 235, 190, 70 );

	y += ch + pad;

	// --- the two columns
	const int gap = 6;
	const int colW = ( width - pad * 2 - gap ) / 2;
	const int colX[2] = { xstart + pad, xstart + pad + colW + gap };
	const int teamNum[2] = { TEAM_CT, TEAM_TERRORIST };
	const int bg[2][3] = { { 90, 140, 200 }, { 200, 80, 80 } };
	const int line[2][3] = { { 150, 190, 230 }, { 230, 140, 140 } };
	const int text[2][3] = { { 120, 215, 235 }, { 240, 110, 100 } };
	const char *teamName[2] = {
		SB_Localize( "#Cstrike_ScoreBoard_CT", "Counter-Terrorists" ),
		SB_Localize( "#Cstrike_ScoreBoard_Ter", "Terrorists" ) };

	const wrect_t &numRect = gHUD.GetSpriteRect( gHUD.m_HUD_number_0 );
	const int numW = numRect.right - numRect.left;
	const int numH = numRect.bottom - numRect.top;
	const int headH = max( numH, ch * 2 ) + 10;
	const int footerY = yend - pad - ch;
	const int rowH = ch + 4;

	int list[MAX_PLAYERS];

	for( int side = 0; side < 2; side++ )
	{
		const int cx = colX[side];
		const int tr = text[side][0], tg = text[side][1], tb = text[side][2];
		const int count = SB_CollectTeam( teamNum[side], list );
		const int score = SB_TeamScore( teamNum[side], list, count );

		int alive = 0;
		for( int i = 0; i < count; i++ )
			if( !g_PlayerExtraInfo[list[i]].dead ) alive++;

		// team header
		FillRGBABlend( cx, y, colW, headH, bg[side][0], bg[side][1], bg[side][2], 110 );
		SB_Outline( cx, y, colW, headH, line[side][0], line[side][1], line[side][2], 200 );

		snprintf( buf, sizeof( buf ), "%d / %d  alive", alive, count );
		const int digits = DrawUtils::GetNumWidth( score, DHN_DRAWZERO );
		const int scoreY = y + ( headH - numH ) / 2;

		if( side == 0 )
		{
			DrawUtils::DrawHudString( cx + pad, y + 5, cx + colW - digits * numW - pad * 2, teamName[side], 255, 255, 255 );
			DrawUtils::DrawHudString( cx + pad * 3, y + 5 + ch + 2, cx + colW - digits * numW - pad * 2, buf, 230, 230, 230 );
			DrawUtils::DrawHudNumber( cx + colW - pad - digits * numW, scoreY, DHN_DRAWZERO, score, 255, 255, 255 );
		}
		else
		{
			DrawUtils::DrawHudStringReverse( cx + colW - pad, y + 5, cx + digits * numW + pad * 2, teamName[side], 255, 255, 255 );
			DrawUtils::DrawHudStringReverse( cx + colW - pad * 3, y + 5 + ch + 2, cx + digits * numW + pad * 2, buf, 230, 230, 230 );
			DrawUtils::DrawHudNumber( cx + pad, scoreY, DHN_DRAWZERO, score, 255, 255, 255 );
		}

		// column titles
		const int colName   = cx + pad + 28;
		const int colPing   = cx + colW - pad;
		const int colDeaths = cx + colW * 78 / 100;
		const int colScore  = cx + colW * 65 / 100;
		const int ty = y + headH + 4;

		DrawUtils::DrawHudString( colName, ty, colScore - 60, "Player", tr, tg, tb );
		DrawUtils::DrawHudStringReverse( colScore, ty, colScore - 60, SB_Localize( "#PlayerScore", "Score" ), tr, tg, tb );
		DrawUtils::DrawHudStringReverse( colDeaths, ty, colScore + 4, SB_Localize( "#PlayerDeath", "Deaths" ), tr, tg, tb );
		DrawUtils::DrawHudStringReverse( colPing, ty, colDeaths + 4, SB_Localize( "#PlayerPing", "Latency" ), tr, tg, tb );

		// player list box
		const int listY = ty + ch + 4;
		const int listH = footerY - pad - listY;
		if( listH <= rowH )
			continue;

		FillRGBABlend( cx, listY, colW, listH, bg[side][0] / 2, bg[side][1] / 2, bg[side][2] / 2, 70 );
		SB_Outline( cx, listY, colW, listH, line[side][0], line[side][1], line[side][2], 200 );

		int py = listY + 4;
		for( int i = 0; i < count; i++ )
		{
			if( py + rowH > listY + listH )
				break; // no more room

			const int idx = list[i];
			extra_player_info_t *ex = &g_PlayerExtraInfo[idx];
			hud_player_info_t *pl = &g_PlayerInfoList[idx];

			int r = tr, g = tg, b = tb;
			if( ex->dead )
			{
				r = r / 2 + 40; g = g / 2 + 40; b = b / 2 + 40;
			}

			if( pl->thisplayer )
				SB_Outline( cx + 3, py - 1, colW - 6, rowH + 1, 220, 180, 60, 255 );

			// status mark in front of the name
			if( ex->dead )
				DrawUtils::DrawHudString( cx + pad, py, colName - 2, "x", 200, 80, 70 );
			else if( ex->has_c4 )
				DrawUtils::DrawHudString( cx + pad, py, colName - 2, "C4", 255, 176, 0 );
			else if( ex->vip )
				DrawUtils::DrawHudString( cx + pad, py, colName - 2, "VIP", 255, 176, 0 );
			else if( ex->has_defuse_kit )
				DrawUtils::DrawHudString( cx + pad, py, colName - 2, "K", 120, 200, 255 );

			DrawUtils::DrawHudString( colName, py, colScore - 50, pl->name, r, g, b );
			DrawUtils::DrawHudNumberString( colScore, py, colScore - 50, ex->frags, r, g, b );
			DrawUtils::DrawHudNumberString( colDeaths, py, colScore + 4, ex->deaths, r, g, b );

			if( SB_IsBot( idx ))
				DrawUtils::DrawHudStringReverse( colPing, py, colDeaths + 4, "BOT", r, g, b );
			else
				DrawUtils::DrawHudNumberString( colPing, py, colDeaths + 4, pl->ping, r, g, b );

			py += rowH;
		}
	}

	// --- footer: spectators and player count
	buf[0] = 0;
	int spectators = 0, players = 0;
	for( int i = 1; i < MAX_PLAYERS; i++ )
	{
		if( !g_PlayerInfoList[i].name || !g_PlayerInfoList[i].name[0] )
			continue;
		players++;

		int team = g_PlayerExtraInfo[i].teamnumber;
		if( team == TEAM_CT || team == TEAM_TERRORIST )
			continue;

		size_t len = strlen( buf );
		if( len + 4 < sizeof( buf ))
			snprintf( buf + len, sizeof( buf ) - len, "%s%s", spectators ? ", " : "Spectators: ", g_PlayerInfoList[i].name );
		spectators++;
	}
	if( !spectators )
		strncpy( buf, "No spectators", sizeof( buf ));

	DrawUtils::DrawHudString( xstart + pad * 2, footerY, xstart + width * 2 / 3, buf, 240, 240, 240 );

	snprintf( buf, sizeof( buf ), "Players: %d / %d", players, gEngfuncs.GetMaxClients() );
	DrawUtils::DrawHudStringReverse( xend - pad * 2, footerY, xstart + width * 2 / 3, buf, 240, 240, 240 );

	return 1;
}

void CHudScoreboard :: GetAllPlayersInfo( void )
{
	memset( &g_PlayerInfoList[0], 0, sizeof( g_PlayerInfoList[0] ));

	for( int i = 1; i < MAX_PLAYERS; i++ )
		GetPlayerInfo( i, &g_PlayerInfoList[i] );
}

int CHudScoreboard :: MsgFunc_ScoreInfo( const char *pszName, int iSize, void *pbuf )
{
	m_iFlags |= HUD_DRAW;

	BufferReader reader( pszName, pbuf, iSize );
	short cl = reader.ReadByte();
	short frags = reader.ReadShort();
	short deaths = reader.ReadShort();
	short playerclass = reader.ReadShort();
	reader.ReadShort();

	if ( cl > 0 && cl <= MAX_PLAYERS )
	{
		g_PlayerExtraInfo[cl].frags = frags;
		g_PlayerExtraInfo[cl].deaths = deaths;
		g_PlayerExtraInfo[cl].playerclass = playerclass;

		//gViewPort->UpdateOnPlayerInfo();
	}

	return 1;
}

// Message handler for TeamInfo message
// accepts two values:
//		byte: client number
//		string: client team name
int CHudScoreboard :: MsgFunc_TeamInfo( const char *pszName, int iSize, void *pbuf )
{
	BufferReader reader( pszName, pbuf, iSize );
	short cl = reader.ReadByte();
	int teamNumber = 0;

	if ( cl > 0 && cl <= MAX_PLAYERS )
	{
		// set the players team
		char teamName[MAX_TEAM_NAME];
		strncpy( teamName, reader.ReadString(), MAX_TEAM_NAME );
		teamName[MAX_TEAM_NAME-1] = 0;

		if( !strcmp( teamName, "TERRORIST") )
			teamNumber = TEAM_TERRORIST;
		else if( !strcmp( teamName, "CT") )
			teamNumber = TEAM_CT;
		else if( !strcmp( teamName, "SPECTATOR" ) )
		{
			teamNumber = TEAM_SPECTATOR;
		}
		else if( !strcmp( teamName, "UNASSIGNED" ) )
		{
			teamNumber = TEAM_UNASSIGNED;
			strncpy( teamName, "SPECTATOR", MAX_TEAM_NAME );
		}
		// just in case
		else teamNumber = TEAM_UNASSIGNED;

		strncpy( g_PlayerExtraInfo[cl].teamname, teamName, MAX_TEAM_NAME );
		g_PlayerExtraInfo[cl].teamnumber = teamNumber;
	}

	// rebuild the list of teams

	// clear out player counts from teams
	for ( int i = 1; i <= m_iNumTeams; i++ )
	{
		g_TeamInfo[i].players = 0;
	}

	// rebuild the team list
	GetAllPlayersInfo();
	m_iNumTeams = 0;

	for ( int i = 1; i < MAX_PLAYERS; i++ )
	{
		int j;
		//if ( g_PlayerInfoList[i].name == NULL )
		//	continue;

		if ( g_PlayerExtraInfo[i].teamname[0] == 0 )
			continue; // skip over players who are not in a team

		// is this player in an existing team?
		for ( j = 1; j <= m_iNumTeams; j++ )
		{
			if ( g_TeamInfo[j].name[0] == '\0' )
				break;

			if ( !stricmp( g_PlayerExtraInfo[i].teamname, g_TeamInfo[j].name ) )
				break;
		}

		if ( j > m_iNumTeams )
		{
			// they aren't in a listed team, so make a new one
			for ( j = 1; j <= m_iNumTeams; j++ )
			{
				if ( g_TeamInfo[j].name[0] == '\0' )
					break;
			}


			m_iNumTeams = max( j, m_iNumTeams );

			strncpy( g_TeamInfo[j].name, g_PlayerExtraInfo[i].teamname, MAX_TEAM_NAME );
			g_TeamInfo[j].teamnumber = g_PlayerExtraInfo[i].teamnumber;
			g_TeamInfo[j].players = 0;
		}

		g_TeamInfo[j].players++;
	}

	// clear out any empty teams
	for ( int i = 1; i <= m_iNumTeams; i++ )
	{
		if ( g_TeamInfo[i].players < 1 )
			memset( &g_TeamInfo[i], 0, sizeof(team_info_t) );
	}

	return 1;
}

// Message handler for TeamScore message
// accepts three values:
//		string: team name
//		short: teams kills
//		short: teams deaths
// if this message is never received, then scores will simply be the combined totals of the players.
int CHudScoreboard :: MsgFunc_TeamScore( const char *pszName, int iSize, void *pbuf )
{
	BufferReader reader( pszName, pbuf, iSize );
	char *TeamName = reader.ReadString();
	int i;

	// round wins for the CrossFire HUD; read from a copy so the code below is unchanged
	{
		BufferReader copy( pszName, pbuf, iSize );
		copy.ReadString();
		int wins = copy.ReadShort();
		if( !stricmp( TeamName, "CT" ) )
			gHUD.m_CFL.m_iWinsCT = wins;
		else if( !stricmp( TeamName, "TERRORIST" ) )
			gHUD.m_CFL.m_iWinsT = wins;
		copy.Flush();
	}

	// find the team matching the name
	for ( i = 1; i <= m_iNumTeams; i++ )
	{
		if ( !stricmp( TeamName, g_TeamInfo[i].name ) )
			break;
	}
	if ( i > m_iNumTeams )
	{
		reader.Flush();
		return 1;
	}

	// use this new score data instead of combined player scores
	g_TeamInfo[i].scores_overriden = TRUE;
	g_TeamInfo[i].frags = reader.ReadShort();
	// g_TeamInfo[i].deaths = reader.ReadShort();

	return 1;
}

void CHudScoreboard :: DeathMsg( int killer, int victim )
{
	// if we were the one killed,  or the world killed us, set the scoreboard to indicate suicide
	if ( victim == m_iPlayerNum || killer == 0 )
	{
		m_iLastKilledBy = killer ? killer : m_iPlayerNum;
		m_fLastKillTime = gHUD.m_flTime + 10;	// display who we were killed by for 10 seconds

		if ( killer == m_iPlayerNum )
			m_iLastKilledBy = m_iPlayerNum;
	}
}



void CHudScoreboard :: UserCmd_ShowScores( void )
{
	m_bForceDraw = false;
	m_bShowscoresHeld = true;
}

void CHudScoreboard :: UserCmd_HideScores( void )
{
	m_bForceDraw = m_bShowscoresHeld = false;
}


void CHudScoreboard	:: UserCmd_ShowScoreboard2()
{
	if( gEngfuncs.Cmd_Argc() != 9 )
	{
		ConsolePrint("showscoreboard2 <xstart> <xend> <ystart> <yend> <r> <g> <b> <a>");
	}

	// only remember fractions here, pixels are calculated in Draw()
	m_flForceRect[0] = atof(gEngfuncs.Cmd_Argv(1));
	m_flForceRect[1] = atof(gEngfuncs.Cmd_Argv(2));
	m_flForceRect[2] = atof(gEngfuncs.Cmd_Argv(3));
	m_flForceRect[3] = atof(gEngfuncs.Cmd_Argv(4));
	m_colors.r = atoi(gEngfuncs.Cmd_Argv(5));
	m_colors.g = atoi(gEngfuncs.Cmd_Argv(6));
	m_colors.b = atoi(gEngfuncs.Cmd_Argv(7));
	m_colors.a = atoi(gEngfuncs.Cmd_Argv(8));
	m_bDrawStroke = false;
	m_bForceDraw = true;
}

void CHudScoreboard :: UserCmd_HideScoreboard2()
{
	m_bForceDraw = m_bShowscoresHeld = false; // and disable it
}
