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
//  hud_update.cpp
//

#include <math.h>
#include "hud.h"
#include "cl_util.h"
#include <stdlib.h>
#include <memory.h>
#include "iron_sight.h" // [ironsight]

int CL_ButtonBits( int );
void CL_ResetButtonBits( int bits );

extern float v_idlescale;
extern void HUD_SetCmdBits( int bits );

float ZSkill_Fov( float fov ); // [zskill] zskill_hud.cpp

// [quickmenu] tells the quick menu (PCQuickMenu.cpp) what the noclip switch has to show:
// 1 = flying, 0 = walking, -1 = dead or watching
static void QuickMenu_Noclip( void )
{
	static cvar_t *out = NULL;
	if( !out ) out = gEngfuncs.pfnRegisterVariable( "_cl_noclip", "0", 0 );
	cl_entity_t *me = gEngfuncs.GetLocalPlayer();
	if( !out || !me ) return;
	const int now = gHUD.m_Health.m_iHealth <= 0 || g_iUser1 ? -1 : me->curstate.movetype == MOVETYPE_NOCLIP;
	if( now != (int)out->value )
		gEngfuncs.Cvar_SetValue( "_cl_noclip", now );
}

int CHud::UpdateClientData(client_data_t *cdata, float time)
{
	m_vecOrigin = cdata->origin;
	m_vecAngles = cdata->viewangles;

	m_iKeyBits = CL_ButtonBits( 0 );
	m_iWeaponBits = cdata->iWeaponBits;
	QuickMenu_Noclip(); // [quickmenu]

	Think();

	cdata->fov = ZSkill_Fov( m_iFOV ); // [zskill] wider while a zombie sprints
	// [ironsight] phong to + cham chuot + an tam khi ngam
	float adsSens = IronSight_UpdateClientData( cdata );
	if( adsSens != 1.0f )
		m_flMouseSensitivity = ( m_flMouseSensitivity != 0.0f ? m_flMouseSensitivity : sensitivity->value ) * adsSens;
	
	v_idlescale = m_iConcussionEffect;

	CL_ResetButtonBits( m_iKeyBits );

	// return 1 if in anything in the client_data struct has been changed, 0 otherwise
	return 1;
}


