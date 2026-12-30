/*
zskill_hud.cpp -- zombie skills (plugin zp_sub_zombie_skills) + YOU WIN / YOU LOSE

Two boxes beside the health show the skills of the zombie: a tap chooses the one that is used
next, holding a finger on a box opens the class panel to change it, "+" is an empty box.
The round button uses the chosen skill. The skills of every class are chosen in the class
panel (zclass_hud.cpp) and kept in cl_zskill.

From the plugin:
  physinfo "zsk"       usual skills: two digits for the Zombie Lord, then two for every class
  message "ZSkill"     see zp_sub_zombie_skills.sma
To the plugin:
  cl_zskill            userinfo: "1", then the own choice in the same order as "zsk", - = usual one
  zp_skill_use <1|2>, zp_skill_sel <1|2>

Pictures: cstrike/resource/hud/skill_*.png, result_win.png, result_lose.png, result_draw.png (or
.tga, .bmp), any size, white ones are coloured here. A missing file is replaced by zskill_art.h.

Console:
  zskill_use           use the chosen skill (for a key or a touch button)
  zskill_1, zskill_2   choose a box
  zskill_next          the other box
  zskill_reload        read the picture files again
  hud_zskill 1         0 = no boxes, no button
  hud_zskill_x 0.745   middle of the button, fraction of the screen width (zhud_move skill ...)
  hud_zskill_y 0.545   the same for the height
  hud_zskill_scale 1   size of the button
  hud_zskill_alpha 1   1 = solid, 0 = no button
  hud_zskill_box 1     size of the boxes
  hud_zskill_fov 25    wider view while sprinting, degrees
  hud_zskill_vm 150    the claws while invisible, 0-255
  hud_zresult 1        YOU WIN / YOU LOSE at the end of a round, 0 = off
  hud_zresult_y 0.31   its middle, fraction of the screen height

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
#include "parsemsg.h"
#include "triangleapi.h"
#include "pm_shared.h"
#include "zskill_hud.h"
#include "zskill_art.h"

#if !defined( ZSKILL_ART_VERSION ) || ZSKILL_ART_VERSION != 1
#error zskill_art.h is an old copy: take the one that came in the same zip as this file
#endif

#define ZK_PI      3.14159265f
#define ZK_SMOKES  8
#define ZK_PUFFS   44
#define ZK_HOLD    0.55f // seconds a finger stays on a box to open the panel
#define ZK_SHOW    4.5f  // seconds of YOU WIN

bool ZMove_Preview( void );                                // zcoin_hud.cpp
bool ZVital_Corner( float *x, float *y, float *k );        // zscore_hud.cpp
bool ZScoreHud_ZombieMode( void );
void ZClassHud_OpenSkills( int slot );                     // zclass_hud.cpp
bool ZClassHud_IsOpen( void );

extern vec3_t v_origin, v_angles;
extern cvar_t *cl_vm_alpha;

typedef struct { float r, g, b; } zkcolor_t;
static const zkcolor_t s_white = { 1.0f, 0.99f, 0.95f }, s_amber = { 1.0f, 0.69f, 0.19f }, s_green = { 0.42f, 0.95f, 0.36f };
static const zkcolor_t s_red = { 1.0f, 0.24f, 0.18f }, s_gray = { 0.72f, 0.72f, 0.70f }, s_black = { 0.0f, 0.0f, 0.0f };

static const struct { const char *name, *text; } s_skill[ZSKILL_COUNT] =
{
	{ "EMPTY",       "No skill in this box" },
	{ "SPRINT",      "Run 3 times faster, wide view" },
	{ "STEALTH",     "Fade away until nobody sees you" },
	{ "DOUBLE JUMP", "Jump again in the air. Always on" },
	{ "SMOKE",       "Black smoke, humans cannot see" },
	{ "TAIL WHIP",   "A ray knocks the weapon away" },
	{ "SHIELD",      "Blocks 99% of the damage" },
	{ "HEAL",        "Health comes back quickly" },
	{ "DRAG",        "A ray pulls a human to you" },
};

static cvar_t *s_pChoice, *s_pOn, *s_pX, *s_pY, *s_pScale, *s_pAlpha, *s_pBox, *s_pFov, *s_pVm, *s_pResult, *s_pResultY;

// state from the plugin
static struct { int skill; float wait, waitAll, active, activeAll; } s_slot[2];
static float s_flState;   // when it came
static int   s_iSel;
static bool  s_bState;
static float s_flUsed = -10.0f, s_flReady[2];

// what the players do: end of the skill, second player of a ray, place
static struct { float start, end; int target; vec3_t pos; } s_fx[MAX_PLAYERS + 1][ZSKILL_COUNT];
static struct { float start, end, radius; vec3_t pos; } s_smoke[ZK_SMOKES];

static float s_flRun, s_flStealth, s_flLast; // 0-1, own effects
static bool  s_bSpeed, s_bAlpha;

// pictures
static int   s_iTex;
static struct { const char *name; int art, tex; float aspect; } s_file[] =
{
	{ "skill_sprint", ZK_I_SPRINT }, { "skill_stealth", ZK_I_STEALTH }, { "skill_jump", ZK_I_JUMP }, { "skill_smoke", ZK_I_SMOKE },
	{ "skill_whip", ZK_I_WHIP }, { "skill_shield", ZK_I_SHIELD }, { "skill_heal", ZK_I_HEAL }, { "skill_drag", ZK_I_DRAG },
	{ "result_win", ZK_YOUWIN }, { "result_lose", ZK_YOULOSE }, { "result_draw", ZK_DRAWN }, { "skill_smoke_puff", ZK_PUFF },
};
#define ZK_FILES (int)( sizeof( s_file ) / sizeof( s_file[0] ))
static int   s_iBound;

// places of the last frame, for the fingers
static struct { float x, y, w, h; } s_rBox[2], s_rUse;
static bool  s_bBoxes, s_bUse;
static float s_flDrawn = -100.0f;
static int   s_iHeld[10]; // finger -> 1, 2 box, 3 button
static float s_flHeld[10];

// YOU WIN
static int   s_iResult, s_iWinner; // 1 win, 2 lose, 3 draw, 4 only who won; art of the line below
static float s_flResult = -100.0f;
static char  s_cRound;
static bool  s_bZombie, s_bSide;

static float ZK_Clamp( float v, float lo, float hi ) { return v < lo ? lo : v > hi ? hi : v; }

/* ---------------------------------------------------------------- choice */

// class -1 = Zombie Lord
static int ZSkill_Default( int cls, int slot )
{
	const char *def = gEngfuncs.PhysInfo_ValueForKey( "zsk" );
	const int pos = ( cls + 1 ) * 2 + slot;
	if( !def || pos >= (int)strlen( def ) || def[pos] < '0' || def[pos] >= '0' + ZSKILL_COUNT )
		return 0;
	return def[pos] - '0';
}

bool ZSkill_Ready( void )
{
	const char *def = gEngfuncs.PhysInfo_ValueForKey( "zsk" );
	return s_pChoice && def && def[0];
}

int ZSkill_Get( int cls, int slot )
{
	int skill[2];
	for( int i = 0; i < 2; i++ )
	{
		const int pos = ( cls + 1 ) * 2 + i + 1;
		const char *own = s_pChoice->string;
		const bool have = pos < (int)strlen( own ) && own[pos] >= '0' && own[pos] < '0' + ZSKILL_COUNT;
		skill[i] = have ? own[pos] - '0' : ZSkill_Default( cls, i );
	}
	if( skill[0] == skill[1] ) // the same rule as in the plugin
		skill[1] = 0;
	return skill[slot & 1];
}

void ZSkill_Set( int cls, int slot, int skill )
{
	if( cls < -1 || cls > 30 || skill < 0 || skill >= ZSKILL_COUNT )
		return;

	int pair[2] = { ZSkill_Get( cls, 0 ), ZSkill_Get( cls, 1 ) };
	slot &= 1;
	if( skill && pair[1 - slot] == skill ) // it is in the other box: they change places
		pair[1 - slot] = pair[slot];
	pair[slot] = skill;

	char text[68];
	const int pos = ( cls + 1 ) * 2 + 1, len = (int)strlen( s_pChoice->string );
	int n = max( len, pos + 2 );
	n = min( n, (int)sizeof( text ) - 1 );
	for( int i = 0; i < n; i++ )
		text[i] = i < len ? s_pChoice->string[i] : '-';
	text[0] = '1';
	text[pos] = '0' + pair[0];
	text[pos + 1] = '0' + pair[1];
	text[n] = 0;
	gEngfuncs.Cvar_Set( "cl_zskill", text );
}

const char *ZSkill_Name( int skill ) { return s_skill[skill >= 0 && skill < ZSKILL_COUNT ? skill : 0].name; }
const char *ZSkill_Text( int skill ) { return s_skill[skill >= 0 && skill < ZSKILL_COUNT ? skill : 0].text; }

/* ---------------------------------------------------------------- messages, commands */

static int ZSkill_Msg( const char *pszName, int iSize, void *pbuf )
{
	BufferReader reader( pszName, pbuf, iSize );
	const int op = reader.ReadByte();
	const float now = gEngfuncs.GetClientTime();

	if( op == 0 )
	{
		reader.ReadByte(); // the plugin only repeats our own choice
		for( int i = 0; i < 2; i++ )
		{
			const int skill = reader.ReadByte();
			if( skill != s_slot[i].skill )
				s_flReady[i] = -10.0f;
			s_slot[i].skill = skill < ZSKILL_COUNT ? skill : 0;
			s_slot[i].wait = reader.ReadShort() * 0.1f;
			s_slot[i].waitAll = reader.ReadShort() * 0.1f;
			s_slot[i].active = reader.ReadShort() * 0.1f;
			s_slot[i].activeAll = reader.ReadShort() * 0.1f;
		}
		s_flState = now;
		s_bState = true;
		return 1;
	}
	if( op != 1 )
		return 1;

	const int id = reader.ReadByte(), skill = reader.ReadByte(), target = reader.ReadByte();
	const float x = reader.ReadShort(), y = reader.ReadShort(), z = reader.ReadShort();
	const float time = reader.ReadByte() * 0.1f;
	if( id < 1 || id > MAX_PLAYERS || skill < 1 || skill >= ZSKILL_COUNT )
		return 1;

	if( skill == ZSKILL_SMOKE )
	{
		int best = 0;
		for( int i = 1; i < ZK_SMOKES; i++ )
			if( s_smoke[i].end < s_smoke[best].end )
				best = i;
		s_smoke[best].start = now;
		s_smoke[best].end = now + time;
		s_smoke[best].radius = target * 4.0f;
		s_smoke[best].pos = Vector( x, y, z );
		return 1;
	}
	s_fx[id][skill].start = now;
	s_fx[id][skill].end = now + time;
	s_fx[id][skill].target = target <= MAX_PLAYERS ? target : 0;
	s_fx[id][skill].pos = Vector( x, y, z );
	return 1;
}

static bool ZSkill_Usable( int slot )
{
	return s_slot[slot].skill != ZSKILL_NONE && s_slot[slot].skill != ZSKILL_JUMP;
}

static void ZSkill_Select( int slot )
{
	if( !ZSkill_Usable( slot ))
		return;
	if( slot != s_iSel )
		gEngfuncs.pfnPlaySoundByName( "common/wpn_moveselect.wav", 0.7f );
	s_iSel = slot;
	ServerCmd( slot ? "zp_skill_sel 2" : "zp_skill_sel 1" );
}

static float ZSkill_Left( float v )
{
	return max( 0.0f, v - max( 0.0f, gEngfuncs.GetClientTime() - s_flState ));
}

static void ZSkill_Use_f( void )
{
	if( !s_bState || !ZSkill_Usable( s_iSel ))
		return;
	s_flUsed = gEngfuncs.GetClientTime();
	if( ZSkill_Left( s_slot[s_iSel].wait ) > 0.15f )
	{
		gEngfuncs.pfnPlaySoundByName( "common/wpn_denyselect.wav", 0.7f );
		return;
	}
	ServerCmd( s_iSel ? "zp_skill_use 2" : "zp_skill_use 1" );
}

static void ZSkill_1_f( void ) { ZSkill_Select( 0 ); }
static void ZSkill_2_f( void ) { ZSkill_Select( 1 ); }
static void ZSkill_Next_f( void ) { ZSkill_Select( 1 - s_iSel ); }

static void ZSkill_Reload_f( void )
{
	if( !g_iXash )
		return;
	if( s_iTex )
		gRenderAPI.GL_FreeTexture( s_iTex );
	for( int i = 0; i < ZK_FILES; i++ )
	{
		if( s_file[i].tex )
			gRenderAPI.GL_FreeTexture( s_file[i].tex );
		s_file[i].tex = 0;
	}
	s_iTex = 0;
}

// from zdmg_hud.cpp: the server must know cl_zskill from the connect on
void ZSkillHud_Init( void )
{
	s_pChoice  = CVAR_CREATE( "cl_zskill", "1", FCVAR_ARCHIVE | FCVAR_USERINFO );
	s_pOn      = CVAR_CREATE( "hud_zskill", "1", FCVAR_ARCHIVE );
	s_pX       = CVAR_CREATE( "hud_zskill_x", "0.745", FCVAR_ARCHIVE );
	s_pY       = CVAR_CREATE( "hud_zskill_y", "0.545", FCVAR_ARCHIVE );
	s_pScale   = CVAR_CREATE( "hud_zskill_scale", "1", FCVAR_ARCHIVE );
	s_pAlpha   = CVAR_CREATE( "hud_zskill_alpha", "1", FCVAR_ARCHIVE );
	s_pBox     = CVAR_CREATE( "hud_zskill_box", "1", FCVAR_ARCHIVE );
	s_pFov     = CVAR_CREATE( "hud_zskill_fov", "25", FCVAR_ARCHIVE );
	s_pVm      = CVAR_CREATE( "hud_zskill_vm", "150", FCVAR_ARCHIVE );
	s_pResult  = CVAR_CREATE( "hud_zresult", "1", FCVAR_ARCHIVE );
	s_pResultY = CVAR_CREATE( "hud_zresult_y", "0.31", FCVAR_ARCHIVE );
	if( s_pChoice->string[0] != '1' ) // the first letter tells the plugin that we have this HUD
		gEngfuncs.Cvar_Set( "cl_zskill", "1" );
	gEngfuncs.pfnAddCommand( "zskill_use", ZSkill_Use_f );
	gEngfuncs.pfnAddCommand( "zskill_1", ZSkill_1_f );
	gEngfuncs.pfnAddCommand( "zskill_2", ZSkill_2_f );
	gEngfuncs.pfnAddCommand( "zskill_next", ZSkill_Next_f );
	gEngfuncs.pfnAddCommand( "zskill_reload", ZSkill_Reload_f );
	gEngfuncs.pfnHookUserMsg( "ZSkill", ZSkill_Msg );
}

/* ---------------------------------------------------------------- own effects: speed, view, claws */

// Only the value is changed, never the text of the cvar, so nothing of it gets into config.cfg
static void ZSkill_CvarBack( cvar_t *cvar )
{
	if( cvar && cvar->string )
		cvar->value = (float)atof( cvar->string );
}

static void ZSkill_Speed( bool on )
{
	static const char *name[3] = { "cl_forwardspeed", "cl_backspeed", "cl_sidespeed" };
	if( !on && !s_bSpeed )
		return;
	for( int i = 0; i < 3; i++ )
	{
		cvar_t *cvar = gEngfuncs.pfnGetCvarPointer( name[i] );
		if( on && cvar && cvar->value < 2000.0f )
			cvar->value = 2000.0f; // the keys and the stick stop at 400 otherwise
		else if( !on )
			ZSkill_CvarBack( cvar );
	}
	s_bSpeed = on;
}

// from hud_update.cpp: field of view of this frame
float ZSkill_Fov( float fov )
{
	if( s_flRun <= 0.0f || ZClassHud_IsOpen( ))
		return fov;
	const float t = s_flRun * s_flRun * ( 3.0f - 2.0f * s_flRun );
	return min( 140.0f, ( fov > 0.0f ? fov : 90.0f ) + ZK_Clamp( s_pFov->value, 0.0f, 50.0f ) * t );
}

static void ZSkill_OwnEffects( void )
{
	const float now = gEngfuncs.GetClientTime();
	const float dt = ZK_Clamp( now - s_flLast, 0.0f, 0.1f );
	s_flLast = now;

	bool run = false, stealth = false;
	for( int i = 0; i < 2 && s_bState; i++ )
	{
		if( ZSkill_Left( s_slot[i].active ) <= 0.0f || !gHUD.m_Health.m_iHealth || g_iUser1 )
			continue;
		run |= s_slot[i].skill == ZSKILL_SPRINT;
		stealth |= s_slot[i].skill == ZSKILL_STEALTH && ZSkill_Left( s_slot[i].active ) > 0.5f;
	}
	ZSkill_Speed( run );

	s_flRun = ZK_Clamp( s_flRun + ( run ? dt : -dt ) * 4.0f, 0.0f, 1.0f );
	s_flStealth = ZK_Clamp( s_flStealth + ( stealth ? dt * 0.4f : -dt * 2.0f ), 0.0f, 1.0f );
	if( s_flStealth > 0.0f && cl_vm_alpha )
	{
		ZSkill_CvarBack( cl_vm_alpha );
		cl_vm_alpha->value = min( cl_vm_alpha->value, 255.0f + ( ZK_Clamp( s_pVm->value, 0.0f, 255.0f ) - 255.0f ) * s_flStealth );
		s_bAlpha = true;
	}
	else if( s_bAlpha )
	{
		ZSkill_CvarBack( cl_vm_alpha );
		s_bAlpha = false;
	}
}

void ZSkillHud_VidInit( void )
{
	s_iTex = 0; // the engine forgets them on a new map
	for( int i = 0; i < ZK_FILES; i++ )
		s_file[i].tex = 0;
	memset( s_slot, 0, sizeof( s_slot ));
	memset( s_smoke, 0, sizeof( s_smoke ));
	memset( s_iHeld, 0, sizeof( s_iHeld ));
	for( int i = 0; i <= MAX_PLAYERS; i++ )
		for( int k = 0; k < ZSKILL_COUNT; k++ )
			s_fx[i][k].start = s_fx[i][k].end = -100.0f;
	s_bState = s_bBoxes = s_bUse = s_bSide = false;
	s_iSel = 0;
	s_flRun = s_flStealth = s_flLast = s_flState = 0.0f;
	s_flUsed = s_flReady[0] = s_flReady[1] = s_flResult = -10.0f;
	s_flDrawn = -100.0f;
	s_cRound = 0;
	ZSkill_Speed( false );
	if( s_bAlpha )
		ZSkill_CvarBack( cl_vm_alpha );
	s_bAlpha = false;
}

/* ---------------------------------------------------------------- drawing */

static bool ZSkill_Load( void )
{
	if( !g_iXash )
		return false;
	if( s_iTex )
		return true;
	for( int i = 0; i < ZK_FILES; i++ )
	{
		char name[64];
		snprintf( name, sizeof( name ), "resource/hud/%s", s_file[i].name );
		s_file[i].tex = gRenderAPI.GL_LoadTexture( name, NULL, 0, TF_CLAMP );
		const float w = s_file[i].tex ? (float)gRenderAPI.RenderGetParm( PARM_TEX_SRC_WIDTH, s_file[i].tex ) : 0.0f;
		const float h = s_file[i].tex ? (float)gRenderAPI.RenderGetParm( PARM_TEX_SRC_HEIGHT, s_file[i].tex ) : 0.0f;
		s_file[i].aspect = w > 0.0f && h > 0.0f ? w / h : 1.0f;
	}
	s_iTex = gRenderAPI.GL_LoadTexture( "#zskill_art.png", s_artPng, sizeof( s_artPng ), TF_CLAMP ); // "#": in the memory
	return s_iTex != 0;
}

static void ZK_Bind( int tex )
{
	gRenderAPI.GL_Bind( 0, tex );
	s_iBound = tex;
}

static void ZK_Begin( int mode )
{
	gEngfuncs.pTriAPI->RenderMode( mode );
	gEngfuncs.pTriAPI->CullFace( TRI_NONE );
	gEngfuncs.pTriAPI->Brightness( 1 );
	gRenderAPI.GL_SelectTexture( 0 );
	ZK_Bind( s_iTex );
}

static void ZK_End( void )
{
	gEngfuncs.pTriAPI->RenderMode( kRenderNormal );
	gEngfuncs.pTriAPI->Color4ub( 255, 255, 255, 255 );
	gEngfuncs.pTriAPI->CullFace( TRI_FRONT );
}

static void ZK_Color( const zkcolor_t &c, float a )
{
	gEngfuncs.pTriAPI->Color4f( c.r, c.g, c.b, ZK_Clamp( a, 0.0f, 1.0f ));
}

// place of a picture, 0-1; the outside file when there is one
static void ZK_UV( int art, float *u0, float *v0, float *u1, float *v1 )
{
	for( int i = 0; i < ZK_FILES; i++ )
	{
		if( s_file[i].art != art || !s_file[i].tex )
			continue;
		if( s_iBound != s_file[i].tex )
			ZK_Bind( s_file[i].tex );
		*u0 = *v0 = 0.0f;
		*u1 = *v1 = 1.0f;
		return;
	}
	if( s_iBound != s_iTex )
		ZK_Bind( s_iTex );
	const float in = art == ZK_WHITE ? 3.0f : art == ZK_STRIP || art == ZK_FADE || art == ZK_BEAM ? 1.0f : 0.0f; // away from the edge
	*u0 = ( s_art[art].x + in ) / ZSKILL_ART_W;
	*u1 = ( s_art[art].x + s_art[art].w - in ) / ZSKILL_ART_W;
	*v0 = ( s_art[art].y + in ) / ZSKILL_ART_H;
	*v1 = ( s_art[art].y + s_art[art].h - in ) / ZSKILL_ART_H;
}

static void ZK_Quad( int art, float x, float y, float w, float h )
{
	triangleapi_t *tri = gEngfuncs.pTriAPI;
	float u0, v0, u1, v1;
	ZK_UV( art, &u0, &v0, &u1, &v1 );
	tri->Begin( TRI_QUADS );
	tri->TexCoord2f( u0, v0 ); tri->Vertex3f( x, y, 0 );
	tri->TexCoord2f( u0, v1 ); tri->Vertex3f( x, y + h, 0 );
	tri->TexCoord2f( u1, v1 ); tri->Vertex3f( x + w, y + h, 0 );
	tri->TexCoord2f( u1, v0 ); tri->Vertex3f( x + w, y, 0 );
	tri->End();
}

static float ZK_Aspect( int art )
{
	for( int i = 0; i < ZK_FILES; i++ )
		if( s_file[i].art == art && s_file[i].tex )
			return s_file[i].aspect;
	return s_art[art].w / s_art[art].h;
}

// a picture in the middle of a box, as large as it fits, with a soft dark copy under it
static void ZK_Icon( int art, float cx, float cy, float boxW, float boxH, const zkcolor_t &c, float a, float shadow = 0.0f )
{
	const float aspect = ZK_Aspect( art );
	const float h = min( boxH, boxW / aspect ), w = h * aspect;
	if( shadow > 0.0f )
	{
		ZK_Color( s_black, 0.6f * a );
		ZK_Quad( art, cx - w * 0.5f + shadow, cy - h * 0.5f + shadow, w, h );
	}
	ZK_Color( c, a );
	ZK_Quad( art, cx - w * 0.5f, cy - h * 0.5f, w, h );
}

static void ZK_Number( int value, float cx, float cy, float h, const zkcolor_t &c, float a )
{
	char text[8];
	snprintf( text, sizeof( text ), "%d", max( 0, min( value, 999 )));
	const float k = h / s_art[ZK_D_0].h;
	float w = 0.0f;
	for( const char *s = text; *s; s++ )
		w += ( s_art[ZK_D_0 + *s - '0'].w + 2.0f ) * k;
	for( int pass = 0; pass < 2; pass++ )
	{
		const float d = pass ? 0.0f : max( 1.0f, h * 0.05f );
		float x = cx - w * 0.5f + d;
		ZK_Color( pass ? c : s_black, pass ? a : a * 0.7f );
		for( const char *s = text; *s; s++ )
		{
			const int art = ZK_D_0 + *s - '0';
			ZK_Quad( art, x, cy - h * 0.5f + d, s_art[art].w * k, h );
			x += ( s_art[art].w + 2.0f ) * k;
		}
	}
}

// for the class panel, in units of the HUD
void ZSkill_Icon( int skill, float cx, float cy, float size, int r, int g, int b, float alpha )
{
	if( skill < 0 || skill >= ZSKILL_COUNT || !ZSkill_Load( ))
		return;
	const float kx = (float)TrueWidth / ScreenWidth, ky = (float)TrueHeight / ScreenHeight;
	const zkcolor_t c = { r / 255.0f, g / 255.0f, b / 255.0f };
	ZK_Begin( kRenderTransAlpha );
	if( skill )
		ZK_Icon( ZK_I_SPRINT + skill - 1, cx * kx, cy * ky, size * kx, size * ky, c, alpha );
	else
		ZK_Icon( ZK_PLUS, cx * kx, cy * ky, size * kx * 0.6f, size * ky * 0.6f, c, alpha );
	ZK_End();
}

static void ZSkill_Frame( float x, float y, float w, float h, float t )
{
	ZK_Quad( ZK_WHITE, x, y, w, t );
	ZK_Quad( ZK_WHITE, x, y + h - t, w, t );
	ZK_Quad( ZK_WHITE, x, y + t, t, h - 2.0f * t );
	ZK_Quad( ZK_WHITE, x + w - t, y + t, t, h - 2.0f * t );
}

static void ZSkill_DrawBox( int slot, float x, float y, float s )
{
	const int skill = s_slot[slot].skill;
	const bool sel = slot == s_iSel && ZSkill_Usable( slot );
	const float wait = ZSkill_Left( s_slot[slot].wait ), active = ZSkill_Left( s_slot[slot].active );
	const float now = gEngfuncs.GetClientTime();

	if( wait > 0.0f )
		s_flReady[slot] = now;
	const float since = now - s_flReady[slot]; // flashes when it can be used again
	const float flash = wait <= 0.0f && since >= 0.0f && since < 0.5f ? 1.0f - since / 0.5f : 0.0f;

	s_rBox[slot].x = x; s_rBox[slot].y = y; s_rBox[slot].w = s_rBox[slot].h = s;
	ZK_Color( s_black, 0.55f );
	ZK_Quad( ZK_WHITE, x, y, s, s );
	if( sel )
	{
		ZK_Color( s_amber, 0.20f );
		ZK_Quad( ZK_WHITE, x, y, s, s );
	}

	if( !skill )
	{
		ZK_Icon( ZK_PLUS, x + s * 0.5f, y + s * 0.5f, s * 0.36f, s * 0.36f, s_gray, 0.7f );
		ZK_Color( s_gray, 0.4f );
		ZSkill_Frame( x, y, s, s, max( 1.0f, s * 0.014f ));
		return;
	}

	const bool passive = skill == ZSKILL_JUMP;
	const float dim = wait > 0.0f && active <= 0.0f ? 0.35f : 1.0f;
	ZK_Icon( ZK_I_SPRINT + skill - 1, x + s * 0.5f, y + s * 0.41f, s * 0.58f, s * 0.58f, active > 0.0f ? s_green : s_white, dim, s * 0.02f );
	const int word = passive ? ZK_PASSIVE : ZK_N_SPRINT + skill - 1;
	ZK_Icon( word, x + s * 0.5f, y + s * 0.85f, s * 0.86f, s * 0.15f, passive ? s_green : sel ? s_amber : s_gray, 1.0f );

	if( active > 0.0f )
	{
		const float part = ZK_Clamp( active / max( s_slot[slot].activeAll, 0.1f ), 0.0f, 1.0f );
		ZK_Color( s_green, 0.95f );
		ZK_Quad( ZK_WHITE, x, y + s * 0.94f, s * part, s * 0.06f );
	}
	else if( wait > 0.0f )
	{
		const float part = ZK_Clamp( wait / max( s_slot[slot].waitAll, 0.1f ), 0.0f, 1.0f );
		ZK_Color( s_black, 0.55f );
		ZK_Quad( ZK_WHITE, x, y, s, s * 0.76f * part );
		ZK_Number( (int)ceilf( wait ), x + s * 0.5f, y + s * 0.40f, s * 0.42f, s_white, 1.0f );
	}
	if( flash > 0.0f )
	{
		ZK_Color( s_white, 0.7f * flash );
		ZK_Quad( ZK_WHITE, x, y, s, s );
	}
	ZK_Color( sel ? s_amber : s_gray, sel ? 1.0f : 0.5f );
	ZSkill_Frame( x, y, s, s, max( 1.0f, s * ( sel ? 0.035f : 0.014f )));
}

// a part of a ring, from the top, clockwise
static void ZK_Arc( float cx, float cy, float r, float t, float part )
{
	triangleapi_t *tri = gEngfuncs.pTriAPI;
	float u0, v0, u1, v1;
	ZK_UV( ZK_WHITE, &u0, &v0, &u1, &v1 );
	const int n = (int)( 64.0f * ZK_Clamp( part, 0.0f, 1.0f ) + 0.5f );
	tri->Begin( TRI_QUADS );
	for( int i = 0; i < n; i++ )
	{
		const float a = i * 2.0f * ZK_PI / 64.0f, b = ( i + 1 ) * 2.0f * ZK_PI / 64.0f;
		tri->TexCoord2f( u0, v0 ); tri->Vertex3f( cx + sinf( a ) * r, cy - cosf( a ) * r, 0 );
		tri->TexCoord2f( u0, v0 ); tri->Vertex3f( cx + sinf( b ) * r, cy - cosf( b ) * r, 0 );
		tri->TexCoord2f( u0, v0 ); tri->Vertex3f( cx + sinf( b ) * ( r - t ), cy - cosf( b ) * ( r - t ), 0 );
		tri->TexCoord2f( u0, v0 ); tri->Vertex3f( cx + sinf( a ) * ( r - t ), cy - cosf( a ) * ( r - t ), 0 );
	}
	tri->End();
}

static void ZSkill_DrawUse( void )
{
	const float alpha = ZK_Clamp( s_pAlpha->value, 0.0f, 1.0f );
	const float now = gEngfuncs.GetClientTime(), push = now - s_flUsed;
	const float full = TrueHeight * 0.075f * ZK_Clamp( s_pScale->value, 0.4f, 3.0f );
	const float r = full * ( push >= 0.0f && push < 0.15f ? 0.92f : 1.0f );
	const float cx = ZK_Clamp( TrueWidth * s_pX->value, full, TrueWidth - full ), cy = ZK_Clamp( TrueHeight * s_pY->value, full, TrueHeight - full );
	const int skill = s_slot[s_iSel].skill;
	const float wait = ZSkill_Left( s_slot[s_iSel].wait ), active = ZSkill_Left( s_slot[s_iSel].active );

	s_rUse.x = cx - full; s_rUse.y = cy - full; s_rUse.w = s_rUse.h = full * 2.0f;
	s_bUse = true;
	ZK_Color( s_black, 0.38f * alpha );
	ZK_Quad( ZK_DISC, cx - r, cy - r, r * 2.0f, r * 2.0f );

	const bool waiting = wait > 0.0f && active <= 0.0f;
	ZK_Icon( skill ? ZK_I_SPRINT + skill - 1 : ZK_PLUS, cx, cy, r * 1.08f, r * 1.08f, active > 0.0f ? s_green : s_white, ( waiting ? 0.28f : 0.95f ) * alpha, r * 0.02f );
	ZK_Color( s_white, ( waiting ? 0.35f : 0.9f ) * alpha );
	ZK_Quad( ZK_RING, cx - r, cy - r, r * 2.0f, r * 2.0f );
	if( active > 0.0f )
	{
		ZK_Color( s_green, alpha );
		ZK_Arc( cx, cy, r, r * 0.10f, active / max( s_slot[s_iSel].activeAll, 0.1f ));
	}
	else if( waiting )
	{
		ZK_Color( s_amber, alpha );
		ZK_Arc( cx, cy, r, r * 0.07f, 1.0f - wait / max( s_slot[s_iSel].waitAll, 0.1f ));
		ZK_Number( (int)ceilf( wait ), cx, cy, r * 0.78f, s_white, alpha );
	}
}

static void ZSkill_DrawBoxes( void )
{
	const bool preview = ZMove_Preview();
	const bool show = s_bState && ( s_slot[0].skill || s_slot[1].skill );

	s_bBoxes = s_bUse = false;
	if( !s_pOn->value || g_iUser1 || gEngfuncs.IsSpectateOnly() || ( !show && !preview ) || !gHUD.m_Health.m_iHealth )
		return;
	if( !ZSkill_Usable( s_iSel ) && ZSkill_Usable( 1 - s_iSel ))
		ZSkill_Select( 1 - s_iSel );

	// next to the health
	float x, y, k;
	if( !ZVital_Corner( &x, &y, &k ))
	{
		k = min( TrueWidth * 0.38f, TrueHeight * 0.83f ) / 1530.0f;
		x = TrueWidth * 0.20f;
		y = TrueHeight * 0.985f;
	}
	const float s = 158.0f * k * ZK_Clamp( s_pBox->value, 0.4f, 3.0f ), gap = 16.0f * k;
	x = ZK_Clamp( x + 46.0f * k, 0.0f, TrueWidth - 2.0f * s - gap );
	y = ZK_Clamp( y - s, 0.0f, TrueHeight - s );

	ZK_Begin( kRenderTransAlpha );
	if( show )
	{
		ZSkill_DrawBox( 0, x, y, s );
		ZSkill_DrawBox( 1, x + s + gap, y, s );
		s_bBoxes = true;
	}
	if(( ZSkill_Usable( s_iSel ) || preview ) && s_pAlpha->value > 0.0f )
		ZSkill_DrawUse();
	if( !show )
		s_bUse = false;
	ZK_End();
	s_flDrawn = (float)gEngfuncs.GetAbsoluteTime();
}

/* ---------------------------------------------------------------- fingers */

// from ZClassHud_Touch, in units of the HUD; type 0 down, 1 up, 2 motion. true = ours
bool ZSkill_Touch( int type, int id, float x, float y )
{
	if( id < 0 || id >= 10 )
		return false;
	if( type != 0 )
	{
		const bool ours = s_iHeld[id] != 0;
		if( type == 1 )
			s_iHeld[id] = 0;
		return ours;
	}

	s_iHeld[id] = 0;
	const double age = gEngfuncs.GetAbsoluteTime() - s_flDrawn;
	if( age < -1.0 || age > 0.5 )
		return false;
	x *= (float)TrueWidth / ScreenWidth;
	y *= (float)TrueHeight / ScreenHeight;

	if( s_bUse )
	{
		const float r = s_rUse.w * 0.5f, dx = x - s_rUse.x - r, dy = y - s_rUse.y - r;
		if( dx * dx + dy * dy < r * r * 1.21f )
		{
			s_iHeld[id] = 3;
			ZSkill_Use_f(); // at once, not when the finger goes up
			return true;
		}
	}
	for( int i = 0; i < 2 && s_bBoxes; i++ )
	{
		const float more = s_rBox[i].h * 0.15f;
		if( x < s_rBox[i].x - ( i ? 0.0f : more * 0.5f ) || x >= s_rBox[i].x + s_rBox[i].w + ( i ? more : 0.0f ) || y < s_rBox[i].y - more || y >= s_rBox[i].y + s_rBox[i].h + more )
			continue;
		s_iHeld[id] = i + 1;
		s_flHeld[id] = gEngfuncs.GetClientTime();
		if( !s_slot[i].skill ) // empty: choose one
		{
			s_iHeld[id] = 3;
			ZClassHud_OpenSkills( i );
		}
		else
			ZSkill_Select( i );
		return true;
	}
	return false;
}

static void ZSkill_Hold( void )
{
	const float now = gEngfuncs.GetClientTime();
	for( int i = 0; i < 10; i++ )
	{
		if(( s_iHeld[i] != 1 && s_iHeld[i] != 2 ) || now < s_flHeld[i] + ZK_HOLD )
			continue;
		const int slot = s_iHeld[i] - 1;
		s_iHeld[i] = 3; // the finger stays ours until it goes up
		ZClassHud_OpenSkills( slot );
		return;
	}
}

/* ---------------------------------------------------------------- YOU WIN */

static void ZResult_Show( int result, int winner )
{
	s_iResult = result;
	s_iWinner = winner;
	s_flResult = gEngfuncs.GetClientTime();
}

// zombie mode: physinfo "zwp" of zp_sub_hud_lord, 2 humans, 3 zombies, 4 nobody
static void ZResult_Zombie( void )
{
	const char *key = gEngfuncs.PhysInfo_ValueForKey( "zwp" );
	const char state = key ? key[0] : 0;
	const int team = g_PlayerExtraInfo[gHUD.m_Scoreboard.m_iPlayerNum].teamnumber;
	const bool playing = team == TEAM_CT || team == TEAM_TERRORIST;

	if( state == '0' && playing ) // the side of this player, also after his death
	{
		const char *role = gEngfuncs.PhysInfo_ValueForKey( "zhl" ), *cls = gEngfuncs.PhysInfo_ValueForKey( "zcl" );
		int next = -1, now = -1;
		if( role && role[0] )
			s_bZombie = role[0] == '3' || role[0] == '4';
		else if( cls && sscanf( cls, "%d %d", &next, &now ) == 2 && now >= 0 )
			s_bZombie = true;
		s_bSide = true;
	}
	if( state != s_cRound )
	{
		if( s_cRound && state >= '2' && state <= '4' )
		{
			const bool zombies = state == '3';
			ZResult_Show( state == '4' ? 3 : !s_bSide || !playing ? 4 : zombies == s_bZombie ? 1 : 2, state == '4' ? ZK_NOWIN : zombies ? ZK_ZWIN : ZK_HWIN );
		}
		if( state == '1' ) // a new round
		{
			memset( s_smoke, 0, sizeof( s_smoke ));
			s_bZombie = s_bSide = false;
			s_flResult = min( s_flResult, gEngfuncs.GetClientTime() - ZK_SHOW + 0.4f );
		}
		s_cRound = state;
	}
}

// from text_message.cpp: the names of the messages at the end of a round of the original game.
// true = shown here, so the short "Terrorists Win!" of the game is not needed
bool ZResult_Text( const char *msg )
{
	static const struct { const char *name; int winner; bool same; } list[] =
	{
		{ "#CTs_Win", TEAM_CT, true }, { "#Terrorists_Win", TEAM_TERRORIST, true }, { "#Round_Draw", 0, true },
		{ "#Target_Bombed", TEAM_TERRORIST, false }, { "#Bomb_Defused", TEAM_CT, false }, { "#Target_Saved", TEAM_CT, false },
		{ "#All_Hostages_Rescued", TEAM_CT, false }, { "#Hostages_Not_Rescued", TEAM_TERRORIST, false },
		{ "#VIP_Escaped", TEAM_CT, false }, { "#VIP_Assassinated", TEAM_TERRORIST, false }, { "#VIP_Not_Escaped", TEAM_TERRORIST, false },
		{ "#Terrorists_Escaped", TEAM_TERRORIST, false }, { "#CTs_PreventEscape", TEAM_CT, false },
		{ "#Escaping_Terrorists_Neutralized", TEAM_CT, false }, { "#Terrorists_Not_Escaped", TEAM_CT, false },
	};
	if( !msg || msg[0] != '#' || !s_pResult || !s_pResult->value || !g_iXash )
		return false;
	for( size_t i = 0; i < sizeof( list ) / sizeof( list[0] ); i++ )
	{
		if( strcmp( msg, list[i].name ))
			continue;
		if( ZScoreHud_ZombieMode( ))
			return list[i].same; // the plugin tells who has won
		const int team = g_PlayerExtraInfo[gHUD.m_Scoreboard.m_iPlayerNum].teamnumber, winner = list[i].winner;
		const bool playing = team == TEAM_CT || team == TEAM_TERRORIST;
		ZResult_Show( !winner ? 3 : !playing ? 4 : team == winner ? 1 : 2, !winner ? ZK_NOWIN : winner == TEAM_CT ? ZK_CTWIN : ZK_TWIN );
		return list[i].same;
	}
	return false;
}

static void ZResult_Draw( void )
{
	const float age = gEngfuncs.GetClientTime() - s_flResult;
	if( !s_pResult->value || age < 0.0f || age >= ZK_SHOW )
		return;

	const float in = ZK_Clamp( age / 0.28f, 0.0f, 1.0f ), out = ZK_Clamp(( ZK_SHOW - age ) / 0.4f, 0.0f, 1.0f );
	const float ease = 1.0f - ( 1.0f - in ) * ( 1.0f - in ) * ( 1.0f - in );
	const float cx = TrueWidth * 0.5f, cy = TrueHeight * ZK_Clamp( s_pResultY->value, 0.1f, 0.9f );
	const float u = min( TrueHeight * 0.01f, TrueWidth * 0.0055f );
	const zkcolor_t &c = s_iResult == 1 ? s_amber : s_iResult == 2 ? s_red : s_white;
	const int big = s_iResult == 1 ? ZK_YOUWIN : s_iResult == 2 ? ZK_YOULOSE : ZK_DRAWN;
	const bool only = s_iResult == 4; // a spectator

	ZK_Begin( kRenderTransAlpha );
	// dark band, two lines that run to the sides
	const float half = u * 78.0f * ease, high = only ? u * 12.0f : u * 25.0f;
	ZK_Color( s_black, 0.72f * out );
	ZK_Quad( ZK_STRIP, cx - half, cy - high * 0.5f, half * 2.0f, high );
	ZK_Color( c, 0.95f * out );
	ZK_Quad( ZK_STRIP, cx - half * 0.8f, cy - high * 0.5f, half * 1.6f, u * 0.4f );
	ZK_Quad( ZK_STRIP, cx - half * 0.8f, cy + high * 0.5f - u * 0.4f, half * 1.6f, u * 0.4f );

	if( only )
		ZK_Icon( s_iWinner, cx, cy, u * 80.0f, u * 5.4f, s_white, in * out, u * 0.25f );
	else
	{
		const float zoom = 1.0f + 0.9f * ( 1.0f - ease ); // comes from the front
		ZK_Icon( big, cx, cy - u * 3.4f, u * 90.0f * zoom, u * 13.0f * zoom, c, in * out, u * 0.4f );
		const float late = ZK_Clamp(( age - 0.25f ) / 0.25f, 0.0f, 1.0f );
		ZK_Icon( s_iWinner, cx, cy + u * 7.6f, u * 80.0f, u * 3.6f, s_white, late * out, u * 0.2f );
		if( s_iResult == 1 && age > 0.28f && age < 0.75f ) // a flash over the word
		{
			ZK_Color( s_white, 0.55f * ( 1.0f - ( age - 0.28f ) / 0.47f ));
			ZK_Quad( ZK_STRIP, cx - half, cy - high * 0.5f, half * 2.0f, high );
		}
	}
	ZK_End();
}

/* ---------------------------------------------------------------- the picture under the HUD */

static bool ZSkill_LocalZombie( void )
{
	const char *cls = gEngfuncs.PhysInfo_ValueForKey( "zcl" );
	int next, now;
	return cls && sscanf( cls, "%d %d", &next, &now ) == 2 && now >= 0;
}

static float ZSkill_SmokePart( int i, float now ) // 0-1, how much of it is there
{
	if( now >= s_smoke[i].end || now < s_smoke[i].start || s_smoke[i].radius <= 0.0f )
		return 0.0f;
	return min( ZK_Clamp(( now - s_smoke[i].start ) / 0.7f, 0.0f, 1.0f ), ZK_Clamp(( s_smoke[i].end - now ) / 1.5f, 0.0f, 1.0f ));
}

static void ZK_Edges( const zkcolor_t &c, float a, float size )
{
	const float w = TrueWidth, h = TrueHeight, s = h * size;
	triangleapi_t *tri = gEngfuncs.pTriAPI;
	float u0, v0, u1, v1;
	ZK_Color( c, a );
	ZK_Quad( ZK_FADE, 0, 0, s * 1.4f, h );
	ZK_Quad( ZK_FADE, w, 0, -s * 1.4f, h );
	ZK_UV( ZK_FADE, &u0, &v0, &u1, &v1 );
	for( int k = 0; k < 2; k++ ) // above and below: the picture lies on its side
	{
		const float y = k ? h : 0.0f, y2 = k ? h - s : s;
		tri->Begin( TRI_QUADS );
		tri->TexCoord2f( u0, v0 ); tri->Vertex3f( 0, y, 0 );
		tri->TexCoord2f( u1, v0 ); tri->Vertex3f( 0, y2, 0 );
		tri->TexCoord2f( u1, v1 ); tri->Vertex3f( w, y2, 0 );
		tri->TexCoord2f( u0, v1 ); tri->Vertex3f( w, y, 0 );
		tri->End();
	}
}

static float ZSkill_Active( int id, int skill, float now )
{
	if( id < 1 || id > MAX_PLAYERS || now >= s_fx[id][skill].end || now < s_fx[id][skill].start )
		return 0.0f;
	return min( ZK_Clamp(( now - s_fx[id][skill].start ) / 0.25f, 0.0f, 1.0f ), ZK_Clamp(( s_fx[id][skill].end - now ) / 0.35f, 0.0f, 1.0f ));
}

// for a human: a zombie that has faded away or somebody behind the black smoke; no icon, name or
// health bar may tell where he is (zlord_hud.cpp, zhpbar_hud.cpp, nametags.cpp)
bool ZSkill_Hidden( int id )
{
	const float now = gEngfuncs.GetClientTime();
	if( id < 1 || id > MAX_PLAYERS || ZSkill_LocalZombie( ))
		return false;
	if( now > s_fx[id][ZSKILL_STEALTH].start + 0.8f && now < s_fx[id][ZSKILL_STEALTH].end )
		return true;

	const cl_entity_t *ent = NULL;
	for( int i = 0; i < ZK_SMOKES; i++ )
	{
		if( ZSkill_SmokePart( i, now ) < 0.5f )
			continue;
		if( !ent && !( ent = gEngfuncs.GetEntityByIndex( id )))
			return false;
		// how near does the line of sight come to the middle of the smoke
		const Vector from = Vector( v_origin ), line = ent->origin - from, to = s_smoke[i].pos - from;
		const float t = ZK_Clamp( DotProduct( to, line ) / max( 1.0f, DotProduct( line, line )), 0.0f, 1.0f );
		if(( to - line * t ).Length() < s_smoke[i].radius * 0.75f )
			return true;
	}
	return false;
}

// from message.cpp: the "name - HP: n" text of the server for the player under the crosshair
bool ZSkill_HideText( const char *text )
{
	if( !text || !strstr( text, " - HP: " ))
		return false;
	for( int i = 1; i <= MAX_PLAYERS; i++ )
	{
		if( !ZSkill_Hidden( i ))
			continue;
		hud_player_info_t info;
		memset( &info, 0, sizeof( info ));
		gEngfuncs.pfnGetPlayerInfo( i, &info );
		if( info.name && info.name[0] && !strncmp( text, info.name, strlen( info.name )))
			return true;
	}
	return false;
}

// from zdmg_hud.cpp, before the rest of the HUD
void ZSkillHud_DrawUnder( void )
{
	const cl_entity_t *local = gEngfuncs.GetLocalPlayer();
	const float now = gEngfuncs.GetClientTime();
	if( !local || !ZSkill_Load( ))
		return;

	const int me = g_iUser1 == OBS_IN_EYE ? g_iUser2 : g_iUser1 ? 0 : local->index;
	const bool zombie = ZSkill_LocalZombie();
	float dark = 0.0f;
	for( int i = 0; i < ZK_SMOKES; i++ )
	{
		const float part = ZSkill_SmokePart( i, now );
		if( part <= 0.0f )
			continue;
		const Vector d = Vector( v_origin ) - s_smoke[i].pos;
		const float away = sqrtf( d.x * d.x + d.y * d.y + d.z * d.z * 1.6f ) / s_smoke[i].radius;
		dark = max( dark, part * ZK_Clamp(( 1.12f - away ) / 0.4f, 0.0f, 1.0f ));
	}

	const float shield = ZSkill_Active( me, ZSKILL_SHIELD, now ), heal = ZSkill_Active( me, ZSKILL_HEAL, now );
	float dragged = 0.0f;
	for( int i = 1; i <= MAX_PLAYERS && me; i++ )
		if( s_fx[i][ZSKILL_DRAG].target == me )
			dragged = max( dragged, ZSkill_Active( i, ZSKILL_DRAG, now ));
	if( dark <= 0.0f && shield <= 0.0f && heal <= 0.0f && dragged <= 0.0f && s_flRun <= 0.0f && s_flStealth <= 0.0f )
		return;

	ZK_Begin( kRenderTransAlpha );
	if( dark > 0.0f ) // zombies see through it
	{
		const zkcolor_t soot = { 0.025f, 0.025f, 0.03f };
		ZK_Color( soot, dark * ( zombie ? 0.30f : 0.97f ));
		ZK_Quad( ZK_WHITE, 0, 0, TrueWidth, TrueHeight );
	}
	const float pulse = 0.85f + 0.15f * sinf( now * 7.0f );
	const zkcolor_t blue = { 0.25f, 0.65f, 1.0f }, violet = { 0.70f, 0.25f, 1.0f }, night = { 0.03f, 0.05f, 0.10f };
	if( s_flStealth > 0.0f )
		ZK_Edges( night, 0.75f * s_flStealth, 0.34f );
	if( shield > 0.0f )
		ZK_Edges( blue, 0.55f * shield * pulse, 0.22f );
	if( heal > 0.0f )
		ZK_Edges( s_green, 0.45f * heal * pulse, 0.20f );
	if( dragged > 0.0f )
		ZK_Edges( violet, 0.55f * dragged * pulse, 0.24f );

	if( heal > 0.0f )
	{
		for( int i = 0; i < 9; i++ ) // hearts that rise at the sides
		{
			const float t = fmodf( now * 0.55f + i * 0.37f, 1.0f ), side = ( i & 1 ) ? 0.90f : 0.06f;
			const float s = TrueHeight * ( 0.028f + 0.004f * ( i % 3 ));
			ZK_Icon( ZK_I_HEAL, TrueWidth * ( side + 0.012f * ( i % 5 )), TrueHeight * ( 0.86f - 0.62f * t ), s, s, s_green, heal * 0.8f * sinf( t * ZK_PI ));
		}
	}
	if( s_flRun > 0.0f ) // the wind of the sprint
	{
		triangleapi_t *tri = gEngfuncs.pTriAPI;
		float u0, v0, u1, v1;
		const float cx = TrueWidth * 0.5f, cy = TrueHeight * 0.5f, R = sqrtf( cx * cx + cy * cy );
		ZK_UV( ZK_WHITE, &u0, &v0, &u1, &v1 );
		tri->Begin( TRI_QUADS );
		for( int i = 0; i < 40; i++ )
		{
			const float t = fmodf( now * 2.6f + i * 0.381f, 1.0f );
			const float a = ( i + 0.35f * sinf( i * 12.9f )) * 2.0f * ZK_PI / 40.0f;
			const float r0 = R * ( 0.55f + 0.45f * t ), r1 = r0 + R * 0.16f, w = TrueHeight * 0.0016f * ( 1.0f + t * 1.8f );
			const float c = cosf( a ), s = sinf( a );
			ZK_Color( s_white, 0.45f * s_flRun * sinf( t * ZK_PI ));
			tri->TexCoord2f( u0, v0 ); tri->Vertex3f( cx + c * r0, cy + s * r0, 0 );
			tri->TexCoord2f( u0, v0 ); tri->Vertex3f( cx + c * r1 - s * w, cy + s * r1 + c * w, 0 );
			tri->TexCoord2f( u0, v0 ); tri->Vertex3f( cx + c * r1 + s * w, cy + s * r1 - c * w, 0 );
			tri->TexCoord2f( u0, v0 ); tri->Vertex3f( cx + c * r0, cy + s * r0, 0 );
		}
		tri->End();
	}
	ZK_End();
}

// from zhero_hud.cpp, over the rest of the HUD
void ZSkillHud_Draw( void )
{
	ZResult_Zombie();
	if( !ZSkill_Load( ))
		return;
	ZSkill_DrawBoxes();
	ZResult_Draw();
	ZSkill_Hold(); // opens the class panel
}

/* ---------------------------------------------------------------- in the world */

static vec3_t s_vFwd, s_vRight, s_vUp;

static void ZK_Billboard( int art, const vec3_t &pos, float size, float turn )
{
	triangleapi_t *tri = gEngfuncs.pTriAPI;
	float u[2], v[2];
	ZK_UV( art, &u[0], &v[0], &u[1], &v[1] );
	const float c = cosf( turn ) * size, s = sinf( turn ) * size;
	tri->Begin( TRI_QUADS );
	for( int k = 0; k < 4; k++ )
	{
		const int a = k == 1 || k == 2, b = k >= 2;
		const float x = a ? 1.0f : -1.0f, y = b ? -1.0f : 1.0f;
		const Vector p = pos + s_vRight * ( x * c - y * s ) + s_vUp * ( x * s + y * c );
		tri->TexCoord2f( u[a], v[b] );
		tri->Vertex3f( p.x, p.y, p.z );
	}
	tri->End();
}

static void ZK_Beam( const vec3_t &a, const vec3_t &b, float width, const zkcolor_t &c, float alpha )
{
	const Vector view = ( a + b ) * 0.5f - Vector( v_origin );
	Vector side = CrossProduct( b - a, view );
	if( side.Length() < 0.01f )
		return;
	side = side.Normalize() * ( width * ZK_Clamp( view.Length() / 160.0f, 0.12f, 1.0f )); // not a flash before the own eyes
	triangleapi_t *tri = gEngfuncs.pTriAPI;
	float u0, v0, u1, v1;
	ZK_UV( ZK_BEAM, &u0, &v0, &u1, &v1 );
	const Vector p[4] = { a + side, a - side, b - side, b + side };
	ZK_Color( c, alpha );
	tri->Begin( TRI_QUADS );
	tri->TexCoord2f( u0, v0 ); tri->Vertex3f( p[0].x, p[0].y, p[0].z );
	tri->TexCoord2f( u0, v1 ); tri->Vertex3f( p[1].x, p[1].y, p[1].z );
	tri->TexCoord2f( u1, v1 ); tri->Vertex3f( p[2].x, p[2].y, p[2].z );
	tri->TexCoord2f( u1, v0 ); tri->Vertex3f( p[3].x, p[3].y, p[3].z );
	tri->End();
}

typedef struct { float dist, size, turn, alpha; vec3_t pos; } zpuff_t;

static int ZSkill_ComparePuffs( const void *a, const void *b )
{
	const float d = ((const zpuff_t *)a )->dist - ((const zpuff_t *)b )->dist;
	return d < 0.0f ? 1 : d > 0.0f ? -1 : 0; // far ones first
}

static float ZK_Rand( int n ) // 0-1, always the same for one number
{
	const float x = sinf( n * 127.1f + 11.7f ) * 43758.547f;
	return x - floorf( x );
}

static void ZSkill_DrawSmoke( float now )
{
	static zpuff_t puff[ZK_SMOKES * ZK_PUFFS];
	const bool zombie = ZSkill_LocalZombie();
	int count = 0;

	for( int i = 0; i < ZK_SMOKES; i++ )
	{
		const float part = ZSkill_SmokePart( i, now );
		if( part <= 0.0f )
			continue;
		const float age = now - s_smoke[i].start, R = s_smoke[i].radius, grow = 1.0f - expf( -age * 4.0f );
		for( int k = 0; k < ZK_PUFFS; k++ )
		{
			const int n = i * 97 + k * 4;
			// spread evenly over a flat ball that turns slowly
			const float a = k * 2.399963f + age * ( 0.10f + 0.12f * ZK_Rand( n )), r = sqrtf(( k + 0.5f ) / ZK_PUFFS ) * R * 0.78f * grow;
			zpuff_t *p = &puff[count++];
			p->pos = s_smoke[i].pos + Vector( cosf( a ) * r, sinf( a ) * r, -20.0f + ( ZK_Rand( n + 1 ) * 0.62f * R + 6.0f * sinf( age * 0.9f + k )) * grow );
			p->size = R * ( 0.34f + 0.16f * ZK_Rand( n + 2 )) * ( 0.35f + 0.65f * grow );
			p->turn = ZK_Rand( n + 3 ) * 6.28f + age * 0.25f * ( k & 1 ? 1.0f : -1.0f );
			p->alpha = part * ( zombie ? 0.16f : 0.94f );
			p->dist = ( p->pos - Vector( v_origin )).Length();
		}
	}
	if( !count )
		return;

	qsort( puff, count, sizeof( puff[0] ), ZSkill_ComparePuffs );
	ZK_Begin( kRenderTransAlpha );
	for( int i = 0; i < count; i++ )
	{
		const float light = 0.02f + 0.05f * ZK_Rand( (int)( puff[i].turn * 100.0f ) & 63 );
		const zkcolor_t c = { light, light, light * 1.1f };
		ZK_Color( c, puff[i].alpha );
		ZK_Billboard( ZK_PUFF, puff[i].pos, puff[i].size, puff[i].turn );
	}
	ZK_End();
}

// a ball of light: strong at its edge, clear in the middle
static void ZSkill_DrawShield( const vec3_t &pos, float now, float alpha )
{
	enum { RINGS = 10, SIDES = 20 };
	triangleapi_t *tri = gEngfuncs.pTriAPI;
	const float r = 40.0f, h = 48.0f;
	float u0, v0, u1, v1;
	ZK_UV( ZK_WHITE, &u0, &v0, &u1, &v1 );
	tri->Begin( TRI_QUADS );
	for( int i = 0; i < RINGS; i++ )
	{
		const float t0 = i * ZK_PI / RINGS, t1 = ( i + 1 ) * ZK_PI / RINGS;
		for( int k = 0; k < SIDES; k++ )
		{
			const float a0 = k * 2.0f * ZK_PI / SIDES + now * 0.5f, a1 = a0 + 2.0f * ZK_PI / SIDES;
			const float tm = ( t0 + t1 ) * 0.5f, am = ( a0 + a1 ) * 0.5f;
			const Vector n( sinf( tm ) * cosf( am ), sinf( tm ) * sinf( am ), cosf( tm ));
			Vector view = pos + n * r - Vector( v_origin );
			view = view.Normalize();
			const float edge = 1.0f - fabsf( DotProduct( n, view ));
			const float wave = 0.5f + 0.5f * sinf( now * 5.0f - i * 0.9f + ( k & 1 ) * 1.4f );
			tri->Color4f( 0.30f, 0.70f, 1.0f, alpha * ( 0.05f + 0.55f * edge * edge + 0.10f * wave ));
			const float th[4] = { t0, t1, t1, t0 }, an[4] = { a0, a0, a1, a1 };
			for( int q = 0; q < 4; q++ )
			{
				tri->TexCoord2f( u0, v0 );
				tri->Vertex3f( pos.x + sinf( th[q] ) * cosf( an[q] ) * r, pos.y + sinf( th[q] ) * sinf( an[q] ) * r, pos.z + cosf( th[q] ) * h );
			}
		}
	}
	tri->End();
}

// every frame, from HUD_DrawTransparentTriangles through zclass_hud.cpp
void ZSkillHud_World( void )
{
	const float now = gEngfuncs.GetClientTime();
	cl_entity_t *local = gEngfuncs.GetLocalPlayer();

	ZSkill_OwnEffects();
	if( !local || !ZSkill_Load( ))
		return;

	gEngfuncs.pfnAngleVectors( v_angles, s_vFwd, s_vRight, s_vUp );
	const int eye = g_iUser1 == OBS_IN_EYE ? g_iUser2 : !g_iUser1 && !CL_IsThirdPerson() ? local->index : 0;

	for( int i = 1; i <= MAX_PLAYERS; i++ )
	{
		cl_entity_t *ent = gEngfuncs.GetEntityByIndex( i );
		const bool seen = ent && ent->player && ( i == local->index || ent->curstate.messagenum >= local->curstate.messagenum );
		if( !ent )
			continue;

		const float shield = ZSkill_Active( i, ZSKILL_SHIELD, now ), heal = ZSkill_Active( i, ZSKILL_HEAL, now );
		if( seen && i != eye && ( shield > 0.0f || heal > 0.0f ))
		{
			ZK_Begin( kRenderTransAdd );
			if( shield > 0.0f )
				ZSkill_DrawShield( ent->origin, now, shield );
			for( int k = 0; k < 8 && heal > 0.0f; k++ )
			{
				const float t = fmodf( now * 0.8f + k * 0.29f, 1.0f ), a = k * 2.4f + now;
				ZK_Color( s_green, heal * sinf( t * ZK_PI ));
				ZK_Billboard( ZK_I_HEAL, ent->origin + Vector( cosf( a ) * 22.0f, sinf( a ) * 22.0f, -34.0f + 84.0f * t ), 5.0f, 0.0f );
			}
			ZK_End();
		}

		const float jump = now - s_fx[i][ZSKILL_JUMP].start;
		if( now < s_fx[i][ZSKILL_JUMP].end && jump >= 0.0f )
		{
			const float t = jump / 0.4f, r = 14.0f + 30.0f * t;
			const Vector p = s_fx[i][ZSKILL_JUMP].pos + Vector( 0.0f, 0.0f, -34.0f );
			float u0, v0, u1, v1;
			ZK_Begin( kRenderTransAdd );
			ZK_UV( ZK_RING, &u0, &v0, &u1, &v1 );
			ZK_Color( s_white, 0.7f * ( 1.0f - t ));
			gEngfuncs.pTriAPI->Begin( TRI_QUADS );
			gEngfuncs.pTriAPI->TexCoord2f( u0, v0 ); gEngfuncs.pTriAPI->Vertex3f( p.x - r, p.y - r, p.z );
			gEngfuncs.pTriAPI->TexCoord2f( u0, v1 ); gEngfuncs.pTriAPI->Vertex3f( p.x - r, p.y + r, p.z );
			gEngfuncs.pTriAPI->TexCoord2f( u1, v1 ); gEngfuncs.pTriAPI->Vertex3f( p.x + r, p.y + r, p.z );
			gEngfuncs.pTriAPI->TexCoord2f( u1, v0 ); gEngfuncs.pTriAPI->Vertex3f( p.x + r, p.y - r, p.z );
			gEngfuncs.pTriAPI->End();
			ZK_End();
		}

		for( int skill = ZSKILL_WHIP; skill <= ZSKILL_DRAG; skill += ZSKILL_DRAG - ZSKILL_WHIP )
		{
			const float left = s_fx[i][skill].end - now, age = now - s_fx[i][skill].start;
			if( left <= 0.0f || age < 0.0f || ( !seen && i != eye ))
				continue;
			// from the claws of the zombie to the human or the wall
			Vector a = i == eye ? Vector( v_origin ) + s_vFwd * 26.0f + s_vRight * 7.0f - s_vUp * 9.0f : ent->origin + Vector( 0.0f, 0.0f, 12.0f );
			Vector b = s_fx[i][skill].pos;
			const int t = s_fx[i][skill].target;
			cl_entity_t *hit = t ? gEngfuncs.GetEntityByIndex( t ) : NULL;
			if( hit && t == eye )
				b = Vector( v_origin ) - s_vUp * 14.0f + s_vFwd * 20.0f;
			else if( hit && ( t == local->index || hit->curstate.messagenum >= local->curstate.messagenum ))
				b = hit->origin + Vector( 0.0f, 0.0f, 6.0f );

			const bool whip = skill == ZSKILL_WHIP;
			const zkcolor_t outer = { whip ? 1.0f : 0.55f, whip ? 0.45f : 0.15f, whip ? 0.10f : 1.0f }, inner = { 1.0f, whip ? 0.92f : 0.80f, whip ? 0.65f : 1.0f };
			const float fade = min( 1.0f, left / 0.25f ), out = min( 1.0f, age / 0.08f );
			b = a + ( b - a ) * out;
			ZK_Begin( kRenderTransAdd );
			// a line that trembles: 12 pieces
			const Vector way = b - a;
			const float len = way.Length();
			Vector side = CrossProduct( way, Vector( 0.0f, 0.0f, 1.0f )), last = a;
			side = side.Length() > 0.01f ? side.Normalize() : Vector( 1.0f, 0.0f, 0.0f );
			for( int k = 1; k <= 12; k++ )
			{
				const float f = k / 12.0f, amp = min( 9.0f, len * 0.03f ) * sinf( f * ZK_PI ) * sinf( now * ( whip ? 60.0f : 18.0f ) + k * 1.7f );
				const Vector p = a + way * f + side * amp + Vector( 0.0f, 0.0f, amp * 0.6f );
				ZK_Beam( last, p, whip ? 11.0f : 9.0f, outer, 0.85f * fade );
				ZK_Beam( last, p, 3.2f, inner, fade );
				last = p;
			}
			ZK_Color( outer, 0.9f * fade );
			ZK_Billboard( ZK_PUFF, b, whip ? 26.0f : 16.0f, now * 3.0f );
			ZK_Color( inner, 0.9f * fade );
			ZK_Billboard( ZK_PUFF, b, whip ? 12.0f : 8.0f, -now * 3.0f );
			ZK_End();
		}
	}

	ZSkill_DrawSmoke( now );
}
