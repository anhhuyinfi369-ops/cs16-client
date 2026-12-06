/*
PCHandPreview.cpp -- v_ model preview for the "CSO hands" tab of Advanced Settings

Draws a weapon view model (ui_hand_preview, default models/v_m4a1.mdl) like a small
game screen, with the hands chosen by cl_hand_female and the tattoo pictures chosen by
cl_hand_tattoo_m / cl_hand_tattoo_f (models/texture/hands/). The same rules as the
client (StudioModelRenderer.cpp) pick the pictures, so what you see here is what the
weapon looks like in the game.

The engine draws menu models with its own renderer: the model is shown the way it is
stored in the file, without the cl_righthand flip of the game.
*/

#include "extdll_menu.h"
#include "BaseMenu.h"
#include "PlayerModelView.h" // HLSDK entity / model / viewpass types
#include <stdio.h>
#include <string.h>
#include <math.h>

// ---- the parts of the studio model format we need (studio.h is not in the menu SDK)
namespace uihand
{
struct studiohdr_t
{
	int id, version;
	char name[64];
	int length;
	vec3_t eyeposition, min, max, bbmin, bbmax;
	int flags;
	int numbones, boneindex;
	int numbonecontrollers, bonecontrollerindex;
	int numhitboxes, hitboxindex;
	int numseq, seqindex;
	int numseqgroups, seqgroupindex;
	int numtextures, textureindex, texturedataindex;
	int numskinref, numskinfamilies, skinindex;
	int numbodyparts, bodypartindex;
	int numattachments, attachmentindex;
	int soundtable, soundindex, soundgroups, soundgroupindex;
	int numtransitions, transitionindex;
};

struct mstudiotexture_t
{
	char name[64];
	int flags, width, height, index;
};

struct mstudiobodyparts_t
{
	char name[64];
	int nummodels, base, modelindex;
};

struct mstudiomodel_t
{
	char name[64];
	int type;
	float boundingradius;
	int nummesh, meshindex;
	int numverts, vertinfoindex, vertindex;
	int numnorms, norminfoindex, normindex;
	int numgroups, groupindex;
};
}

#define EXTTEX_DIR "models/texture/"

static const char *s_szTattoos[] = {
	"", "Bamboo", "CSO_World_Championship", "Custom", "Dione", "Dragon", "Flame", "Gluttony",
	"Letters_1", "Letters_2", "Letters_3", "Mad_Mechanic", "Neid_and_Zavist", "Phobos",
	"Poison_Fire", "Rusty_Scorpion", "Snake", "Snow", "Tiger"
};
#define NUM_TATTOOS ( (int)( sizeof( s_szTattoos ) / sizeof( s_szTattoos[0] )))

struct uiHandKind_t { const char *texname; const char *file; bool female; };
static const uiHandKind_t s_kinds[] = {
	{ "cso_highq_hand_512",       "Man_Short",  false },
	{ "cso_highq_hand__long_512", "Man_Long",   false },
	{ "cso_girl_hand",            "Girl_Short", true },
	{ "cso_girl_hand_long",       "Girl_Long",  true },
};

static cl_entity_t s_ent;
static char s_szModel[128] = "";
static void *s_pAppliedHdr = NULL;
static int s_iAppliedM = -1, s_iAppliedF = -1;

static bool HasNoCase( const char *s, const char *sub )
{
	size_t n = strlen( sub );
	for( ; *s; s++ )
		if( !strncasecmp( s, sub, n ))
			return true;
	return false;
}

static int TattooIndex( const char *cvar )
{
	int i = (int)EngFuncs::GetCvarFloat( cvar );
	return ( i < 0 || i >= NUM_TATTOOS ) ? 0 : i;
}

// picture for the menu (own copy, the game keeps its own with mipmaps)
static int LoadPic( const char *pathNoExt )
{
	static const char *exts[] = { ".bmp", ".tga", ".png" };
	for( size_t e = 0; e < sizeof( exts ) / sizeof( exts[0] ); e++ )
	{
		char path[256];
		snprintf( path, sizeof( path ), "%s%s", pathNoExt, exts[e] );
		int len = 0;
		byte *buf = EngFuncs::COM_LoadFile( path, &len );
		if( !buf )
			continue;
		char name[300];
		snprintf( name, sizeof( name ), "uihand/%s", path );
		int pic = len > 0 ? EngFuncs::PIC_Load( name, buf, len, 0 ) : 0;
		EngFuncs::COM_FreeFile( buf );
		if( pic )
			return pic;
	}
	return 0;
}

static int FindPic( const char *mdlbase, const char *file )
{
	char p[256];
	snprintf( p, sizeof( p ), EXTTEX_DIR "%s/%s", mdlbase, file );
	int pic = LoadPic( p );
	if( pic )
		return pic;
	snprintf( p, sizeof( p ), EXTTEX_DIR "%s", file );
	return LoadPic( p );
}

static void ApplyTextures( model_t *mod, uihand::studiohdr_t *hdr )
{
	if( hdr->numtextures <= 0 || hdr->textureindex <= 0 )
		return;

	char mdlbase[64];
	{
		const char *n = mod->name, *slash = strrchr( n, '/' );
		if( slash ) n = slash + 1;
		strncpy( mdlbase, n, sizeof( mdlbase ) - 1 );
		mdlbase[sizeof( mdlbase ) - 1] = 0;
		char *dot = strrchr( mdlbase, '.' );
		if( dot ) *dot = 0;
	}

	uihand::mstudiotexture_t *ptex = (uihand::mstudiotexture_t *)((byte *)hdr + hdr->textureindex);
	for( int i = 0; i < hdr->numtextures; i++ )
	{
		uihand::mstudiotexture_t *t = &ptex[i];
		if( t->name[0] != '#' && t->width * t->height > 64 )
			continue;

		// the client keeps some state after the 56th byte of the name
		char base[64];
		strncpy( base, t->name, 56 );
		base[56] = 0;
		char *dot = strrchr( base, '.' );
		if( dot ) *dot = 0;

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

		int pic = 0;
		if( codedW > 0 && codedH > 0 )
		{
			for( size_t k = 0; k < sizeof( s_kinds ) / sizeof( s_kinds[0] ); k++ )
			{
				if( strcasecmp( shortname, s_kinds[k].texname ))
					continue;
				int tat = TattooIndex( s_kinds[k].female ? "cl_hand_tattoo_f" : "cl_hand_tattoo_m" );
				if( tat > 0 )
				{
					char p[256];
					snprintf( p, sizeof( p ), EXTTEX_DIR "hands/%s_%s_%dx%d", s_szTattoos[tat], s_kinds[k].file, codedW, codedH );
					pic = LoadPic( p );
				}
				break;
			}
		}
		if( !pic )
			pic = FindPic( mdlbase, base );
		if( !pic && shortname != base )
			pic = FindPic( mdlbase, shortname );

		if( pic )
		{
			t->index = pic;
			if( codedW > 0 && codedH > 0 )
			{
				t->width = codedW;
				t->height = codedH;
			}
			else if( t->width * t->height <= 64 )
			{
				t->width = EngFuncs::PIC_Width( pic );
				t->height = EngFuncs::PIC_Height( pic );
			}
		}
	}
}

// body value with the male / female hands (same rule as the client's cl_hand_female)
static int HandBody( uihand::studiohdr_t *hdr, int body )
{
	const bool female = EngFuncs::GetCvarFloat( "cl_hand_female" ) > 0.0f;
	uihand::mstudiobodyparts_t *parts = (uihand::mstudiobodyparts_t *)((byte *)hdr + hdr->bodypartindex);
	for( int i = 0; i < hdr->numbodyparts; i++ )
	{
		uihand::mstudiobodyparts_t *bp = &parts[i];
		if( bp->nummodels < 2 || bp->base <= 0 || !HasNoCase( bp->name, "hand" ))
			continue;
		uihand::mstudiomodel_t *models = (uihand::mstudiomodel_t *)((byte *)hdr + bp->modelindex);
		int fi = -1, mi = -1;
		for( int m = 0; m < bp->nummodels; m++ )
		{
			bool isF = HasNoCase( models[m].name, "female" ) || HasNoCase( models[m].name, "girl" ) || HasNoCase( models[m].name, "woman" );
			if( isF ) { if( fi < 0 ) fi = m; }
			else if( mi < 0 ) mi = m;
		}
		if( fi < 0 ) fi = 1;
		if( mi < 0 ) mi = 0;
		int want = female ? fi : mi;
		int cur = ( body / bp->base ) % bp->nummodels;
		body += ( want - cur ) * bp->base;
	}
	return body;
}

// x, y, w, h: screen pixels. Returns false when the model can't be shown.
bool PC_DrawHandPreview( int x, int y, int w, int h )
{
	const char *path = EngFuncs::GetCvarString( "ui_hand_preview" );
	if( !path || !path[0] )
		path = "models/v_m4a1.mdl";

	if( strcmp( path, s_szModel ))
	{
		strncpy( s_szModel, path, sizeof( s_szModel ) - 1 );
		s_szModel[sizeof( s_szModel ) - 1] = 0;
		memset( &s_ent, 0, sizeof( s_ent ));
		if( EngFuncs::FileExists( s_szModel ))
			EngFuncs::SetModel( &s_ent, s_szModel );
		s_ent.curstate.animtime = gpGlobals->time;
		s_ent.curstate.sequence = 0; // idle
		s_ent.curstate.framerate = 1.0f;
		s_ent.curstate.scale = 1.0f;
		s_ent.curstate.number = 1;
		s_ent.curstate.effects = EF_FULLBRIGHT;
		for( int i = 0; i < 4; i++ )
			s_ent.curstate.controller[i] = s_ent.latched.prevcontroller[i] = 127;
		s_pAppliedHdr = NULL;
	}

	model_t *mod = s_ent.model;
	if( !mod || mod->type != mod_studio || !mod->cache.data )
	{
		s_szModel[0] = 0; // try again next frame (the file may be added later)
		return false;
	}

	uihand::studiohdr_t *hdr = (uihand::studiohdr_t *)mod->cache.data;

	int m = TattooIndex( "cl_hand_tattoo_m" ), f = TattooIndex( "cl_hand_tattoo_f" );
	if( s_pAppliedHdr != hdr || m != s_iAppliedM || f != s_iAppliedF )
	{
		ApplyTextures( mod, hdr );
		s_pAppliedHdr = hdr;
		s_iAppliedM = m;
		s_iAppliedF = f;
	}
	s_ent.curstate.body = HandBody( hdr, 0 );

	ref_viewpass_t rvp;
	memset( &rvp, 0, sizeof( rvp ));
	rvp.viewport[0] = x;
	rvp.viewport[1] = y;
	rvp.viewport[2] = w;
	rvp.viewport[3] = h;
	// eyes where the player's are (arms stay whole), looking down-left at the gun and hands
	rvp.viewangles[0] = EngFuncs::GetCvarFloat( "ui_hand_preview_pitch" );
	rvp.viewangles[1] = EngFuncs::GetCvarFloat( "ui_hand_preview_yaw" );
	float fov = EngFuncs::GetCvarFloat( "ui_hand_preview_fov" );
	if( fov < 20.0f || fov > 120.0f ) fov = 60.0f;
	rvp.fov_x = fov;
	float fx = w / tan( fov * ( M_PI / 180.0 ) * 0.5 );
	rvp.fov_y = atan( h / fx ) * ( 180.0 / M_PI ) * 2.0f;

	EngFuncs::ClearScene();
	EngFuncs::CL_CreateVisibleEntity( ET_NORMAL, &s_ent );
	EngFuncs::RenderScene( &rvp );
	return true;
}
