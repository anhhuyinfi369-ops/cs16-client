/*
mapdetail.cpp -- [mapdetail] sharper walls and floors on every map, and the shape of the picture (4:3, 16:9)

1. Grain: the engine can draw a fine "detail texture" over the pictures of a map, but only for maps that come
   with a list, maps/<map>_detail.txt. Here the list is made for every map while it is being joined: the
   pictures of the .bsp are sorted into stone, wood, metal, ground and grass (the letters of
   sound/materials.txt, then the name, then the colour). The grain itself is in mapdetail_art.h.
   A list that came with the map (no s_mark in its first line) is never changed.

   cl_map_detail 2        0 = off, 1 = light, 2 = medium, 3 = strong; works at once

2. Shape of the picture, for screens that are wider:

   cl_aspect 0            0 = like the screen, 1 = 4:3, 2 = 16:9
   cl_aspect_stretch 1    1 = pulled over the whole screen (enemies look wider), 0 = black bars at the sides

   The engine always makes a picture as wide as the screen. Stretched: the viewport is made wider than the
   screen, so the sides fall off and the middle fills it. HUD and touch buttons stay as they are.
*/

#include "hud.h"
#include "cl_util.h"
#include "parsemsg.h"
#include "triangleapi.h"
#include "ref_params.h"
#include "com_model.h"
#include "render_api.h"
#include "pm_shared.h"
#include "mapdetail.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <string>
#include <vector>

#include "mapdetail_art.h"

extern render_api_t gRenderAPI;
extern int g_iUser1;
bool Studio_Active( void ); // studio_build.cpp

static cvar_t *s_pDetail, *s_pAspect, *s_pStretch;

/* ---------------------------------------------------------------- grain */

enum { MD_STONE, MD_WOOD, MD_WOODH, MD_METAL, MD_GROUND, MD_GRASS, MD_MATS, MD_NONE = -1 };
#define MD_LEVELS 3
#define MD_SIZE   256
#define MD_UNITS  56.0f // one picture of the grain covers this much of a wall

static const char s_mark[] = "// cs16-client: automatic list, will be written again";
static const struct { const char *name; const char *const *art; bool side; float power; } s_mat[MD_MATS] =
{
	{ "stone", s_stone, false, 17 }, { "wood", s_wood, false, 19 }, { "woodh", s_wood, true, 19 },
	{ "metal", s_metal, false, 12 }, { "ground", s_ground, false, 24 }, { "grass", s_grass, false, 24 },
};

// the start of the engine's texture_t (common/com_model.h of Xash3D); the one in this source is the old one
struct mdtexture_t
{
	char name[16];
	unsigned int width, height;
	int gl_texturenum;
	struct msurface_s *texturechain;
	int anim_total, anim_min, anim_max;
	mdtexture_t *anim_next, *alternate_anims;
	unsigned short fb_texturenum, dt_texturenum;
};

struct mditem_t { char name[16]; int mat; };
static std::vector<mditem_t> s_items;  // pictures of this map that have a grain from here
static std::string s_map;              // the map the list was made for
static int s_tex[MD_MATS][MD_LEVELS];  // textures of the engine
static bool s_bFresh;                  // the map is not ready yet
static float s_flNext;

static void MD_TexName( char *out, size_t size, int mat, int level )
{
	// level 1 (medium) is the one in the list, without a number
	if( level == 1 ) snprintf( out, size, "gfx/detail/cs16_%s", s_mat[mat].name );
	else snprintf( out, size, "gfx/detail/cs16_%s%d", s_mat[mat].name, level );
}

static int MD_Value( char c )
{
	return c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : 63;
}

// finds or makes the texture
static int MD_Texture( int mat, int level )
{
	char name[64];
	MD_TexName( name, sizeof( name ), mat, level );
	int tex = gRenderAPI.GL_FindTexture( name );
	if( tex > 0 )
		return tex;

	static byte grey[MD_SIZE * MD_SIZE + 8];
	int n = 0, bits = 0, have = 0;
	double sum = 0;
	for( const char *const *part = s_mat[mat].art; *part; part++ )
	{
		for( const char *p = *part; *p && *p != '='; p++ )
		{
			bits = bits << 6 | MD_Value( *p );
			have += 6;
			while( have >= 4 && n < MD_SIZE * MD_SIZE )
			{
				have -= 4;
				sum += grey[n++] = bits >> have & 15;
			}
			bits &= ( 1 << have ) - 1;
		}
	}
	if( n < MD_SIZE * MD_SIZE )
		return 0;

	// 127.5 = the wall stays as it is, so the middle of the grain must be exactly there
	static const float power[MD_LEVELS] = { 0.55f, 1.0f, 1.6f };
	const float mid = (float)( sum / n ), k = s_mat[mat].power * power[level] / 2.5f;
	std::vector<byte> rgba( MD_SIZE * MD_SIZE * 4 );
	for( int y = 0; y < MD_SIZE; y++ ) for( int x = 0; x < MD_SIZE; x++ )
	{
		const int i = s_mat[mat].side ? x * MD_SIZE + y : y * MD_SIZE + x;
		const float v = 128.0f + ( grey[i] - mid ) * k;
		byte *o = &rgba[( y * MD_SIZE + x ) * 4];
		o[0] = o[1] = o[2] = (byte)max( 0.0f, min( v, 255.0f ));
		o[3] = 255;
	}
	tex = gRenderAPI.GL_CreateTexture( name, MD_SIZE, MD_SIZE, &rgba[0], (texFlags_t)0 );
	return tex > 0 ? tex : 0;
}

static bool MD_Has( const char *name, const char *const *words )
{
	for( ; *words; words++ )
		if( strstr( name, *words )) return true;
	return false;
}

// pix: 8 bit picture with its palette, NULL = it is in a .wad
static int MD_Material( const char *texname, const byte *pix, const byte *pal, int w, int h )
{
	char name[17];
	int i;
	for( i = 0; i < 16 && texname[i]; i++ ) name[i] = (char)tolower( (byte)texname[i] );
	name[i] = 0;

	static const char *const none[] = { "sky", "aaatrigger", "clip", "null", "origin", "hint", "skip", "trigger", "black", "glass", "water", "scroll", "window", "light", "neon", "screen", "monitor", NULL };
	static const char *const grass[] = { "grass", "hedge", "leaf", "leaves", "bush", "moss", "ivy", NULL };
	static const char *const ground[] = { "sand", "dirt", "mud", "ground", "grnd", "gravel", "snow", "soil", "dune", NULL };
	static const char *const wood[] = { "wood", "wd_", "plank", "crate", "parquet", "bamboo", "bark", "log_", "shelf", "table", "barn", "palette", "pallet", NULL };
	static const char *const metal[] = { "metal", "steel", "iron", "rust", "pipe", "vent", "grate", "duct", "truck", "car_", "contain", "cntr", "barrel", "mtl", "generic_met", "girder", "ladder", NULL };
	static const char *const stone[] = { "brick", "stone", "wall", "conc", "cement", "plaster", "rock", "tile", "marble", "roof", "floor", "flr", "road", "street", "asphalt", "stucco", NULL };

	if( !name[0] || name[0] == '{' || name[0] == '!' || name[0] == '*' || name[0] == '~' )
		return MD_NONE;
	const char *p = name;
	if( *p == '+' || *p == '-' ) p += p[1] ? 2 : 1;
	if( strncmp( p, "stu_", 4 ) ? MD_Has( p, none ) : strstr( p, "glass" ) || strstr( p, "neon" ) || strstr( p, "window" ))
		return MD_NONE;

	int mat = MD_NONE;
	const bool green = MD_Has( p, grass );
	char type = 'C';
	if( !strncmp( p, "stu_", 4 ) && p[4] && p[5] == '_' ) // map builder: the letter is in the name
		type = (char)toupper( p[4] );
	else
	{
		char find[17];
		strncpy( find, texname + ( p - name ), 16 );
		find[16] = 0;
		find[12] = 0; // the table of pm_shared has 12 letters
		type = PM_FindTextureType( find );
	}
	switch( type )
	{
	case 'M': case 'V': case 'G': mat = MD_METAL; break;
	case 'W': mat = MD_WOOD; break;
	case 'D': case 'N': mat = green ? MD_GRASS : MD_GROUND; break;
	case 'T': mat = MD_STONE; break;
	case 'P': case 'Y': case 'F': return MD_NONE;
	}
	const bool sure = mat != MD_NONE;
	if( !sure )
		mat = green ? MD_GRASS : MD_Has( p, wood ) ? MD_WOOD : MD_Has( p, metal ) ? MD_METAL : MD_Has( p, ground ) ? MD_GROUND : MD_Has( p, stone ) ? MD_STONE : MD_NONE;
	const bool named = mat != MD_NONE;
	if( !named ) mat = MD_STONE;
	if( !pix || w < 8 || h < 8 )
		return mat;

	// colour, and the direction of the lines: changes along x and along y
	double rgb[3] = { 0, 0, 0 }, dx = 0, dy = 0;
	int n = 0;
	for( int y = 0; y + 1 < h; y += 2 ) for( int x = 0; x + 1 < w; x += 2, n++ )
	{
		const byte *a = pal + pix[y * w + x] * 3, *b = pal + pix[y * w + x + 1] * 3, *c = pal + pix[( y + 1 ) * w + x] * 3;
		for( int k = 0; k < 3; k++ )
		{
			rgb[k] += a[k];
			dx += abs( a[k] - b[k] );
			dy += abs( a[k] - c[k] );
		}
	}
	if( !named || ( mat == MD_GROUND && type == 'D' ))
		if( rgb[1] > rgb[0] * 1.08 && rgb[1] > rgb[2] * 1.25 ) mat = MD_GRASS; // green
	if( mat == MD_WOOD && dy > dx * 1.1 )
		mat = MD_WOODH;
	return mat;
}

static int MD_Int( const byte *p ) { return p[0] | p[1] << 8 | p[2] << 16 | p[3] << 24; }

// the list for this map: read the pictures of the .bsp
static void MD_MakeList( const char *map )
{
	s_items.clear();
	char file[96];
	strncpy( file, map, sizeof( file ) - 1 );
	file[sizeof( file ) - 1] = 0;
	char *dot = strrchr( file, '.' );
	if( !dot || strlen( file ) + 12 > sizeof( file ))
		return;
	strcpy( dot, "_detail.txt" );

	std::string old;
	int len = 0;
	if( byte *text = gEngfuncs.COM_LoadFile( file, 5, &len ))
	{
		old.assign( (const char *)text, len > 0 ? len : 0 );
		gEngfuncs.COM_FreeFile( text );
		if( strncmp( old.c_str(), s_mark, sizeof( s_mark ) - 1 ))
			return; // made by somebody
	}

	len = 0;
	byte *bsp = gEngfuncs.COM_LoadFile( (char *)map, 5, &len );
	if( !bsp )
		return; // still being downloaded
	std::string text = s_mark;
	text += "\n";
	const int lump = 4 + 2 * 8; // LUMP_TEXTURES
	const int ofs = len > lump + 8 ? MD_Int( bsp + lump ) : -1, size = ofs >= 0 ? MD_Int( bsp + lump + 4 ) : 0;
	if( ofs >= 0 && size >= 4 && ofs <= len - 4 && size <= len - ofs )
	{
		const byte *base = bsp + ofs;
		const int count = MD_Int( base );
		for( int i = 0; i < count && i < 4096 && 8 + i * 4 <= size; i++ )
		{
			const int at = MD_Int( base + 4 + i * 4 );
			if( at < 0 || at > size - 40 )
				continue;
			const byte *m = base + at;
			mditem_t it;
			memcpy( it.name, m, 16 );
			it.name[15] = 0;
			const int w = MD_Int( m + 16 ), h = MD_Int( m + 20 ), o0 = MD_Int( m + 24 ), o3 = MD_Int( m + 36 );
			if( w < 1 || h < 1 || w > 4096 || h > 4096 )
				continue;
			const int small = ( w / 8 ) * ( h / 8 );
			const bool inside = o0 >= 40 && o3 > o0 && o0 <= size - at - w * h && o3 <= size - at - small - 2 - 768;
			it.mat = MD_Material( it.name, inside ? m + o0 : NULL, inside ? m + o3 + small + 2 : NULL, w, h );
			if( it.mat == MD_NONE || strpbrk( it.name, " \t\"" ))
				continue;
			s_items.push_back( it );
			char line[96];
			snprintf( line, sizeof( line ), "%s detail/cs16_%s %.3f %.3f\n", it.name, s_mat[it.mat].name, w / MD_UNITS, h / MD_UNITS );
			text += line;
		}
	}
	gEngfuncs.COM_FreeFile( bsp );
	if( text != old && gRenderAPI.pfnSaveFile )
		gRenderAPI.pfnSaveFile( file, text.c_str(), (int)text.size( ));
}

static int MD_Level( void )
{
	return s_pDetail ? max( 0, min( (int)s_pDetail->value, MD_LEVELS )) : 0;
}

// the chosen strength, on the pictures that the engine has connected with the grain
static void MD_Apply( void )
{
	const cl_entity_t *world = gEngfuncs.GetEntityByIndex( 0 );
	model_t *m = world ? world->model : NULL;
	if( !m || m->type != mod_brush || m->numtextures < 1 || m->numtextures > 8192 || !m->textures || strcmp( m->name, s_map.c_str( )))
		return;
	const int level = max( MD_Level() - 1, 0 );
	int was[MD_MATS][MD_LEVELS];
	memcpy( was, s_tex, sizeof( was ));
	for( size_t k = 0; k < s_items.size(); k++ )
		s_tex[s_items[k].mat][level] = -1;
	for( int i = 0; i < MD_MATS; i++ )
		if( s_tex[i][level] == -1 ) s_tex[i][level] = MD_Texture( i, level ); // also when the engine has freed it with the last map

	for( int i = 0; i < m->numtextures; i++ )
	{
		mdtexture_t *t = (mdtexture_t *)m->textures[i];
		if( !t || !t->dt_texturenum )
			continue;
		for( size_t k = 0; k < s_items.size(); k++ )
		{
			if( strncmp( t->name, s_items[k].name, 15 ))
				continue;
			const int mat = s_items[k].mat, tex = s_tex[mat][level];
			// only a number that was given out here is replaced
			bool mine = false;
			for( int l = 0; l < MD_LEVELS; l++ ) mine |= t->dt_texturenum == was[mat][l];
			if( mine && tex > 0 ) t->dt_texturenum = (unsigned short)tex;
			break;
		}
	}
}

void MapDetail_Init( void )
{
	s_pDetail  = CVAR_CREATE( "cl_map_detail", "2", FCVAR_ARCHIVE );
	s_pAspect  = CVAR_CREATE( "cl_aspect", "0", FCVAR_ARCHIVE );
	s_pStretch = CVAR_CREATE( "cl_aspect_stretch", "1", FCVAR_ARCHIVE );
	CVAR_CREATE( "_cl_picture_ready", "1", 0 ); // for the menu: this library knows cl_aspect and cl_map_detail

	// points of the world on the screen: every part of the HUD asks here
	MapDetail_HookTriAPI();
}

// HUD_Frame: also while a map is being joined
void MapDetail_Frame( void )
{
	MapDetail_HookTriAPI();
	if( !gRenderAPI.GL_CreateTexture || !gRenderAPI.GL_FindTexture || !s_pDetail )
		return;
	static int level = -1;
	const char *map = gEngfuncs.pfnGetLevelName();
	if( !map || !map[0] )
	{
		s_map.clear();
		return;
	}
	const cl_entity_t *world = gEngfuncs.GetEntityByIndex( 0 );
	const bool ready = world && world->model && !strcmp( world->model->name, map );
	if( s_map != map )
	{
		s_map = map;
		s_bFresh = true;
		MD_MakeList( map );
		for( size_t i = 0; i < s_items.size(); i++ )
			s_tex[s_items[i].mat][1] = MD_Texture( s_items[i].mat, 1 );
		gEngfuncs.Cvar_SetValue( "r_detailtextures", 1 ); // or the engine does not read the list
		return;
	}
	if( !ready )
	{
		s_bFresh = true;
		return;
	}

	static float last;
	const float now = gEngfuncs.GetClientTime();
	if( now < last ) s_flNext = 0;
	last = now;
	if( s_bFresh && !gEngfuncs.GetLocalPlayer( ))
		return;
	if( !s_bFresh && level == MD_Level() && now < s_flNext )
		return;
	s_bFresh = false;
	s_flNext = now + 2.0f;
	level = MD_Level();
	const float on = level > 0 ? 1.0f : 0.0f;
	if( gEngfuncs.pfnGetCvarFloat( "r_detailtextures" ) != on )
		gEngfuncs.Cvar_SetValue( "r_detailtextures", on );
	if( level > 0 ) MD_Apply();
}

/* ---------------------------------------------------------------- shape of the picture */

static float s_flWide = 1.0f; // how much wider than the screen the picture of this frame is
static triangleapi_t s_tri, *s_pEngineTri;

// how much wider the screen is than the chosen shape, 1 = nothing to do
static float MD_Shape( void )
{
	const int kind = s_pAspect ? (int)s_pAspect->value : 0;
	if( kind != 1 && kind != 2 )
		return 1.0f;
	SCREENINFO info;
	memset( &info, 0, sizeof( info ));
	info.iSize = sizeof( info );
	gEngfuncs.pfnGetScreenInfo( &info );
	if( info.iWidth < 1 || info.iHeight < 1 )
		return 1.0f;
	const float k = (float)info.iWidth / info.iHeight / ( kind == 1 ? 4.0f / 3.0f : 16.0f / 9.0f );
	return k > 1.01f ? min( k, 3.0f ) : 1.0f;
}

static int MD_WorldToScreen( float *world, float *screen )
{
	const int behind = s_pEngineTri->WorldToScreen( world, screen );
	screen[0] *= s_flWide;
	return behind;
}

void MapDetail_HookTriAPI( void )
{
	if( gEngfuncs.pTriAPI != &s_tri )
		s_pEngineTri = gEngfuncs.pTriAPI;
	if( !s_pEngineTri )
		return;
	s_tri = *s_pEngineTri; // every frame: the engine fills it again when the renderer is changed
	s_tri.WorldToScreen = MD_WorldToScreen;
	gEngfuncs.pTriAPI = &s_tri;
}

// start of a frame, before the view is made
float Aspect_Begin( void )
{
	s_flWide = 1.0f;
	const bool overview = g_iUser1 == OBS_MAP_FREE || g_iUser1 == OBS_MAP_CHASE || ( g_iUser1 && gHUD.m_Spectator.m_pip && gHUD.m_Spectator.m_pip->value != INSET_OFF );
	if( s_pStretch && s_pStretch->value && !overview && !Studio_Active( ))
		s_flWide = MD_Shape();
	return s_flWide;
}

float Aspect_Wide( void ) { return s_flWide; }

// the view of this frame is ready
void Aspect_View( struct ref_params_s *pp )
{
	if( s_flWide <= 1.0f || pp->nextView || pp->onlyClientDraw )
		return;
	const int w = pp->viewport[2], wide = (int)( w * s_flWide * 0.5f + 0.5f ) * 2;
	pp->viewport[0] -= ( wide - w ) / 2;
	pp->viewport[2] = wide;
}

// before the HUD: black bars
void Aspect_DrawBars( void )
{
	if( !s_pStretch || s_pStretch->value )
		return;
	const float k = MD_Shape();
	if( k <= 1.0f )
		return;
	const int bar = (int)( TrueWidth * ( 1.0f - 1.0f / k ) * 0.5f + 0.5f );
	gEngfuncs.pfnFillRGBABlend( 0, 0, bar, TrueHeight, 0, 0, 0, 255 );
	gEngfuncs.pfnFillRGBABlend( TrueWidth - bar, 0, bar, TrueHeight, 0, 0, 0, 255 );
}
