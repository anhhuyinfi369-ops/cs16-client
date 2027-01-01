/*
studio_build.cpp -- [cs16-studio] map builder, client side

The builder is in the menu library (mainui_patch/menus/PCStudioBuild.cpp). Here the client
 - passes fingers and keys to it instead of the game buttons,
 - puts the camera where it says,
 - draws the blocks with the triangle API.
While the builder runs, the HUD, the team menu and the touch buttons of the game are hidden.
With a menu library that has no builder nothing changes.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "hud.h"
#include "cl_util.h"
#include "ref_params.h"
#include "triangleapi.h"
#include "render_api.h"
#include "mobility_int.h"
#include "const.h"
#include "cl_dll/IStudioBuild.h"
#include <math.h>
#include <stdio.h>
#include <vector>

#ifndef APIENTRY
#ifdef _WIN32
#define APIENTRY __stdcall
#else
#define APIENTRY
#endif
#endif

static IStudioBuild *s_pBuild;
static bool s_bActive;
static int s_tex[256];            // engine textures
static vec3_t s_org, s_fwd, s_right, s_up;
static float s_tanX, s_tanY;      // half of the view

static IStudioBuild *Studio_Interface( void )
{
	static bool tried;
	if( !tried )
	{
		tried = true;
		if( g_iMobileAPIVersion && gMobileAPI.pfnGetNativeObject )
		{
			CreateInterfaceFn factory = reinterpret_cast<CreateInterfaceFn>( gMobileAPI.pfnGetNativeObject( "MenuFactory" ));
			if( factory )
				s_pBuild = static_cast<IStudioBuild *>( factory( STUDIOBUILD_INTERFACE_VERSION, NULL ));
		}
	}
	return s_pBuild;
}

bool Studio_Active( void )
{
	if( s_bActive )
		return true;
	// the team menu comes before the first picture of the level
	IStudioBuild *b = Studio_Interface();
	const char *level = gEngfuncs.pfnGetLevelName();
	return b && level && level[0] && b->Running( level );
}

static void Studio_Check( void )
{
	IStudioBuild *b = Studio_Interface();
	const bool on = b && b->Running( gEngfuncs.pfnGetLevelName( ));
	if( on != s_bActive )
	{
		s_bActive = on;
		if( on )
			memset( s_tex, 0, sizeof( s_tex ));
	}

	// only the buttons of the builder; again from time to time, a touch config can switch it off
	static bool clientOnly;
	static float next;
	const float now = gEngfuncs.GetClientTime();
	if( gMobileAPI.pfnTouchSetClientOnly && ( on != clientOnly || ( on && ( now > next || now < next - 2.0f ))))
	{
		gMobileAPI.pfnTouchSetClientOnly( on );
		clientOnly = on;
		next = now + 1.0f;
	}
}

// from V_CalcRefdef (portal2.cpp), once per frame
bool Studio_View( struct ref_params_s *pp )
{
	Studio_Check();
	if( !s_bActive )
		return false;

	float org[3], ang[3];
	s_pBuild->Camera( org, ang );
	for( int i = 0; i < 3; i++ )
	{
		pp->vieworg[i] = org[i];
		pp->viewangles[i] = ang[i];
		pp->crosshairangle[i] = 0;
		pp->punchangle[i] = 0;
	}
	VectorCopy( pp->vieworg, s_org );
	gEngfuncs.pfnAngleVectors( pp->viewangles, s_fwd, s_right, s_up );

	// a bit more than the view, the real field of view depends on the shape of the screen
	const float w = pp->viewport[2] > 0 ? (float)pp->viewport[2] : 1.0f, h = pp->viewport[3] > 0 ? (float)pp->viewport[3] : 1.0f;
	const float fov = gHUD.m_iFOV > 0 ? (float)gHUD.m_iFOV : 90.0f;
	s_tanX = tanf( fov * 0.5f * 3.14159265f / 180.0f );
	if( w / h > 4.0f / 3.0f )
		s_tanX *= ( w / h ) / ( 4.0f / 3.0f ); // wide screens see more at the sides
	s_tanX *= 1.1f;
	s_tanY = s_tanX * h / w * 1.1f;
	if( s_tanY < 0.85f ) s_tanY = 0.85f;

	cl_entity_t *view = gEngfuncs.GetViewModel();
	if( view )
		view->model = NULL;
	return true;
}

static bool Studio_BoxVisible( const float mins[3], const float maxs[3] )
{
	// all corners outside of the same side of the view = not seen
	int out[5] = { 0, 0, 0, 0, 0 };
	for( int i = 0; i < 8; i++ )
	{
		vec3_t d;
		d[0] = (( i & 1 ) ? maxs[0] : mins[0] ) - s_org[0];
		d[1] = (( i & 2 ) ? maxs[1] : mins[1] ) - s_org[1];
		d[2] = (( i & 4 ) ? maxs[2] : mins[2] ) - s_org[2];
		const float f = DotProduct( d, s_fwd ), r = DotProduct( d, s_right ), u = DotProduct( d, s_up );
		out[0] += f < 0;
		out[1] += r > f * s_tanX;
		out[2] += -r > f * s_tanX;
		out[3] += u > f * s_tanY;
		out[4] += -u > f * s_tanY;
	}
	for( int i = 0; i < 5; i++ )
		if( out[i] == 8 ) return false;
	return true;
}

static int Studio_Texture( int index )
{
	if( index < 0 )
		return gHUD.m_WhiteTex;
	if( index >= (int)( sizeof( s_tex ) / sizeof( s_tex[0] )) || index >= s_pBuild->NumTextures( ))
		return 0;
	if( !s_tex[index] )
	{
		char name[32];
		snprintf( name, sizeof( name ), "*studio%d_%d", s_pBuild->TextureVersion(), index );
		s_tex[index] = gRenderAPI.GL_FindTexture( name );
		if( !s_tex[index] )
		{
			int w, h;
			const unsigned char *px = s_pBuild->GetTexture( index, &w, &h );
			// a copy: the engine makes the smaller sizes of the texture inside this buffer
			std::vector<unsigned char> copy( px, px + w * h * 4 );
			s_tex[index] = gRenderAPI.GL_CreateTexture( name, w, h, copy.data(), (texFlags_t)TF_HAS_ALPHA );
		}
	}
	return s_tex[index];
}

typedef void ( APIENTRY *pfnGlEnable_t )( unsigned int );
typedef void ( APIENTRY *pfnGlAlphaFunc_t )( unsigned int, float );

// pictures with holes: drawn like solid ones, but the empty points are left out. false = this
// renderer cannot do it, then they are blended
static bool Studio_AlphaTest( bool on )
{
	static pfnGlEnable_t enable, disable;
	static pfnGlAlphaFunc_t func;
	static bool tried;
	if( !tried )
	{
		tried = true;
		if( gRenderAPI.GL_GetProcAddress )
		{
			enable = (pfnGlEnable_t)gRenderAPI.GL_GetProcAddress( "glEnable" );
			disable = (pfnGlEnable_t)gRenderAPI.GL_GetProcAddress( "glDisable" );
			func = (pfnGlAlphaFunc_t)gRenderAPI.GL_GetProcAddress( "glAlphaFunc" );
		}
	}
	if( !enable || !disable || !func )
		return false;
	const unsigned int ALPHA_TEST = 0x0BC0, GREATER = 0x0204;
	if( on ) { enable( ALPHA_TEST ); func( GREATER, 0.5f ); }
	else { disable( ALPHA_TEST ); func( GREATER, 0.0f ); }
	return true;
}

static void Studio_DrawQuads( const studioBatch_t &b, float scale, float du, float dv, float alpha )
{
	triangleapi_t *tri = gEngfuncs.pTriAPI;
	tri->Begin( TRI_QUADS );
	int quads = 0;
	for( int v = 0; v + 3 < b.numVerts; v += 4 )
	{
		const studioVert_t *q = b.verts + v;
		if( q->side < 6 && b.kind < STUDIO_WATER )
		{
			// sides that look away from the camera
			const int a = q->side >> 1;
			const float d = s_org[a] - q->pos[a];
			if(( q->side & 1 ) ? d >= 0 : d <= 0 )
				continue;
		}
		if( ++quads > 512 )
		{
			// the GLES1 renderer has a small buffer and checks it only between two blocks
			tri->End();
			tri->Begin( TRI_QUADS );
			quads = 1;
		}
		for( int k = 0; k < 4; k++, q++ )
		{
			tri->Color4ub( q->color[0], q->color[1], q->color[2], (unsigned char)( q->color[3] * alpha ));
			tri->TexCoord2f( q->uv[0] * scale + du, q->uv[1] * scale + dv );
			tri->Vertex3f( q->pos[0], q->pos[1], q->pos[2] );
		}
	}
	tri->End();
}

void Studio_DrawBlocks( bool blend )
{
	if( !s_bActive )
		return;
	static const studioBatch_t *list;
	static int count;
	if( !blend ) // the first of the two calls of a frame
		count = s_pBuild->Batches( &list );

	triangleapi_t *tri = gEngfuncs.pTriAPI;
	const float now = fmodf( gEngfuncs.GetClientTime(), 400.0f );
	int mode = -1; // kind of the last batch: solid, cut, see-through
	bool test = false;
	for( int i = 0; i < count; i++ )
	{
		const studioBatch_t &b = list[i];
		if(( b.kind != STUDIO_SOLID ) != blend || !Studio_BoxVisible( b.mins, b.maxs ))
			continue;
		const int want = b.kind < STUDIO_BLEND ? b.kind : (int)STUDIO_BLEND;
		if( want != mode )
		{
			if( test ) Studio_AlphaTest( false );
			test = want == STUDIO_CUT && Studio_AlphaTest( true );
			tri->RenderMode( want == STUDIO_SOLID || test ? kRenderNormal : kRenderTransAlpha );
			tri->CullFace( TRI_NONE );
			mode = want;
		}
		gRenderAPI.GL_Bind( 0, Studio_Texture( b.texture ));
		if( b.kind == STUDIO_WATER )
		{
			Studio_DrawQuads( b, 1.0f, 0.04f * now + 0.03f * sinf( now * 0.9f ), 0.025f * now, 1.0f );
			Studio_DrawQuads( b, 0.6f, -0.03f * now, 0.03f * now + 0.04f * sinf( now * 0.7f ), 0.6f );
		}
		else Studio_DrawQuads( b, 1.0f, 0.0f, b.kind == STUDIO_FALL ? -0.9f * now : 0.0f, 1.0f );
	}
	if( test )
		Studio_AlphaTest( false );
	if( mode >= 0 )
	{
		tri->Color4f( 1, 1, 1, 1 );
		tri->CullFace( TRI_FRONT );
		tri->RenderMode( kRenderNormal );
	}
	if( blend )
		count = 0;
}

bool Studio_Key( int key, int down )
{
	return s_bActive && s_pBuild->Key( key, down != 0 );
}

// Xash3D calls it for every finger while the game has the input; 1 = the engine does nothing with it
bool ZClassHud_Touch( int type, int id, float x, float y, float dx, float dy ); // [zclass] zclass_hud.cpp

extern "C" int DLLEXPORT IN_ClientTouchEvent( int type, int fingerID, float x, float y, float dx, float dy )
{
	if( !s_bActive )
		return ZClassHud_Touch( type, fingerID, x, y, dx, dy ) ? 1 : 0;
	s_pBuild->Touch( type, fingerID, x, y, dx, dy );
	return 1;
}
