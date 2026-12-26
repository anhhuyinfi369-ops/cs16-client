/*
radar.cpp - Radar
Copyright (C) 2016 a1batross

This program is free software; you can redistribute it and/or modify it
under the terms of the GNU General Public License as published by the
Free Software Foundation; either version 2 of the License, or (at
your option) any later version.

This program is distributed in the hope that it will be useful, but
WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software Foundation,
Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA

In addition, as a special exception, the author gives permission to
link the code of this program with the Half-Life Game Engine ("HL
Engine") and Modified Game Libraries ("MODs") developed by Valve,
L.L.C ("Valve").  You must obey the GNU General Public License in all
respects for all of the code used other than the HL Engine and MODs
from Valve.  If you modify this file, you may extend this exception
to your version of the file, but you are not obligated to do so.  If
you do not wish to do so, delete this exception statement from your
version.
*/

#include "hud.h"
#include "cl_util.h"
#include "parsemsg.h"
#include "draw_util.h"
#include "triangleapi.h"
#include "vgui_parser.h"
#include "bsp_minimap.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <atomic>
#include <string>
#include <thread>
#include <vector>
#ifdef __linux__
#include <unistd.h>
#endif

bool CL_IsFreeForAll( void ); // nametags.cpp [gamemodes]: solo modes hide the other players
#ifndef M_PI
#define M_PI		3.14159265358979323846	// matches value in gcc v2 math.h
#endif

static byte	r_RadarCross[8][8] =
{
{1,1,0,0,0,0,1,1},
{1,1,1,0,0,1,1,1},
{0,1,1,1,1,1,1,0},
{0,0,1,1,1,1,0,0},
{0,0,1,1,1,1,0,0},
{0,1,1,1,1,1,1,0},
{1,1,1,0,0,1,1,1},
{1,1,0,0,0,0,1,1}
};

static byte	r_RadarT[8][8] =
{
{1,1,1,1,1,1,1,1},
{1,1,1,1,1,1,1,1},
{0,0,0,1,1,0,0,0},
{0,0,0,1,1,0,0,0},
{0,0,0,1,1,0,0,0},
{0,0,0,1,1,0,0,0},
{0,0,0,1,1,0,0,0},
{0,0,0,1,1,0,0,0}
};

static byte	r_RadarFlippedT[8][8] =
{
{0,0,0,1,1,0,0,0},
{0,0,0,1,1,0,0,0},
{0,0,0,1,1,0,0,0},
{0,0,0,1,1,0,0,0},
{0,0,0,1,1,0,0,0},
{0,0,0,1,1,0,0,0},
{1,1,1,1,1,1,1,1},
{1,1,1,1,1,1,1,1}
};

#define BLOCK_SIZE_MAX 1024

static byte	data2D[BLOCK_SIZE_MAX*4];	// intermediate texbuffer

int CHudRadar::Init()
{
	HOOK_MESSAGE( gHUD.m_Radar, Radar );
	HOOK_COMMAND( gHUD.m_Radar, "drawradar", ShowRadar );
	HOOK_COMMAND( gHUD.m_Radar, "hideradar", HideRadar );
	HOOK_COMMAND( gHUD.m_Radar, "minimap_toggle", ToggleMinimap );
	HOOK_COMMAND( gHUD.m_Radar, "minimap_shape_toggle", ToggleMinimapShape );
	HOOK_COMMAND( gHUD.m_Radar, "minimap_rebuild", RebuildMinimap );
	HOOK_MESSAGE( gHUD.m_Radar, HostageK );
	HOOK_MESSAGE( gHUD.m_Radar, HostagePos );
	HOOK_MESSAGE( gHUD.m_Radar, BombDrop );
	HOOK_MESSAGE( gHUD.m_Radar, BombPickup );
	HOOK_MESSAGE( gHUD.m_Radar, Location );

	m_iFlags = HUD_DRAW;

	cl_radartype = CVAR_CREATE( "cl_radartype", "0", FCVAR_ARCHIVE );

	cl_minimap         = CVAR_CREATE( "cl_minimap",         "1",            FCVAR_ARCHIVE );
	cl_minimap_auto    = CVAR_CREATE( "cl_minimap_auto",    "1",            FCVAR_ARCHIVE );
	cl_minimap_shape   = CVAR_CREATE( "cl_minimap_shape",   "1",            FCVAR_ARCHIVE );
	cl_minimap_size    = CVAR_CREATE( "cl_minimap_size",    "0",            FCVAR_ARCHIVE );
	cl_minimap_range   = CVAR_CREATE( "cl_minimap_range",   "1500",         FCVAR_ARCHIVE );
	cl_minimap_color   = CVAR_CREATE( "cl_minimap_color",   "255 255 255",  FCVAR_ARCHIVE );
	cl_minimap_alpha   = CVAR_CREATE( "cl_minimap_alpha",   "230",          FCVAR_ARCHIVE );
	cl_minimap_bgcolor = CVAR_CREATE( "cl_minimap_bgcolor", "0 0 0 120",    FCVAR_ARCHIVE );
	cl_minimap_border  = CVAR_CREATE( "cl_minimap_border",  "60 160 60 255", FCVAR_ARCHIVE );
	cl_minimap_icons     = CVAR_CREATE( "cl_minimap_icons",     "1",  FCVAR_ARCHIVE );
	cl_minimap_iconsize  = CVAR_CREATE( "cl_minimap_iconsize",  "12", FCVAR_ARCHIVE );
	cl_minimap_bombsites = CVAR_CREATE( "cl_minimap_bombsites", "1",  FCVAR_ARCHIVE );

	memset( m_iIcon, 0, sizeof( m_iIcon ));
	m_bIconsLoaded = false;
	m_iNumSites = 0;
	m_szSitesLoaded[0] = 0;
	for( int i = 0; i <= MAX_PLAYERS; i++ )
	{
		m_vecRadarFrom[i] = m_vecRadarTo[i] = Vector( 0, 0, 0 );
		m_flRadarT0[i] = m_flRadarLast[i] = -1000.0f;
		m_flRadarDur[i] = 0.0f;
		m_flYaw[i] = 0.0f;
		m_flDeadTime[i] = -1000.0f;
		m_bWasDead[i] = false;
	}

	m_iMapTex = 0;
	m_iMapW = m_iMapH = 0;
	m_flMapZoom = 1.0f;
	m_flMapOrigin[0] = m_flMapOrigin[1] = 0.0f;
	m_bMapRotated = false;
	m_szMapLoaded[0] = 0;
	m_bMinimapDraw = m_bCircle = false;
	m_flHalf = 64.0f;
	m_flK = 1.0f;

	bTexturesInitialized = bUseRenderAPI = false;

	gHUD.AddHudElem( this );
	return 1;
}

void CHudRadar::Reset()
{
	// make radar don't draw old players after new map
	for( int i = 0; i < 34; i++ )
	{
		g_PlayerExtraInfo[i].radarflashes = 0;

		if( i <= MAX_HOSTAGES ) g_HostageInfo[i].radarflashes = 0;
	}
}

static void Radar_InitBitmap( int w, int h, byte *buf )
{
	for( int x = 0; x < w; x++ )
	{
		for( int y = 0; y < h; y++ )
		{
			data2D[(y * 8 + x) * 4 + 0] = 255;
			data2D[(y * 8 + x) * 4 + 1] = 255;
			data2D[(y * 8 + x) * 4 + 2] = 255;
			data2D[(y * 8 + x) * 4 + 3] = buf[y*h + x]  * 255;
		}
	}
}

int CHudRadar::InitBuiltinTextures( void )
{
	texFlags_t defFlags = (texFlags_t)(TF_NOMIPMAP |TF_NEAREST | TF_CLAMP | TF_HAS_ALPHA);

	if( bTexturesInitialized )
		return 1;

	const struct
	{
		const char	*name;
		byte	*buf;
		int		*texnum;
		int		w, h;
		void	(*init)( int w, int h, byte *buf );
	}
	textures[] =
	{
	{ "radarT",		   (byte*)r_RadarT,        &hT,	       8, 8, Radar_InitBitmap },
	{ "radarcross",    (byte*)r_RadarCross,    &hCross,    8, 8, Radar_InitBitmap },
	{ "radarflippedT", (byte*)r_RadarFlippedT, &hFlippedT, 8, 8, Radar_InitBitmap }
	};
	size_t	i, num_builtin_textures = sizeof( textures ) / sizeof( textures[0] );

	for( i = 0; i < num_builtin_textures; i++ )
	{
		textures[i].init( textures[i].w, textures[i].h, textures[i].buf );
		*textures[i].texnum = gRenderAPI.GL_CreateTexture( textures[i].name, textures[i].w, textures[i].h, data2D, defFlags );
		if( *textures[i].texnum == 0 )
		{
			// it's maybe safer to leave texture render uninitialized and use classic fillrgba
			for( size_t j = 0; j < i; j++ )
			{
				gRenderAPI.GL_FreeTexture( *textures[j].texnum );
			}
			return 0;
		}
	}

	bTexturesInitialized = true;

	return 1;
}

void CHudRadar::Shutdown( void )
{
	// GL_FreeTexture( hDot ); engine inner texture
	FreeMinimap();

	if( bTexturesInitialized )
	{
		gRenderAPI.GL_FreeTexture( hT );
		gRenderAPI.GL_FreeTexture( hFlippedT );
		gRenderAPI.GL_FreeTexture( hCross );
	}
}

void CHudRadar::InitHUDData( void )
{
	UserCmd_ShowRadar();
	Reset();
}

int CHudRadar::VidInit(void)
{
	bUseRenderAPI = g_iXash && InitBuiltinTextures();

	// the overview image is (re)loaded lazily on the first Draw of the new map
	FreeMinimap();
	m_szMapLoaded[0] = 0;
	m_szSitesLoaded[0] = 0;
	m_iNumSites = 0;
	for( int i = 0; i <= MAX_PLAYERS; i++ )
	{
		m_flRadarLast[i] = -1000.0f;
		m_bWasDead[i] = false;
		m_flDeadTime[i] = -1000.0f;
	}
	m_bIconsLoaded = false; // textures are loaded again (they are freed with the map)

	m_hRadar.SetSpriteByName( "radar" );
	m_hRadarOpaque.SetSpriteByName( "radaropaque" );
	iMaxRadius = (m_hRadar.rect.Width()) / 2.0f;
	return 1;
}

void CHudRadar::UserCmd_HideRadar()
{
	m_iFlags &= ~HUD_DRAW;
}

void CHudRadar::UserCmd_ShowRadar()
{
	m_iFlags |= HUD_DRAW;
}

int CHudRadar::MsgFunc_Radar(const char *pszName,  int iSize, void *pbuf )
{
	BufferReader reader( pszName, pbuf, iSize );

	int index = reader.ReadByte();

	if( index < 1 || index > MAX_PLAYERS )
		return 1;

	Vector org;
	org.x = reader.ReadCoord();
	org.y = reader.ReadCoord();
	org.z = reader.ReadCoord();
	g_PlayerExtraInfo[index].origin = org;

	// the server sends these only now and then: move the icon smoothly from where
	// it is now to the new place, over the time between two messages
	const float now = gHUD.m_flTime;
	const float gap = now - m_flRadarLast[index];
	if( gap > 3.0f || gap < 0.0f )
	{
		// first message (or a long pause): jump
		m_vecRadarFrom[index] = org;
		m_flRadarDur[index] = 0.0f;
	}
	else
	{
		bool vis;
		m_vecRadarFrom[index] = PlayerPos( index, vis );
		m_flRadarDur[index] = gap < 0.05f ? 0.05f : gap;
	}
	m_vecRadarTo[index] = org;
	m_flRadarT0[index] = now;
	m_flRadarLast[index] = now;
	return 1;
}

bool CHudRadar::FlashTime( float flTime, extra_player_info_t *pplayer )
{
	// radar flashing
	if( pplayer->radarflashes )
	{
		if( flTime > pplayer->radarflashtime )
		{
			pplayer->nextflash = !pplayer->nextflash;
			pplayer->radarflashtime += pplayer->radarflashtimedelta;
			pplayer->radarflashes--;
		}
	}
	else
	{
		return true;
	}

	return pplayer->nextflash;
}

bool CHudRadar::HostageFlashTime( float flTime, hostage_info_t *pplayer )
{
	// radar flashing
	if( pplayer->radarflashes )
	{
		if( flTime > pplayer->radarflashtime )
		{
			pplayer->nextflash = !pplayer->nextflash;
			pplayer->radarflashtime += pplayer->radarflashtimedelta;
			pplayer->radarflashes--;
		}
	}
	else
	{
		return false; // non-flashing hostage must be never drawn on radar!
	}

	return pplayer->nextflash;
}

void CHudRadar::DrawZAxis( Vector pos, int r, int g, int b, int a )
{
	const float diff = 128;

	if( pos.z > -diff && pos.z < diff )
	{
		DrawRadarDot( pos.x, pos.y, r, g, b, a );
	}
	else if( pos.z <= -diff )
	{
		// higher than player
		DrawT( pos.x, pos.y, r, g, b, a );
	}
	else
	{
		// lower than player
		DrawFlippedT( pos.x, pos.y, r, g, b, a );
	}
}

int CHudRadar::Draw(float flTime)
{
	// also while choosing a team or dead: the picture of a new map is ready earlier
	const bool bMinimap = IsMinimapActive();

	if ( (gHUD.m_iHideHUDDisplay & HIDEHUD_HEALTH) ||
		 gEngfuncs.IsSpectateOnly() ||
		 !(gHUD.m_iWeaponBits & (1<<(WEAPON_SUIT))) ||
		 gHUD.m_fPlayerDead )
		return 1;

	int iTeamNumber = g_PlayerExtraInfo[ gHUD.m_Scoreboard.m_iPlayerNum ].teamnumber;
	int r, g, b;
	const int iSavedRadius = iMaxRadius;

	m_bMinimapDraw = bMinimap;

	if( m_bMinimapDraw )
	{
		// dots below are placed relative to iMaxRadius (the center of the widget)
		SetupMinimapView();
		DrawMinimapBackground();
	}
	else if( cl_radartype->value )
	{
		SPR_Set(m_hRadarOpaque.spr, 200, 200, 200);
		SPR_DrawHoles(0, 0, 0, &m_hRadarOpaque.rect);
	}
	else
	{
		SPR_Set( m_hRadar.spr, 25, 75, 25 );
		SPR_DrawAdditive( 0, 0, 0, &m_hRadarOpaque.rect );
	}

	if( m_bMinimapDraw && UseIcons() )
	{
		DrawMinimapIcons( flTime );
		DrawPlayerLocation( (int)( m_flHalf * 2.0f ) + 10 );
		iMaxRadius = iSavedRadius;
		return 0;
	}

	if( bUseRenderAPI )
	{
		gEngfuncs.pTriAPI->RenderMode( kRenderTransAdd );
		gEngfuncs.pTriAPI->CullFace( TRI_NONE );
		gEngfuncs.pTriAPI->Brightness( 1 );
	}

	for(int i = 0; i < 33; i++)
	{
		// skip local player and dead players
		if( i == gHUD.m_Scoreboard.m_iPlayerNum || g_PlayerExtraInfo[i].dead )
			continue;

		// skip non-teammates
		if( g_PlayerExtraInfo[i].teamnumber != iTeamNumber )
			continue;

		// [gamemodes] solo modes: nobody is a teammate, no positions on the radar
		if( CL_IsFreeForAll( ))
			continue;

		// decide should player draw at this time. For flashing.
		// Always true for non-flashing players
		if( !FlashTime( flTime, &g_PlayerExtraInfo[i]) )
			continue;

		// player with C4 or VIP must be red
		if( g_PlayerExtraInfo[i].has_c4 || g_PlayerExtraInfo[i].vip )
		{
			DrawUtils::UnpackRGB( r, g, b, RGB_REDISH );
		}
		else
		{
			// white
			DrawUtils::UnpackRGB( r, g, b, RGB_WHITE );
		}

		// calc radar position
		bool visible;
		Vector pos = ProjectPos( PlayerPos( i, visible ));

		DrawZAxis( pos, r, g, b, 255 );
	}

	// Terrorist specific code( C4 Bomb )
	if( g_PlayerExtraInfo[gHUD.m_Scoreboard.m_iPlayerNum].teamnumber == TEAM_TERRORIST )
	{
		if ( !g_PlayerExtraInfo[33].dead &&
			 g_PlayerExtraInfo[33].radarflashes &&
			 FlashTime( flTime, &g_PlayerExtraInfo[33] ))
		{
			Vector pos = ProjectPos( g_PlayerExtraInfo[33].origin );
			if( g_PlayerExtraInfo[33].playerclass ) // bomb planted
			{
				DrawCross( pos.x, pos.y, 255, 0, 0, 255 );
			}
			else
			{
				DrawZAxis( pos, 255, 0, 0, 255 );
			}
		}
	}
	// Counter-Terrorist specific code( hostages )
	else if( g_PlayerExtraInfo[gHUD.m_Scoreboard.m_iPlayerNum].teamnumber == TEAM_CT )
	{
		// draw hostages for CT
		for( int i = 1; i <= MAX_HOSTAGES; i++ )
		{
			if( !HostageFlashTime( flTime, g_HostageInfo + i ) )
			{
				continue;
			}

			Vector pos = ProjectPos( g_HostageInfo[i].origin );
			if( g_HostageInfo[i].dead )
			{
				DrawZAxis( pos, 255, 0, 0, 255 );
			}
			else
			{
				DrawZAxis( pos, 4, 25, 110, 255 );
			}
		}
	}

	DrawPlayerLocation( ( m_bMinimapDraw ? (int)( m_flHalf * 2.0f ) : m_hRadarOpaque.rect.Height() ) + 10 );

	iMaxRadius = iSavedRadius;

	return 0;
}

void CHudRadar::DrawPlayerLocation( int y )
{
	const char *szLocation = g_PlayerExtraInfo[gHUD.m_Scoreboard.m_iPlayerNum].location;
	if( szLocation[0] )
	{
		// Localize the location string
		const char *szLocalizedLocation = Localize( szLocation );

		// don't draw unlocalized location
		if( szLocalizedLocation[0] == '#' )
			return;

		int x = ( m_bMinimapDraw ? (int)( m_flHalf * 2.0f ) : m_hRadarOpaque.rect.Width() ) / 2;
		int len = DrawUtils::ConsoleStringLen( szLocalizedLocation );

		x = x - len / 2;
		if( x < 0 ) x = 0;

		DrawUtils::SetConsoleTextColor( g_ColorGreen[0], g_ColorGreen[1], g_ColorGreen[2] );
		DrawUtils::DrawConsoleString( x, y, szLocalizedLocation );
	}
}

inline void CHudRadar::DrawColoredTexture( int x, int y, int size, byte r, byte g, byte b, byte a, int texHandle )
{
	gRenderAPI.GL_Bind( 0, texHandle );

	// gEngfuncs.pTriAPI->Begin( TRI_QUADS );

	gEngfuncs.pTriAPI->Color4ub( r, g, b, a );
	DrawUtils::Draw2DQuad( (iMaxRadius + x - size * 2) * gHUD.m_flScale,
						   (iMaxRadius + y - size * 2) * gHUD.m_flScale,
						   (iMaxRadius + x + size * 2) * gHUD.m_flScale,
						   (iMaxRadius + y + size * 2) * gHUD.m_flScale);
	
	// gEngfuncs.pTriAPI->End();
}


void CHudRadar::DrawRadarDot( int x, int y, int r, int g, int b, int a )
{
	const int size = 1;
	if( bUseRenderAPI )
	{
		DrawColoredTexture( x, y, size, r, g, b, a, gHUD.m_WhiteTex );
	}
	else
	{
		FillRGBA(iMaxRadius + x - size*2, iMaxRadius + y - size*2, size*4, size*4, r, g, b, a);
	}
}


void CHudRadar::DrawCross( int x, int y, int r, int g, int b, int a )
{
	const int size = 2;
	if( bUseRenderAPI )
	{
		DrawColoredTexture( x, y, size, r, g, b, a, hCross );
	}
	else
	{
		FillRGBA(iMaxRadius + x, iMaxRadius + y, size, size, r, g, b, a);
		FillRGBA(iMaxRadius + x - size, iMaxRadius + y - size, size, size, r, g, b, a);
		FillRGBA(iMaxRadius + x - size, iMaxRadius + y + size, size, size, r, g, b, a);
		FillRGBA(iMaxRadius + x + size, iMaxRadius + y - size, size, size, r, g, b, a);
		FillRGBA(iMaxRadius + x + size, iMaxRadius + y + size, size, size, r, g, b, a);
	}
}

void CHudRadar::DrawT( int x, int y, int r, int g, int b, int a )
{
	const int size = 2;

	if( bUseRenderAPI )
	{
		DrawColoredTexture( x, y, size, r, g, b, a, hT );
	}
	else
	{
		FillRGBA( iMaxRadius + x - size, iMaxRadius + y - size, size * 3, size, r, g, b, a);
		FillRGBA( iMaxRadius + x, iMaxRadius + y, size, size * 2, r, g, b, a);
	}
}

void CHudRadar::DrawFlippedT( int x, int y, int r, int g, int b, int a )
{
	const int size = 2;
	if( bUseRenderAPI )
	{
		DrawColoredTexture( x, y, size, r, g, b, a, hFlippedT );
	}
	else
	{
		FillRGBA( iMaxRadius + x, iMaxRadius + y - size, size, size*2, r, g, b, a);
		FillRGBA( iMaxRadius + x - size, iMaxRadius + y + size, size*3, size, r, g, b, a);
	}
}


Vector CHudRadar::WorldToRadar(const Vector vPlayerOrigin, const Vector vObjectOrigin, const Vector vAngles  )
{
	Vector2D diff = vObjectOrigin.Make2D() - vPlayerOrigin.Make2D();
	const float RADAR_SCALE = 32.0f;

	// Supply epsilon values to avoid divide-by-zero
	if( diff.x == 0 )
		diff.x = 0.00001f;
	if( diff.y == 0 )
		diff.y = 0.00001f;

	float flOffset = DEG2RAD( vAngles.y - RAD2DEG( atan2( diff.y, diff.x ) ) );

	// this magic 32.0f just scales position on radar
	float iRadius = min( diff.Length() / RADAR_SCALE, iMaxRadius );

	// transform origin difference to radar source
	Vector ret( (float)(iRadius * sin(flOffset)),
				(float)(iRadius * -cos(flOffset)),
				(float)(vPlayerOrigin.z - vObjectOrigin.z) );

	return ret;
}

int CHudRadar::MsgFunc_BombDrop(const char *pszName, int iSize, void *pbuf)
{
	BufferReader reader( pszName, pbuf, iSize );

	g_PlayerExtraInfo[33].origin.x = reader.ReadCoord();
	g_PlayerExtraInfo[33].origin.y = reader.ReadCoord();
	g_PlayerExtraInfo[33].origin.z = reader.ReadCoord();

	g_PlayerExtraInfo[33].radarflashes = 99999;
	g_PlayerExtraInfo[33].radarflashtime = gHUD.m_flTime;
	g_PlayerExtraInfo[33].radarflashtimedelta = 0.5f;
	strncpy(g_PlayerExtraInfo[33].teamname, "TERRORIST", MAX_TEAM_NAME);
	g_PlayerExtraInfo[33].dead = false;
	g_PlayerExtraInfo[33].nextflash = true;

	int Flag = reader.ReadByte();
	g_PlayerExtraInfo[33].playerclass = Flag;

	if( Flag ) // bomb planted
	{
		gHUD.m_SpectatorGui.m_bBombPlanted = 0;
		gHUD.m_Timer.m_iFlags = 0;
	}
	return 1;
}

int CHudRadar::MsgFunc_BombPickup(const char *pszName, int iSize, void *pbuf)
{
	g_PlayerExtraInfo[33].radarflashes = false;
	g_PlayerExtraInfo[33].dead = true;

	return 1;
}

int CHudRadar::MsgFunc_HostagePos(const char *pszName, int iSize, void *pbuf)
{

	BufferReader reader( pszName, pbuf, iSize );
	int Flag = reader.ReadByte();
	int idx = reader.ReadByte();
	if( idx >= 1 && idx <= MAX_HOSTAGES )
	{
		g_HostageInfo[idx].origin.x = reader.ReadCoord();
		g_HostageInfo[idx].origin.y = reader.ReadCoord();
		g_HostageInfo[idx].origin.z = reader.ReadCoord();
		g_HostageInfo[idx].dead = false;

		if( Flag == 1 ) // first message about this hostage, start flashing
		{
			g_HostageInfo[idx].radarflashes = 99999;
			g_HostageInfo[idx].radarflashtime = gHUD.m_flTime;
			g_HostageInfo[idx].radarflashtimedelta = 0.5f;
		}
	}

	return 1;
}

int CHudRadar::MsgFunc_HostageK(const char *pszName, int iSize, void *pbuf)
{
	BufferReader reader( pszName, pbuf, iSize );
	int idx = reader.ReadByte();
	if ( idx >= 1 && idx <= MAX_HOSTAGES )
	{
		g_HostageInfo[idx].dead = true;
		g_HostageInfo[idx].radarflashtime = gHUD.m_flTime;
		g_HostageInfo[idx].radarflashes = 15;
		g_HostageInfo[idx].radarflashtimedelta = 0.1f;
	}

	return 1;
}

int CHudRadar::MsgFunc_Location(const char *pszName, int iSize, void *pbuf)
{
	BufferReader reader( pszName, pbuf, iSize );

	int player = reader.ReadByte();
	if( player >= 1 && player <= MAX_PLAYERS )
	{
		const char *location = reader.ReadString();

		strncpy( g_PlayerExtraInfo[player].location, location, sizeof( g_PlayerExtraInfo[player].location ) );
		g_PlayerExtraInfo[player].location[31] = 0;

		GetClientVoiceHud()->UpdateLocation( player, g_PlayerExtraInfo[player].location );
	}
	return 0;
}

/*
=====================================================================
Minimap
Draws the overview image (overviews/<map>.bmp + overviews/<map>.txt)
of the current map in place of the original radar. The image is
centered on the local player and rotated so that "forward" is up.
Teammates, C4 and hostages are still drawn as the usual dots.
=====================================================================
*/

static inline int ClampInt( int v, int lo, int hi )
{
	return v < lo ? lo : ( v > hi ? hi : v );
}

// parses "r g b" or "r g b a" cvar, keeps defaults for what's missing/invalid
static void ParseColorCvar( cvar_t *cv, int out[4], const int def[4] )
{
	int c[4] = { def[0], def[1], def[2], def[3] };

	for( int i = 0; i < 4; i++ )
		out[i] = def[i];

	if( !cv || !cv->string )
		return;

	if( sscanf( cv->string, "%d %d %d %d", &c[0], &c[1], &c[2], &c[3] ) < 3 )
		return;

	for( int i = 0; i < 4; i++ )
		out[i] = ClampInt( c[i], 0, 255 );
}

static inline unsigned ReadLE16( const byte *p )
{
	return p[0] | ( p[1] << 8 );
}

static inline unsigned ReadLE32( const byte *p )
{
	return p[0] | ( p[1] << 8 ) | ( p[2] << 16 ) | ( (unsigned)p[3] << 24 );
}

bool CHudRadar::MinimapReady()
{
	return bUseRenderAPI && cl_minimap && cl_minimap->value != 0.0f && m_iMapTex != 0;
}

// true when the minimap should be drawn this frame (loads the image on map change)
bool CHudRadar::IsMinimapActive()
{
	if( !bUseRenderAPI || !cl_minimap || cl_minimap->value == 0.0f )
		return false;

	const char *level = gEngfuncs.pfnGetLevelName();
	if( !level || !level[0] )
		return false;

	if( strcmp( level, m_szMapLoaded ) != 0 )
		LoadMinimap( level );
	else
		PollAutoMinimap();

	return m_iMapTex != 0; // no image -> original radar is drawn instead
}

int CHudRadar::GetWidth()
{
	if( MinimapReady() )
		return GetMinimapSize();

	return m_hRadar.rect.right;
}

int CHudRadar::GetMinimapSize()
{
	int size = cl_minimap_size ? (int)cl_minimap_size->value : 0;

	if( size <= 0 )
		size = m_hRadar.rect.Width(); // follow the original radar

	if( size <= 0 )
		size = 128;

	return ClampInt( size, 32, 512 ) & ~1; // even, so the center is a whole number
}

void CHudRadar::FreeMinimap()
{
	StopAutoMinimap();

	if( m_iMapTex )
	{
		gRenderAPI.GL_FreeTexture( m_iMapTex );
		m_iMapTex = 0;
	}
}

void CHudRadar::UserCmd_ToggleMinimap()
{
	const bool enable = cl_minimap->value == 0.0f;

	gEngfuncs.Cvar_SetValue( "cl_minimap", enable ? 1.0f : 0.0f );
	gEngfuncs.Con_Printf( enable ? "Minimap enabled\n" : "Original radar enabled\n" );
}

void CHudRadar::UserCmd_ToggleMinimapShape()
{
	const bool round = cl_minimap_shape->value == 0.0f;

	gEngfuncs.Cvar_SetValue( "cl_minimap_shape", round ? 1.0f : 0.0f );
	gEngfuncs.Con_Printf( round ? "Minimap shape: round\n" : "Minimap shape: square\n" );
}

// "maps/de_dust.bsp" -> "de_dust"
static void MinimapName( const char *level, char *name, size_t size )
{
	const char *start = strrchr( level, '/' );
	start = start ? start + 1 : level;
	// maps of the map builder: "maps/studio/x.bsp" -> "studio/x", the menu makes their picture
	if( !strncmp( level, "maps/studio/", 12 ))
		start = level + 5;
	strncpy( name, start, size - 1 );
	name[size - 1] = 0;

	char *dot = strrchr( name, '.' );
	if( dot )
		*dot = 0;
}

// reads overviews/<name>.txt: ZOOM, ORIGIN, ROTATED and the first layer's IMAGE
bool CHudRadar::ParseOverviewTxt( const char *name, char *image, size_t imageSize )
{
	char path[256];
	char token[1024];

	snprintf( path, sizeof( path ), "overviews/%s.txt", name );

	char *file = (char *)gEngfuncs.COM_LoadFile( path, 5, NULL );
	if( !file )
		return false;

	m_flMapZoom = 1.0f;
	m_flMapOrigin[0] = m_flMapOrigin[1] = 0.0f;
	m_bMapRotated = false;

	bool haveImage = false;
	char *pfile = file;

	// unknown tokens (braces, HEIGHT, INSET values...) are simply skipped
	while( ( pfile = gEngfuncs.COM_ParseFile( pfile, token ) ) != NULL )
	{
		if( !stricmp( token, "zoom" ) )
		{
			if( !( pfile = gEngfuncs.COM_ParseFile( pfile, token ) ) ) break;
			m_flMapZoom = (float)atof( token );
		}
		else if( !stricmp( token, "origin" ) )
		{
			if( !( pfile = gEngfuncs.COM_ParseFile( pfile, token ) ) ) break;
			m_flMapOrigin[0] = (float)atof( token );
			if( !( pfile = gEngfuncs.COM_ParseFile( pfile, token ) ) ) break;
			m_flMapOrigin[1] = (float)atof( token );
			if( !( pfile = gEngfuncs.COM_ParseFile( pfile, token ) ) ) break; // z is not used
		}
		else if( !stricmp( token, "rotated" ) )
		{
			if( !( pfile = gEngfuncs.COM_ParseFile( pfile, token ) ) ) break;
			m_bMapRotated = atoi( token ) != 0;
		}
		else if( !stricmp( token, "image" ) && !haveImage )
		{
			if( !( pfile = gEngfuncs.COM_ParseFile( pfile, token ) ) ) break;
			strncpy( image, token, imageSize - 1 );
			image[imageSize - 1] = 0;
			haveImage = true;
		}
	}

	gEngfuncs.COM_FreeFile( file );

	if( m_flMapZoom <= 0.0f )
		m_flMapZoom = 1.0f;

	return true;
}

// Loads an uncompressed 8/24/32 bit BMP and uploads it as an RGBA texture.
// Pure green (the usual overview background) becomes transparent.
// The texture gets a 1 texel transparent border, so anything outside the
// image stays transparent when texcoords go past [0..1].
bool CHudRadar::LoadOverviewBMP( const char *path )
{
	int len = 0;
	byte *data = (byte *)gEngfuncs.COM_LoadFile( path, 5, &len );

	if( !data )
		return false;

	const bool ok = UploadOverview( data, len );
	gEngfuncs.COM_FreeFile( data );
	return ok;
}

bool CHudRadar::UploadOverview( const byte *data, int len )
{
	bool ok = false;
	byte *rgba = NULL;

	do
	{
		if( len < 54 || data[0] != 'B' || data[1] != 'M' )
			break;

		const unsigned dataOffset = ReadLE32( data + 10 );
		const unsigned hdrSize    = ReadLE32( data + 14 );
		int w = (int)ReadLE32( data + 18 );
		int h = (int)ReadLE32( data + 22 );
		const unsigned bpp   = ReadLE16( data + 28 );
		const unsigned comp  = ReadLE32( data + 30 );
		unsigned colors      = ReadLE32( data + 46 );
		const bool topDown   = h < 0;

		if( topDown )
			h = -h;

		if( hdrSize < 40 || w <= 0 || h <= 0 || w > 4096 || h > 4096 )
			break;

		if( bpp != 8 && bpp != 24 && bpp != 32 )
			break;

		if( comp != 0 && !( comp == 3 && bpp == 32 ) ) // BI_RGB only (BI_BITFIELDS 32 bit treated as BGRA)
			break;

		const unsigned stride = ( ( (unsigned)w * bpp + 31 ) / 32 ) * 4;

		if( (unsigned long long)dataOffset + (unsigned long long)stride * h > (unsigned long long)len )
			break;

		byte palette[256][4];
		memset( palette, 0, sizeof( palette ) );

		if( bpp == 8 )
		{
			if( colors == 0 || colors > 256 )
				colors = 256;

			const unsigned palOffset = 14 + hdrSize;

			if( (unsigned long long)palOffset + colors * 4ull > (unsigned long long)len )
				break;

			memcpy( palette, data + palOffset, colors * 4 );
		}

		const int pw = w + 2, ph = h + 2;

		rgba = (byte *)calloc( (size_t)pw * ph, 4 ); // zeroed -> transparent border
		if( !rgba )
			break;

		for( int y = 0; y < h; y++ )
		{
			const byte *src = data + dataOffset + (size_t)stride * ( topDown ? y : ( h - 1 - y ) );
			byte *dst = rgba + ( (size_t)( y + 1 ) * pw + 1 ) * 4;

			for( int x = 0; x < w; x++, dst += 4 )
			{
				int r, g, b;

				if( bpp == 8 )
				{
					const byte *c = palette[src[x]];
					b = c[0]; g = c[1]; r = c[2];
				}
				else
				{
					const byte *c = src + x * ( bpp / 8 );
					b = c[0]; g = c[1]; r = c[2];
				}

				if( g >= 232 && r <= 24 && b <= 24 ) // color key: pure green
				{
					dst[0] = dst[1] = dst[2] = dst[3] = 0;
				}
				else
				{
					dst[0] = r; dst[1] = g; dst[2] = b; dst[3] = 255;
				}
			}
		}

		m_iMapTex = gRenderAPI.GL_CreateTexture( "*cs16_minimap", pw, ph, rgba,
			(texFlags_t)( TF_NOMIPMAP | TF_CLAMP | TF_HAS_ALPHA ) );

		if( m_iMapTex )
		{
			m_iMapW = w;
			m_iMapH = h;
			ok = true;
		}
	}
	while( 0 );

	free( rgba );

	return ok;
}

/*
=====================================================================
Pictures for maps without an overview (nearly all custom maps)
Made from the .bsp on another thread, so the game does not stop. The
result is kept in overviews/<map>.bmp + .txt; the first line of that
.txt has a checksum of the map, so a new version of the map gets a new
picture. Files that came with a map are never changed.
=====================================================================
*/
#define AUTO_MINIMAP_MARK "// auto minimap"

struct auto_minimap_t
{
	CBspMinimap maker;
	byte *bsp;
	int   len;
	std::thread thread;
	std::atomic<bool> done;
	bool  ok;
	bool  save;
	char  name[64];
	auto_minimap_t() : bsp( NULL ), len( 0 ), done( false ), ok( false ), save( false ) { name[0] = 0; }
};

static auto_minimap_t *s_pAuto;

static void AutoMinimap_Thread( auto_minimap_t *job )
{
#ifdef __linux__
	if( nice( 10 ) == -1 ) {} // only this thread: the game goes first
#endif
	try
	{
		job->ok = job->maker.Make( job->bsp, job->len );
	}
	catch( ... ) // not enough memory
	{
		job->ok = false;
	}
	job->done = true;
}

// 0: no such file, 1: the file came with the map, 2: made here, for this version of the map,
// 3: made here, for another version
static int AutoMinimap_CheckTxt( const char *name, const char *level )
{
	char path[256];
	snprintf( path, sizeof( path ), "overviews/%s.txt", name );

	char *file = (char *)gEngfuncs.COM_LoadFile( path, 5, NULL );
	if( !file )
		return 0;

	int version = 0, result = 1;
	unsigned sum = 0;
	if( !strncmp( file, AUTO_MINIMAP_MARK, strlen( AUTO_MINIMAP_MARK )))
	{
		result = 3;
		int len = 0;
		byte *bsp = (byte *)gEngfuncs.COM_LoadFile( level, 5, &len );
		if( sscanf( file + strlen( AUTO_MINIMAP_MARK ), "%d %u", &version, &sum ) == 2 && bsp
			&& version == CBspMinimap::VERSION && sum == CBspMinimap::Checksum( bsp, len ))
			result = 2;
		if( bsp )
			gEngfuncs.COM_FreeFile( bsp );
	}
	gEngfuncs.COM_FreeFile( file );
	return result;
}

void CHudRadar::StopAutoMinimap()
{
	if( !s_pAuto )
		return;

	s_pAuto->maker.Stop();
	if( s_pAuto->thread.joinable( ))
		s_pAuto->thread.join();
	if( s_pAuto->bsp )
		gEngfuncs.COM_FreeFile( s_pAuto->bsp );
	delete s_pAuto;
	s_pAuto = NULL;
}

void CHudRadar::StartAutoMinimap( const char *level, const char *name, bool save )
{
	StopAutoMinimap();

	auto_minimap_t *job = new auto_minimap_t;
	job->bsp = (byte *)gEngfuncs.COM_LoadFile( level, 5, &job->len );
	if( !job->bsp )
	{
		delete job;
		return;
	}
	job->save = save;
	strncpy( job->name, name, sizeof( job->name ) - 1 );
	job->name[sizeof( job->name ) - 1] = 0;
	s_pAuto = job;

	try
	{
		// files are read here: the file functions of the engine are for the main thread only
		std::vector<std::string> names;
		CBspMinimap::ExternalTextures( job->bsp, job->len, names );
		for( size_t i = 0; i < names.size(); i++ )
		{
			int len = 0;
			byte *tex = (byte *)gEngfuncs.COM_LoadFile( ( names[i] + ".mip" ).c_str(), 5, &len );
			if( !tex )
				continue;
			job->maker.AddTexture( names[i], tex, len );
			gEngfuncs.COM_FreeFile( tex );
		}
		job->thread = std::thread( AutoMinimap_Thread, job );
	}
	catch( ... )
	{
		StopAutoMinimap();
		return;
	}
	gEngfuncs.Con_Printf( "Minimap: making a picture for %s\n", name );
}

// takes the picture when the thread is ready
void CHudRadar::PollAutoMinimap()
{
	if( !s_pAuto || !s_pAuto->done )
		return;

	s_pAuto->thread.join();

	const CBspMinimap &m = s_pAuto->maker;
	const char *name = s_pAuto->name;
	if( s_pAuto->ok )
	{
		if( m_iMapTex )
		{
			gRenderAPI.GL_FreeTexture( m_iMapTex );
			m_iMapTex = 0;
		}
		m_flMapZoom = m.m_flZoom;
		m_flMapOrigin[0] = m.m_flOrigin[0];
		m_flMapOrigin[1] = m.m_flOrigin[1];
		m_bMapRotated = m.m_bRotated;
		UploadOverview( &m.m_Bmp[0], (int)m.m_Bmp.size( ));

		if( s_pAuto->save )
		{
			char file[128], text[512];
			snprintf( file, sizeof( file ), "overviews/%s.bmp", name );
			snprintf( text, sizeof( text ), AUTO_MINIMAP_MARK " %d %u\nglobal\n{\n\tZOOM\t%.3f\n\tORIGIN\t%d %d 0\n\tROTATED\t%d\n}\n\nlayer\n{\n\tIMAGE\t\"%s\"\n\tHEIGHT\t0\n}\n",
				(int)CBspMinimap::VERSION, CBspMinimap::Checksum( s_pAuto->bsp, s_pAuto->len ), m.m_flZoom,
				(int)m.m_flOrigin[0], (int)m.m_flOrigin[1], m.m_bRotated ? 1 : 0, file );
			bool ok = gRenderAPI.pfnSaveFile( file, &m.m_Bmp[0], (int)m.m_Bmp.size( )) != 0;
			if( ok )
			{
				snprintf( file, sizeof( file ), "overviews/%s.txt", name );
				ok = gRenderAPI.pfnSaveFile( file, text, (int)strlen( text )) != 0;
			}
			gEngfuncs.Con_Printf( ok ? "Minimap: picture of %s saved\n" : "Minimap: can't save the picture of %s, it is made again next time\n", name );
		}
	}
	else
		gEngfuncs.Con_Printf( "Minimap: no picture could be made for %s, using the original radar\n", name );

	StopAutoMinimap();
}

// picture that is made from the .bsp again, e.g. after a missing .wad was added
void CHudRadar::UserCmd_RebuildMinimap()
{
	const char *level = gEngfuncs.pfnGetLevelName();
	if( !bUseRenderAPI || !level || !level[0] || strcmp( level, m_szMapLoaded ))
	{
		gEngfuncs.Con_Printf( "Minimap: turn on cl_minimap and join a game first\n" );
		return;
	}

	char name[64];
	MinimapName( level, name, sizeof( name ));
	StartAutoMinimap( level, name, AutoMinimap_CheckTxt( name, level ) != 1 );
}

void CHudRadar::LoadMinimap( const char *level )
{
	char name[64];
	char image[256];

	FreeMinimap();

	// remember the level, so we don't retry (and don't spam the console) every frame
	strncpy( m_szMapLoaded, level, sizeof( m_szMapLoaded ) - 1 );
	m_szMapLoaded[sizeof( m_szMapLoaded ) - 1] = 0;

	MinimapName( level, name, sizeof( name ));
	snprintf( image, sizeof( image ), "overviews/%s.bmp", name );

	const int txt = AutoMinimap_CheckTxt( name, level );
	if( ( txt == 1 || txt == 2 ) && ParseOverviewTxt( name, image, sizeof( image )) && LoadOverviewBMP( image ))
		return;

	// "studio/_xay" is the empty level of the map builder
	if( cl_minimap_auto->value != 0.0f && strncmp( name, "studio/_", 8 ))
		StartAutoMinimap( level, name, txt != 1 );
	else if( txt == 0 )
		gEngfuncs.Con_Printf( "Minimap: overviews/%s.txt not found, using the original radar\n", name );
	else
		gEngfuncs.Con_Printf( "Minimap: can't load %s, using the original radar\n", image );
}

void CHudRadar::SetupMinimapView()
{
	const float yaw = DEG2RAD( gHUD.m_vecAngles.y );
	const float range = ClampInt( (int)cl_minimap_range->value, 128, 16384 );

	m_bCircle = cl_minimap_shape->value != 0.0f;
	m_flHalf = GetMinimapSize() * 0.5f;
	m_flK = m_flHalf / range;

	m_flFwd[0] = cosf( yaw );
	m_flFwd[1] = sinf( yaw );
	m_flRight[0] = sinf( yaw );
	m_flRight[1] = -cosf( yaw );

	// center on the drawn (predicted, interpolated) local player: smoother than
	// the client data origin, which only changes when a server update comes
	cl_entity_t *me = gEngfuncs.GetLocalPlayer();
	m_vecMe = me ? me->origin : gHUD.m_vecOrigin;

	iMaxRadius = (int)m_flHalf; // dots are positioned relative to this
}

// world position -> position on the widget, relative to its center (HUD units)
// x goes right, y goes down, z is the height difference like in WorldToRadar
Vector CHudRadar::ProjectPos( const Vector &vObjectOrigin )
{
	if( !m_bMinimapDraw )
		return WorldToRadar( gHUD.m_vecOrigin, vObjectOrigin, gHUD.m_vecAngles );

	const float dx = vObjectOrigin.x - m_vecMe.x;
	const float dy = vObjectOrigin.y - m_vecMe.y;

	float sx = ( dx * m_flRight[0] + dy * m_flRight[1] ) * m_flK;
	float sy = -( dx * m_flFwd[0] + dy * m_flFwd[1] ) * m_flK;

	// keep the dots inside the frame, in the same direction
	const float limit = m_flHalf - 3.0f;

	if( m_bCircle )
	{
		const float len = sqrtf( sx * sx + sy * sy );

		if( len > limit )
		{
			sx *= limit / len;
			sy *= limit / len;
		}
	}
	else
	{
		const float m = fmaxf( fabsf( sx ), fabsf( sy ) );

		if( m > limit )
		{
			sx *= limit / m;
			sy *= limit / m;
		}
	}

	return Vector( sx, sy, m_vecMe.z - vObjectOrigin.z );
}

// widget position (HUD units from the center) -> texcoords in the overview texture
void CHudRadar::MinimapUV( float sx, float sy, float &u, float &v )
{
	// inverse of ProjectPos: widget -> world offset from the player
	const float inv = 1.0f / m_flK;
	const float dx = ( sx * m_flRight[0] - sy * m_flFwd[0] ) * inv;
	const float dy = ( sx * m_flRight[1] - sy * m_flFwd[1] ) * inv;

	const float wx = m_vecMe.x + dx - m_flMapOrigin[0];
	const float wy = m_vecMe.y + dy - m_flMapOrigin[1];

	// Same layout as the spectator overview: the image is 8x6 tiles of
	// 1024/zoom world units, centered on ORIGIN (see CHudSpectator::DrawOverview).
	float mu, mv;

	if( m_bMapRotated )
	{
		mu = 0.5f + wx * m_flMapZoom / 8192.0f;
		mv = 0.5f - wy * m_flMapZoom / 6144.0f;
	}
	else
	{
		mu = 0.5f - wy * m_flMapZoom / 8192.0f;
		mv = 0.5f - wx * m_flMapZoom / 6144.0f;
	}

	// account for the 1 texel border around the image
	u = ( mu * m_iMapW + 1.0f ) / ( m_iMapW + 2 );
	v = ( mv * m_iMapH + 1.0f ) / ( m_iMapH + 2 );
}

void CHudRadar::DrawMinimapShape( float cx, float cy, bool textured )
{
	const float s = gHUD.m_flScale;
	float u = 0.0f, v = 0.0f;

	if( !m_bCircle )
	{
		// the mapping is linear, so the four corners are enough
		static const float corner[4][2] = { { -1, -1 }, { -1, 1 }, { 1, 1 }, { 1, -1 } };

		gEngfuncs.pTriAPI->Begin( TRI_QUADS );

		for( int i = 0; i < 4; i++ )
		{
			const float sx = corner[i][0] * m_flHalf;
			const float sy = corner[i][1] * m_flHalf;

			if( textured )
				MinimapUV( sx, sy, u, v );

			gEngfuncs.pTriAPI->TexCoord2f( u, v );
			gEngfuncs.pTriAPI->Vertex3f( cx + sx * s, cy + sy * s, 0 );
		}

		gEngfuncs.pTriAPI->End();
	}
	else
	{
		const int segments = 48;

		gEngfuncs.pTriAPI->Begin( TRI_TRIANGLE_FAN );

		if( textured )
			MinimapUV( 0, 0, u, v );

		gEngfuncs.pTriAPI->TexCoord2f( u, v );
		gEngfuncs.pTriAPI->Vertex3f( cx, cy, 0 );

		for( int i = 0; i <= segments; i++ )
		{
			const float a = (float)( 2.0 * M_PI * i / segments );
			const float sx = cosf( a ) * m_flHalf;
			const float sy = sinf( a ) * m_flHalf;

			if( textured )
				MinimapUV( sx, sy, u, v );

			gEngfuncs.pTriAPI->TexCoord2f( u, v );
			gEngfuncs.pTriAPI->Vertex3f( cx + sx * s, cy + sy * s, 0 );
		}

		gEngfuncs.pTriAPI->End();
	}
}

void CHudRadar::DrawMinimapBorder( float cx, float cy, float thickness )
{
	const float s = gHUD.m_flScale;
	const float r = m_flHalf * s;

	if( !m_bCircle )
	{
		const float x1 = cx - r, y1 = cy - r, x2 = cx + r, y2 = cy + r;

		DrawUtils::Draw2DQuad( x1, y1, x2, y1 + thickness ); // top
		DrawUtils::Draw2DQuad( x1, y2 - thickness, x2, y2 ); // bottom
		DrawUtils::Draw2DQuad( x1, y1 + thickness, x1 + thickness, y2 - thickness ); // left
		DrawUtils::Draw2DQuad( x2 - thickness, y1 + thickness, x2, y2 - thickness ); // right
	}
	else
	{
		const int segments = 48;
		const float ri = r - thickness;

		gEngfuncs.pTriAPI->Begin( TRI_QUADS );

		for( int i = 0; i < segments; i++ )
		{
			const float a0 = (float)( 2.0 * M_PI * i / segments );
			const float a1 = (float)( 2.0 * M_PI * ( i + 1 ) / segments );

			gEngfuncs.pTriAPI->TexCoord2f( 0, 0 );
			gEngfuncs.pTriAPI->Vertex3f( cx + cosf( a0 ) * ri, cy + sinf( a0 ) * ri, 0 );
			gEngfuncs.pTriAPI->TexCoord2f( 0, 1 );
			gEngfuncs.pTriAPI->Vertex3f( cx + cosf( a1 ) * ri, cy + sinf( a1 ) * ri, 0 );
			gEngfuncs.pTriAPI->TexCoord2f( 1, 1 );
			gEngfuncs.pTriAPI->Vertex3f( cx + cosf( a1 ) * r, cy + sinf( a1 ) * r, 0 );
			gEngfuncs.pTriAPI->TexCoord2f( 1, 0 );
			gEngfuncs.pTriAPI->Vertex3f( cx + cosf( a0 ) * r, cy + sinf( a0 ) * r, 0 );
		}

		gEngfuncs.pTriAPI->End();
	}
}

void CHudRadar::DrawMinimapBackground()
{
	static const int defTint[4]   = { 255, 255, 255, 255 };
	static const int defBg[4]     = { 0, 0, 0, 120 };
	static const int defBorder[4] = { 60, 160, 60, 255 };

	int tint[4], bg[4], border[4];

	ParseColorCvar( cl_minimap_color, tint, defTint );
	ParseColorCvar( cl_minimap_bgcolor, bg, defBg );
	ParseColorCvar( cl_minimap_border, border, defBorder );

	const int alpha = ClampInt( (int)cl_minimap_alpha->value, 0, 255 );

	const float s = gHUD.m_flScale;
	const float c = m_flHalf * s; // the widget sits in the top left corner, like the radar

	gEngfuncs.pTriAPI->RenderMode( kRenderTransTexture );
	gEngfuncs.pTriAPI->CullFace( TRI_NONE );
	gEngfuncs.pTriAPI->Brightness( 1 );

	if( bg[3] )
	{
		gRenderAPI.GL_Bind( 0, gHUD.m_WhiteTex );
		gEngfuncs.pTriAPI->Color4ub( bg[0], bg[1], bg[2], bg[3] );
		DrawMinimapShape( c, c, false );
	}

	if( alpha )
	{
		gRenderAPI.GL_Bind( 0, m_iMapTex );
		gEngfuncs.pTriAPI->Color4ub( tint[0], tint[1], tint[2], alpha );
		DrawMinimapShape( c, c, true );
	}

	if( border[3] )
	{
		gRenderAPI.GL_Bind( 0, gHUD.m_WhiteTex );
		gEngfuncs.pTriAPI->Color4ub( border[0], border[1], border[2], border[3] );
		DrawMinimapBorder( c, c, s > 1.0f ? s : 1.0f );
	}
}


/*
=====================================================================
Minimap icons
Pictures from resource/hud/radar/ instead of the dots:
  player.tga          local player (center, points where you look)
  iplayerblue.tga     CT teammate   } the line inside points where
  iplayerred.tga      T teammate    } the teammate is looking
  iplayervip.tga      VIP
  iplayerc4.tga       teammate carrying the bomb
  iplayerdeadblue.tga / iplayerdeadred.tga   teammate who just died
  ibackpack.tga       dropped bomb,  ic4.tga  planted bomb
  ihostage.tga        hostage (ihostagedead.tga when killed)
  ibombsite_a.tga / ibombsite_b.tga          bomb sites
Any missing picture falls back to the classic dot.
=====================================================================
*/

void CHudRadar::LoadRadarIcons()
{
	if( m_bIconsLoaded )
		return;
	m_bIconsLoaded = true;

	static const char *names[ICON_COUNT] =
	{
		"player", "iplayerblue", "iplayerred", "iplayervip", "iplayerc4",
		"iplayerdeadblue", "iplayerdeadred", "ibackpack", "ic4",
		"ihostage", "ihostagedead", "ibombsite_a", "ibombsite_b"
	};

	for( int i = 0; i < ICON_COUNT; i++ )
	{
		char path[128];
		snprintf( path, sizeof( path ), "resource/hud/radar/%s.tga", names[i] );
		m_iIcon[i] = gRenderAPI.GL_LoadTexture( path, NULL, 0, TF_NOMIPMAP | TF_CLAMP );
	}

	// red skull missing: use the blue one (and the other way round)
	if( !m_iIcon[ICON_DEADRED] ) m_iIcon[ICON_DEADRED] = m_iIcon[ICON_DEADBLUE];
	if( !m_iIcon[ICON_DEADBLUE] ) m_iIcon[ICON_DEADBLUE] = m_iIcon[ICON_DEADRED];
}

bool CHudRadar::UseIcons()
{
	if( !bUseRenderAPI || !cl_minimap_icons || cl_minimap_icons->value == 0.0f )
		return false;
	LoadRadarIcons();
	return true;
}

// where to draw player i: the entity itself when it is in this frame's update
// (moves exactly like the player), otherwise the Radar message position moved smoothly
Vector CHudRadar::PlayerPos( int i, bool &visible )
{
	visible = false;

	cl_entity_t *ent = gEngfuncs.GetEntityByIndex( i );
	cl_entity_t *me = gEngfuncs.GetLocalPlayer();

	if( ent && me && ent != me && ent->player && ent->curstate.messagenum == me->curstate.messagenum
		&& ent->curstate.solid != SOLID_NOT )
	{
		visible = true;
		m_flYaw[i] = ent->angles[1]; // yaw
		return ent->origin;
	}

	if( i > 0 && i <= MAX_PLAYERS && m_flRadarLast[i] > 0.0f )
	{
		float t = m_flRadarDur[i] > 0.0f ? ( gHUD.m_flTime - m_flRadarT0[i] ) / m_flRadarDur[i] : 1.0f;
		if( t < 0.0f ) t = 0.0f;
		if( t > 1.0f ) t = 1.0f;
		return m_vecRadarFrom[i] + ( m_vecRadarTo[i] - m_vecRadarFrom[i] ) * t;
	}

	return g_PlayerExtraInfo[i].origin;
}

// world yaw -> angle on the minimap (0 = pointing right, clockwise, radians)
float CHudRadar::ScreenAngle( float worldYaw )
{
	const float a = DEG2RAD( worldYaw );
	const float fx = cosf( a ), fy = sinf( a );
	const float sx = fx * m_flRight[0] + fy * m_flRight[1];
	const float sy = -( fx * m_flFwd[0] + fy * m_flFwd[1] );
	return atan2f( sy, sx );
}

// pos: from ProjectPos (HUD units from the center); size in HUD units
void CHudRadar::DrawIcon( int tex, const Vector &pos, float size, float angle, int a )
{
	const float s = gHUD.m_flScale;
	const float cx = ( m_flHalf + pos.x ) * s;
	const float cy = ( m_flHalf + pos.y ) * s;
	const float h = size * 0.5f * s;
	const float ca = cosf( angle ), sa = sinf( angle );

	static const float corner[4][4] = // x, y, u, v
	{
		{ -1, -1, 0, 0 }, { 1, -1, 1, 0 }, { 1, 1, 1, 1 }, { -1, 1, 0, 1 }
	};

	gRenderAPI.GL_Bind( 0, tex );
	gEngfuncs.pTriAPI->Color4ub( 255, 255, 255, a );
	gEngfuncs.pTriAPI->Begin( TRI_QUADS );
	for( int i = 0; i < 4; i++ )
	{
		const float x = corner[i][0] * h, y = corner[i][1] * h;
		gEngfuncs.pTriAPI->TexCoord2f( corner[i][2], corner[i][3] );
		gEngfuncs.pTriAPI->Vertex3f( cx + x * ca - y * sa, cy + x * sa + y * ca, 0 );
	}
	gEngfuncs.pTriAPI->End();
}

// reads the bomb sites (func_bomb_target / info_bomb_target) from the map file
void CHudRadar::LoadBombsites( const char *level )
{
	strncpy( m_szSitesLoaded, level, sizeof( m_szSitesLoaded ) - 1 );
	m_szSitesLoaded[sizeof( m_szSitesLoaded ) - 1] = 0;
	m_iNumSites = 0;

	int len = 0;
	byte *data = (byte *)gEngfuncs.COM_LoadFile( level, 5, &len );
	if( !data )
		return;

	const int HEADER_LUMPS = 15, LUMP_ENTITIES = 0, LUMP_MODELS = 14, MODEL_SIZE = 64;
	if( len >= 4 + HEADER_LUMPS * 8 )
	{
		const int *hdr = (const int *)data;
		const int entOfs = hdr[1 + LUMP_ENTITIES * 2], entLen = hdr[2 + LUMP_ENTITIES * 2];
		const int modOfs = hdr[1 + LUMP_MODELS * 2], modLen = hdr[2 + LUMP_MODELS * 2];

		if( entOfs > 0 && entLen > 0 && entOfs + entLen <= len )
		{
			char *ents = (char *)malloc( entLen + 1 );
			memcpy( ents, data + entOfs, entLen );
			ents[entLen] = 0;

			char *p = ents, token[1024];
			char classname[64], model[16], origin[64];
			while(( p = gEngfuncs.COM_ParseFile( p, token )) != NULL && m_iNumSites < 4 )
			{
				if( strcmp( token, "{" ))
					continue;

				classname[0] = model[0] = origin[0] = 0;
				while(( p = gEngfuncs.COM_ParseFile( p, token )) != NULL && strcmp( token, "}" ))
				{
					char key[64];
					strncpy( key, token, sizeof( key ) - 1 ); key[sizeof( key ) - 1] = 0;
					if(( p = gEngfuncs.COM_ParseFile( p, token )) == NULL )
						break;
					if( !strcmp( key, "classname" )) { strncpy( classname, token, sizeof( classname ) - 1 ); classname[sizeof( classname ) - 1] = 0; }
					else if( !strcmp( key, "model" )) { strncpy( model, token, sizeof( model ) - 1 ); model[sizeof( model ) - 1] = 0; }
					else if( !strcmp( key, "origin" )) { strncpy( origin, token, sizeof( origin ) - 1 ); origin[sizeof( origin ) - 1] = 0; }
				}
				if( !p )
					break;

				Vector pos( 0, 0, 0 );
				bool ok = false;
				if( origin[0] )
					sscanf( origin, "%f %f %f", &pos.x, &pos.y, &pos.z );

				if( !strcmp( classname, "func_bomb_target" ) && model[0] == '*' )
				{
					int m = atoi( model + 1 );
					if( m > 0 && modOfs > 0 && ( m + 1 ) * MODEL_SIZE <= modLen && modOfs + modLen <= len )
					{
						const float *f = (const float *)( data + modOfs + m * MODEL_SIZE );
						pos.x += ( f[0] + f[3] ) * 0.5f;
						pos.y += ( f[1] + f[4] ) * 0.5f;
						pos.z += ( f[2] + f[5] ) * 0.5f;
						ok = true;
					}
				}
				else if( !strcmp( classname, "info_bomb_target" ))
					ok = true;

				if( ok )
					m_vecSite[m_iNumSites++] = pos;
			}
			free( ents );
		}
	}

	gEngfuncs.COM_FreeFile( data );
}

void CHudRadar::DrawMinimapIcons( float flTime )
{
	const int me = gHUD.m_Scoreboard.m_iPlayerNum;
	const int myTeam = g_PlayerExtraInfo[me].teamnumber;
	float size = cl_minimap_iconsize ? cl_minimap_iconsize->value : 12.0f;
	if( size < 4.0f ) size = 4.0f;
	if( size > 48.0f ) size = 48.0f;

	gEngfuncs.pTriAPI->RenderMode( kRenderTransTexture );
	gEngfuncs.pTriAPI->CullFace( TRI_NONE );
	gEngfuncs.pTriAPI->Brightness( 1 );

	// bomb sites (first one in the map is A, the second B)
	if( cl_minimap_bombsites && cl_minimap_bombsites->value != 0.0f )
	{
		const char *level = gEngfuncs.pfnGetLevelName();
		if( level && level[0] && strcmp( level, m_szSitesLoaded ))
			LoadBombsites( level );

		for( int i = 0; i < m_iNumSites && i < 2; i++ )
		{
			int tex = m_iIcon[i == 0 ? ICON_SITE_A : ICON_SITE_B];
			if( tex )
				DrawIcon( tex, ProjectPos( m_vecSite[i] ), size * 1.2f, 0.0f, 220 );
		}
	}

	// bomb (terrorists) / hostages (CTs)
	if( myTeam == TEAM_TERRORIST )
	{
		if( !g_PlayerExtraInfo[33].dead && g_PlayerExtraInfo[33].radarflashes
			&& FlashTime( flTime, &g_PlayerExtraInfo[33] ))
		{
			const bool planted = g_PlayerExtraInfo[33].playerclass != 0;
			Vector pos = ProjectPos( g_PlayerExtraInfo[33].origin );
			int tex = m_iIcon[planted ? ICON_C4 : ICON_BACKPACK];
			if( tex )
				DrawIcon( tex, pos, size, 0.0f, 255 );
			else
			{
				gEngfuncs.pTriAPI->RenderMode( kRenderTransAdd );
				if( planted ) DrawCross( pos.x, pos.y, 255, 0, 0, 255 );
				else DrawZAxis( pos, 255, 0, 0, 255 );
				gEngfuncs.pTriAPI->RenderMode( kRenderTransTexture );
			}
		}
	}
	else if( myTeam == TEAM_CT )
	{
		for( int i = 1; i <= MAX_HOSTAGES; i++ )
		{
			if( !HostageFlashTime( flTime, g_HostageInfo + i ))
				continue;
			Vector pos = ProjectPos( g_HostageInfo[i].origin );
			int tex = m_iIcon[g_HostageInfo[i].dead && m_iIcon[ICON_HOSTAGEDEAD] ? ICON_HOSTAGEDEAD : ICON_HOSTAGE];
			if( tex )
				DrawIcon( tex, pos, size, 0.0f, g_HostageInfo[i].dead ? 150 : 255 );
			else
			{
				gEngfuncs.pTriAPI->RenderMode( kRenderTransAdd );
				DrawZAxis( pos, g_HostageInfo[i].dead ? 255 : 4, g_HostageInfo[i].dead ? 0 : 25, g_HostageInfo[i].dead ? 0 : 110, 255 );
				gEngfuncs.pTriAPI->RenderMode( kRenderTransTexture );
			}
		}
	}

	// teammates
	for( int i = 1; i < 33; i++ )
	{
		if( i == me || g_PlayerExtraInfo[i].teamnumber != myTeam || CL_IsFreeForAll( )) // [gamemodes] solo: hidden
		{
			m_bWasDead[i] = false;
			continue;
		}

		const bool dead = g_PlayerExtraInfo[i].dead;
		if( dead && !m_bWasDead[i] )
			m_flDeadTime[i] = flTime;
		m_bWasDead[i] = dead;

		const bool ct = g_PlayerExtraInfo[i].teamnumber == TEAM_CT;

		if( dead )
		{
			// skull where the teammate died, for 5 seconds
			int tex = m_iIcon[ct ? ICON_DEADBLUE : ICON_DEADRED];
			float age = flTime - m_flDeadTime[i];
			if( tex && age >= 0.0f && age < 5.0f )
			{
				bool vis;
				int a = age > 4.0f ? (int)( 255 * ( 5.0f - age )) : 255;
				DrawIcon( tex, ProjectPos( PlayerPos( i, vis )), size, 0.0f, a );
			}
			continue;
		}

		if( !FlashTime( flTime, &g_PlayerExtraInfo[i] ))
			continue;

		bool visible;
		Vector pos = ProjectPos( PlayerPos( i, visible ));

		int icon = ct ? ICON_BLUE : ICON_RED;
		if( g_PlayerExtraInfo[i].vip && m_iIcon[ICON_VIP] ) icon = ICON_VIP;
		else if( g_PlayerExtraInfo[i].has_c4 && m_iIcon[ICON_PLAYERC4] ) icon = ICON_PLAYERC4;

		if( m_iIcon[icon] )
		{
			// the line inside the circle points to the right in the picture
			DrawIcon( m_iIcon[icon], pos, size, ScreenAngle( m_flYaw[i] ), 255 );

			// small mark above / below for big height differences
			if( pos.z <= -128.0f || pos.z >= 128.0f )
			{
				gRenderAPI.GL_Bind( 0, gHUD.m_WhiteTex );
				gEngfuncs.pTriAPI->Color4ub( 255, 255, 255, 220 );
				const float s = gHUD.m_flScale;
				const float x = ( m_flHalf + pos.x ) * s, y0 = ( m_flHalf + pos.y - size * 0.5f - 3.0f ) * s;
				const float y1 = ( m_flHalf + pos.y + size * 0.5f + 3.0f ) * s, w = 1.5f * s;
				if( pos.z <= -128.0f ) // higher than you: mark on top
					DrawUtils::Draw2DQuad( x - w * 2, y0 - w, x + w * 2, y0 + w );
				else
					DrawUtils::Draw2DQuad( x - w * 2, y1 - w, x + w * 2, y1 + w );
			}
		}
		else
		{
			int r, g, b;
			DrawUtils::UnpackRGB( r, g, b, ( g_PlayerExtraInfo[i].has_c4 || g_PlayerExtraInfo[i].vip ) ? RGB_REDISH : RGB_WHITE );
			gEngfuncs.pTriAPI->RenderMode( kRenderTransAdd );
			DrawZAxis( pos, r, g, b, 255 );
			gEngfuncs.pTriAPI->RenderMode( kRenderTransTexture );
		}
	}

	// you, in the center, pointing up (the map turns with your view)
	if( m_iIcon[ICON_PLAYER] )
		DrawIcon( m_iIcon[ICON_PLAYER], Vector( 0, 0, 0 ), size, 0.0f, 255 );
}
