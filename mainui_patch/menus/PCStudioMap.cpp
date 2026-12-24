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

// ---------------------------------------------------------------------------
// stairs, slopes, half blocks
// ---------------------------------------------------------------------------
// written in the map files: never change the order
static const uint8_t s_shapeMat[STU_SHAPE_MATS] =
{
	STU_GRASS, STU_DIRT, STU_STONE, STU_BRICK, STU_PLANK, STU_METAL, STU_SANDSTONE, STU_SAND, STU_CONCRETE, STU_GRAYBRICK, STU_SNOW
};
static const int s_dirX[4] = { 1, 0, -1, 0 }, s_dirY[4] = { 0, 1, 0, -1 };

int Studio_ShapeMaterial( int b )
{
	return Studio_IsShape( b ) ? s_shapeMat[( b - STU_SHAPE_FIRST ) / STU_VARIANTS] : b;
}

int Studio_MakeShape( int block, int kind, int dir )
{
	block = Studio_ShapeMaterial( block );
	for( int i = 0; i < STU_SHAPE_MATS; i++ )
		if( s_shapeMat[i] == block ) return STU_SHAPE_FIRST + i * STU_VARIANTS + kind * 4 + ( kind == STU_HALF ? 0 : ( dir & 3 ));
	return 0;
}

int Studio_ShapePieces( int b, studioPiece_t out[4] )
{
	if( !Studio_IsShape( b )) return 0;
	const int kind = Studio_ShapeKind( b ), dir = Studio_ShapeDir( b ), a = dir & 1;
	const bool back = dir >= 2; // goes up to the negative side
	memset( out, 0, sizeof( studioPiece_t ) * 4 );
	for( int i = 0; i < 4; i++ ) for( int k = 0; k < 3; k++ ) out[i].hi[k] = 4;
	if( kind == STU_HALF ) { out[0].hi[2] = 2; return 1; }
	if( kind == STU_STAIRS )
	{
		for( int i = 0; i < 4; i++ ) // columns
		{
			out[i].lo[a] = back ? 3 - i : i;
			out[i].hi[a] = out[i].lo[a] + 1;
			out[i].hi[2] = i + 1;
		}
		return 4;
	}
	// 1:1 slope, or 1:2 in two halves
	const int m = kind == STU_SLOPE ? 1 : 2;
	out[0].n[a] = back ? 1 : -1;
	out[0].n[2] = m;
	out[0].d = ( back ? 4 : 0 ) + ( kind == STU_SLOPE_HIGH ? 4 : 0 );
	if( kind == STU_SLOPE_LOW ) out[0].hi[2] = 2;
	return 1;
}

float Studio_ShapeTop( int b, float x0, float y0, float x1, float y1 )
{
	const int kind = Studio_ShapeKind( b ), dir = Studio_ShapeDir( b );
	if( kind == STU_HALF ) return 0.5f;
	float t = dir == 0 ? x1 : ( dir == 1 ? y1 : ( dir == 2 ? 1.0f - x0 : 1.0f - y0 ));
	t = Clamp( t, 0.0f, 1.0f );
	if( kind == STU_STAIRS ) return Clamp( (int)ceilf( t * 4.0f - 0.001f ), 1, 4 ) * 0.25f;
	return kind == STU_SLOPE ? t : ( kind == STU_SLOPE_LOW ? t * 0.5f : 0.5f + t * 0.5f );
}

int Studio_ShapeQuads( int b, studioQuad_t out[20] )
{
	studioPiece_t pc[4];
	const int num = Studio_ShapePieces( b, pc ), kind = Studio_ShapeKind( b ), a = Studio_ShapeDir( b ) & 1, o = 1 - a;
	const bool back = Studio_ShapeDir( b ) >= 2 && kind != STU_HALF;
	int n = 0;
	for( int i = 0; i < num; i++ )
	{
		const studioPiece_t &p = pc[i];
		// heights at the low and the high end of the piece
		float hl = p.hi[2] * 0.25f, hh = hl;
		if( p.n[2] ) hl = kind == STU_SLOPE_HIGH ? 0.5f : 0.0f;
		const float lo = p.lo[a] * 0.25f, hi = p.hi[a] * 0.25f;
		const float h0 = back ? hh : hl, h1 = back ? hl : hh; // at lo, at hi
		for( int side = 0; side < 6; side++ )
		{
			studioQuad_t q;
			memset( &q, 0, sizeof( q ));
			const int ax = side / 2;
			const bool neg = ( side & 1 ) != 0;
			q.side = side;
			q.n[ax] = neg ? -1.0f : 1.0f;
			if( ax == 2 )
			{
				if( neg && i ) continue; // one bottom for all pieces
				const float l = neg ? 0.0f : lo, h = neg ? 1.0f : hi;
				for( int k = 0; k < 4; k++ )
				{
					const bool far_ = k == 1 || k == 2;
					q.p[k][a] = far_ ? h : l; q.p[k][o] = k >= 2 ? 1.0f : 0.0f;
					q.p[k][2] = neg ? 0.0f : ( far_ ? h1 : h0 );
				}
				q.border = neg || ( !p.n[2] && p.hi[2] == 4 );
				if( !neg && p.n[2] )
				{
					const float l2 = sqrtf( 1.0f + (float)( p.n[2] * p.n[2] ));
					q.side = 6;
					for( int k = 0; k < 3; k++ ) q.n[k] = p.n[k] / l2;
				}
			}
			else if( ax == a )
			{
				const float h = neg ? h0 : h1;
				float z0 = 0.0f;
				if( kind == STU_STAIRS )
				{
					if( neg == back ) { if( i < 3 ) continue; }  // the high end: one piece
					else z0 = i * 0.25f;                         // the risers
				}
				if( h <= z0 ) continue;
				for( int k = 0; k < 4; k++ ) { q.p[k][a] = neg ? lo : hi; q.p[k][o] = ( k == 1 || k == 2 ) ? 1.0f : 0.0f; q.p[k][2] = k >= 2 ? h : z0; }
				q.border = neg ? p.lo[a] == 0 : p.hi[a] == 4;
			}
			else
			{
				for( int k = 0; k < 4; k++ )
				{
					const bool far_ = k == 1 || k == 2;
					q.p[k][o] = neg ? 0.0f : 1.0f; q.p[k][a] = far_ ? hi : lo;
					q.p[k][2] = k < 2 ? 0.0f : ( far_ ? h1 : h0 );
				}
				q.border = true;
			}
			out[n++] = q;
		}
	}
	return n;
}

const char *Studio_BlockName( int b )
{
	b = Studio_ShapeMaterial( b );
	if( Studio_IsDevice( b )) return s_devName[b - STU_DEV_CT];
	return ( b >= 0 && b <= STU_LASTBLOCK ) ? s_blocks[b].name : "";
}

int Studio_BlockTexture( int b, int side )
{
	if( Studio_IsDevice( b )) return STUT_DEV_CT + ( b - STU_DEV_CT );
	if( Studio_IsShape( b ))
	{
		b = Studio_ShapeMaterial( b );
		if( b == STU_GRASS && side == 1 ) return STUT_DIRT; // the grass border fits only whole blocks
	}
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

void CStudioMap::Create( int size, int ground, int skyType, int blockUnit )
{
	unit = blockUnit == STU_LARGE ? STU_LARGE : STU_SMALL;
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
		FB( 31, 24, 3, 32, 25, 6, STU_AIR ); FB( 29, 24, 5, 30, 25, 6, STU_AIR ); FB( 33, 24, 5, 34, 25, 6, STU_AIR );
		FB( 31, 27, 6, 32, 28, 7, STU_LAMP );
		FB( 14, 20, 3, 17, 22, 4, STU_CRATE ); FB( 14, 21, 4, 16, 22, 5, STU_CRATE ); FB( 20, 14, 3, 21, 15, 4, STU_CRATE );
		FB( 33, 14, 3, 35, 19, 5, STU_METAL );
		for( int i = 0; i < 4; i++ ) 
		{
			FB( 14 + i, 28, 3, 15 + i, 31, 3 + i, STU_CONCRETE );
			FB( 14 + i, 28, 3 + i, 15 + i, 31, 4 + i, Studio_MakeShape( STU_CONCRETE, STU_STAIRS, 0 ));
		}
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
// version 1: blocks of 40 units, no shapes; version 2: the block size is in the high byte of the sky
// ---------------------------------------------------------------------------
#define STU_FILE_VERSION 2

static void PutLE( bytes_t &b, uint32_t v, int n ) { for( int i = 0; i < n; i++ ) b.push_back( (uint8_t)( v >> ( i * 8 ))); }
static uint32_t GetLE( const uint8_t *p, int n ) { uint32_t v = 0; for( int i = 0; i < n; i++ ) v |= (uint32_t)p[i] << ( i * 8 ); return v; }

void CStudioMap::Save( bytes_t &out ) const
{
	out.clear();
	out.push_back( 'X' ); out.push_back( 'S' ); out.push_back( 'T' ); out.push_back( 'U' );
	PutLE( out, STU_FILE_VERSION, 4 );
	PutLE( out, sx, 2 ); PutLE( out, sy, 2 ); PutLE( out, sz, 2 ); PutLE( out, sky | unit << 8, 2 );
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
	if( !d || len < 24 || memcmp( d, "XSTU", 4 ) || GetLE( d + 4, 4 ) < 1 || GetLE( d + 4, 4 ) > STU_FILE_VERSION )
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
	sky = Clamp( (int)d[14], 0, STU_SKY_COUNT - 1 );
	unit = GetLE( d + 4, 4 ) == 1 || d[15] == STU_LARGE ? STU_LARGE : STU_SMALL;
	cells.swap( c );
	return true;
}

// ---------------------------------------------------------------------------
// rays
// ---------------------------------------------------------------------------
// ray against a shape; org in blocks from the corner of the cell. A ray that starts inside a piece
// passes it (light samples next to a slope)
static bool Studio_RayShape( int b, const float org[3], const float dir[3], float &dist, int &axis, int &side, float n[3] )
{
	studioPiece_t pc[4];
	const int num = Studio_ShapePieces( b, pc );
	bool found = false;
	for( int i = 0; i < num; i++ )
	{
		float t0 = -1e30f, t1 = 1e30f;
		int best = -1;
		for( int k = 0; k < 7; k++ )
		{
			float d, v; // distance in front of the plane, speed away from it
			if( k == 6 )
			{
				if( !pc[i].n[2] ) break;
				d = v = 0;
				for( int a = 0; a < 3; a++ ) { d += pc[i].n[a] * org[a]; v += pc[i].n[a] * dir[a]; }
				d -= pc[i].d * 0.25f;
			}
			else
			{
				const int a = k / 2;
				if( k & 1 ) { d = pc[i].lo[a] * 0.25f - org[a]; v = -dir[a]; }
				else { d = org[a] - pc[i].hi[a] * 0.25f; v = dir[a]; }
			}
			if( fabsf( v ) < 1e-8f ) { if( d > 0 ) { t0 = 1e30f; break; } continue; }
			const float t = -d / v;
			if( v < 0 ) { if( t > t0 ) { t0 = t; best = k; } }
			else t1 = std::min( t1, t );
		}
		if( best < 0 || t0 >= t1 || t0 < 1e-5f || t0 >= dist ) continue;
		dist = t0;
		found = true;
		n[0] = n[1] = n[2] = 0;
		if( best == 6 )
		{
			const float l = sqrtf( 1.0f + (float)( pc[i].n[2] * pc[i].n[2] ));
			for( int a = 0; a < 3; a++ ) n[a] = pc[i].n[a] / l;
			axis = 2; side = 1;
		}
		else { axis = best / 2; side = ( best & 1 ) ? -1 : 1; n[axis] = (float)side; }
	}
	return found;
}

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
				hit.n[0] = hit.n[1] = hit.n[2] = 0;
				hit.n[axis] = (float)hit.dir;
				return true;
			}
			if( Studio_IsShape( b ))
			{
				const float o[3] = { org[0] - c[0], org[1] - c[1], org[2] - c[2] };
				float dist = maxDist;
				if( Studio_RayShape( b, o, dir, dist, hit.axis, hit.dir, hit.n ))
				{
					hit.cell[0] = c[0]; hit.cell[1] = c[1]; hit.cell[2] = c[2];
					hit.dist = dist;
					return true;
				}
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
#define STU_NORMALS 14 // 6 sides (axis * 2 + negative), 4 slopes 1:1, 4 slopes 1:2 (by direction)

struct stuLight_t
{
	const CStudioMap &m;
	stuSun_t sun;
	float normal[STU_NORMALS][3], tangent[STU_NORMALS][2][3];
	float rays[STU_NORMALS][STU_AO_RAYS][3]; // cosine weighted, one set per normal
	std::vector<std::array<int, 3> > lamps;

	explicit stuLight_t( const CStudioMap &map ) : m( map ), sun( Studio_Sun( map.sky ))
	{
		memset( normal, 0, sizeof( normal )); memset( tangent, 0, sizeof( tangent ));
		for( int f = 0; f < STU_NORMALS; f++ )
		{
			float *n = normal[f], *u = tangent[f][0], *v = tangent[f][1];
			if( f < 6 )
			{
				n[f / 2] = ( f & 1 ) ? -1.0f : 1.0f;
				u[( f / 2 + 1 ) % 3] = 1.0f;
				v[( f / 2 + 2 ) % 3] = 1.0f;
			}
			else
			{
				const int d = ( f - 6 ) & 3, k = f < 10 ? 1 : 2;
				const float l = sqrtf( 1.0f + (float)( k * k ));
				n[0] = -s_dirX[d] / l; n[1] = -s_dirY[d] / l; n[2] = k / l;
				u[0] = s_dirX[d] * k / l; u[1] = s_dirY[d] * k / l; u[2] = 1.0f / l;
				v[0] = (float)-s_dirY[d]; v[1] = (float)s_dirX[d];
			}
			for( int i = 0; i < STU_AO_RAYS; i++ )
			{
				const float r2 = ( i + 0.5f ) / STU_AO_RAYS, ang = i * 2.39996323f, r = sqrtf( r2 ), h = sqrtf( 1.0f - r2 );
				for( int k = 0; k < 3; k++ ) rays[f][i][k] = n[k] * h + u[k] * r * cosf( ang ) + v[k] * r * sinf( ang );
			}
		}
		for( int z = 0; z < m.sz; z++ ) for( int y = 0; y < m.sy; y++ ) for( int x = 0; x < m.sx; x++ )
			if( m.cells[m.Index( x, y, z )] == STU_LAMP )
				lamps.push_back( std::array<int, 3>{ { x, y, z } } );
	}

	// p: point just in front of the side (blocks), side = index of the normal
	void At( const float p[3], int side, const std::vector<int> *nearLamps, uint8_t out[3] ) const
	{
		studioHit_t h;
		float c[3] = { 0, 0, 0 };
		const float *n = normal[side];

		// sky and ground light with occlusion
		float open = 0;
		for( int i = 0; i < STU_AO_RAYS; i++ )
		{
			if( !m.Ray( p, rays[side][i], 9.0f, h )) open += rays[side][i][2] < -0.05f ? 0.55f : 1.0f;
			else open += 0.16f + 0.05f * std::min( h.dist, 5.0f ); // light bounced by the blocks around
		}
		open /= STU_AO_RAYS;
		for( int k = 0; k < 3; k++ ) c[k] += sun.ambient[k] * open;

		const float nl = sun.dir[0] * n[0] + sun.dir[1] * n[1] + sun.dir[2] * n[2];
		if( nl > 0.0f )
		{
			// four rays around the point: soft shadow borders
			static const float off[4][2] = { { -0.14f, -0.05f }, { 0.05f, -0.14f }, { 0.14f, 0.05f }, { -0.05f, 0.14f } };
			int lit = 0;
			for( int i = 0; i < 4; i++ )
			{
				float q[3];
				for( int k = 0; k < 3; k++ ) q[k] = p[k] + tangent[side][0][k] * off[i][0] + tangent[side][1][k] * off[i][1];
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
			float w = d[0] * n[0] + d[1] * n[1] + d[2] * n[2];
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

		float nl = sun.dir[0] * hit.n[0] + sun.dir[1] * hit.n[1] + sun.dir[2] * hit.n[2], sh = 0;
		if( nl > 0 )
		{
			float q[3];
			for( int k = 0; k < 3; k++ ) q[k] = p[k] + hit.n[k] * 0.02f;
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
	const bool shape = Studio_IsShape( block );
	CStudioMap one; // shapes: rays against a map of one block, same view as the whole blocks
	if( shape )
	{
		one.sx = one.sy = one.sz = 1;
		one.cells.assign( 1, (uint8_t)block );
	}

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
			else if( shape )
			{
				// point on the plane z = 1 below this pixel, then into the block
				const float dx = ( px - ( c - a )) / a, dy = ( py - ( y0 + b )) / b;
				const float k = hh / b * 0.5f; // one block down = this much to the back
				float o[3] = { ( dx - dy ) * 0.5f, 1.0f - ( dx + dy ) * 0.5f, 1.0f }, d[3] = { k, k, -1.0f };
				const float l = sqrtf( 2 * k * k + 1.0f );
				for( int q = 0; q < 3; q++ ) { d[q] /= l; o[q] -= d[q] * 4.0f; }
				studioHit_t hit;
				if( !one.Ray( o, d, 20.0f, hit )) continue;
				float p[3];
				for( int q = 0; q < 3; q++ ) p[q] = o[q] + d[q] * hit.dist;
				side = hit.axis == 2 ? 0 : 1;
				m = hit.axis == 2 ? ( hit.n[2] > 0.99f ? 1.0f : 0.90f ) : ( hit.axis == 0 ? 0.80f : 0.62f );
				u = hit.axis == 0 ? p[1] : p[0]; v = hit.axis == 2 ? p[1] : 1.0f - p[2];
				u = Clamp( u, 0.0f, 0.999f ); v = Clamp( v, 0.0f, 0.999f );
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

// SHAPE: a cell with stairs or a slope, cut up further by the planes of its pieces. WET: the same in water
enum { CLS_EMPTY = 0, CLS_SOLID = 1, CLS_WATER = 2, CLS_SHAPE = 3, CLS_WET = 4 };
#define LEAF_BASE -1000000000  // child code of leaf i = LEAF_BASE - i

static inline int Studio_OpenClass( int cls ) { return cls == CLS_SHAPE ? CLS_EMPTY : ( cls == CLS_WET ? CLS_WATER : cls ); }

// n * p = d with whole numbers: every corner of a block or a step is a whole unit
struct stuPlane_t
{
	int n[3], d;
	bool operator<( const stuPlane_t &o ) const
	{
		for( int k = 0; k < 3; k++ ) if( n[k] != o.n[k] ) return n[k] < o.n[k];
		return d < o.d;
	}
	bool operator==( const stuPlane_t &o ) const { return n[0] == o.n[0] && n[1] == o.n[1] && n[2] == o.n[2] && d == o.d; }
	int Axis( void ) const { return n[1] == 0 && n[2] == 0 ? 0 : ( n[0] == 0 && n[2] == 0 ? 1 : ( n[0] == 0 && n[1] == 0 ? 2 : 3 )); }
	float Len( void ) const { return sqrtf( (float)( n[0] * n[0] + n[1] * n[1] + n[2] * n[2] )); }
	stuPlane_t Moved( const int off[3] ) const { stuPlane_t r = *this; r.d += n[0] * off[0] + n[1] * off[1] + n[2] * off[2]; return r; }
};

static stuPlane_t Studio_AxisPlane( int axis, int d )
{
	stuPlane_t p = { { 0, 0, 0 }, d };
	p.n[axis] = 1;
	return p;
}
// planes of the tree point up or to the positive side; true = it was turned around
static bool Studio_Canonical( stuPlane_t &p )
{
	const int a = p.Axis();
	if( p.n[a == 3 ? 2 : a] > 0 ) return false;
	for( int k = 0; k < 3; k++ ) p.n[k] = -p.n[k];
	p.d = -p.d;
	return true;
}

struct stuPlanes_t
{
	std::map<stuPlane_t, int> index;
	std::vector<stuPlane_t> list;
	int Get( const stuPlane_t &p )
	{
		std::map<stuPlane_t, int>::iterator i = index.find( p );
		if( i != index.end( )) return i->second;
		int n = (int)list.size();
		index[p] = n;
		list.push_back( p );
		return n;
	}
	int Get( int axis, int dist ) { return Get( Studio_AxisPlane( axis, dist )); }
};

typedef std::array<double, 3> stuPoint_t;
typedef std::vector<stuPoint_t> stuPoly_t;
#define STU_EPS 0.02

static double Studio_Dist( const stuPlane_t &p, const stuPoint_t &v )
{
	const double d = p.n[0] * v[0] + p.n[1] * v[1] + p.n[2] * v[2] - p.d;
	return p.Axis() < 3 ? d : d / sqrt( (double)( p.n[0] * p.n[0] + p.n[1] * p.n[1] + p.n[2] * p.n[2] ));
}

static void Studio_Split( const stuPoly_t &in, const stuPlane_t &p, stuPoly_t *front, stuPoly_t *back )
{
	const size_t n = in.size();
	std::vector<double> d( n );
	for( size_t i = 0; i < n; i++ ) d[i] = Studio_Dist( p, in[i] );
	if( front ) front->clear();
	if( back ) back->clear();
	bool anyF = false, anyB = false;
	for( size_t i = 0; i < n; i++ )
	{
		const size_t j = ( i + 1 ) % n;
		if( d[i] > -STU_EPS && front ) front->push_back( in[i] );
		if( d[i] < STU_EPS && back ) back->push_back( in[i] );
		anyF |= d[i] >= STU_EPS;
		anyB |= d[i] <= -STU_EPS;
		if(( d[i] >= STU_EPS && d[j] <= -STU_EPS ) || ( d[i] <= -STU_EPS && d[j] >= STU_EPS ))
		{
			const double t = d[i] / ( d[i] - d[j] );
			stuPoint_t m;
			for( int k = 0; k < 3; k++ ) m[k] = in[i][k] + ( in[j][k] - in[i][k] ) * t;
			if( front ) front->push_back( m );
			if( back ) back->push_back( m );
		}
	}
	if( front && !anyF ) front->clear();
	if( back && !anyB ) back->clear();
}

// convex solid: planes point outwards
struct stuSolid_t
{
	std::vector<std::pair<stuPlane_t, stuPoly_t> > f;

	void Box( const int lo[3], const int hi[3] )
	{
		f.clear();
		for( int s = 0; s < 6; s++ )
		{
			const int a = s / 2, u = ( a + 1 ) % 3, v = ( a + 2 ) % 3;
			stuPlane_t p = Studio_AxisPlane( a, hi[a] );
			if( s & 1 ) { p.n[a] = -1; p.d = -lo[a]; }
			stuPoly_t q( 4 );
			for( int k = 0; k < 4; k++ )
			{
				q[k][a] = ( s & 1 ) ? lo[a] : hi[a];
				q[k][u] = ( k == 1 || k == 2 ) ? hi[u] : lo[u];
				q[k][v] = k >= 2 ? hi[v] : lo[v];
			}
			f.push_back( std::make_pair( p, q ));
		}
	}
	void Range( const stuPlane_t &p, double &mn, double &mx ) const
	{
		mn = 1e30; mx = -1e30;
		for( size_t i = 0; i < f.size(); i++ ) for( size_t k = 0; k < f[i].second.size(); k++ )
		{
			const double d = Studio_Dist( p, f[i].second[k] );
			mn = std::min( mn, d ); mx = std::max( mx, d );
		}
	}
	// the part behind the plane; the caller knows that the plane goes through the solid
	void Cut( const stuPlane_t &p, stuSolid_t &out ) const
	{
		out.f.clear();
		// new side: a big square on the plane, cut by all others
		int a = 0;
		for( int k = 1; k < 3; k++ ) if( abs( p.n[k] ) > abs( p.n[a] )) a = k;
		const int u = ( a + 1 ) % 3, v = ( a + 2 ) % 3;
		stuPoly_t cap( 4 ), t;
		for( int k = 0; k < 4; k++ )
		{
			cap[k][u] = ( k == 1 || k == 2 ) ? 30000 : -30000;
			cap[k][v] = k >= 2 ? 30000 : -30000;
			cap[k][a] = ( p.d - p.n[u] * cap[k][u] - p.n[v] * cap[k][v] ) / p.n[a];
		}
		for( size_t i = 0; i < f.size(); i++ )
		{
			Studio_Split( f[i].second, p, NULL, &t );
			if( t.size() >= 3 ) out.f.push_back( std::make_pair( f[i].first, t ));
			if( cap.size() < 3 ) continue;
			Studio_Split( cap, f[i].first, NULL, &t );
			cap.swap( t );
		}
		if( cap.size() >= 3 ) out.f.push_back( std::make_pair( p, cap ));
	}
	void Bounds( int lo[3], int hi[3] ) const
	{
		double l[3] = { 1e30, 1e30, 1e30 }, h[3] = { -1e30, -1e30, -1e30 };
		for( size_t i = 0; i < f.size(); i++ ) for( size_t k = 0; k < f[i].second.size(); k++ )
			for( int a = 0; a < 3; a++ ) { l[a] = std::min( l[a], f[i].second[k][a] ); h[a] = std::max( h[a], f[i].second[k][a] ); }
		for( int a = 0; a < 3; a++ ) { lo[a] = (int)floor( l[a] + 0.01 ); hi[a] = (int)ceil( h[a] - 0.01 ); }
	}
};

// piece of a shape in units, joined over equal cells side by side
struct stuBrush_t
{
	int lo[3], hi[3];
	std::vector<stuPlane_t> p; // outwards

	// grown by a player box of +-mx: the exact sum of both bodies
	stuBrush_t Grown( const int mx[3] ) const
	{
		stuBrush_t r = *this;
		for( int a = 0; a < 3; a++ ) { r.lo[a] -= mx[a]; r.hi[a] += mx[a]; }
		for( size_t i = 0; i < r.p.size(); i++ )
			for( int a = 0; a < 3; a++ ) r.p[i].d += abs( r.p[i].n[a] ) * mx[a];
		return r;
	}
};

// cells: number of equal cells in a row (from x, y, z along the axis "along")
static void Studio_Brushes( int block, int x, int y, int z, int along, int cells, int unit, std::vector<stuBrush_t> &out )
{
	studioPiece_t pc[4];
	const int num = Studio_ShapePieces( block, pc ), c[3] = { x * unit, y * unit, z * unit }, q = unit / 4;
	for( int i = 0; i < num; i++ )
	{
		stuBrush_t b;
		for( int a = 0; a < 3; a++ ) { b.lo[a] = c[a] + pc[i].lo[a] * q; b.hi[a] = c[a] + pc[i].hi[a] * q; }
		b.hi[along] += ( cells - 1 ) * unit;
		for( int a = 0; a < 3; a++ )
		{
			b.p.push_back( Studio_AxisPlane( a, b.hi[a] ));
			stuPlane_t p = Studio_AxisPlane( a, -b.lo[a] );
			p.n[a] = -1;
			b.p.push_back( p );
		}
		if( pc[i].n[2] )
		{
			stuPlane_t p = { { pc[i].n[0], pc[i].n[1], pc[i].n[2] }, pc[i].d * q };
			b.p.push_back( p.Moved( c ));
		}
		out.push_back( b );
	}
}

// axis along which equal shapes continue each other
static int Studio_ShapeAlong( int b ) { return Studio_ShapeKind( b ) == STU_HALF ? 0 : 1 - ( Studio_ShapeDir( b ) & 1 ); }

// kd tree over the grid (hull 0) or over the grid grown by a player box (clip hulls)
struct stuTree_t
{
	// k: border of the grid, -1 = plane inside a shape cell. lo, hi: units
	struct node_t { stuPlane_t p; int axis, k; int ch[2]; int lo[3], hi[3]; };
	// g: cells of the grid. sub: tree of a SHAPE or WET leaf
	struct leaf_t { int lo[3], hi[3], glo[3], ghi[3]; int cls, sub; };

	std::vector<int> c[3];           // cell borders, units
	int n[3];
	std::vector<uint8_t> s;          // class of every cell
	std::vector<int> sum[4];         // summed volume of the cells of class 1..4 (empty: no such cell)
	const std::vector<stuBrush_t> *brushes; // pieces of the shapes, grown by the player box
	std::vector<node_t> nodes;
	std::vector<leaf_t> leafs;
	bool hull;

	int I( int x, int y, int z ) const { return ( z * ( n[1] + 1 ) + y ) * ( n[0] + 1 ) + x; }

	void Prepare( void )
	{
		for( int q = 0; q < 4; q++ )
		{
			std::vector<int> &t = sum[q];
			t.clear();
			if( std::find( s.begin(), s.end(), (uint8_t)( q + 1 )) == s.end( )) continue;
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
	int Leaf( const leaf_t &q )
	{
		if( hull ) return q.cls == CLS_SOLID ? -2 : -1;
		leafs.push_back( q );
		return LEAF_BASE - ( (int)leafs.size() - 1 );
	}

	// tree inside shape cells: P = this part of space, B = pieces that may reach into it
	int Sub( const stuSolid_t &P, const std::vector<const stuBrush_t *> &B, int cls )
	{
		leaf_t q;
		memset( &q, 0, sizeof( q ));
		P.Bounds( q.lo, q.hi );
		q.cls = cls;
		q.sub = 0;

		std::vector<const stuBrush_t *> in;     // pieces that fill a part of P
		std::vector<stuSolid_t> part;
		std::vector<stuPlane_t> cand;
		for( size_t i = 0; i < B.size(); i++ )
		{
			const stuBrush_t &b = *B[i];
			bool apart = false;
			for( int a = 0; a < 3; a++ ) apart |= b.lo[a] >= q.hi[a] || b.hi[a] <= q.lo[a];
			if( apart ) continue;
			stuSolid_t cur = P, next;
			std::vector<stuPlane_t> through;
			for( size_t k = 0; k < b.p.size() && !apart; k++ )
			{
				double mn, mx;
				P.Range( b.p[k], mn, mx );
				if( mx > STU_EPS && mn < -STU_EPS ) through.push_back( b.p[k] );
				if( mx <= STU_EPS ) continue;
				cur.Range( b.p[k], mn, mx );
				if( mn >= -STU_EPS ) apart = true;
				else if( mx > STU_EPS ) { cur.Cut( b.p[k], next ); cur.f.swap( next.f ); apart = cur.f.size() < 4; }
			}
			if( apart ) continue;
			if( through.empty( )) { q.cls = CLS_SOLID; return Leaf( q ); }
			in.push_back( &b );
			part.push_back( cur );
			for( size_t k = 0; k < through.size(); k++ ) { Studio_Canonical( through[k] ); cand.push_back( through[k] ); }
		}
		if( in.empty( )) return Leaf( q );

		std::sort( cand.begin(), cand.end( ));
		cand.erase( std::unique( cand.begin(), cand.end( )), cand.end( ));
		const size_t step = 1 + cand.size() / 40;
		double bestScore = 1e30;
		stuPlane_t best = cand[0];
		for( size_t i = 0; i < cand.size(); i += step )
		{
			int split = 0, front = 0, back = 0;
			for( size_t k = 0; k < part.size(); k++ )
			{
				double mn, mx;
				part[k].Range( cand[i], mn, mx );
				if( mn < -STU_EPS && mx > STU_EPS ) split++;
				else if( mn >= -STU_EPS ) front++;
				else back++;
			}
			const double score = split * 3.0 + fabs( (double)( front - back )) + ( cand[i].Axis() == 3 ? 0.5 : 0.0 );
			if( score < bestScore ) { bestScore = score; best = cand[i]; }
		}

		const int id = (int)nodes.size();
		node_t d;
		d.p = best; d.axis = best.Axis(); d.k = -1; d.ch[0] = d.ch[1] = 0;
		memcpy( d.lo, q.lo, sizeof( d.lo )); memcpy( d.hi, q.hi, sizeof( d.hi ));
		nodes.push_back( d );
		stuPlane_t turned = best;
		for( int k = 0; k < 3; k++ ) turned.n[k] = -turned.n[k];
		turned.d = -turned.d;
		stuSolid_t F, K;
		P.Cut( turned, F );
		P.Cut( best, K );
		const int f = Sub( F, in, cls ), b = Sub( K, in, cls );
		nodes[id].ch[0] = f;
		nodes[id].ch[1] = b;
		return id;
	}

	// index of a node, or a leaf code (hull 0), or contents -1 / -2 (clip hulls)
	int Rec( const int *l, const int *h )
	{
		const long v = (long)( h[0] - l[0] ) * ( h[1] - l[1] ) * ( h[2] - l[2] );
		int num[4], full = -1;
		bool any = false;
		for( int q = 0; q < 4; q++ )
		{
			num[q] = sum[q].empty() ? 0 : Count( q, l, h );
			any |= num[q] != 0;
			if( num[q] == v ) full = q;
		}
		if( !any || full >= 0 )
		{
			leaf_t q;
			for( int a = 0; a < 3; a++ ) { q.lo[a] = c[a][l[a]]; q.hi[a] = c[a][h[a]]; q.glo[a] = l[a]; q.ghi[a] = h[a]; }
			q.cls = full + 1;
			q.sub = 0;
			if( q.cls != CLS_SHAPE && q.cls != CLS_WET ) return Leaf( q );
			std::vector<const stuBrush_t *> in;
			for( size_t i = 0; i < brushes->size(); i++ )
			{
				const stuBrush_t &b = ( *brushes )[i];
				if( b.lo[0] < q.hi[0] && b.hi[0] > q.lo[0] && b.lo[1] < q.hi[1] && b.hi[1] > q.lo[1] && b.lo[2] < q.hi[2] && b.hi[2] > q.lo[2] )
					in.push_back( &b );
			}
			stuSolid_t P;
			P.Box( q.lo, q.hi );
			const int sub = Sub( P, in, Studio_OpenClass( q.cls ));
			if( hull ) return sub;
			q.sub = sub;
			return Leaf( q );
		}
		double best = 1e30;
		int ba = 0, bd = l[0] + 1;
		for( int a = 0; a < 3; a++ ) for( int d = l[a] + 1; d < h[a]; d++ )
		{
			int m[3] = { h[0], h[1], h[2] };
			m[a] = d;
			const double va = (double)v / ( h[a] - l[a] ) * ( d - l[a] ), vb = v - va;
			double g = 0;
			for( int q = 0; q < 4; q++ )
			{
				const int k = num[q];
				if( !k ) continue;
				const double ka = Count( q, l, m ), pa = ka / va, pb = ( k - ka ) / vb;
				g += va * pa * ( 1 - pa ) + vb * pb * ( 1 - pb );
			}
			g += 1e-4 * v * fabs( (double)( d - l[a] ) / ( h[a] - l[a] ) - 0.5 );
			if( g < best ) { best = g; ba = a; bd = d; }
		}
		const int id = (int)nodes.size();
		node_t q;
		q.p = Studio_AxisPlane( ba, c[ba][bd] );
		q.axis = ba; q.k = bd; q.ch[0] = q.ch[1] = 0;
		for( int a = 0; a < 3; a++ ) { q.lo[a] = c[a][l[a]]; q.hi[a] = c[a][h[a]]; }
		nodes.push_back( q );
		int l2[3] = { l[0], l[1], l[2] }, h2[3] = { h[0], h[1], h[2] };
		l2[ba] = bd; h2[ba] = bd;
		const int f = Rec( l2, h ), b = Rec( l, h2 );
		nodes[id].ch[0] = f;
		nodes[id].ch[1] = b;
		return id;
	}
	// class of cell x,y,z of the map; outside = solid
	int Build( const std::vector<uint8_t> &cls, const int size[3], const int *mn, const int *mx, bool isHull,
		int unit, const std::vector<stuBrush_t> &pieces )
	{
		hull = isHull;
		brushes = &pieces;
		for( int a = 0; a < 3; a++ )
		{
			std::vector<int> &q = c[a];
			for( int i = 0; i <= size[a]; i++ ) { q.push_back( i * unit - mx[a] ); q.push_back( i * unit - mn[a] ); }
			q.push_back( -3 * unit );
			q.push_back(( size[a] + 3 ) * unit );
			std::sort( q.begin(), q.end( ));
			q.erase( std::unique( q.begin(), q.end( )), q.end( ));
			n[a] = (int)q.size() - 1;
		}
		std::vector<int> r[3][2];
		for( int a = 0; a < 3; a++ ) for( int i = 0; i < n[a]; i++ )
		{
			r[a][0].push_back( (int)floor( (double)( c[a][i] + mn[a] ) / unit ));
			r[a][1].push_back( (int)ceil( (double)( c[a][i + 1] + mx[a] ) / unit ) - 1 );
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
							if( isHull && t == CLS_WET ) t = CLS_SHAPE;
							if( t == CLS_WATER && isHull ) continue;
							w = t == CLS_SOLID ? t : std::max( w, t );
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
	stuPlane_t p;                          // plane as in the tree
	int neg;                               // 1 = the face looks to the back of the plane
	int axis;                              // the texture is put on along this axis
	int normal;                            // index, see stuLight_t
	std::vector<std::array<int, 3> > v;    // corners, units * STU_FIX
	int tex, leaf, node;
};
#define STU_FIX 256
#define MAXFACE 6 // blocks: 192 texels, below the 256 of the original engine

static void Studio_SetPoly( stuFace_t &F, const stuPoly_t &poly )
{
	F.v.clear();
	for( size_t i = 0; i < poly.size(); i++ )
	{
		std::array<int, 3> q;
		for( int k = 0; k < 3; k++ ) q[k] = (int)floor( poly[i][k] * STU_FIX + 0.5 );
		if( F.v.empty() || ( q != F.v.back() && ( i + 1 < poly.size() || q != F.v[0] ))) F.v.push_back( q );
	}
	if( F.v.size() < 3 ) { F.v.clear(); return; }
	// clockwise when seen from the front
	double n[3] = { 0, 0, 0 };
	for( size_t i = 0; i < F.v.size(); i++ )
	{
		const std::array<int, 3> &a = F.v[i], &b = F.v[( i + 1 ) % F.v.size()];
		for( int k = 0; k < 3; k++ )
		{
			const int u = ( k + 1 ) % 3, w = ( k + 2 ) % 3;
			n[k] += ( (double)a[u] - F.v[0][u] ) * ( (double)b[w] - F.v[0][w] ) - ( (double)a[w] - F.v[0][w] ) * ( (double)b[u] - F.v[0][u] );
		}
	}
	double d = 0;
	for( int k = 0; k < 3; k++ ) d += n[k] * F.p.n[k];
	if(( d > 0 ) != ( F.neg != 0 )) std::reverse( F.v.begin(), F.v.end( ));
}

static stuFace_t Studio_RectFace( int axis, int neg, int at, int u0, int v0, int u1, int v1, int tex )
{
	stuFace_t F;
	F.p = Studio_AxisPlane( axis, at );
	F.neg = neg; F.axis = axis; F.normal = axis * 2 + neg;
	F.tex = tex; F.leaf = F.node = -1;
	const int u = axis == 0 ? 1 : 0, v = axis == 2 ? 1 : 2;
	stuPoly_t q( 4 );
	for( int k = 0; k < 4; k++ ) { q[k][axis] = at; q[k][u] = ( k == 1 || k == 2 ) ? u1 : u0; q[k][v] = k >= 2 ? v1 : v0; }
	Studio_SetPoly( F, q );
	return F;
}

// moves a face down the tree; what ends in open space is kept, what is covered by solid is dropped.
// F.node = node of the plane of the face when it is already known
static void Studio_PushFace( const stuTree_t &T, int code, const stuPoly_t &poly, stuFace_t &F, std::vector<stuFace_t> &out )
{
	while( code < 0 )
	{
		const int li = LEAF_BASE - code;
		const stuTree_t::leaf_t &leaf = T.leafs[li];
		if( leaf.cls == CLS_SHAPE || leaf.cls == CLS_WET ) { code = leaf.sub; continue; }
		if( leaf.cls == CLS_SOLID || F.node < 0 ) return;
		stuFace_t q = F;
		q.leaf = li;
		Studio_SetPoly( q, poly );
		if( !q.v.empty( )) out.push_back( q );
		return;
	}
	const stuTree_t::node_t &N = T.nodes[code];
	double mn = 1e30, mx = -1e30;
	for( size_t i = 0; i < poly.size(); i++ ) { const double d = Studio_Dist( N.p, poly[i] ); mn = std::min( mn, d ); mx = std::max( mx, d ); }
	if( mn > -STU_EPS && mx < STU_EPS )
	{
		// on the plane: goes to the side it looks at
		const int old = F.node;
		if( N.p == F.p && F.node < 0 ) F.node = code;
		Studio_PushFace( T, N.ch[F.neg], poly, F, out );
		F.node = old;
		return;
	}
	if( mn > -STU_EPS ) { Studio_PushFace( T, N.ch[0], poly, F, out ); return; }
	if( mx < STU_EPS ) { Studio_PushFace( T, N.ch[1], poly, F, out ); return; }
	stuPoly_t f, b;
	Studio_Split( poly, N.p, &f, &b );
	if( f.size() >= 3 ) Studio_PushFace( T, N.ch[0], f, F, out );
	if( b.size() >= 3 ) Studio_PushFace( T, N.ch[1], b, F, out );
}

// sides of the stairs, slopes and half blocks
static void Studio_ShapeFaces( const CStudioMap &m, const stuTree_t &T, int root, std::vector<stuFace_t> &faces )
{
	const int step[3] = { 1, m.sx, m.sx * m.sy }, size[3] = { m.sx, m.sy, m.sz };
	for( int z = 0; z < m.sz; z++ ) for( int y = 0; y < m.sy; y++ ) for( int x = 0; x < m.sx; x++ )
	{
		const int idx = m.Index( x, y, z ), b = m.cells[idx];
		if( !Studio_IsShape( b )) continue;
		const int al = Studio_ShapeAlong( b ), c[3] = { x, y, z };
		int before = 0; // position in the row of equal shapes
		while( c[al] - before > 0 && m.cells[idx - ( before + 1 ) * step[al]] == b ) before++;
		if( before % MAXFACE ) continue;
		int num = 1;
		while( num < MAXFACE && c[al] + num < size[al] && m.cells[idx + num * step[al]] == b ) num++;

		std::vector<stuBrush_t> pieces;
		Studio_Brushes( b, x, y, z, al, num, m.unit, pieces );
		for( size_t i = 0; i < pieces.size(); i++ )
		{
			stuSolid_t s, t;
			s.Box( pieces[i].lo, pieces[i].hi );
			if( pieces[i].p.size() > 6 ) { s.Cut( pieces[i].p[6], t ); s.f.swap( t.f ); }
			for( size_t k = 0; k < s.f.size(); k++ )
			{
				stuFace_t F;
				F.p = s.f[k].first;
				F.neg = Studio_Canonical( F.p );
				const int a = F.p.Axis();
				F.axis = a == 3 ? 2 : a;
				F.normal = a < 3 ? a * 2 + F.neg : ( F.p.n[2] == 1 ? 6 : 10 ) + Studio_ShapeDir( b );
				F.tex = Studio_BlockTexture( b, F.axis == 2 ? ( F.neg ? 2 : 0 ) : 1 );
				F.leaf = F.node = -1;
				Studio_PushFace( T, root, s.f[k].second, F, faces );
			}
		}
	}
}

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
		const int open = Studio_OpenClass( leaf.cls );

		bool done[3][2] = { { false, false }, { false, false }, { false, false } };
		for( int q = (int)w.path.size() - 1; q >= 0; q-- )
		{
			const stuTree_t::node_t &N = T.nodes[w.path[q].node];
			const int a = N.axis, s = w.path[q].side; // s 0: the leaf is on the positive side
			const int g = s == 0 ? leaf.glo[a] : leaf.ghi[a];
			if( g != N.k || done[a][s] ) continue;
			done[a][s] = true;
			const int u = a == 0 ? 1 : 0, v = a == 2 ? 1 : 2;
			const int nu = leaf.ghi[u] - leaf.glo[u], nv = leaf.ghi[v] - leaf.glo[v];
			std::vector<int> g2( nu * nv, 0 ); // texture + 1
			for( int j = 0; j < nv; j++ ) for( int i = 0; i < nu; i++ )
			{
				int p[3];
				if( T.c[u][leaf.glo[u] + i] < 0 || T.c[v][leaf.glo[v] + j] < 0 ) continue;
				p[a] = s == 0 ? T.c[a][g] / m.unit - 1 : T.c[a][g] / m.unit;
				p[u] = T.c[u][leaf.glo[u] + i] / m.unit;
				p[v] = T.c[v][leaf.glo[v] + j] / m.unit;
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
					else if( Studio_OpenClass( c ) != open ) t = STUT_WATER; // water surface, seen from both sides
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
				stuFace_t F = Studio_RectFace( a, s, T.c[a][g], T.c[u][leaf.glo[u] + i], T.c[v][leaf.glo[v] + j],
					T.c[u][leaf.glo[u] + i + e], T.c[v][leaf.glo[v] + j + f], t - 1 );
				F.leaf = li; F.node = w.path[q].node;
				if( leaf.cls == CLS_SHAPE || leaf.cls == CLS_WET )
				{
					// a part of it can be covered by the shapes in this cell
					stuPoly_t poly( 4 );
					for( int k = 0; k < 4; k++ ) for( int x = 0; x < 3; x++ ) poly[k][x] = (double)F.v[k][x] / STU_FIX;
					Studio_PushFace( T, leaf.sub, poly, F, faces );
				}
				else faces.push_back( F );
			}
		}
	}
}

static void Studio_LightFace( const stuLight_t &light, const stuFace_t &F, const int off[3], bytes_t &out )
{
	const int a = F.axis, u = a == 0 ? 1 : 0, v = a == 2 ? 1 : 2, unit = light.m.unit;
	const double k = (double)STU_TEX / unit;
	double lo[3] = { 1e30, 1e30, 1e30 }, hi[3] = { -1e30, -1e30, -1e30 }, mid[3] = { 0, 0, 0 };
	for( size_t i = 0; i < F.v.size(); i++ ) for( int x = 0; x < 3; x++ )
	{
		const double q = (double)F.v[i][x] / STU_FIX;
		lo[x] = std::min( lo[x], q ); hi[x] = std::max( hi[x], q ); mid[x] += q / F.v.size();
	}
	// one sample every 16 texels, the same grid as in the engine (t goes down)
	const int s0 = (int)floor(( lo[u] + off[u] ) * k / 16 + 1e-4 ), s1 = (int)ceil(( hi[u] + off[u] ) * k / 16 - 1e-4 );
	const int t0 = (int)floor( -( hi[v] + off[v] ) * k / 16 + 1e-4 ), t1 = (int)ceil( -( lo[v] + off[v] ) * k / 16 - 1e-4 );
	const int nu = s1 - s0 + 1, nv = t1 - t0 + 1;
	if( F.tex == STUT_LAMP ) { out.assign( nu * nv * 3, 250 ); return; }
	out.resize( nu * nv * 3 );

	std::vector<int> nearLamps;
	if( !light.lamps.empty( ))
	{
		std::vector<std::pair<float, int> > l;
		const float r = STU_LAMP_RANGE + 0.71f * (float)std::max( hi[u] - lo[u], hi[v] - lo[v] ) / unit + 1;
		for( size_t i = 0; i < light.lamps.size(); i++ )
		{
			float d = 0;
			for( int x = 0; x < 3; x++ ) { float e = light.lamps[i][x] + 0.5f - (float)( lo[x] + hi[x] ) * 0.5f / unit; d += e * e; }
			if( d < r * r ) l.push_back( std::make_pair( d, (int)i ));
		}
		std::sort( l.begin(), l.end( ));
		if( l.size() > 16 ) l.resize( 16 );
		for( size_t i = 0; i < l.size(); i++ ) nearLamps.push_back( l[i].second );
	}

	const float *n = light.normal[F.normal];
	for( int j = 0; j < nv; j++ ) for( int i = 0; i < nu; i++ )
	{
		// a little inside the face, so the sample is never in the wall next to it
		double q[3];
		q[u] = ( s0 + i ) * 16 / k - off[u];
		q[v] = -( t0 + j ) * 16 / k - off[v];
		for( int x = 0; x < 3; x++ ) if( x != a )
			q[x] = hi[x] - lo[x] > 2.0 ? Clamp( q[x], lo[x] + 1.0, hi[x] - 1.0 ) : mid[x];
		float p[3];
		for( int pull = 0; ; pull++ )
		{
			q[a] = ( F.p.d - F.p.n[u] * q[u] - F.p.n[v] * q[v] ) / (double)F.p.n[a];
			for( int x = 0; x < 3; x++ ) p[x] = ( (float)q[x] + n[x] ) / unit;
			// slanted faces: a corner of the grid can lie in the next block
			if( pull == 2 || !light.m.Solid( (int)floorf( p[0] ), (int)floorf( p[1] ), (int)floorf( p[2] ))) break;
			for( int x = 0; x < 3; x++ ) q[x] = pull ? mid[x] : ( q[x] + mid[x] ) * 0.5;
		}
		light.At( p, F.normal, &nearLamps, &out[( j * nu + i ) * 3] );
	}
}

static bool Studio_Walkable( const CStudioMap &m, int x, int y, int z )
{
	if( !m.Inside( x, y, z ) || m.Get( x, y, z ) == STU_WATER ) return false;
	for( int k = 0; k < m.Headroom(); k++ )
		if( z + k >= m.sz || m.Solid( x, y, z + k ) || m.Shape( x, y, z + k )) return false;
	return m.Solid( x, y, z - 1 ) || m.Shape( x, y, z - 1 );
}
static bool Studio_Standable( const CStudioMap &m, int x, int y, int z )
{
	return Studio_Walkable( m, x, y, z ) && m.Solid( x, y, z - 1 );
}

// A player is as wide as a small block, and a body that touches a wall exactly counts as stuck for
// the engine: place in the cell with free space on all sides. false = there is none
static bool Studio_SpawnPlace( const CStudioMap &m, int x, int y, int z, int shift[2] )
{
	static const int d[3] = { 0, -3, 3 };
	for( int i = 0; i < 9; i++ )
	{
		const int c[2] = { x * m.unit + m.unit / 2 + d[i % 3], y * m.unit + m.unit / 2 + d[i / 3] };
		bool ok = c[0] > 16 && c[1] > 16 && c[0] < m.sx * m.unit - 16 && c[1] < m.sy * m.unit - 16; // solid outside
		for( int v = ( c[1] - 17 ) / m.unit; v <= ( c[1] + 16 ) / m.unit; v++ ) for( int u = ( c[0] - 17 ) / m.unit; u <= ( c[0] + 16 ) / m.unit; u++ )
			for( int k = 0; k < m.Headroom() && ok; k++ ) ok = !m.Solid( u, v, z + k ) && !m.Shape( u, v, z + k );
		if( !ok ) continue;
		shift[0] = d[i % 3]; shift[1] = d[i / 3];
		return true;
	}
	return false;
}

// The game does not use a spawn point when a player is within 64 units of it, and kills that
// player when no other point is free
static bool Studio_SpawnsApart( const std::array<int, 3> &a, const std::array<int, 3> &b, int unit )
{
	const float dx = std::max( 0.0f, abs( a[0] - b[0] ) * (float)unit - 17.0f ), dy = std::max( 0.0f, abs( a[1] - b[1] ) * (float)unit - 17.0f );
	const float dz = std::max( 0.0f, abs( a[2] - b[2] ) * (float)unit - 37.0f );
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
		while( p[2] > 1 && !m.Solid( p[0], p[1], p[2] - 1 ) && !m.Shape( p[0], p[1], p[2] - 1 )) p[2]--; // floating marker: down to the ground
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
			if( !Studio_Walkable( m, x, y, z ) || seen[m.Index( x, y, z )] ) continue;
			seen[m.Index( x, y, z )] = 1;
			queue.push_back( std::array<int, 3>{ { x, y, z } } );
		}
	}
	// first the cells with enough space between them; on a very small place also the ones close by
	for( int pass = 0; pass < 2; pass++ ) for( size_t i = 0; i < queue.size() && out.size() < want; i++ )
	{
		const std::array<int, 3> &p = queue[i];
		int shift[2];
		if( !Studio_Standable( m, p[0], p[1], p[2] ) || !Studio_SpawnPlace( m, p[0], p[1], p[2], shift )) continue;
		bool ok = true;
		for( size_t k = 0; k < taken.size() && ok; k++ )
			ok = pass ? taken[k] != p : Studio_SpawnsApart( taken[k], p, m.unit );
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
				int shift[2];
				if( !Studio_SpawnPlace( m, x, y, z, shift )) break;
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
	std::vector<stuBrush_t> pieces;
	for( int z = 0; z < m.sz; z++ ) for( int y = 0; y < m.sy; y++ ) for( int x = 0; x < m.sx; x++ )
	{
		const int b = m.Get( x, y, z );
		if( !Studio_IsShape( b )) continue;
		const bool wet = m.Get( x + 1, y, z ) == STU_WATER || m.Get( x - 1, y, z ) == STU_WATER || m.Get( x, y + 1, z ) == STU_WATER ||
			m.Get( x, y - 1, z ) == STU_WATER || m.Get( x, y, z + 1 ) == STU_WATER;
		cls[m.Index( x, y, z )] = wet ? CLS_WET : CLS_SHAPE;
		// a row of the same shape (any material) is one piece
		const int al = Studio_ShapeAlong( b ), v = ( b - STU_SHAPE_FIRST ) % STU_VARIANTS, dx = al == 0, dy = al == 1;
		int num = 1;
		#define SAME( i ) ( m.Shape( x + dx * ( i ), y + dy * ( i ), z ) && ( m.Get( x + dx * ( i ), y + dy * ( i ), z ) - STU_SHAPE_FIRST ) % STU_VARIANTS == v )
		if( SAME( -1 )) continue;
		while( SAME( num )) num++;
		#undef SAME
		Studio_Brushes( b, x, y, z, al, num, m.unit, pieces );
	}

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
				e.lo[a] = std::max( 0, a == 2 ? z : c[a] - r ) * m.unit;
				e.hi[a] = std::min( size[a], ( a == 2 ? z + 2 : c[a] + r + 1 )) * m.unit;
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
			e.lo[2] = z * m.unit; e.hi[2] = top * m.unit;
			e.lo[o] = c[o] * m.unit + 4; e.hi[o] = ( c[o] + 1 ) * m.unit - 4;
			if( best & 1 ) { e.lo[a] = c[a] * m.unit; e.hi[a] = c[a] * m.unit + 4; }
			else { e.lo[a] = ( c[a] + 1 ) * m.unit - 4; e.hi[a] = ( c[a] + 1 ) * m.unit; }
			e.keys = "\"classname\" \"func_ladder\"\n";
			ents.push_back( e );
			// the picture: a separate brush, func_ladder itself is not drawn
			e.lo[o] = c[o] * m.unit; e.hi[o] = ( c[o] + 1 ) * m.unit;
			e.ladderAxis = a; e.ladderNeg = ( best & 1 ) ? 0 : 1;
			e.keys = "\"classname\" \"func_illusionary\"\n\"rendermode\" \"4\"\n\"renderamt\" \"255\"\n\"skin\" \"-1\"\n";
			ents.push_back( e );
		}
	}

	// --- trees -----------------------------------------------------------------
	stuTree_t T;
	const int zero[3] = { 0, 0, 0 };
	const int root = T.Build( cls, size, zero, zero, false, m.unit, pieces );
	std::vector<int> leafNum( T.leafs.size(), 0 ), leafOrder;
	int numLeafs = 1; // 0 = the shared solid leaf
	for( size_t i = 0; i < T.leafs.size(); i++ )
		if( T.leafs[i].cls != CLS_SOLID && T.leafs[i].cls != CLS_SHAPE && T.leafs[i].cls != CLS_WET ) { leafNum[i] = numLeafs++; leafOrder.push_back( (int)i ); }
	const int visLeafs = numLeafs - 1;
	const int entLeaf = numLeafs; // empty leaf shared by the brush entities
	if( !ents.empty( )) numLeafs++;

	std::vector<stuFace_t> raw, faces;
	Studio_WorldFaces( m, cls, paint, T, root, raw );
	Studio_ShapeFaces( m, T, root, raw );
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
		for( int z = e.lo[2]; z < e.hi[2]; z += m.unit * 4 ) // short pieces: lightmap size
		{
			stuFace_t F = Studio_RectFace( a, e.ladderNeg, e.ladderNeg ? e.lo[a] : e.hi[a], e.lo[o], z, e.hi[o], std::min( z + m.unit * 4, e.hi[2] ), STUT_LADDER );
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
			pool.push_back( std::thread( [&faces, &lm, &light, &W, t, threads]() {
				for( size_t i = t; i < faces.size(); i += threads )
					if( faces[i].tex != TEX_SKY && faces[i].tex != STUT_WATER )
						Studio_LightFace( light, faces[i], W.off, lm[i] );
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
			if( F.tex == TEX_SKY || F.node < 0 ) continue;
			all.insert( all.end(), F.v.begin(), F.v.end( ));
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
		std::vector<int> poly;
		for( size_t k = 0; k < F.v.size(); k++ )
		{
			const std::array<int, 3> &p = F.v[k], &q = F.v[( k + 1 ) % F.v.size()];
			poly.push_back( W.Vert( p ));
			if( F.tex == TEX_SKY || F.node < 0 ) continue;
			if(( p[0] != q[0] ) + ( p[1] != q[1] ) + ( p[2] != q[2] ) != 1 ) continue; // slanted edge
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

		const int texinfo = F.tex * 3 + F.axis, plane = W.planes.Get( F.p.Moved( W.off ));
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
		Put<int32_t>( W.L[5], W.planes.Get( n.p.Moved( W.off )));
		for( int s = 0; s < 2; s++ )
		{
			int c = n.ch[s];
			while( c < 0 && ( T.leafs[LEAF_BASE - c].cls == CLS_SHAPE || T.leafs[LEAF_BASE - c].cls == CLS_WET )) c = T.leafs[LEAF_BASE - c].sub;
			if( c < 0 ) c = -( leafNum[LEAF_BASE - c] + 1 ); // solid = leaf 0 = -1
			W.Child( W.L[5], c );
		}
		for( int k = 0; k < 3; k++ ) W.Bound( W.L[5], n.lo[k] + W.off[k] );
		for( int k = 0; k < 3; k++ ) W.Bound( W.L[5], n.hi[k] + W.off[k] );
		W.Count( W.L[5], firstFace[i] );
		W.Count( W.L[5], numFaces[i] );
	}

	static const int H[3][6] = { { -16, -16, -36, 16, 16, 36 }, { -32, -32, -32, 32, 32, 32 }, { -16, -16, -18, 16, 16, 18 } };
	int heads[4] = { root, 0, 0, 0 };
	for( int h = 0; h < 3; h++ )
	{
		stuTree_t Q;
		std::vector<stuBrush_t> grown;
		for( size_t i = 0; i < pieces.size(); i++ ) grown.push_back( pieces[i].Grown( H[h] + 3 ));
		const int r = Q.Build( cls, size, H[h], H[h] + 3, true, m.unit, grown );
		heads[h + 1] = r < 0 ? r : r + numClip;
		for( size_t i = 0; i < Q.nodes.size(); i++ )
		{
			Put<int32_t>( W.L[9], W.planes.Get( Q.nodes[i].p.Moved( W.off )));
			for( int s = 0; s < 2; s++ ) { int c = Q.nodes[i].ch[s]; W.Child( W.L[9], c < 0 ? c : c + numClip ); }
		}
		numClip += (int)Q.nodes.size();
	}

	// --- models ----------------------------------------------------------------------
	bytes_t &M = W.L[14];
	for( int k = 0; k < 3; k++ ) Put<float>( M, (float)W.off[k] );
	for( int k = 0; k < 3; k++ ) Put<float>( M, (float)( size[k] * m.unit + W.off[k] ));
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
			m.sz * m.unit - 40, (int)yaw, (int)pitch, (int)sun.sun[0], (int)sun.sun[1], (int)sun.sun[2] );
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
				int shift[2] = { 0, 0 };
				Studio_SpawnPlace( m, p[0], p[1], p[2], shift );
				text += "{\n";
				Studio_AddKey( text, "classname", t ? "info_player_deathmatch" : "info_player_start" );
				Studio_AddKey( text, "origin", Studio_Vec( p[0] * m.unit + m.unit / 2 + shift[0] + W.off[0], p[1] * m.unit + m.unit / 2 + shift[1] + W.off[1], p[2] * m.unit + 38 + W.off[2] ));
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
		const float k = (float)STU_TEX / m.unit;
		r[a == 0 ? 1 : 0] = k;
		r[4 + ( a == 2 ? 1 : 2 )] = -k;
		for( int i = 0; i < 8; i++ ) Put<float>( W.L[6], r[i] );
		Put<int32_t>( W.L[6], t );
		Put<int32_t>( W.L[6], ( t == TEX_SKY || t == STUT_WATER ) ? 1 : 0 );
	}

	// --- the rest ------------------------------------------------------------------------------
	for( size_t i = 0; i < W.verts.size(); i++ ) for( int k = 0; k < 3; k++ ) Put<float>( W.L[3], (float)( (double)W.verts[i][k] / STU_FIX + W.off[k] ));
	std::vector<int> marks;
	for( int i = 0; i < numLeafs; i++ )
	{
		const stuTree_t::leaf_t *l = i >= 1 && i <= visLeafs ? &T.leafs[leafOrder[i - 1]] : NULL;
		Put<int32_t>( W.L[10], i == 0 ? -2 : ( l && l->cls == CLS_WATER ? -3 : -1 ));
		Put<int32_t>( W.L[10], -1 ); // no visibility data
		for( int s = 0; s < 2; s++ ) for( int k = 0; k < 3; k++ )
			W.Bound( W.L[10], l ? ( s ? l->hi[k] : l->lo[k] ) + W.off[k] : 0 );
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
		const stuPlane_t &p = W.planes.list[i];
		const float l = p.Axis() < 3 ? 1.0f : p.Len();
		for( int a = 0; a < 3; a++ ) Put<float>( W.L[1], p.n[a] / l );
		Put<float>( W.L[1], p.d / l );
		// type of a slanted plane: 3 + its strongest axis
		Put<int32_t>( W.L[1], p.Axis() < 3 ? p.Axis() : ( abs( p.n[2] ) > abs( p.n[0] ) + abs( p.n[1] ) ? 5 : ( p.n[0] ? 3 : 4 )));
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
	m.unit = STU_LARGE;
	m.cells.assign( x * y * z, STU_AIR );
	return Studio_WriteBSP( m, bsp, skyName, true, false, tmp );
}

// ---------------------------------------------------------------------------
// walking points for YaPB (addons/yapb/data/graph/studio/<id>.graph)
// ---------------------------------------------------------------------------
// YaPB can look for points by itself, but it checks the way between two points with a thin line and
// takes a step of 45 units for flat ground: on maps made of blocks the bots run into corners and
// crates. Here every connection is walked with the real size of a player first.
#define WALK_STEP  18.0f  // highest step without a jump
#define WALK_BODY  16.0f  // half of the width of a player
#define WALK_ROOM  22.0f  // wanted half width between two points
#define WALK_JUMP  41.0f  // highest jump (one block)
#define WALK_FALL  170.0f // deepest fall that does not hurt
#define WALK_LINKS 8      // of YaPB
#define WALK_MAX   3000   // points, YaPB: 4096

enum { YBF_CROUCH = 1 << 2, YBF_CROSSING = 1 << 3, YBF_GOAL = 1 << 4, YBF_LADDER = 1 << 5, YBF_CAMP = 1 << 7 };

class CStudioWalk
{
public:
	struct link_t { int to; bool jump; float vel[2]; };
	struct node_t { float p[3]; int cell, flags; float radius, yaw[2]; std::vector<link_t> links; }; // p: feet
	std::vector<node_t> nodes;

	explicit CStudioWalk( const CStudioMap &map ) : m( map ), q( map.unit / 4 ), nx( map.sx * 4 ), ny( map.sy * 4 ) {}
	bool Make( void );

private:
	struct gap_t { float lo, hi; };                          // free space over a small column
	struct cell_t { int x, y; float px, py, z; bool low; int room, comp, near; int side[4]; }; // side: cell a player can walk to
	const CStudioMap &m;
	const int q, nx, ny;
	std::vector<int> first;       // small columns, a quarter of a block wide
	std::vector<gap_t> gaps;
	std::vector<cell_t> cells;    // places to stand: feet in the middle of a block column
	std::vector<std::vector<int> > column;
	std::vector<std::vector<int> > grid; // nodes, by column

	void Columns( void );
	bool Stand( float x, float y, float half, float z, float &floor, float &ceil ) const;
	bool Walk( const float a[3], const float b[3], float half, bool low ) const;
	bool Both( const float a[3], const float b[3], float half, bool low ) const { return Walk( a, b, half, low ) && Walk( b, a, half, low ); }
	void Cells( void );
	int CellAt( int x, int y, float z, float range ) const;
	void Center( const cell_t &c, float p[3] ) const { p[0] = c.px; p[1] = c.py; p[2] = c.z; }
	int AddNode( int cell, int flags );
	bool Linked( int a, int b ) const { for( size_t i = 0; i < nodes[a].links.size(); i++ ) if( nodes[a].links[i].to == b ) return true; return false; }
	void Link( int a, int b, bool jump = false );
	bool TryLink( int a, int b, float range );
	void LinkNear( int a, float range );
	void Near( const float p[3], float range, std::vector<int> &out ) const;
	int Hops( int a, int b, int most ) const;
	void Thin( void );
	float Dist( const float a[3], const float b[3] ) const { return sqrtf(( a[0] - b[0] ) * ( a[0] - b[0] ) + ( a[1] - b[1] ) * ( a[1] - b[1] )); }
};

void CStudioWalk::Columns( void )
{
	first.assign( nx * ny + 1, 0 );
	const float top = (float)( m.sz * m.unit );
	for( int y = 0; y < ny; y++ ) for( int x = 0; x < nx; x++ )
	{
		first[y * nx + x] = (int)gaps.size();
		float floor = 0;
		bool open = false;
		for( int z = 0; z < m.sz; z++ )
		{
			const int b = m.Get( x / 4, y / 4, z );
			float h = Studio_IsSolid( b ) ? 1.0f : 0.0f; // filled from below up to here
			if( Studio_IsShape( b )) h = Studio_ShapeTop( b, ( x & 3 ) * 0.25f, ( y & 3 ) * 0.25f, ( x & 3 ) * 0.25f + 0.25f, ( y & 3 ) * 0.25f + 0.25f );
			if( h > 0 && open ) { const gap_t g = { floor, (float)( z * m.unit ) }; gaps.push_back( g ); open = false; }
			if( h > 0 ) floor = ( z + h ) * m.unit;
			if( h < 1 ) open = true;
		}
		if( open ) { const gap_t g = { floor, top }; gaps.push_back( g ); }
	}
	first[nx * ny] = (int)gaps.size();
}

// box of a player at x, y with the feet at z: where it comes to stand
bool CStudioWalk::Stand( float x, float y, float half, float z, float &floor, float &ceil ) const
{
	const int x0 = (int)floorf(( x - half + 0.5f ) / q ), x1 = (int)floorf(( x + half - 0.5f ) / q );
	const int y0 = (int)floorf(( y - half + 0.5f ) / q ), y1 = (int)floorf(( y + half - 0.5f ) / q );
	if( x0 < 0 || y0 < 0 || x1 >= nx || y1 >= ny ) return false;
	floor = -1; ceil = 1e6f;
	for( int j = y0; j <= y1; j++ ) for( int i = x0; i <= x1; i++ )
	{
		int k = first[j * nx + i];
		const int e = first[j * nx + i + 1];
		while( k < e && gaps[k].hi <= z + WALK_STEP ) k++;
		if( k == e || gaps[k].lo > z + WALK_STEP ) return false;
		floor = std::max( floor, gaps[k].lo ); ceil = std::min( ceil, gaps[k].hi );
	}
	return true;
}

bool CStudioWalk::Walk( const float a[3], const float b[3], float half, bool low ) const
{
	const float need = low ? 37.0f : 72.0f;
	const int steps = std::max( 1, (int)ceilf( Dist( a, b ) / 4 ));
	float z = a[2], f, c;
	for( int i = 0; i <= steps; i++ )
	{
		const float t = (float)i / steps;
		if( !Stand( a[0] + ( b[0] - a[0] ) * t, a[1] + ( b[1] - a[1] ) * t, half, z, f, c )) return false;
		if( f < z - WALK_STEP || c - f < need ) return false; // edge, low ceiling
		z = f;
	}
	return fabsf( z - b[2] ) <= WALK_STEP;
}

int CStudioWalk::CellAt( int x, int y, float z, float range ) const
{
	if( x < 0 || y < 0 || x >= m.sx || y >= m.sy ) return -1;
	int best = -1;
	const std::vector<int> &c = column[y * m.sx + x];
	for( size_t i = 0; i < c.size(); i++ )
	{
		const float d = fabsf( cells[c[i]].z - z );
		if( d <= range ) { best = c[i]; range = d; }
	}
	return best;
}

static const int s_walkSide[4][2] = { { 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 } };

void CStudioWalk::Cells( void )
{
	column.resize( m.sx * m.sy ); grid.resize( m.sx * m.sy );
	for( int y = 0; y < m.sy; y++ ) for( int x = 0; x < m.sx; x++ )
	{
		const float cx = ( x + 0.5f ) * m.unit, cy = ( y + 0.5f ) * m.unit;
		float last = -100;
		for( int z = 0; z < m.sz; z++ )
		{
			float f, c;
			if( !Stand( cx, cy, WALK_BODY, (float)( z * m.unit ) - WALK_STEP + 1, f, c ) && !Stand( cx, cy, WALK_BODY, (float)( z * m.unit ), f, c )) continue;
			if( f <= last + 1 || f <= 0 || c - f < 37 ) continue;
			// a bit away from the walls; a gap exactly as wide as the player is closed for the engine
			static const float shift[3] = { 0, -6, 6 };
			cell_t n;
			bool ok = false;
			for( int i = 0; i < 9 && !ok; i++ )
			{
				float g, h;
				n.px = cx + shift[i % 3]; n.py = cy + shift[i / 3];
				ok = Stand( n.px, n.py, WALK_BODY + 1.5f, f, g, h ) && fabsf( g - f ) <= WALK_STEP && h - f >= 37;
			}
			if( !ok ) continue;
			last = f;
			n.x = x; n.y = y; n.z = f; n.low = c - f < 72; n.room = 0; n.comp = -1; n.near = -1;
			for( int k = 0; k < 4; k++ ) n.side[k] = -1;
			column[y * m.sx + x].push_back( (int)cells.size( ));
			cells.push_back( n );
		}
	}
	for( size_t i = 0; i < cells.size(); i++ ) for( int k = 0; k < 2; k++ )
	{
		cell_t &a = cells[i];
		const int j = CellAt( a.x + s_walkSide[k][0], a.y + s_walkSide[k][1], a.z, m.unit + 8.0f );
		float p[3], r[3];
		if( j < 0 ) continue;
		Center( a, p ); Center( cells[j], r );
		if( Both( p, r, WALK_BODY + 1.5f, a.low || cells[j].low )) { a.side[k] = j; cells[j].side[k + 2] = (int)i; }
	}
	// places that belong together
	int comps = 0;
	std::vector<int> queue;
	for( size_t i = 0; i < cells.size(); i++ )
	{
		if( cells[i].comp >= 0 ) continue;
		queue.assign( 1, (int)i ); cells[i].comp = comps;
		for( size_t h = 0; h < queue.size(); h++ ) for( int k = 0; k < 4; k++ )
		{
			const int n = cells[queue[h]].side[k];
			if( n >= 0 && cells[n].comp < 0 ) { cells[n].comp = comps; queue.push_back( n ); }
		}
		comps++;
	}
	// distance to the next wall or edge
	queue.clear();
	for( size_t i = 0; i < cells.size(); i++ )
	{
		bool edge = false;
		for( int k = 0; k < 4; k++ )
		{
			const int n = cells[i].side[k];
			if( n < 0 || cells[n].side[( k + 1 ) & 3] < 0 ) edge = true;
		}
		cells[i].room = edge ? 0 : -1;
		if( edge ) queue.push_back( (int)i );
	}
	for( size_t h = 0; h < queue.size(); h++ ) for( int k = 0; k < 4; k++ )
	{
		const int n = cells[queue[h]].side[k];
		if( n >= 0 && cells[n].room < 0 ) { cells[n].room = cells[queue[h]].room + 1; queue.push_back( n ); }
	}
}

int CStudioWalk::AddNode( int cell, int flags )
{
	node_t n;
	const cell_t &c = cells[cell];
	Center( c, n.p );
	n.cell = cell; n.flags = flags | ( c.low ? YBF_CROUCH : 0 ); n.radius = 0; n.yaw[0] = n.yaw[1] = 0;
	nodes.push_back( n );
	grid[c.y * m.sx + c.x].push_back( (int)nodes.size() - 1 );
	return (int)nodes.size() - 1;
}

void CStudioWalk::Link( int a, int b, bool jump )
{
	if( a == b || Linked( a, b )) return;
	link_t l;
	l.to = b; l.jump = jump; l.vel[0] = l.vel[1] = 0;
	if( jump )
	{
		// in the air above one block from 0.15 s to 0.52 s
		const float speed = std::min( 230.0f, Dist( nodes[a].p, nodes[b].p ) / 0.37f ), d = std::max( 1.0f, Dist( nodes[a].p, nodes[b].p ));
		for( int k = 0; k < 2; k++ ) l.vel[k] = ( nodes[b].p[k] - nodes[a].p[k] ) / d * speed;
	}
	nodes[a].links.push_back( l );
}

void CStudioWalk::Near( const float p[3], float range, std::vector<int> &out ) const
{
	out.clear();
	const int r = (int)( range / m.unit ) + 1, cx = (int)( p[0] / m.unit ), cy = (int)( p[1] / m.unit );
	for( int y = std::max( 0, cy - r ); y <= std::min( m.sy - 1, cy + r ); y++ ) for( int x = std::max( 0, cx - r ); x <= std::min( m.sx - 1, cx + r ); x++ )
	{
		const std::vector<int> &g = grid[y * m.sx + x];
		for( size_t i = 0; i < g.size(); i++ )
			if( Dist( p, nodes[g[i]].p ) <= range ) out.push_back( g[i] );
	}
}

bool CStudioWalk::TryLink( int a, int b, float range )
{
	if( a == b || Linked( a, b )) return a != b;
	const node_t &A = nodes[a], &B = nodes[b];
	if( cells[A.cell].comp != cells[B.cell].comp ) return false;
	const bool low = (( A.flags | B.flags ) & YBF_CROUCH ) != 0;
	const float d = Dist( A.p, B.p );
	if( d > range || !( Both( A.p, B.p, WALK_ROOM, low ) || ( d <= 130 && Both( A.p, B.p, WALK_BODY + 1.5f, low )))) return false;
	Link( a, b ); Link( b, a );
	return true;
}

void CStudioWalk::LinkNear( int a, float range )
{
	std::vector<int> near;
	Near( nodes[a].p, range, near );
	for( size_t i = 0; i < near.size(); i++ ) TryLink( a, near[i], range );
}

// number of connections from a to b, most + 1 = more
int CStudioWalk::Hops( int a, int b, int most ) const
{
	std::vector<int> at( 1, a ), next, seen( 1, a );
	for( int h = 0; h <= most; h++ )
	{
		next.clear();
		for( size_t i = 0; i < at.size(); i++ )
		{
			if( at[i] == b ) return h;
			for( size_t k = 0; k < nodes[at[i]].links.size(); k++ )
			{
				const int t = nodes[at[i]].links[k].to;
				if( std::find( seen.begin(), seen.end(), t ) == seen.end( )) { seen.push_back( t ); next.push_back( t ); }
			}
		}
		at.swap( next );
	}
	return most + 1;
}

// connections that are as good as two shorter ones, then the longest of too many
void CStudioWalk::Thin( void )
{
	for( int pass = 0; pass < 2; pass++ ) for( size_t a = 0; a < nodes.size(); a++ )
	{
		for( ;; )
		{
			std::vector<link_t> &l = nodes[a].links;
			if( pass && l.size() <= WALK_LINKS ) break;
			int worst = -1;
			float worstCost = pass ? 1e9f : 1.06f;
			for( size_t i = 0; i < l.size(); i++ )
			{
				const int b = l[i].to;
				if( l[i].jump || !Linked( b, (int)a ) || (( nodes[a].flags | nodes[b].flags ) & YBF_LADDER )) continue;
				const float d = Dist( nodes[a].p, nodes[b].p );
				for( size_t k = 0; k < l.size(); k++ )
				{
					const int c = l[k].to;
					if( c == b || l[k].jump || !Linked( c, b ) || !Linked( b, c ) || !Linked( c, (int)a )) continue;
					const float cost = ( Dist( nodes[a].p, nodes[c].p ) + Dist( nodes[c].p, nodes[b].p )) / std::max( 1.0f, d );
					if( cost < worstCost ) { worstCost = cost; worst = (int)i; }
				}
			}
			if( worst < 0 ) break;
			const int b = l[worst].to;
			l.erase( l.begin() + worst );
			std::vector<link_t> &o = nodes[b].links;
			for( size_t i = 0; i < o.size(); i++ ) if( o[i].to == (int)a ) { o.erase( o.begin() + i ); break; }
		}
		if( pass && nodes[a].links.size() > WALK_LINKS ) nodes[a].links.resize( WALK_LINKS );
	}
}

bool CStudioWalk::Make( void )
{
	Columns();
	Cells();
	if( cells.empty( )) return false;

	int comps = 0;
	for( size_t i = 0; i < cells.size(); i++ ) comps = std::max( comps, cells[i].comp + 1 );
	std::vector<int> size( comps, 0 );
	std::vector<uint8_t> want( comps, 0 ), used( comps, 0 );
	for( size_t i = 0; i < cells.size(); i++ ) size[cells[i].comp]++;

	// ---- start, bomb places, ladders ----
	std::vector<int> goals;
	struct ladder_t { int foot, top, exit; };
	std::vector<ladder_t> ladders;
	std::vector<int> open;
	for( int z = 0; z < m.sz; z++ ) for( int y = 0; y < m.sy; y++ ) for( int x = 0; x < m.sx; x++ )
	{
		const int b = m.Get( x, y, z );
		if( !Studio_IsDevice( b )) continue;
		const int c = CellAt( x, y, (float)( z * m.unit ), m.unit * 0.75f );
		if( b == STU_DEV_LADDER )
		{
			if( c < 0 || m.Get( x, y, z - 1 ) == STU_DEV_LADDER ) continue;
			ladder_t l;
			l.foot = c; l.top = z; l.exit = -1;
			while( m.Get( x, y, l.top ) == STU_DEV_LADDER ) l.top++;
			for( int k = 0; k < 4; k++ )
			{
				const int e = CellAt( x + s_walkSide[k][0], y + s_walkSide[k][1], (float)( l.top * m.unit ), m.unit + 1.0f );
				if( e >= 0 && cells[e].comp != cells[c].comp && ( l.exit < 0 || size[cells[e].comp] > size[cells[l.exit].comp] )) l.exit = e;
			}
			if( l.exit >= 0 ) ladders.push_back( l );
			continue;
		}
		if( c < 0 ) continue;
		if( b == STU_DEV_BOMBA || b == STU_DEV_BOMBB ) goals.push_back( c );
		want[cells[c].comp] = 1;
		if( b == STU_DEV_CT || b == STU_DEV_T ) open.push_back( cells[c].comp );
	}
	if( open.empty( )) // no start placed: the largest place
		open.push_back( (int)( std::max_element( size.begin(), size.end( )) - size.begin( )));

	// ---- steps of one block and falls between places that are not joined by walking ----
	struct hop_t { int from, to; bool jump; };
	std::vector<hop_t> hops;
	for( size_t i = 0; i < cells.size(); i++ ) for( int k = 0; k < 4; k++ )
	{
		const cell_t &a = cells[i];
		const int x = a.x + s_walkSide[k][0], y = a.y + s_walkSide[k][1];
		if( a.low || x < 0 || y < 0 || x >= m.sx || y >= m.sy ) continue;
		const std::vector<int> &col = column[y * m.sx + x];
		for( size_t n = 0; n < col.size(); n++ )
		{
			const cell_t &b = cells[col[n]];
			const float h = a.z - b.z; // a is the upper one
			if( b.comp == a.comp || b.low || h <= 0 || h > WALK_FALL ) continue;
			float p[3], r[3], f, c;
			Center( a, p ); Center( b, r );
			if( !Stand( r[0], r[1], WALK_BODY, a.z, f, c ) || f != b.z || c < a.z + 72 ) continue; // the way down is free
			hop_t s;
			s.from = (int)i; s.to = col[n]; s.jump = false;
			hops.push_back( s );
			if( h <= WALK_JUMP ) { s.from = col[n]; s.to = (int)i; s.jump = true; hops.push_back( s ); }
		}
	}
	// places that can be reached from a start and left again
	std::vector<uint8_t> out( comps, 0 ), back( comps, 0 );
	for( size_t i = 0; i < open.size(); i++ ) out[open[i]] = back[open[i]] = 1;
	for( bool more = true; more; )
	{
		more = false;
		for( size_t i = 0; i < hops.size(); i++ )
		{
			const int a = cells[hops[i].from].comp, b = cells[hops[i].to].comp;
			if( out[a] && !out[b] ) out[b] = 1, more = true;
			if( back[b] && !back[a] ) back[a] = 1, more = true;
		}
		for( size_t i = 0; i < ladders.size(); i++ )
		{
			const int a = cells[ladders[i].foot].comp, b = cells[ladders[i].exit].comp;
			if( out[a] != out[b] ) out[a] = out[b] = 1, more = true;
			if( back[a] != back[b] ) back[a] = back[b] = 1, more = true;
		}
	}
	// the top of a crate is no place to go to, but steps of small places can lead to a large one
	for( int c = 0; c < comps; c++ ) used[c] = out[c] && back[c] && ( size[c] >= 40 || want[c] );
	for( size_t i = 0; i < ladders.size(); i++ )
	{
		const int a = cells[ladders[i].foot].comp, b = cells[ladders[i].exit].comp;
		if( out[a] && back[a] ) used[a] = used[b] = 1;
	}
	// shortest chains of steps from every start to these places and back
	std::sort( open.begin(), open.end( ));
	open.erase( std::unique( open.begin(), open.end( )), open.end( ));
	const std::vector<uint8_t> large( used );
	for( size_t o = 0; o < open.size(); o++ ) for( int way = 0; way < 2; way++ )
	{
		std::vector<int> from( comps, -1 ), queue( 1, open[o] );
		std::vector<uint8_t> tied( comps, 0 );
		tied[open[o]] = 1;
		for( size_t h = 0; h < queue.size(); h++ )
		{
			for( size_t i = 0; i < hops.size() + ladders.size() * 2; i++ )
			{
				int a, b;
				if( i < hops.size( )) { a = cells[hops[i].from].comp; b = cells[hops[i].to].comp; }
				else
				{
					const ladder_t &l = ladders[( i - hops.size( )) / 2];
					a = cells[l.foot].comp; b = cells[l.exit].comp;
					if(( i - hops.size( )) & 1 ) std::swap( a, b );
				}
				if( way ) std::swap( a, b );
				if( a == queue[h] && !tied[b] && out[b] && back[b] ) { tied[b] = 1; from[b] = a; queue.push_back( b ); }
			}
		}
		for( int c = 0; c < comps; c++ ) if( large[c] )
			for( int a = from[c]; a >= 0; a = from[a] ) used[a] = 1;
	}

	// ---- points ----
	for( size_t i = 0; i < goals.size(); i++ ) if( used[cells[goals[i]].comp] ) AddNode( goals[i], YBF_GOAL );
	std::vector<std::pair<int, int> > order;
	for( size_t i = 0; i < cells.size(); i++ )
		if( used[cells[i].comp] ) order.push_back( std::make_pair( -std::min( cells[i].room, 4 ), (int)i ));
	std::sort( order.begin(), order.end( ));
	std::vector<int> near;
	for( size_t i = 0; i < order.size() && nodes.size() < WALK_MAX; i++ )
	{
		const cell_t &c = cells[order[i].second];
		float p[3];
		Center( c, p );
		Near( p, c.room >= 2 ? 118.0f : 84.0f, near );
		bool covered = false;
		for( size_t k = 0; k < near.size() && !covered; k++ )
		{
			const node_t &n = nodes[near[k]];
			covered = cells[n.cell].comp == c.comp && Both( n.p, p, WALK_BODY, c.low || ( n.flags & YBF_CROUCH ));
		}
		if( !covered ) AddNode( order[i].second, 0 );
	}
	for( size_t i = 0; i < nodes.size(); i++ ) LinkNear( (int)i, 200 );

	// ---- the points must join the same places as walking does ----
	for( int pass = 0; pass < 12; pass++ )
	{
		std::vector<int> queue;
		for( size_t i = 0; i < cells.size(); i++ ) cells[i].near = -1;
		for( size_t i = 0; i < nodes.size(); i++ ) if( cells[nodes[i].cell].near < 0 ) { cells[nodes[i].cell].near = (int)i; queue.push_back( nodes[i].cell ); }
		for( size_t h = 0; h < queue.size(); h++ ) for( int k = 0; k < 4; k++ )
		{
			const int n = cells[queue[h]].side[k];
			if( n >= 0 && cells[n].near < 0 ) { cells[n].near = cells[queue[h]].near; queue.push_back( n ); }
		}
		std::vector<std::pair<int, int> > done;
		size_t added = 0;
		for( size_t h = 0; h < queue.size() && nodes.size() < WALK_MAX; h++ ) for( int k = 0; k < 4; k++ )
		{
			const int i = queue[h], n = cells[i].side[k];
			if( n < 0 || cells[n].near == cells[i].near ) continue;
			const std::pair<int, int> pair( std::min( cells[n].near, cells[i].near ), std::max( cells[n].near, cells[i].near ));
			if( std::find( done.begin(), done.end(), pair ) != done.end( )) continue;
			done.push_back( pair );
			if( Hops( pair.first, pair.second, 3 ) <= 3 ) continue;
			const int at = cells[n].room > cells[i].room ? n : i;
			const int place = nodes[cells[at].near].cell == at ? ( at == n ? i : n ) : at;
			if( nodes[cells[place].near].cell == place ) continue;
			LinkNear( AddNode( place, 0 ), 200 );
			added++;
		}
		if( !added ) break;
	}
	Thin();

	// ---- jumps, falls, ladders ----
	std::vector<std::pair<int, int> > joined;
	for( size_t i = 0; i < hops.size() && nodes.size() < WALK_MAX; i++ )
	{
		const cell_t &a = cells[hops[i].from], &b = cells[hops[i].to];
		if( !used[a.comp] || !used[b.comp] ) continue;
		// one for each pair of places every 5 blocks
		bool have = false;
		float pa[3], pb[3];
		Center( a, pa ); Center( b, pb );
		for( size_t k = 0; k < joined.size() && !have; k++ )
		{
			const node_t &x = nodes[joined[k].first], &y = nodes[joined[k].second];
			have = cells[x.cell].comp == a.comp && cells[y.cell].comp == b.comp && Dist( x.p, pa ) < 5 * m.unit;
		}
		if( have ) continue;
		int from = hops[i].from, to = hops[i].to;
		if( hops[i].jump ) // a short run up
		{
			for( int k = 0; k < 4; k++ ) if( s_walkSide[k][0] == a.x - b.x && s_walkSide[k][1] == a.y - b.y && a.side[k] >= 0 ) { from = a.side[k]; break; }
		}
		int n[2];
		for( int k = 0; k < 2; k++ )
		{
			const int cell = k ? to : from;
			n[k] = -1;
			const std::vector<int> &g = grid[cells[cell].y * m.sx + cells[cell].x];
			for( size_t j = 0; j < g.size(); j++ ) if( nodes[g[j]].cell == cell ) n[k] = g[j];
			if( n[k] < 0 ) { n[k] = AddNode( cell, 0 ); LinkNear( n[k], 130 ); }
		}
		if( nodes[n[0]].links.size() >= WALK_LINKS ) nodes[n[0]].links.pop_back();
		Link( n[0], n[1], hops[i].jump );
		joined.push_back( std::make_pair( n[0], n[1] ));
	}
	for( size_t i = 0; i < ladders.size() && nodes.size() + 4 < WALK_MAX; i++ )
	{
		if( !used[cells[ladders[i].foot].comp] || !used[cells[ladders[i].exit].comp] ) continue;
		const int exit = AddNode( ladders[i].exit, 0 ), foot = AddNode( ladders[i].foot, YBF_LADDER );
		// close to the wall with the ladder, the same choice as in the compiler: only there a player touches it
		const cell_t &c = cells[ladders[i].foot];
		const int z0 = (int)( c.z / m.unit + 0.5f );
		static const int d[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
		int best = 0, score = -1;
		for( int k = 0; k < 4; k++ )
		{
			int n = 0;
			for( int z = z0; z < ladders[i].top; z++ ) n += m.Solid( c.x + d[k][0], c.y + d[k][1], z );
			if( n > score ) { score = n; best = k; }
		}
		float at[2] = { ( c.x + 0.5f ) * m.unit, ( c.y + 0.5f ) * m.unit };
		at[best / 2] += ( m.unit / 2 - 17.0f ) * ( best & 1 ? -1 : 1 );
		for( int k = 0; k < 2; k++ ) nodes[foot].p[k] = at[k];
		LinkNear( exit, 130 );
		std::vector<int> close;
		Near( nodes[foot].p, 130, close );
		for( size_t k = 0; k < close.size(); k++ )
		{
			const node_t &n = nodes[close[k]];
			float p[3];
			Center( c, p );
			if( close[k] == foot || cells[n.cell].comp != c.comp || ( n.flags & YBF_LADDER ) || !Both( n.p, p, WALK_BODY + 1.5f, ( n.flags & YBF_CROUCH ) || c.low )) continue;
			Link( foot, close[k] ); Link( close[k], foot );
		}
		int last = foot;
		const float top = ladders[i].top * (float)m.unit - 18;
		for( float z = nodes[foot].p[2]; z < top; )
		{
			z = top - z > 200 ? z + 160 : top;
			const int n = AddNode( ladders[i].foot, YBF_LADDER );
			nodes[n].p[0] = at[0]; nodes[n].p[1] = at[1]; nodes[n].p[2] = z;
			Link( last, n ); Link( n, last );
			last = n;
		}
		Link( last, exit ); Link( exit, last );
	}
	Thin();
	for( int pass = 0; pass < 3; pass++ ) // dead ends along a wall: nothing to do there
	{
		std::vector<int> in( nodes.size(), 0 );
		for( size_t i = 0; i < nodes.size(); i++ ) for( size_t k = 0; k < nodes[i].links.size(); k++ ) in[nodes[i].links[k].to]++;
		for( size_t i = 0; i < nodes.size(); i++ )
		{
			if( nodes[i].flags || nodes[i].links.size() != 1 || in[i] != 1 || cells[nodes[i].cell].room > 0 ) continue;
			std::vector<link_t> &o = nodes[nodes[i].links[0].to].links;
			for( size_t k = 0; k < o.size(); k++ ) if( o[k].to == (int)i ) { o.erase( o.begin() + k ); nodes[i].links.clear(); break; }
		}
	}

	// ---- only points that belong to the start ----
	{
		std::vector<int> num( nodes.size(), -1 );
		for( size_t o = 0; o < open.size(); o++ )
		{
			std::vector<uint8_t> go( nodes.size(), 0 ), home( nodes.size(), 0 ); // reached from the start, start reached from here
			for( size_t i = 0; i < nodes.size(); i++ )
				if( cells[nodes[i].cell].comp == open[o] && !nodes[i].links.empty( )) { go[i] = home[i] = 1; break; }
			for( bool more = true; more; )
			{
				more = false;
				for( size_t i = 0; i < nodes.size(); i++ ) for( size_t k = 0; k < nodes[i].links.size(); k++ )
				{
					const int t = nodes[i].links[k].to;
					if( go[i] && !go[t] ) go[t] = 1, more = true;
					if( home[t] && !home[i] ) home[i] = 1, more = true;
				}
			}
			for( size_t i = 0; i < nodes.size(); i++ ) if( go[i] && home[i] ) num[i] = 0;
		}
		std::vector<node_t> keep;
		for( size_t i = 0; i < nodes.size(); i++ ) { if( num[i] == 0 ) { num[i] = (int)keep.size(); keep.push_back( nodes[i] ); } else num[i] = -1; }
		for( size_t i = 0; i < keep.size(); i++ ) for( size_t k = 0; k < keep[i].links.size(); )
		{
			const int t = num[keep[i].links[k].to];
			if( t < 0 ) keep[i].links.erase( keep[i].links.begin() + k );
			else keep[i].links[k++].to = t;
		}
		nodes.swap( keep );
	}

	// ---- free space around a point: the bots do not all walk the same line ----
	for( size_t i = 0; i < nodes.size(); i++ )
	{
		node_t &n = nodes[i];
		for( size_t k = 0; k < goals.size(); k++ ) // the bomb zone is 3 x 3 blocks
			if( abs( cells[goals[k]].x - cells[n.cell].x ) <= 1 && abs( cells[goals[k]].y - cells[n.cell].y ) <= 1 && fabsf( cells[goals[k]].z - n.p[2] ) < m.unit ) n.flags |= YBF_GOAL;
		bool plain = !( n.flags & ( YBF_GOAL | YBF_LADDER | YBF_CROUCH ));
		for( size_t k = 0; k < n.links.size(); k++ ) if( n.links[k].jump || ( nodes[n.links[k].to].flags & YBF_LADDER )) plain = false;
		for( float r = 16; plain && r <= 48; r += 16 )
		{
			for( int d = 0; d < 16 && plain; d++ )
			{
				const float e[3] = { n.p[0] + cosf( d * 0.3926991f ) * ( r + 8 ), n.p[1] + sinf( d * 0.3926991f ) * ( r + 8 ), n.p[2] };
				float f, c;
				plain = Stand( e[0], e[1], WALK_BODY, n.p[2], f, c ) && fabsf( f - n.p[2] ) < 12 && Walk( n.p, e, WALK_BODY, false );
			}
			if( plain ) n.radius = r;
		}
	}
	return nodes.size() >= 8;
}

bool CStudioMap::BotGraph( bytes_t &out ) const
{
	CStudioWalk w( *this );
	if( !w.Make( )) return false;
	int off[3];
	OriginOffset( off );

	bytes_t raw;
	for( size_t i = 0; i < w.nodes.size(); i++ )
	{
		const CStudioWalk::node_t &n = w.nodes[i];
		const float up = ( n.flags & YBF_CROUCH ) ? 18.0f : 36.0f;
		Put<int32_t>( raw, (int)i ); Put<int32_t>( raw, n.flags );
		for( int k = 0; k < 3; k++ ) Put<float>( raw, n.p[k] + off[k] + ( k == 2 ? up : 0 ));
		for( int k = 0; k < 6; k++ ) Put<float>( raw, 0 ); // directions of a camp point
		Put<float>( raw, n.radius ); Put<float>( raw, -1 ); Put<float>( raw, 0 ); // light: measured by the bot
		for( size_t k = 0; k < WALK_LINKS; k++ )
		{
			const bool have = k < n.links.size();
			int dist = 0;
			if( have )
			{
				const float *a = n.p, *b = w.nodes[n.links[k].to].p;
				dist = (int)sqrtf(( a[0] - b[0] ) * ( a[0] - b[0] ) + ( a[1] - b[1] ) * ( a[1] - b[1] ) + ( a[2] - b[2] ) * ( a[2] - b[2] ));
			}
			Put<float>( raw, have ? n.links[k].vel[0] : 0 ); Put<float>( raw, have ? n.links[k].vel[1] : 0 ); Put<float>( raw, 0 );
			Put<int32_t>( raw, dist );
			Put<uint16_t>( raw, have && n.links[k].jump ? 1 : 0 );
			Put<int16_t>( raw, have ? n.links[k].to : -1 );
		}
		Put<int32_t>( raw, 0 );
	}

	// packed format of YaPB (ULZ): everything as one run that is not packed
	bytes_t pack;
	pack.push_back( 7 << 5 );
	unsigned run = (unsigned)raw.size() - 7;
	while( run >= 128 ) { run -= 128; pack.push_back( (uint8_t)( 128 + ( run & 127 ))); run >>= 7; }
	pack.push_back( (uint8_t)run );
	pack.insert( pack.end(), raw.begin(), raw.end( ));

	out.clear();
	const char magic[4] = { 'B', 'P', 'A', 'Y' };
	out.insert( out.end(), magic, magic + 4 );
	Put<int32_t>( out, 2 );               // version of the graph file
	Put<int32_t>( out, 8 | 64 );          // graph + author; not "analyzed": such bots jump on every slope
	Put<int32_t>( out, (int)w.nodes.size( ));
	Put<int32_t>( out, (int)pack.size( )); Put<int32_t>( out, (int)raw.size( ));
	out.insert( out.end(), pack.begin(), pack.end( ));
	char author[32];
	memset( author, 0, sizeof( author ));
	strcpy( author, "Map builder" );
	out.insert( out.end(), author, author + 32 );
	Put<int32_t>( out, 0 );               // size of the .bsp, 0 = not checked
	memset( author, 0, sizeof( author ));
	out.insert( out.end(), author, author + 32 );
	return true;
}
