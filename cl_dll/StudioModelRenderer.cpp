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

// Big thanks to Chicken Fortress developers
// for this code.
#include <assert.h>
#include "hud.h"
#include "cl_util.h"
#include "const.h"
#include "com_model.h"
#include "studio.h"
#include "entity_state.h"
#include "cl_entity.h"
#include "dlight.h"
#include "triangleapi.h"

#include <stdio.h>
#include <string.h>
#include <memory.h>
#include <math.h>
#include <ctype.h>

#include "studio_util.h"
#include "r_studioint.h"

#include "StudioModelRenderer.h"
#include "GameStudioModelRenderer.h"

#include "event_api.h"
#include "pm_defs.h"
#include "pm_shared.h" // OBS_IN_EYE

#include "com_weapons.h"
#include "ragdoll.h"

extern CGameStudioModelRenderer g_StudioRenderer;
extern engine_studio_api_t IEngineStudio;
typedef struct pmtrace_s pmtrace_t;

// ---- view model hands: file naming and console commands ----
// index 0 -> models/hand/v_hand.mdl, index N -> models/hand/v_hand_N.mdl
#define VIEWHAND_DIR "models/hand/"
#define VIEWHAND_MAX 20 // highest index tried by viewhand_next / viewhand_prev / viewhand_list

static void ViewHandPath(int index, char *out, size_t size)
{
	if( index <= 0 )
		snprintf( out, size, VIEWHAND_DIR "v_hand.mdl" );
	else
		snprintf( out, size, VIEWHAND_DIR "v_hand_%d.mdl", index );
}

static bool ViewHandFileExists(int index)
{
	char path[64];

	ViewHandPath( index, path, sizeof( path ) );

	byte *file = (byte *)gEngfuncs.COM_LoadFile( path, 5, NULL );

	if( !file )
		return false;

	gEngfuncs.COM_FreeFile( file );
	return true;
}

static void Cmd_ViewHandNext(void) { g_StudioRenderer.ViewHandCycle( 1 ); }
static void Cmd_ViewHandPrev(void) { g_StudioRenderer.ViewHandCycle( -1 ); }
static void Cmd_ViewHandList(void) { g_StudioRenderer.ViewHandList(); }


// ---- external model textures (CSBTE style) ----
// Some models (CSBTE, CSO ports) keep only a tiny placeholder in the .mdl and expect
// the real picture in the game files. For every such texture ("#..." name or a tiny
// placeholder of 64 pixels or less) of a studio model we look for
//   models/texture/<model name>/<texture name>.bmp|.tga|.png
//   models/texture/<texture name>.bmp|.tga|.png
// and for names like "#256256hand" (# + width + height + name) also the short name (hand).
// The size coded in the name (or the picture's own size for placeholders) is used for the
// texture coordinates.
//
// Pictures are loaded once and shared by every model that uses them.
// State kept in the unused end of the texture name:
//   name[56..59] engine texture of the placeholder, name[60] 1 = the model has a real picture
//   of its own, name[61] 'E' = external texture, 'M' / 'F' = male / female hand,
//   name[62] generation it was set up for, name[63] EXTTEX_MARK once checked.
#define EXTTEX_DIR      "models/texture/"
#define EXTTEX_MARK     0x7F
#define EXTTEX_OFS_ORIG 56
#define EXTTEX_OFS_OWN  60
#define EXTTEX_OFS_KIND 61
#define EXTTEX_OFS_GEN  62
#define EXTTEX_OFS_MARK 63

static cvar_t *s_pCvarExtTextures = NULL;
static cvar_t *s_pCvarKnifeSkin = NULL;    // models/knife/v_knife_<n>.mdl
static cvar_t *s_pCvarKnifePreview = NULL;
static model_t *StudioKnifeSkin( void );
static void StudioLoadGunSkins( void );     // [gunskin]
static void StudioInitGunSkins( void );
static int s_iKnifeSkin = 0;        // skin that was looked for last
static int s_iKnifeSkinP = 0;       // the same for models/knife/p_knife_<n>.mdl
static unsigned char s_extGen = 1; // bumped when a shared picture was freed

// shared pictures we loaded; checked on every map because the engine frees a model's
// textures together with the model, and another model may still use the same picture
struct extLoaded_t { char name[128]; int texnum; };
#define EXTTEX_MAX_LOADED 512
static extLoaded_t s_extLoaded[EXTTEX_MAX_LOADED];
static int s_numExtLoaded = 0;

// Files that do not exist. The engine reads the folders of the game again for every missing
// file, which is slow on a phone, so each one is asked for only once per map.
#define EXTTEX_MAX_MISSING 4096
static unsigned int s_extMissing[EXTTEX_MAX_MISSING][2];
static int s_numExtMissing = 0;

static void ExtTex_Hash( const char *path, unsigned int h[2] )
{
	h[0] = 2166136261u;
	h[1] = 5381u;
	for( ; *path; path++ )
	{
		h[0] = ( h[0] ^ (unsigned char)*path ) * 16777619u;
		h[1] = h[1] * 33u + (unsigned char)*path;
	}
}

static int ExtTex_LoadFile( const char *path )
{
	char name[160];
	snprintf( name, sizeof( name ), "exttex/%s", path );

	int texnum = gRenderAPI.GL_FindTexture( name );
	if( texnum )
		return texnum;

	unsigned int hash[2];
	ExtTex_Hash( path, hash );
	for( int i = 0; i < s_numExtMissing; i++ )
		if( s_extMissing[i][0] == hash[0] && s_extMissing[i][1] == hash[1] )
			return 0;

	int len = 0;
	byte *buf = (byte *)gEngfuncs.COM_LoadFile( path, 5, &len );
	if( !buf )
	{
		if( s_numExtMissing < EXTTEX_MAX_MISSING )
		{
			s_extMissing[s_numExtMissing][0] = hash[0];
			s_extMissing[s_numExtMissing][1] = hash[1];
			s_numExtMissing++;
		}
		return 0;
	}

	texnum = len > 0 ? gRenderAPI.GL_LoadTexture( name, buf, len, 0 ) : 0;
	gEngfuncs.COM_FreeFile( buf );

	if( texnum )
	{
		gEngfuncs.Con_DPrintf( "external texture %s\n", path );
		if( s_numExtLoaded < EXTTEX_MAX_LOADED )
		{
			strncpy( s_extLoaded[s_numExtLoaded].name, name, sizeof( s_extLoaded[0].name ) - 1 );
			s_extLoaded[s_numExtLoaded].name[sizeof( s_extLoaded[0].name ) - 1] = 0;
			s_extLoaded[s_numExtLoaded].texnum = texnum;
			s_numExtLoaded++;
		}
	}
	return texnum;
}

static int ExtTex_LoadAnyExt( const char *pathNoExt )
{
	static const char *exts[] = { ".bmp", ".tga", ".png" };
	for( size_t e = 0; e < sizeof( exts ) / sizeof( exts[0] ); e++ )
	{
		char path[256];
		snprintf( path, sizeof( path ), "%s%s", pathNoExt, exts[e] );
		int texnum = ExtTex_LoadFile( path );
		if( texnum )
			return texnum;
	}
	return 0;
}

static int ExtTex_Find( const char *mdlbase, const char *file )
{
	char p[256];
	snprintf( p, sizeof( p ), EXTTEX_DIR "%s/%s", mdlbase, file );
	int texnum = ExtTex_LoadAnyExt( p );
	if( texnum )
		return texnum;
	snprintf( p, sizeof( p ), EXTTEX_DIR "%s", file );
	return ExtTex_LoadAnyExt( p );
}

// ---- gloves ----
// cl_glove_male / cl_glove_female N: the hand texture #M_S / #F_S of every view model is
// taken from models/texture/hands/#M_S_N.bmp / #F_S_N.bmp. 0 = the usual hands.
// The menu "Gloves" (ui_gloves) sets these two cvars.
#define EXTTEX_GLOVE_DIR EXTTEX_DIR "hands/"

static cvar_t *s_pCvarGlove[2] = { NULL, NULL }; // male, female
static int s_iGlove[2] = { 0, 0 };
static unsigned char s_gloveGen[2] = { 1, 1 }; // generation of the hand textures alone

// 0 = male hand, 1 = female hand, -1 = something else.
// "hand_M_S" is the name used by models that carry their hand picture inside.
static int ExtTex_GloveKind( const char *base )
{
	if( base[0] == '#' ) base++;
	else if( !strnicmp( base, "hand_", 5 )) base += 5;
	if( !stricmp( base, "M_S" )) return 0;
	if( !stricmp( base, "F_S" )) return 1;
	return -1;
}

static int ExtTex_FindGlove( int kind )
{
	if( s_iGlove[kind] <= 0 )
		return 0;
	char p[128];
	snprintf( p, sizeof( p ), EXTTEX_GLOVE_DIR "#%s_%d", kind ? "F_S" : "M_S", s_iGlove[kind] );
	int texnum = ExtTex_LoadAnyExt( p );
	if( texnum )
		return texnum;
	snprintf( p, sizeof( p ), EXTTEX_GLOVE_DIR "%s_%d", kind ? "F_S" : "M_S", s_iGlove[kind] );
	return ExtTex_LoadAnyExt( p );
}

static void ExtTex_NewGeneration( void )
{
	if( ++s_extGen == 0 ) s_extGen = 1;
	for( int i = 0; i < 2; i++ )
		if( ++s_gloveGen[i] == 0 ) s_gloveGen[i] = 1;
}

// another glove was chosen: the textures of this hand are set up again, nothing else
static void ExtTex_CheckGloves( void )
{
	for( int i = 0; i < 2; i++ )
	{
		const int n = s_pCvarGlove[i] ? (int)s_pCvarGlove[i]->value : 0;
		if( n != s_iGlove[i] )
		{
			s_iGlove[i] = n;
			if( ++s_gloveGen[i] == 0 ) s_gloveGen[i] = 1;
		}
	}
}

static inline bool ExtTex_NeedsWork( const mstudiotexture_t *t )
{
	if( (unsigned char)t->name[EXTTEX_OFS_MARK] != EXTTEX_MARK )
		return strlen( t->name ) < EXTTEX_OFS_ORIG; // long names are never handled
	const char kind = t->name[EXTTEX_OFS_KIND];
	const unsigned char gen = (unsigned char)t->name[EXTTEX_OFS_GEN];
	if( kind == 'M' ) return gen != s_gloveGen[0];
	if( kind == 'F' ) return gen != s_gloveGen[1];
	return kind == 'E' && gen != s_extGen;
}

void StudioCheckExternalTextures( model_t *mod, studiohdr_t *hdr )
{
	if( !mod || !hdr || hdr->numtextures <= 0 || hdr->textureindex <= 0 )
		return;

	if( s_pCvarExtTextures && s_pCvarExtTextures->value == 0.0f )
		return;

	ExtTex_CheckGloves();

	mstudiotexture_t *ptex = (mstudiotexture_t *)((byte *)hdr + hdr->textureindex);

	// quick exit: nothing to do for this model
	bool work = false;
	for( int i = 0; i < hdr->numtextures && !work; i++ )
		work = ExtTex_NeedsWork( &ptex[i] );
	if( !work )
		return;

	// model file name without folder and extension
	char mdlbase[64];
	{
		const char *n = mod->name, *slash = strrchr( n, '/' );
		if( slash ) n = slash + 1;
		strncpy( mdlbase, n, sizeof( mdlbase ) - 1 );
		mdlbase[sizeof( mdlbase ) - 1] = 0;
		char *dot = strrchr( mdlbase, '.' );
		if( dot ) *dot = 0;
	}

	for( int i = 0; i < hdr->numtextures; i++ )
	{
		mstudiotexture_t *t = &ptex[i];

		if( !ExtTex_NeedsWork( t ))
			continue;

		// first look at this texture: is it one that comes from outside?
		if( (unsigned char)t->name[EXTTEX_OFS_MARK] != EXTTEX_MARK )
		{
			memset( t->name + EXTTEX_OFS_ORIG, 0, 64 - EXTTEX_OFS_ORIG );
			char plain[64];
			strncpy( plain, t->name, sizeof( plain ) - 1 );
			plain[sizeof( plain ) - 1] = 0;
			char *ext = strrchr( plain, '.' );
			if( ext ) *ext = 0;
			// only "#..." names, tiny placeholders and hands; colormaps keep their palette
			const bool own = t->name[0] != '#' && t->width * t->height > 64;
			if(( own && ExtTex_GloveKind( plain ) < 0 )
				|| !strnicmp( t->name, "DM_Base", 7 ) || !strnicmp( t->name, "remap", 5 ))
			{
				t->name[EXTTEX_OFS_MARK] = (char)EXTTEX_MARK;
				continue;
			}
			memcpy( t->name + EXTTEX_OFS_ORIG, &t->index, sizeof( int ));
			t->name[EXTTEX_OFS_OWN] = own ? 1 : 0;
			const int hand = ExtTex_GloveKind( plain );
			t->name[EXTTEX_OFS_KIND] = hand < 0 ? 'E' : ( hand ? 'F' : 'M' );
		}

		char base[64];
		strncpy( base, t->name, EXTTEX_OFS_ORIG );
		base[EXTTEX_OFS_ORIG] = 0;
		char *dot = strrchr( base, '.' );
		if( dot ) *dot = 0;

		// "#WWWHHHname": size coded in the name
		int codedW = 0, codedH = 0;
		const char *shortname = base;
		if( base[0] == '#' && strlen( base ) > 7 )
		{
			bool digits = true;
			for( int k = 1; k <= 6; k++ )
				if( base[k] < '0' || base[k] > '9' ) digits = false;
			if( digits )
			{
				codedW = ( base[1] - '0' ) * 100 + ( base[2] - '0' ) * 10 + ( base[3] - '0' );
				codedH = ( base[4] - '0' ) * 100 + ( base[5] - '0' ) * 10 + ( base[6] - '0' );
				shortname = base + 7;
			}
		}

		int texnum = 0;

		const bool hasOwnPicture = t->name[EXTTEX_OFS_OWN] != 0;
		const int gloveKind = ExtTex_GloveKind( base );
		if( gloveKind >= 0 )
		{
			texnum = ExtTex_FindGlove( gloveKind );
			// the hand meshes are made for 512x512 pictures, a glove may have any size
			if( texnum && t->width * t->height <= 64 )
				codedW = codedH = 512;
		}
		if( !texnum && !hasOwnPicture )
			texnum = ExtTex_Find( mdlbase, base );
		if( !texnum && !hasOwnPicture && shortname != base )
			texnum = ExtTex_Find( mdlbase, shortname );

		if( texnum )
		{
			t->index = texnum;

			if( codedW > 0 && codedH > 0 )
			{
				t->width = codedW;
				t->height = codedH;
			}
			else if( t->width * t->height <= 64 ) // placeholder: use the picture's size
			{
				int w = (int)gRenderAPI.RenderGetParm( PARM_TEX_SRC_WIDTH, texnum );
				int h = (int)gRenderAPI.RenderGetParm( PARM_TEX_SRC_HEIGHT, texnum );
				if( w > 0 && h > 0 )
				{
					t->width = w;
					t->height = h;
				}
			}
		}
		else
		{
			if( !hasOwnPicture )
				gEngfuncs.Con_DPrintf( "external texture not found for %s (%s)\n", base, mdlbase );
			// nothing found: back to the texture inside the model
			int orig;
			memcpy( &orig, t->name + EXTTEX_OFS_ORIG, sizeof( int ));
			if( orig )
				t->index = orig;
		}

		t->name[EXTTEX_OFS_GEN] = (char)( gloveKind >= 0 ? s_gloveGen[gloveKind] : s_extGen );
		t->name[EXTTEX_OFS_MARK] = (char)EXTTEX_MARK;
	}
}

// Called while the map is still loading (InitHUD message, after the precache): checks the
// textures of every precached studio model now, so taking out a weapon later doesn't stall.
void StudioPreloadExternalTextures( void )
{
	if( s_pCvarExtTextures && s_pCvarExtTextures->value == 0.0f )
		return;

	s_numExtMissing = 0; // new files may be there now

	// a shared picture freed together with an unloaded model: set everything up again
	bool lost = false;
	for( int i = 0; i < s_numExtLoaded; i++ )
		if( gRenderAPI.GL_FindTexture( s_extLoaded[i].name ) != s_extLoaded[i].texnum )
			lost = true;
	if( lost )
	{
		s_numExtLoaded = 0;
		ExtTex_NewGeneration();
	}

	int models = 0;
	for( int i = 1; i < 1024; i++ ) // the engine checks the range, NULL past the last one
	{
		model_t *mod = IEngineStudio.GetModelByIndex( i );
		if( !mod || mod->type != mod_studio || !mod->name[0] )
			continue;

		studiohdr_t *hdr = (studiohdr_t *)IEngineStudio.Mod_Extradata( mod );
		if( !hdr )
			continue;

		StudioCheckExternalTextures( mod, hdr );
		models++;
	}

	// the chosen knife skin is loaded now, not when the knife is taken out
	s_iKnifeSkin = 0;
	s_iKnifeSkinP = 0;
	model_t *knife = StudioKnifeSkin();
	if( knife )
		StudioCheckExternalTextures( knife, (studiohdr_t *)IEngineStudio.Mod_Extradata( knife ));

	// [gunskin] and the chosen gun skins
	StudioLoadGunSkins();

	// hands of cl_viewhand as well
	model_t *hand = g_StudioRenderer.StudioGetViewHandModel();
	if( hand )
		StudioCheckExternalTextures( hand, (studiohdr_t *)IEngineStudio.Mod_Extradata( hand ));

	gEngfuncs.Con_DPrintf( "external textures: checked %d models\n", models );
}

// ---- male / female hands in view models (CSBTE / CSO style) ----
// Such v_ models have a body part with "hand" in its name and two (or more) sub models,
// e.g. "f_ak47_Male_hand_Low" and "f_p90_Female_hand_Low". The weapon code always sends
// an even body value, so the first (male) one is drawn; cl_hand_female picks the hands.
static cvar_t *s_pCvarHandFemale = NULL;
// cl_hand_auto 1: the character picks the hands (female characters *_w -> female hands),
// cl_hand_female is used only with cl_hand_auto 0
static cvar_t *s_pCvarHandAuto = NULL;

static bool StrHasNoCase( const char *s, const char *sub )
{
	size_t n = strlen( sub );
	for( ; *s; s++ )
		if( !strnicmp( s, sub, n ))
			return true;
	return false;
}

static bool HandNameIsFemale( const char *name )
{
	return StrHasNoCase( name, "female" ) || StrHasNoCase( name, "girl" ) || StrHasNoCase( name, "woman" );
}

// 1 = female hands, 0 = male hands, -1 = leave them as the game sets them.
// cl_hand_auto 1 (default): by the character we look through (model *_w = female),
// cl_hand_auto 0: by cl_hand_female (1 female, 0 male, -1 as the game sets)
void CL_FemaleCharsInit( void ); // female_chars.cpp

static int StudioWantFemaleHands( void )
{
	if( s_pCvarHandAuto && s_pCvarHandAuto->value != 0.0f )
		return CL_ViewPlayerIsFemale() ? 1 : 0;

	if( !s_pCvarHandFemale || s_pCvarHandFemale->value < 0.0f )
		return -1;

	return s_pCvarHandFemale->value != 0.0f ? 1 : 0;
}

// body value with the hand sub model chosen by cl_hand_auto / cl_hand_female
static int StudioHandBody( studiohdr_t *hdr, int body )
{
	if( !hdr )
		return body;

	const int iWant = StudioWantFemaleHands();
	if( iWant < 0 )
		return body;
	const bool female = iWant != 0;

	mstudiobodyparts_t *parts = (mstudiobodyparts_t *)((byte *)hdr + hdr->bodypartindex);

	for( int i = 0; i < hdr->numbodyparts; i++ )
	{
		mstudiobodyparts_t *bp = &parts[i];
		if( bp->nummodels < 2 || bp->base <= 0 || !StrHasNoCase( bp->name, "hand" ))
			continue;

		mstudiomodel_t *models = (mstudiomodel_t *)((byte *)hdr + bp->modelindex);
		int femaleIdx = -1, maleIdx = -1;
		for( int m = 0; m < bp->nummodels; m++ )
		{
			if( HandNameIsFemale( models[m].name ))
			{
				if( femaleIdx < 0 ) femaleIdx = m;
			}
			else if( maleIdx < 0 || StrHasNoCase( models[m].name, "male" ))
			{
				if( maleIdx < 0 || !StrHasNoCase( models[maleIdx].name, "male" ))
					maleIdx = m;
			}
		}
		if( femaleIdx < 0 ) femaleIdx = 1; // names don't say: second one is the female hands
		if( maleIdx < 0 ) maleIdx = 0;

		const int want = female ? femaleIdx : maleIdx;
		const int cur = ( body / bp->base ) % bp->nummodels;
		body += ( want - cur ) * bp->base;
	}
	return body;
}

// ---- separate hands (cl_viewhand) over v_ models that already have their own hands ----
// When a hand model of cl_viewhand is drawn over the weapon, the weapon's own hands are
// hidden, so a v_ model with built-in hands can wear any hand model of models/hand/.
// A mesh of the weapon is hidden when its texture name
//   - has one of the words of cl_viewhand_hidetex (default "hand;arm;glove;finger;sleeve;view_skin"), or
//   - is listed in models/hand/hide_textures.txt:   <v_ model name or *>  <texture name>
// Bones of the hand model take the transform of the weapon bone with the same name, or
// the one named for it in models/hand/bonemap.txt:  "<hand model bone>"  "<weapon bone>"
// Commands: hand_texinfo (textures of the weapon, [hide] = hidden), viewhand_bones
// (which hand bone follows which weapon bone), viewhand_reload (read the two files again).
//   cl_viewhand_hide 1/0 - hide the weapon's own hands while cl_viewhand hands are drawn
static cvar_t *s_pCvarViewHandHide = NULL;
static cvar_t *s_pCvarViewHandHideTex = NULL;

#define VH_BONEMAP_FILE  "models/hand/bonemap.txt"
#define VH_HIDETEX_FILE  "models/hand/hide_textures.txt"
#define VH_MAX_BONEMAP   256
#define VH_MAX_HIDETEX   512
#define VH_MAX_HIDDEN    512

struct vhBoneMap_t { char hand[32]; char weapon[32]; };
struct vhHideTex_t { char model[64]; char tex[64]; };
struct vhHidden_t  { mstudiomesh_t *mesh; int triindex; };

static vhBoneMap_t s_vhBoneMap[VH_MAX_BONEMAP];
static int s_numVhBoneMap = 0;
static vhHideTex_t s_vhHideTex[VH_MAX_HIDETEX];
static int s_numVhHideTex = 0;
static bool s_vhFilesLoaded = false;
static vhHidden_t s_vhHidden[VH_MAX_HIDDEN];
static int s_numVhHidden = 0;

static void VH_Copy( char *dst, const char *src, size_t size )
{
	strncpy( dst, src, size - 1 );
	dst[size - 1] = 0;
}

// file name without folder and extension: "models/v_ak47.mdl" -> "v_ak47"
static void VH_BaseName( const char *in, char *out, size_t size )
{
	const char *s = in;
	for( const char *p = in; *p; p++ )
		if( *p == '/' || *p == '\\' )
			s = p + 1;
	VH_Copy( out, s, size );
	char *dot = strrchr( out, '.' );
	if( dot ) *dot = 0;
}

// texture names equal, ignoring case and the extension (.bmp)
static bool VH_TexNameEq( const char *a, const char *b )
{
	char x[64], y[64];
	VH_BaseName( a, x, sizeof( x ));
	VH_BaseName( b, y, sizeof( y ));
	return !stricmp( x, y );
}

static void VH_LoadFiles( void )
{
	char token[1024];
	s_vhFilesLoaded = true;
	s_numVhBoneMap = s_numVhHideTex = 0;

	char *afile = (char *)gEngfuncs.COM_LoadFile( VH_BONEMAP_FILE, 5, NULL );
	if( afile )
	{
		char *p = afile;
		while( s_numVhBoneMap < VH_MAX_BONEMAP && ( p = gEngfuncs.COM_ParseFile( p, token )) && token[0] )
		{
			vhBoneMap_t *m = &s_vhBoneMap[s_numVhBoneMap];
			VH_Copy( m->hand, token, sizeof( m->hand ));
			if( !( p = gEngfuncs.COM_ParseFile( p, token )) || !token[0] )
				break;
			if( !strcmp( token, "=" ) && ( !( p = gEngfuncs.COM_ParseFile( p, token )) || !token[0] ))
				break; // "a" = "b" is fine too
			VH_Copy( m->weapon, token, sizeof( m->weapon ));
			s_numVhBoneMap++;
		}
		gEngfuncs.COM_FreeFile( afile );
	}

	afile = (char *)gEngfuncs.COM_LoadFile( VH_HIDETEX_FILE, 5, NULL );
	if( afile )
	{
		char *p = afile;
		while( s_numVhHideTex < VH_MAX_HIDETEX && ( p = gEngfuncs.COM_ParseFile( p, token )) && token[0] )
		{
			vhHideTex_t *h = &s_vhHideTex[s_numVhHideTex];
			VH_BaseName( token, h->model, sizeof( h->model ));
			if( !strcmp( token, "*" )) VH_Copy( h->model, "*", sizeof( h->model ));
			if( !( p = gEngfuncs.COM_ParseFile( p, token )) || !token[0] )
				break;
			VH_Copy( h->tex, token, sizeof( h->tex ));
			s_numVhHideTex++;
		}
		gEngfuncs.COM_FreeFile( afile );
	}

	gEngfuncs.Con_DPrintf( "viewhand: %d bone names in " VH_BONEMAP_FILE ", %d textures in " VH_HIDETEX_FILE "\n",
		s_numVhBoneMap, s_numVhHideTex );
}

// index of the weapon bone that a hand bone follows, or -1
static int VH_FindWeaponBone( const char *handBone, int numBones, const char (*names)[32] )
{
	if( !s_vhFilesLoaded )
		VH_LoadFiles();

	for( int m = 0; m < s_numVhBoneMap; m++ )
	{
		if( stricmp( s_vhBoneMap[m].hand, handBone ))
			continue;
		for( int j = 0; j < numBones; j++ )
			if( !stricmp( s_vhBoneMap[m].weapon, names[j] ))
				return j;
	}
	for( int j = 0; j < numBones; j++ )
		if( !stricmp( handBone, names[j] ))
			return j;
	return -1;
}

// a hand model is only drawn on weapons that have at least half of its bones
static bool VH_HandFitsWeapon( studiohdr_t *hand, int numBones, const char (*names)[32], int *pMatched = NULL )
{
	mstudiobone_t *pbones = (mstudiobone_t *)((byte *)hand + hand->boneindex);
	int matched = 0;
	for( int i = 0; i < hand->numbones; i++ )
		if( VH_FindWeaponBone( pbones[i].name, numBones, names ) >= 0 )
			matched++;
	if( pMatched ) *pMatched = matched;
	return matched > 0 && matched * 2 >= hand->numbones;
}

static bool VH_TexIsHand( const char *mdlbase, const char *texname )
{
	for( int i = 0; i < s_numVhHideTex; i++ )
	{
		if( strcmp( s_vhHideTex[i].model, "*" ) && stricmp( s_vhHideTex[i].model, mdlbase ))
			continue;
		if( VH_TexNameEq( s_vhHideTex[i].tex, texname ))
			return true;
	}

	const char *words = s_pCvarViewHandHideTex ? s_pCvarViewHandHideTex->string : "";
	while( words && *words )
	{
		char word[64];
		size_t n = 0;
		while( *words && strchr( ";, ", *words )) words++;
		while( *words && !strchr( ";, ", *words ))
		{
			if( n < sizeof( word ) - 1 ) word[n++] = *words;
			words++;
		}
		word[n] = 0;
		if( n && StrHasNoCase( texname, word ))
			return true;
	}
	return false;
}

// texture name as the model has it (without the state kept at the end of the name)
static void VH_TexName( const mstudiotexture_t *ptex, char *out )
{
	strncpy( out, ptex->name, EXTTEX_OFS_ORIG );
	out[EXTTEX_OFS_ORIG] = 0;
}

// Hides the weapon's hand meshes until VH_ShowMeshes: their triangle list is pointed at
// the end mark of the same list, so the mesh draws nothing (normals and the rest stay).
static void VH_HideMeshes( model_t *mod, studiohdr_t *hdr, int skin )
{
	s_numVhHidden = 0;
	if( !hdr || hdr->numtextures <= 0 || hdr->textureindex <= 0 || hdr->numskinref <= 0 )
		return; // textures in a separate T.mdl: names unknown
	if( !s_vhFilesLoaded )
		VH_LoadFiles();

	char mdlbase[64];
	VH_BaseName( mod ? mod->name : hdr->name, mdlbase, sizeof( mdlbase ));

	mstudiotexture_t *ptex = (mstudiotexture_t *)((byte *)hdr + hdr->textureindex);
	short *pskinref = (short *)((byte *)hdr + hdr->skinindex);
	if( skin > 0 && skin < hdr->numskinfamilies )
		pskinref += skin * hdr->numskinref;

	mstudiobodyparts_t *parts = (mstudiobodyparts_t *)((byte *)hdr + hdr->bodypartindex);
	for( int b = 0; b < hdr->numbodyparts; b++ )
	{
		mstudiomodel_t *models = (mstudiomodel_t *)((byte *)hdr + parts[b].modelindex);
		for( int m = 0; m < parts[b].nummodels; m++ )
		{
			mstudiomesh_t *meshes = (mstudiomesh_t *)((byte *)hdr + models[m].meshindex);
			for( int k = 0; k < models[m].nummesh; k++ )
			{
				mstudiomesh_t *mesh = &meshes[k];
				if( mesh->skinref < 0 || mesh->skinref >= hdr->numskinref )
					continue;
				const int t = pskinref[mesh->skinref];
				if( t < 0 || t >= hdr->numtextures )
					continue;

				char tex[EXTTEX_OFS_ORIG + 1];
				VH_TexName( &ptex[t], tex );
				if( !VH_TexIsHand( mdlbase, tex ) || s_numVhHidden >= VH_MAX_HIDDEN )
					continue;

				// walk the triangle commands to the 0 that ends them
				short *cmd = (short *)((byte *)hdr + mesh->triindex);
				int n;
				while(( n = *cmd++ ) != 0 )
				{
					if( n < 0 ) n = -n;
					cmd += n * 4;
				}
				s_vhHidden[s_numVhHidden].mesh = mesh;
				s_vhHidden[s_numVhHidden].triindex = mesh->triindex;
				s_numVhHidden++;
				mesh->triindex = (int)((byte *)( cmd - 1 ) - (byte *)hdr );
			}
		}
	}
}

static void VH_ShowMeshes( void )
{
	for( int i = 0; i < s_numVhHidden; i++ )
		s_vhHidden[i].mesh->triindex = s_vhHidden[i].triindex;
	s_numVhHidden = 0;
}

static void Cmd_ViewHandReload( void )
{
	VH_LoadFiles();
	gEngfuncs.Con_Printf( "viewhand: %d bone names, %d hidden textures read\n", s_numVhBoneMap, s_numVhHideTex );
}

// console: viewhand_bones -- which weapon bone every bone of the hand model follows
static void Cmd_ViewHandBones( void )
{
	cl_entity_t *vm = gEngfuncs.GetViewModel();
	model_t *wmod = vm ? vm->model : NULL;
	studiohdr_t *whdr = wmod ? (studiohdr_t *)IEngineStudio.Mod_Extradata( wmod ) : NULL;
	model_t *hmod = g_StudioRenderer.StudioGetViewHandModel();
	studiohdr_t *hhdr = hmod ? (studiohdr_t *)IEngineStudio.Mod_Extradata( hmod ) : NULL;
	if( !whdr || !hhdr )
	{
		gEngfuncs.Con_Printf( "viewhand_bones: %s\n", !whdr ? "no view model" : "no hand model (cl_viewhand)" );
		return;
	}

	static char names[MAXSTUDIOBONES][32];
	mstudiobone_t *wb = (mstudiobone_t *)((byte *)whdr + whdr->boneindex);
	const int nw = whdr->numbones < MAXSTUDIOBONES ? whdr->numbones : MAXSTUDIOBONES;
	for( int j = 0; j < nw; j++ )
		VH_Copy( names[j], wb[j].name, sizeof( names[j] ));

	gEngfuncs.Con_Printf( "hand %s (%d bones) on %s (%d bones):\n", hmod->name, hhdr->numbones, wmod->name, nw );
	mstudiobone_t *hb = (mstudiobone_t *)((byte *)hhdr + hhdr->boneindex);
	for( int i = 0; i < hhdr->numbones; i++ )
	{
		const int j = VH_FindWeaponBone( hb[i].name, nw, names );
		gEngfuncs.Con_Printf( "  %-28s -> %s\n", hb[i].name, j >= 0 ? names[j] : "(not found: rest pose)" );
	}
	int matched = 0;
	const bool fits = VH_HandFitsWeapon( hhdr, nw, names, &matched );
	gEngfuncs.Con_Printf( "%d of %d bones found: %s\n", matched, hhdr->numbones,
		fits ? "hands are drawn on this weapon" : "too few, hands are NOT drawn (add names to " VH_BONEMAP_FILE ")" );
	gEngfuncs.Con_Printf( "weapon bones:" );
	for( int j = 0; j < nw; j++ )
		gEngfuncs.Con_Printf( "%s\"%s\"", j ? ", " : " ", names[j] );
	gEngfuncs.Con_Printf( "\n" );
}

// console: hand_texinfo -- textures of the weapon in your hands and what was used for them
static void Cmd_HandTexInfo( void )
{
	cl_entity_t *vm = gEngfuncs.GetViewModel();
	model_t *mod = vm ? vm->model : NULL;
	studiohdr_t *hdr = mod ? (studiohdr_t *)IEngineStudio.Mod_Extradata( mod ) : NULL;
	if( !hdr || hdr->numtextures <= 0 )
	{
		gEngfuncs.Con_Printf( "hand_texinfo: no view model\n" );
		return;
	}
	gEngfuncs.Con_Printf( "%s: %d textures\n", mod->name, hdr->numtextures );
	if( !s_vhFilesLoaded )
		VH_LoadFiles();
	char mdlbase[64];
	VH_BaseName( mod->name, mdlbase, sizeof( mdlbase ));
	mstudiotexture_t *ptex = (mstudiotexture_t *)((byte *)hdr + hdr->textureindex);
	for( int i = 0; i < hdr->numtextures; i++ )
	{
		char base[64];
		strncpy( base, ptex[i].name, EXTTEX_OFS_ORIG );
		base[EXTTEX_OFS_ORIG] = 0;
		gEngfuncs.Con_Printf( "  %-36s %dx%d  %s%s\n", base, ptex[i].width, ptex[i].height,
			ptex[i].name[EXTTEX_OFS_KIND] != 0 ? "external" : "in mdl",
			VH_TexIsHand( mdlbase, base ) ? "  [hide]" : "" );
	}
	gEngfuncs.Con_Printf( "[hide] = hidden while cl_viewhand hands are drawn (cl_viewhand_hidetex, " VH_HIDETEX_FILE ")\n" );
}

void CStudioModelRenderer::Init(void)
{
	m_pCvarHiModels = IEngineStudio.GetCvar("cl_himodels");
	m_pCvarDeveloper = IEngineStudio.GetCvar("developer");
	m_pCvarDrawEntities = IEngineStudio.GetCvar("r_drawentities");
	m_pCvarShadows = CVAR_CREATE("cl_shadows", "1", FCVAR_ARCHIVE );

	m_pCvarViewHand = CVAR_CREATE("cl_viewhand", "0", FCVAR_ARCHIVE );
	s_pCvarExtTextures = CVAR_CREATE("cl_exttextures", "1", FCVAR_ARCHIVE ); // models/texture/ pictures for models
	s_pCvarGlove[0] = CVAR_CREATE("cl_glove_male", "0", FCVAR_ARCHIVE );   // models/texture/hands/#M_S_<n>, 0 = usual hands
	s_pCvarGlove[1] = CVAR_CREATE("cl_glove_female", "0", FCVAR_ARCHIVE ); // models/texture/hands/#F_S_<n>
	s_pCvarKnifeSkin = CVAR_CREATE("cl_knife_skin", "0", FCVAR_ARCHIVE );  // models/knife/v_knife_<n>.mdl, 0 = usual knife
	s_pCvarKnifePreview = CVAR_CREATE("_cl_knife_preview", "0", 0 );      // set by the menu
	StudioInitGunSkins(); // [gunskin] cl_skin_ak47 ...
	s_pCvarHandFemale = CVAR_CREATE("cl_hand_female", "0", FCVAR_ARCHIVE );  // 0 male hands, 1 female hands, -1 as the game sets
	s_pCvarViewHandHide = CVAR_CREATE("cl_viewhand_hide", "1", FCVAR_ARCHIVE ); // hide the weapon's own hands under cl_viewhand hands
	s_pCvarViewHandHideTex = CVAR_CREATE("cl_viewhand_hidetex", "hand;arm;glove;finger;sleeve;view_skin", FCVAR_ARCHIVE ); // words of hand texture names
	s_pCvarHandAuto = CVAR_CREATE("cl_hand_auto", "1", FCVAR_ARCHIVE );      // 1 hands by character (*_w = female), 0 use cl_hand_female
	static bool bHandInfoCmd = false;
	if( !bHandInfoCmd )
	{
		bHandInfoCmd = true;
		gEngfuncs.pfnAddCommand( "hand_texinfo", Cmd_HandTexInfo );
		CL_FemaleCharsInit(); // female_info (female_chars.cpp)
	}

	static bool bViewHandCmds = false;

	if( !bViewHandCmds )
	{
		bViewHandCmds = true;
		gEngfuncs.pfnAddCommand( "viewhand_next", Cmd_ViewHandNext );
		gEngfuncs.pfnAddCommand( "viewhand_prev", Cmd_ViewHandPrev );
		gEngfuncs.pfnAddCommand( "viewhand_list", Cmd_ViewHandList );
		gEngfuncs.pfnAddCommand( "viewhand_bones", Cmd_ViewHandBones );
		gEngfuncs.pfnAddCommand( "viewhand_reload", Cmd_ViewHandReload );
	}
#ifndef NDEBUG
	m_pCvarDebug = CVAR_CREATE( "r_smr_debug", "0", 0 );
#endif
	m_pChromeSprite = IEngineStudio.GetChromeSprite();

	IEngineStudio.GetModelCounters(&m_pStudioModelCount, &m_pModelsDrawn);

	m_pbonetransform = (float (*)[MAXSTUDIOBONES][3][4])IEngineStudio.StudioGetBoneTransform();
	m_plighttransform = (float (*)[MAXSTUDIOBONES][3][4])IEngineStudio.StudioGetLightTransform();
	m_paliastransform = (float (*)[3][4])IEngineStudio.StudioGetAliasTransform();
	m_protationmatrix = (float (*)[3][4])IEngineStudio.StudioGetRotationMatrix();
}

CStudioModelRenderer::CStudioModelRenderer(void)
{
	m_fDoInterp = 1;
	m_fGaitEstimation = 1;
	m_pCurrentEntity = NULL;
	m_pCvarHiModels = NULL;
	m_pCvarDeveloper = NULL;
	m_pCvarDrawEntities = NULL;
	m_pChromeSprite = NULL;
	m_pStudioModelCount = NULL;
	m_pModelsDrawn = NULL;
	m_protationmatrix = NULL;
	m_paliastransform = NULL;
	m_pbonetransform = NULL;
	m_plighttransform = NULL;
	m_pStudioHeader = NULL;
	m_pBodyPart = NULL;
	m_pSubModel = NULL;
	m_pPlayerInfo = NULL;
	m_pRenderModel = NULL;
	m_iShadowSprite = 0;
	m_pCvarViewHand = NULL;
	m_pHandModel = NULL;
	m_szHandName[0] = 0;
	m_szHandLevel[0] = 0;
}

CStudioModelRenderer::~CStudioModelRenderer(void)
{
}

void CStudioModelRenderer::StudioCalcBoneAdj(float dadt, float *adj, const byte *pcontroller1, const byte *pcontroller2, byte mouthopen)
{
	int i, j;
	float value;
	mstudiobonecontroller_t *pbonecontroller;

	pbonecontroller = (mstudiobonecontroller_t *)((byte *)m_pStudioHeader + m_pStudioHeader->bonecontrollerindex);

	for (j = 0; j < m_pStudioHeader->numbonecontrollers; j++)
	{
		i = pbonecontroller[j].index;

		if (i <= 3)
		{
			if (pbonecontroller[j].type & STUDIO_RLOOP)
			{
				if (abs(pcontroller1[i] - pcontroller2[i]) > 128)
				{
					int a, b;
					a = (pcontroller1[j] + 128) % 256;
					b = (pcontroller2[j] + 128) % 256;
					value = ((a * dadt) + (b * (1 - dadt)) - 128) * (360.0 / 256.0) + pbonecontroller[j].start;
				}
				else
				{
					value = ((pcontroller1[i] * dadt + (pcontroller2[i]) * (1.0 - dadt))) * (360.0 / 256.0) + pbonecontroller[j].start;
				}
			}
			else
			{
				value = (pcontroller1[i] * dadt + pcontroller2[i] * (1.0 - dadt)) / 255.0;

				if (value < 0)
					value = 0;

				if (value > 1.0)
					value = 1.0;

				value = (1.0 - value) * pbonecontroller[j].start + value * pbonecontroller[j].end;
			}
		}
		else
		{
			value = mouthopen / 64.0;

			if (value > 1.0)
				value = 1.0;

			value = (1.0 - value) * pbonecontroller[j].start + value * pbonecontroller[j].end;
		}

		switch (pbonecontroller[j].type & STUDIO_TYPES)
		{
			case STUDIO_XR:
			case STUDIO_YR:
			case STUDIO_ZR:
			{
				adj[j] = value * (M_PI / 180.0);
				break;
			}
			case STUDIO_X:
			case STUDIO_Y:
			case STUDIO_Z:
			{
				adj[j] = value;
				break;
			}
		}
	}
}

void CStudioModelRenderer::StudioCalcBoneQuaterion(int frame, float s, mstudiobone_t *pbone, mstudioanim_t *panim, float *adj, float *q)
{
	int j, k;
	vec4_t q1, q2;
	vec3_t angle1, angle2;
	mstudioanimvalue_t *panimvalue;

	for (j = 0; j < 3; j++)
	{
		if (panim->offset[j + 3] == 0)
		{
			angle2[j] = angle1[j] = pbone->value[j + 3];
		}
		else
		{
			panimvalue = (mstudioanimvalue_t *)((byte *)panim + panim->offset[j + 3]);
			k = frame;

			if (panimvalue->num.total < panimvalue->num.valid)
				k = 0;

			while (panimvalue->num.total <= k)
			{
				k -= panimvalue->num.total;
				panimvalue += panimvalue->num.valid + 1;

				if (panimvalue->num.total < panimvalue->num.valid)
					k = 0;
			}

			if (panimvalue->num.valid > k)
			{
				angle1[j] = panimvalue[k + 1].value;

				if (panimvalue->num.valid > k + 1)
				{
					angle2[j] = panimvalue[k + 2].value;
				}
				else
				{
					if (panimvalue->num.total > k + 1)
						angle2[j] = angle1[j];
					else
						angle2[j] = panimvalue[panimvalue->num.valid + 2].value;
				}
			}
			else
			{
				angle1[j] = panimvalue[panimvalue->num.valid].value;

				if (panimvalue->num.total > k + 1)
					angle2[j] = angle1[j];
				else
					angle2[j] = panimvalue[panimvalue->num.valid + 2].value;
			}

			angle1[j] = pbone->value[j + 3] + angle1[j] * pbone->scale[j + 3];
			angle2[j] = pbone->value[j + 3] + angle2[j] * pbone->scale[j + 3];
		}

		if (pbone->bonecontroller[j + 3] != -1)
		{
			angle1[j] += adj[pbone->bonecontroller[j + 3]];
			angle2[j] += adj[pbone->bonecontroller[j + 3]];
		}
	}

	if (!VectorCompare(angle1, angle2))
	{
		AngleQuaternion(angle1, q1);
		AngleQuaternion(angle2, q2);
		QuaternionSlerp(q1, q2, s, q);
	}
	else
	{
		AngleQuaternion(angle1, q);
	}
}

void CStudioModelRenderer::StudioCalcBonePosition(int frame, float s, mstudiobone_t *pbone, mstudioanim_t *panim, float *adj, float *pos)
{
	int j, k;
	mstudioanimvalue_t *panimvalue;

	for (j = 0; j < 3; j++)
	{
		pos[j] = pbone->value[j];

		if (panim->offset[j] != 0)
		{
			panimvalue = (mstudioanimvalue_t *)((byte *)panim + panim->offset[j]);
			k = frame;

			if (panimvalue->num.total < panimvalue->num.valid)
				k = 0;

			while (panimvalue->num.total <= k)
			{
				k -= panimvalue->num.total;
				panimvalue += panimvalue->num.valid + 1;

				if (panimvalue->num.total < panimvalue->num.valid)
					k = 0;
			}

			if (panimvalue->num.valid > k)
			{
				if (panimvalue->num.valid > k + 1)
					pos[j] += (panimvalue[k + 1].value * (1.0 - s) + s * panimvalue[k + 2].value) * pbone->scale[j];
				else
					pos[j] += panimvalue[k + 1].value * pbone->scale[j];
			}
			else
			{
				if (panimvalue->num.total <= k + 1)
					pos[j] += (panimvalue[panimvalue->num.valid].value * (1.0 - s) + s * panimvalue[panimvalue->num.valid + 2].value) * pbone->scale[j];
				else
					pos[j] += panimvalue[panimvalue->num.valid].value * pbone->scale[j];
			}
		}

		if (pbone->bonecontroller[j] != -1 && adj)
			pos[j] += adj[pbone->bonecontroller[j]];
	}
}

void CStudioModelRenderer::StudioSlerpBones(vec4_t q1[], float pos1[][3], vec4_t q2[], float pos2[][3], float s)
{
	int i;
	vec4_t q3;
	float s1;

	if (s < 0)
		s = 0;
	else if (s > 1.0)
		s = 1.0;

	s1 = 1.0 - s;

	for (i = 0; i < m_pStudioHeader->numbones; i++)
	{
		QuaternionSlerp(q1[i], q2[i], s, q3);

		q1[i][0] = q3[0];
		q1[i][1] = q3[1];
		q1[i][2] = q3[2];
		q1[i][3] = q3[3];
		pos1[i][0] = pos1[i][0] * s1 + pos2[i][0] * s;
		pos1[i][1] = pos1[i][1] * s1 + pos2[i][1] * s;
		pos1[i][2] = pos1[i][2] * s1 + pos2[i][2] * s;
	}
}

mstudioanim_t *CStudioModelRenderer::StudioGetAnim(model_t *pSubModel, mstudioseqdesc_t *pseqdesc)
{
	mstudioseqgroup_t *pseqgroup;
	cache_user_t *paSequences;

	pseqgroup = (mstudioseqgroup_t *)((byte *)m_pStudioHeader + m_pStudioHeader->seqgroupindex) + pseqdesc->seqgroup;

	if (pseqdesc->seqgroup == 0)
		return (mstudioanim_t *)((byte *)m_pStudioHeader + pseqdesc->animindex);

	paSequences = (cache_user_t *)pSubModel->submodels;

	if (paSequences == NULL)
	{
		paSequences = (cache_user_t *)IEngineStudio.Mem_Calloc(16, sizeof(cache_user_t));
		pSubModel->submodels = (dmodel_t *)paSequences;
	}

	if (!IEngineStudio.Cache_Check((struct cache_user_s *)&(paSequences[pseqdesc->seqgroup])))
	{
		gEngfuncs.Con_DPrintf("loading %s\n", pseqgroup->name);
		IEngineStudio.LoadCacheFile(pseqgroup->name, (struct cache_user_s *)&paSequences[pseqdesc->seqgroup]);
	}

	return (mstudioanim_t *)((byte *)paSequences[pseqdesc->seqgroup].data + pseqdesc->animindex);
}

void CStudioModelRenderer::StudioPlayerBlend(mstudioseqdesc_t *pseqdesc, int *pBlend, float *pPitch)
{
	*pBlend = (*pPitch * 3);

	if (*pBlend < pseqdesc->blendstart[0])
	{
		*pPitch -= pseqdesc->blendstart[0] / 3.0;
		*pBlend = 0;
	}
	else if (*pBlend > pseqdesc->blendend[0])
	{
		*pPitch -= pseqdesc->blendend[0] / 3.0;
		*pBlend = 255;
	}
	else
	{
		if (pseqdesc->blendend[0] - pseqdesc->blendstart[0] < 0.1)
			*pBlend = 127;
		else
			*pBlend = 255 * (*pBlend - pseqdesc->blendstart[0]) / (pseqdesc->blendend[0] - pseqdesc->blendstart[0]);

		*pPitch = 0;
	}
}

extern float g_vmMotionOfs[3];
extern float g_vmMotionAng[3];

// [zclass] zclass_hud.cpp
bool ZClassHud_IsOpen( void );
bool ZClassHud_Transform( const cl_entity_t *ent, float matrix[3][4] );
void ZClassHud_Light( const cl_entity_t *ent, alight_t *light, const float ( *bones )[3][4], int numbones );

void CStudioModelRenderer::StudioSetUpTransform(int trivial_accept)
{
	int i;
	vec3_t angles;
	vec3_t modelpos;

	VectorCopy(m_pCurrentEntity->origin, modelpos);

	angles[ROLL] = m_pCurrentEntity->curstate.angles[ROLL];
	angles[PITCH] = m_pCurrentEntity->curstate.angles[PITCH];
	angles[YAW] = m_pCurrentEntity->curstate.angles[YAW];

	if (m_pCurrentEntity->curstate.movetype != MOVETYPE_NONE)
	{
		VectorCopy(m_pCurrentEntity->angles, angles);
	}

	angles[PITCH] = -angles[PITCH];

	// CS:GO style bob / sway (see V_CalcViewModelMotion in view.cpp)
	if (m_pCurrentEntity == gEngfuncs.GetViewModel())
	{
		angles[PITCH] += g_vmMotionAng[0];
		angles[YAW] += g_vmMotionAng[1];
		angles[ROLL] += g_vmMotionAng[2];
	}

	AngleMatrix(angles, (*m_protationmatrix));

	if (ZClassHud_Transform(m_pCurrentEntity, (*m_protationmatrix)))
		return; // [zclass] preview of the class panel

	if (!IEngineStudio.IsHardware())
	{
		static float viewmatrix[3][4];

		VectorCopy(m_vRight, viewmatrix[0]);
		VectorCopy(m_vUp, viewmatrix[1]);
		VectorInverse(viewmatrix[1]);
		VectorCopy(m_vNormal, viewmatrix[2]);

		(*m_protationmatrix)[0][3] = modelpos[0] - m_vRenderOrigin[0];
		(*m_protationmatrix)[1][3] = modelpos[1] - m_vRenderOrigin[1];
		(*m_protationmatrix)[2][3] = modelpos[2] - m_vRenderOrigin[2];

		ConcatTransforms(viewmatrix, (*m_protationmatrix), (*m_paliastransform));

		if (trivial_accept)
		{
			for (i = 0; i < 4; i++)
			{
				(*m_paliastransform)[0][i] *= m_fSoftwareXScale * (1.0 / (ZISCALE * 0x10000));
				(*m_paliastransform)[1][i] *= m_fSoftwareYScale * (1.0 / (ZISCALE * 0x10000));
				(*m_paliastransform)[2][i] *= 1.0 / (ZISCALE * 0x10000);
			}
		}
	}

	// user offset of the view model, in the model's own axes
	// (x = forward, y = right, z = up), so it follows the gun when you look up/down
	if (m_pCurrentEntity == gEngfuncs.GetViewModel())
	{
		static cvar_t *vmx = NULL, *vmy = NULL, *vmz = NULL;

		if (!vmx)
		{
			vmx = gEngfuncs.pfnGetCvarPointer("cl_vm_x");
			vmy = gEngfuncs.pfnGetCvarPointer("cl_vm_y");
			vmz = gEngfuncs.pfnGetCvarPointer("cl_vm_z");
		}

		if (vmx && vmy && vmz)
		{
			const float ox = vmx->value + g_vmMotionOfs[0];
			const float oy = -( vmy->value + g_vmMotionOfs[1] ); // model Y axis points left
			const float oz = vmz->value + g_vmMotionOfs[2];

			for (i = 0; i < 3; i++)
			{
				modelpos[i] += ox * (*m_protationmatrix)[i][0]
							 + oy * (*m_protationmatrix)[i][1]
							 + oz * (*m_protationmatrix)[i][2];
			}
		}
	}

	(*m_protationmatrix)[0][3] = modelpos[0];
	(*m_protationmatrix)[1][3] = modelpos[1];
	(*m_protationmatrix)[2][3] = modelpos[2];
}

float CStudioModelRenderer::StudioEstimateInterpolant(void)
{
	float dadt = 1.0;

	if (m_fDoInterp && (m_pCurrentEntity->curstate.animtime >= m_pCurrentEntity->latched.prevanimtime + 0.01))
	{
		dadt = (m_clTime - m_pCurrentEntity->curstate.animtime) / 0.1;

		if (dadt > 2.0)
			dadt = 2.0;
	}

	return dadt;
}

void CStudioModelRenderer::StudioCalcRotations(float pos[][3], vec4_t *q, mstudioseqdesc_t *pseqdesc, mstudioanim_t *panim, float f)
{
	int i;
	int frame;
	mstudiobone_t *pbone;

	float s;
	float adj[MAXSTUDIOCONTROLLERS];
	float dadt;

	if (f > pseqdesc->numframes - 1)
		f = 0;
	else if (f < -0.01)
		f = -0.01;

	frame = (int)f;
	dadt = StudioEstimateInterpolant();
	s = (f - frame);

	pbone = (mstudiobone_t *)((byte *)m_pStudioHeader + m_pStudioHeader->boneindex);

	StudioCalcBoneAdj(dadt, adj, m_pCurrentEntity->curstate.controller, m_pCurrentEntity->latched.prevcontroller, m_pCurrentEntity->mouth.mouthopen);

	for (i = 0; i < m_pStudioHeader->numbones; i++, pbone++, panim++)
	{
		StudioCalcBoneQuaterion(frame, s, pbone, panim, adj, q[i]);
		StudioCalcBonePosition(frame, s, pbone, panim, adj, pos[i]);
	}

	if (pseqdesc->motiontype & STUDIO_X)
		pos[pseqdesc->motionbone][0] = 0.0;

	if (pseqdesc->motiontype & STUDIO_Y)
		pos[pseqdesc->motionbone][1] = 0.0;

	if (pseqdesc->motiontype & STUDIO_Z)
		pos[pseqdesc->motionbone][2] = 0.0;

	s = 0 * ((1.0 - (f - (int)(f))) / (pseqdesc->numframes)) * m_pCurrentEntity->curstate.framerate;

	if (pseqdesc->motiontype & STUDIO_LX)
		pos[pseqdesc->motionbone][0] += s * pseqdesc->linearmovement[0];

	if (pseqdesc->motiontype & STUDIO_LY)
		pos[pseqdesc->motionbone][1] += s * pseqdesc->linearmovement[1];

	if (pseqdesc->motiontype & STUDIO_LZ)
		pos[pseqdesc->motionbone][2] += s * pseqdesc->linearmovement[2];
}

void CStudioModelRenderer::StudioFxTransform(cl_entity_t *ent, float transform[3][4])
{
	switch (ent->curstate.renderfx)
	{
		case kRenderFxDistort:
		case kRenderFxHologram:
		{
			if (Com_RandomLong(0, 49) == 0)
			{
				int axis = Com_RandomLong(0, 1);

				if (axis == 1)
					axis = 2;

				VectorScale( transform[axis], gEngfuncs.pfnRandomFloat(1,1.484), transform[axis] );
			}
			else if (Com_RandomLong(0, 49) == 0)
			{
				float offset;
				int axis = Com_RandomLong(0, 1);

				if (axis == 1)
					axis = 2;

				offset = gEngfuncs.pfnRandomFloat(-10, 10);
				transform[Com_RandomLong(0, 2)][3] += offset;
			}

			break;
		}

		case kRenderFxExplode:
		{
			float scale;

			scale = 1.0 + (m_clTime - ent->curstate.animtime) * 10.0;

			if (scale > 2)
				scale = 2;

			transform[0][1] *= scale;
			transform[1][1] *= scale;
			transform[2][1] *= scale;
			break;
		}
	}
}

float CStudioModelRenderer::StudioEstimateFrame(mstudioseqdesc_t *pseqdesc)
{
	double dfdt, f;

	if (m_fDoInterp)
	{
		if (m_clTime < m_pCurrentEntity->curstate.animtime)
			dfdt = 0;
		else
			dfdt = (m_clTime - m_pCurrentEntity->curstate.animtime) * m_pCurrentEntity->curstate.framerate * pseqdesc->fps;
	}
	else
		dfdt = 0;

	if (pseqdesc->numframes <= 1)
		f = 0;
	else
		f = (m_pCurrentEntity->curstate.frame * (pseqdesc->numframes - 1)) / 256.0;

	f += dfdt;

	if (pseqdesc->flags & STUDIO_LOOPING)
	{
		if (pseqdesc->numframes > 1)
			f -= (int)(f / (pseqdesc->numframes - 1)) * (pseqdesc->numframes - 1);

		if (f < 0)
			f += (pseqdesc->numframes - 1);
	}
	else
	{
		if (f >= pseqdesc->numframes - 1.001)
			f = pseqdesc->numframes - 1.001;

		if (f < 0.0)
			f = 0.0;
	}

	return f;
}

void CStudioModelRenderer::StudioSetupBones(void)
{
	int i;
	double f;

	mstudiobone_t *pbones;
	mstudioseqdesc_t *pseqdesc;
	mstudioanim_t *panim;

	static float pos[MAXSTUDIOBONES][3];
	static vec4_t q[MAXSTUDIOBONES];
	float bonematrix[3][4];

	static float pos2[MAXSTUDIOBONES][3];
	static vec4_t q2[MAXSTUDIOBONES];
	static float pos3[MAXSTUDIOBONES][3];
	static vec4_t q3[MAXSTUDIOBONES];
	static float pos4[MAXSTUDIOBONES][3];
	static vec4_t q4[MAXSTUDIOBONES];

	if( m_pCurrentEntity->curstate.sequence >= m_pStudioHeader->numseq
		|| m_pCurrentEntity->curstate.sequence < 0 )
		m_pCurrentEntity->curstate.sequence = 0;

	pseqdesc = (mstudioseqdesc_t *)((byte *)m_pStudioHeader + m_pStudioHeader->seqindex) + m_pCurrentEntity->curstate.sequence;

	f = StudioEstimateFrame(pseqdesc);
	panim = StudioGetAnim(m_pRenderModel, pseqdesc);

	StudioCalcRotations(pos, q, pseqdesc, panim, f);

	if (pseqdesc->numblends > 1)
	{
		float s;
		float dadt;

		panim += m_pStudioHeader->numbones;
		StudioCalcRotations(pos2, q2, pseqdesc, panim, f);

		dadt = StudioEstimateInterpolant();
		s = (m_pCurrentEntity->curstate.blending[0] * dadt + m_pCurrentEntity->latched.prevblending[0] * (1.0 - dadt)) / 255.0;

		StudioSlerpBones(q, pos, q2, pos2, s);

		if (pseqdesc->numblends == 4)
		{
			panim += m_pStudioHeader->numbones;
			StudioCalcRotations(pos3, q3, pseqdesc, panim, f);

			panim += m_pStudioHeader->numbones;
			StudioCalcRotations(pos4, q4, pseqdesc, panim, f);

			s = (m_pCurrentEntity->curstate.blending[0] * dadt + m_pCurrentEntity->latched.prevblending[0] * (1.0 - dadt)) / 255.0;
			StudioSlerpBones(q3, pos3, q4, pos4, s);

			s = (m_pCurrentEntity->curstate.blending[1] * dadt + m_pCurrentEntity->latched.prevblending[1] * (1.0 - dadt)) / 255.0;
			StudioSlerpBones(q, pos, q3, pos3, s);
		}
	}

	if (m_fDoInterp && m_pCurrentEntity->latched.sequencetime && (m_pCurrentEntity->latched.sequencetime + 0.2 > m_clTime) && (m_pCurrentEntity->latched.prevsequence < m_pStudioHeader->numseq))
	{
		static float pos1b[MAXSTUDIOBONES][3];
		static vec4_t q1b[MAXSTUDIOBONES];
		float s;

		pseqdesc = (mstudioseqdesc_t *)((byte *)m_pStudioHeader + m_pStudioHeader->seqindex) + m_pCurrentEntity->latched.prevsequence;
		panim = StudioGetAnim(m_pRenderModel, pseqdesc);

		StudioCalcRotations(pos1b, q1b, pseqdesc, panim, m_pCurrentEntity->latched.prevframe);

		if (pseqdesc->numblends > 1)
		{
			panim += m_pStudioHeader->numbones;
			StudioCalcRotations(pos2, q2, pseqdesc, panim, m_pCurrentEntity->latched.prevframe);

			s = (m_pCurrentEntity->latched.prevseqblending[0]) / 255.0;
			StudioSlerpBones(q1b, pos1b, q2, pos2, s);

			if (pseqdesc->numblends == 4)
			{
				panim += m_pStudioHeader->numbones;
				StudioCalcRotations(pos3, q3, pseqdesc, panim, m_pCurrentEntity->latched.prevframe);

				panim += m_pStudioHeader->numbones;
				StudioCalcRotations(pos4, q4, pseqdesc, panim, m_pCurrentEntity->latched.prevframe);

				s = (m_pCurrentEntity->latched.prevseqblending[0]) / 255.0;
				StudioSlerpBones(q3, pos3, q4, pos4, s);

				s = (m_pCurrentEntity->latched.prevseqblending[1]) / 255.0;
				StudioSlerpBones(q1b, pos1b, q3, pos3, s);
			}
		}

		s = 1.0 - (m_clTime - m_pCurrentEntity->latched.sequencetime) / 0.2;
		StudioSlerpBones(q, pos, q1b, pos1b, s);
	}
	else
	{
		m_pCurrentEntity->latched.prevframe = f;
	}

	pbones = (mstudiobone_t *)((byte *)m_pStudioHeader + m_pStudioHeader->boneindex);

	if (m_pPlayerInfo && m_pPlayerInfo->gaitsequence != 0)
	{
		pseqdesc = (mstudioseqdesc_t *)((byte *)m_pStudioHeader + m_pStudioHeader->seqindex) + m_pPlayerInfo->gaitsequence;

		panim = StudioGetAnim(m_pRenderModel, pseqdesc);
		StudioCalcRotations(pos2, q2, pseqdesc, panim, m_pPlayerInfo->gaitframe);

		for (i = 0; i < m_pStudioHeader->numbones; i++)
		{
			if (strcmp(pbones[i].name, "Bip01 Spine") == 0)
				break;

			memcpy(pos[i], pos2[i], sizeof( pos[i]));
			memcpy(q[i], q2[i], sizeof( q[i]));
		}
	}

	bool bIsViewModel = gEngfuncs.GetViewModel() == m_pCurrentEntity;

	for (i = 0; i < m_pStudioHeader->numbones; i++)
	{
		QuaternionMatrix(q[i], bonematrix);

		bonematrix[0][3] = pos[i][0];
		bonematrix[1][3] = pos[i][1];
		bonematrix[2][3] = pos[i][2];

		if (pbones[i].parent == -1)
		{
			if (IEngineStudio.IsHardware())
			{
				// i know this looks HORRIBLE but I'm too lazy to simplify this right now
				if( gHUD.cl_righthand && gHUD.cl_righthand->value > 0.0f && bIsViewModel )
				{
					bonematrix[1][0] = -bonematrix[1][0];
					bonematrix[1][1] = -bonematrix[1][1];
					bonematrix[1][2] = -bonematrix[1][2];
					bonematrix[1][3] = -bonematrix[1][3];
				}

				ConcatTransforms((*m_protationmatrix), bonematrix, (*m_pbonetransform)[i]);
				MatrixCopy((*m_pbonetransform)[i], (*m_plighttransform)[i]);
			}
			else
			{
				ConcatTransforms((*m_paliastransform), bonematrix, (*m_pbonetransform)[i]);
				ConcatTransforms((*m_protationmatrix), bonematrix, (*m_plighttransform)[i]);
			}

			StudioFxTransform(m_pCurrentEntity, (*m_pbonetransform)[i]);
		}
		else
		{
			ConcatTransforms((*m_pbonetransform)[pbones[i].parent], bonematrix, (*m_pbonetransform)[i]);
			ConcatTransforms((*m_plighttransform)[pbones[i].parent], bonematrix, (*m_plighttransform)[i]);
		}
	}
}

// the sequences CS player models use when dying (activity DIESIMPLE..DIEVIOLENT, or by name)
bool CStudioModelRenderer::StudioIsDeathSequence(int seq)
{
	if (!m_pStudioHeader || seq < 0 || seq >= m_pStudioHeader->numseq)
		return false;

	mstudioseqdesc_t *pseq = (mstudioseqdesc_t *)((byte *)m_pStudioHeader + m_pStudioHeader->seqindex) + seq;

	if (pseq->activity >= 36 && pseq->activity <= 39)
		return true;

	static const char *names[] = { "death", "die", "head", "gutshot", "chest", "left", "right", "back", "forward" };

	char low[32];
	int i = 0;

	for (; pseq->label[i] && i < 31; i++)
		low[i] = (pseq->label[i] >= 'A' && pseq->label[i] <= 'Z') ? pseq->label[i] + 32 : pseq->label[i];

	low[i] = 0;

	for (int n = 0; n < 9; n++)
	{
		if (n < 2)
		{
			if (strstr(low, names[n]))	// death1, crouch_die, ...
				return true;
		}
		else if (strcmp(low, names[n]) == 0)
			return true;
	}

	return false;
}

void CStudioModelRenderer::StudioRagdollRelease(void)
{
	Ragdoll_Release(m_pCurrentEntity);
}

// playerNum > 0: the entity is a player that is playing a death animation: the ragdoll starts
// right when he dies. playerNum == 0: a corpse entity; it takes over the ragdoll of the player
// that died at the same place (or starts a new one when that player was never drawn).
// The physics are in ragdoll.cpp.
void CStudioModelRenderer::StudioRagdoll(int playerNum)
{
	cl_entity_t *ent = m_pCurrentEntity;

	if (!g_iXash || !ent || !m_pRenderModel || !m_pStudioHeader)
		return;

	const bool isPlayer = playerNum > 0;

	// corpses are temporary entities (index 0) that use a player model
	if (!isPlayer && (ent->index != 0 || strncmp(m_pRenderModel->name, "models/player/", 14) != 0))
		return;

	Ragdoll_Process(ent, isPlayer, m_pStudioHeader, m_pbonetransform, m_plighttransform, m_clTime, m_nFrameCount);
}

void CStudioModelRenderer::StudioSaveBones(void)
{
	int i;

	mstudiobone_t *pbones;
	pbones = (mstudiobone_t *)((byte *)m_pStudioHeader + m_pStudioHeader->boneindex);

	m_nCachedBones = m_pStudioHeader->numbones;

	for (i = 0; i < m_pStudioHeader->numbones; i++)
	{
		strncpy(m_nCachedBoneNames[i], pbones[i].name, 32);
		MatrixCopy((*m_pbonetransform)[i], m_rgCachedBoneTransform[i]);
		MatrixCopy((*m_plighttransform)[i], m_rgCachedLightTransform[i]);
	}

}

void CStudioModelRenderer::StudioMergeBones(model_t *pSubModel)
{
	int i, j;
	double f;

	mstudiobone_t *pbones;
	mstudioseqdesc_t *pseqdesc;
	mstudioanim_t *panim;

	static float pos[MAXSTUDIOBONES][3];
	float bonematrix[3][4];
	static vec4_t q[MAXSTUDIOBONES];

	if( !m_pStudioHeader || !m_pCurrentEntity )
		return;

	if (m_pCurrentEntity->curstate.sequence >= m_pStudioHeader->numseq)
		m_pCurrentEntity->curstate.sequence = 0;

	pseqdesc = (mstudioseqdesc_t *)((byte *)m_pStudioHeader + m_pStudioHeader->seqindex) + m_pCurrentEntity->curstate.sequence;

	f = StudioEstimateFrame(pseqdesc);

	/*if (m_pCurrentEntity->latched.prevframe > f)
	{
	}*/

	panim = StudioGetAnim(pSubModel, pseqdesc);
	StudioCalcRotations(pos, q, pseqdesc, panim, f);

	pbones = (mstudiobone_t *)((byte *)m_pStudioHeader + m_pStudioHeader->boneindex);

	for (i = 0; i < m_pStudioHeader->numbones; i++)
	{
		for (j = 0; j < m_nCachedBones; j++)
		{
			if (stricmp(pbones[i].name, m_nCachedBoneNames[j]) == 0)
			{
				MatrixCopy(m_rgCachedBoneTransform[j], (*m_pbonetransform)[i]);
				MatrixCopy(m_rgCachedLightTransform[j], (*m_plighttransform)[i]);
				break;
			}
		}

		if (j >= m_nCachedBones)
		{
			QuaternionMatrix(q[i], bonematrix);

			bonematrix[0][3] = pos[i][0];
			bonematrix[1][3] = pos[i][1];
			bonematrix[2][3] = pos[i][2];

			if (pbones[i].parent == -1)
			{
				if (IEngineStudio.IsHardware())
				{
					ConcatTransforms((*m_protationmatrix), bonematrix, (*m_pbonetransform)[i]);
					MatrixCopy((*m_pbonetransform)[i], (*m_plighttransform)[i]);
				}
				else
				{
					ConcatTransforms((*m_paliastransform), bonematrix, (*m_pbonetransform)[i]);
					ConcatTransforms((*m_protationmatrix), bonematrix, (*m_plighttransform)[i]);
				}

				StudioFxTransform(m_pCurrentEntity, (*m_pbonetransform)[i]);
			}
			else
			{
				ConcatTransforms((*m_pbonetransform)[pbones[i].parent], bonematrix, (*m_pbonetransform)[i]);
				ConcatTransforms((*m_plighttransform)[pbones[i].parent], bonematrix, (*m_plighttransform)[i]);
			}
		}
	}
}

// is there a female version (..._w.mdl) of a hand file? (checked once per name)
static bool ViewHandFemaleFileExists( const char *path )
{
	struct femaleHand_t { char name[64]; bool exists; };
	static femaleHand_t cache[VIEWHAND_MAX + 2];
	static int numCache = 0;

	for( int i = 0; i < numCache; i++ )
	{
		if( !strcmp( cache[i].name, path ))
			return cache[i].exists;
	}

	byte *file = (byte *)gEngfuncs.COM_LoadFile( path, 5, NULL );
	const bool exists = file != NULL;
	if( file )
		gEngfuncs.COM_FreeFile( file );

	if( numCache < (int)( sizeof( cache ) / sizeof( cache[0] )))
	{
		strncpy( cache[numCache].name, path, sizeof( cache[0].name ) - 1 );
		cache[numCache].name[sizeof( cache[0].name ) - 1] = 0;
		cache[numCache].exists = exists;
		numCache++;
	}

	return exists;
}

// Returns the hand model selected by cl_viewhand, or NULL when it's off (-1) or can't be loaded.
// The lookup is cached, so a missing file is not searched for on every frame.
model_t *CStudioModelRenderer::StudioGetViewHandModel(void)
{
	const int index = m_pCvarViewHand ? (int)m_pCvarViewHand->value : -1;

	if( index < 0 )
	{
		m_pHandModel = NULL;
		m_szHandName[0] = 0;
		return NULL;
	}

	char name[64];
	ViewHandPath( index, name, sizeof( name ) );

	// female characters: models/hand/v_hand_w.mdl (v_hand_N_w.mdl) when that file exists,
	// otherwise the same hand file as the male characters (its male / female sub models
	// are still picked by StudioHandBody)
	if( StudioWantFemaleHands() > 0 )
	{
		char female[64];
		const size_t len = strlen( name );
		snprintf( female, sizeof( female ), "%.*s_w.mdl", (int)( len - 4 ), name );
		if( ViewHandFemaleFileExists( female ))
		{
			strncpy( name, female, sizeof( name ) - 1 );
			name[sizeof( name ) - 1] = 0;
		}
	}

	const char *level = gEngfuncs.pfnGetLevelName();

	if( !level )
		level = "";

	if( strcmp( name, m_szHandName ) != 0 || strcmp( level, m_szHandLevel ) != 0 )
	{
		strncpy( m_szHandName, name, sizeof( m_szHandName ) - 1 );
		m_szHandName[sizeof( m_szHandName ) - 1] = 0;
		strncpy( m_szHandLevel, level, sizeof( m_szHandLevel ) - 1 );
		m_szHandLevel[sizeof( m_szHandLevel ) - 1] = 0;

		m_pHandModel = (model_t *)IEngineStudio.Mod_ForName( name, 0 ); // 0 = don't crash if missing
		s_vhFilesLoaded = false; // read bonemap.txt / hide_textures.txt again (new hand or map)

		if( m_pHandModel && m_pHandModel->type != mod_studio )
			m_pHandModel = NULL;

		// stay quiet about the default hand: it's fine if that file doesn't exist
		if( !m_pHandModel && index != 0 )
			gEngfuncs.Con_Printf( "cl_viewhand: can't load %s\n", name );
	}

	return m_pHandModel;
}

// viewhand_next / viewhand_prev: go to the next/previous hand that exists, wrapping around.
// Index -1 (off) is part of the cycle, so you can also switch the hands off.
void CStudioModelRenderer::ViewHandCycle(int dir)
{
	int current = m_pCvarViewHand ? (int)m_pCvarViewHand->value : -1;
	const int count = VIEWHAND_MAX + 2; // -1 .. VIEWHAND_MAX

	if( current < -1 || current > VIEWHAND_MAX )
		current = -1;

	for( int step = 1; step <= count; step++ )
	{
		int candidate = ( ( current + 1 + dir * step ) % count + count ) % count - 1;

		if( candidate == -1 || ViewHandFileExists( candidate ) )
		{
			gEngfuncs.Cvar_SetValue( "cl_viewhand", (float)candidate );

			if( candidate == -1 )
			{
				gEngfuncs.Con_Printf( "Hands: off\n" );
			}
			else
			{
				char path[64];
				ViewHandPath( candidate, path, sizeof( path ) );
				gEngfuncs.Con_Printf( "Hands: %d (%s)\n", candidate, path );
			}

			return;
		}
	}
}

// viewhand_list: print every hand model that was found
void CStudioModelRenderer::ViewHandList(void)
{
	const int current = m_pCvarViewHand ? (int)m_pCvarViewHand->value : -1;
	int found = 0;

	for( int i = 0; i <= VIEWHAND_MAX; i++ )
	{
		if( !ViewHandFileExists( i ) )
			continue;

		char path[64];
		ViewHandPath( i, path, sizeof( path ) );
		gEngfuncs.Con_Printf( "%s %d: %s\n", i == current ? "*" : " ", i, path );
		found++;
	}

	if( !found )
		gEngfuncs.Con_Printf( "No hand models found in " VIEWHAND_DIR "\n" );

	gEngfuncs.Con_Printf( "Use: cl_viewhand <number>  (-1 = off), viewhand_next, viewhand_prev\n" );
}

// Fills the bone transforms of the hand model: every bone that also exists in the
// weapon model (same name) takes the weapon's animated transform. Bones that only
// the hand model has are posed with frame 0 of its first sequence.
// m_pStudioHeader must already point to the hand model.
void CStudioModelRenderer::StudioMergeBonesFromWeapon(model_t *pHandModel)
{
	static float pos[MAXSTUDIOBONES][3];
	static vec4_t q[MAXSTUDIOBONES];
	float bonematrix[3][4];

	mstudiobone_t *pbones = (mstudiobone_t *)((byte *)m_pStudioHeader + m_pStudioHeader->boneindex);
	mstudioseqdesc_t *pseqdesc = (mstudioseqdesc_t *)((byte *)m_pStudioHeader + m_pStudioHeader->seqindex);
	mstudioanim_t *panim = StudioGetAnim( pHandModel, pseqdesc );

	StudioCalcRotations( pos, q, pseqdesc, panim, 0.0 );

	for( int i = 0; i < m_pStudioHeader->numbones; i++ )
	{
		// same name as a weapon bone, or the weapon bone named for it in models/hand/bonemap.txt
		const int j = VH_FindWeaponBone( pbones[i].name, m_nCachedBones, m_nCachedBoneNames );

		if( j >= 0 )
		{
			MatrixCopy( m_rgCachedBoneTransform[j], (*m_pbonetransform)[i] );
			MatrixCopy( m_rgCachedLightTransform[j], (*m_plighttransform)[i] );
			continue;
		}

		QuaternionMatrix( q[i], bonematrix );

		bonematrix[0][3] = pos[i][0];
		bonematrix[1][3] = pos[i][1];
		bonematrix[2][3] = pos[i][2];

		if( pbones[i].parent == -1 )
		{
			if( IEngineStudio.IsHardware() )
			{
				ConcatTransforms( (*m_protationmatrix), bonematrix, (*m_pbonetransform)[i] );
				MatrixCopy( (*m_pbonetransform)[i], (*m_plighttransform)[i] );
			}
			else
			{
				ConcatTransforms( (*m_paliastransform), bonematrix, (*m_pbonetransform)[i] );
				ConcatTransforms( (*m_protationmatrix), bonematrix, (*m_plighttransform)[i] );
			}
		}
		else
		{
			ConcatTransforms( (*m_pbonetransform)[pbones[i].parent], bonematrix, (*m_pbonetransform)[i] );
			ConcatTransforms( (*m_plighttransform)[pbones[i].parent], bonematrix, (*m_plighttransform)[i] );
		}
	}
}

// Draws the hand model over the weapon view model that was just rendered.
void CStudioModelRenderer::StudioDrawViewHands(float *lightdir)
{
	model_t *pHandModel = StudioGetViewHandModel();

	if( !pHandModel )
		return;

	studiohdr_t *pHandHeader = (studiohdr_t *)IEngineStudio.Mod_Extradata( pHandModel );

	if( !pHandHeader || pHandHeader->numbodyparts == 0 || pHandHeader->numseq == 0 || m_nCachedBones == 0 )
		return;

	StudioCheckExternalTextures( pHandModel, pHandHeader );

	// Only draw hands on weapons that share the arm skeleton. Weapons that don't (for
	// example the stock CS models, which already have their own arms) would get the
	// hands posed at rest in the wrong place, so they are skipped.
	if( !VH_HandFitsWeapon( pHandHeader, m_nCachedBones, m_nCachedBoneNames ))
		return; // less than half of the hand bones found in the weapon (see viewhand_bones)

	model_t *pWeaponModel = m_pRenderModel;
	studiohdr_t *pWeaponHeader = m_pStudioHeader;

	m_pRenderModel = pHandModel;
	m_pStudioHeader = pHandHeader;
	IEngineStudio.StudioSetHeader( pHandHeader );
	IEngineStudio.SetRenderModel( pHandModel );

	StudioMergeBonesFromWeapon( pHandModel );

	// a hand model split from a CSO v_ model keeps its "hands" body part with the male /
	// female sub models: cl_hand_female picks them like on the weapon
	const int iSaveBody = m_pCurrentEntity->curstate.body;
	m_pCurrentEntity->curstate.body = StudioHandBody( pHandHeader, iSaveBody );
	StudioRenderModel( lightdir );
	m_pCurrentEntity->curstate.body = iSaveBody;

	m_pRenderModel = pWeaponModel;
	m_pStudioHeader = pWeaponHeader;
	IEngineStudio.StudioSetHeader( pWeaponHeader );
	IEngineStudio.SetRenderModel( pWeaponModel );
}

// ---- knife skins ----
// cl_knife_skin N: male and female characters hold models/knife/v_knife_N.mdl.
// 0 = the usual knife (v_knife.mdl, female characters v_knife_w.mdl).
static bool s_bKnifeSkinOk = false; // its file is there
static int StudioKnifeNumber( void ); // [gunskin] a skin made for a knife goes with its knife

static model_t *StudioKnifeSkin( void )
{
	const int n = StudioKnifeNumber();
	if( n <= 0 )
		return NULL;

	char path[64];
	snprintf( path, sizeof( path ), "models/knife/v_knife_%d.mdl", n );

	if( n != s_iKnifeSkin )
	{
		s_iKnifeSkin = n;
		byte *file = (byte *)gEngfuncs.COM_LoadFile( path, 5, NULL );
		s_bKnifeSkinOk = file != NULL;
		if( file )
			gEngfuncs.COM_FreeFile( file );
		else
			gEngfuncs.Con_Printf( "knife skin: %s not found, using the usual knife\n", path );
	}
	if( !s_bKnifeSkinOk )
		return NULL;

	// only a lookup after the first time
	model_t *mod = IEngineStudio.Mod_ForName( path, 0 );
	return mod && mod->type == mod_studio ? mod : NULL;
}

// ---- [gunskin] gun skins ----
// Models from outside for every gun: models/skin/<any name>.mdl, listed for the menu "Inventory"
// in models/skin/skin.txt. cl_skin_<gun> = file name without .mdl, 0 = the usual gun.
// Only the usual models/v_<gun>.mdl is replaced, not a model a plugin has set.
// v_name.mdl is seen in the own hands; when p_name.mdl is there too, the own player holds it in
// the third person, and w_name.mdl is seen on the ground when the own player has dropped the gun.
// Nothing is sent to the server, other players see the usual gun.
// Bots carry the usual guns, models from outside and skins made in the game (see below), and a gun keeps its skin when it is dropped and
// picked up: "the skin in every pair of hands". This is only seen on this device.
//
// Skins made in the game (menu "Inventory", button "New skin"): cl_skin_<gun> = @<name>, files in
// models/skin/design/: <name>.txt says which model it is made for and which of its textures are
// changed, <name>_t<n>.png (.tga in the first versions) are the pictures laid over texture n. The .mdl itself stays as it is.
// <name>_p<n>.png and _w<n>.png are the same for its p_ and w_ model. Knives have them as well:
// cl_skin_knife = @<name>, the .txt says for which models/knife/v_knife_<n>.mdl.
#define GUNSKIN_DIR   "models/skin/"
#define GUNSKIN_FILE  48          // the engine keeps 64 characters of a model name

static const char *s_gunNames[] =
{
	"ak47", "m4a1", "awp", "aug", "sg552", "famas", "galil", "scout", "g3sg1", "sg550",
	"m249", "mp5", "p90", "ump45", "mac10", "tmp", "m3", "xm1014",
	"deagle", "usp", "glock18", "p228", "fiveseven", "elite", "knife"
};
#define GUNSKIN_COUNT (int)( sizeof( s_gunNames ) / sizeof( s_gunNames[0] ))
#define GUNSKIN_KNIFE ( GUNSKIN_COUNT - 1 )
// WEAPON_... of the server, the bit in m_iWeaponBits
static const int s_gunIds[GUNSKIN_COUNT] =
{
	28, 22, 18, 8, 27, 15, 14, 3, 24, 13, 20, 19, 30, 12, 7, 23, 21, 5, 26, 16, 17, 1, 11, 10, 29
};

enum { GUNSKIN_UNKNOWN = 0, GUNSKIN_OK, GUNSKIN_BAD };

static cvar_t *s_gunCvar[GUNSKIN_COUNT];
static cvar_t *s_pCvarSkinPreview = NULL;

#define GUNDESIGN_DIR  GUNSKIN_DIR "design/"
#define GUNDESIGN_TEX  32
#define GUNDESIGN_KIND 'D'         // EXTTEX_OFS_KIND of a texture under a design, 'd' for one that was 'E'

static cvar_t *s_pCvarSkinRev = NULL;   // the menu adds one when it has written a design
static int s_iSkinRev = 0;
static int s_iDesignLoad = 0;           // makes the names of the textures new each time
static cvar_t *s_pCvarSkinBots = NULL;  // cl_skin_bots 0: bots keep the usual guns

enum { GUNVIEW = 0, GUNHELD, GUNWORLD, GUNVIEWS }; // v_, p_, w_
static const char s_gunKinds[GUNVIEWS + 1] = "vpw";

struct gunLayer_t                 // the pictures for one of the three models
{
	char path[80];                // p_ and w_: the model they were made for
	int count;
	int number[GUNDESIGN_TEX];    // in the model
	int texnum[GUNDESIGN_TEX];
	int load;                     // number in the names of the engine textures, 0 = not loaded
};

// a skin of a gun, by the text that is in cl_skin_<gun>
struct gunSlot_t
{
	int gun;                      // + 1, 0 = free
	char want[GUNSKIN_FILE];
	bool found;                   // a design whose .txt is there
	char model[GUNSKIN_FILE];     // of models/skin/ (models/knife/), "0" = the usual gun
	char texNames[256];           // design: of the v_ model, with | between
	int state[GUNVIEWS];          // of the files of the model
	gunLayer_t layer[GUNVIEWS];
	double used;
};
#define GUNSLOTS 96
static gunSlot_t s_gunSlots[GUNSLOTS];

static bool s_gunLaid[GUNSKIN_COUNT][GUNVIEWS]; // a design may be on the models now

static void StudioInitGunSkins( void )
{
	for( int i = 0; i < GUNSKIN_COUNT; i++ )
	{
		static char names[GUNSKIN_COUNT][24]; // the engine may keep the pointer
		snprintf( names[i], sizeof( names[i] ), "cl_skin_%s", s_gunNames[i] );
		s_gunCvar[i] = CVAR_CREATE( names[i], "0", FCVAR_ARCHIVE );
	}
	s_pCvarSkinPreview = CVAR_CREATE( "_cl_skin_preview", "0", 0 ); // model shown by the menu
	s_pCvarSkinRev = CVAR_CREATE( "_cl_skin_rev", "0", 0 );
	s_pCvarSkinBots = CVAR_CREATE( "cl_skin_bots", "1", FCVAR_ARCHIVE );
	memset( s_gunSlots, 0, sizeof( s_gunSlots ));
}

static const char *s_gunExts[2] = { "png", "tga" }; // of the pictures of a design

static void StudioLayerName( char *out, int size, const gunLayer_t &l, int view, int i, const char *ext )
{
	snprintf( out, size, "gundesign/%d_%c%d.%s", l.load, s_gunKinds[view], i, ext ); // the engine keeps 63 letters
}

static void StudioFreeLayers( gunSlot_t &s )
{
	char name[64];
	for( int k = 0; k < GUNVIEWS; k++ )
	{
		gunLayer_t &l = s.layer[k];
		for( int i = 0; l.load && i < l.count; i++ )
		{
			for( int e = 0; l.texnum[i] && e < 2; e++ )
			{
				StudioLayerName( name, sizeof( name ), l, k, i, s_gunExts[e] );
				if( gRenderAPI.GL_FindTexture( name ) != l.texnum[i] ) continue;
				gRenderAPI.GL_FreeTexture( l.texnum[i] );
				l.texnum[i] = 0;
			}
			l.texnum[i] = 0;
		}
		l.load = 0;
	}
}

static void StudioForgetSlots( void ) // files may have changed, or the engine has dropped its textures
{
	for( int i = 0; i < GUNSLOTS; i++ )
		if( s_gunSlots[i].gun ) StudioFreeLayers( s_gunSlots[i] );
	memset( s_gunSlots, 0, sizeof( s_gunSlots ));
}

// the .txt of a design; false = not there
static bool StudioReadDesign( gunSlot_t &s, const char *file )
{
	char path[128];
	int len = 0;
	if( strpbrk( file, "/\\:" ) || strstr( file, ".." ))
		return false;
	snprintf( path, sizeof( path ), GUNDESIGN_DIR "%s.txt", file );
	byte *buf = (byte *)gEngfuncs.COM_LoadFile( path, 5, &len );
	if( !buf )
		return false;

	for( const char *p = (const char *)buf, *end = p + len; p < end; )
	{
		char line[256];
		int n = 0;
		for( ; p < end && *p && *p != '\n'; p++ )
			if( n < (int)sizeof( line ) - 1 && *p != '\r' ) line[n++] = *p;
		p++;
		line[n] = 0;
		if( !strncmp( line, "model ", 6 ) && strlen( line + 6 ) < GUNSKIN_FILE && !strpbrk( line + 6, "/\\:" ) && !strstr( line, ".." ))
			strcpy( s.model, line + 6 );
		else if( !strncmp( line, "names ", 6 ))
			snprintf( s.texNames, sizeof( s.texNames ), "%s", line + 6 );
		for( int k = 0; k < GUNVIEWS; k++ )
		{
			// "textures 0 2", "p_textures 0", "p_model models/p_ak47.mdl"
			gunLayer_t &l = s.layer[k];
			char *t = line;
			if( k && ( *t++ != s_gunKinds[k] || *t++ != '_' )) continue;
			if( k && !strncmp( t, "model ", 6 ) && strlen( t + 6 ) < sizeof( l.path )) strcpy( l.path, t + 6 );
			if( strncmp( t, "textures", 8 )) continue;
			for( t += 8; *t == ' ' && l.count < GUNDESIGN_TEX; )
			{
				char *next;
				const long v = strtol( t, &next, 10 );
				if( next == t ) break;
				l.number[l.count++] = (int)v;
				t = next;
			}
		}
	}
	gEngfuncs.COM_FreeFile( buf );
	return true;
}

// The skin with this name; NULL = the usual gun. Read once, then only looked up.
static gunSlot_t *StudioSlot( int gun, const char *want )
{
	if( gun < 0 || !want || !want[0] || !strcmp( want, "0" ))
		return NULL;
	if( s_pCvarSkinRev && (int)s_pCvarSkinRev->value != s_iSkinRev )
	{
		s_iSkinRev = (int)s_pCvarSkinRev->value;
		StudioForgetSlots();
	}

	const double now = gEngfuncs.GetAbsoluteTime();
	gunSlot_t *s = NULL;
	for( int i = 0; i < GUNSLOTS; i++ )
	{
		gunSlot_t &t = s_gunSlots[i];
		if( t.gun == gun + 1 && !strncmp( t.want, want, GUNSKIN_FILE - 1 ))
		{
			t.used = now;
			return &t;
		}
		if( !s || ( s->gun && ( !t.gun || t.used < s->used ))) s = &t; // free or not used for the longest time
	}
	if( s->gun ) StudioFreeLayers( *s );
	memset( s, 0, sizeof( *s ));
	s->gun = gun + 1;
	s->used = now;
	snprintf( s->want, sizeof( s->want ), "%s", want );
	if( want[0] != '@' )
	{
		strcpy( s->model, s->want );
		return s;
	}
	strcpy( s->model, "0" );
	s->found = StudioReadDesign( *s, want + 1 );
	if( !s->found )
		gEngfuncs.Con_Printf( "gun skin: %s%s.txt not found, using the usual gun\n", GUNDESIGN_DIR, want + 1 );
	return s;
}

// The pictures of a design. At most one model in a frame for those that are not our own, so
// that a group of bots does not make the game stop.
static bool StudioLoadLayer( gunSlot_t &s, int view, bool own )
{
	static double s_flLast = -1;
	gunLayer_t &l = s.layer[view];
	if( l.load )
		return true;
	if( !s.found || !l.count )
		return false;
	if( !own )
	{
		if( gEngfuncs.GetClientTime() == s_flLast ) return false;
		s_flLast = gEngfuncs.GetClientTime();
	}

	char path[128], name[64];
	int len = 0;
	l.load = ++s_iDesignLoad;
	for( int i = 0; i < l.count; i++ )
	{
		for( int e = 0; !l.texnum[i] && e < 2; e++ )
		{
			snprintf( path, sizeof( path ), GUNDESIGN_DIR "%s_%c%d.%s", s.want + 1, view ? s_gunKinds[view] : 't', l.number[i], s_gunExts[e] );
			byte *buf = (byte *)gEngfuncs.COM_LoadFile( path, 5, &len );
			if( !buf )
				continue;
			StudioLayerName( name, sizeof( name ), l, view, i, s_gunExts[e] );
			l.texnum[i] = gRenderAPI.GL_LoadTexture( name, buf, len, 0 );
			gEngfuncs.COM_FreeFile( buf );
		}
	}
	return true;
}

// Lays the design over the model that is about to be drawn, or takes the last one off again.
// All guns share this: another skin may have been put on the same model before.
// The p_ and w_ models are shared with the other players: this is called before each one is drawn.
// skin NULL: without one.
static void StudioLayDesign( int gun, model_t *mod, gunSlot_t *skin, int view, bool own, bool byName = false )
{
	const bool design = skin && StudioLoadLayer( *skin, view, own );
	if( view != GUNVIEW )
	{
		if( !design && !s_gunLaid[gun][view] ) return;
		if( design ) s_gunLaid[gun][view] = true;
	}

	studiohdr_t *hdr = mod && mod->type == mod_studio ? (studiohdr_t *)IEngineStudio.Mod_Extradata( mod ) : NULL;
	if( !hdr || hdr->numtextures <= 0 || hdr->textureindex <= 0 )
		return;
	StudioCheckExternalTextures( mod, hdr ); // sets the marks and the usual pictures

	mstudiotexture_t *ptex = (mstudiotexture_t *)((byte *)hdr + hdr->textureindex );
	for( int i = 0; i < hdr->numtextures; i++ )
	{
		mstudiotexture_t *t = &ptex[i];
		int texnum = 0, orig;
		const char *names = design ? skin->texNames : "";
		for( int n = 0; design && n < skin->layer[view].count; n++ )
		{
			const gunLayer_t &l = skin->layer[view];
			if( byName )
			{
				// v_knife_w.mdl: the picture with the same name as in v_knife.mdl
				const char *e = strchr( names, '|' );
				const size_t len = e ? (size_t)( e - names ) : strlen( names );
				if( len && len < EXTTEX_OFS_ORIG && !strnicmp( t->name, names, len ) && !t->name[len] ) texnum = l.texnum[n];
				names = e ? e + 1 : "";
			}
			else if( l.number[n] == i ) texnum = l.texnum[n];
		}

		char &kind = t->name[EXTTEX_OFS_KIND];
		const bool on = kind == GUNDESIGN_KIND || kind == 'd';
		if( texnum && on )
			t->index = texnum;
		else if( texnum )
		{
			if( (unsigned char)t->name[EXTTEX_OFS_MARK] != EXTTEX_MARK || ( kind && kind != 'E' ))
				continue; // a hand, or cl_exttextures 0
			// the picture inside the model is kept here for later, 'E' textures have it there already
			if( !kind ) memcpy( t->name + EXTTEX_OFS_ORIG, &t->index, sizeof( int ));
			kind = kind == 'E' ? 'd' : GUNDESIGN_KIND;
			t->index = texnum;
		}
		else if( on )
		{
			memcpy( &orig, t->name + EXTTEX_OFS_ORIG, sizeof( int ));
			t->index = orig;
			if( kind == 'd' )
			{
				t->name[EXTTEX_OFS_GEN] = (char)( s_extGen - 1 ); // looked for again
				kind = 'E';
			}
			else kind = 0;
		}
	}
}

// "models/v_ak47.mdl" -> 0, other models -> -1
static int StudioGunIndex( const char *name, char kind )
{
	if( strnicmp( name, "models/", 7 ) || tolower( (unsigned char)name[7] ) != kind || name[8] != '_' )
		return -1;
	name += 9;
	for( int i = 0; i < GUNSKIN_COUNT; i++ )
	{
		const size_t len = strlen( s_gunNames[i] );
		if( !strnicmp( name, s_gunNames[i], len ) && !stricmp( name + len, ".mdl" ))
			return i;
	}
	return -1;
}

// the skin chosen in the menu for our own gun
static const char *StudioOwnChoice( int gun )
{
	const char *want = s_gunCvar[gun] ? s_gunCvar[gun]->string : NULL;
	return want ? want : "0";
}

static const char *StudioPlayerSkin( int player, int gun );
static const char *StudioViewSkin( int gun );

static int StudioKnifeNumber( void )
{
	const char *want = StudioViewSkin( GUNSKIN_KNIFE );
	gunSlot_t *s = StudioSlot( GUNSKIN_KNIFE, want );
	if( s && ( s->found || want[0] != '@' ))
		return !strnicmp( s->model, "v_knife_", 8 ) ? atoi( s->model + 8 ) : 0;
	if( g_iUser1 == OBS_IN_EYE ) return 0; // the knife of somebody else
	return s_pCvarKnifeSkin ? (int)s_pCvarKnifeSkin->value : 0;
}

// the p_ or w_ model with the design that was made for it, s = NULL: without one
static model_t *StudioGunOuter( int gun, model_t *mod, int view, gunSlot_t *s, bool own )
{
	StudioLayDesign( gun, mod, s && s->found && !stricmp( s->layer[view].path, mod->name ) ? s : NULL, view, own );
	return mod;
}

// The model file of a skin, NULL = the usual one.
// A file that is missing or damaged is tried once per choice and map, then the usual gun is kept.
// own false: at most one new file in a moment, so that a group of bots does not make the game stop;
// the usual model is drawn until then.
static model_t *StudioSlotModel( gunSlot_t *s, int view, bool own = true )
{
	if( !s || !strcmp( s->model, "0" ))
		return NULL;

	int &state = s->state[view];
	if( state == GUNSKIN_BAD )
		return NULL;

	const char *file = s->model;
	const char *dir = s->gun - 1 == GUNSKIN_KNIFE ? "models/knife/" : GUNSKIN_DIR;
	char path[80];
	if( view == GUNVIEW )
		snprintf( path, sizeof( path ), "%s%s.mdl", dir, file );
	else if( !strnicmp( file, "v_", 2 ))
		snprintf( path, sizeof( path ), "%s%c_%s.mdl", dir, s_gunKinds[view], file + 2 );
	else
	{
		state = GUNSKIN_BAD;
		return NULL;
	}

	const bool first = state == GUNSKIN_UNKNOWN;
	if( first )
	{
		static double s_flLast = 0;
		const double now = gEngfuncs.GetAbsoluteTime();
		if( !own && fabs( now - s_flLast ) < 0.1 )
			return NULL;
		s_flLast = now;
		const bool badName = strlen( file ) >= GUNSKIN_FILE - 1 || strpbrk( file, "/\\:" ) || strstr( file, ".." );
		byte *buf = badName ? NULL : (byte *)gEngfuncs.COM_LoadFile( path, 5, NULL );
		if( !buf )
		{
			state = GUNSKIN_BAD;
			if( view == GUNVIEW )
				gEngfuncs.Con_Printf( "gun skin: %s not found, using the usual gun\n", path );
			return NULL;
		}
		gEngfuncs.COM_FreeFile( buf );
	}

	// only a lookup after the first time
	model_t *mod = IEngineStudio.Mod_ForName( path, 0 );
	studiohdr_t *hdr = mod && mod->type == mod_studio ? (studiohdr_t *)IEngineStudio.Mod_Extradata( mod ) : NULL;
	if( !hdr || hdr->numbones <= 0 || hdr->numseq <= 0 )
	{
		state = GUNSKIN_BAD;
		gEngfuncs.Con_Printf( "gun skin: %s is damaged or not a CS 1.6 model, using the usual one\n", path );
		return NULL;
	}
	state = GUNSKIN_OK;
	return mod;
}

// the model for the hands on the screen, with its design on it
static model_t *StudioGunView( int gun, model_t *usual )
{
	gunSlot_t *s = StudioSlot( gun, StudioViewSkin( gun ));
	model_t *skin = StudioSlotModel( s, GUNVIEW );
	model_t *mod = skin ? skin : usual;
	const bool its = s && ( skin || !strcmp( s->model, "0" )); // not on another model than its own
	StudioLayDesign( gun, mod, its ? s : NULL, GUNVIEW, true );
	return mod;
}

// while the map is loading: load the chosen ones now, not when the gun is taken out
static void StudioForgetDrops( void );
static void StudioTrackGuns( void );
static void StudioLoadGunSkins( void )
{
	StudioForgetDrops();
	StudioForgetSlots();
	for( int i = 0; i < GUNSKIN_COUNT; i++ )
	{
		gunSlot_t *s = StudioSlot( i, StudioOwnChoice( i ));
		if( !s ) continue;
		for( int k = 0; k < GUNVIEWS; k++ ) StudioLoadLayer( *s, k, true );
		if( i == GUNSKIN_KNIFE ) continue; // its models: StudioKnifeSkin
		model_t *mod = StudioSlotModel( s, GUNVIEW );
		if( mod )
			StudioCheckExternalTextures( mod, (studiohdr_t *)IEngineStudio.Mod_Extradata( mod ));
	}
}

// The menu shows a gun in 3D: _cl_skin_preview is its model, "0" = none. The engine draws it by
// itself, so only its hand textures are made ready here.
static void StudioSkinPreview( void )
{
	const char *path = s_pCvarSkinPreview ? s_pCvarSkinPreview->string : NULL;
	if( !path || strnicmp( path, "models/", 7 ))
		return;
	model_t *mod = IEngineStudio.Mod_ForName( path, 0 );
	if( mod && mod->type == mod_studio )
		StudioCheckExternalTextures( mod, (studiohdr_t *)IEngineStudio.Mod_Extradata( mod ));
}

// The engine draws the knife preview of the menu by itself. The menu changes _cl_knife_preview
// in every frame in which it shows the preview: get the hand textures of that model ready.
void StudioKnifePreview( void )
{
	StudioSkinPreview(); // [gunskin]
	StudioTrackGuns();

	static float s_flLast = 0.0f;
	if( !s_pCvarKnifePreview || s_pCvarKnifePreview->value == s_flLast )
		return;
	s_flLast = s_pCvarKnifePreview->value;

	model_t *mod = StudioKnifeSkin();
	if( !mod )
		mod = IEngineStudio.Mod_ForName( "models/v_knife.mdl", 0 );
	if( mod && mod->type == mod_studio )
		StudioCheckExternalTextures( mod, (studiohdr_t *)IEngineStudio.Mod_Extradata( mod ));
}

// The weapon model in the hands of a player (third person). Our own player holds
// models/knife/p_knife_N.mdl that belongs to the chosen knife skin. The choice is not sent to
// the server, so other players and bots keep the usual p_knife.mdl. No file = p_knife.mdl.
static bool s_bKnifeSkinPOk = false; // its file is there

model_t *StudioPlayerWeaponModel( entity_state_t *pplayer )
{
	model_t *mod = IEngineStudio.GetModelByIndex( pplayer->weaponmodel );
	if( !mod )
		return mod;

	cl_entity_t *local = gEngfuncs.GetLocalPlayer();
	const bool own = local && pplayer->number == local->index;

	// [gunskin] models/p_ak47.mdl -> models/skin/p_<name of the skin>.mdl, and the design on it
	const int gun = StudioGunIndex( mod->name, 'p' );
	gunSlot_t *slot = gun >= 0 ? StudioSlot( gun, StudioPlayerSkin( pplayer->number, gun )) : NULL;
	if( gun >= 0 && ( gun != GUNSKIN_KNIFE || !own ))
	{
		model_t *skin = StudioSlotModel( slot, GUNHELD, own );
		return StudioGunOuter( gun, skin ? skin : mod, GUNHELD, slot, own );
	}
	if( gun == GUNSKIN_KNIFE ) StudioGunOuter( gun, mod, GUNHELD, slot, own );
	if( !own )
		return mod;

	const int n = StudioKnifeNumber();
	if( n <= 0 )
		return mod;

	const size_t len = strlen( mod->name );
	if( len < 12 || stricmp( mod->name + len - 12, "/p_knife.mdl" ))
		return mod;

	char path[64];
	snprintf( path, sizeof( path ), "models/knife/p_knife_%d.mdl", n );

	if( n != s_iKnifeSkinP )
	{
		s_iKnifeSkinP = n;
		byte *file = (byte *)gEngfuncs.COM_LoadFile( path, 5, NULL );
		s_bKnifeSkinPOk = file != NULL;
		if( file )
			gEngfuncs.COM_FreeFile( file );
	}
	if( !s_bKnifeSkinPOk )
		return mod;

	model_t *skin = IEngineStudio.Mod_ForName( path, 0 );
	return skin && skin->type == mod_studio ? StudioGunOuter( GUNSKIN_KNIFE, skin, GUNHELD, StudioSlot( GUNSKIN_KNIFE, StudioPlayerSkin( pplayer->number, GUNSKIN_KNIFE )), true ) : mod;
}

// ---- [gunskin] every gun keeps its skin ----
// The server knows nothing about skins, so it is followed here which gun goes from whom to where:
// - a bot gets the usual gun or one of its skins for each kind of gun it takes,
// - a gun that comes up on the ground belongs to us when ours is gone in this moment, otherwise
//   to the nearest player who has just put his gun away or died,
// - a gun that goes away from the ground belongs to the one who stands there: to us when we have
//   got such a gun in this moment.
// Guns that belong to the map have no skin and take the one chosen in the menu when we get them.
bool CL_PlayerIsBot( int idx ); // nametags.cpp

#define GUNPLAYERS 33
#define GUNDROPS   2048
#define GUNTAKE    130.0f                  // a gun is picked up from here

struct gunHolder_t
{
	char skin[GUNSKIN_COUNT][GUNSKIN_FILE]; // "" = not decided; our own: the choice in the menu
	bool here, bot;
	int held;                              // + 1
	double changed;                        // time
	vec3_t org;
};
static gunHolder_t s_gunHolders[GUNPLAYERS];

struct gunDrop_t
{
	int gun;                    // + 1, 0 = nothing seen yet
	bool here, decided, taken;
	double first, last;         // last: when it was seen, and so when it has gone
	vec3_t org;
	char skin[GUNSKIN_FILE];    // "" = a gun of the map
};
static gunDrop_t s_gunDrops[GUNDROPS];    // by entity number
static int s_iGunDropTop = 0;

static double s_gunLost[GUNSKIN_COUNT];   // time the own one was gone, 0 = no
static char s_gunLostSkin[GUNSKIN_COUNT][GUNSKIN_FILE];
static double s_gunGot[GUNSKIN_COUNT];    // time we have got one
static char s_gunChoice[GUNSKIN_COUNT][GUNSKIN_FILE];
static int s_iGunBits = 0;
static double s_flGunTime = 0;
static signed char s_gunOfModel[4096];    // w_ and p_ model by number: gun + 1, -1 = not looked at

// models/skin/design.txt, written by the menu, one in a line:
// "ak47_1" = a skin made in the game, "ak47 v_ak47_beast" = a model from outside,
// "knife v_knife_5" = a knife of knife.txt
#define GUNDESIGNS 256
static char s_gunDesigns[GUNDESIGNS][GUNSKIN_FILE]; // as in cl_skin_<gun>
static signed char s_gunDesignGun[GUNDESIGNS];
static int s_iGunDesigns = -1, s_iGunDesignRev = 0;

static void StudioForgetDrops( void ) // new map
{
	memset( s_gunDrops, 0, sizeof( s_gunDrops ));
	memset( s_gunHolders, 0, sizeof( s_gunHolders ));
	memset( s_gunLost, 0, sizeof( s_gunLost ));
	memset( s_gunGot, 0, sizeof( s_gunGot ));
	memset( s_gunLaid, 0, sizeof( s_gunLaid ));
	memset( s_gunOfModel, -1, sizeof( s_gunOfModel ));
	s_iGunBits = 0;
	s_iGunDropTop = 0;
	s_flGunTime = 0;
	s_iGunDesigns = -1;
}

static void StudioReadDesignList( void )
{
	s_iGunDesigns = 0;
	s_iGunDesignRev = s_pCvarSkinRev ? (int)s_pCvarSkinRev->value : 0;
	int len = 0;
	byte *buf = (byte *)gEngfuncs.COM_LoadFile( GUNSKIN_DIR "design.txt", 5, &len );
	if( !buf )
		return;
	for( const char *p = (const char *)buf, *end = p + len; p < end && s_iGunDesigns < GUNDESIGNS; p++ )
	{
		char line[96];
		int n = 0;
		for( ; p < end && *p && *p != '\n'; p++ )
			if( n < (int)sizeof( line ) - 1 && *p != '\r' ) line[n++] = *p;
		line[n] = 0;
		const char *space = strchr( line, ' ' ), *bar = space ? space : strrchr( line, '_' );
		if( !bar || strlen( space ? space + 1 : line ) >= GUNSKIN_FILE - 1 ) continue;
		for( int i = 0; i < GUNSKIN_COUNT; i++ )
		{
			if( strlen( s_gunNames[i] ) != (size_t)( bar - line ) || strnicmp( line, s_gunNames[i], bar - line )) continue;
			if( space ) strcpy( s_gunDesigns[s_iGunDesigns], space + 1 );
			else snprintf( s_gunDesigns[s_iGunDesigns], GUNSKIN_FILE, "@%s", line );
			s_gunDesignGun[s_iGunDesigns++] = (signed char)i;
			break;
		}
	}
	gEngfuncs.COM_FreeFile( buf );
}

// What a bot has for this gun: a skin made in the game, a model from outside or "0" = the usual
// one, all with the same chance; first those that the fewest other bots have now.
static void StudioRandomSkin( int gun, char *out )
{
	strcpy( out, "0" ); // out may be the place in s_gunHolders
	if( !s_pCvarSkinBots || !s_pCvarSkinBots->value )
		return;
	if( s_iGunDesigns < 0 || ( s_pCvarSkinRev && (int)s_pCvarSkinRev->value != s_iGunDesignRev ))
		StudioReadDesignList();

	static unsigned char have[GUNDESIGNS + 1]; // the last one = the usual gun, 255 = not this one
	for( int k = 0; k <= s_iGunDesigns; k++ )
	{
		const bool usual = k == s_iGunDesigns;
		have[k] = 255;
		if( !usual && s_gunDesignGun[k] != gun ) continue;
		have[k] = 0;
		for( int p = 1; p < GUNPLAYERS; p++ )
			if( s_gunHolders[p].bot && s_gunHolders[p].skin[gun] != out )
				have[k] += !strcmp( s_gunHolders[p].skin[gun], usual ? "0" : s_gunDesigns[k] );
	}
	for( int tries = 0; tries < 16; tries++ )
	{
		int fewest = 255, count = 0, take = s_iGunDesigns;
		for( int k = 0; k <= s_iGunDesigns; k++ )
		{
			if( have[k] == 255 || have[k] > fewest ) continue;
			if( have[k] < fewest ) { fewest = have[k]; count = 0; }
			if( gEngfuncs.pfnRandomLong( 0, count++ ) == 0 ) take = k;
		}
		if( take == s_iGunDesigns )
			return;
		const char *want = s_gunDesigns[take];
		if( want[0] == '@' )
		{
			// one that can be seen from outside
			const gunSlot_t *s = StudioSlot( gun, want );
			if( !s || !s->found || ( !s->layer[GUNHELD].count && !s->layer[GUNWORLD].count ))
			{
				have[take] = 255;
				continue;
			}
		}
		strcpy( out, want );
		return;
	}
}

static int StudioOwnNumber( void )
{
	cl_entity_t *local = gEngfuncs.GetLocalPlayer();
	return local ? local->index : 0;
}

// the skin of this gun in the hands of a player
static const char *StudioPlayerSkin( int player, int gun )
{
	if( player <= 0 || player >= GUNPLAYERS )
		return "0";
	char *skin = s_gunHolders[player].skin[gun];
	if( player == StudioOwnNumber( ))
		return skin[0] ? skin : StudioOwnChoice( gun );
	if( !skin[0] )
	{
		if( CL_PlayerIsBot( player )) StudioRandomSkin( gun, skin );
		else strcpy( skin, "0" );
	}
	return skin;
}

// and in the hands on the screen: ours, or those of the one we look through
static const char *StudioViewSkin( int gun )
{
	const int own = StudioOwnNumber();
	if( g_iUser1 == OBS_IN_EYE && g_iUser2 > 0 && g_iUser2 != own )
		return StudioPlayerSkin( g_iUser2, gun );
	return own > 0 && own < GUNPLAYERS ? StudioPlayerSkin( own, gun ) : StudioOwnChoice( gun );
}

static int StudioGunOfModel( int number ) // of a p_ or w_ model, + 1
{
	if( number <= 0 || number >= (int)sizeof( s_gunOfModel ))
		return 0;
	if( s_gunOfModel[number] < 0 )
	{
		model_t *mod = IEngineStudio.GetModelByIndex( number );
		if( !mod ) return 0;
		int gun = StudioGunIndex( mod->name, 'w' );
		if( gun < 0 ) gun = StudioGunIndex( mod->name, 'p' );
		s_gunOfModel[number] = (signed char)( gun + 1 );
	}
	return s_gunOfModel[number];
}

// the gun that has just gone from the ground at this place
static gunDrop_t *StudioGoneDrop( int gun, const Vector &own, double now )
{
	gunDrop_t *best = NULL;
	float bestDist = GUNTAKE;
	for( int i = 0; i < s_iGunDropTop; i++ )
	{
		gunDrop_t &d = s_gunDrops[i];
		if( d.gun != gun + 1 || d.here || d.taken || now - d.last > 0.5 ) continue;
		const float dist = ( Vector( d.org ) - own ).Length();
		if( dist >= bestDist ) continue;
		bestDist = dist;
		best = &d;
	}
	return best;
}

// we have got it
static void StudioTakeDrop( int gun, gunDrop_t &d )
{
	d.taken = true;
	s_gunGot[gun] = 0;
	strcpy( s_gunHolders[StudioOwnNumber()].skin[gun], d.decided ? d.skin : "" );
}

// Whose gun is this on the ground? Tried for a short time, the news about it come one by one.
static void StudioFindOwner( cl_entity_t *ent, gunDrop_t &d, const Vector &own, double now )
{
	const int gun = d.gun - 1;
	const Vector org( d.org );
	if( ent->baseline.modelindex == ent->curstate.modelindex ) // was there when the map began
	{
		d.skin[0] = 0;
		d.decided = true;
		return;
	}
	if( s_gunLost[gun] > 0 && fabs( s_gunLost[gun] - d.first ) < 0.8 && ( org - own ).Length() < 260.0f )
	{
		strcpy( d.skin, s_gunLostSkin[gun] );
		s_gunLost[gun] = 0; // only one
		d.decided = true;
		return;
	}
	if(( s_iGunBits & ( 1 << s_gunIds[gun] )) && !g_iUser1 && ( org - own ).Length() < 260.0f )
	{
		// thrown away while standing on another one like it: we have never been without such a gun
		gunDrop_t *other = StudioGoneDrop( gun, own, now );
		if( other && fabs( other->last - d.first ) < 0.4 )
		{
			snprintf( d.skin, sizeof( d.skin ), "%s", StudioPlayerSkin( StudioOwnNumber(), gun ));
			d.decided = true;
			StudioTakeDrop( gun, *other );
			return;
		}
	}

	int best = 0;
	bool bots = false;
	float bestDist = 200.0f;
	for( int i = 1; i < GUNPLAYERS; i++ )
	{
		const gunHolder_t &p = s_gunHolders[i];
		bots |= p.bot;
		if( i == StudioOwnNumber() || p.held == d.gun || !p.changed || fabs( p.changed - d.first ) > 0.8 ) continue;
		float dist = ( org - Vector( p.org )).Length();
		if( !p.skin[gun][0] ) dist += 60.0f; // rather somebody whom we have seen with such a gun
		if( dist >= bestDist ) continue;
		bestDist = dist;
		best = i;
	}
	if( best )
	{
		strcpy( d.skin, StudioPlayerSkin( best, gun ));
		s_gunHolders[best].skin[gun][0] = 0; // his next one is another gun
		d.decided = true;
	}
	else if( now - d.first > 0.8 )
	{
		// dropped where we could not see it
		if( bots ) StudioRandomSkin( gun, d.skin );
		else strcpy( d.skin, "0" );
		d.decided = true;
	}
}

// once in a frame
static void StudioTrackGuns( void )
{
	cl_entity_t *local = gEngfuncs.GetLocalPlayer();
	const double now = gEngfuncs.GetClientTime();
	if( !local || local->index <= 0 || local->index >= GUNPLAYERS )
		return;
	if( now < s_flGunTime ) StudioForgetDrops();
	if( now == s_flGunTime )
		return;
	s_flGunTime = now;
	const int me = local->index, clients = gEngfuncs.GetMaxClients();
	const Vector own( local->origin );
	gunHolder_t &mine = s_gunHolders[me];

	// ---- ours ----
	const int bits = gHUD.m_iWeaponBits, gone = s_iGunBits & ~bits, got = bits & ~s_iGunBits;
	s_iGunBits = bits;
	static int s_iWatched = 0;
	const bool watching = g_iUser1 && s_iWatched; // when we have just died, the gun is still ours
	s_iWatched = g_iUser1;
	for( int i = 0; i < GUNSKIN_COUNT; i++ )
	{
		if( strncmp( s_gunChoice[i], StudioOwnChoice( i ), GUNSKIN_FILE - 1 )) // another choice in the menu counts at once
		{
			snprintf( s_gunChoice[i], sizeof( s_gunChoice[i] ), "%s", StudioOwnChoice( i ));
			mine.skin[i][0] = 0;
		}
		const int bit = 1 << s_gunIds[i];
		if( watching ) // while watching others the bits are theirs
		{
			mine.skin[i][0] = 0;
			s_gunGot[i] = 0;
			continue;
		}
		if( gone & bit )
		{
			s_gunLost[i] = now;
			snprintf( s_gunLostSkin[i], sizeof( s_gunLostSkin[i] ), "%s", StudioPlayerSkin( me, i ));
			mine.skin[i][0] = 0;
		}
		if( got & bit )
		{
			mine.skin[i][0] = 0;
			s_gunGot[i] = now;
		}
	}

	// ---- the number of the last news from the server ----
	int news = local->curstate.messagenum;
	for( int i = 1; i <= clients && i < GUNPLAYERS; i++ )
	{
		cl_entity_t *ent = gEngfuncs.GetEntityByIndex( i );
		if( ent && ent->curstate.messagenum > news ) news = ent->curstate.messagenum;
	}

	// ---- the others ----
	static double s_flBots = 0;
	const bool look = fabs( now - s_flBots ) > 1.0;
	if( look ) s_flBots = now;
	static float s_flBotSkins = 1;
	static int s_iBotRev = 0;
	const float want = s_pCvarSkinBots ? s_pCvarSkinBots->value : 0;
	const int rev = s_pCvarSkinRev ? (int)s_pCvarSkinRev->value : 0;
	if( want != s_flBotSkins || rev != s_iBotRev ) // switched, or there are other designs now
		for( int i = 1; i < GUNPLAYERS; i++ )
			if( s_gunHolders[i].bot ) memset( s_gunHolders[i].skin, 0, sizeof( s_gunHolders[i].skin ));
	s_flBotSkins = want;
	s_iBotRev = rev;
	for( int i = 1; i <= clients && i < GUNPLAYERS; i++ )
	{
		gunHolder_t &p = s_gunHolders[i];
		if( look && p.bot != ( i != me && CL_PlayerIsBot( i )))
		{
			p.bot = !p.bot;
			memset( p.skin, 0, sizeof( p.skin )); // somebody else has this place now
		}
		if( i == me ) continue;
		cl_entity_t *ent = gEngfuncs.GetEntityByIndex( i );
		p.here = ent && ent->curstate.messagenum == news && ent->player;
		const int held = p.here ? StudioGunOfModel( ent->curstate.weaponmodel ) : 0;
		if( held != p.held )
		{
			p.held = held;
			p.changed = now;
		}
		if( p.here ) VectorCopy( ent->origin, p.org );
	}

	// ---- on the ground ----
	int top = 0;
	for( int i = clients + 1; i < GUNDROPS; i++ )
	{
		cl_entity_t *ent = gEngfuncs.GetEntityByIndex( i );
		if( !ent )
			break;
		gunDrop_t &d = s_gunDrops[i];
		const int gun = ent->curstate.messagenum == news && !ent->player ? StudioGunOfModel( ent->curstate.modelindex ) : 0;
		if( !gun )
		{
			if( !d.gun ) continue;
			top = i + 1;
			d.here = false;
			if( d.taken || now - d.last > 0.5 ) continue;

			// it was there a moment ago: who has got it?
			const float ours = ( Vector( d.org ) - own ).Length();
			if( ours < GUNTAKE && !g_iUser1 && now - d.last < 0.3 ) continue; // perhaps we, see below
			int best = 0;
			float bestDist = GUNTAKE;
			for( int k = 1; k <= clients && k < GUNPLAYERS; k++ )
			{
				const gunHolder_t &p = s_gunHolders[k];
				if( k == me || !p.here || ( p.held == d.gun && fabs( p.changed - now ) > 0.5 )) continue;
				const float dist = ( Vector( d.org ) - Vector( p.org )).Length();
				if( dist >= bestDist ) continue;
				bestDist = dist;
				best = k;
			}
			if( !best ) continue; // only out of sight
			d.taken = true;
			if( d.decided && d.skin[0] ) strcpy( s_gunHolders[best].skin[d.gun - 1], d.skin );
			continue;
		}

		top = i + 1;
		const Vector org( ent->curstate.origin );
		if( d.gun != gun || d.taken || ( !d.here && ( org - Vector( d.org )).Length() > 64.0f ))
		{
			memset( &d, 0, sizeof( d ));
			d.gun = gun;
			d.first = now;
		}
		d.here = true;
		d.last = now;
		VectorCopy( org, d.org );
		if( !d.decided ) StudioFindOwner( ent, d, own, now );
	}
	s_iGunDropTop = top;

	for( int i = 0; i < GUNSKIN_COUNT; i++ )
	{
		if( s_gunGot[i] <= 0 ) continue;
		if( now - s_gunGot[i] > 0.5 ) s_gunGot[i] = 0;
		else
		{
			gunDrop_t *d = StudioGoneDrop( i, own, now );
			if( d ) StudioTakeDrop( i, *d );
		}
	}

	// ---- pictures nobody has needed for a while ----
	static double s_flSweep = 0;
	const double real = gEngfuncs.GetAbsoluteTime();
	if( fabs( real - s_flSweep ) < 5.0 )
		return;
	s_flSweep = real;
	for( int i = 0; i < GUNSLOTS; i++ )
	{
		gunSlot_t &s = s_gunSlots[i];
		if( s.gun && real - s.used > 60.0 && strncmp( s.want, StudioOwnChoice( s.gun - 1 ), GUNSKIN_FILE - 1 ))
			StudioFreeLayers( s );
	}
}

// models/w_ak47.mdl on the ground, with the skin it has
static model_t *StudioWorldWeaponModel( cl_entity_t *ent, model_t *mod )
{
	const int gun = StudioGunIndex( mod->name, 'w' );
	if( gun < 0 )
		return mod;
	const gunDrop_t *d = ent->index > 0 && ent->index < GUNDROPS ? &s_gunDrops[ent->index] : NULL;
	gunSlot_t *s = d && d->gun == gun + 1 && d->decided ? StudioSlot( gun, d->skin ) : NULL;
	model_t *skin = gun != GUNSKIN_KNIFE ? StudioSlotModel( s, GUNWORLD, false ) : NULL;
	return StudioGunOuter( gun, skin ? skin : mod, GUNWORLD, s, false );
}

// models/v_knife.mdl -> models/v_knife_w.mdl when we look through the eyes of a female
// character (model *_w). The male model is kept if v_knife_w.mdl is missing.
static model_t *StudioKnifeView( model_t *mod );

static model_t *StudioFemaleViewModel( model_t *mod )
{
	// [gunskin] the skin of a gun
	const int gun = StudioGunIndex( mod->name, 'v' );
	if( gun >= 0 && gun != GUNSKIN_KNIFE )
		return StudioGunView( gun, mod );

	model_t *knife = StudioKnifeView( mod );
	if( gun == GUNSKIN_KNIFE || knife != mod )
	{
		// a design is made for one knife; on v_knife_w.mdl it goes to the pictures with the same names
		const int number = StudioKnifeNumber();
		const char *base = strrchr( knife->name, '/' );
		const bool female = base && !stricmp( base, "/v_knife_w.mdl" );
		char path[64] = "models/v_knife.mdl";
		if( number > 0 ) snprintf( path, sizeof( path ), "models/knife/v_knife_%d.mdl", number );
		const bool its = !stricmp( knife->name, path ) || ( female && number <= 0 );
		StudioLayDesign( GUNSKIN_KNIFE, knife, its ? StudioSlot( GUNSKIN_KNIFE, StudioViewSkin( GUNSKIN_KNIFE )) : NULL, GUNVIEW, true, female );
	}
	return knife;
}

static model_t *StudioKnifeView( model_t *mod )
{
	// a knife skin chosen in the menu "Inventory" goes before both of them
	const size_t nameLen = strlen( mod->name );
	if( nameLen >= 11 && !stricmp( mod->name + nameLen - 11, "v_knife.mdl" ))
	{
		model_t *skin = StudioKnifeSkin();
		if( skin )
			return skin;
	}

	static int s_iKnifeWExists = -1; // -1 not checked yet, 0 missing, 1 found

	const char *name = mod->name;
	const size_t len = strlen( name );
	if( len < 11 || stricmp( name + len - 11, "v_knife.mdl" ))
		return mod;

	if( !CL_ViewPlayerIsFemale() )
		return mod;

	char path[128];
	snprintf( path, sizeof( path ), "%.*sv_knife_w.mdl", (int)( len - 11 ), name );

	if( s_iKnifeWExists < 0 )
	{
		byte *file = (byte *)gEngfuncs.COM_LoadFile( path, 5, NULL );
		s_iKnifeWExists = file ? 1 : 0;
		if( file )
			gEngfuncs.COM_FreeFile( file );
		else
			gEngfuncs.Con_Printf( "female knife: %s not found, using %s\n", path, name );
	}

	if( !s_iKnifeWExists )
		return mod;

	// the engine keeps loaded models by name, so this is only a lookup after the first time
	// (and loads it again after a map change freed it)
	model_t *knifeW = IEngineStudio.Mod_ForName( path, 0 );
	if( !knifeW || knifeW->type != mod_studio )
		return mod;

	return knifeW;
}

// [inspect] the model that is really drawn as the view model
studiohdr_t *StudioViewModelHeader( void )
{
	cl_entity_t *view = gEngfuncs.GetViewModel();
	if( !view || !view->model || view->model->type != mod_studio )
		return NULL;
	return (studiohdr_t *)IEngineStudio.Mod_Extradata( StudioFemaleViewModel( view->model ));
}

int CStudioModelRenderer::StudioDrawModel(int flags)
{
	bool bChangedRightHand = false;
	int iRightHandValue;

	m_pCurrentEntity = IEngineStudio.GetCurrentEntity();

	if( m_pCurrentEntity == gEngfuncs.GetViewModel() && ZClassHud_IsOpen( ))
		return 0; // [zclass] the class panel is open

	IEngineStudio.GetTimes(&m_nFrameCount, &m_clTime, &m_clOldTime);
	IEngineStudio.GetViewInfo(m_vRenderOrigin, m_vUp, m_vRight, m_vNormal);
	IEngineStudio.GetAliasScale(&m_fSoftwareXScale, &m_fSoftwareYScale);

	if (m_pCurrentEntity->curstate.renderfx == kRenderFxDeadPlayer)
	{
		entity_state_t deadplayer;

		int result;
		int save_interp;

		if (m_pCurrentEntity->curstate.renderamt <= 0 || m_pCurrentEntity->curstate.renderamt > gEngfuncs.GetMaxClients())
			return 0;

		deadplayer = *(IEngineStudio.GetPlayerState(m_pCurrentEntity->curstate.renderamt - 1));

		deadplayer.number = m_pCurrentEntity->curstate.renderamt;
		deadplayer.weaponmodel = 0;
		deadplayer.gaitsequence = 0;

		deadplayer.movetype = MOVETYPE_NONE;
		VectorCopy(m_pCurrentEntity->curstate.angles, deadplayer.angles);
		VectorCopy(m_pCurrentEntity->curstate.origin, deadplayer.origin);

		save_interp = m_fDoInterp;
		m_fDoInterp = 0;

		result = StudioDrawPlayer(flags, &deadplayer);

		m_fDoInterp = save_interp;
		return result;
	}

	m_pRenderModel = m_pCurrentEntity->model;

	// female characters (*_w) hold models/v_knife_w.mdl instead of models/v_knife.mdl
	if( m_pRenderModel && m_pCurrentEntity == gEngfuncs.GetViewModel() )
		m_pRenderModel = StudioFemaleViewModel( m_pRenderModel );
	else if( m_pRenderModel && m_pCurrentEntity->index > gEngfuncs.GetMaxClients( ))
		m_pRenderModel = StudioWorldWeaponModel( m_pCurrentEntity, m_pRenderModel ); // [gunskin]

	m_pStudioHeader = (studiohdr_t *)IEngineStudio.Mod_Extradata(m_pRenderModel);
	StudioCheckExternalTextures(m_pRenderModel, m_pStudioHeader);

	IEngineStudio.StudioSetHeader(m_pStudioHeader);
	IEngineStudio.SetRenderModel(m_pRenderModel);

	StudioSetUpTransform(0);

	if (flags & STUDIO_RENDER)
	{
		if (!IEngineStudio.StudioCheckBBox())
			return 0;

		(*m_pModelsDrawn)++;
		(*m_pStudioModelCount)++;

		if (m_pStudioHeader->numbodyparts == 0)
			return 1;
	}

	bool bShieldDetected = false;
	bool bIsViewModel = gEngfuncs.GetViewModel() == m_pCurrentEntity;

	if ( bIsViewModel && m_pStudioHeader )
	{
		if ( strstr( m_pStudioHeader->name, "shield" ) )
		{
			bShieldDetected = true;
		}
	}

	if( ( g_bHoldingKnife || bShieldDetected ) && !( gHUD.GetGameType() == GAME_CZERO ) && bIsViewModel )
	{
		bChangedRightHand = true;

		iRightHandValue = gHUD.cl_righthand->value;

		gHUD.cl_righthand->value = !gHUD.cl_righthand->value;
	}

	if (m_pCurrentEntity->curstate.movetype == MOVETYPE_FOLLOW)
		StudioMergeBones(m_pRenderModel);
	else
	{
		StudioSetupBones();
		StudioRagdoll(0);
	}

	StudioSaveBones();

	if (flags & STUDIO_EVENTS)
	{
		StudioCalcAttachments();
		IEngineStudio.StudioClientEvents();

		if (m_pCurrentEntity->index > 0)
		{
			cl_entity_t *ent = gEngfuncs.GetEntityByIndex(m_pCurrentEntity->index);
			memcpy(ent->attachment, m_pCurrentEntity->attachment, sizeof(vec3_t) * 4);
		}
	}

	if (flags & STUDIO_RENDER)
	{
		alight_t lighting;
		vec3_t dir;
		lighting.plightvec = dir;

		IEngineStudio.StudioDynamicLight(m_pCurrentEntity, &lighting);

		IEngineStudio.StudioEntityLight(&lighting);
		ZClassHud_Light( m_pCurrentEntity, &lighting, *m_pbonetransform, m_pStudioHeader->numbones ); // [zclass]
		IEngineStudio.StudioSetupLighting(&lighting);

		m_nTopColor = m_pCurrentEntity->curstate.colormap & 0xFF;
		m_nBottomColor = (m_pCurrentEntity->curstate.colormap & 0xFF00) >> 8;

		IEngineStudio.StudioSetRemapColors(m_nTopColor, m_nBottomColor);

		// male / female hands of the view model (cl_hand_female)
		const int iSaveBody = m_pCurrentEntity->curstate.body;
		if( bIsViewModel )
			m_pCurrentEntity->curstate.body = StudioHandBody( m_pStudioHeader, iSaveBody );

		// the weapon's own hands are hidden when cl_viewhand hands will be drawn over it
		if( bIsViewModel && s_pCvarViewHandHide && s_pCvarViewHandHide->value != 0.0f )
		{
			model_t *pHand = StudioGetViewHandModel();
			studiohdr_t *pHandHdr = pHand ? (studiohdr_t *)IEngineStudio.Mod_Extradata( pHand ) : NULL;
			if( pHandHdr && pHandHdr->numbodyparts > 0 && pHandHdr->numseq > 0
				&& VH_HandFitsWeapon( pHandHdr, m_nCachedBones, m_nCachedBoneNames ))
				VH_HideMeshes( m_pRenderModel, m_pStudioHeader, m_pCurrentEntity->curstate.skin );
		}

		StudioRenderModel(dir);

		VH_ShowMeshes();
		m_pCurrentEntity->curstate.body = iSaveBody;

		// hands go right after the weapon, while its bones are still cached
		// and cl_righthand is still flipped for knives/shields
		if( bIsViewModel )
			StudioDrawViewHands(dir);
	}

	if( bChangedRightHand )
	{
		gHUD.cl_righthand->value = iRightHandValue;
	}

	return 1;
}

void CStudioModelRenderer::StudioEstimateGait(entity_state_t *pplayer)
{
	float dt;
	vec3_t est_velocity;

	dt = (m_clTime - m_clOldTime);

	if (dt < 0)
		dt = 0;
	else if (dt > 1.0)
		dt = 1;

	if (dt == 0 || m_pPlayerInfo->renderframe == m_nFrameCount)
	{
		m_flGaitMovement = 0;
		return;
	}

	if (m_fGaitEstimation)
	{
		VectorSubtract(m_pCurrentEntity->origin, m_pPlayerInfo->prevgaitorigin, est_velocity);
		VectorCopy(m_pCurrentEntity->origin, m_pPlayerInfo->prevgaitorigin);
		m_flGaitMovement = est_velocity.Length();

		if (dt <= 0 || m_flGaitMovement / dt < 5)
		{
			m_flGaitMovement = 0;
			est_velocity[0] = 0;
			est_velocity[1] = 0;
		}
	}
	else
	{
		VectorCopy(pplayer->velocity, est_velocity);
		m_flGaitMovement = est_velocity.Length() * dt;
	}

	if (est_velocity[1] == 0 && est_velocity[0] == 0)
	{
		float flYawDiff = m_pCurrentEntity->angles[YAW] - m_pPlayerInfo->gaityaw;
		flYawDiff = flYawDiff - (int)(flYawDiff / 360) * 360;

		if (flYawDiff > 180)
			flYawDiff -= 360;
		if (flYawDiff < -180)
			flYawDiff += 360;

		if (dt < 0.25)
			flYawDiff *= dt * 4;
		else
			flYawDiff *= dt;

		m_pPlayerInfo->gaityaw += flYawDiff;
		m_pPlayerInfo->gaityaw = m_pPlayerInfo->gaityaw - (int)(m_pPlayerInfo->gaityaw / 360) * 360;
		m_flGaitMovement = 0;
	}
	else
	{
		m_pPlayerInfo->gaityaw = (atan2(est_velocity[1], est_velocity[0]) * 180 / M_PI);

		if (m_pPlayerInfo->gaityaw > 180)
			m_pPlayerInfo->gaityaw = 180;

		if (m_pPlayerInfo->gaityaw < -180)
			m_pPlayerInfo->gaityaw = -180;
	}
}

void CStudioModelRenderer::StudioProcessGait(entity_state_t *pplayer)
{
	mstudioseqdesc_t *pseqdesc;
	float dt;
	int iBlend;
	float flYaw;

	pseqdesc = (mstudioseqdesc_t *)((byte *)m_pStudioHeader + m_pStudioHeader->seqindex) + m_pCurrentEntity->curstate.sequence;

	StudioPlayerBlend(pseqdesc, &iBlend, &m_pCurrentEntity->angles[PITCH]);

	m_pCurrentEntity->latched.prevangles[PITCH] = m_pCurrentEntity->angles[PITCH];
	m_pCurrentEntity->curstate.blending[0] = iBlend;
	m_pCurrentEntity->latched.prevblending[0] = m_pCurrentEntity->curstate.blending[0];
	m_pCurrentEntity->latched.prevseqblending[0] = m_pCurrentEntity->curstate.blending[0];

	dt = (m_clTime - m_clOldTime);

	if (dt < 0)
		dt = 0;
	else if (dt > 1.0)
		dt = 1;

	StudioEstimateGait(pplayer);

	flYaw = m_pCurrentEntity->angles[YAW] - m_pPlayerInfo->gaityaw;
	flYaw = flYaw - (int)(flYaw / 360) * 360;

	if (flYaw < -180)
		flYaw = flYaw + 360;

	if (flYaw > 180)
		flYaw = flYaw - 360;

	if (flYaw > 120)
	{
		m_pPlayerInfo->gaityaw = m_pPlayerInfo->gaityaw - 180;
		m_flGaitMovement = -m_flGaitMovement;
		flYaw = flYaw - 180;
	}
	else if (flYaw < -120)
	{
		m_pPlayerInfo->gaityaw = m_pPlayerInfo->gaityaw + 180;
		m_flGaitMovement = -m_flGaitMovement;
		flYaw = flYaw + 180;
	}

	m_pCurrentEntity->curstate.controller[0] = ((flYaw / 4.0) + 30) / (60.0 / 255.0);
	m_pCurrentEntity->curstate.controller[1] = ((flYaw / 4.0) + 30) / (60.0 / 255.0);
	m_pCurrentEntity->curstate.controller[2] = ((flYaw / 4.0) + 30) / (60.0 / 255.0);
	m_pCurrentEntity->curstate.controller[3] = ((flYaw / 4.0) + 30) / (60.0 / 255.0);
	m_pCurrentEntity->latched.prevcontroller[0] = m_pCurrentEntity->curstate.controller[0];
	m_pCurrentEntity->latched.prevcontroller[1] = m_pCurrentEntity->curstate.controller[1];
	m_pCurrentEntity->latched.prevcontroller[2] = m_pCurrentEntity->curstate.controller[2];
	m_pCurrentEntity->latched.prevcontroller[3] = m_pCurrentEntity->curstate.controller[3];

	m_pCurrentEntity->angles[YAW] = m_pPlayerInfo->gaityaw;

	if (m_pCurrentEntity->angles[YAW] < -0)
		m_pCurrentEntity->angles[YAW] += 360;

	m_pCurrentEntity->latched.prevangles[YAW] = m_pCurrentEntity->angles[YAW];

	pseqdesc = (mstudioseqdesc_t *)((byte *)m_pStudioHeader + m_pStudioHeader->seqindex) + pplayer->gaitsequence;

	if (pseqdesc->linearmovement[0] > 0)
		m_pPlayerInfo->gaitframe += (m_flGaitMovement / pseqdesc->linearmovement[0]) * pseqdesc->numframes;
	else
		m_pPlayerInfo->gaitframe += pseqdesc->fps * dt;

	m_pPlayerInfo->gaitframe = m_pPlayerInfo->gaitframe - (int)(m_pPlayerInfo->gaitframe / pseqdesc->numframes) * pseqdesc->numframes;

	if (m_pPlayerInfo->gaitframe < 0)
		m_pPlayerInfo->gaitframe += pseqdesc->numframes;
}

int CStudioModelRenderer::StudioDrawPlayer(int flags, entity_state_t *pplayer)
{
	m_pCurrentEntity = IEngineStudio.GetCurrentEntity();

	IEngineStudio.GetTimes(&m_nFrameCount, &m_clTime, &m_clOldTime);
	IEngineStudio.GetViewInfo(m_vRenderOrigin, m_vUp, m_vRight, m_vNormal);
	IEngineStudio.GetAliasScale(&m_fSoftwareXScale, &m_fSoftwareYScale);

	m_nPlayerIndex = pplayer->number - 1;

	if (m_nPlayerIndex < 0 || m_nPlayerIndex >= gEngfuncs.GetMaxClients())
		return 0;

	m_pRenderModel = IEngineStudio.SetupPlayerModel(m_nPlayerIndex);

	if (m_pRenderModel == NULL)
		return 0;

	m_pStudioHeader = (studiohdr_t *)IEngineStudio.Mod_Extradata(m_pRenderModel);
	StudioCheckExternalTextures(m_pRenderModel, m_pStudioHeader);

	IEngineStudio.StudioSetHeader(m_pStudioHeader);
	IEngineStudio.SetRenderModel(m_pRenderModel);

	if (pplayer->gaitsequence)
	{
		vec3_t orig_angles;
		m_pPlayerInfo = IEngineStudio.PlayerInfo(m_nPlayerIndex);

		VectorCopy(m_pCurrentEntity->angles, orig_angles);

		StudioProcessGait(pplayer);

		m_pPlayerInfo->gaitsequence = pplayer->gaitsequence;
		m_pPlayerInfo = NULL;

		StudioSetUpTransform(0);
		VectorCopy(orig_angles, m_pCurrentEntity->angles);
	}
	else
	{
		m_pCurrentEntity->curstate.controller[0] = 127;
		m_pCurrentEntity->curstate.controller[1] = 127;
		m_pCurrentEntity->curstate.controller[2] = 127;
		m_pCurrentEntity->curstate.controller[3] = 127;
		m_pCurrentEntity->latched.prevcontroller[0] = m_pCurrentEntity->curstate.controller[0];
		m_pCurrentEntity->latched.prevcontroller[1] = m_pCurrentEntity->curstate.controller[1];
		m_pCurrentEntity->latched.prevcontroller[2] = m_pCurrentEntity->curstate.controller[2];
		m_pCurrentEntity->latched.prevcontroller[3] = m_pCurrentEntity->curstate.controller[3];

		m_pPlayerInfo = IEngineStudio.PlayerInfo(m_nPlayerIndex);
		m_pPlayerInfo->gaitsequence = 0;

		StudioSetUpTransform(0);
	}

	if (flags & STUDIO_RENDER)
	{
		// PRONE: the lying body is longer than the box of the crouch animation
		if (Prone_Phase(m_pCurrentEntity->index) <= 0.0f && !IEngineStudio.StudioCheckBBox())
			return 0;

		(*m_pModelsDrawn)++;
		(*m_pStudioModelCount)++;

		if (m_pStudioHeader->numbodyparts == 0)
			return 1;
	}

	m_pPlayerInfo = IEngineStudio.PlayerInfo(m_nPlayerIndex);

	StudioSetupBones();
	StudioSaveBones();

	m_pPlayerInfo->renderframe = m_nFrameCount;
	m_pPlayerInfo = NULL;

	if (flags & STUDIO_EVENTS)
	{
		StudioCalcAttachments();
		IEngineStudio.StudioClientEvents();

		if (m_pCurrentEntity->index > 0)
		{
			cl_entity_t *ent = gEngfuncs.GetEntityByIndex(m_pCurrentEntity->index);
			memcpy(ent->attachment, m_pCurrentEntity->attachment, sizeof(vec3_t) * 4);
		}
	}

	if (flags & STUDIO_RENDER)
	{
		if (m_pCvarHiModels->value && m_pRenderModel != m_pCurrentEntity->model)
			m_pCurrentEntity->curstate.body = 255;

		if (!(m_pCvarDeveloper->value == 0 && gEngfuncs.GetMaxClients() == 1) && (m_pRenderModel == m_pCurrentEntity->model))
			m_pCurrentEntity->curstate.body = 1;

		alight_t lighting;
		vec3_t dir;
		lighting.plightvec = dir;

		IEngineStudio.StudioDynamicLight(m_pCurrentEntity, &lighting);
		IEngineStudio.StudioEntityLight(&lighting);
		IEngineStudio.StudioSetupLighting(&lighting);

		m_pPlayerInfo = IEngineStudio.PlayerInfo(m_nPlayerIndex);

		m_nTopColor = m_pPlayerInfo->topcolor;

		if (m_nTopColor < 0)
			m_nTopColor = 0;

		if (m_nTopColor > 360)
			m_nTopColor = 360;

		m_nBottomColor = m_pPlayerInfo->bottomcolor;

		if (m_nBottomColor < 0)
			m_nBottomColor = 0;

		if (m_nBottomColor > 360)
			m_nBottomColor = 360;

		IEngineStudio.StudioSetRemapColors(m_nTopColor, m_nBottomColor);

		StudioRenderModel(dir);
		m_pPlayerInfo = NULL;

		if (pplayer->weaponmodel)
		{
			cl_entity_t saveent = *m_pCurrentEntity;
			model_t *pweaponmodel = StudioPlayerWeaponModel(pplayer);

			m_pStudioHeader = (studiohdr_t *)IEngineStudio.Mod_Extradata(pweaponmodel);
			StudioCheckExternalTextures(pweaponmodel, m_pStudioHeader);
			IEngineStudio.StudioSetHeader(m_pStudioHeader);

			StudioMergeBones(pweaponmodel);

			IEngineStudio.StudioSetupLighting(&lighting);

			StudioRenderModel(dir);

			StudioCalcAttachments();

			*m_pCurrentEntity = saveent;
		}
	}

	return 1;
}

void CStudioModelRenderer::StudioCalcAttachments(void)
{
	int i;
	mstudioattachment_t *pattachment;

	if (m_pStudioHeader->numattachments > 4)
		gEngfuncs.Con_DPrintf("Too many attachments on %s\n", m_pCurrentEntity->model->name);

	pattachment = (mstudioattachment_t *)((byte *)m_pStudioHeader + m_pStudioHeader->attachmentindex);

	for (i = 0; i < m_pStudioHeader->numattachments; i++)
		VectorTransform(pattachment[i].org, (*m_plighttransform)[pattachment[i].bone], m_pCurrentEntity->attachment[i]);
}

extern cvar_t *cl_vm_alpha;

void CStudioModelRenderer::StudioRenderModel(float *lightdir)
{
    // Apply alpha only to the local first-person viewmodel, restoring state below.
    bool isViewModel = (gEngfuncs.GetViewModel() == m_pCurrentEntity);
    int savedMode = m_pCurrentEntity->curstate.rendermode;
    int savedAmt = m_pCurrentEntity->curstate.renderamt;
    if (isViewModel && cl_vm_alpha && cl_vm_alpha->value < 255.0f) {
        m_pCurrentEntity->curstate.rendermode = kRenderTransTexture;
        m_pCurrentEntity->curstate.renderamt = (int)max(0.0f, min(255.0f, cl_vm_alpha->value));
    }
	IEngineStudio.SetChromeOrigin();

	int iSaveRenderMode =  m_pCurrentEntity->curstate.rendermode;
	int iSaveRenderFx = m_pCurrentEntity->curstate.renderfx;
	int iSaveRenderAmt = m_pCurrentEntity->curstate.renderamt;


	IEngineStudio.SetForceFaceFlags(0);
	StudioRenderFinal();

	if (iSaveRenderFx == kRenderFxGlowShell)
	{
		m_pCurrentEntity->curstate.renderfx = kRenderFxGlowShell;

		gEngfuncs.pTriAPI->SpriteTexture(m_pChromeSprite, 0.0f);

		IEngineStudio.SetForceFaceFlags(STUDIO_NF_CHROME);
		StudioRenderFinal();
	}


	m_pCurrentEntity->curstate.rendermode = iSaveRenderMode;
	m_pCurrentEntity->curstate.renderfx = iSaveRenderFx;
	m_pCurrentEntity->curstate.renderamt = iSaveRenderAmt;
    m_pCurrentEntity->curstate.rendermode = savedMode;
    m_pCurrentEntity->curstate.renderamt = savedAmt;
}

void CStudioModelRenderer::StudioRenderFinal_Software(void)
{
	int i;

	IEngineStudio.SetupRenderer(0);

	/*if (m_pCvarDrawEntities->value == 2)
	{
		IEngineStudio.StudioDrawBones();
	}
	else if (m_pCvarDrawEntities->value == 3)
	{
		IEngineStudio.StudioDrawHulls();
	}
	else*/
	{
		for (i = 0; i < m_pStudioHeader->numbodyparts; i++)
		{
			IEngineStudio.StudioSetupModel(i, (void **)&m_pBodyPart, (void **)&m_pSubModel);
			IEngineStudio.StudioDrawPoints();
		}
	}

	/*if (m_pCvarDrawEntities->value == 4)
	{
		gEngfuncs.pTriAPI->RenderMode(kRenderTransAdd);
		IEngineStudio.StudioDrawHulls();
		gEngfuncs.pTriAPI->RenderMode(kRenderNormal);
	}

	if (m_pCvarDrawEntities->value == 5)
		IEngineStudio.StudioDrawAbsBBox();*/

	IEngineStudio.RestoreRenderer();
}

int twice;

void CStudioModelRenderer::StudioRenderFinal_Hardware(void)
{
	int i;
	int rendermode;

	rendermode = IEngineStudio.GetForceFaceFlags() ? kRenderTransAdd : m_pCurrentEntity->curstate.rendermode;
	IEngineStudio.SetupRenderer(rendermode);

	/*if (m_pCvarDrawEntities->value == 2)
	{
		IEngineStudio.StudioDrawBones();
	}
	else if (m_pCvarDrawEntities->value == 3)
	{
		IEngineStudio.StudioDrawHulls();
	}
	else*/
	{
		for (i = 0; i < m_pStudioHeader->numbodyparts; i++)
		{
			IEngineStudio.StudioSetupModel(i, (void **)&m_pBodyPart, (void **)&m_pSubModel);

			if (m_fDoInterp)
				m_pCurrentEntity->trivial_accept = 0;

			IEngineStudio.GL_SetRenderMode(rendermode);
			IEngineStudio.StudioSetRenderamt(m_pCurrentEntity->curstate.renderamt);
			IEngineStudio.StudioDrawPoints();
		}
	}

	/*if (m_pCvarDrawEntities->value == 4)
	{
		gEngfuncs.pTriAPI->RenderMode(kRenderTransAdd);
		IEngineStudio.StudioDrawHulls();
		gEngfuncs.pTriAPI->RenderMode(kRenderNormal);
	}*/

	//if (m_pCvarDrawEntities->value == 5)
	//	IEngineStudio.StudioDrawAbsBBox();

	IEngineStudio.RestoreRenderer();
}

void CStudioModelRenderer::StudioRenderFinal(void)
{
	if (IEngineStudio.IsHardware())
		StudioRenderFinal_Hardware();
	else
		StudioRenderFinal_Software();
}

// ---- cl_shadows 2: a real shadow, shaped like the player and his weapon ----
// Every vertex of the player model (and of the weapon in his hands) is moved along the light
// direction onto the floor under the player. The flattened triangles are filled into a mask on
// the CPU (overlapping triangles just fill the same cells), then the cells are drawn as quads
// that never overlap, with a black texture whose alpha is the darkness. So the shadow has one
// even darkness. Edge cells get a lighter texture (anti-aliasing), from a finer mask.
// No texture is changed while playing (a few 4x4 textures, one per darkness value).
//   cl_shadow_alpha  - darkness 0..255 (default 90)
//   cl_shadow_res    - detail of the shadow, 32..256 cells (default 128)
//   cl_shadow_smooth - smoothing of the edges: 0 off, 1 (2x2), 2 (4x4) (default 1)
//   cl_shadow_weapon - 0/1 shadow of the weapon too (default 1)
//   cl_shadow_dirx/y - sideways tilt of the light direction (default 0.25 / 0.15)
#define SHADOW_MASK_MAX	512
#define SHADOW_RES_MAX	256
#define SHADOW_TRIS_MAX	12288

typedef void (*PFN_GLENABLE)(unsigned int);
typedef void (*PFN_GLBLEND)(unsigned int, unsigned int);
typedef void (*PFN_GLDEPTHMASK)(unsigned char);
typedef void (*PFN_GLCOLOR4F)(float, float, float, float);

struct ShadowGL
{
	bool tried;
	PFN_GLENABLE Enable;
	PFN_GLBLEND BlendFunc;
	PFN_GLDEPTHMASK DepthMask;
	PFN_GLCOLOR4F Color4f;
};

static ShadowGL &ShadowGLInit(void)
{
	static ShadowGL gl = { false };

	if (gl.tried)
		return gl;

	gl.tried = true;

	if (!gRenderAPI.GL_GetProcAddress)
		return gl;

	gl.Enable = (PFN_GLENABLE)gRenderAPI.GL_GetProcAddress("glEnable");
	gl.BlendFunc = (PFN_GLBLEND)gRenderAPI.GL_GetProcAddress("glBlendFunc");
	gl.DepthMask = (PFN_GLDEPTHMASK)gRenderAPI.GL_GetProcAddress("glDepthMask");
	gl.Color4f = (PFN_GLCOLOR4F)gRenderAPI.GL_GetProcAddress("glColor4f");

	return gl;
}

// a 4x4 black texture with the given alpha (made once per value, again after a map change)
static int ShadowTexture(int alpha)
{
	static int tex[256];
	char name[32];

	alpha = max(1, min(255, alpha));
	snprintf(name, sizeof(name), "*playershadow%d", alpha);

	if (tex[alpha] > 0 && gRenderAPI.GL_FindTexture && gRenderAPI.GL_FindTexture(name) <= 0)
		tex[alpha] = 0;

	if (tex[alpha] <= 0)
	{
		byte pixels[4 * 4 * 4];

		for (int i = 0; i < 16; i++)
		{
			pixels[i * 4 + 0] = 0;
			pixels[i * 4 + 1] = 0;
			pixels[i * 4 + 2] = 0;
			pixels[i * 4 + 3] = (byte)alpha;
		}

		const int existing = gRenderAPI.GL_FindTexture ? gRenderAPI.GL_FindTexture(name) : 0;

		tex[alpha] = existing > 0 ? existing : gRenderAPI.GL_CreateTexture(name, 4, 4, pixels,
			(texFlags_t)(TF_NOMIPMAP | TF_CLAMP | TF_HAS_ALPHA | TF_NEAREST));
	}

	return tex[alpha];
}

// fill one triangle (pixel coordinates) into the mask
static void ShadowFillTriangle(byte *mask, int size, float x0, float y0, float x1, float y1, float x2, float y2)
{
	const float area = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0);

	if (!(fabs(area) >= 1e-6f)) // also false for NaN
		return;

	// clamped before the conversion to int (huge values would overflow)
	const float lim = (float)size + 1.0f;
	int minx = (int)floor(max(-1.0f, min(lim, min(x0, min(x1, x2)))));
	int maxx = (int)ceil(max(-1.0f, min(lim, max(x0, max(x1, x2)))));
	int miny = (int)floor(max(-1.0f, min(lim, min(y0, min(y1, y2)))));
	int maxy = (int)ceil(max(-1.0f, min(lim, max(y0, max(y1, y2)))));

	minx = max(minx, 0); miny = max(miny, 0);
	maxx = min(maxx, size - 1); maxy = min(maxy, size - 1);

	const float inv = 1.0f / area;

	for (int y = miny; y <= maxy; y++)
	{
		const float py = y + 0.5f;

		for (int x = minx; x <= maxx; x++)
		{
			const float px = x + 0.5f;
			const float w0 = ((x1 - px) * (y2 - py) - (x2 - px) * (y1 - py)) * inv;
			const float w1 = ((x2 - px) * (y0 - py) - (x0 - px) * (y2 - py)) * inv;
			const float w2 = 1.0f - w0 - w1;

			if (w0 >= -0.01f && w1 >= -0.01f && w2 >= -0.01f)
				mask[y * size + x] = 1;
		}
	}
}

struct ShadowPlane
{
	Vector n, L, point, axisU, axisV;
	float denom;
};

// flattens the triangles of one model onto the floor plane (plane coordinates)
static int ShadowCollect(studiohdr_t *hdr, int body, float (*bones)[3][4], const ShadowPlane &sp,
						 float (*triUV)[2], int nTris, float *bounds)
{
	static float uv[8192][2];

	if (!hdr || hdr->numbodyparts <= 0)
		return nTris;

	mstudiobodyparts_t *pbodyparts = (mstudiobodyparts_t *)((byte *)hdr + hdr->bodypartindex);

	for (int bp = 0; bp < hdr->numbodyparts; bp++)
	{
		if (pbodyparts[bp].nummodels <= 0 || pbodyparts[bp].base <= 0)
			continue;

		const int sel = (body / pbodyparts[bp].base) % pbodyparts[bp].nummodels;
		mstudiomodel_t *psub = (mstudiomodel_t *)((byte *)hdr + pbodyparts[bp].modelindex) + sel;

		if (psub->numverts <= 0 || psub->numverts > 8192)
			continue;

		const byte *pvertbone = (const byte *)hdr + psub->vertinfoindex;
		const vec3_t *pverts = (const vec3_t *)((const byte *)hdr + psub->vertindex);

		for (int v = 0; v < psub->numverts; v++)
		{
			Vector p = sp.point;
			const int bone = pvertbone[v];

			if (bone < hdr->numbones)
			{
				Vector world;
				VectorTransform(pverts[v], bones[bone], world);

				float t = DotProduct(sp.n, sp.point - world) / sp.denom;

				if (t < 0.0f)
					t = 0.0f;

				p = world + sp.L * t;
			}

			const Vector d = p - sp.point;
			uv[v][0] = DotProduct(d, sp.axisU);
			uv[v][1] = DotProduct(d, sp.axisV);

			bounds[0] = min(bounds[0], uv[v][0]); bounds[1] = max(bounds[1], uv[v][0]);
			bounds[2] = min(bounds[2], uv[v][1]); bounds[3] = max(bounds[3], uv[v][1]);
		}

		mstudiomesh_t *pmesh = (mstudiomesh_t *)((byte *)hdr + psub->meshindex);

		for (int m = 0; m < psub->nummesh; m++, pmesh++)
		{
			const short *ptricmds = (const short *)((const byte *)hdr + pmesh->triindex);
			int count;

			while ((count = *(ptricmds++)) != 0)
			{
				const bool fan = count < 0;

				if (fan)
					count = -count;

				int first = ptricmds[0], prev1 = -1, prev2 = -1;

				for (int k = 0; k < count; k++, ptricmds += 4)
				{
					const int idx = ptricmds[0];

					if (idx < 0 || idx >= psub->numverts)
						continue;

					if (k == 0) { prev1 = idx; continue; }
					if (k == 1) { prev2 = idx; continue; }

					int a, b;

					if (fan) { a = first; b = prev2; prev2 = idx; }
					else { a = prev1; b = prev2; prev1 = prev2; prev2 = idx; }

					if (a < 0 || b < 0 || a >= psub->numverts || b >= psub->numverts || nTris >= SHADOW_TRIS_MAX)
						continue;

					triUV[nTris * 3 + 0][0] = uv[a][0];   triUV[nTris * 3 + 0][1] = uv[a][1];
					triUV[nTris * 3 + 1][0] = uv[b][0];   triUV[nTris * 3 + 1][1] = uv[b][1];
					triUV[nTris * 3 + 2][0] = uv[idx][0]; triUV[nTris * 3 + 2][1] = uv[idx][1];
					nTris++;
				}
			}
		}
	}

	return nTris;
}

void CStudioModelRenderer::StudioDrawPlanarShadow(entity_state_t *pplayer)
{
	static cvar_t *pAlpha = NULL, *pDirX, *pDirY, *pRes, *pSmooth, *pWeapon;
	static float triUV[SHADOW_TRIS_MAX * 3][2];
	static byte mask[SHADOW_MASK_MAX * SHADOW_MASK_MAX];
	static byte level[SHADOW_RES_MAX * SHADOW_RES_MAX];
	static float weaponBones[MAXSTUDIOBONES][3][4];

	if (!pAlpha)
	{
		pAlpha = CVAR_CREATE("cl_shadow_alpha", "90", FCVAR_ARCHIVE);
		pDirX = CVAR_CREATE("cl_shadow_dirx", "0.25", FCVAR_ARCHIVE);
		pDirY = CVAR_CREATE("cl_shadow_diry", "0.15", FCVAR_ARCHIVE);
		pRes = CVAR_CREATE("cl_shadow_res", "128", FCVAR_ARCHIVE);
		pSmooth = CVAR_CREATE("cl_shadow_smooth", "1", FCVAR_ARCHIVE);
		pWeapon = CVAR_CREATE("cl_shadow_weapon", "1", FCVAR_ARCHIVE);
	}

	if (!g_iXash || !IEngineStudio.IsHardware() || !pplayer)
		return;

	const int alpha = max(0, min(255, (int)pAlpha->value));

	if (alpha == 0)
		return;

	model_t *pModel = IEngineStudio.SetupPlayerModel(m_nPlayerIndex);

	if (!pModel)
		return;

	studiohdr_t *hdr = (studiohdr_t *)IEngineStudio.Mod_Extradata(pModel);

	// bone transforms of the player model were cached while it was drawn
	if (!hdr || hdr->numbodyparts == 0 || m_nCachedBones < hdr->numbones)
		return;

	// the floor under the player
	Vector origin = pplayer->origin;
	Vector endPoint = origin;
	pmtrace_t tr;

	endPoint.z -= 200.0f;

	gEngfuncs.pEventAPI->EV_SetUpPlayerPrediction(false, true);
	gEngfuncs.pEventAPI->EV_PushPMStates();
		gEngfuncs.pEventAPI->EV_SetSolidPlayers(-1);
		gEngfuncs.pEventAPI->EV_SetTraceHull(2);
		gEngfuncs.pEventAPI->EV_PlayerTrace(origin, endPoint, PM_STUDIO_IGNORE | PM_GLASS_IGNORE, -1, &tr);
	gEngfuncs.pEventAPI->EV_PopPMStates();

	if (tr.startsolid || tr.fraction >= 1.0f)
		return;

	ShadowPlane sp;

	sp.n = tr.plane.normal.Normalize();

	if (sp.n.z <= 0.7f) // too steep
		return;

	sp.L = Vector(pDirX->value, pDirY->value, -1.0f).Normalize();
	sp.denom = DotProduct(sp.n, sp.L);

	if (sp.denom > -0.2f)
		return;

	sp.point = tr.endpos + sp.n * 1.0f; // lifted a little, against z-fighting
	sp.axisU = CrossProduct(fabs(sp.n.x) < 0.9f ? Vector(1.0f, 0.0f, 0.0f) : Vector(0.0f, 1.0f, 0.0f), sp.n).Normalize();
	sp.axisV = CrossProduct(sp.n, sp.axisU);

	// ---- 1. flatten the player, then the weapon
	float bounds[4] = { 1e9f, -1e9f, 1e9f, -1e9f };
	int nTris = ShadowCollect(hdr, pplayer->body, m_rgCachedBoneTransform, sp, triUV, 0, bounds);

	if (pWeapon->value > 0.0f && pplayer->weaponmodel)
	{
		model_t *pWeaponModel = StudioPlayerWeaponModel(pplayer);
		studiohdr_t *whdr = pWeaponModel ? (studiohdr_t *)IEngineStudio.Mod_Extradata(pWeaponModel) : NULL;

		if (whdr && whdr->numbones > 0 && whdr->numbones <= MAXSTUDIOBONES)
		{
			// the weapon bones follow the player bones of the same name (like StudioMergeBones)
			mstudiobone_t *pbones = (mstudiobone_t *)((byte *)whdr + whdr->boneindex);

			for (int i = 0; i < whdr->numbones; i++)
			{
				int j;

				for (j = 0; j < m_nCachedBones; j++)
					if (!stricmp(pbones[i].name, m_nCachedBoneNames[j]))
						break;

				if (j < m_nCachedBones)
				{
					memcpy(weaponBones[i], m_rgCachedBoneTransform[j], sizeof(weaponBones[i]));
					continue;
				}

				// a bone of the weapon itself: its own offset and rotation (default pose)
				// on top of its parent, like StudioMergeBones does
				float local[3][4];
				vec4_t q;
				float ang[3] = { pbones[i].value[3], pbones[i].value[4], pbones[i].value[5] };

				AngleQuaternion(ang, q);
				QuaternionMatrix(q, local);
				local[0][3] = pbones[i].value[0];
				local[1][3] = pbones[i].value[1];
				local[2][3] = pbones[i].value[2];

				if (pbones[i].parent >= 0 && pbones[i].parent < i)
					ConcatTransforms(weaponBones[pbones[i].parent], local, weaponBones[i]);
				else
					ConcatTransforms(m_rgCachedBoneTransform[0], local, weaponBones[i]);
			}

			nTris = ShadowCollect(whdr, 0, weaponBones, sp, triUV, nTris, bounds);
		}
	}

	if (!nTris || bounds[1] <= bounds[0] || bounds[3] <= bounds[2])
		return;

	// ---- 2. fill the mask: res cells, each cell ss x ss mask pixels
	const int res = max(32, min(SHADOW_RES_MAX, (int)pRes->value));
	int ss = 1 << max(0, min(2, (int)pSmooth->value));

	while (res * ss > SHADOW_MASK_MAX && ss > 1)
		ss >>= 1;

	const int size = res * ss;
	const float cu = (bounds[0] + bounds[1]) * 0.5f, cv = (bounds[2] + bounds[3]) * 0.5f;
	const float half = max(bounds[1] - bounds[0], bounds[3] - bounds[2]) * 0.5f + 1.0f;
	const float scale = size / (half * 2.0f);

	memset(mask, 0, size * size);

	for (int i = 0; i < nTris; i++)
	{
		const float *p0 = triUV[i * 3 + 0], *p1 = triUV[i * 3 + 1], *p2 = triUV[i * 3 + 2];

		ShadowFillTriangle(mask, size,
			(p0[0] - cu + half) * scale, (p0[1] - cv + half) * scale,
			(p1[0] - cu + half) * scale, (p1[1] - cv + half) * scale,
			(p2[0] - cu + half) * scale, (p2[1] - cv + half) * scale);
	}

	// coverage of every cell: 0 empty .. 4 full
	const int total = ss * ss;

	for (int y = 0; y < res; y++)
	{
		for (int x = 0; x < res; x++)
		{
			int cnt = 0;

			for (int sy = 0; sy < ss; sy++)
				for (int sx = 0; sx < ss; sx++)
					cnt += mask[(y * ss + sy) * size + x * ss + sx];

			level[y * res + x] = (byte)((cnt * 4 + total / 2) / total);
		}
	}

	// ---- 3. draw
	ShadowGL &gl = ShadowGLInit();
	const float cell = (half * 2.0f) / res;
	const Vector origin2d = sp.point + sp.axisU * (cu - half) + sp.axisV * (cv - half);

	gEngfuncs.pTriAPI->RenderMode(kRenderTransTexture);
	gEngfuncs.pTriAPI->CullFace(TRI_NONE);

	if (gl.Enable && gl.BlendFunc)
	{
		gl.Enable(0x0BE2); // GL_BLEND
		gl.BlendFunc(0x0302, 0x0303); // SRC_ALPHA, ONE_MINUS_SRC_ALPHA
	}

	if (gl.DepthMask)
		gl.DepthMask(0);

	// lv 4: runs of full cells; lv 1..3: single edge cells, lighter
	for (int lv = 4; lv >= 1; lv--)
	{
		const int tex = ShadowTexture(alpha * lv / 4);

		if (tex <= 0 || alpha * lv / 4 < 1)
			continue;

		gRenderAPI.GL_Bind(0, tex);
		gEngfuncs.pTriAPI->Color4ub(255, 255, 255, 255);

		if (gl.Color4f)
			gl.Color4f(1.0f, 1.0f, 1.0f, 1.0f);

		int quads = 0;

		gEngfuncs.pTriAPI->Begin(TRI_TRIANGLES);

		for (int y = 0; y < res; y++)
		{
			int x = 0;

			while (x < res)
			{
				if (level[y * res + x] != lv)
				{
					x++;
					continue;
				}

				const int x0 = x;

				x++;

				if (lv == 4)
				{
					while (x < res && level[y * res + x] == 4)
						x++;
				}

				Vector q0 = origin2d + sp.axisU * (x0 * cell) + sp.axisV * (y * cell);
				Vector q1 = origin2d + sp.axisU * (x * cell) + sp.axisV * (y * cell);
				Vector q2 = origin2d + sp.axisU * (x * cell) + sp.axisV * ((y + 1) * cell);
				Vector q3 = origin2d + sp.axisU * (x0 * cell) + sp.axisV * ((y + 1) * cell);

				gEngfuncs.pTriAPI->TexCoord2f(0.5f, 0.5f);
				gEngfuncs.pTriAPI->Vertex3fv(q0);
				gEngfuncs.pTriAPI->Vertex3fv(q1);
				gEngfuncs.pTriAPI->Vertex3fv(q2);
				gEngfuncs.pTriAPI->Vertex3fv(q0);
				gEngfuncs.pTriAPI->Vertex3fv(q2);
				gEngfuncs.pTriAPI->Vertex3fv(q3);

				// keep every batch small
				if (++quads >= 128)
				{
					quads = 0;
					gEngfuncs.pTriAPI->End();
					gEngfuncs.pTriAPI->Begin(TRI_TRIANGLES);
				}
			}
		}

		gEngfuncs.pTriAPI->End();
	}

	if (gl.DepthMask)
		gl.DepthMask(1);

	gEngfuncs.pTriAPI->RenderMode(kRenderNormal);
}

void CStudioModelRenderer::StudioSetShadowSprite(int idx)
{
	m_iShadowSprite = idx;
}

void CStudioModelRenderer::StudioDrawShadow( Vector origin, float scale )
{
	Vector endPoint = origin;
	Vector p1, p2, p3, p4;
	pmtrace_t pmtrace;

	endPoint.z -= 150.0f;

	gEngfuncs.pEventAPI->EV_SetUpPlayerPrediction( false, true );
	gEngfuncs.pEventAPI->EV_PushPMStates( );
		gEngfuncs.pEventAPI->EV_SetSolidPlayers( -1 );
		gEngfuncs.pEventAPI->EV_SetTraceHull( 2 );
		gEngfuncs.pEventAPI->EV_PlayerTrace( origin, endPoint, PM_STUDIO_IGNORE | PM_GLASS_IGNORE, -1, &pmtrace );
	gEngfuncs.pEventAPI->EV_PopPMStates( );

	// don't allow shadow if player in solid area
	if( pmtrace.startsolid )
		return;

	// don't allow shadow if doesn't hit anything
	if( pmtrace.fraction >= 1.0f )
		return;

	pmtrace.plane.normal = pmtrace.plane.normal.Normalize( );

	// don't allow shadow on too lean planes
	if( pmtrace.plane.normal.z <= 0.7 )
		return;

	pmtrace.plane.normal = pmtrace.plane.normal * scale * ( 1.0 - pmtrace.fraction );


	// add 2.0f to Z, for avoid Z-fighting
	p1.x = pmtrace.endpos.x - pmtrace.plane.normal.z;
	p1.y = pmtrace.endpos.y + pmtrace.plane.normal.z;
	p1.z = pmtrace.endpos.z + 2.0f + pmtrace.plane.normal.x - pmtrace.plane.normal.y;

	p2.x = pmtrace.endpos.x + pmtrace.plane.normal.z;
	p2.y = pmtrace.endpos.y + pmtrace.plane.normal.z;
	p2.z = pmtrace.endpos.z + 2.0f - pmtrace.plane.normal.x - pmtrace.plane.normal.y;

	p3.x = pmtrace.endpos.x + pmtrace.plane.normal.z;
	p3.y = pmtrace.endpos.y - pmtrace.plane.normal.z;
	p3.z = pmtrace.endpos.z + 2.0f - pmtrace.plane.normal.x + pmtrace.plane.normal.y;

	p4.x = pmtrace.endpos.x - pmtrace.plane.normal.z;
	p4.y = pmtrace.endpos.y - pmtrace.plane.normal.z;
	p4.z = pmtrace.endpos.z + 2.0f + pmtrace.plane.normal.x + pmtrace.plane.normal.y;

	IEngineStudio.StudioRenderShadow( m_iShadowSprite, p1, p2, p3, p4 );
}
