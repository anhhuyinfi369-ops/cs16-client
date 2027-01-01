/***
*
*	Copyright (c) 1996-2002, Valve LLC. All rights reserved.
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
// hud_redraw.cpp
//
#include <math.h>
#include "hud.h"
#include "cl_util.h"
#include "triangleapi.h"

#include <string.h>

#include "draw_util.h"
#include "mapdetail.h" // [mapdetail]

#define MAX_LOGO_FRAMES 56

int grgLogoFrame[MAX_LOGO_FRAMES] = 
{
	1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 13, 13, 13, 13, 13, 12, 11, 10, 9, 8, 14, 15,
	16, 17, 18, 19, 20, 20, 20, 20, 20, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 
	29, 29, 29, 29, 29, 28, 27, 26, 25, 24, 30, 31 
};


extern int g_iVisibleMouse;

float HUD_GetFOV( void );

// Think
void BuyInfo_Update( void ); // [buyteams] hud.cpp

void CHud::Think(void)
{
	BuyInfo_Update();

	int newfov;

	extern int g_weaponselect_frames;
	if( g_weaponselect_frames )
		g_weaponselect_frames--;

	for( HUDLIST *pList = m_pHudList; pList; pList = pList->pNext )
	{
		if( pList->p->m_iFlags & HUD_THINK )
			pList->p->Think();
	}

	newfov = HUD_GetFOV();
	m_iFOV = newfov ? newfov : default_fov->value;

	// the clients fov is actually set in the client data update section of the hud

	// Set a new sensitivity
	if ( m_iFOV == default_fov->value )
	{  
		// reset to saved sensitivity
		m_flMouseSensitivity = 0;
	}
	else
	{  
		// set a new sensitivity that is proportional to the change from the FOV default
		m_flMouseSensitivity = sensitivity->value * ((float)newfov / (float)default_fov->value) * zoom_sens_ratio->value;
	}

	// think about default fov
	if ( m_iFOV == 0 )
	{  // only let players adjust up in fov,  and only if they are not overriden by something else
		m_iFOV = max( default_fov->value, 90 );
	}

}

// Redraw
// step through the local data,  placing the appropriate graphics & text as appropriate
// returns 1 if they've changed, 0 otherwise
void CL_UpdateMenuTeamInfo( void ); // [nametags]
void NameTags_Draw( void );        // [nametags]
void AimAssist_Draw( void );       // [aimassist] vong hut (aim_assist.cpp)
void IronSight_Draw( void );       // [ironsight] bang chinh ngam (iron_sight.cpp)
void RespawnHud_Draw( float flTime ); // [respawn] thanh dem hoi sinh (respawn_hud.cpp)
void ZHeroHud_Draw( float flTime );   // [zhero] thanh LV + ATK cua plugin Zombie Hero (zhero_hud.cpp)
void ZClassHud_Draw( float flTime );  // [zclass] bang chon class zombie (zclass_hud.cpp)
bool ZClassHud_IsOpen( void );        // [zclass]
void ZClassHud_Close( void );         // [zclass]
void ZDmgHud_Draw( float flTime );    // [zdmg] so sat thuong bat ra tu zombie (zdmg_hud.cpp)

bool Studio_Active( void );        // [cs16-studio] map builder (studio_build.cpp)

int CHud :: Redraw( float flTime, int intermission )
{
	m_fOldTime = m_flTime;	// save time of previous redraw
	m_flTime = flTime;
	m_flTimeDelta = (double)m_flTime - m_fOldTime;
	static int m_flShotTime = 0;

	CL_UpdateMenuFollowIndex(); // class menu: the rifle of the preview model needs it (female_chars.cpp)
	CL_UpdateMenuTeamInfo(); // [nametags] team / buy menus: members, score, money (nametags.cpp)

	// Clock was reset, reset delta
	if ( m_flTimeDelta < 0 )
		m_flTimeDelta = 0;

	if (m_flShotTime && m_flShotTime < flTime)
	{
		gEngfuncs.pfnClientCmd("snapshot\n");
		m_flShotTime = 0;
	}

	m_iIntermission = intermission;

	if( Studio_Active( ))
		return 1; // [cs16-studio] no HUD, the map builder draws its own buttons

	Aspect_DrawBars(); // [mapdetail] black bars of 4:3, 16:9

	UpdateDefaultHUDColor();

	// [zclass] only the class panel while it is open, nothing over the picture of the zombie
	if( ZClassHud_IsOpen( ))
	{
		if( m_pCvarDraw->value && !intermission && !(m_iHideHUDDisplay & HIDEHUD_ALL) )
		{
			ZClassHud_Draw( flTime );
			return 1;
		}
		ZClassHud_Close();
	}

	// [nametags] names above the players, under the HUD (nametags.cpp)
	if( m_pCvarDraw->value && !intermission && !(m_iHideHUDDisplay & HIDEHUD_ALL) )
	{
		NameTags_Draw();
		AimAssist_Draw(); // [aimassist]
		ZDmgHud_Draw( flTime ); // [zdmg]
	}

	if ( m_pCvarDraw->value && (intermission || !(m_iHideHUDDisplay & HIDEHUD_ALL) ) )
	{
		for( HUDLIST *pList = m_pHudList; pList; pList = pList->pNext )
		{
			if( pList->p->m_iFlags & HUD_DRAW )
			{
				if( intermission && !(pList->p->m_iFlags & HUD_INTERMISSION) )
					continue; // skip no-intermission during intermission

				pList->p->Draw( flTime );
			}
		}
	}
	else if( m_pCvarDraw->value )
	{
		// the server has hidden the whole HUD (HideWeapon with HIDEHUD_ALL): the table of the players is still
		// shown with Tab, as the VGUI2 table of the Steam version (it is not a part of the HUD there)
		m_Scoreboard.Draw( flTime );
	}

	// [ironsight] cham do + thong so khi ads_tune
	if( !intermission )
		IronSight_Draw();

	// [respawn] RESPAWN + thanh dem thoi gian hoi sinh khi chet (respawn_hud.cpp)
	if( m_pCvarDraw->value && !intermission )
		RespawnHud_Draw( flTime );

	// [zhero] thanh cap do + thanh suc tan cong (zhero_hud.cpp)
	if( m_pCvarDraw->value && !intermission && !(m_iHideHUDDisplay & HIDEHUD_ALL) )
		ZHeroHud_Draw( flTime );

	// [zclass] nut + bang chon class zombie (zclass_hud.cpp)
	if( m_pCvarDraw->value && !intermission && !(m_iHideHUDDisplay & HIDEHUD_ALL) )
		ZClassHud_Draw( flTime );

	// are we in demo mode? do we need to draw the logo in the top corner?
	if (m_iLogo)
	{
		int x, y, i;

		if (m_hsprLogo == 0)
			m_hsprLogo = LoadSprite("sprites/%d_logo.spr");

		SPR_Set(m_hsprLogo, 250, 250, 250 );
		
		x = SPR_Width(m_hsprLogo, 0);
		x = ScreenWidth - x;
		y = SPR_Height(m_hsprLogo, 0)/2;

		// Draw the logo at 20 fps
		int iFrame = (int)(flTime * 20) % MAX_LOGO_FRAMES;
		i = grgLogoFrame[iFrame] - 1;

		SPR_DrawAdditive(i, x, y, NULL);
	}

	// update codepage parameters
	if( !stricmp( con_charset->string, "cp1251" ))
	{
		g_codepage = 1251;
	}
	else if( !stricmp( con_charset->string, "cp1252" ))
	{
		g_codepage = 1252;
	}
	else
	{
		g_codepage = 0;
	}

	g_accept_utf8 = !stricmp( cl_charset->string, "utf-8" );

	return 1;
}

void CHud::UpdateDefaultHUDColor()
{
	int r, g, b;

	if (sscanf(m_pCvarColor->string, "%d %d %d", &r, &g, &b) == 3) {
		r = max(r, 0);
		g = max(g, 0);
		b = max(b, 0);

		r = min(r, 255);
		g = min(g, 255);
		b = min(b, 255);

		m_iDefaultHUDColor = (r << 16) | (g << 8) | b;
	} else {
		m_iDefaultHUDColor = RGB_YELLOWISH;
	}
}
