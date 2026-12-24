/*
PCStudioMap.cpp -- [cs16-studio] map builder: block grid, textures, map file and .bsp compiler
See PCStudioMap.h.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "PCStudioMap.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <algorithm>
#include <array>
#include <map>
#include <thread>

typedef std::vector<uint8_t> bytes_t;

template<class T> static inline T Clamp( T v, T lo, T hi ) { return v < lo ? lo : ( v > hi ? hi : v ); }

// ---------------------------------------------------------------------------
// textures: 16x16 pixel art made in code, doubled to 32x32
// ---------------------------------------------------------------------------
#define ART 16

struct stuArt_t
{
	uint8_t p[ART][ART][4];
	uint32_t seed;

	int Rnd( int n ) { seed = seed * 1664525u + 1013904223u; return (int)(( seed >> 16 ) % (uint32_t)n ); }
	void Noise( int r, int g, int b, int amp )
	{
		for( int y = 0; y < ART; y++ ) for( int x = 0; x < ART; x++ )
		{
			int d = Rnd( amp * 2 + 1 ) - amp;
			Px( x, y, r + d, g + d, b + d );
		}
	}
	void Px( int x, int y, int r, int g, int b, int a = 255 )
	{
		if( x < 0 || y < 0 || x >= ART || y >= ART ) return;
		p[y][x][0] = (uint8_t)Clamp( r, 0, 255 );
		p[y][x][1] = (uint8_t)Clamp( g, 0, 255 );
		p[y][x][2] = (uint8_t)Clamp( b, 0, 255 );
		p[y][x][3] = (uint8_t)a;
	}
	void H( int x0, int x1, int y, int r, int g, int b ) { for( int x = x0; x <= x1; x++ ) Px( x, y, r, g, b ); }
	void V( int x, int y0, int y1, int r, int g, int b ) { for( int y = y0; y <= y1; y++ ) Px( x, y, r, g, b ); }
	void Rect( int x0, int y0, int x1, int y1, int r, int g, int b ) { for( int y = y0; y <= y1; y++ ) H( x0, x1, y, r, g, b ); }
	void Frame( int x0, int y0, int x1, int y1, int r, int g, int b ) { H( x0, x1, y0, r, g, b ); H( x0, x1, y1, r, g, b ); V( x0, y0, y1, r, g, b ); V( x1, y0, y1, r, g, b ); }
	void Bricks( int r, int g, int b )
	{
		for( int k = 0; k < 4; k++ )
		{
			H( 0, 15, k * 4 + 3, r, g, b );
			int x0 = ( k & 1 ) ? 7 : 3;
			V( x0, k * 4, k * 4 + 2, r, g, b );
			V( x0 + 8, k * 4, k * 4 + 2, r, g, b );
		}
	}
	// letters of the devices, 5 x 7
	void Glyph( int x0, int y0, const char *const rows[7], int r, int g, int b )
	{
		for( int y = 0; y < 7; y++ ) for( int x = 0; rows[y][x]; x++ )
			if( rows[y][x] != '.' ) Px( x0 + x, y0 + y, r, g, b );
	}
};

static const char *const s_glyphA[7] = { ".###.", "#...#", "#...#", "#####", "#...#", "#...#", "#...#" };
static const char *const s_glyphB[7] = { "####.", "#...#", "#...#", "####.", "#...#", "#...#", "####." };
static const char *const s_glyphC[7] = { ".###.", "#...#", "#....", "#....", "#....", "#...#", ".###." };
static const char *const s_glyphT[7] = { "#####", "..#..", "..#..", "..#..", "..#..", "..#..", "..#.." };
static const char *const s_glyphS[7] = { "..#..", ".####", "#.#..", ".###.", "..#.#", "####.", "..#.." };
static const char *const s_glyphH[7] = { ".#.#.", ".#.#.", "#####", ".#.#.", "#####", ".#.#.", ".#.#." };

static uint8_t s_tex[STUT_COUNT][STU_TEX * STU_TEX * 4];
static bool s_texReady;

static void Studio_DrawArt( int t, stuArt_t &a )
{
	switch( t )
	{
	case STUT_GRASS: a.Noise( 92, 152, 66, 10 ); break;
	case STUT_GRASSSIDE:
		a.Noise( 134, 98, 64, 9 );
		for( int x = 0; x < ART; x++ )
			for( int y = 0; y <= 2 + ( x * 7 ) % 3; y++ )
			{
				int d = a.Rnd( 17 ) - 8;
				a.Px( x, y, 90 + d, 149 + d, 64 + d );
			}
		break;
	case STUT_DIRT: a.Noise( 134, 98, 64, 10 ); break;
	case STUT_STONE:
		a.Noise( 136, 139, 142, 8 );
		for( int k = 0; k < 4; k++ )
		{
			a.H( 0, 15, k * 4 + 3, 98, 100, 102 );
			a.V(( k & 1 ) ? 5 : 11, k * 4, k * 4 + 3, 98, 100, 102 );
		}
		break;
	case STUT_BRICK: a.Noise( 160, 78, 60, 8 ); a.Bricks( 190, 180, 166 ); break;
	case STUT_GRAYBRICK: a.Noise( 104, 108, 116, 8 ); a.Bricks( 172, 170, 166 ); break;
	case STUT_PLANK:
		a.Noise( 168, 126, 76, 8 );
		for( int k = 0; k < 4; k++ )
		{
			a.H( 0, 15, k * 4 + 3, 112, 80, 44 );
			a.Px(( k * 7 + 3 ) % 16, k * 4 + 1, 90, 62, 34 );
		}
		break;
	case STUT_CRATE:
		a.Noise( 170, 122, 68, 8 );
		for( int i = 2; i < 14; i++ ) { a.Px( i, i, 98, 68, 34 ); a.Px( i + 1, i, 98, 68, 34 ); a.Px( 15 - i, i, 110, 77, 40 ); }
		a.Frame( 0, 0, 15, 15, 84, 58, 30 );
		a.Frame( 1, 1, 14, 14, 96, 67, 36 );
		break;
	case STUT_METAL:
		a.Noise( 92, 120, 146, 6 );
		for( int x = 4; x <= 12; x += 4 ) a.V( x, 2, 13, 68, 90, 110 );
		a.Frame( 0, 0, 15, 15, 56, 74, 92 );
		break;
	case STUT_SANDSTONE:
		a.Noise( 206, 178, 128, 8 );
		for( int k = 0; k < 2; k++ )
		{
			a.H( 0, 15, k * 8 + 7, 172, 144, 98 );
			a.V( 4 + k * 8, k * 8, k * 8 + 7, 172, 144, 98 );
		}
		break;
	case STUT_SAND: a.Noise( 218, 200, 148, 7 ); break;
	case STUT_LOGTOP:
		a.Noise( 160, 126, 80, 8 );
		a.Frame( 0, 0, 15, 15, 96, 70, 42 );
		a.Frame( 3, 3, 12, 12, 134, 102, 62 );
		a.Frame( 6, 6, 9, 9, 134, 102, 62 );
		break;
	case STUT_LOG:
		a.Noise( 102, 76, 46, 8 );
		a.V( 2, 0, 15, 82, 60, 36 ); a.V( 6, 0, 15, 82, 60, 36 ); a.V( 9, 0, 15, 82, 60, 36 ); a.V( 13, 0, 15, 82, 60, 36 );
		break;
	case STUT_LEAVES: a.Noise( 62, 122, 50, 20 ); break;
	case STUT_CONCRETE: a.Noise( 158, 160, 160, 5 ); break;
	case STUT_LAMP:
		a.Noise( 236, 206, 110, 6 );
		a.Frame( 2, 2, 13, 13, 255, 236, 160 );
		a.Rect( 5, 5, 10, 10, 255, 250, 220 );
		break;
	case STUT_WATER:
		a.Noise( 58, 116, 190, 7 );
		for( int k = 0; k < 4; k++ ) { int y = k * 4 + 1, x = ( k * 5 ) % 11; a.H( x, x + 4, y, 92, 150, 214 ); }
		break;
	case STUT_SNOW: a.Noise( 236, 242, 246, 5 ); break;
	case STUT_BOMBA:
	case STUT_BOMBB:
		a.Noise( 206, 178, 128, 8 );
		a.Frame( 0, 0, 15, 15, 206, 58, 40 );
		a.Frame( 1, 1, 14, 14, 206, 58, 40 );
		a.Glyph( 6, 5, t == STUT_BOMBA ? s_glyphA : s_glyphB, 214, 60, 40 );
		break;
	case STUT_LADDER:
		for( int y = 0; y < ART; y++ ) for( int x = 0; x < ART; x++ ) a.Px( x, y, 0, 0, 0, 0 );
		for( int x = 2; x <= 12; x += 9 ) { a.V( x, 0, 15, 128, 96, 58 ); a.V( x + 1, 0, 15, 150, 114, 70 ); }
		for( int y = 1; y < ART; y += 4 ) { a.H( 2, 13, y, 170, 130, 80 ); a.H( 2, 13, y + 1, 118, 88, 52 ); }
		break;
	case STUT_DEV_CT:
		a.Noise( 60, 100, 180, 3 );
		a.Glyph( 2, 5, s_glyphC, 255, 255, 255 ); a.Glyph( 9, 5, s_glyphT, 255, 255, 255 );
		break;
	case STUT_DEV_T: a.Noise( 170, 60, 45, 3 ); a.Glyph( 6, 5, s_glyphT, 255, 255, 255 ); break;
	case STUT_DEV_A: a.Noise( 180, 90, 40, 3 ); a.Glyph( 6, 5, s_glyphA, 255, 255, 255 ); break;
	case STUT_DEV_B: a.Noise( 180, 90, 40, 3 ); a.Glyph( 6, 5, s_glyphB, 255, 255, 255 ); break;
	case STUT_DEV_BUY: a.Noise( 60, 115, 65, 3 ); a.Glyph( 6, 5, s_glyphS, 255, 255, 255 ); break;
	case STUT_DEV_LADDER: a.Noise( 115, 92, 56, 3 ); a.Glyph( 6, 5, s_glyphH, 255, 255, 255 ); break;
	}
	if( t >= STUT_DEV_CT )
		a.Frame( 0, 0, 15, 15, 235, 235, 235 );
}

const uint8_t *Studio_TextureRGBA( int tex )
{
	if( !s_texReady )
	{
		for( int t = 0; t < STUT_COUNT; t++ )
		{
			stuArt_t a;
			memset( a.p, 0, sizeof( a.p ));
			a.seed = 7919u * ( t + 1 );
			Studio_DrawArt( t, a );
			for( int y = 0; y < STU_TEX; y++ ) for( int x = 0; x < STU_TEX; x++ )
				memcpy( &s_tex[t][( y * STU_TEX + x ) * 4], a.p[y * ART / STU_TEX][x * ART / STU_TEX], 4 );
		}
		s_texReady = true;
	}
	return s_tex[Clamp( tex, 0, STUT_COUNT - 1 )];
}

// the letter after "stu_" is the surface sound (PM_FindTextureType: C concrete, D dirt, M metal,
// W wood, T tile, S water, N snow)
static const char *const s_texName[STUT_COUNT] =
{
	"stu_D_grass", "stu_D_grass2", "stu_D_dirt", "stu_C_stone", "stu_C_brick", "stu_W_plank", "stu_W_crate", "stu_M_metal",
	"stu_C_sandst", "stu_D_sand", "stu_W_logtop", "stu_W_log", "stu_D_leaves", "stu_C_concr", "stu_T_lamp", "stu_C_gbrick",
	"!stu_S_water", "stu_N_snow", "stu_C_bomba", "stu_C_bombb", "{stu_W_ladder",
	"", "", "", "", "", ""
};

static const struct { const char *name; uint8_t top, side, bottom; } s_blocks[STU_LASTBLOCK + 1] =
{
	{ "Air", 0, 0, 0 },
	{ "Grass block", STUT_GRASS, STUT_GRASSSIDE, STUT_DIRT },
	{ "Dirt", STUT_DIRT, STUT_DIRT, STUT_DIRT },
	{ "Stone blocks", STUT_STONE, STUT_STONE, STUT_STONE },
	{ "Brick", STUT_BRICK, STUT_BRICK, STUT_BRICK },
	{ "Planks", STUT_PLANK, STUT_PLANK, STUT_PLANK },
	{ "Wooden crate", STUT_CRATE, STUT_CRATE, STUT_CRATE },
	{ "Metal", STUT_METAL, STUT_METAL, STUT_METAL },
	{ "Sandstone", STUT_SANDSTONE, STUT_SANDSTONE, STUT_SANDSTONE },
	{ "Sand", STUT_SAND, STUT_SAND, STUT_SAND },
	{ "Tree trunk", STUT_LOGTOP, STUT_LOG, STUT_LOGTOP },
	{ "Leaves", STUT_LEAVES, STUT_LEAVES, STUT_LEAVES },
	{ "Concrete", STUT_CONCRETE, STUT_CONCRETE, STUT_CONCRETE },
	{ "Lamp", STUT_LAMP, STUT_LAMP, STUT_LAMP },
	{ "Gray brick", STUT_GRAYBRICK, STUT_GRAYBRICK, STUT_GRAYBRICK },
	{ "Water block", STUT_WATER, STUT_WATER, STUT_WATER },
	{ "Snow", STUT_SNOW, STUT_SNOW, STUT_SNOW },
};
static const char *const s_devName[] = { "CT spawn", "T spawn", "Bomb site A", "Bomb site B", "Buy zone", "Ladder block" };

const char *Studio_BlockName( int b )
{
	if( Studio_IsDevice( b )) return s_devName[b - STU_DEV_CT];
	return ( b >= 0 && b <= STU_LASTBLOCK ) ? s_blocks[b].name : "";
}

int Studio_BlockTexture( int b, int side )
{
	if( Studio_IsDevice( b )) return STUT_DEV_CT + ( b - STU_DEV_CT );
	if( b < 0 || b > STU_LASTBLOCK ) return 0;
	return side == 0 ? s_blocks[b].top : ( side == 1 ? s_blocks[b].side : s_blocks[b].bottom );
}

// ---------------------------------------------------------------------------
// grid
// ---------------------------------------------------------------------------
void CStudioMap::Fill( int x0, int y0, int z0, int x1, int y1, int z1, int b )
{
	for( int z = std::max( z0, 0 ); z < std::min( z1, sz ); z++ )
		for( int y = std::max( y0, 0 ); y < std::min( y1, sy ); y++ )
			for( int x = std::max( x0, 0 ); x < std::min( x1, sx ); x++ )
				cells[Index( x, y, z )] = (uint8_t)b;
}

int CStudioMap::NumBlocks( void ) const
{
	int n = 0;
	for( size_t i = 0; i < cells.size(); i++ )
		n += cells[i] != STU_AIR;
	return n;
}

static void Studio_Tree( CStudioMap &m, int x, int y, int z )
{
	m.Fill( x - 2, y - 2, z + 3, x + 3, y + 3, z + 5, STU_LEAVES );
	m.Fill( x - 1, y - 1, z + 5, x + 2, y + 2, z + 6, STU_LEAVES );
	m.Fill( x, y, z, x + 1, y + 1, z + 5, STU_LOG );
}

static void Studio_Hills( CStudioMap &m, std::vector<int> &h, int top, int under )
{
	for( int y = 0; y < m.sy; y++ ) for( int x = 0; x < m.sx; x++ )
	{
		int n = Clamp( h[y * m.sx + x], 0, m.sz - 6 );
		h[y * m.sx + x] = n;
		if( n < 1 ) continue;
		m.Fill( x, y, 0, x + 1, y + 1, n - 1, under );
		m.Set( x, y, n - 1, top );
	}
}

void CStudioMap::Create( int size, int ground, int skyType )
{
	if( ground == STU_GROUND_FORT && size < 48 ) size = 48;
	size = Clamp( size & ~1, 16, STU_MAXXY );
	sx = sy = size;
	sz = STU_HEIGHT;
	sky = Clamp( skyType, 0, STU_SKY_COUNT - 1 );
	cells.assign( sx * sy * sz, STU_AIR );

	const float c = size * 0.5f;
	std::vector<int> h( sx * sy, 3 );

	if( ground == STU_GROUND_DESERT )
	{
		Fill( 0, 0, 0, sx, sy, 2, STU_SANDSTONE );
		Fill( 0, 0, 2, sx, sy, 3, STU_SAND );
	}
	else if( ground == STU_GROUND_HILLS )
	{
		for( int y = 0; y < sy; y++ ) for( int x = 0; x < sx; x++ )
			h[y * sx + x] = 4 + (int)floorf( 1.7f * sinf( x * 0.31f ) + 1.7f * cosf( y * 0.27f ) + 1.1f * sinf(( x + y ) * 0.13f ));
		Studio_Hills( *this, h, STU_GRASS, STU_DIRT );
		for( int i = 0; i < size * size / 260; i++ )
		{
			int x = 4 + ( i * 37 + 11 ) % ( size - 8 ), y = 4 + ( i * 53 + 29 ) % ( size - 8 );
			Studio_Tree( *this, x, y, h[y * sx + x] );
		}
	}
	else if( ground == STU_GROUND_ISLAND )
	{
		Fill( 0, 0, 0, sx, sy, 1, STU_SAND );
		Fill( 0, 0, 1, sx, sy, 3, STU_WATER );
		for( int y = 0; y < sy; y++ ) for( int x = 0; x < sx; x++ )
		{
			float r = hypotf( x + 0.5f - c, y + 0.5f - c ) / c;
			int n = (int)floorf( 9.0f - r * 8.5f + sinf( x * 0.6f ) * 0.6f + cosf( y * 0.5f ) * 0.5f );
			n = std::min( n, 6 );
			if( n < 1 ) n = 1;
			for( int z = 1; z < n; z++ ) Set( x, y, z, z < 4 ? STU_SAND : ( z == n - 1 ? STU_GRASS : STU_DIRT ));
			h[y * sx + x] = n;
		}
		for( int i = 0; i < 6; i++ )
		{
			int x = (int)( c + cosf( i * 1.05f ) * c * 0.38f ), y = (int)( c + sinf( i * 1.05f ) * c * 0.38f );
			Studio_Tree( *this, x, y, h[y * sx + x] );
		}
	}
	else if( ground == STU_GROUND_FORT )
	{
		// sample map: a small fort (also the picture of the main menu)
		const int o = ( size - 48 ) / 2;
		for( int y = 0; y < sy; y++ ) for( int x = 0; x < sx; x++ )
		{
			float fx = (float)( x - o ), fy = (float)( y - o );
			float e = ( hypotf( fx - 24, fy - 20 ) - 17 ) * 0.45f + 1.2f * sinf( fx * 0.4f ) + cosf( fy * 0.5f );
			h[y * sx + x] = Clamp( (int)( 3 + std::max( 0.0f, e )), 3, 9 );
		}
		Studio_Hills( *this, h, STU_GRASS, STU_DIRT );
		#define FB( x0, y0, z0, x1, y1, z1, b ) Fill( o + x0, o + y0, z0, o + x1, o + y1, z1, b )
		FB( 12, 8, 2, 37, 33, 3, STU_SANDSTONE );
		for( int a = 12; a < 37; a++ )
		{
			FB( a, 33, 3, a + 1, 34, 8, STU_STONE );
			if( a & 1 ) FB( a, 33, 8, a + 1, 34, 9, STU_STONE );
		}
		FB( 22, 33, 3, 26, 34, 6, STU_AIR );
		for( int i = 0; i < 2; i++ )
		{
			int cx = i ? 36 : 11;
			FB( cx, 32, 3, cx + 3, 35, 11, STU_BRICK );
			FB( cx, 32, 11, cx + 3, 35, 12, STU_PLANK );
			FB( cx + 1, 32, 7, cx + 2, 33, 9, STU_AIR );
		}
		FB( 28, 24, 3, 35, 30, 7, STU_BRICK ); FB( 28, 24, 7, 35, 30, 8, STU_PLANK ); FB( 29, 25, 3, 34, 29, 7, STU_AIR );
		FB( 31, 24, 3, 32, 25, 5, STU_AIR ); FB( 29, 24, 5, 30, 25, 6, STU_AIR ); FB( 33, 24, 5, 34, 25, 6, STU_AIR );
		FB( 31, 27, 6, 32, 28, 7, STU_LAMP );
		FB( 14, 20, 3, 17, 22, 4, STU_CRATE ); FB( 14, 21, 4, 16, 22, 5, STU_CRATE ); FB( 20, 14, 3, 21, 15, 4, STU_CRATE );
		FB( 33, 14, 3, 35, 19, 5, STU_METAL );
		for( int i = 0; i < 4; i++ ) FB( 14 + i, 28, 3, 15 + i, 31, 4 + i, STU_CONCRETE );
		FB( 18, 28, 6, 24, 31, 7, STU_CONCRETE ); FB( 18, 30, 3, 19, 31, 6, STU_CONCRETE ); FB( 23, 30, 3, 24, 31, 6, STU_CONCRETE );
		FB( 26, 33, 6, 27, 34, 7, STU_LAMP ); FB( 21, 33, 6, 22, 34, 7, STU_LAMP );
		static const int trees[6][2] = { { 7, 38 }, { 40, 40 }, { 43, 24 }, { 5, 22 }, { 28, 43 }, { 16, 42 } };
		for( int i = 0; i < 6; i++ )
		{
			int x = o + trees[i][0], y = o + trees[i][1];
			Studio_Tree( *this, x, y, h[y * sx + x] );
		}
		FB( 25, 25, 3, 26, 26, 4, STU_DEV_BOMBA );
		FB( 16, 11, 3, 17, 12, 4, STU_DEV_T );
		FB( 30, 11, 3, 31, 12, 4, STU_DEV_T );
		Set( o + 24, o + 38, h[( o + 38 ) * sx + o + 24], STU_DEV_CT );
		Set( o + 20, o + 39, h[( o + 39 ) * sx + o + 20], STU_DEV_CT );
		#undef FB
	}
	else
	{
		Fill( 0, 0, 0, sx, sy, 2, STU_DIRT );
		Fill( 0, 0, 2, sx, sy, 3, STU_GRASS );
	}
}

// ---------------------------------------------------------------------------
// map file: "XSTU", version, sizes, sky, number of blocks, title, run-length coded cells
// ---------------------------------------------------------------------------
#define STU_FILE_VERSION 1

static void PutLE( bytes_t &b, uint32_t v, int n ) { for( int i = 0; i < n; i++ ) b.push_back( (uint8_t)( v >> ( i * 8 ))); }
static uint32_t GetLE( const uint8_t *p, int n ) { uint32_t v = 0; for( int i = 0; i < n; i++ ) v |= (uint32_t)p[i] << ( i * 8 ); return v; }

void CStudioMap::Save( bytes_t &out ) const
{
	out.clear();
	out.push_back( 'X' ); out.push_back( 'S' ); out.push_back( 'T' ); out.push_back( 'U' );
	PutLE( out, STU_FILE_VERSION, 4 );
	PutLE( out, sx, 2 ); PutLE( out, sy, 2 ); PutLE( out, sz, 2 ); PutLE( out, sky, 2 );
	PutLE( out, NumBlocks(), 4 );
	std::string t = title.substr( 0, 63 );
	PutLE( out, (uint32_t)t.size(), 4 );
	out.insert( out.end(), t.begin(), t.end( ));
	for( size_t i = 0; i < cells.size( ); )
	{
		size_t e = i + 1;
		while( e < cells.size() && cells[e] == cells[i] && e - i < 255 ) e++;
		out.push_back( (uint8_t)( e - i ));
		out.push_back( cells[i] );
		i = e;
	}
}

bool CStudioMap::PeekHeader( const uint8_t *d, int len, std::string &t, int &blocks, int &size )
{
	if( !d || len < 24 || memcmp( d, "XSTU", 4 ) || GetLE( d + 4, 4 ) != STU_FILE_VERSION )
		return false;
	uint32_t n = GetLE( d + 20, 4 );
	if( n > 63 || (int)( 24 + n ) > len ) return false;
	size = GetLE( d + 8, 2 );
	blocks = GetLE( d + 16, 4 );
	t.assign( (const char *)d + 24, n );
	return true;
}

bool CStudioMap::Load( const uint8_t *d, int len )
{
	std::string t;
	int blocks, size;
	if( !PeekHeader( d, len, t, blocks, size )) return false;
	int x = GetLE( d + 8, 2 ), y = GetLE( d + 10, 2 ), z = GetLE( d + 12, 2 );
	if( x < 4 || y < 4 || z < 4 || x > STU_MAXXY || y > STU_MAXXY || z > 64 || ( x & 1 ) || ( y & 1 )) return false;
	bytes_t c;
	c.reserve( x * y * z );
	for( int i = 24 + (int)t.size(); i + 1 < len; i += 2 )
	{
		if( c.size() + d[i] > (size_t)( x * y * z )) return false;
		c.insert( c.end(), d[i], Studio_IsValid( d[i + 1] ) ? d[i + 1] : (uint8_t)STU_AIR );
	}
	if( c.size() != (size_t)( x * y * z )) return false; // cut file
	title = t; sx = x; sy = y; sz = z;
	sky = Clamp( (int)GetLE( d + 14, 2 ), 0, STU_SKY_COUNT - 1 );
	cells.swap( c );
	return true;
}

// ---------------------------------------------------------------------------
// rays
// ---------------------------------------------------------------------------
bool CStudioMap::Ray( const float org[3], const float dir[3], float maxDist, studioHit_t &hit, bool dev, bool water ) const
{
	int c[3], step[3];
	float tMax[3], tDelta[3];
	const int n[3] = { sx, sy, sz };
	for( int a = 0; a < 3; a++ )
	{
		c[a] = (int)floorf( org[a] );
		if( dir[a] > 1e-8f ) { step[a] = 1; tDelta[a] = 1.0f / dir[a]; tMax[a] = ( c[a] + 1 - org[a] ) * tDelta[a]; }
		else if( dir[a] < -1e-8f ) { step[a] = -1; tDelta[a] = -1.0f / dir[a]; tMax[a] = ( org[a] - c[a] ) * tDelta[a]; }
		else { step[a] = 0; tDelta[a] = tMax[a] = 1e30f; }
	}
	int axis = 2;
	float t = 0;
	for( ;; )
	{
		if( Inside( c[0], c[1], c[2] ))
		{
			int b = cells[Index( c[0], c[1], c[2] )];
			if( b && ( Studio_IsSolid( b ) || ( dev && Studio_IsDevice( b )) || ( water && b == STU_WATER )))
			{
				hit.cell[0] = c[0]; hit.cell[1] = c[1]; hit.cell[2] = c[2];
				hit.axis = axis; hit.dir = -step[axis]; hit.dist = t;
				return true;
			}
		}
		else // left the grid and going away
		{
			for( int a = 0; a < 3; a++ )
				if(( c[a] < 0 && step[a] <= 0 ) || ( c[a] >= n[a] && step[a] >= 0 )) return false;
		}
		axis = tMax[0] < tMax[1] ? ( tMax[0] < tMax[2] ? 0 : 2 ) : ( tMax[1] < tMax[2] ? 1 : 2 );
		t = tMax[axis];
		if( t > maxDist ) return false;
		c[axis] += step[axis];
		tMax[axis] += tDelta[axis];
	}
}

// ---------------------------------------------------------------------------
// light
// ---------------------------------------------------------------------------
struct stuSun_t { float dir[3]; float sun[3], ambient[3]; uint8_t skyTop[3], skyLow[3]; };

static stuSun_t Studio_Sun( int sky )
{
	static const stuSun_t s[STU_SKY_COUNT] =
	{
		{ { 0.52f, -0.38f, 0.76f }, { 150, 142, 122 }, { 92, 100, 116 }, { 108, 158, 214 }, { 208, 224, 236 } },
		{ { 0.80f, -0.42f, 0.42f }, { 176, 112, 62 }, { 74, 70, 88 }, { 92, 84, 130 }, { 236, 164, 108 } },
		{ { -0.45f, 0.40f, 0.80f }, { 30, 38, 58 }, { 22, 27, 42 }, { 8, 10, 24 }, { 26, 34, 58 } },
	};
	stuSun_t r = s[Clamp( sky, 0, STU_SKY_COUNT - 1 )];
	float l = sqrtf( r.dir[0] * r.dir[0] + r.dir[1] * r.dir[1] + r.dir[2] * r.dir[2] );
	for( int i = 0; i < 3; i++ ) r.dir[i] /= l;
	return r;
}

#define STU_AO_RAYS 20
#define STU_LAMP_RANGE 7.0f

struct stuLight_t
{
	const CStudioMap &m;
	stuSun_t sun;
	float rays[6][STU_AO_RAYS][3]; // cosine weighted, one set per side
	std::vector<std::array<int, 3> > lamps;

	explicit stuLight_t( const CStudioMap &map ) : m( map ), sun( Studio_Sun( map.sky ))
	{
		for( int f = 0; f < 6; f++ )
		{
			int a = f / 2, u = ( a + 1 ) % 3, v = ( a + 2 ) % 3;
			float s = ( f & 1 ) ? -1.0f : 1.0f;
			for( int i = 0; i < STU_AO_RAYS; i++ )
			{
				float r2 = ( i + 0.5f ) / STU_AO_RAYS, ang = i * 2.39996323f, r = sqrtf( r2 );
				rays[f][i][a] = s * sqrtf( 1.0f - r2 );
				rays[f][i][u] = r * cosf( ang );
				rays[f][i][v] = r * sinf( ang );
			}
		}
		for( int z = 0; z < m.sz; z++ ) for( int y = 0; y < m.sy; y++ ) for( int x = 0; x < m.sx; x++ )
			if( m.cells[m.Index( x, y, z )] == STU_LAMP )
				lamps.push_back( std::array<int, 3>{ { x, y, z } } );
	}

	// p: point just in front of the side (blocks), side = axis * 2 + (normal is negative)
	void At( const float p[3], int side, const std::vector<int> *nearLamps, uint8_t out[3] ) const
	{
		studioHit_t h;
		float c[3] = { 0, 0, 0 };
		const int a = side / 2;
		const float s = ( side & 1 ) ? -1.0f : 1.0f;

		// sky and ground light with occlusion
		float open = 0;
		for( int i = 0; i < STU_AO_RAYS; i++ )
		{
			if( !m.Ray( p, rays[side][i], 9.0f, h )) open += rays[side][i][2] < -0.05f ? 0.55f : 1.0f;
			else open += 0.16f + 0.05f * std::min( h.dist, 5.0f ); // light bounced by the blocks around
		}
		open /= STU_AO_RAYS;
		for( int k = 0; k < 3; k++ ) c[k] += sun.ambient[k] * open;

		const float nl = sun.dir[a] * s;
		if( nl > 0.0f )
		{
			// four rays around the point: soft shadow borders
			static const float off[4][2] = { { -0.14f, -0.05f }, { 0.05f, -0.14f }, { 0.14f, 0.05f }, { -0.05f, 0.14f } };
			int lit = 0;
			for( int i = 0; i < 4; i++ )
			{
				float q[3] = { p[0], p[1], p[2] };
				q[( a + 1 ) % 3] += off[i][0];
				q[( a + 2 ) % 3] += off[i][1];
				if( m.Solid( (int)floorf( q[0] ), (int)floorf( q[1] ), (int)floorf( q[2] ))) { q[0] = p[0]; q[1] = p[1]; q[2] = p[2]; }
				lit += !m.Ray( q, sun.dir, 200.0f, h );
			}
			for( int k = 0; k < 3; k++ ) c[k] += sun.sun[k] * nl * lit * 0.25f;
		}

		if( nearLamps ) for( size_t i = 0; i < nearLamps->size(); i++ )
		{
			const std::array<int, 3> &l = lamps[( *nearLamps )[i]];
			float d[3] = { l[0] + 0.5f - p[0], l[1] + 0.5f - p[1], l[2] + 0.5f - p[2] };
			float len = sqrtf( d[0] * d[0] + d[1] * d[1] + d[2] * d[2] );
			if( len > STU_LAMP_RANGE || len < 0.01f ) continue;
			for( int k = 0; k < 3; k++ ) d[k] /= len;
			float w = d[a] * s;
			if( w <= 0.0f ) continue;
			if( !m.Ray( p, d, len + 1.0f, h ) || h.cell[0] != l[0] || h.cell[1] != l[1] || h.cell[2] != l[2] ) continue;
			float f = 1.0f - len / STU_LAMP_RANGE;
			w = ( w * 0.7f + 0.3f ) * f * f;
			c[0] += 210 * w; c[1] += 180 * w; c[2] += 120 * w;
		}
		for( int k = 0; k < 3; k++ ) out[k] = (uint8_t)Clamp( (int)( c[k] + 0.5f ), 6, 255 );
	}
};

// ---------------------------------------------------------------------------
// pictures
// ---------------------------------------------------------------------------
void CStudioMap::Render( uint8_t *rgba, int w, int h, const float org[3], float yaw, float pitch, float fov ) const
{
	const float d2r = 3.14159265f / 180.0f;
	const float cy = cosf( yaw * d2r ), syw = sinf( yaw * d2r ), cp = cosf( pitch * d2r ), sp = sinf( pitch * d2r );
	const float f[3] = { cp * cy, cp * syw, sp }, r[3] = { syw, -cy, 0 }, u[3] = { -sp * cy, -sp * syw, cp };
	const float tx = tanf( fov * 0.5f * d2r ), ty = tx * h / w;
	const stuSun_t sun = Studio_Sun( sky );
	Studio_TextureRGBA( 0 );

	for( int y = 0; y < h; y++ ) for( int x = 0; x < w; x++ )
	{
		float a = (( x + 0.5f ) / w * 2 - 1 ) * tx, b = ( 1 - ( y + 0.5f ) / h * 2 ) * ty, d[3];
		for( int k = 0; k < 3; k++ ) d[k] = f[k] + r[k] * a + u[k] * b;
		float l = sqrtf( d[0] * d[0] + d[1] * d[1] + d[2] * d[2] );
		for( int k = 0; k < 3; k++ ) d[k] /= l;

		uint8_t *o = rgba + ( y * w + x ) * 4;
		float skyT = Clamp( d[2] * 2.2f + 0.25f, 0.0f, 1.0f ), skyc[3];
		for( int k = 0; k < 3; k++ ) skyc[k] = sun.skyLow[k] + ( sun.skyTop[k] - sun.skyLow[k] ) * skyT;
		o[3] = 255;

		studioHit_t hit;
		if( !Ray( org, d, 300.0f, hit, false, true ))
		{
			for( int k = 0; k < 3; k++ ) o[k] = (uint8_t)skyc[k];
			continue;
		}
		float p[3];
		for( int k = 0; k < 3; k++ ) p[k] = org[k] + d[k] * hit.dist;
		int side = hit.axis == 2 ? ( hit.dir > 0 ? 0 : 2 ) : 1;
		int tex = Studio_BlockTexture( Get( hit.cell[0], hit.cell[1], hit.cell[2] ), side );
		float s = hit.axis == 0 ? p[1] : p[0], t = hit.axis == 2 ? -p[1] : -p[2];
		int si = (int)(( s - floorf( s )) * STU_TEX ) & ( STU_TEX - 1 ), ti = (int)(( t - floorf( t )) * STU_TEX ) & ( STU_TEX - 1 );
		const uint8_t *tc = &s_tex[tex][( ti * STU_TEX + si ) * 4];

		float nl = sun.dir[hit.axis] * hit.dir, sh = 0;
		if( nl > 0 )
		{
			float q[3] = { p[0], p[1], p[2] };
			q[hit.axis] += hit.dir * 0.02f;
			studioHit_t h2;
			if( !Ray( q, sun.dir, 200.0f, h2 )) sh = nl;
		}
		float amb = hit.axis == 2 ? ( hit.dir > 0 ? 1.0f : 0.5f ) : ( hit.axis == 0 ? 0.85f : 0.72f );
		float fog = Clamp(( hit.dist - 30 ) / 120.0f, 0.0f, 0.5f );
		for( int k = 0; k < 3; k++ )
		{
			float lm = tex == STUT_LAMP ? 1.2f : ( sun.ambient[k] * amb + sun.sun[k] * sh ) / 190.0f;
			o[k] = (uint8_t)Clamp( tc[k] * lm * ( 1 - fog ) + skyc[k] * fog, 0.0f, 255.0f );
		}
	}
}

void CStudioMap::RenderOverview( uint8_t *rgba, int w, int h ) const
{
	// from a corner, above the ground and the walls next to it
	float org[3] = { sx * 0.07f, sy * 0.03f, 0 };
	int top = 0;
	for( int z = sz - 1; z > 0 && !top; z-- )
		for( int y = 0; y < sy / 5 && !top; y++ ) for( int x = 0; x < sx / 5; x++ )
			if( Get( x, y, z )) { top = z; break; }
	org[2] = std::max( (float)top + 4.0f, sx * 0.34f );
	Render( rgba, w, h, org, 47.0f, -25.0f, 78.0f );
}

void Studio_RenderIcon( int block, uint8_t *rgba, int size )
{
	Studio_TextureRGBA( 0 );
	memset( rgba, 0, size * size * 4 );
	const float c = size * 0.5f, a = size * 0.43f, b = a * 0.5f, hh = size * 0.46f, y0 = size * 0.05f;
	const int SS = 3;
	const bool flat = Studio_IsDevice( block );

	for( int y = 0; y < size; y++ ) for( int x = 0; x < size; x++ )
	{
		float sum[3] = { 0, 0, 0 };
		int n = 0;
		for( int j = 0; j < SS; j++ ) for( int i = 0; i < SS; i++ )
		{
			float px = x + ( i + 0.5f ) / SS, py = y + ( j + 0.5f ) / SS, u, v, m;
			int side;
			if( flat )
			{
				u = ( px - size * 0.12f ) / ( size * 0.76f ); v = ( py - size * 0.12f ) / ( size * 0.76f );
				side = 0; m = 1.0f;
				if( u < 0 || v < 0 || u >= 1 || v >= 1 ) continue;
			}
			else
			{
				// top: corner (c-a, y0+b), axes (a,-b) and (a,b)
				float dx = ( px - ( c - a )) / a, dy = ( py - ( y0 + b )) / b;
				u = ( dx - dy ) * 0.5f; v = ( dx + dy ) * 0.5f;
				side = 0; m = 1.0f;
				if( u < 0 || v < 0 || u >= 1 || v >= 1 )
				{
					side = 1;
					if( px < c ) { u = ( px - ( c - a )) / a; v = ( py - ( y0 + b ) - u * b ) / hh; m = 0.80f; }
					else { u = ( px - c ) / a; v = ( py - ( y0 + 2 * b ) + u * b ) / hh; m = 0.62f; }
					if( u < 0 || v < 0 || u >= 1 || v >= 1 ) continue;
				}
			}
			const uint8_t *t = &s_tex[Studio_BlockTexture( block, side )][( (int)( v * STU_TEX ) * STU_TEX + (int)( u * STU_TEX )) * 4];
			for( int k = 0; k < 3; k++ ) sum[k] += t[k] * m;
			n++;
		}
		if( !n ) continue;
		uint8_t *o = rgba + ( y * size + x ) * 4;
		for( int k = 0; k < 3; k++ ) o[k] = (uint8_t)( sum[k] / n );
		o[3] = (uint8_t)( 255 * n / ( SS * SS ));
	}
}

void Studio_MakeTGA( bytes_t &out, const uint8_t *rgba, int w, int h )
{
	const uint8_t head[18] = { 0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, (uint8_t)w, (uint8_t)( w >> 8 ), (uint8_t)h, (uint8_t)( h >> 8 ), 32, 8 };
	out.assign( head, head + 18 );
	out.reserve( 18 + w * h * 4 );
	for( int y = h - 1; y >= 0; y-- ) // bottom line first
		for( int x = 0; x < w; x++ )
		{
			const uint8_t *p = rgba + ( y * w + x ) * 4;
			out.push_back( p[2] ); out.push_back( p[1] ); out.push_back( p[0] ); out.push_back( p[3] );
		}
}

// ---------------------------------------------------------------------------
// .bsp compiler
// ---------------------------------------------------------------------------
template<class T> static void Put( bytes_t &b, T v ) { const uint8_t *p = (const uint8_t *)&v; b.insert( b.end(), p, p + sizeof( v )); }

enum { CLS_EMPTY = 0, CLS_SOLID = 1, CLS_WATER = 2 };
#define LEAF_BASE -1000000000  // child code of leaf i = LEAF_BASE - i

struct stuPlanes_t
{
	std::map<std::pair<int, int>, int> index;
	std::vector<std::pair<int, int> > list;
	int Get( int axis, int dist )
	{
		std::pair<int, int> k( axis, dist );
		std::map<std::pair<int, int>, int>::iterator i = index.find( k );
		if( i != index.end( )) return i->second;
		int n = (int)list.size();
		index[k] = n;
		list.push_back( k );
		return n;
	}
};

// kd tree over the grid (hull 0) or over the grid grown by a player box (clip hulls)
struct stuTree_t
{
	struct node_t { int axis, k; int ch[2]; int lo[3], hi[3]; };
	struct leaf_t { int lo[3], hi[3]; int cls; };

	std::vector<int> c[3];           // cell borders, units
	int n[3];
	std::vector<uint8_t> s;          // class of every cell
	std::vector<int> sum[2];         // summed volume of the solid / water cells
	std::vector<node_t> nodes;
	std::vector<leaf_t> leafs;
	bool hull;

	int I( int x, int y, int z ) const { return ( z * ( n[1] + 1 ) + y ) * ( n[0] + 1 ) + x; }

	void Prepare( void )
	{
		for( int q = 0; q < 2; q++ )
		{
			std::vector<int> &t = sum[q];
			t.assign( ( n[0] + 1 ) * ( n[1] + 1 ) * ( n[2] + 1 ), 0 );
			for( int z = 0; z < n[2]; z++ ) for( int y = 0; y < n[1]; y++ )
			{
				int row = 0;
				for( int x = 0; x < n[0]; x++ )
				{
					row += s[( z * n[1] + y ) * n[0] + x] == q + 1;
					t[I( x + 1, y + 1, z + 1 )] = row + t[I( x + 1, y, z + 1 )] + t[I( x + 1, y + 1, z )] - t[I( x + 1, y, z )];
				}
			}
		}
	}
	int Count( int q, const int *l, const int *h ) const
	{
		const std::vector<int> &t = sum[q];
		return t[I( h[0], h[1], h[2] )] - t[I( l[0], h[1], h[2] )] - t[I( h[0], l[1], h[2] )] - t[I( h[0], h[1], l[2] )]
			+ t[I( l[0], l[1], h[2] )] + t[I( l[0], h[1], l[2] )] + t[I( h[0], l[1], l[2] )] - t[I( l[0], l[1], l[2] )];
	}
	// index of a node, or a leaf code (hull 0), or contents -1 / -2 (clip hulls)
	int Rec( const int *l, const int *h )
	{
		const long v = (long)( h[0] - l[0] ) * ( h[1] - l[1] ) * ( h[2] - l[2] );
		const int k0 = Count( 0, l, h ), k1 = Count( 1, l, h );
		if(( !k0 && !k1 ) || k0 == v || k1 == v )
		{
			const int cls = k0 == v ? CLS_SOLID : ( k1 == v ? CLS_WATER : CLS_EMPTY );
			if( hull ) return cls == CLS_SOLID ? -2 : -1;
			leaf_t q;
			memcpy( q.lo, l, sizeof( q.lo )); memcpy( q.hi, h, sizeof( q.hi ));
			q.cls = cls;
			leafs.push_back( q );
			return LEAF_BASE - ( (int)leafs.size() - 1 );
		}
		double best = 1e30;
		int ba = 0, bd = l[0] + 1;
		for( int a = 0; a < 3; a++ ) for( int d = l[a] + 1; d < h[a]; d++ )
		{
			int m[3] = { h[0], h[1], h[2] };
			m[a] = d;
			const double va = (double)v / ( h[a] - l[a] ) * ( d - l[a] ), vb = v - va;
			double g = 0;
			for( int q = 0; q < 2; q++ )
			{
				const int k = q ? k1 : k0;
				if( !k ) continue;
				const double ka = Count( q, l, m ), pa = ka / va, pb = ( k - ka ) / vb;
				g += va * pa * ( 1 - pa ) + vb * pb * ( 1 - pb );
			}
			g += 1e-4 * v * fabs( (double)( d - l[a] ) / ( h[a] - l[a] ) - 0.5 );
			if( g < best ) { best = g; ba = a; bd = d; }
		}
		const int id = (int)nodes.size();
		node_t q;
		q.axis = ba; q.k = bd; q.ch[0] = q.ch[1] = 0;
		memcpy( q.lo, l, sizeof( q.lo )); memcpy( q.hi, h, sizeof( q.hi ));
		nodes.push_back( q );
		int l2[3] = { l[0], l[1], l[2] }, h2[3] = { h[0], h[1], h[2] };
		l2[ba] = bd; h2[ba] = bd;
		const int f = Rec( l2, h ), b = Rec( l, h2 );
		nodes[id].ch[0] = f;
		nodes[id].ch[1] = b;
		return id;
	}
	// class of cell x,y,z of the map; outside = solid
	int Build( const std::vector<uint8_t> &cls, const int size[3], const int *mn, const int *mx, bool isHull )
	{
		hull = isHull;
		for( int a = 0; a < 3; a++ )
		{
			std::vector<int> &q = c[a];
			for( int i = 0; i <= size[a]; i++ ) { q.push_back( i * STU_UNIT - mx[a] ); q.push_back( i * STU_UNIT - mn[a] ); }
			q.push_back( -3 * STU_UNIT );
			q.push_back(( size[a] + 3 ) * STU_UNIT );
			std::sort( q.begin(), q.end( ));
			q.erase( std::unique( q.begin(), q.end( )), q.end( ));
			n[a] = (int)q.size() - 1;
		}
		std::vector<int> r[3][2];
		for( int a = 0; a < 3; a++ ) for( int i = 0; i < n[a]; i++ )
		{
			r[a][0].push_back( (int)floor( (double)( c[a][i] + mn[a] ) / STU_UNIT ));
			r[a][1].push_back( (int)ceil( (double)( c[a][i + 1] + mx[a] ) / STU_UNIT ) - 1 );
		}
		s.assign( n[0] * n[1] * n[2], 0 );
		for( int z = 0; z < n[2]; z++ ) for( int y = 0; y < n[1]; y++ ) for( int x = 0; x < n[0]; x++ )
		{
			int w = 0;
			for( int k = r[2][0][z]; k <= r[2][1][z] && w != CLS_SOLID; k++ )
				for( int j = r[1][0][y]; j <= r[1][1][y] && w != CLS_SOLID; j++ )
					for( int i = r[0][0][x]; i <= r[0][1][x] && w != CLS_SOLID; i++ )
					{
						if( i < 0 || j < 0 || k < 0 || i >= size[0] || j >= size[1] || k >= size[2] ) w = CLS_SOLID;
						else
						{
							int t = cls[( k * size[1] + j ) * size[0] + i];
							if( t == CLS_SOLID || ( t == CLS_WATER && !isHull )) w = t;
						}
					}
			s[( z * n[1] + y ) * n[0] + x] = (uint8_t)w;
		}
		Prepare();
		int l[3] = { 0, 0, 0 };
		return Rec( l, n );
	}
};

#define TEX_SKY STUT_COUNT       // extra texture slot
#define NUM_BSPTEX ( STUT_COUNT + 1 )

struct stuFace_t
{
	int axis, neg;         // plane axis, 1 = the normal points to the negative side
	int at;                // plane position
	int u0, v0, u1, v1;    // on the two other axes (lower axis first)
	int tex, leaf, node;
};

struct stuWriter_t
{
	bytes_t L[15];
	bool bsp2;
	int off[3];
	stuPlanes_t planes;
	std::vector<std::array<int, 3> > verts;
	std::map<std::array<int, 3>, int> vertIndex;
	std::vector<std::pair<int, int> > edges;
	std::map<std::pair<int, int>, int> edgeIndex;
	std::vector<int> surfEdges;

	int Vert( const std::array<int, 3> &p )
	{
		std::map<std::array<int, 3>, int>::iterator i = vertIndex.find( p );
		if( i != vertIndex.end( )) return i->second;
		int n = (int)verts.size();
		vertIndex[p] = n;
		verts.push_back( p );
		return n;
	}
	void Edge( int a, int b )
	{
		std::map<std::pair<int, int>, int>::iterator i = edgeIndex.find( std::make_pair( b, a ));
		if( i != edgeIndex.end() && i->second > 0 ) { surfEdges.push_back( -i->second ); i->second = 0; return; }
		edges.push_back( std::make_pair( a, b ));
		edgeIndex[std::make_pair( a, b )] = (int)edges.size() - 1;
		surfEdges.push_back( (int)edges.size() - 1 );
	}
	void Child( bytes_t &b, int c ) { if( bsp2 ) Put<int32_t>( b, c ); else Put<int16_t>( b, (int16_t)c ); }
	void Bound( bytes_t &b, int v ) { if( bsp2 ) Put<float>( b, (float)v ); else Put<int16_t>( b, (int16_t)v ); }
	void Count( bytes_t &b, int v ) { if( bsp2 ) Put<int32_t>( b, v ); else Put<uint16_t>( b, (uint16_t)v ); }
};

struct stuBrushEnt_t
{
	int lo[3], hi[3];      // units, map coordinates (before the offset)
	std::string keys;      // entity keys without the model
	int ladderAxis, ladderNeg; // >= 0: one textured face
};

static void Studio_Palettize( bytes_t &out, const uint8_t *rgba, int w, bool alpha )
{
	// the art has at most 256 colors (16x16)
	std::vector<std::array<uint8_t, 3> > pal;
	std::vector<bytes_t> mips( 4 );
	std::vector<float> cur( w * w * 4 );
	for( int i = 0; i < w * w; i++ )
	{
		for( int k = 0; k < 4; k++ ) cur[i * 4 + k] = rgba[i * 4 + k];
		if( alpha && rgba[i * 4 + 3] < 128 ) continue;
		std::array<uint8_t, 3> c = { { rgba[i * 4], rgba[i * 4 + 1], rgba[i * 4 + 2] } };
		if( std::find( pal.begin(), pal.end(), c ) == pal.end() && pal.size() < ( alpha ? 255u : 256u )) pal.push_back( c );
	}
	int s = w;
	for( int m = 0; m < 4; m++, s /= 2 )
	{
		for( int i = 0; i < s * s; i++ )
		{
			if( alpha && cur[i * 4 + 3] < 128 ) { mips[m].push_back( 255 ); continue; }
			int best = 0;
			float bd = 1e30f;
			for( size_t j = 0; j < pal.size(); j++ )
			{
				float a = cur[i * 4] - pal[j][0], b = cur[i * 4 + 1] - pal[j][1], c = cur[i * 4 + 2] - pal[j][2], d = a * a + b * b + c * c;
				if( d < bd ) { bd = d; best = (int)j; if( d < 0.5f ) break; }
			}
			mips[m].push_back( (uint8_t)best );
		}
		const int h = s / 2;
		std::vector<float> nx( h * h * 4 );
		for( int y = 0; y < h; y++ ) for( int x = 0; x < h; x++ )
		{
			float al = 0, c[3] = { 0, 0, 0 };
			for( int q = 0; q < 4; q++ )
			{
				const float *p = &cur[(( y * 2 + ( q >> 1 )) * s + x * 2 + ( q & 1 )) * 4];
				float wgt = alpha ? p[3] : 255.0f;
				al += wgt;
				for( int k = 0; k < 3; k++ ) c[k] += p[k] * wgt;
			}
			for( int k = 0; k < 3; k++ ) nx[( y * h + x ) * 4 + k] = al > 0 ? c[k] / al : 0;
			nx[( y * h + x ) * 4 + 3] = al / 4;
		}
		cur.swap( nx );
	}
	for( int m = 0; m < 4; m++ ) out.insert( out.end(), mips[m].begin(), mips[m].end( ));
	pal.resize( 256, std::array<uint8_t, 3>{ { 0, 0, 0 } } );
	if( alpha ) pal[255] = std::array<uint8_t, 3>{ { 0, 0, 255 } };
	Put<int16_t>( out, 256 );
	for( int i = 0; i < 256; i++ ) for( int k = 0; k < 3; k++ ) out.push_back( pal[i][k] );
	Put<int16_t>( out, 0 );
}

// sides of the cells seen from the leafs, joined into rectangles
#define MAXFACE 6 // blocks: 192 texels, below the 256 of the original engine

static void Studio_WorldFaces( const CStudioMap &m, const std::vector<uint8_t> &cls, const std::vector<uint8_t> &paint,
	const stuTree_t &T, int root, std::vector<stuFace_t> &faces )
{
	const int size[3] = { m.sx, m.sy, m.sz };
	struct walk_t
	{
		struct step_t { int node, side; };
		std::vector<step_t> path;
	} w;
	struct item_t { int code; int depth; int node, side; };
	std::vector<item_t> stack;
	item_t first = { root, 0, -1, 0 };
	stack.push_back( first );

	while( !stack.empty( ))
	{
		item_t it = stack.back();
		stack.pop_back();
		w.path.resize( it.depth ? it.depth - 1 : 0 );
		if( it.node >= 0 ) { walk_t::step_t st = { it.node, it.side }; w.path.push_back( st ); }

		if( it.code >= 0 )
		{
			for( int s = 0; s < 2; s++ )
			{
				item_t nx = { T.nodes[it.code].ch[s], it.depth + 1, it.code, s };
				stack.push_back( nx );
			}
			continue;
		}
		const int li = LEAF_BASE - it.code;
		const stuTree_t::leaf_t &leaf = T.leafs[li];
		if( leaf.cls == CLS_SOLID ) continue;

		bool done[3][2] = { { false, false }, { false, false }, { false, false } };
		for( int q = (int)w.path.size() - 1; q >= 0; q-- )
		{
			const stuTree_t::node_t &N = T.nodes[w.path[q].node];
			const int a = N.axis, s = w.path[q].side; // s 0: the leaf is on the positive side
			const int g = s == 0 ? leaf.lo[a] : leaf.hi[a];
			if( g != N.k || done[a][s] ) continue;
			done[a][s] = true;
			const int u = a == 0 ? 1 : 0, v = a == 2 ? 1 : 2;
			const int nu = leaf.hi[u] - leaf.lo[u], nv = leaf.hi[v] - leaf.lo[v];
			std::vector<int> g2( nu * nv, 0 ); // texture + 1
			for( int j = 0; j < nv; j++ ) for( int i = 0; i < nu; i++ )
			{
				int p[3];
				if( T.c[u][leaf.lo[u] + i] < 0 || T.c[v][leaf.lo[v] + j] < 0 ) continue;
				p[a] = s == 0 ? T.c[a][g] / STU_UNIT - 1 : T.c[a][g] / STU_UNIT;
				p[u] = T.c[u][leaf.lo[u] + i] / STU_UNIT;
				p[v] = T.c[v][leaf.lo[v] + j] / STU_UNIT;
				if( p[u] >= size[u] || p[v] >= size[v] ) continue;
				int t = -1;
				if( p[a] < 0 || p[a] >= size[a] ) t = TEX_SKY;
				else
				{
					const int idx = m.Index( p[0], p[1], p[2] ), c = cls[idx];
					if( c == CLS_SOLID )
					{
						t = Studio_BlockTexture( m.cells[idx], a == 2 ? ( s == 0 ? 0 : 2 ) : 1 );
						if( a == 2 && s == 0 && paint[idx] ) t = paint[idx];
					}
					else if( c != leaf.cls ) t = STUT_WATER; // water surface, seen from both sides
				}
				g2[j * nu + i] = t + 1;
			}
			for( int j = 0; j < nv; j++ ) for( int i = 0; i < nu; i++ )
			{
				const int t = g2[j * nu + i];
				if( !t ) continue;
				const int lim = t == TEX_SKY + 1 ? 64 : MAXFACE;
				int e = 1, f = 1;
				while( i + e < nu && e < lim && g2[j * nu + i + e] == t ) e++;
				for( ; j + f < nv && f < lim; f++ )
				{
					bool ok = true;
					for( int k = 0; k < e && ok; k++ ) ok = g2[( j + f ) * nu + i + k] == t;
					if( !ok ) break;
				}
				for( int b = 0; b < f; b++ ) for( int k = 0; k < e; k++ ) g2[( j + b ) * nu + i + k] = 0;
				stuFace_t F;
				F.axis = a; F.neg = s; F.at = T.c[a][g];
				F.u0 = T.c[u][leaf.lo[u] + i]; F.v0 = T.c[v][leaf.lo[v] + j];
				F.u1 = T.c[u][leaf.lo[u] + i + e]; F.v1 = T.c[v][leaf.lo[v] + j + f];
				F.tex = t - 1; F.leaf = li; F.node = w.path[q].node;
				faces.push_back( F );
			}
		}
	}
}

static void Studio_LightFace( const stuLight_t &light, const stuFace_t &F, bytes_t &out )
{
	const int a = F.axis, u = a == 0 ? 1 : 0, v = a == 2 ? 1 : 2;
	const int half = STU_UNIT / 2; // 16 texels
	const int nu = ( F.u1 - F.u0 ) / half + 1, nv = ( F.v1 - F.v0 ) / half + 1;
	if( F.tex == STUT_LAMP ) { out.assign( nu * nv * 3, 250 ); return; }
	out.resize( nu * nv * 3 );

	std::vector<int> nearLamps;
	if( !light.lamps.empty( ))
	{
		std::vector<std::pair<float, int> > l;
		float c[3];
		c[a] = (float)F.at / STU_UNIT; c[u] = ( F.u0 + F.u1 ) * 0.5f / STU_UNIT; c[v] = ( F.v0 + F.v1 ) * 0.5f / STU_UNIT;
		const float r = STU_LAMP_RANGE + 0.71f * std::max( F.u1 - F.u0, F.v1 - F.v0 ) / STU_UNIT + 1;
		for( size_t i = 0; i < light.lamps.size(); i++ )
		{
			float d = 0;
			for( int k = 0; k < 3; k++ ) { float e = light.lamps[i][k] + 0.5f - c[k]; d += e * e; }
			if( d < r * r ) l.push_back( std::make_pair( d, (int)i ));
		}
		std::sort( l.begin(), l.end( ));
		if( l.size() > 16 ) l.resize( 16 );
		for( size_t i = 0; i < l.size(); i++ ) nearLamps.push_back( l[i].second );
	}

	for( int j = 0; j < nv; j++ ) for( int i = 0; i < nu; i++ )
	{
		// a little inside the face, so the sample is never in the wall next to it
		float p[3];
		p[a] = ( F.at + ( F.neg ? -1.0f : 1.0f )) / STU_UNIT;
		p[u] = Clamp( (float)( F.u0 + i * half ), F.u0 + 1.0f, F.u1 - 1.0f ) / STU_UNIT;
		p[v] = Clamp( (float)( F.v1 - j * half ), F.v0 + 1.0f, F.v1 - 1.0f ) / STU_UNIT; // t goes down
		light.At( p, a * 2 + F.neg, &nearLamps, &out[( j * nu + i ) * 3] );
	}
}

static bool Studio_Standable( const CStudioMap &m, int x, int y, int z )
{
	return m.Inside( x, y, z ) && z + 1 < m.sz && m.Solid( x, y, z - 1 ) &&
		!m.Solid( x, y, z ) && !m.Solid( x, y, z + 1 ) && m.Get( x, y, z ) != STU_WATER;
}

// The game does not use a spawn point when a player is within 64 units of it, and kills that
// player when no other point is free: two blocks aside in a straight line are not enough
static bool Studio_SpawnsApart( const std::array<int, 3> &a, const std::array<int, 3> &b )
{
	const float dx = std::max( 0.0f, abs( a[0] - b[0] ) * (float)STU_UNIT - 17.0f ), dy = std::max( 0.0f, abs( a[1] - b[1] ) * (float)STU_UNIT - 17.0f );
	const float dz = std::max( 0.0f, abs( a[2] - b[2] ) * (float)STU_UNIT - 37.0f );
	return dx * dx + dy * dy + dz * dz > 65.0f * 65.0f;
}

// places for "want" players around the start cells (walkable cells next to them)
static void Studio_Spawns( const CStudioMap &m, std::vector<std::array<int, 3> > &spots, size_t want, std::vector<std::array<int, 3> > &taken )
{
	std::vector<std::array<int, 3> > out;
	std::vector<uint8_t> seen( m.cells.size(), 0 );
	std::vector<std::array<int, 3> > queue;
	for( size_t i = 0; i < spots.size(); i++ )
	{
		std::array<int, 3> p = spots[i];
		while( p[2] > 1 && !m.Solid( p[0], p[1], p[2] - 1 )) p[2]--; // floating marker: down to the ground
		const int idx = m.Index( p[0], p[1], p[2] );
		if( seen[idx] ) continue;
		seen[idx] = 1;
		queue.push_back( p );
	}
	for( size_t i = 0; i < queue.size() && i < 4000; i++ )
	{
		const std::array<int, 3> p = queue[i];
		static const int d[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
		for( int k = 0; k < 4; k++ ) for( int dz = 1; dz >= -1; dz-- )
		{
			const int x = p[0] + d[k][0], y = p[1] + d[k][1], z = p[2] + dz;
			if( !Studio_Standable( m, x, y, z ) || seen[m.Index( x, y, z )] ) continue;
			seen[m.Index( x, y, z )] = 1;
			queue.push_back( std::array<int, 3>{ { x, y, z } } );
		}
	}
	// first the cells with enough space between them; on a very small place also the ones close by
	for( int pass = 0; pass < 2; pass++ ) for( size_t i = 0; i < queue.size() && out.size() < want; i++ )
	{
		const std::array<int, 3> &p = queue[i];
		if( !Studio_Standable( m, p[0], p[1], p[2] )) continue;
		bool ok = true;
		for( size_t k = 0; k < taken.size() && ok; k++ )
			ok = pass ? taken[k] != p : Studio_SpawnsApart( taken[k], p );
		if( !ok ) continue;
		taken.push_back( p );
		out.push_back( p );
	}
	spots.swap( out );
}

// no spawn point placed: the walkable cell nearest to a corner of the map
static bool Studio_AutoSpawn( const CStudioMap &m, bool farSide, std::vector<std::array<int, 3> > &spots )
{
	float best = 1e30f;
	std::array<int, 3> b = { { 0, 0, 0 } };
	for( int y = 1; y < m.sy - 1; y++ ) for( int x = 1; x < m.sx - 1; x++ )
		for( int z = m.sz - 2; z > 0; z-- )
			if( Studio_Standable( m, x, y, z ))
			{
				float dx = (float)( farSide ? m.sx - 4 - x : x - 3 ), dy = (float)( farSide ? m.sy - 4 - y : y - 3 );
				float d = dx * dx + dy * dy + z * 0.5f;
				if( d < best ) { best = d; b[0] = x; b[1] = y; b[2] = z; }
				break; // highest floor only
			}
	if( best > 1e29f ) return false;
	spots.push_back( b );
	return true;
}

static void Studio_AddKey( std::string &e, const char *key, const std::string &value )
{
	e += '"'; e += key; e += "\" \""; e += value; e += "\"\n";
}
static std::string Studio_Vec( int x, int y, int z )
{
	char b[64];
	snprintf( b, sizeof( b ), "%d %d %d", x, y, z );
	return b;
}

static bool Studio_WriteBSP( const CStudioMap &m, bytes_t &bsp, const char *skyName, bool shell, bool bsp2, studioCompileInfo_t &info )
{
	const int size[3] = { m.sx, m.sy, m.sz };
	stuWriter_t W;
	W.bsp2 = bsp2;
	m.OriginOffset( W.off );
	W.edges.push_back( std::make_pair( 0, 0 ));

	std::vector<uint8_t> cls( m.cells.size( )), paint( m.cells.size(), 0 );
	for( size_t i = 0; i < cls.size(); i++ )
		cls[i] = Studio_IsSolid( m.cells[i] ) ? CLS_SOLID : ( m.cells[i] == STU_WATER ? CLS_WATER : CLS_EMPTY );

	// --- devices -------------------------------------------------------------
	std::vector<stuBrushEnt_t> ents;
	std::vector<std::array<int, 3> > spawn[2];
	info.bombSites = 0;
	for( int z = 0; z < m.sz; z++ ) for( int y = 0; y < m.sy; y++ ) for( int x = 0; x < m.sx; x++ )
	{
		const int b = m.cells[m.Index( x, y, z )];
		if( !Studio_IsDevice( b )) continue;
		stuBrushEnt_t e;
		e.ladderAxis = -1; e.ladderNeg = 0;
		if( b == STU_DEV_CT || b == STU_DEV_T )
			spawn[b == STU_DEV_T].push_back( std::array<int, 3>{ { x, y, z } } );
		else if( b == STU_DEV_BOMBA || b == STU_DEV_BOMBB || b == STU_DEV_BUY )
		{
			const int r = b == STU_DEV_BUY ? 2 : 1;
			const int c[3] = { x, y, z };
			for( int a = 0; a < 3; a++ )
			{
				e.lo[a] = std::max( 0, a == 2 ? z : c[a] - r ) * STU_UNIT;
				e.hi[a] = std::min( size[a], ( a == 2 ? z + 2 : c[a] + r + 1 )) * STU_UNIT;
			}
			if( b == STU_DEV_BUY )
				e.keys = "\"classname\" \"func_buyzone\"\n\"team\" \"0\"\n";
			else
			{
				e.keys = "\"classname\" \"func_bomb_target\"\n";
				info.bombSites++;
				for( int j = y - 1; j <= y + 1; j++ ) for( int i = x - 1; i <= x + 1; i++ )
					if( m.Inside( i, j, z - 1 )) paint[m.Index( i, j, z - 1 )] = b == STU_DEV_BOMBA ? STUT_BOMBA : STUT_BOMBB;
			}
			ents.push_back( e );
		}
		else if( b == STU_DEV_LADDER )
		{
			if( z > 0 && m.Get( x, y, z - 1 ) == STU_DEV_LADDER ) continue; // part of the ladder below
			int top = z + 1;
			while( m.Get( x, y, top ) == STU_DEV_LADDER ) top++;
			static const int d[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
			int best = 0, score = -1;
			for( int k = 0; k < 4; k++ )
			{
				int n = 0;
				for( int i = z; i < top; i++ ) n += m.Solid( x + d[k][0], y + d[k][1], i );
				if( n > score ) { score = n; best = k; }
			}
			const int a = best / 2, o = 1 - a, c[3] = { x, y, z };
			e.lo[2] = z * STU_UNIT; e.hi[2] = top * STU_UNIT;
			e.lo[o] = c[o] * STU_UNIT + 4; e.hi[o] = ( c[o] + 1 ) * STU_UNIT - 4;
			if( best & 1 ) { e.lo[a] = c[a] * STU_UNIT; e.hi[a] = c[a] * STU_UNIT + 4; }
			else { e.lo[a] = ( c[a] + 1 ) * STU_UNIT - 4; e.hi[a] = ( c[a] + 1 ) * STU_UNIT; }
			e.keys = "\"classname\" \"func_ladder\"\n";
			ents.push_back( e );
			// the picture: a separate brush, func_ladder itself is not drawn
			e.lo[o] = c[o] * STU_UNIT; e.hi[o] = ( c[o] + 1 ) * STU_UNIT;
			e.ladderAxis = a; e.ladderNeg = ( best & 1 ) ? 0 : 1;
			e.keys = "\"classname\" \"func_illusionary\"\n\"rendermode\" \"4\"\n\"renderamt\" \"255\"\n\"skin\" \"-1\"\n";
			ents.push_back( e );
		}
	}

	// --- trees -----------------------------------------------------------------
	stuTree_t T;
	const int zero[3] = { 0, 0, 0 };
	const int root = T.Build( cls, size, zero, zero, false );
	std::vector<int> leafNum( T.leafs.size(), 0 ), leafOrder;
	int numLeafs = 1; // 0 = the shared solid leaf
	for( size_t i = 0; i < T.leafs.size(); i++ )
		if( T.leafs[i].cls != CLS_SOLID ) { leafNum[i] = numLeafs++; leafOrder.push_back( (int)i ); }
	const int visLeafs = numLeafs - 1;
	const int entLeaf = numLeafs; // empty leaf shared by the brush entities
	if( !ents.empty( )) numLeafs++;

	std::vector<stuFace_t> raw, faces;
	Studio_WorldFaces( m, cls, paint, T, root, raw );
	if( shell ) for( size_t i = 0; i < raw.size(); i++ ) raw[i].tex = TEX_SKY;

	// faces sorted by node
	std::vector<int> firstFace( T.nodes.size(), 0 ), numFaces( T.nodes.size(), 0 ), pos;
	for( size_t i = 0; i < raw.size(); i++ ) numFaces[raw[i].node]++;
	for( size_t i = 1; i < T.nodes.size(); i++ ) firstFace[i] = firstFace[i - 1] + numFaces[i - 1];
	pos = firstFace;
	faces.resize( raw.size( ));
	for( size_t i = 0; i < raw.size(); i++ ) faces[pos[raw[i].node]++] = raw[i];
	const int worldFaces = (int)faces.size();

	std::vector<std::pair<int, int> > entFaces( ents.size( ));
	for( size_t i = 0; i < ents.size(); i++ )
	{
		entFaces[i] = std::make_pair( (int)faces.size(), 0 );
		const stuBrushEnt_t &e = ents[i];
		if( e.ladderAxis < 0 ) continue;
		const int a = e.ladderAxis, o = 1 - a;
		for( int z = e.lo[2]; z < e.hi[2]; z += STU_UNIT * 4 ) // short pieces: lightmap size
		{
			stuFace_t F;
			F.axis = a; F.neg = e.ladderNeg; F.at = e.ladderNeg ? e.lo[a] : e.hi[a];
			F.u0 = e.lo[o]; F.u1 = e.hi[o]; F.v0 = z; F.v1 = std::min( z + STU_UNIT * 4, e.hi[2] );
			F.tex = STUT_LADDER; F.leaf = F.node = -1;
			faces.push_back( F );
			entFaces[i].second++;
		}
	}

	// --- light -----------------------------------------------------------------
	std::vector<bytes_t> lm( faces.size( ));
	if( !shell )
	{
		const stuLight_t light( m );
		int threads = Clamp( (int)std::thread::hardware_concurrency(), 1, 6 );
		std::vector<std::thread> pool;
		for( int t = 0; t < threads; t++ )
			pool.push_back( std::thread( [&faces, &lm, &light, t, threads]() {
				for( size_t i = t; i < faces.size(); i += threads )
					if( faces[i].tex != TEX_SKY && faces[i].tex != STUT_WATER )
						Studio_LightFace( light, faces[i], lm[i] );
			} ));
		for( size_t t = 0; t < pool.size(); t++ ) pool[t].join();
	}

	// --- geometry: corners first, then every corner that lies on the border of another face is
	//     added to it, so there are no pinholes between big and small faces ----------------------
	std::map<std::array<int, 3>, std::vector<int> > onLine; // axis, other two coordinates
	{
		std::vector<std::array<int, 3> > all;
		for( size_t i = 0; i < faces.size(); i++ )
		{
			const stuFace_t &F = faces[i];
			const int a = F.axis, u = a == 0 ? 1 : 0, v = a == 2 ? 1 : 2;
			if( F.tex == TEX_SKY || F.node < 0 ) continue;
			for( int c = 0; c < 4; c++ )
			{
				std::array<int, 3> p;
				p[a] = F.at; p[u] = ( c & 1 ) ? F.u1 : F.u0; p[v] = ( c & 2 ) ? F.v1 : F.v0;
				all.push_back( p );
			}
		}
		std::sort( all.begin(), all.end( ));
		all.erase( std::unique( all.begin(), all.end( )), all.end( ));
		for( size_t i = 0; i < all.size(); i++ ) for( int a = 0; a < 3; a++ )
		{
			std::array<int, 3> k = { { a, all[i][( a + 1 ) % 3], all[i][( a + 2 ) % 3] } };
			onLine[k].push_back( all[i][a] );
		}
		for( std::map<std::array<int, 3>, std::vector<int> >::iterator i = onLine.begin(); i != onLine.end(); ++i )
			std::sort( i->second.begin(), i->second.end( ));
	}

	std::vector<std::vector<int> > leafFaces( numLeafs );
	for( size_t i = 0; i < faces.size(); i++ )
	{
		const stuFace_t &F = faces[i];
		const int a = F.axis, u = a == 0 ? 1 : 0, v = a == 2 ? 1 : 2;
		std::array<int, 3> c[4];
		const int uu[4] = { F.u0, F.u0, F.u1, F.u1 }, vv[4] = { F.v0, F.v1, F.v1, F.v0 };
		for( int k = 0; k < 4; k++ ) { c[k][a] = F.at; c[k][u] = uu[k]; c[k][v] = vv[k]; }
		if(( a == 1 ) != ( F.neg == 1 )) std::reverse( c, c + 4 );

		std::vector<int> poly;
		for( int k = 0; k < 4; k++ )
		{
			const std::array<int, 3> &p = c[k], &q = c[( k + 1 ) % 4];
			poly.push_back( W.Vert( p ));
			if( F.tex == TEX_SKY || F.node < 0 ) continue;
			const int ax = p[0] != q[0] ? 0 : ( p[1] != q[1] ? 1 : 2 );
			std::array<int, 3> key = { { ax, p[( ax + 1 ) % 3], p[( ax + 2 ) % 3] } };
			const std::vector<int> &l = onLine[key];
			const int lo = std::min( p[ax], q[ax] ), hi = std::max( p[ax], q[ax] );
			std::vector<int> mid;
			for( std::vector<int>::const_iterator t = std::upper_bound( l.begin(), l.end(), lo ); t != l.end() && *t < hi; ++t ) mid.push_back( *t );
			if( p[ax] > q[ax] ) std::reverse( mid.begin(), mid.end( ));
			for( size_t t = 0; t < mid.size(); t++ ) { std::array<int, 3> n = p; n[ax] = mid[t]; poly.push_back( W.Vert( n )); }
		}
		const int firstEdge = (int)W.surfEdges.size();
		for( size_t k = 0; k < poly.size(); k++ ) W.Edge( poly[k], poly[( k + 1 ) % poly.size()] );

		int lightOfs = -1;
		if( !lm[i].empty( )) { lightOfs = (int)W.L[8].size(); W.L[8].insert( W.L[8].end(), lm[i].begin(), lm[i].end( )); }

		const int texinfo = F.tex * 3 + a, plane = W.planes.Get( a, F.at + W.off[a] );
		bytes_t &f = W.L[7];
		if( bsp2 ) { Put<int32_t>( f, plane ); Put<int32_t>( f, F.neg ); Put<int32_t>( f, firstEdge ); Put<int32_t>( f, (int)poly.size( )); Put<int32_t>( f, texinfo ); }
		else { Put<uint16_t>( f, (uint16_t)plane ); Put<int16_t>( f, (int16_t)F.neg ); Put<int32_t>( f, firstEdge ); Put<int16_t>( f, (int16_t)poly.size( )); Put<int16_t>( f, (int16_t)texinfo ); }
		Put<uint32_t>( f, lightOfs >= 0 ? 0xFFFFFF00u : 0xFFFFFFFFu ); // light styles
		Put<int32_t>( f, lightOfs );
		leafFaces[F.leaf >= 0 ? leafNum[F.leaf] : entLeaf].push_back( (int)i );
	}

	// --- nodes and clip hulls ------------------------------------------------------
	int numNodes = 0, numClip = 0;
	for( size_t i = 0; i < T.nodes.size(); i++, numNodes++ )
	{
		const stuTree_t::node_t &n = T.nodes[i];
		Put<int32_t>( W.L[5], W.planes.Get( n.axis, T.c[n.axis][n.k] + W.off[n.axis] ));
		for( int s = 0; s < 2; s++ )
		{
			int c = n.ch[s];
			if( c < 0 ) c = -( leafNum[LEAF_BASE - c] + 1 ); // solid = leaf 0 = -1
			W.Child( W.L[5], c );
		}
		for( int k = 0; k < 3; k++ ) W.Bound( W.L[5], T.c[k][n.lo[k]] + W.off[k] );
		for( int k = 0; k < 3; k++ ) W.Bound( W.L[5], T.c[k][n.hi[k]] + W.off[k] );
		W.Count( W.L[5], firstFace[i] );
		W.Count( W.L[5], numFaces[i] );
	}

	static const int H[3][6] = { { -16, -16, -36, 16, 16, 36 }, { -32, -32, -32, 32, 32, 32 }, { -16, -16, -18, 16, 16, 18 } };
	int heads[4] = { root, 0, 0, 0 };
	for( int h = 0; h < 3; h++ )
	{
		stuTree_t Q;
		const int r = Q.Build( cls, size, H[h], H[h] + 3, true );
		heads[h + 1] = r < 0 ? r : r + numClip;
		for( size_t i = 0; i < Q.nodes.size(); i++ )
		{
			Put<int32_t>( W.L[9], W.planes.Get( Q.nodes[i].axis, Q.c[Q.nodes[i].axis][Q.nodes[i].k] + W.off[Q.nodes[i].axis] ));
			for( int s = 0; s < 2; s++ ) { int c = Q.nodes[i].ch[s]; W.Child( W.L[9], c < 0 ? c : c + numClip ); }
		}
		numClip += (int)Q.nodes.size();
	}

	// --- models ----------------------------------------------------------------------
	bytes_t &M = W.L[14];
	for( int k = 0; k < 3; k++ ) Put<float>( M, (float)W.off[k] );
	for( int k = 0; k < 3; k++ ) Put<float>( M, (float)( size[k] * STU_UNIT + W.off[k] ));
	for( int k = 0; k < 3; k++ ) Put<float>( M, 0 );
	for( int k = 0; k < 4; k++ ) Put<int32_t>( M, heads[k] );
	Put<int32_t>( M, visLeafs ); Put<int32_t>( M, 0 ); Put<int32_t>( M, worldFaces );

	std::string text = "{\n";
	Studio_AddKey( text, "classname", "worldspawn" );
	Studio_AddKey( text, "MaxRange", "8192" );
	Studio_AddKey( text, "skyname", skyName && skyName[0] ? skyName : "desert" );
	Studio_AddKey( text, "wad", "" );
	Studio_AddKey( text, "studio_version", STU_COMPILER_VERSION );
	text += "}\n";
	const stuSun_t sun = Studio_Sun( m.sky );
	{
		// light of the models that stand in the open (sv_skycolor)
		char b[256];
		const float yaw = atan2f( -sun.dir[1], -sun.dir[0] ) * 57.29578f, pitch = -asinf( sun.dir[2] ) * 57.29578f;
		snprintf( b, sizeof( b ), "{\n\"classname\" \"light_environment\"\n\"origin\" \"0 0 %d\"\n\"angles\" \"0 %d 0\"\n\"pitch\" \"%d\"\n\"_light\" \"%d %d %d 160\"\n}\n",
			m.sz * STU_UNIT - 40, (int)yaw, (int)pitch, (int)sun.sun[0], (int)sun.sun[1], (int)sun.sun[2] );
		text += b;
	}

	for( size_t i = 0; i < ents.size(); i++ )
	{
		const stuBrushEnt_t &e = ents[i];
		int head[4];
		// box: six planes in a row; hull 0 as nodes, the others as clip nodes
		for( int h = 0; h < 4; h++ )
		{
			head[h] = h ? numClip : numNodes;
			for( int k = 0; k < 6; k++ )
			{
				const int a = k / 2;
				const bool hi = ( k & 1 ) != 0;
				int d = ( hi ? e.hi[a] : e.lo[a] ) + W.off[a];
				if( h ) d += hi ? -H[h - 1][a] : -H[h - 1][a + 3]; // grown by the player box
				const int out = h ? -1 : -( entLeaf + 1 );
				const int in = k == 5 ? ( h ? -2 : -1 ) : head[h] + k + 1;
				bytes_t &o = h ? W.L[9] : W.L[5];
				Put<int32_t>( o, W.planes.Get( a, d ));
				W.Child( o, hi ? out : in );  // front = greater
				W.Child( o, hi ? in : out );
				if( h ) { numClip++; continue; }
				for( int q = 0; q < 3; q++ ) W.Bound( o, e.lo[q] + W.off[q] );
				for( int q = 0; q < 3; q++ ) W.Bound( o, e.hi[q] + W.off[q] );
				W.Count( o, k ? 0 : entFaces[i].first );
				W.Count( o, k ? 0 : entFaces[i].second );
				numNodes++;
			}
		}
		for( int k = 0; k < 3; k++ ) Put<float>( M, (float)( e.lo[k] + W.off[k] ));
		for( int k = 0; k < 3; k++ ) Put<float>( M, (float)( e.hi[k] + W.off[k] ));
		for( int k = 0; k < 3; k++ ) Put<float>( M, 0 );
		for( int k = 0; k < 4; k++ ) Put<int32_t>( M, head[k] );
		Put<int32_t>( M, 1 ); Put<int32_t>( M, entFaces[i].first ); Put<int32_t>( M, entFaces[i].second );
		char b[32];
		snprintf( b, sizeof( b ), "\"model\" \"*%d\"\n", (int)i + 1 );
		text += "{\n" + e.keys + b + "}\n";
	}

	// --- spawn points -------------------------------------------------------------------
	info.autoCT = spawn[0].empty(); info.autoT = spawn[1].empty();
	if( shell )
	{
		text += "{\n\"classname\" \"info_player_start\"\n\"origin\" \"" + Studio_Vec( 20, 20, 60 ) + "\"\n}\n";
		text += "{\n\"classname\" \"info_player_deathmatch\"\n\"origin\" \"" + Studio_Vec( 100, 20, 60 ) + "\"\n}\n";
	}
	else
	{
		std::vector<std::array<int, 3> > taken; // of both teams
		for( int t = 0; t < 2; t++ )
			if( spawn[t].empty() && !Studio_AutoSpawn( m, t == 1, spawn[t] )) return false; // nowhere to stand
		for( int t = 0; t < 2; t++ )
		{
			Studio_Spawns( m, spawn[t], 16, taken );
			if( spawn[t].empty( )) return false;
		}
		for( int t = 0; t < 2; t++ )
		{
			// look at the middle of the other team
			float c[2] = { 0, 0 };
			for( size_t i = 0; i < spawn[!t].size(); i++ ) { c[0] += spawn[!t][i][0]; c[1] += spawn[!t][i][1]; }
			c[0] /= spawn[!t].size(); c[1] /= spawn[!t].size();
			for( size_t i = 0; i < spawn[t].size(); i++ )
			{
				const std::array<int, 3> &p = spawn[t][i];
				int yaw = (int)( atan2f( c[1] - p[1], c[0] - p[0] ) * 57.29578f );
				if( yaw < 0 ) yaw += 360;
				text += "{\n";
				Studio_AddKey( text, "classname", t ? "info_player_deathmatch" : "info_player_start" );
				Studio_AddKey( text, "origin", Studio_Vec( p[0] * STU_UNIT + 20 + W.off[0], p[1] * STU_UNIT + 20 + W.off[1], p[2] * STU_UNIT + 38 + W.off[2] ));
				Studio_AddKey( text, "angles", Studio_Vec( 0, yaw, 0 ));
				text += "}\n";
			}
		}
	}
	info.ctSpawns = (int)spawn[0].size(); info.tSpawns = (int)spawn[1].size();
	W.L[0].assign( text.begin(), text.end( ));
	W.L[0].push_back( 0 );

	// --- textures ---------------------------------------------------------------------------
	std::vector<uint8_t> usedTex( NUM_BSPTEX, 0 );
	for( size_t i = 0; i < faces.size(); i++ ) usedTex[faces[i].tex] = 1;
	{
		bytes_t &t = W.L[2];
		std::vector<bytes_t> tex( NUM_BSPTEX );
		for( int i = 0; i < NUM_BSPTEX; i++ )
		{
			if( !usedTex[i] ) continue;
			char name[16];
			memset( name, 0, sizeof( name ));
			strncpy( name, i == TEX_SKY ? "sky" : s_texName[i], 15 );
			const int w = i == TEX_SKY ? 16 : STU_TEX;
			tex[i].insert( tex[i].end(), name, name + 16 );
			Put<int32_t>( tex[i], w ); Put<int32_t>( tex[i], w );
			for( int k = 0, o = 40, s = w; k < 4; k++, s /= 2 ) { Put<int32_t>( tex[i], o ); o += s * s; }
			if( i == TEX_SKY ) { std::vector<uint8_t> blue( 16 * 16 * 4, 200 ); Studio_Palettize( tex[i], &blue[0], 16, false ); }
			else Studio_Palettize( tex[i], Studio_TextureRGBA( i ), STU_TEX, i == STUT_LADDER );
			while( tex[i].size() & 3 ) tex[i].push_back( 0 );
		}
		Put<int32_t>( t, NUM_BSPTEX );
		int o = 4 + NUM_BSPTEX * 4;
		for( int i = 0; i < NUM_BSPTEX; i++ ) { Put<int32_t>( t, usedTex[i] ? o : -1 ); o += (int)tex[i].size(); }
		for( int i = 0; i < NUM_BSPTEX; i++ ) t.insert( t.end(), tex[i].begin(), tex[i].end( ));
	}
	for( int t = 0; t < NUM_BSPTEX; t++ ) for( int a = 0; a < 3; a++ )
	{
		float r[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
		const float k = (float)STU_TEX / STU_UNIT;
		r[a == 0 ? 1 : 0] = k;
		r[4 + ( a == 2 ? 1 : 2 )] = -k;
		for( int i = 0; i < 8; i++ ) Put<float>( W.L[6], r[i] );
		Put<int32_t>( W.L[6], t );
		Put<int32_t>( W.L[6], ( t == TEX_SKY || t == STUT_WATER ) ? 1 : 0 );
	}

	// --- the rest ------------------------------------------------------------------------------
	for( size_t i = 0; i < W.verts.size(); i++ ) for( int k = 0; k < 3; k++ ) Put<float>( W.L[3], (float)( W.verts[i][k] + W.off[k] ));
	std::vector<int> marks;
	for( int i = 0; i < numLeafs; i++ )
	{
		const stuTree_t::leaf_t *l = i >= 1 && i <= visLeafs ? &T.leafs[leafOrder[i - 1]] : NULL;
		Put<int32_t>( W.L[10], i == 0 ? -2 : ( l && l->cls == CLS_WATER ? -3 : -1 ));
		Put<int32_t>( W.L[10], -1 ); // no visibility data
		for( int s = 0; s < 2; s++ ) for( int k = 0; k < 3; k++ )
			W.Bound( W.L[10], l ? T.c[k][s ? l->hi[k] : l->lo[k]] + W.off[k] : 0 );
		W.Count( W.L[10], (int)marks.size( ));
		W.Count( W.L[10], (int)leafFaces[i].size( ));
		Put<int32_t>( W.L[10], 0 );
		marks.insert( marks.end(), leafFaces[i].begin(), leafFaces[i].end( ));
	}
	for( size_t i = 0; i < marks.size(); i++ ) W.Count( W.L[11], marks[i] );
	for( size_t i = 0; i < W.edges.size(); i++ ) { W.Count( W.L[12], W.edges[i].first ); W.Count( W.L[12], W.edges[i].second ); }
	for( size_t i = 0; i < W.surfEdges.size(); i++ ) Put<int32_t>( W.L[13], W.surfEdges[i] );
	for( size_t i = 0; i < W.planes.list.size(); i++ )
	{
		for( int a = 0; a < 3; a++ ) Put<float>( W.L[1], a == W.planes.list[i].first ? 1.0f : 0.0f );
		Put<float>( W.L[1], (float)W.planes.list[i].second );
		Put<int32_t>( W.L[1], W.planes.list[i].first );
	}

	info.faces = (int)faces.size(); info.nodes = numNodes; info.leafs = numLeafs; info.clipnodes = numClip; info.verts = (int)W.verts.size();
	info.bsp2 = bsp2;
	if( !bsp2 && ( numNodes > 32000 || numLeafs > 32000 || numClip > 32000 || W.verts.size() > 65000 || W.edges.size() > 65000 ||
		faces.size() > 65000 || marks.size() > 65000 || W.planes.list.size() > 65000 ))
		return false; // too big for version 30

	bsp.clear();
	Put<int32_t>( bsp, bsp2 ? ( 'B' | 'S' << 8 | 'P' << 16 | '2' << 24 ) : 30 );
	int ofs = 4 + 15 * 8;
	for( int i = 0; i < 15; i++ ) { Put<int32_t>( bsp, ofs ); Put<int32_t>( bsp, (int)W.L[i].size( )); ofs += ( (int)W.L[i].size() + 3 ) & ~3; }
	for( int i = 0; i < 15; i++ ) { while( W.L[i].size() & 3 ) W.L[i].push_back( 0 ); bsp.insert( bsp.end(), W.L[i].begin(), W.L[i].end( )); }
	return true;
}

bool CStudioMap::Compile( bytes_t &bsp, const char *skyName, studioCompileInfo_t *info ) const
{
	studioCompileInfo_t tmp;
	memset( &tmp, 0, sizeof( tmp ));
	Studio_TextureRGBA( 0 );
	bool ok = Studio_WriteBSP( *this, bsp, skyName, false, false, tmp );
	if( !ok && tmp.clipnodes ) // too many nodes for version 30: BSP2, which Xash3D also reads
		ok = Studio_WriteBSP( *this, bsp, skyName, false, true, tmp );
	if( info ) *info = tmp;
	return ok;
}

bool CStudioMap::CompileShell( bytes_t &bsp, int x, int y, int z, const char *skyName )
{
	CStudioMap m;
	studioCompileInfo_t tmp;
	memset( &tmp, 0, sizeof( tmp ));
	m.sx = x; m.sy = y; m.sz = z;
	m.cells.assign( x * y * z, STU_AIR );
	return Studio_WriteBSP( m, bsp, skyName, true, false, tmp );
}
