//========= Copyright ? 1996-2002, Valve LLC, All rights reserved. ============
//
// Purpose:
//
// $NoKeywords: $
//=============================================================================

// Triangle rendering, if any
#include "hud.h"
#include "cl_util.h"

// Triangle rendering apis are in gEngfuncs.pTriAPI
#include "const.h"
#include "entity_state.h"
#include "cl_entity.h"
#include "triangleapi.h"
#include "particleman.h"
#include "environment.h"
#include "GameStudioModelRenderer.h"
#include "ragdoll.h"
#include "hl2flashlight.h"
#include "tracer.h" // [tracer]

extern int g_iWaterLevel;
void Portal_DrawScreen(void); // PORTAL (portal_skill.cpp): screen effects of the teleport gate skill
bool Portal2_InPass(void);     // PORTAL2 (portal2.cpp): wall portals
void Portal2_EndPass(void);
void Portal2_DrawGates(void);
void Studio_DrawBlocks( bool blend ); // [cs16-studio] studio_build.cpp: blocks of the map builder

FogParameters g_FogParameters;

void RenderFog()
{
	FogParameters fog;

	fog = g_FogParameters;

	if( cl_fog_density )
		fog.density = cl_fog_density->value;

	if( cl_fog_r )
		fog.color[0] = cl_fog_r->value;

	if( cl_fog_g )
		fog.color[1] = cl_fog_g->value;

	if( cl_fog_b )
		fog.color[2] = cl_fog_b->value;
	
	// [cs16-studio] FogParams also changes the density of the engine's own fog below the water
	// surface. Without a fog of the level leave it alone, or water never has fog.
	static bool s_bFogOn = false;
	const bool bFog = fog.density > 0.0f && g_iWaterLevel <= 1;
	if ( bFog )
		gEngfuncs.pTriAPI->FogParams( fog.density, fog.affectsSkyBox );
	if ( bFog || s_bFogOn )
		gEngfuncs.pTriAPI->Fog( fog.color, 100.0f, 2000.0f, bFog );
	s_bFogOn = bFog;
}

/*
=================
HUD_DrawNormalTriangles

Non-transparent triangles-- add them here
=================
*/
void DLLEXPORT HUD_DrawNormalTriangles( void )
{
	if ( Portal2_InPass() )
	{
		// PORTAL2: view seen through a gate, only the world + gates
		Portal2_DrawGates();
		return;
	}

	gHUD.m_Spectator.DrawOverview();

	g_StudioRenderer.StudioDrawLocalBody();
	Ragdoll_FrameEnd();

	Portal2_DrawGates(); // PORTAL2

	Studio_DrawBlocks( false ); // [cs16-studio]
}

void ZClassHud_DrawBoard( void ); // [zclass] zclass_hud.cpp

/*
=================
HUD_DrawTransparentTriangles

Render any triangles with transparent rendermode needs here
=================
*/
void DLLEXPORT HUD_DrawTransparentTriangles( void )
{
	if ( Portal2_InPass() )
	{
		// PORTAL2: copy this pass into the gate texture
		RenderFog();
		Portal2_EndPass();
		return;
	}

	RenderFog();

	if ( g_pParticleMan )
	{
		g_pParticleMan->Update();
		g_Environment.Update();
	}

	HL2Flashlight_DrawTransparent();
	Tracer_Draw(); // [tracer] tracer.cpp

	Studio_DrawBlocks( true ); // [cs16-studio]

	Portal_DrawScreen(); // PORTAL

	ZClassHud_DrawBoard(); // [zclass] after everything else
}
