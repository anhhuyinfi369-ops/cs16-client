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
// textures: 16x16 pixel art made in code, doubled to 32x32. Own pictures can take their place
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

static const char *const s_glyphQ[7] = { ".###.", "#...#", "....#", "...#.", "..#..", ".....", "..#.." };

struct stuTexture_t
{
	int w;
	int span; // blocks it goes over, each way
	bool own;
	bytes_t rgba;
};
static stuTexture_t s_tex[STUT_COUNT];
static bool s_texReady;

static void Studio_DrawPlant( int t, stuArt_t &a )
{
	for( int y = 0; y < ART; y++ ) for( int x = 0; x < ART; x++ ) a.Px( x, y, 60, 110, 46, 0 );
	if( t == STUT_ROSE || t == STUT_DAISY )
	{
		static const int at[3][2] = { { 4, 6 }, { 11, 4 }, { 8, 9 } };
		for( int i = 0; i < 3; i++ )
		{
			const int x = at[i][0], y = at[i][1];
			a.V( x, y + 1, 15, 66, 124, 52 );
			a.Px( x + 1, y + 4, 84, 146, 62 ); a.Px( x - 1, y + 5, 74, 134, 56 );
			for( int k = 0; k < 9; k++ )
			{
				const int dx = k % 3 - 1, dy = k / 3 - 1;
				if( t == STUT_ROSE ) a.Px( x + dx, y + dy, k == 4 ? 232 : 190 + dy * 14, 34 - dy * 6, 44 );
				else if(( dx + dy ) & 1 ) a.Px( x + dx, y + dy, 246, 244, 236 );
				else if( !dx && !dy ) a.Px( x, y, 240, 190, 50 );
			}
			if( t == STUT_DAISY ) { a.Px( x - 1, y - 1, 226, 224, 216 ); a.Px( x + 1, y + 1, 226, 224, 216 ); }
		}
	}
	else if( t == STUT_HIGHGRASS || t == STUT_HIGHSTEM )
	{
		// thin blades, some of them bent; the lower picture goes up to its border, so a high plant has no gap
		const bool top = t == STUT_HIGHGRASS;
		for( int i = 0; i < ( top ? 26 : 34 ); i++ )
		{
			float x = (float)(( i * 7 ) % 16 ), bend = ( a.Rnd( 21 ) - 10 ) * 0.022f;
			const int d = a.Rnd( 56 ) - 30, first = top || i < 22 ? 15 : 4 + a.Rnd( 12 ), last = top ? ( i * i * 5 + i * 3 ) % 13 : ( i < 22 ? 0 : first - 6 );
			for( int y = first; y >= last; y-- )
			{
				const int e = d + ( 8 - y ) * 2 - ( top ? 0 : 14 );
				a.Px( (int)x & 15, y, 84 + e, 136 + e, 48 + e / 2 );
				x += bend + 16;
				while( x >= 16 ) x -= 16;
				if( top ) bend *= 1.06f;
			}
			if( top && i % 9 == 4 ) a.Rect( (int)x, std::max( last - 1, 0 ), (int)x, last + 1, 176, 164, 98 ); // ears
		}
		// no hole in the outer columns: the filter would draw it as a dark line where two plants meet
		for( int y = top ? 7 : 0; y < ART; y++ ) for( int x = 0; x < ART; x += ART - 1 )
			if( !a.p[y][x][3] ) { const int e = ( 8 - y ) * 2 - ( top ? 10 : 24 ); a.Px( x, y, 84 + e, 136 + e, 48 + e / 2 ); }
	}
	else if( t == STUT_TALLGRASS || t == STUT_REED )
	{
		const bool reed = t == STUT_REED;
		for( int x = 1; x < 15; x += reed ? 2 : 1 )
		{
			const int top = reed ? 1 + a.Rnd( 5 ) : 2 + ( x * x * 5 + x * 3 ) % 9, d = a.Rnd( 40 ) - 20;
			a.V( x, top, 15, reed ? 118 + d : 78 + d, reed ? 146 + d : 142 + d, reed ? 70 : 52 );
			if( !reed ) { a.Px( x + ( a.Rnd( 2 ) ? 1 : -1 ), top, 98 + d, 160 + d, 62 ); }
			else if( a.Rnd( 2 )) a.Rect( x, top, x, top + 3, 104, 68, 38 );
			else a.Px( x + 1, top + 5 + a.Rnd( 4 ), 128 + d, 158 + d, 78 );
		}
	}
	else // bush
	{
		for( int y = 3; y < ART; y++ ) for( int x = 0; x < ART; x++ )
		{
			const float dx = ( x - 7.5f ) / 8.0f, dy = ( y - 10.0f ) / 7.0f;
			if( dx * dx + dy * dy > 0.98f || a.Rnd( 9 ) == 0 ) continue;
			const int d = a.Rnd( 44 ) - 22 - ( y > 11 ? 14 : 0 );
			a.Px( x, y, 66 + d, 120 + d, 50 + d );
		}
		for( int i = 0; i < 6; i++ ) a.Px( 3 + ( i * 5 ) % 11, 5 + ( i * 3 ) % 8, 196, 48, 48 );
	}
}

// 64 x 64, repeats without a seam: waves of several directions, bright where their tops meet
static void Studio_DrawWater( bytes_t &out )
{
	const int W = STU_WATERTEX;
	out.resize( W * W * 4 );
	static const int wave[7][2] = { { 1, 2 }, { 2, -1 }, { 3, 2 }, { -2, 3 }, { 4, -3 }, { 1, 5 }, { 5, 3 } };
	const float k = 6.2831853f / W;
	for( int y = 0; y < W; y++ ) for( int x = 0; x < W; x++ )
	{
		float v = 0, u = 0;
		const float bx = x + 3.0f * sinf( k * ( 2 * y + x )), by = y + 3.0f * cosf( k * ( 2 * x - y ));
		for( int i = 0; i < 7; i++ )
		{
			const float s = sinf( k * ( wave[i][0] * bx + wave[i][1] * by ) + i * 1.7f );
			v += ( 1.0f - fabsf( s )) / 7.0f;
			u += s / 7.0f;
		}
		const float line = std::max( 0.0f, v - 0.52f ) * 3.4f; // thin bright net, like light on the ground of a pool
		const float c[3] = { 34 + 18 * u + 116 * line, 84 + 26 * u + 116 * line, 104 + 28 * u + 104 * line };
		for( int i = 0; i < 3; i++ ) out[( y * W + x ) * 4 + i] = (uint8_t)Clamp( (int)c[i], 0, 255 );
		out[( y * W + x ) * 4 + 3] = 255;
	}
}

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
	case STUT_BOOKS:
		a.Noise( 168, 126, 76, 6 );
		for( int k = 0; k < 2; k++ )
		{
			a.Rect( 0, k * 8 + 1, 15, k * 8 + 6, 60, 42, 26 );
			for( int x = 1; x < 15; x++ )
			{
				static const uint8_t c[6][3] = { { 160, 52, 44 }, { 56, 96, 150 }, { 70, 128, 72 }, { 196, 160, 74 }, { 110, 70, 130 }, { 190, 186, 170 } };
				const int i = a.Rnd( 6 ), top = k * 8 + 1 + a.Rnd( 3 );
				if( a.Rnd( 9 ) == 0 ) continue;
				a.V( x, top, k * 8 + 6, c[i][0], c[i][1], c[i][2] );
				a.Px( x, top + 1, c[i][0] + 40, c[i][1] + 40, c[i][2] + 40 );
			}
		}
		break;
	case STUT_HAYTOP:
		a.Noise( 206, 170, 74, 14 );
		a.Frame( 2, 2, 13, 13, 178, 142, 54 ); a.Frame( 5, 5, 10, 10, 178, 142, 54 );
		break;
	case STUT_HAY:
		a.Noise( 200, 164, 70, 10 );
		for( int x = 0; x < ART; x++ ) { const int d = a.Rnd( 40 ) - 26; for( int y = a.Rnd( 5 ); y < ART; y++ ) if( a.Rnd( 4 )) a.Px( x, y, 200 + d, 164 + d, 70 + d / 2 ); }
		for( int k = 0; k < 2; k++ ) { a.H( 0, 15, 4 + k * 7, 130, 60, 40 ); a.H( 0, 15, 5 + k * 7, 100, 44, 30 ); }
		break;
	case STUT_MOSS:
		a.Noise( 124, 128, 124, 8 );
		for( int k = 0; k < 4; k++ ) { a.H( 0, 15, k * 4 + 3, 86, 90, 86 ); a.V(( k & 1 ) ? 5 : 11, k * 4, k * 4 + 3, 86, 90, 86 ); }
		for( int i = 0; i < 74; i++ )
		{
			const int x = a.Rnd( 16 ), y = ( a.Rnd( 4 ) * 4 + 3 + a.Rnd( 3 ) - 1 ) & 15, d = a.Rnd( 24 ) - 12;
			a.Px( x, y, 78 + d, 116 + d, 54 + d );
		}
		break;
	case STUT_TILE:
		a.Noise( 226, 232, 236, 3 );
		for( int y = 0; y < 8; y++ ) for( int x = 0; x < 8; x++ )
		{
			// a small star, the same in each quarter
			const int u = x > 3 ? x - 4 : 3 - x, v = y > 3 ? y - 4 : 3 - y;
			if( u + v == 3 || ( u == v && u < 2 ))
				for( int k = 0; k < 4; k++ ) a.Px( x + ( k & 1 ) * 8, y + ( k >> 1 ) * 8, 48, 96, 164 );
		}
		for( int k = 0; k < 2; k++ ) { a.H( 0, 15, k * 8, 188, 198, 206 ); a.V( k * 8, 0, 15, 188, 198, 206 ); }
		break;
	case STUT_CHECKER:
		a.Noise( 222, 218, 208, 5 );
		for( int y = 0; y < ART; y++ ) for( int x = 0; x < ART; x++ ) if((( x >> 3 ) ^ ( y >> 3 )) & 1 ) { const int d = a.Rnd( 9 ); a.Px( x, y, 40 + d, 42 + d, 48 + d ); }
		break;
	case STUT_MARBLE:
		a.Noise( 232, 230, 226, 4 );
		for( int k = 0; k < 3; k++ )
			for( int i = 0, y = k * 6 + 1; i < ART; i++ ) { a.Px( i, y & 15, 196, 194, 196 ); if( a.Rnd( 3 ) == 0 ) y += a.Rnd( 3 ) - ( i > 7 ); }
		a.H( 0, 15, 15, 206, 204, 202 ); a.V( 15, 0, 15, 206, 204, 202 );
		break;
	case STUT_CLOTHRED:
	case STUT_CLOTHBLUE:
	{
		const bool red = t == STUT_CLOTHRED;
		for( int y = 0; y < ART; y++ ) for( int x = 0; x < ART; x++ )
		{
			const int d = (( x + y ) & 1 ? 8 : -4 ) + a.Rnd( 7 );
			if( red ) a.Px( x, y, 158 + d, 36 + d / 2, 38 + d / 2 ); else a.Px( x, y, 40 + d / 2, 70 + d, 148 + d );
		}
		break;
	}
	case STUT_HAZARD:
		for( int y = 0; y < ART; y++ ) for( int x = 0; x < ART; x++ )
		{
			const int d = a.Rnd( 13 ) - 6;
			if((( x + y ) & 7 ) < 4 ) a.Px( x, y, 224 + d, 176 + d, 32 + d ); else a.Px( x, y, 40 + d, 40 + d, 42 + d );
		}
		break;
	case STUT_ROOF:
		a.Noise( 176, 84, 54, 8 );
		for( int k = 0; k < 4; k++ )
		{
			a.H( 0, 15, k * 4 + 3, 112, 48, 32 ); a.H( 0, 15, k * 4, 200, 106, 72 );
			for( int x = ( k & 1 ) * 2; x < 16; x += 4 ) a.V( x, k * 4 + 1, k * 4 + 3, 122, 54, 36 );
		}
		break;
	case STUT_SANDBAG:
		a.Noise( 178, 156, 112, 9 );
		for( int k = 0; k < 3; k++ )
		{
			const int y = k * 5, x0 = ( k & 1 ) * 4;
			a.H( 0, 15, y + 4, 104, 88, 58 ); a.H( 0, 15, y, 200, 180, 134 );
			for( int x = x0; x < 16; x += 8 ) { a.V( x, y, y + 4, 112, 94, 62 ); a.Px( x + 1, y, 150, 130, 92 ); a.Px( x + 3, y + 2, 146, 124, 84 ); }
		}
		a.H( 0, 15, 15, 104, 88, 58 );
		break;
	case STUT_AMMOTOP:
	case STUT_AMMO:
		a.Noise( 84, 98, 62, 6 );
		a.Frame( 0, 0, 15, 15, 50, 60, 36 );
		if( t == STUT_AMMOTOP ) { a.H( 1, 14, 5, 62, 74, 46 ); a.H( 1, 14, 10, 62, 74, 46 ); a.Rect( 6, 7, 9, 8, 40, 46, 32 ); break; }
		a.H( 1, 14, 4, 50, 60, 36 );
		a.Rect( 3, 3, 4, 5, 168, 160, 120 ); a.Rect( 11, 3, 12, 5, 168, 160, 120 );
		for( int x = 4; x < 12; x += 2 ) a.V( x, 8, 11, 196, 186, 130 ); // paint marks
		a.H( 4, 11, 13, 196, 186, 130 );
		break;
	case STUT_HEDGE:
		a.Noise( 52, 108, 46, 18 );
		for( int i = 0; i < 9; i++ )
		{
			const int x = ( i * 7 + 2 ) & 15, y = ( i * 5 + a.Rnd( 3 )) & 15;
			if( i % 3 ) { a.Px( x, y, 226, 110, 150 ); a.Px( ( x + 1 ) & 15, y, 240, 164, 188 ); }
			else { a.Px( x, y, 244, 236, 214 ); a.Px( x, ( y + 1 ) & 15, 236, 206, 90 ); }
		}
		break;
	case STUT_GLASS:
	case STUT_WINDOW:
		for( int y = 0; y < ART; y++ ) for( int x = 0; x < ART; x++ ) a.Px( x, y, 176, 210, 220 );
		for( int i = 0; i < 5; i++ ) { a.Px( 3 + i, 8 - i, 236, 248, 250 ); a.Px( 9 + i / 2, 12 - i / 2, 220, 238, 244 ); }
		a.Px( 4, 8, 236, 248, 250 ); a.Px( 5, 7, 236, 248, 250 );
		if( t == STUT_GLASS ) { a.Frame( 0, 0, 15, 15, 206, 230, 236 ); break; }
		a.Frame( 0, 0, 15, 15, 96, 72, 46 ); a.V( 8, 0, 15, 96, 72, 46 ); a.H( 0, 15, 8, 96, 72, 46 );
		break;
	case STUT_NEON:
		a.Noise( 214, 236, 250, 3 );
		a.Frame( 0, 0, 15, 15, 120, 150, 176 );
		a.Rect( 3, 3, 12, 12, 242, 252, 255 );
		a.H( 1, 14, 7, 168, 208, 236 ); a.H( 1, 14, 8, 168, 208, 236 );
		break;
	case STUT_IRON: a.Noise( 70, 74, 82, 5 ); for( int x = 0; x < 16; x += 4 ) a.V( x, 0, 15, 92, 98, 108 ); break;
	case STUT_BARRELTOP:
		a.Noise( 150, 108, 62, 8 );
		for( int x = 4; x < 13; x += 3 ) a.V( x, 2, 13, 104, 72, 40 );
		a.Frame( 2, 2, 13, 13, 74, 76, 82 );
		break;
	case STUT_BARREL:
		a.Noise( 142, 100, 56, 8 );
		for( int x = 2; x < 14; x += 3 ) a.V( x, 0, 15, 98, 66, 36 );
		for( int k = 0; k < 2; k++ ) { a.H( 0, 15, 2 + k * 10, 98, 100, 108 ); a.H( 0, 15, 3 + k * 10, 66, 68, 74 ); }
		break;
	case STUT_BOXTOP:
	case STUT_BOX:
		a.Noise( 190, 152, 100, 5 );
		if( t == STUT_BOX ) { a.Frame( 2, 4, 13, 15, 150, 116, 72 ); a.Rect( 7, 4, 8, 15, 214, 186, 138 ); a.Rect( 4, 11, 5, 13, 120, 90, 54 ); }
		else { a.Frame( 2, 2, 13, 13, 150, 116, 72 ); a.Rect( 7, 2, 8, 13, 214, 186, 138 ); }
		break;
	case STUT_LANTERN:
		a.Noise( 255, 226, 140, 6 );
		a.Frame( 4, 4, 11, 15, 58, 50, 44 ); a.V( 7, 4, 15, 90, 76, 60 );
		a.Rect( 5, 8, 6, 12, 255, 246, 206 ); a.Rect( 8, 8, 10, 12, 255, 246, 206 );
		break;
	case STUT_ROSE:
	case STUT_DAISY:
	case STUT_TALLGRASS:
	case STUT_BUSH:
	case STUT_REED:
	case STUT_HIGHGRASS:
	case STUT_HIGHSTEM:
		Studio_DrawPlant( t, a );
		break;
	case STUT_DOORWOOD: // one panel; a door shows one for each block
		a.Noise( 142, 96, 54, 6 );
		for( int y = 0; y < ART; y += 3 ) for( int x = 0; x < ART; x++ ) if( a.Rnd( 3 )) a.Px( x, y, 130, 86, 47 );
		a.Frame( 0, 0, 15, 15, 104, 68, 36 );
		a.Frame( 3, 3, 12, 12, 88, 56, 28 );
		a.H( 4, 12, 12, 176, 126, 76 ); a.V( 12, 4, 12, 176, 126, 76 );
		break;
	case STUT_DOORIRON:
		a.Noise( 112, 118, 124, 4 );
		for( int y = 0; y < ART; y += 4 ) { a.H( 0, 15, y, 148, 154, 160 ); a.H( 0, 15, y + 3, 70, 75, 80 ); }
		for( int y = 1; y < ART; y += 4 ) { a.Px( 1, y, 176, 180, 184 ); a.Px( 14, y, 176, 180, 184 ); }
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
	case STUT_DEV_RANDOM: a.Noise( 126, 62, 150, 3 ); a.Glyph( 6, 5, s_glyphQ, 255, 255, 255 ); break;
	}
	if( t >= STUT_DEV_CT )
		a.Frame( 0, 0, 15, 15, 235, 235, 235 );
}

static void Studio_BuiltIn( int t )
{
	stuTexture_t &q = s_tex[t];
	q.own = false; q.span = 1;
	if( t == STUT_WATER || t == STUT_FALL ) { q.w = STU_WATERTEX; Studio_DrawWater( q.rgba ); return; }
	if( Studio_DrawArt2( t, q.rgba, q.w )) return;
	stuArt_t a;
	memset( a.p, 0, sizeof( a.p ));
	a.seed = 7919u * ( t + 1 );
	Studio_DrawArt( t, a );
	q.w = STU_TEX;
	q.rgba.resize( STU_TEX * STU_TEX * 4 );
	for( int y = 0; y < STU_TEX; y++ ) for( int x = 0; x < STU_TEX; x++ )
		memcpy( &q.rgba[( y * STU_TEX + x ) * 4], a.p[y * ART / STU_TEX][x * ART / STU_TEX], 4 );
}

static const stuTexture_t &Studio_Tex( int tex )
{
	if( !s_texReady )
	{
		s_texReady = true;
		for( int t = 0; t < STUT_COUNT; t++ ) if( s_tex[t].rgba.empty( )) Studio_BuiltIn( t );
	}
	return s_tex[Clamp( tex, 0, STUT_COUNT - 1 )];
}

int Studio_TextureSpan( int tex ) { return Studio_Tex( tex ).span; }
const uint8_t *Studio_TextureRGBA( int tex ) { return &Studio_Tex( tex ).rgba[0]; }
int Studio_TextureSize( int tex ) { return Studio_Tex( tex ).w; }

// texel at u, v (0..1 = once over the block)
static inline const uint8_t *Studio_Texel( int tex, float u, float v )
{
	const stuTexture_t &t = s_tex[tex];
	if( t.span > 1 ) { u /= t.span; v /= t.span; }
	const int x = (int)(( u - floorf( u )) * t.w ), y = (int)(( v - floorf( v )) * t.w );
	return &t.rgba[( std::min( y, t.w - 1 ) * t.w + std::min( x, t.w - 1 )) * 4];
}

// pictures with holes: only fully open or fully closed
static bool Studio_HasHoles( int t ) { return t == STUT_LADDER || Studio_IsCutTexture( t ); }

static void Studio_Average( int tex, float c[3] )
{
	const stuTexture_t &t = Studio_Tex( tex );
	c[0] = c[1] = c[2] = 0;
	for( int i = 0; i < t.w * t.w; i++ ) for( int k = 0; k < 3; k++ ) c[k] += t.rgba[i * 4 + k] / (float)( t.w * t.w );
}

// the letter after "stu_" is the surface sound (PM_FindTextureType: C concrete, D dirt, M metal,
// W wood, T tile, S water, N snow)
static const char *const s_texName[STUT_ART] =
{
	"stu_D_grass", "stu_D_grass2", "stu_D_dirt", "stu_C_stone", "stu_C_brick", "stu_W_plank", "stu_W_crate", "stu_M_metal",
	"stu_C_sandst", "stu_D_sand", "stu_W_logtop", "stu_W_log", "stu_D_leaves", "stu_C_concr", "stu_T_lamp", "stu_C_gbrick",
	"!stu_S_water", "stu_N_snow", "stu_C_bomba", "stu_C_bombb", "{stu_W_ladder",
	"stu_W_books", "stu_D_haytop", "stu_D_hay", "stu_C_moss", "stu_T_tile", "stu_T_checker", "stu_T_marble", "stu_D_clothr", "stu_D_clothb",
	"stu_M_hazard", "stu_T_roof", "stu_D_sandbag", "stu_W_ammotop", "stu_W_ammo", "stu_D_hedge", "stu_T_glass", "stu_T_neon", "stu_T_window",
	"stu_M_iron", "stu_W_barrelt", "stu_W_barrel", "stu_W_boxtop", "stu_W_box", "stu_M_lantern",
	"{stu_D_rose", "{stu_D_daisy", "{stu_D_grass3", "{stu_D_bush", "{stu_D_reed",
	"{stu_D_highgr", "{stu_D_highgr2", "stu_W_door", "stu_M_door",
	"scroll_stu_S", // sides of water: the engine moves the picture (name: "scroll...")
};

// own pictures: gfx/studio/<name>.tga
static const char *const s_texFile[STUT_ART] =
{
	"grass_top", "grass_side", "dirt", "stone", "brick", "plank", "crate", "metal",
	"sandstone", "sand", "log_top", "log_side", "leaves", "concrete", "lamp", "gray_brick",
	"water", "snow", "bomb_a", "bomb_b", "ladder",
	"bookshelf", "hay_top", "hay_side", "mossy_stone", "tile", "checker", "marble", "cloth_red", "cloth_blue",
	"hazard", "roof", "sandbag", "ammo_top", "ammo_side", "hedge", "glass", "neon", "window",
	"iron", "barrel_top", "barrel_side", "box_top", "box_side", "lantern",
	"rose", "daisy", "tall_grass", "bush", "reed",
	"high_grass_top", "high_grass", "door_wood", "door_iron",
	NULL, // the water picture
};

const char *Studio_TextureFile( int t ) { return t < 0 || t > STUT_ARTEND ? NULL : ( t < STUT_ART ? s_texFile[t] : Studio_ArtName( t, true )); }
static const char *Studio_LevelName( int t ) { return t < 0 || t > STUT_ARTEND ? "" : ( t < STUT_ART ? s_texName[t] : Studio_ArtName( t, false )); }

uint32_t Studio_TextureHash( void )
{
	uint32_t h = 2166136261u;
	bool any = false;
	for( int t = 0; t < STUT_COUNT; t++ )
	{
		if( !s_tex[t].own ) continue;
		any = true;
		h = ( h ^ (uint32_t)t ) * 16777619u;
		if( s_tex[t].span > 1 ) h = ( h ^ (uint32_t)s_tex[t].span ) * 16777619u;
		for( size_t i = 0; i < s_tex[t].rgba.size(); i++ ) h = ( h ^ s_tex[t].rgba[i] ) * 16777619u;
	}
	return any ? ( h ? h : 1 ) : 0;
}

bool Studio_ReadTGA( const uint8_t *d, int len, bytes_t &rgba, int &w, int &h )
{
	if( !d || len < 18 ) return false;
	const int type = d[2] & 7, bpp = d[16], bytes = bpp / 8, pals = d[1] ? d[5] | d[6] << 8 : 0, palBytes = d[7] / 8;
	const bool rle = ( d[2] & 8 ) != 0;
	w = d[12] | d[13] << 8; h = d[14] | d[15] << 8;
	if( w < 1 || h < 1 || w > 8192 || h > 8192 ) return false;
	if( !(( type == 1 && bpp == 8 && pals && palBytes >= 3 && palBytes <= 4 ) || ( type == 2 && ( bpp == 24 || bpp == 32 )) || ( type == 3 && bpp == 8 ))) return false;
	const uint8_t *p = d + 18 + d[0], *end = d + len, *pal = p;
	if( d[1] ) p += pals * palBytes;
	if( p > end ) return false;
	const size_t num = (size_t)w * h;
	if( num / 128 > (size_t)( end - p )) return false; // cut file: do not reserve the memory
	rgba.resize( num * 4 );
	const bool up = !( d[17] & 32 ); // first line = bottom
	size_t i = 0;
	while( i < num )
	{
		size_t run = 1;
		bool same = false;
		if( rle )
		{
			if( p >= end ) return false;
			run = ( *p & 127 ) + 1;
			same = ( *p & 128 ) != 0;
			p++;
		}
		for( size_t k = 0; k < run && i < num; k++, i++ )
		{
			if( p + bytes > end ) return false;
			const size_t x = i % w, y = i / w;
			uint8_t *o = &rgba[(( up ? h - 1 - y : y ) * w + x ) * 4];
			if( type == 3 ) { o[0] = o[1] = o[2] = p[0]; o[3] = 255; }
			else
			{
				const uint8_t *c = p;
				if( type == 1 ) { if( p[0] >= pals ) return false; c = pal + p[0] * palBytes; }
				o[0] = c[2]; o[1] = c[1]; o[2] = c[0];
				o[3] = ( type == 1 ? palBytes : bytes ) == 4 ? c[3] : 255;
			}
			if( !same || k + 1 == run ) p += bytes;
		}
	}
	return true;
}

// smaller: average of the covered area; bigger: nearest point (pixel art stays sharp)
void Studio_ScaleImage( const uint8_t *src, int sw, int sh, uint8_t *dst, int dw, int dh )
{
	for( int y = 0; y < dh; y++ ) for( int x = 0; x < dw; x++ )
	{
		const int x0 = (int)( (int64_t)x * sw / dw ), x1 = std::max( x0 + 1, (int)( (int64_t)( x + 1 ) * sw / dw ));
		const int y0 = (int)( (int64_t)y * sh / dh ), y1 = std::max( y0 + 1, (int)( (int64_t)( y + 1 ) * sh / dh ));
		uint64_t c[3] = { 0, 0, 0 }, a = 0;
		for( int j = y0; j < y1; j++ ) for( int i = x0; i < x1; i++ )
		{
			const uint8_t *p = src + ( (size_t)j * sw + i ) * 4;
			for( int k = 0; k < 3; k++ ) c[k] += (uint64_t)p[k] * p[3];
			a += p[3];
		}
		uint8_t *o = dst + ( y * dw + x ) * 4;
		const uint8_t *p = src + ( (size_t)y0 * sw + x0 ) * 4;
		for( int k = 0; k < 3; k++ ) o[k] = a ? (uint8_t)( c[k] / a ) : p[k];
		o[3] = (uint8_t)( a / ( (uint64_t)( x1 - x0 ) * ( y1 - y0 )));
	}
}

// A picture can go over several blocks: "span=4" in the comment of the .tga (its ID field) = over 4 x 4 blocks.
// For walls and floors made from a big picture. 1 = once over every block
static int Studio_ReadSpan( const uint8_t *d, int len )
{
	if( !d || len < 18 + d[0] || d[0] < 6 || memcmp( d + 18, "span=", 5 )) return 1;
	int n = 0;
	for( int i = 5; i < d[0] && d[18 + i] >= '0' && d[18 + i] <= '9' && n < 100; i++ ) n = n * 10 + d[18 + i] - '0';
	return Clamp( n, 1, STU_MAXSPAN );
}

// side of the picture in the level: between two light samples (half a block) there must be a whole number of texels
static int Studio_SpanSize( int big, int span )
{
	int step = 16;
	while( step % ( 2 * span )) step += 16;
	int w = step;
	while( w + step <= 256 && w < big ) w += step;
	return w;
}

bool Studio_SetTexture( int t, const uint8_t *tga, int len )
{
	if( !Studio_TextureFile( t )) return false;
	Studio_Tex( 0 );
	bytes_t px;
	int w = 0, h = 0;
	if( !tga || !Studio_ReadTGA( tga, len, px, w, h ))
	{
		if( s_tex[t].own ) { Studio_BuiltIn( t ); if( t == STUT_WATER ) Studio_BuiltIn( STUT_FALL ); }
		return !tga;
	}
	const int big = std::max( w, h ), span = Studio_HasHoles( t ) && Studio_IsPlantTexture( t ) ? 1 : Studio_ReadSpan( tga, len );
	const int size = span > 1 ? Studio_SpanSize( big, span ) : ( big <= 48 ? 32 : ( big <= 96 ? 64 : 128 ));
	stuTexture_t &q = s_tex[t];
	q.own = true;
	q.w = size; q.span = span;
	q.rgba.resize( size * size * 4 );
	Studio_ScaleImage( &px[0], w, h, &q.rgba[0], size, size );
	const bool holes = Studio_HasHoles( t );
	for( int i = 0; i < size * size; i++ ) q.rgba[i * 4 + 3] = holes && q.rgba[i * 4 + 3] < 128 ? 0 : 255;
	if( t == STUT_WATER ) { s_tex[STUT_FALL].w = q.w; s_tex[STUT_FALL].rgba = q.rgba; }
	return true;
}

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
	{ "Bookshelf", STUT_PLANK, STUT_BOOKS, STUT_PLANK },
	{ "Hay bale", STUT_HAYTOP, STUT_HAY, STUT_HAYTOP },
	{ "Mossy stone", STUT_MOSS, STUT_MOSS, STUT_MOSS },
	{ "Painted tiles", STUT_TILE, STUT_TILE, STUT_TILE },
	{ "Checkered tiles", STUT_CHECKER, STUT_CHECKER, STUT_CHECKER },
	{ "Marble", STUT_MARBLE, STUT_MARBLE, STUT_MARBLE },
	{ "Red cloth", STUT_CLOTHRED, STUT_CLOTHRED, STUT_CLOTHRED },
	{ "Blue cloth", STUT_CLOTHBLUE, STUT_CLOTHBLUE, STUT_CLOTHBLUE },
	{ "Warning stripes", STUT_HAZARD, STUT_HAZARD, STUT_HAZARD },
	{ "Roof tiles", STUT_ROOF, STUT_ROOF, STUT_ROOF },
	{ "Sandbags", STUT_SANDBAG, STUT_SANDBAG, STUT_SANDBAG },
	{ "Ammo crate", STUT_AMMOTOP, STUT_AMMO, STUT_AMMOTOP },
	{ "Flower hedge", STUT_HEDGE, STUT_HEDGE, STUT_HEDGE },
	{ "Glass", STUT_GLASS, STUT_GLASS, STUT_GLASS },
	{ "Neon lamp", STUT_NEON, STUT_NEON, STUT_NEON },
};
static const struct { const char *name; uint8_t top, side; } s_decor[STU_LASTDECOR - STU_FIRSTDECOR + 1] =
{
	{ "Wooden fence", STUT_LOG, STUT_LOG },
	{ "Metal railing", STUT_IRON, STUT_IRON },
	{ "Window", STUT_WINDOW, STUT_WINDOW },
	{ "Barrel", STUT_BARRELTOP, STUT_BARREL },
	{ "Cardboard box", STUT_BOXTOP, STUT_BOX },
	{ "Table", STUT_PLANK, STUT_PLANK },
	{ "Lantern", STUT_IRON, STUT_LANTERN },
	{ "Red carpet", STUT_CLOTHRED, STUT_CLOTHRED },
	{ "Blue carpet", STUT_CLOTHBLUE, STUT_CLOTHBLUE },
	{ "Roses", STUT_ROSE, STUT_ROSE },
	{ "Daisies", STUT_DAISY, STUT_DAISY },
	{ "Tall grass", STUT_TALLGRASS, STUT_TALLGRASS },
	{ "Bush", STUT_BUSH, STUT_BUSH },
	{ "Reed", STUT_REED, STUT_REED },
	{ "Wooden door", STUT_DOORWOOD, STUT_DOORWOOD },
	{ "Iron door", STUT_DOORIRON, STUT_DOORIRON },
	{ "High grass", STUT_HIGHGRASS, STUT_HIGHGRASS },
};
static const char *const s_devName[STU_NUM_DEVS] = { "CT spawn", "T spawn", "Bomb site A", "Bomb site B", "Buy zone", "Ladder block", "Random spawn" };

// ---------------------------------------------------------------------------
// stairs, slopes, half blocks
// ---------------------------------------------------------------------------
// written in the map files: never change the order
static const uint8_t s_shapeMat[STU_SHAPE_MATS] =
{
	STU_GRASS, STU_DIRT, STU_STONE, STU_BRICK, STU_PLANK, STU_METAL, STU_SANDSTONE, STU_SAND, STU_CONCRETE, STU_GRAYBRICK, STU_SNOW
};
static const int s_dirX[4] = { 1, 0, -1, 0 }, s_dirY[4] = { 0, 1, 0, -1 };

// contents of the divided blocks, by number. Only grows, like the numbers in the cells of the open map
typedef std::array<studioPart_t, 8> stuMini_t;
static std::vector<stuMini_t> s_mini;
static std::map<stuMini_t, int> s_miniIndex;

// blocks with a picture that is one thing (a crate, a lamp): a small one shows all of it
static bool Studio_FinePicture( int b )
{
	return b == STU_CRATE || b == STU_AMMO || b == STU_LAMP || b == STU_NEON || b == STU_BOOKS || b == STU_HAY || b == STU_LOG || b == STU_METAL || b == STU_SANDBAG || ( Studio_IsBlock2( b ) && s_blocks2[b - STU_BLOCK2_FIRST].fine );
}

int Studio_MiniCell( const studioPart_t part[8] )
{
	bool same = true, low = true;
	stuMini_t m;
	for( int i = 0; i < 8; i++ )
	{
		m[i] = Studio_CanBeSmall( part[i] ) ? part[i] : (studioPart_t)STU_AIR;
		same &= m[i] == m[0];
		low &= i < 4 ? m[i] == m[0] : !m[i];
	}
	if( same && ( !m[0] || ( Studio_IsSolid( m[0] ) && !Studio_FinePicture( m[0] )))) return m[0];
	if( low && Studio_IsSolid( m[0] ) && !Studio_FinePicture( m[0] ) && Studio_IsShape1( Studio_MakeShape( m[0], STU_HALF, 0 ))) return Studio_MakeShape( m[0], STU_HALF, 0 );
	std::map<stuMini_t, int>::const_iterator i = s_miniIndex.find( m );
	if( i != s_miniIndex.end( )) return i->second;
	if( s_mini.size() + STU_MINI_FIRST > 65535 ) return -1;
	s_mini.push_back( m );
	return s_miniIndex[m] = STU_MINI_FIRST + (int)s_mini.size() - 1;
}

bool Studio_MiniParts( int b, studioPart_t part[8] )
{
	memset( part, 0, 8 * sizeof( part[0] ));
	if( Studio_IsMini( b ))
	{
		if( b - STU_MINI_FIRST < (int)s_mini.size( )) memcpy( part, &s_mini[b - STU_MINI_FIRST][0], 8 * sizeof( part[0] ));
		return true;
	}
	if( b == STU_AIR || b == STU_WATER || Studio_IsPlant( b )) return true; // the small blocks take the place
	if( Studio_IsSolid( b )) { for( int i = 0; i < 8; i++ ) part[i] = (studioPart_t)b; return true; }
	if( !Studio_IsShape( b )) return false;
	const int kind = Studio_ShapeKind( b ), dir = Studio_ShapeDir( b );
	if( kind != STU_HALF && kind != STU_UPRIGHT ) return false;
	for( int i = 0; i < 8; i++ )
		if( kind == STU_HALF ? ( i >> 2 ) == (int)Studio_ShapeFlipped( b ) : ( i >> ( dir & 1 ) & 1 ) == ( dir < 2 )) part[i] = (studioPart_t)Studio_ShapeMaterial( b );
	return true;
}

// whole block that stands for the small ones (the highest)
static int Studio_MiniMain( int b )
{
	studioPart_t part[8];
	Studio_MiniParts( b, part );
	for( int i = 7; i >= 0; i-- ) if( part[i] ) return Studio_ShapeMaterial( part[i] );
	return STU_AIR;
}

int Studio_ShapeMaterial( int b )
{
	if( Studio_IsMini( b )) return Studio_MiniMain( b );
	if( Studio_IsShape2( b )) { const int m = ( b - STU_SHAPE2_FIRST ) / STU_VARIANTS2; return m < 32 ? m : STU_BLOCK2_FIRST + m - 32; }
	return Studio_IsShape( b ) ? s_shapeMat[( b - STU_SHAPE_FIRST ) / STU_VARIANTS] : b;
}

bool Studio_IsValid( int b )
{
	if( Studio_IsShape2( b ))
	{
		const int v = Studio_Variant( b );
		return Studio_IsSolid( Studio_ShapeMaterial( b )) && ( v < 36 || ( v >= STU_FLIPPED && v < STU_FLIPPED + STU_VARIANTS ));
	}
	if( Studio_Item( b ) >= 0 ) return Studio_ItemInfo( Studio_Item( b )) && ( !Studio_ItemDir( b ) || Studio_Turns( b ));
	return b == STU_AIR || b == STU_WATER || b == STU_GLASS || Studio_IsSolid( b ) || Studio_IsDevice( b ) || Studio_IsDecor( b ) || Studio_IsShape1( b );
}

int Studio_MakeShape( int block, int kind, int dir, bool flip )
{
	block = Studio_ShapeMaterial( block );
	if( !flip && kind <= STU_HALF ) for( int i = 0; i < STU_SHAPE_MATS; i++ )
		if( s_shapeMat[i] == block ) return STU_SHAPE_FIRST + i * STU_VARIANTS + kind * 4 + ( kind == STU_HALF ? 0 : ( dir & 3 ));
	if( !Studio_IsSolid( block )) return 0;
	int v = 0;
	switch( kind )
	{
	case STU_UPRIGHT: v = 17 + ( dir & 3 ); break;
	case STU_ROUND: v = 21 + dir % 3; break;
	case STU_QUARTER: v = 24 + dir % 12; break;
	case STU_HALF: v = 16 + ( flip ? STU_FLIPPED : 0 ); break;
	default: v = kind * 4 + ( dir & 3 ) + ( flip ? STU_FLIPPED : 0 ); break;
	}
	return STU_SHAPE2_FIRST + ( block < STU_BLOCK2_FIRST ? block : 32 + block - STU_BLOCK2_FIRST ) * STU_VARIANTS2 + v;
}

int Studio_Transform( int b, int turn, int mirror )
{
	turn &= 3;
	if( !b || ( !turn && !mirror )) return b;
	if( Studio_IsMini( b ))
	{
		studioPart_t from[8], to[8];
		Studio_MiniParts( b, from );
		memset( to, 0, sizeof( to ));
		for( int i = 0; i < 8; i++ )
		{
			int x = i & 1, y = i >> 1 & 1, z = i >> 2;
			for( int k = 0; k < turn; k++ ) { const int t = x; x = 1 - y; y = t; }
			if( mirror & 1 ) x = 1 - x;
			if( mirror & 2 ) y = 1 - y;
			if( mirror & 4 ) z = 1 - z;
			to[x + 2 * y + 4 * z] = (studioPart_t)Studio_Transform( from[i], turn, mirror );
		}
		return std::max( Studio_MiniCell( to ), 0 );
	}
	// pictures with a direction
	static const int pair[3] = { STU_LANEX, STU_YELLOWX, STU_ZEBRAX };
	const int mat = Studio_ShapeMaterial( b );
	int m = mat;
	if( turn & 1 ) for( int i = 0; i < 3; i++ )
		if( mat == pair[i] || mat == pair[i] + 1 ) m = pair[i] * 2 + 1 - mat;
	// a direction: turned, then mirrored when it lies on that axis
	const auto side = [turn, mirror]( int d ) { d = ( d + turn ) & 3; return ( mirror >> ( d & 1 ) & 1 ) ? d ^ 2 : d; };
	if( Studio_Turns( b )) return ( b & ~3 ) | side( Studio_ItemDir( b ));
	if( !Studio_IsShape( b )) return m;
	const int kind = Studio_ShapeKind( b ), dir = Studio_ShapeDir( b );
	const bool flip = Studio_ShapeFlipped( b );
	if( kind == STU_ROUND ) return Studio_MakeShape( m, kind, dir < 2 && ( turn & 1 ) ? 1 - dir : dir );
	if( kind == STU_QUARTER )
	{
		// the corner as a place in the cell; the axis does not matter for it
		int a = dir >> 2, c[3] = { 0, 0, 0 };
		const int u = a == 0 ? 1 : 0, v = a == 2 ? 1 : 2;
		c[u] = dir & 1; c[v] = dir >> 1 & 1;
		for( int k = 0; k < turn; k++ ) { const int t = c[0]; c[0] = 1 - c[1]; c[1] = t; }
		if( a < 2 && ( turn & 1 )) a = 1 - a;
		for( int k = 0; k < 3; k++ ) if( mirror >> k & 1 ) c[k] = 1 - c[k];
		return Studio_MakeShape( m, kind, a * 4 + c[a == 0 ? 1 : 0] + 2 * c[a == 2 ? 1 : 2] );
	}
	if( kind == STU_UPRIGHT ) return Studio_MakeShape( m, kind, side( dir ));
	return Studio_MakeShape( m, kind, side( dir ), flip != (( mirror & 4 ) != 0 ));
}

static void Studio_Piece( studioPiece_t &p, int x0, int y0, int z0, int x1, int y1, int z1, int tex = -1 )
{
	memset( &p, 0, sizeof( p ));
	p.lo[0] = x0; p.lo[1] = y0; p.lo[2] = z0; p.hi[0] = x1; p.hi[1] = y1; p.hi[2] = z1;
	p.tex = tex;
	p.end = -1;
}
static void Studio_AddCut( studioPiece_t &p, int a, int na, int b, int nb, int d )
{
	if( p.cuts >= STU_CUTS ) return;
	studioCut_t &c = p.cut[p.cuts++];
	memset( &c, 0, sizeof( c ));
	c.n[a] = na; c.n[b] = nb; c.d = d;
}
// 12 sides along an axis, every corner on the grid of 1/8 block
static void Studio_RoundPiece( studioPiece_t &p, int axis, int from, int to, int tex )
{
	const int u = axis == 0 ? 1 : 0, v = axis == 2 ? 1 : 2;
	Studio_Piece( p, 0, 0, 0, 8, 8, 8, tex );
	p.lo[axis] = from; p.hi[axis] = to;
	for( int k = 0; k < 4; k++ )
	{
		const int su = ( k & 1 ) ? -1 : 1, sv = ( k & 2 ) ? -1 : 1;
		Studio_AddCut( p, u, su, v, 2 * sv, 21 - ( su < 0 ? 8 : 0 ) - ( sv < 0 ? 16 : 0 ));
		Studio_AddCut( p, u, 2 * su, v, sv, 21 - ( su < 0 ? 16 : 0 ) - ( sv < 0 ? 8 : 0 ));
	}
}
static void Studio_FlipPiece( studioPiece_t &p )
{
	const int lo = p.lo[2];
	p.lo[2] = 8 - p.hi[2]; p.hi[2] = 8 - lo;
	if( p.n[2] )
	{
		p.cuts = 1;
		for( int k = 0; k < 3; k++ ) p.cut[0].n[k] = p.n[k];
		p.cut[0].d = p.d;
		memset( p.n, 0, sizeof( p.n )); p.d = 0;
	}
	for( int i = 0; i < p.cuts; i++ ) { p.cut[i].d -= 8 * p.cut[i].n[2]; p.cut[i].n[2] = -p.cut[i].n[2]; }
}
// from +x to +y
static void Studio_TurnPiece( studioPiece_t &p, int turn )
{
	for( int t = 0; t < ( turn & 3 ); t++ )
	{
		const int x0 = p.lo[0], x1 = p.hi[0];
		p.lo[0] = 8 - p.hi[1]; p.hi[0] = 8 - p.lo[1];
		p.lo[1] = x0; p.hi[1] = x1;
		for( int i = 0; i < p.cuts; i++ )
		{
			studioCut_t &c = p.cut[i];
			const int nx = c.n[0], ny = c.n[1];
			c.n[0] = -ny; c.n[1] = nx; c.d -= 8 * ny;
		}
		if( p.end == 0 || p.end == 1 ) p.end = 1 - p.end;
	}
}

static int Studio_ItemTexture( int item ) { const studioItem_t *i = Studio_ItemInfo( item ); return i ? i->side : 0; }

static bool Studio_Joins( int b ) { return b == STU_FENCE || b == STU_RAILING || b == STU_WINDOW || Studio_IsBars( b ); }

static int Studio_DecorPieces( int b, int arms, studioPiece_t *out )
{
	int n = 0;
	if( !arms && Studio_Joins( b )) arms = 1 | 4; // alone: along x
	switch( b )
	{
	case STU_FENCE:
	case STU_RAILING:
	{
		const bool wood = b == STU_FENCE;
		const int tex = wood ? STUT_PLANK : STUT_IRON, w1 = wood ? 4 : 5;
		static const int level[2][2][2] = { { { 2, 3 }, { 5, 7 } }, { { 3, 4 }, { 7, 8 } } };
		Studio_Piece( out[n++], 3, 3, 0, 5, 5, 8 );
		for( int d = 0; d < 4; d++ ) for( int k = 0; k < 2; k++ ) // from the post to the side of the cell
		{
			if( !( arms >> d & 1 )) continue;
			studioPiece_t &p = out[n++];
			Studio_Piece( p, 3, 3, level[!wood][k][0], w1, w1, level[!wood][k][1], tex );
			p.lo[d & 1] = d < 2 ? 5 : 0; p.hi[d & 1] = d < 2 ? 8 : 3;
		}
		return n;
	}
	case STU_WINDOW: // the way with more joined sides
		if(( arms & 5 ) == 5 || (( arms & 5 ) && ( arms & 10 ) != 10 )) Studio_Piece( out[0], 0, 3, 0, 8, 5, 8 );
		else Studio_Piece( out[0], 3, 0, 0, 5, 8, 8 );
		return 1;
	case STU_BARREL: Studio_Piece( out[0], 1, 1, 0, 7, 7, 8 ); return 1;
	case STU_BOX: Studio_Piece( out[0], 1, 1, 0, 7, 7, 6 ); return 1;
	case STU_TABLE:
		Studio_Piece( out[0], 0, 0, 6, 8, 8, 7 );
		Studio_Piece( out[1], 3, 3, 0, 5, 5, 6, STUT_LOG );
		return 2;
	case STU_LANTERN:
		Studio_Piece( out[0], 2, 2, 0, 6, 6, 6 );
		Studio_Piece( out[1], 3, 3, 6, 5, 5, 7, STUT_IRON );
		return 2;
	case STU_CARPETRED:
	case STU_CARPETBLUE: Studio_Piece( out[0], 0, 0, 0, 8, 8, 1 ); return 1;
	case STU_DOORWOOD:
	case STU_CAGEDOOR:
	case STU_DOORIRON: // arms: 1 along y, 2 handle at the far end, 4 handle at the near end
	{
		const int a = arms & 1;
		Studio_Piece( out[0], 0, 0, 0, 8, 8, 8 );
		out[0].lo[1 - a] = 3; out[0].hi[1 - a] = 5;
		if( b == STU_DOORIRON || !( arms & 6 )) return 1;
		Studio_Piece( out[1], 0, 0, 3, 8, 8, 4, STUT_IRON );
		out[1].lo[1 - a] = 2; out[1].hi[1 - a] = 6;
		out[1].lo[a] = ( arms & 2 ) ? 6 : 1; out[1].hi[a] = out[1].lo[a] + 1;
		return 2;
	}
	}
	return 0;
}

// the new decoration. Made for somebody who looks along +x, then turned. arms of the bars: 1, 2, 4, 8 as above,
// 16 / 32: more of them above / below
static int Studio_ItemPieces( int b, int arms, studioPiece_t *out, bool clip )
{
	const int item = Studio_Item( b );
	int n = 0;
	if( Studio_IsBars( b ))
	{
		const bool bars = item == STU_I_BARS;
		if( !( arms & 15 )) arms |= 1 | 4;
		const bool alongX = ( arms & 15 ) == 5, alongY = ( arms & 15 ) == 10;
		const int lowest = ( arms & 32 ) ? 0 : 1, highest = ( arms & 16 ) ? 8 : 7;
		for( int d = 0; d < ( alongX || alongY ? 1 : 4 ); d++ )
		{
			// one piece from side to side, or from the middle to each side
			int lo = 0, hi = 8, a = alongY;
			if( !alongX && !alongY ) { if( !( arms >> d & 1 )) continue; a = d & 1; lo = d < 2 ? 5 : 0; hi = d < 2 ? 8 : 3; }
			studioPiece_t p;
			#define ALONG( f, t, z0, z1, tex ) { Studio_Piece( p, 3, 3, z0, 5, 5, z1, tex ); p.lo[a] = f; p.hi[a] = t; out[n++] = p; }
			if( clip || !bars ) { ALONG( lo, hi, 0, 8, bars ? (int)STUT_IRON : Studio_ItemTexture( item )); continue; }
			if( lowest ) ALONG( lo, hi, 0, 1, STUT_IRON );
			if( highest < 8 ) ALONG( lo, hi, 7, 8, STUT_IRON );
			if( lo == 0 ) ALONG( 1, 2, lowest, highest, STUT_IRON );
			if( hi == 8 ) ALONG( 5 + ( lo == 5 ), 6 + ( lo == 5 ), lowest, highest, STUT_IRON );
			#undef ALONG
		}
		if( !alongX && !alongY ) Studio_Piece( out[n++], 3, 3, 0, 5, 5, 8, bars || clip ? (int)STUT_IRON : Studio_ItemTexture( item ));
		return n;
	}
	switch( item )
	{
	case STU_I_VINE: if( !clip ) Studio_Piece( out[n++], 7, 0, 0, 8, 8, 8 ); break;
	case STU_I_WHEEL:
		Studio_RoundPiece( out[n++], 0, 4, 8, STUT_RUBBER );
		out[0].end = 0; out[0].endTex = STUT_WHEEL;
		break;
	case STU_I_POLE: Studio_Piece( out[n++], 3, 3, 0, 5, 5, 8 ); break;
	case STU_I_STREETLAMP:
		Studio_Piece( out[n++], 3, 3, 0, 5, 5, 2, STUT_IRON );
		Studio_Piece( out[n++], 2, 2, 2, 6, 6, 6, STUT_STREETLAMP );
		Studio_Piece( out[n++], 1, 1, 6, 7, 7, 7, STUT_IRON );
		Studio_Piece( out[n++], 3, 3, 7, 5, 5, 8, STUT_IRON );
		break;
	case STU_I_TRAFFIC:
		Studio_Piece( out[n++], 3, 2, 0, 5, 6, 8, STUT_RUBBER );
		out[0].end = 0; out[0].endTex = STUT_TRAFFIC;
		break;
	case STU_I_BENCH:
		Studio_Piece( out[n++], 1, 0, 3, 6, 8, 4, STUT_PLANK );
		Studio_Piece( out[n++], 6, 0, 4, 7, 8, 7, STUT_PLANK );
		if( clip ) { Studio_Piece( out[n++], 2, 0, 0, 7, 8, 3 ); break; }
		for( int k = 0; k < 2; k++ ) { Studio_Piece( out[n++], 1, k ? 6 : 1, 0, 2, k ? 7 : 2, 3, STUT_IRON ); Studio_Piece( out[n++], 6, k ? 6 : 1, 0, 7, k ? 7 : 2, 4, STUT_IRON ); }
		break;
	case STU_I_TRASH:
		Studio_Piece( out[n++], 2, 2, 0, 6, 6, 6, STUT_TRASH );
		if( !clip ) Studio_Piece( out[n++], 1, 1, 6, 7, 7, 7, STUT_TRASH );
		break;
	case STU_I_HYDRANT:
		Studio_Piece( out[n++], 3, 3, 0, 5, 5, 6, STUT_HYDRANT );
		if( clip ) break;
		Studio_Piece( out[n++], 2, 2, 0, 6, 6, 1, STUT_HYDRANT );
		Studio_Piece( out[n++], 3, 2, 3, 5, 6, 4, STUT_HYDRANT );
		Studio_Piece( out[n++], 2, 3, 3, 3, 5, 5, STUT_HYDRANT );
		break;
	case STU_I_CONE:
		Studio_Piece( out[n++], 1, 1, 0, 7, 7, 1, STUT_CONE );
		if( clip ) { Studio_Piece( out[n++], 3, 3, 1, 5, 5, 6 ); break; }
		Studio_Piece( out[n++], 2, 2, 1, 6, 6, 3, STUT_CONE );
		Studio_Piece( out[n++], 3, 3, 3, 5, 5, 6, STUT_CONE );
		break;
	case STU_I_AIRCON:
		Studio_Piece( out[n++], 4, 0, 1, 8, 8, 7, STUT_CARWHITE );
		out[0].end = 0; out[0].endTex = STUT_AIRCON;
		break;
	case STU_I_MANHOLE: if( !clip ) { Studio_RoundPiece( out[n++], 2, 0, 1, STUT_MANHOLE ); } break;
	case STU_I_SIGN:
		Studio_Piece( out[n++], 4, 3, 0, 5, 5, 8, STUT_IRON );
		if( clip ) break;
		Studio_Piece( out[n++], 3, 0, 0, 4, 8, 8, STUT_IRON );
		out[1].end = 0; out[1].endTex = STUT_SIGN;
		break;
	}
	for( int i = 0; i < n; i++ ) Studio_TurnPiece( out[i], Studio_ItemDir( b ));
	return n;
}

static int Studio_Shape2Pieces( int b, studioPiece_t *out )
{
	const int mat = Studio_ShapeMaterial( b ), kind = Studio_ShapeKind( b ), dir = Studio_ShapeDir( b );
	int n = 1;
	switch( kind )
	{
	case STU_UPRIGHT:
		Studio_Piece( out[0], 0, 0, 0, 8, 8, 8 );
		if( dir < 2 ) out[0].lo[dir] = 4; else out[0].hi[dir - 2] = 4;
		return 1;
	case STU_ROUND:
		Studio_RoundPiece( out[0], dir, 0, 8, dir < 2 ? Studio_BlockTexture( mat, 1 ) : -1 );
		if( dir < 2 ) { out[0].end = dir; out[0].endTex = Studio_BlockTexture( mat, 0 ); }
		return 1;
	case STU_QUARTER: // the middle of the circle is a corner of the cell
	{
		const int a = dir >> 2, u = a == 0 ? 1 : 0, v = a == 2 ? 1 : 2, su = ( dir & 1 ) ? -1 : 1, sv = ( dir & 2 ) ? -1 : 1;
		static const int side[3][3] = { { 4, 1, 32 }, { 1, 1, 11 }, { 1, 4, 32 } };
		Studio_Piece( out[0], 0, 0, 0, 8, 8, 8, a < 2 ? Studio_BlockTexture( mat, 1 ) : -1 );
		for( int i = 0; i < 3; i++ )
			Studio_AddCut( out[0], u, su * side[i][0], v, sv * side[i][1], side[i][2] - ( su < 0 ? 8 * side[i][0] : 0 ) - ( sv < 0 ? 8 * side[i][1] : 0 ));
		if( a < 2 ) { out[0].end = a; out[0].endTex = Studio_BlockTexture( mat, 0 ); }
		return 1;
	}
	}
	// like the first shapes, with another material or upside down
	n = Studio_ShapePieces( Studio_MakeShape( STU_STONE, kind, dir ), out );
	for( int i = 0; i < n; i++ )
	{
		if( Studio_ShapeFlipped( b )) { Studio_FlipPiece( out[i] ); continue; }
		if( !out[i].n[2] ) continue;
		Studio_FlipPiece( out[i] ); // twice: the slope is kept as a cut
		Studio_FlipPiece( out[i] );
	}
	return n;
}

static int Studio_MiniPieces( int b, studioPiece_t *out )
{
	studioPart_t part[8];
	Studio_MiniParts( b, part );
	int n = 0, done = 0;
	for( int i = 0; i < 8; i++ )
	{
		const int v = part[i], o[3] = { ( i & 1 ) * 4, ( i >> 1 & 1 ) * 4, ( i >> 2 ) * 4 };
		if( !v || ( done >> i & 1 )) continue;
		studioPiece_t p;
		if( Studio_IsSolid( v ))
		{
			// equal ones next to each other are one piece
			int size[3] = { 1, 1, 1 };
			for( int a = 0; a < 3; a++ )
			{
				if( o[a] ) continue;
				size[a] = 2;
				for( int k = 0; k < size[0] * size[1] * size[2]; k++ )
				{
					const int x = k % size[0], y = k / size[0] % size[1], z = k / ( size[0] * size[1] ), j = i + x + 2 * y + 4 * z;
					if( part[j] != v || ( done >> j & 1 )) { size[a] = 1; break; }
				}
			}
			for( int z = 0; z < size[2]; z++ ) for( int y = 0; y < size[1]; y++ ) for( int x = 0; x < size[0]; x++ ) done |= 1 << ( i + x + 2 * y + 4 * z );
			Studio_Piece( p, o[0], o[1], o[2], o[0] + size[0] * 4, o[1] + size[1] * 4, o[2] + size[2] * 4 );
			p.block = v == STU_GRASS ? Studio_MakeShape( v, STU_HALF, 0 ) : v; // the grass border fits only whole blocks
			p.fine = Studio_FinePicture( v );
			out[n++] = p;
			continue;
		}
		if( Studio_IsShape2( v ))
		{
			// the big one, made smaller. Stairs have two steps
			studioPiece_t big[STU_PIECES];
			const int num = Studio_Shape2Pieces( v, big ), jump = Studio_ShapeKind( v ) == STU_STAIRS ? 2 : 1;
			for( int j = 0; j < num && n < STU_PIECES; j += jump )
			{
				p = big[j];
				if( jump == 2 ) for( int k = 0; k < 3; k++ ) { p.lo[k] = std::min( p.lo[k], big[j + 1].lo[k] ); p.hi[k] = std::max( p.hi[k], big[j + 1].hi[k] ); }
				for( int k = 0; k < 3; k++ ) { p.lo[k] = p.lo[k] / 2 + o[k]; p.hi[k] = ( p.hi[k] + 1 ) / 2 + o[k]; }
				for( int c = 0; c < p.cuts; c++ ) for( int k = 0; k < 3; k++ ) { p.cut[c].n[k] *= 2; p.cut[c].d += p.cut[c].n[k] * o[k]; }
				p.block = v;
				p.fine = Studio_FinePicture( Studio_ShapeMaterial( v ));
				out[n++] = p;
			}
			continue;
		}
		const int kind = Studio_ShapeKind( v ), dir = Studio_ShapeDir( v ), a = dir & 1;
		const bool back = dir >= 2;
		Studio_Piece( p, o[0], o[1], o[2], o[0] + 4, o[1] + 4, o[2] + 4 );
		p.block = v;
		p.fine = Studio_FinePicture( Studio_ShapeMaterial( v ));
		if( kind == STU_STAIRS ) // two steps
		{
			for( int k = 0; k < 2; k++ )
			{
				p.lo[a] = o[a] + ( back ? 1 - k : k ) * 2; p.hi[a] = p.lo[a] + 2;
				p.hi[2] = o[2] + ( k + 1 ) * 2;
				out[n++] = p;
			}
			continue;
		}
		if( kind == STU_HALF || kind == STU_SLOPE_LOW ) p.hi[2] = o[2] + 2;
		if( kind != STU_HALF )
		{
			const int m = kind == STU_SLOPE ? 1 : 2;
			p.n[a] = back ? 1 : -1;
			p.n[2] = m;
			p.d = ( back ? 4 : 0 ) + ( kind == STU_SLOPE_HIGH ? 4 : 0 ) + p.n[a] * o[a] + m * o[2];
		}
		out[n++] = p;
	}
	return n;
}

int Studio_ShapePieces( int model, studioPiece_t out[STU_PIECES], bool clip )
{
	const int b = model % STU_JOIN;
	if( Studio_IsMini( b )) return Studio_MiniPieces( b, out );
	if( Studio_IsShape2( b )) return Studio_Shape2Pieces( b, out );
	if( Studio_Item( b ) >= 0 && b != STU_CAGEDOOR ) return Studio_ItemPieces( b, model / STU_JOIN, out, clip );
	if( Studio_IsDecor( b )) return Studio_DecorPieces( b, model / STU_JOIN, out );
	if( !Studio_IsShape( b )) return 0;
	const int kind = Studio_ShapeKind( b ), dir = Studio_ShapeDir( b ), a = dir & 1;
	const bool back = dir >= 2; // goes up to the negative side
	for( int i = 0; i < 4; i++ ) Studio_Piece( out[i], 0, 0, 0, 8, 8, 8 );
	if( kind == STU_HALF ) { out[0].hi[2] = 4; return 1; }
	if( kind == STU_STAIRS )
	{
		for( int i = 0; i < 4; i++ ) // columns
		{
			out[i].lo[a] = ( back ? 3 - i : i ) * 2;
			out[i].hi[a] = out[i].lo[a] + 2;
			out[i].hi[2] = ( i + 1 ) * 2;
		}
		return 4;
	}
	// 1:1 slope, or 1:2 in two halves
	const int m = kind == STU_SLOPE ? 1 : 2;
	out[0].n[a] = back ? 1 : -1;
	out[0].n[2] = m;
	out[0].d = ( back ? 8 : 0 ) + ( kind == STU_SLOPE_HIGH ? 8 : 0 );
	if( kind == STU_SLOPE_LOW ) out[0].hi[2] = 4;
	return 1;
}

int Studio_ShapeFill( int model, float x0, float y0, float x1, float y1, float span[STU_PIECES][2] )
{
	if( !Studio_IsOpen( model % STU_JOIN ))
	{
		span[0][0] = 0; span[0][1] = Studio_ShapeTop( model, x0, y0, x1, y1 );
		return span[0][1] > 0;
	}
	studioPiece_t pc[STU_PIECES];
	const int num = Studio_ShapePieces( model, pc, true );
	int n = 0;
	for( int i = 0; i < num; i++ )
	{
		const studioPiece_t &p = pc[i];
		if( x0 * 8 >= p.hi[0] || x1 * 8 <= p.lo[0] || y0 * 8 >= p.hi[1] || y1 * 8 <= p.lo[1] ) continue;
		float lo = p.lo[2] * 0.125f, hi = p.hi[2] * 0.125f;
		if( p.n[2] )
		{
			// highest corner of the slope inside the rectangle
			const int a = p.n[0] ? 0 : 1;
			const float at = p.n[a] < 0 ? std::min(( a ? y1 : x1 ) * 8, (float)p.hi[a] ) : std::max(( a ? y0 : x0 ) * 8, (float)p.lo[a] );
			hi = std::min( hi, ( p.d - p.n[a] * at ) / p.n[2] * 0.125f );
			if( hi <= lo ) continue;
		}
		bool none = false;
		for( int k = 0; k < p.cuts; k++ )
		{
			// the corner of the rectangle where this side leaves the most
			const studioCut_t &c = p.cut[k];
			const float x = c.n[0] > 0 ? std::max( x0 * 8, (float)p.lo[0] ) : std::min( x1 * 8, (float)p.hi[0] ), y = c.n[1] > 0 ? std::max( y0 * 8, (float)p.lo[1] ) : std::min( y1 * 8, (float)p.hi[1] );
			const float left = c.d - c.n[0] * x - c.n[1] * y;
			if( !c.n[2] ) none |= left <= 0;
			else if( c.n[2] > 0 ) hi = std::min( hi, left / c.n[2] * 0.125f );
			else lo = std::max( lo, left / c.n[2] * 0.125f );
		}
		if( none || hi <= lo ) continue;
		int k = n++;
		for( ; k > 0 && span[k - 1][0] > lo; k-- ) { span[k][0] = span[k - 1][0]; span[k][1] = span[k - 1][1]; }
		span[k][0] = lo; span[k][1] = hi;
	}
	int out = 0;
	for( int i = 1; i < n; i++ )
		if( span[i][0] <= span[out][1] + 0.001f ) span[out][1] = std::max( span[out][1], span[i][1] );
		else { out++; span[out][0] = span[i][0]; span[out][1] = span[i][1]; }
	return n ? out + 1 : 0;
}

float Studio_ShapeTop( int model, float x0, float y0, float x1, float y1 )
{
	const int b = model % STU_JOIN;
	if( Studio_IsOpen( b ))
	{
		float span[STU_PIECES][2];
		const int n = Studio_ShapeFill( model, x0, y0, x1, y1, span );
		return n ? span[n - 1][1] : 0.0f;
	}
	if( !Studio_IsShape( b ))
	{
		studioPiece_t pc[STU_PIECES];
		const int n = Studio_ShapePieces( model, pc );
		float top = 0;
		for( int i = 0; i < n; i++ )
			if( x0 * 8 < pc[i].hi[0] && x1 * 8 > pc[i].lo[0] && y0 * 8 < pc[i].hi[1] && y1 * 8 > pc[i].lo[1] ) top = std::max( top, pc[i].hi[2] * 0.125f );
		return top;
	}
	const int kind = Studio_ShapeKind( b ), dir = Studio_ShapeDir( b );
	if( kind == STU_HALF ) return 0.5f;
	float t = dir == 0 ? x1 : ( dir == 1 ? y1 : ( dir == 2 ? 1.0f - x0 : 1.0f - y0 ));
	t = Clamp( t, 0.0f, 1.0f );
	if( kind == STU_STAIRS ) return Clamp( (int)ceilf( t * 4.0f - 0.001f ), 1, 4 ) * 0.25f;
	return kind == STU_SLOPE ? t : ( kind == STU_SLOPE_LOW ? t * 0.5f : 0.5f + t * 0.5f );
}

// side: 0 top, 1 side, 2 bottom
static int Studio_PieceTexture( int block, const studioPiece_t &p, int axis, int side ) { return p.end >= 0 && p.end == axis ? p.endTex : p.tex >= 0 ? p.tex : Studio_BlockTexture( p.block ? p.block : block, side ); }

// strongest axis of a side, for its picture; slopes: from above
static int Studio_MainAxis( const int n[3] )
{
	const int x = abs( n[0] ), y = abs( n[1] ), z = abs( n[2] );
	return z >= x && z >= y ? 2 : ( x >= y ? 0 : 1 );
}

// sides of a piece with cuts: each one is a polygon, given as quads
static int Studio_CutQuads( int block, const studioPiece_t &p, studioQuad_t *out, int most )
{
	typedef std::array<float, 3> point_t;
	std::vector<studioCut_t> side;
	for( int k = 0; k < 6; k++ )
	{
		studioCut_t c;
		memset( &c, 0, sizeof( c ));
		c.n[k / 2] = ( k & 1 ) ? -1 : 1;
		c.d = ( k & 1 ) ? -p.lo[k / 2] : p.hi[k / 2];
		side.push_back( c );
	}
	side.insert( side.end(), p.cut, p.cut + p.cuts );
	int num = 0;
	for( size_t s = 0; s < side.size(); s++ )
	{
		const studioCut_t &c = side[s];
		const int a = Studio_MainAxis( c.n ), u = a == 0 ? 1 : 0, v = a == 2 ? 1 : 2;
		std::vector<point_t> poly( 4 ), next;
		for( int k = 0; k < 4; k++ )
		{
			poly[k][u] = ( k == 1 || k == 2 ) ? 40.0f : -40.0f;
			poly[k][v] = k >= 2 ? 40.0f : -40.0f;
			poly[k][a] = ( c.d - c.n[u] * poly[k][u] - c.n[v] * poly[k][v] ) / c.n[a];
		}
		for( size_t o = 0; o < side.size() && poly.size() >= 3; o++ )
		{
			if( o == s ) continue;
			const studioCut_t &q = side[o];
			next.clear();
			for( size_t k = 0; k < poly.size(); k++ )
			{
				const point_t &e = poly[k], &f = poly[( k + 1 ) % poly.size()];
				const float de = q.n[0] * e[0] + q.n[1] * e[1] + q.n[2] * e[2] - q.d, df = q.n[0] * f[0] + q.n[1] * f[1] + q.n[2] * f[2] - q.d;
				if( de <= 0.001f ) next.push_back( e );
				if(( de > 0.001f && df < -0.001f ) || ( de < -0.001f && df > 0.001f ))
				{
					point_t m;
					for( int x = 0; x < 3; x++ ) m[x] = e[x] + ( f[x] - e[x] ) * de / ( de - df );
					next.push_back( m );
				}
			}
			poly.swap( next );
		}
		// corners that fell together
		next.clear();
		for( size_t k = 0; k < poly.size(); k++ )
		{
			const point_t &e = poly[k], &f = poly[( k + 1 ) % poly.size()];
			if( fabsf( e[0] - f[0] ) + fabsf( e[1] - f[1] ) + fabsf( e[2] - f[2] ) > 0.01f ) next.push_back( e );
		}
		if( next.size() < 3 ) continue;
		studioQuad_t q;
		memset( &q, 0, sizeof( q ));
		const float l = sqrtf( (float)( c.n[0] * c.n[0] + c.n[1] * c.n[1] + c.n[2] * c.n[2] ));
		for( int k = 0; k < 3; k++ ) q.n[k] = c.n[k] / l;
		q.axis = a;
		q.side = s < 6 ? (int)s : 6;
		q.border = s < 6 && (( s & 1 ) ? p.lo[a] == 0 : p.hi[a] == 8 );
		q.tex = Studio_PieceTexture( block, p, s < 6 ? a : -1, a == 2 ? ( c.n[2] > 0 ? 0 : 2 ) : 1 );
		q.fine = p.fine;
		for( size_t k = 1; k + 1 < next.size() && num < most; k += 2 )
		{
			const size_t at[4] = { 0, k, k + 1, std::min( k + 2, next.size() - 1 ) };
			for( int i = 0; i < 4; i++ ) for( int x = 0; x < 3; x++ ) q.p[i][x] = next[at[i]][x] * 0.125f;
			out[num++] = q;
		}
	}
	return num;
}

int Studio_ShapeQuads( int model, studioQuad_t out[STU_QUADS] )
{
	studioPiece_t pc[STU_PIECES];
	const int b = model % STU_JOIN, num = Studio_ShapePieces( model, pc );
	studioPart_t part[8];
	const bool mini = Studio_IsMini( b );
	if( mini ) Studio_MiniParts( b, part );
	if( Studio_IsSheet( b ))
	{
		// flat pictures, seen from both sides
		for( int i = 0; i < num; i++ )
		{
			const studioPiece_t &p = pc[i];
			const bool vine = Studio_Item( b ) == STU_I_VINE;
			if( !vine && num > 1 && i == num - 1 ) break; // the post in the middle of a corner
			studioQuad_t &q = out[i];
			memset( &q, 0, sizeof( q ));
			const int a = vine ? Studio_ItemDir( b ) & 1 : ( p.hi[0] - p.lo[0] == 2 ? 0 : 1 ), u = 1 - a;
			const float at = vine ? ( Studio_ItemDir( b ) < 2 ? 0.96f : 0.04f ) : 0.5f;
			for( int k = 0; k < 4; k++ )
			{
				q.p[k][a] = at;
				q.p[k][u] = (( k == 1 || k == 2 ) ? p.hi[u] : p.lo[u] ) * 0.125f;
				if( !vine && num > 1 && q.p[k][u] > 0.1f && q.p[k][u] < 0.9f ) q.p[k][u] = 0.5f;
				q.p[k][2] = k >= 2 ? 1.0f : 0.0f;
			}
			q.axis = a; q.side = 6; q.n[a] = 1.0f; q.tex = Studio_ItemTexture( Studio_Item( b ));
		}
		return Studio_Item( b ) == STU_I_VINE || num == 1 ? num : num - 1;
	}
	const bool shape = Studio_IsShape1( b );
	const int kind = shape ? Studio_ShapeKind( b ) : (int)STU_HALF, a = shape ? Studio_ShapeDir( b ) & 1 : 0, o = 1 - a;
	const bool back = shape && Studio_ShapeDir( b ) >= 2 && kind != STU_HALF;
	int n = 0;
	for( int i = 0; i < num; i++ )
	{
		const studioPiece_t &p = pc[i];
		if( p.cuts ) { n += Studio_CutQuads( b, p, out + n, STU_QUADS - n ); continue; }
		if( mini && p.n[2] )
		{
			// a small slope: the big one, made smaller
			std::vector<studioQuad_t> t( STU_QUADS );
			const int num2 = Studio_ShapeQuads( p.block, &t[0] );
			for( int j = 0; j < num2; j++ )
			{
				studioQuad_t q = t[j];
				const int ax = q.side == 6 ? 2 : q.side / 2;
				for( int k = 0; k < 4; k++ ) for( int x = 0; x < 3; x++ ) q.p[k][x] = q.p[k][x] * 0.5f + ( p.lo[x] >> 2 ) * 0.5f;
				q.border = q.border && ( p.lo[ax] >> 2 ) == ( q.side & 1 ? 0 : 1 );
				q.fine = p.fine;
				out[n++] = q;
			}
			continue;
		}
		if( !shape )
		{
			for( int side = 0; side < 6; side++ )
			{
				studioQuad_t q;
				memset( &q, 0, sizeof( q ));
				const int ax = side / 2, u = ax == 0 ? 1 : 0, v = ax == 2 ? 1 : 2;
				const bool neg = ( side & 1 ) != 0;
				if( mini && ( neg ? p.lo[ax] : p.hi[ax] ) == 4 )
				{
					// in the middle of the cell: not seen when whole small blocks lie on it
					bool open = false;
					for( int k = 0; k < 4 && !open; k++ )
					{
						int c[3];
						c[ax] = neg ? 0 : 1; c[u] = k & 1; c[v] = k >> 1;
						if( p.lo[u] < c[u] * 4 + 4 && p.hi[u] > c[u] * 4 && p.lo[v] < c[v] * 4 + 4 && p.hi[v] > c[v] * 4 )
							open = !Studio_IsSolid( part[c[0] + 2 * c[1] + 4 * c[2]] );
					}
					if( !open ) continue;
				}
				q.side = side; q.axis = ax;
				q.n[ax] = neg ? -1.0f : 1.0f;
				for( int k = 0; k < 4; k++ )
				{
					q.p[k][ax] = ( neg ? p.lo[ax] : p.hi[ax] ) * 0.125f;
					q.p[k][u] = (( k == 1 || k == 2 ) ? p.hi[u] : p.lo[u] ) * 0.125f;
					q.p[k][v] = ( k >= 2 ? p.hi[v] : p.lo[v] ) * 0.125f;
				}
				q.border = neg ? p.lo[ax] == 0 : p.hi[ax] == 8;
				q.tex = Studio_PieceTexture( b, p, ax, ax == 2 ? ( neg ? 2 : 0 ) : 1 );
				q.fine = p.fine;
				out[n++] = q;
			}
			continue;
		}
		// heights at the low and the high end of the piece
		float hl = p.hi[2] * 0.125f, hh = hl;
		if( p.n[2] ) hl = kind == STU_SLOPE_HIGH ? 0.5f : 0.0f;
		const float lo = p.lo[a] * 0.125f, hi = p.hi[a] * 0.125f;
		const float h0 = back ? hh : hl, h1 = back ? hl : hh; // at lo, at hi
		for( int side = 0; side < 6; side++ )
		{
			studioQuad_t q;
			memset( &q, 0, sizeof( q ));
			const int ax = side / 2;
			const bool neg = ( side & 1 ) != 0;
			q.side = side; q.axis = ax;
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
				q.border = neg || ( !p.n[2] && p.hi[2] == 8 );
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
				q.border = neg ? p.lo[a] == 0 : p.hi[a] == 8;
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
			q.tex = Studio_BlockTexture( b, ax == 2 ? ( neg ? 2 : 0 ) : 1 );
			out[n++] = q;
		}
	}
	return n;
}

const char *Studio_BlockSound( int b )
{
	static const char *const sounds[STU_LASTBLOCK + 1] = { "", "Dirt", "Dirt", "Concrete", "Concrete", "Wood", "Wood", "Metal", "Concrete", "Dirt", "Wood", "Dirt", "Concrete", "Tile", "Concrete", "Water", "Snow",
		"Wood", "Dirt", "Concrete", "Tile", "Tile", "Tile", "Dirt", "Dirt", "Metal", "Tile", "Dirt", "Wood", "Dirt", "Glass", "Tile" };
	static const char *const decor[STU_LASTDECOR - STU_FIRSTDECOR + 1] = { "Wood", "Metal", "Glass", "Wood", "Wood", "Wood", "Metal", "Dirt", "Dirt", "-", "-", "-", "-", "-", "Wood", "Metal", "-" };
	b = Studio_ShapeMaterial( b );
	if( Studio_IsBlock2( b )) return s_blocks2[b - STU_BLOCK2_FIRST].sound;
	if( Studio_Item( b ) >= 0 ) { const studioItem_t *i = Studio_ItemInfo( Studio_Item( b )); return i ? i->sound : "-"; }
	if( b >= STU_FIRSTDECOR && b <= STU_LASTDECOR ) return decor[b - STU_FIRSTDECOR];
	return b > 0 && b <= STU_LASTBLOCK ? sounds[b] : "-";
}

const char *Studio_BlockName( int b )
{
	b = Studio_ShapeMaterial( b );
	if( Studio_IsDevice( b )) return s_devName[Studio_DevIndex( b )];
	if( Studio_IsBlock2( b )) return s_blocks2[b - STU_BLOCK2_FIRST].name;
	if( Studio_Item( b ) >= 0 ) { const studioItem_t *i = Studio_ItemInfo( Studio_Item( b )); return i ? i->name : ""; }
	if( Studio_IsDecor( b )) return s_decor[b - STU_FIRSTDECOR].name;
	return ( b >= 0 && b <= STU_LASTBLOCK ) ? s_blocks[b].name : "";
}

int Studio_BlockTexture( int b, int side )
{
	if( Studio_IsMini( b )) b = Studio_MiniMain( b );
	if( Studio_IsDevice( b )) return STUT_DEV_CT + Studio_DevIndex( b );
	if( Studio_Item( b ) >= 0 ) { const studioItem_t *i = Studio_ItemInfo( Studio_Item( b )); return !i ? 0 : ( side == 1 ? i->side : i->top ); }
	if( Studio_IsDecor( b )) return side == 1 ? s_decor[b - STU_FIRSTDECOR].side : s_decor[b - STU_FIRSTDECOR].top;
	if( Studio_IsShape( b ))
	{
		b = Studio_ShapeMaterial( b );
		if( b == STU_GRASS && side == 1 ) return STUT_DIRT; // the grass border fits only whole blocks
	}
	if( Studio_IsBlock2( b )) { const studioBlock2_t &q = s_blocks2[b - STU_BLOCK2_FIRST]; return side == 0 ? q.top : ( side == 1 ? q.side : q.bottom ); }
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
				cells[Index( x, y, z )] = (studioCell_t)b;
}

// blocks of the same door in a row: number of them before and behind this one
static int Studio_DoorRun( const CStudioMap &m, int x, int y, int z, int a, int out[2] )
{
	const int b = m.Get( x, y, z );
	for( int s = 0; s < 2; s++ )
	{
		const int d = s ? 1 : -1;
		out[s] = 0;
		while( m.Get( x + ( a ? 0 : d * ( out[s] + 1 )), y + ( a ? d * ( out[s] + 1 ) : 0 ), z ) == b ) out[s]++;
	}
	return out[0] + out[1] + 1;
}

int CStudioMap::DoorAxis( int x, int y, int z ) const
{
	const int b = Get( x, y, z );
	int run[2];
	const int u = Studio_DoorRun( *this, x, y, z, 0, run ), v = Studio_DoorRun( *this, x, y, z, 1, run );
	if( u != v ) return v > u;
	// one block wide: between the walls
	int score = 0;
	while( Get( x, y, z - 1 ) == b ) z--;
	for( ; Get( x, y, z ) == b; z++ )
		score += Solid( x - 1, y, z ) + Solid( x + 1, y, z ) - Solid( x, y - 1, z ) - Solid( x, y + 1, z );
	return score < 0;
}

void CStudioMap::DoorRect( int x, int y, int z, int lo[3], int hi[3] ) const
{
	const int b = Get( x, y, z ), a = DoorAxis( x, y, z );
	int run[2], c[3] = { x, y, z };
	Studio_DoorRun( *this, x, y, z, a, run );
	lo[0] = x; lo[1] = y; lo[2] = z; hi[0] = x + 1; hi[1] = y + 1; hi[2] = z + 1;
	lo[a] = c[a] - run[0]; hi[a] = c[a] + run[1] + 1;
	// rows above and below that are as long as this one
	for( int d = -1; d <= 1; d += 2 )
		for( int k = z + d; Get( x, y, k ) == b && DoorAxis( x, y, k ) == a; k += d )
		{
			int r[2];
			Studio_DoorRun( *this, x, y, k, a, r );
			if( r[0] != run[0] || r[1] != run[1] ) break;
			if( d < 0 ) lo[2] = k; else hi[2] = k + 1;
		}
}

int CStudioMap::Model( int x, int y, int z ) const
{
	const int b = Get( x, y, z );
	if( b == STU_HIGHGRASS ) return b + ( Get( x, y, z + 1 ) == b ) * STU_JOIN; // below another one
	if( Studio_IsDoor( b ))
	{
		int lo[3], hi[3];
		DoorRect( x, y, z, lo, hi );
		const int a = DoorAxis( x, y, z ), at = a ? y : x, w = hi[a] - lo[a];
		int arms = a;
		if( z == std::min( lo[2] + 1, hi[2] - 1 )) // one wing, or two from 3 blocks on
		{
			if( w < 3 ) arms |= at == hi[a] - 1 ? 2 : 0;
			else arms |= ( at == lo[a] + w / 2 - 1 ? 2 : 0 ) | ( at == hi[a] - w / 2 ? 4 : 0 );
		}
		return b + arms * STU_JOIN;
	}
	if( !Studio_Joins( b )) return b;
	int arms = 0;
	for( int k = 0; k < 4; k++ )
	{
		const int n = Get( x + s_dirX[k], y + s_dirY[k], z );
		if( Studio_IsSolid( n ) || ( b == STU_WINDOW ? Studio_IsGlass( n ) : Studio_IsBars( b ) ? Studio_IsBars( n ) || n == STU_CAGEDOOR : n == STU_FENCE || n == STU_RAILING )) arms |= 1 << k;
	}
	if( Studio_IsBars( b ))
	{
		// only joined on one side: goes through to the other one, like a wall
		if( arms == 1 || arms == 4 ) arms = 5;
		if( arms == 2 || arms == 8 ) arms = 10;
		if( Get( x, y, z + 1 ) == b ) arms |= 16;
		if( Get( x, y, z - 1 ) == b ) arms |= 32;
	}
	return b + arms * STU_JOIN;
}

void CStudioMap::Turn( int mirror, int turn )
{
	turn &= 3;
	const int nx = ( turn & 1 ) ? sy : sx, ny = ( turn & 1 ) ? sx : sy;
	std::vector<studioCell_t> out( cells.size(), STU_AIR );
	std::map<int, int> known;
	for( int z = 0; z < sz; z++ ) for( int y = 0; y < sy; y++ ) for( int x = 0; x < sx; x++ )
	{
		const int b = cells[Index( x, y, z )];
		if( !b ) continue;
		std::map<int, int>::const_iterator i = known.find( b );
		const int to = i != known.end() ? i->second : ( known[b] = Studio_Transform( b, turn, mirror ));
		int px = x, py = y;
		for( int k = 0, w = sy; k < turn; k++, w = w == sy ? sx : sy ) { const int t = px; px = w - 1 - py; py = t; }
		if( mirror & 1 ) px = nx - 1 - px;
		if( mirror & 2 ) py = ny - 1 - py;
		out[(( mirror & 4 ? sz - 1 - z : z ) * ny + py ) * nx + px] = (studioCell_t)to;
	}
	sx = nx; sy = ny;
	cells.swap( out );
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

// height of the hills at a place counted from the first corner of the map
static int Studio_HillHeight( int x, int y )
{
	return std::max( 1, 4 + (int)floorf( 1.7f * sinf( x * 0.31f ) + 1.7f * cosf( y * 0.27f ) + 1.1f * sinf(( x + y ) * 0.13f ))); // no holes in the ground
}

// One column of new land of an endless map. The same place always looks the same, so land that was
// not changed can be found (and left out) again
static void Studio_Land( const CStudioMap &m, const std::vector<studioCell_t> &edge, int x, int y, studioCell_t *out )
{
	for( int z = 0; z < m.sz; z++ ) out[z] = STU_AIR;
	x -= m.grown[0]; y -= m.grown[1];
	switch( m.ground )
	{
	case STU_GROUND_GRASS: out[0] = out[1] = STU_DIRT; out[2] = STU_GRASS; break;
	case STU_GROUND_DESERT: out[0] = out[1] = STU_SANDSTONE; out[2] = STU_SAND; break;
	case STU_GROUND_ISLAND: out[0] = STU_SAND; out[1] = out[2] = STU_WATER; break;
	case STU_GROUND_HILLS:
	{
		const int n = Clamp( Studio_HillHeight( x, y ), 1, m.sz - 6 );
		for( int z = 0; z < n - 1; z++ ) out[z] = STU_DIRT;
		out[n - 1] = STU_GRASS;
		// at most one tree in every square of 14 x 14, with all its leaves inside
		const int cell = 14, cx = (int)floorf( x / (float)cell ), cy = (int)floorf( y / (float)cell );
		uint32_t r = (uint32_t)cx * 73856093u ^ (uint32_t)cy * 19349663u;
		r = ( r ^ r >> 13 ) * 1274126177u; r ^= r >> 16;
		if( r % 4 == 0 ) break;
		const int tx = cx * cell + 3 + ( r >> 4 ) % 8, ty = cy * cell + 3 + ( r >> 9 ) % 8;
		const int d = std::max( abs( x - tx ), abs( y - ty )), h = Clamp( Studio_HillHeight( tx, ty ), 1, m.sz - 6 );
		for( int z = h; z < std::min( h + 6, m.sz ); z++ )
		{
			if( out[z] ) continue;
			if( !d && z < h + 5 ) out[z] = STU_LOG;
			else if( z >= h + 3 && d <= ( z < h + 5 ? 2 : 1 )) out[z] = STU_LEAVES;
		}
		break;
	}
	case STU_GROUND_FORT:
		for( int z = 0; z < 8; z++ ) out[z] = STU_DIRT;
		out[8] = STU_GRASS;
		break;
	default:
		for( int z = 0; z < m.sz && z < (int)edge.size(); z++ ) out[z] = edge[z];
	}
}

// the column that is seen most often along the sides of the map
static std::vector<studioCell_t> Studio_EdgeColumn( const CStudioMap &m )
{
	std::map<std::vector<studioCell_t>, int> count;
	std::vector<studioCell_t> best, c( m.sz );
	if( m.ground != STU_GROUND_EDGE ) return best;
	int most = 0;
	for( int y = 0; y < m.sy; y++ ) for( int x = 0; x < m.sx; x += ( y && y < m.sy - 1 ) ? m.sx - 1 : 1 )
	{
		for( int z = 0; z < m.sz; z++ )
		{
			c[z] = (studioCell_t)m.Get( x, y, z );
			if( Studio_IsDevice( c[z] ) || Studio_IsDecor( c[z] )) c[z] = STU_AIR;
		}
		const int n = ++count[c];
		if( n > most ) { most = n; best = c; }
	}
	return best;
}

bool CStudioMap::Grow( int side )
{
	if( side == GROW_UP )
	{
		if( sz >= STU_MAXZ ) return false;
		sz = std::min( sz + 8, STU_MAXZ );
		cells.resize( (size_t)sx * sy * sz, STU_AIR ); // the lower layers stay where they are
		return true;
	}
	const int a = side / 2, old[2] = { sx, sy };
	if( old[a] + STU_GROW > MaxSize( )) return false;
	const std::vector<studioCell_t> edge = Studio_EdgeColumn( *this );
	int shift[2] = { 0, 0 };
	if( !( side & 1 )) { shift[a] = STU_GROW; grown[a] += STU_GROW; }
	const std::vector<studioCell_t> from = cells;
	( a ? sy : sx ) += STU_GROW;
	cells.assign( (size_t)sx * sy * sz, STU_AIR );
	for( int z = 0; z < sz; z++ ) for( int y = 0; y < old[1]; y++ )
	{
		const studioCell_t *p = &from[(size_t)( z * old[1] + y ) * old[0]];
		std::copy( p, p + old[0], cells.begin() + Index( shift[0], y + shift[1], z ));
	}
	int lo[2] = { 0, 0 }, hi[2] = { sx, sy };
	if( side & 1 ) lo[a] = old[a]; else hi[a] = STU_GROW;
	std::vector<studioCell_t> col( sz );
	for( int y = lo[1]; y < hi[1]; y++ ) for( int x = lo[0]; x < hi[0]; x++ )
	{
		Studio_Land( *this, edge, x, y, &col[0] );
		for( int z = 0; z < sz; z++ ) cells[Index( x, y, z )] = col[z];
	}
	return true;
}

void CStudioMap::Trim( void )
{
	if( !endless ) return;
	const int least = 64;
	const std::vector<studioCell_t> edge = Studio_EdgeColumn( *this );
	std::vector<studioCell_t> col( sz );
	int lo[2] = { 0, 0 }, hi[2] = { sx, sy };
	for( int side = 0; side < 4; side++ )
	{
		const int a = side / 2;
		for( int strips = 0; ; strips++ )
		{
			// one unchanged strip is kept around what was built
			int l[2] = { 0, 0 }, h[2] = { sx, sy };
			if( side & 1 ) { h[a] = hi[a] - strips * STU_GROW; l[a] = h[a] - STU_GROW; }
			else { l[a] = lo[a] + strips * STU_GROW; h[a] = l[a] + STU_GROW; }
			bool same = l[a] >= lo[a] && h[a] <= hi[a];
			for( int y = l[1]; y < h[1] && same; y++ ) for( int x = l[0]; x < h[0] && same; x++ )
			{
				Studio_Land( *this, edge, x, y, &col[0] );
				for( int z = 0; z < sz && same; z++ ) same = cells[Index( x, y, z )] == col[z];
			}
			if( same ) continue;
			int off = std::max( strips - 1, 0 ) * STU_GROW;
			while( off > 0 && hi[a] - lo[a] - off < least ) off -= STU_GROW;
			if( side & 1 ) hi[a] -= off; else lo[a] += off;
			break;
		}
	}
	int top = 0;
	for( int z = sz - 1; z >= 0 && !top; z-- )
		for( int i = Index( 0, 0, z ); i < Index( 0, 0, z ) + sx * sy; i++ ) if( cells[i] ) { top = z + 1; break; }
	const int nz = Clamp(( top + 7 + 7 ) & ~7, std::min( sz, STU_HEIGHT ), sz ), nx = hi[0] - lo[0], ny = hi[1] - lo[1];
	if( nx == sx && ny == sy && nz == sz ) return;
	std::vector<studioCell_t> c;
	c.reserve( (size_t)nx * ny * nz );
	for( int z = 0; z < nz; z++ ) for( int y = lo[1]; y < hi[1]; y++ )
		c.insert( c.end(), cells.begin() + Index( lo[0], y, z ), cells.begin() + Index( lo[0], y, z ) + nx );
	cells.swap( c );
	sx = nx; sy = ny; sz = nz;
	grown[0] -= lo[0]; grown[1] -= lo[1];
}

void CStudioMap::Create( int size, int groundType, int skyType, int blockUnit )
{
	endless = size <= 0; // starts with a middle-sized map
	if( endless ) size = 64;
	ground = Clamp( groundType, 0, STU_GROUND_COUNT - 1 );
	grown[0] = grown[1] = 0;
	unit = blockUnit == STU_LARGE ? STU_LARGE : STU_SMALL;
	if( ground == STU_GROUND_FORT && size < 48 ) size = 48;
	size = Clamp( size & ~1, 16, MaxSize( ));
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
			h[y * sx + x] = Studio_HillHeight( x, y );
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
// version 1: blocks of 40 units, no shapes; version 2: the block size is in the high byte of the sky;
// version 3: length and name of the sky box before the cells
// version 4: like 3 (the name can be empty), then the divided blocks: number, 8 parts each; cells have two bytes
// version 6: like 5, for all maps with newer blocks: before the kind of land one byte tells if the map is endless; the
//            parts of the divided blocks have two bytes, and these blocks start at STU_MINI_FIRST
// version 5: like 4, for endless maps: kind of the new land and the blocks added so far (2 x 4 bytes) after the name
// ---------------------------------------------------------------------------
#define STU_FILE_VERSION 6

static void PutLE( bytes_t &b, uint32_t v, int n ) { for( int i = 0; i < n; i++ ) b.push_back( (uint8_t)( v >> ( i * 8 ))); }
static uint32_t GetLE( const uint8_t *p, int n ) { uint32_t v = 0; for( int i = 0; i < n; i++ ) v |= (uint32_t)p[i] << ( i * 8 ); return v; }

void CStudioMap::Save( bytes_t &out ) const
{
	// the divided blocks of this map get their own numbers in the file
	std::map<int, int> mini;
	std::vector<int> list;
	bool more = false, newest = false;
	for( size_t i = 0; i < cells.size(); i++ )
	{
		const int b = cells[i];
		newest |= b == STU_DEV_RANDOM || ( b >= STU_BLOCK2_FIRST && !Studio_IsMini( b ));
		more |= b > STU_REED && b < STU_SHAPE_FIRST; // not known in older versions
		if( Studio_IsMini( b ) && mini.insert( std::make_pair( b, (int)list.size( ))).second ) list.push_back( b );
	}
	for( size_t i = 0; i < list.size() && !newest; i++ )
	{
		studioPart_t part[8];
		Studio_MiniParts( list[i], part );
		for( int k = 0; k < 8; k++ ) newest |= part[k] >= STU_BLOCK2_FIRST;
	}
	newest |= list.size() > 65535 - STU_MINI_FIRST;
	more |= !list.empty() || endless || newest;
	const int first = newest ? (int)STU_MINI_FIRST : (int)STU_MINI_FILE4; // number of the first divided block in the file
	out.clear();
	out.push_back( 'X' ); out.push_back( 'S' ); out.push_back( 'T' ); out.push_back( 'U' );
	PutLE( out, newest ? 6 : endless ? 5 : more ? 4 : ( skyName.empty() ? 2 : 3 ), 4 ); // a map without the new part can still be opened by older versions
	PutLE( out, sx, 2 ); PutLE( out, sy, 2 ); PutLE( out, sz, 2 ); PutLE( out, sky | unit << 8, 2 );
	PutLE( out, NumBlocks(), 4 );
	std::string t = title.substr( 0, 63 );
	PutLE( out, (uint32_t)t.size(), 4 );
	out.insert( out.end(), t.begin(), t.end( ));
	if( more || !skyName.empty( ))
	{
		const std::string s = skyName.substr( 0, 31 );
		out.push_back( (uint8_t)s.size( ));
		out.insert( out.end(), s.begin(), s.end( ));
	}
	if( newest ) PutLE( out, endless, 1 );
	if( endless || newest )
	{
		PutLE( out, ground, 1 );
		PutLE( out, grown[0], 4 ); PutLE( out, grown[1], 4 );
	}
	if( more )
	{
		PutLE( out, (uint32_t)list.size(), 2 );
		for( size_t i = 0; i < list.size(); i++ )
		{
			studioPart_t part[8];
			Studio_MiniParts( list[i], part );
			for( int k = 0; k < 8; k++ ) PutLE( out, part[k], newest ? 2 : 1 );
		}
	}
	for( size_t i = 0; i < cells.size( ); )
	{
		size_t e = i + 1;
		while( e < cells.size() && cells[e] == cells[i] && e - i < 255 ) e++;
		out.push_back( (uint8_t)( e - i ));
		if( more ) PutLE( out, Studio_IsMini( cells[i] ) ? first + mini[cells[i]] : cells[i], 2 );
		else out.push_back( (uint8_t)cells[i] );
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
	if( x < 4 || y < 4 || z < 4 || x > STU_MAXXY || y > STU_MAXXY || z > STU_MAXZ || ( x & 1 ) || ( y & 1 )) return false;
	int at = 24 + (int)t.size();
	std::string box;
	if( GetLE( d + 4, 4 ) >= 3 )
	{
		if( at >= len || at + 1 + d[at] > len || d[at] > 31 ) return false;
		box.assign( (const char *)d + at + 1, d[at] );
		at += 1 + d[at];
		// a file name, also written into the level
		for( size_t i = 0; i < box.size(); i++ )
			if( (uint8_t)box[i] <= 32 || strchr( "\"\\/:;*?", box[i] )) { box.clear(); break; }
	}
	int land = STU_GROUND_EDGE, added[2] = { 0, 0 };
	const int version = GetLE( d + 4, 4 );
	bool grows = version == 5;
	if( version >= 6 )
	{
		if( at >= len ) return false;
		grows = d[at++] != 0;
	}
	if( version >= 5 )
	{
		if( at + 9 > len ) return false;
		if( d[at] < STU_GROUND_COUNT ) land = d[at];
		// a damaged file must not lead to huge numbers
		for( int i = 0; i < 2; i++ ) added[i] = Clamp( (int)GetLE( d + at + 1 + i * 4, 4 ), -100000, 100000 );
		at += 9;
	}
	const int wide = version >= 4 ? 2 : 1, partWide = version >= 6 ? 2 : 1; // bytes of a cell, of a small block
	const int first = version >= 6 ? (int)STU_MINI_FIRST : (int)STU_MINI_FILE4;
	std::vector<int> mini;
	if( wide == 2 )
	{
		if( at + 2 > len ) return false;
		const int num = GetLE( d + at, 2 );
		at += 2;
		if( num > 65535 - first || at + num * 8 * partWide > len ) return false;
		for( int i = 0; i < num; i++ )
		{
			studioPart_t part[8];
			for( int k = 0; k < 8; k++, at += partWide )
			{
				part[k] = (studioPart_t)GetLE( d + at, partWide );
				if( !Studio_IsValid( part[k] )) part[k] = STU_AIR;
			}
			mini.push_back( std::max( Studio_MiniCell( part ), 0 ));
		}
	}
	std::vector<studioCell_t> c;
	c.reserve( x * y * z );
	for( int i = at; i + wide < len; i += 1 + wide )
	{
		if( c.size() + d[i] > (size_t)( x * y * z )) return false;
		int b = GetLE( d + i + 1, wide );
		if( b >= first ) b = b - first < (int)mini.size() ? mini[b - first] : (int)STU_AIR;
		else if( !Studio_IsValid( b )) b = STU_AIR;
		c.insert( c.end(), d[i], (studioCell_t)b );
	}
	if( c.size() != (size_t)( x * y * z )) return false; // cut file
	endless = grows; ground = land; grown[0] = added[0]; grown[1] = added[1];
	title = t; skyName = box; sx = x; sy = y; sz = z;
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
static bool Studio_RayShape( int model, const float org[3], const float dir[3], float &dist, int &axis, int &side, float n[3], int &tex, bool &fine )
{
	studioPiece_t pc[STU_PIECES];
	const int b = model % STU_JOIN, num = Studio_ShapePieces( model, pc );
	bool found = false;
	for( int i = 0; i < num; i++ )
	{
		float t0 = -1e30f, t1 = 1e30f;
		int best = -1;
		for( int k = 0; k < 7 + pc[i].cuts; k++ )
		{
			float d, v; // distance in front of the plane, speed away from it
			if( k > 6 )
			{
				const studioCut_t &c = pc[i].cut[k - 7];
				d = -c.d * 0.125f; v = 0;
				for( int a = 0; a < 3; a++ ) { d += c.n[a] * org[a]; v += c.n[a] * dir[a]; }
			}
			else if( k == 6 )
			{
				if( !pc[i].n[2] ) continue;
				d = v = 0;
				for( int a = 0; a < 3; a++ ) { d += pc[i].n[a] * org[a]; v += pc[i].n[a] * dir[a]; }
				d -= pc[i].d * 0.125f;
			}
			else
			{
				const int a = k / 2;
				if( k & 1 ) { d = pc[i].lo[a] * 0.125f - org[a]; v = -dir[a]; }
				else { d = org[a] - pc[i].hi[a] * 0.125f; v = dir[a]; }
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
		else if( best > 6 )
		{
			const studioCut_t &c = pc[i].cut[best - 7];
			const float l = sqrtf( (float)( c.n[0] * c.n[0] + c.n[1] * c.n[1] + c.n[2] * c.n[2] ));
			for( int a = 0; a < 3; a++ ) n[a] = c.n[a] / l;
			axis = Studio_MainAxis( c.n ); side = c.n[axis] < 0 ? -1 : 1;
		}
		else { axis = best / 2; side = ( best & 1 ) ? -1 : 1; n[axis] = (float)side; }
		tex = Studio_PieceTexture( b, pc[i], best < 6 ? axis : -1, axis == 2 ? ( side > 0 ? 0 : 2 ) : 1 );
		fine = pc[i].fine;
	}
	return found;
}

// ray against the two crossed pictures of a plant; org from the corner of the cell
static int Studio_PlantTexture( int model ) { return model > STU_JOIN ? (int)STUT_HIGHSTEM : Studio_BlockTexture( model, 1 ); }

static bool Studio_RayPlant( int model, const float org[3], const float dir[3], float &dist )
{
	const int tex = Studio_PlantTexture( model );
	bool found = false;
	for( int k = 0; k < 2; k++ )
	{
		const float s = k ? -1.0f : 1.0f, v = dir[0] + s * dir[1];
		if( fabsf( v ) < 1e-6f ) continue;
		const float t = (( k ? 0.0f : 1.0f ) - org[0] - s * org[1] ) / v;
		if( t < 1e-5f || t >= dist ) continue;
		const float y = org[1] + dir[1] * t, z = org[2] + dir[2] * t;
		if( y < 0 || y >= 1 || z < 0 || z >= 1 || Studio_Texel( tex, y, 1.0f - z )[3] < 128 ) continue;
		dist = t;
		found = true;
	}
	return found;
}

bool CStudioMap::Ray( const float org[3], const float dir[3], float maxDist, studioHit_t &hit, bool dev, bool water, bool clear ) const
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
	hit.fine = false;
	for( ;; )
	{
		if( Inside( c[0], c[1], c[2] ))
		{
			int b = cells[Index( c[0], c[1], c[2] )];
			if( b && ( Studio_IsSolid( b ) || ( dev && ( Studio_IsDevice( b ) || ( clear && Studio_IsPlant( b )))) || ( water && b == STU_WATER ) || ( clear && b == STU_GLASS )))
			{
				hit.cell[0] = c[0]; hit.cell[1] = c[1]; hit.cell[2] = c[2];
				hit.axis = axis; hit.dir = -step[axis]; hit.dist = t;
				hit.n[0] = hit.n[1] = hit.n[2] = 0;
				hit.n[axis] = (float)hit.dir;
				hit.tex = Studio_BlockTexture( b, axis == 2 ? ( hit.dir > 0 ? 0 : 2 ) : 1 );
				return true;
			}
			if( clear && Studio_IsPlant( b ))
			{
				const float o[3] = { org[0] - c[0], org[1] - c[1], org[2] - c[2] };
				float dist = maxDist;
				const int model = Model( c[0], c[1], c[2] );
				if( Studio_RayPlant( model, o, dir, dist ))
				{
					hit.cell[0] = c[0]; hit.cell[1] = c[1]; hit.cell[2] = c[2];
					hit.axis = 0; hit.dir = 1; hit.dist = dist;
					hit.n[0] = hit.n[1] = 0; hit.n[2] = 1; // light as on the ground
					hit.tex = Studio_PlantTexture( model );
					return true;
				}
			}
			if( Studio_IsSheet( b ) && clear )
			{
				// flat picture: through its holes, but the whole cell side when a place for a block is looked for
				const float o[3] = { org[0] - c[0], org[1] - c[1], org[2] - c[2] };
				studioQuad_t quads[5];
				const int num = Studio_ShapeQuads( Model( c[0], c[1], c[2] ), quads );
				float best = maxDist;
				for( int i = 0; i < num; i++ )
				{
					const studioQuad_t &q = quads[i];
					const int a = q.axis, u = 1 - a;
					if( fabsf( dir[a] ) < 1e-6f ) continue;
					const float d = ( q.p[0][a] - o[a] ) / dir[a], pu = o[u] + dir[u] * d, pz = o[2] + dir[2] * d;
					if( d < 1e-5f || d >= best || pu < q.p[0][u] || pu >= q.p[1][u] || pz < 0 || pz >= 1 ) continue;
					if( !dev && Studio_Texel( q.tex, pu, -pz )[3] < 128 ) continue;
					best = d;
					hit.axis = a; hit.dir = dir[a] > 0 ? -1 : 1; hit.tex = q.tex;
					hit.n[0] = hit.n[1] = hit.n[2] = 0; hit.n[a] = (float)hit.dir;
				}
				if( best < maxDist )
				{
					hit.cell[0] = c[0]; hit.cell[1] = c[1]; hit.cell[2] = c[2];
					hit.dist = best;
					return true;
				}
			}
			if( Studio_IsModel( b ) || ( clear && ( b == STU_WINDOW || Studio_IsDoor( b ))))
			{
				const float o[3] = { org[0] - c[0], org[1] - c[1], org[2] - c[2] };
				float dist = maxDist;
				if( Studio_RayShape( Model( c[0], c[1], c[2] ), o, dir, dist, hit.axis, hit.dir, hit.n, hit.tex, hit.fine ))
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
#define STU_SPOT_HIGH  8    // free blocks below a white lamp that make it a spotlight
#define STU_SPOT_WIDE  1.7f // square of the widest slope of its light
// 6 sides (axis * 2 + negative), 4 slopes 1:1, 4 slopes 1:2 (by direction), then the sides of round blocks and
// everything upside down
#define STU_NORMALS1 14
static const std::vector<std::array<int, 3> > &Studio_Normals( void )
{
	static std::vector<std::array<int, 3> > list;
	if( !list.empty( )) return list;
	std::vector<std::array<int, 3> > l;
	const auto add = [&l]( int x, int y, int z ) {
		const std::array<int, 3> n = { { x, y, z } };
		if( std::find( l.begin(), l.end(), n ) == l.end( )) l.push_back( n );
	};
	for( int f = 0; f < 6; f++ ) { int n[3] = { 0, 0, 0 }; n[f / 2] = ( f & 1 ) ? -1 : 1; add( n[0], n[1], n[2] ); }
	for( int f = 0; f < 8; f++ ) add( -s_dirX[f & 3], -s_dirY[f & 3], f < 4 ? 1 : 2 );
	static const int pair[5][2] = { { 1, 1 }, { 1, 2 }, { 2, 1 }, { 1, 4 }, { 4, 1 } };
	for( int a = 0; a < 3; a++ ) for( int k = 0; k < 5; k++ ) for( int i = 0; i < 4; i++ )
	{
		int n[3] = { 0, 0, 0 };
		n[a == 0 ? 1 : 0] = ( i & 1 ) ? -pair[k][0] : pair[k][0];
		n[a == 2 ? 1 : 2] = ( i & 2 ) ? -pair[k][1] : pair[k][1];
		add( n[0], n[1], n[2] );
	}
	list.swap( l );
	return list;
}
static int Studio_NormalIndex( const int n[3] )
{
	const std::vector<std::array<int, 3> > &l = Studio_Normals();
	for( size_t i = 0; i < l.size(); i++ ) if( l[i][0] == n[0] && l[i][1] == n[1] && l[i][2] == n[2] ) return (int)i;
	return 4;
}
#define STU_NORMALS 72

struct stuLight_t
{
	const CStudioMap &m;
	stuSun_t sun;
	float normal[STU_NORMALS][3], tangent[STU_NORMALS][2][3];
	float rays[STU_NORMALS][STU_AO_RAYS][3]; // cosine weighted, one set per normal
	struct lamp_t { int cell[3]; float p[3]; int kind; float power; }; // kind: see LampKind
	static int LampKind( int b ) { return b == STU_LAMP ? 0 : b == STU_NEON ? 1 : b == STU_NEONPINK ? 3 : b == STU_NEONBLUE ? 4 : Studio_Item( b ) == STU_I_STREETLAMP ? 5 : 2; }
	std::vector<lamp_t> lamps;
	// a white lamp high above the ground also lights what is below it, like a spotlight (several next to each other: one)
	struct spot_t { float p[3]; };
	std::vector<spot_t> spots;
	void AddSpot( int x, int y, int z )
	{
		if( m.Get( x - 1, y, z ) == STU_NEON || m.Get( x, y - 1, z ) == STU_NEON || m.Get( x, y, z - 1 ) == STU_NEON ) return;
		int w = 1, d = 1;
		while( m.Get( x + w, y, z ) == STU_NEON ) w++;
		while( m.Get( x, y + d, z ) == STU_NEON ) d++;
		for( int k = 1; k <= STU_SPOT_HIGH; k++ ) if( z - k < 0 || m.Blocked( x, y, z - k )) return;
		const spot_t s = { { x + w * 0.5f, y + d * 0.5f, z - 0.05f } };
		spots.push_back( s );
	}

	explicit stuLight_t( const CStudioMap &map ) : m( map ), sun( Studio_Sun( map.sky ))
	{
		memset( normal, 0, sizeof( normal )); memset( tangent, 0, sizeof( tangent ));
		for( int f = 0; f < STU_NORMALS; f++ )
		{
			float *n = normal[f], *u = tangent[f][0], *v = tangent[f][1];
			if( f >= STU_NORMALS1 )
			{
				if( f >= (int)Studio_Normals().size( )) break;
				const std::array<int, 3> &q = Studio_Normals()[f];
				const float l = sqrtf( (float)( q[0] * q[0] + q[1] * q[1] + q[2] * q[2] ));
				for( int k = 0; k < 3; k++ ) n[k] = q[k] / l;
				int k0 = 0; // axis that the normal has nothing of
				while( q[k0] ) k0++;
				u[k0] = 1.0f;
				for( int k = 0; k < 3; k++ ) v[k] = n[( k + 1 ) % 3] * u[( k + 2 ) % 3] - n[( k + 2 ) % 3] * u[( k + 1 ) % 3];
			}
			else if( f < 6 )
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
		{
			const int b = m.cells[m.Index( x, y, z )];
			lamp_t l = { { x, y, z }, { x + 0.5f, y + 0.5f, z + 0.5f }, LampKind( b ), 1.0f };
			if( Studio_IsLight( b )) lamps.push_back( l );
			if( b == STU_NEON ) AddSpot( x, y, z );
			if( !Studio_IsMini( b )) continue;
			// small lamps, those of one block together
			studioPart_t part[8];
			Studio_MiniParts( b, part );
			float p[3] = { 0, 0, 0 };
			int n = 0;
			for( int i = 0; i < 8; i++ )
			{
				if( !Studio_IsLight( part[i] )) continue;
				l.kind = LampKind( part[i] );
				p[0] += x + 0.25f + ( i & 1 ) * 0.5f; p[1] += y + 0.25f + ( i >> 1 & 1 ) * 0.5f; p[2] += z + 0.25f + ( i >> 2 ) * 0.5f;
				n++;
			}
			if( !n ) continue;
			for( int k = 0; k < 3; k++ ) l.p[k] = p[k] / n;
			l.power = std::min( 0.55f + 0.1f * n, 1.0f );
			lamps.push_back( l );
		}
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
			const lamp_t &l = lamps[( *nearLamps )[i]];
			float d[3] = { l.p[0] - p[0], l.p[1] - p[1], l.p[2] - p[2] };
			float len = sqrtf( d[0] * d[0] + d[1] * d[1] + d[2] * d[2] );
			if( len > STU_LAMP_RANGE || len < 0.01f ) continue;
			for( int k = 0; k < 3; k++ ) d[k] /= len;
			float w = d[0] * n[0] + d[1] * n[1] + d[2] * n[2];
			if( w <= 0.0f ) continue;
			if( !m.Ray( p, d, len + 1.0f, h ) || h.cell[0] != l.cell[0] || h.cell[1] != l.cell[1] || h.cell[2] != l.cell[2] ) continue;
			float f = 1.0f - len / STU_LAMP_RANGE;
			w = ( w * 0.7f + 0.3f ) * f * f * l.power;
			static const float color[6][3] = { { 210, 180, 120 }, { 150, 190, 215 }, { 170, 120, 62 }, { 215, 70, 160 }, { 60, 130, 230 }, { 220, 190, 130 } }; // lamp, neon lamp, lantern, pink, blue, street lamp
			for( int k = 0; k < 3; k++ ) c[k] += color[l.kind][k] * w;
		}
		for( size_t i = 0; i < spots.size(); i++ )
		{
			float d[3];
			for( int k = 0; k < 3; k++ ) d[k] = spots[i].p[k] - p[k];
			if( d[2] < 0.5f ) continue;
			const float side2 = ( d[0] * d[0] + d[1] * d[1] ) / ( d[2] * d[2] ), wide = 1.0f - side2 / STU_SPOT_WIDE;
			if( wide <= 0.0f ) continue;
			const float len = sqrtf( d[0] * d[0] + d[1] * d[1] + d[2] * d[2] );
			for( int k = 0; k < 3; k++ ) d[k] /= len;
			const float w = ( d[0] * n[0] + d[1] * n[1] + d[2] * n[2] ) * 0.8f + 0.2f;
			if( w <= 0.0f || m.Ray( p, d, len - 0.1f, h )) continue;
			const float f = w * wide * wide / ( 1.0f + len * len / 700.0f );
			static const float color[3] = { 62, 59, 54 };
			for( int k = 0; k < 3; k++ ) c[k] += color[k] * f;
		}
		for( int k = 0; k < 3; k++ ) out[k] = (uint8_t)Clamp( (int)( c[k] + 0.5f ), 6, 255 );
	}
};

// ---------------------------------------------------------------------------
// pictures
// ---------------------------------------------------------------------------
void CStudioMap::Render( uint8_t *rgba, int w, int h, const float org[3], float yaw, float pitch, float fov, int row0, int row1 ) const
{
	const float d2r = 3.14159265f / 180.0f;
	const float cy = cosf( yaw * d2r ), syw = sinf( yaw * d2r ), cp = cosf( pitch * d2r ), sp = sinf( pitch * d2r );
	const float f[3] = { cp * cy, cp * syw, sp }, r[3] = { syw, -cy, 0 }, u[3] = { -sp * cy, -sp * syw, cp };
	const float tx = tanf( fov * 0.5f * d2r ), ty = tx * h / w;
	const stuSun_t sun = Studio_Sun( sky );
	Studio_TextureRGBA( 0 );
	if( row1 < 0 || row1 > h ) row1 = h;

	for( int y = row0; y < row1; y++ ) for( int x = 0; x < w; x++ )
	{
		float a = (( x + 0.5f ) / w * 2 - 1 ) * tx, b = ( 1 - ( y + 0.5f ) / h * 2 ) * ty, d[3];
		for( int k = 0; k < 3; k++ ) d[k] = f[k] + r[k] * a + u[k] * b;
		float l = sqrtf( d[0] * d[0] + d[1] * d[1] + d[2] * d[2] );
		for( int k = 0; k < 3; k++ ) d[k] /= l;

		uint8_t *o = rgba + ( y * w + x ) * 4;
		float skyT = Clamp( d[2] * 2.2f + 0.25f, 0.0f, 1.0f ), skyc[3], sum[3] = { 0, 0, 0 }, left = 1.0f, from = 0;
		for( int k = 0; k < 3; k++ ) skyc[k] = sun.skyLow[k] + ( sun.skyTop[k] - sun.skyLow[k] ) * skyT;
		o[3] = 255;

		// glass and water let a part of the light through
		int last[3] = { -1, -1, -1 };
		for( int layer = 0; layer < 12 && left > 0.03f; layer++ )
		{
			float p[3];
			for( int k = 0; k < 3; k++ ) p[k] = org[k] + d[k] * from;
			studioHit_t hit;
			if( !Ray( p, d, 300.0f - from, hit, false, last[0] != -2, true )) { for( int k = 0; k < 3; k++ ) sum[k] += skyc[k] * left; left = 0; break; }
			for( int k = 0; k < 3; k++ ) p[k] += d[k] * hit.dist;
			from += hit.dist;
			const int b = Get( hit.cell[0], hit.cell[1], hit.cell[2] );
			const bool glass = Studio_IsGlass( b ), water = b == STU_WATER;
			if( glass )
			{
				// go on behind this cell
				float out = 1e30f;
				for( int k = 0; k < 3; k++ ) if( fabsf( d[k] ) > 1e-6f ) out = std::min( out, ( hit.cell[k] + ( d[k] > 0 ? 1 : 0 ) - p[k] ) / d[k] );
				from += std::max( out, 0.0f ) + 0.0005f;
				if( b == STU_GLASS && last[0] >= 0 && b == Get( last[0], last[1], last[2] ) && abs( last[0] - hit.cell[0] ) + abs( last[1] - hit.cell[1] ) + abs( last[2] - hit.cell[2] ) == 1 )
				{
					memcpy( last, hit.cell, sizeof( last ));
					continue; // the same piece of glass
				}
			}
			if( last[0] != -2 ) memcpy( last, hit.cell, sizeof( last ));

			float nl = sun.dir[0] * hit.n[0] + sun.dir[1] * hit.n[1] + sun.dir[2] * hit.n[2], sh = 0;
			if( nl > 0 )
			{
				float q[3];
				for( int k = 0; k < 3; k++ ) q[k] = p[k] + hit.n[k] * 0.02f;
				studioHit_t h2;
				if( !Ray( q, sun.dir, 200.0f, h2 )) sh = nl;
			}
			const float zoom = hit.fine ? 2.0f : 1.0f;
			const uint8_t *tc = Studio_Texel( hit.tex, ( hit.axis == 0 ? p[1] : p[0] ) * zoom, ( hit.axis == 2 ? -p[1] : -p[2] ) * zoom );
			const float amb = hit.axis == 2 ? ( hit.dir > 0 ? 1.0f : 0.5f ) : ( hit.axis == 0 ? 0.85f : 0.72f );
			const float fog = Clamp(( from - 30 ) / 120.0f, 0.0f, 0.5f ), part = left * ( glass ? 0.3f : ( water ? 0.65f : 1.0f ));
			for( int k = 0; k < 3; k++ )
			{
				const float lm = ( Studio_IsLight( b ) && Studio_Item( b ) < 0 ) || ( hit.tex != STUT_LANTERN && Studio_IsLightTexture( hit.tex )) ? 1.2f : ( sun.ambient[k] * amb + sun.sun[k] * sh ) / 190.0f;
				sum[k] += ( std::min( tc[k] * lm, 255.0f ) * ( 1 - fog ) + skyc[k] * fog ) * part;
			}
			left -= part;
			if( water ) last[0] = -2; // the ground below
		}
		for( int k = 0; k < 3; k++ ) o[k] = (uint8_t)Clamp( sum[k] + skyc[k] * left, 0.0f, 255.0f );
	}
}

void CStudioMap::RenderOverview( uint8_t *rgba, int w, int h, int row0, int row1 ) const
{
	// from a corner, above the ground and the walls next to it
	float org[3] = { sx * 0.07f, sy * 0.03f, 0 };
	int top = 0;
	for( int z = sz - 1; z > 0 && !top; z-- )
		for( int y = 0; y < sy / 5 && !top; y++ ) for( int x = 0; x < sx / 5; x++ )
			if( Get( x, y, z )) { top = z; break; }
	org[2] = std::max( (float)top + 4.0f, sx * 0.34f );
	Render( rgba, w, h, org, 47.0f, -25.0f, 78.0f, row0, row1 );
}

void Studio_RenderIcon( int block, uint8_t *rgba, int size )
{
	Studio_TextureRGBA( 0 );
	memset( rgba, 0, size * size * 4 );
	const float c = size * 0.5f, a = size * 0.43f, b = a * 0.5f, hh = size * 0.46f, y0 = size * 0.05f;
	const int SS = 3;
	const bool flat = Studio_IsDevice( block ) || Studio_IsPlant( block );
	const bool shape = Studio_IsShape( block ) || ( Studio_IsDecor( block ) && !flat );
	const int alpha = Studio_IsGlass( block ) ? 170 : 255;
	CStudioMap one; // shapes: rays against a map of one block, same view as the whole blocks
	if( shape )
	{
		one.sx = one.sy = one.sz = 1;
		one.cells.assign( 1, (studioCell_t)block );
	}

	for( int y = 0; y < size; y++ ) for( int x = 0; x < size; x++ )
	{
		float sum[3] = { 0, 0, 0 };
		int n = 0;
		for( int j = 0; j < SS; j++ ) for( int i = 0; i < SS; i++ )
		{
			float px = x + ( i + 0.5f ) / SS, py = y + ( j + 0.5f ) / SS, u, v, m;
			int side, tex = -1;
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
				if( !one.Ray( o, d, 20.0f, hit, false, false, true )) continue;
				const bool thin = Studio_IsSheet( block );
				float p[3];
				for( int q = 0; q < 3; q++ ) p[q] = o[q] + d[q] * hit.dist;
				side = hit.axis == 2 ? 0 : 1;
				tex = hit.tex;
				m = thin ? 1.0f : hit.axis == 2 ? ( hit.n[2] > 0.99f ? 1.0f : 0.90f ) : ( hit.axis == 0 ? 0.80f : 0.62f );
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
			const uint8_t *t = Studio_Texel( tex >= 0 ? tex : Studio_BlockTexture( block, side ), u, v );
			if( t[3] < 128 ) continue;
			for( int k = 0; k < 3; k++ ) sum[k] += t[k] * m;
			n++;
		}
		if( !n ) continue;
		uint8_t *o = rgba + ( y * size + x ) * 4;
		for( int k = 0; k < 3; k++ ) o[k] = (uint8_t)( sum[k] / n );
		o[3] = (uint8_t)( alpha * n / ( SS * SS ));
	}
}

void Studio_MakeTGA( bytes_t &out, const uint8_t *rgba, int w, int h, bool alpha )
{
	const uint8_t head[18] = { 0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, (uint8_t)w, (uint8_t)( w >> 8 ), (uint8_t)h, (uint8_t)( h >> 8 ), (uint8_t)( alpha ? 32 : 24 ), (uint8_t)( alpha ? 8 : 0 ) };
	out.assign( head, head + 18 );
	out.reserve( 18 + w * h * 4 );
	for( int y = h - 1; y >= 0; y-- ) // bottom line first
		for( int x = 0; x < w; x++ )
		{
			const uint8_t *p = rgba + ( y * w + x ) * 4;
			out.push_back( p[2] ); out.push_back( p[1] ); out.push_back( p[0] );
			if( alpha ) out.push_back( p[3] );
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
	int k0 = a;
	if( a == 3 ) for( k0 = 2; !p.n[k0]; ) k0--;
	if( p.n[k0] > 0 ) return false;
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
	int block, tex;            // tex -1: of the block
	int end, endTex;           // see studioPiece_t
	bool fine;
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
static void Studio_Brushes( int block, int x, int y, int z, int along, int cells, int unit, std::vector<stuBrush_t> &out, bool clip = false )
{
	studioPiece_t pc[STU_PIECES];
	const int num = Studio_ShapePieces( block, pc, clip ), c[3] = { x * unit, y * unit, z * unit }, q = unit / 8;
	for( int i = 0; i < num; i++ )
	{
		stuBrush_t b;
		b.block = pc[i].block ? pc[i].block : block % STU_JOIN; b.tex = pc[i].tex; b.fine = pc[i].fine;
		b.end = pc[i].end; b.endTex = pc[i].endTex;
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
		for( int k = 0; k < pc[i].cuts; k++ )
		{
			const studioCut_t &w = pc[i].cut[k];
			stuPlane_t p = { { w.n[0], w.n[1], w.n[2] }, w.d * q };
			while( !(( p.n[0] | p.n[1] | p.n[2] | p.d ) & 1 )) { for( int a = 0; a < 3; a++ ) p.n[a] /= 2; p.d /= 2; }
			b.p.push_back( p.Moved( c ));
		}
		out.push_back( b );
	}
}

// axis along which equal shapes continue each other
static int Studio_MiniAlong( int b ) // -1: none
{
	studioPiece_t pc[STU_PIECES];
	const int n = Studio_ShapePieces( b, pc );
	for( int a = 0; a < 3; a++ )
	{
		bool all = true;
		for( int i = 0; i < n && all; i++ ) 
		{
			all = pc[i].lo[a] == 0 && pc[i].hi[a] == 8 && !pc[i].n[a] && ( a < 2 || !pc[i].n[2] );
			for( int k = 0; k < pc[i].cuts; k++ ) all &= !pc[i].cut[k].n[a];
		}
		if( all ) return a;
	}
	return -1;
}
static int Studio_ShapeAlong( int b )
{
	if( Studio_IsMini( b )) return std::max( Studio_MiniAlong( b ), 0 );
	if( Studio_Item( b ) == STU_I_BARS || Studio_Item( b ) == STU_I_POLE ) return 2;
	if( !Studio_IsShape( b )) return 0;
	const int kind = Studio_ShapeKind( b ), dir = Studio_ShapeDir( b );
	return kind == STU_HALF ? 0 : ( kind == STU_ROUND ? dir : ( kind == STU_QUARTER ? dir >> 2 : 1 - ( dir & 1 )));
}
// shapes with the same number have the same form from side to side, so a row of them is one piece; -1 = never
static int Studio_ShapeForm( int b )
{
	return Studio_IsMini( b ) ? ( Studio_MiniAlong( b ) < 0 ? -1 : 2000 + b ) : Studio_IsShape( b ) ? Studio_Variant( b ) :
		( b == STU_CARPETRED || b == STU_CARPETBLUE ? 1000 : ( Studio_Item( b ) == STU_I_POLE ? 1001 : -1 ));
}
static int Studio_ShapeForm( const CStudioMap &m, int x, int y, int z )
{
	const int b = m.Get( x, y, z );
	if( Studio_Item( b ) != STU_I_BARS ) return Studio_ShapeForm( b );
	const int arms = m.Model( x, y, z ) / STU_JOIN;
	return ( arms & 48 ) == 48 ? 1100 + arms : -1; // the middle of a high cage
}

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
	std::vector<int> also;                 // more leafs that see it, see Studio_MergeFaces
	bool fine;                             // picture at half the size
	stuFace_t() : fine( false ) {}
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
	const int size[3] = { m.sx, m.sy, m.sz };
	for( int z = 0; z < m.sz; z++ ) for( int y = 0; y < m.sy; y++ ) for( int x = 0; x < m.sx; x++ )
	{
		const int b = m.cells[m.Index( x, y, z )];
		if( !Studio_IsModel( b )) continue;
		const int al = Studio_ShapeAlong( b ), c[3] = { x, y, z };
		const int form = Studio_ShapeForm( m, x, y, z ), d[3] = { al == 0, al == 1, al == 2 };
		const bool row = form >= 0;
		const auto same = [&]( int i ) { return m.Get( x + d[0] * i, y + d[1] * i, z + d[2] * i ) == b && Studio_ShapeForm( m, x + d[0] * i, y + d[1] * i, z + d[2] * i ) == form; };
		int before = 0; // position in the row of equal shapes
		while( row && c[al] - before > 0 && same( -before - 1 )) before++;
		const int most = Studio_IsMini( b ) ? MAXFACE / 2 : MAXFACE; // fine pictures are twice as long
		if( before % most ) continue;
		int num = 1;
		while( row && num < most && c[al] + num < size[al] && same( num )) num++;

		std::vector<stuBrush_t> pieces;
		Studio_Brushes( m.Model( x, y, z ), x, y, z, al, num, m.unit, pieces );
		for( size_t i = 0; i < pieces.size(); i++ )
		{
			stuSolid_t s, t;
			s.Box( pieces[i].lo, pieces[i].hi );
			for( size_t k = 6; k < pieces[i].p.size(); k++ )
			{
				double mn, mx;
				s.Range( pieces[i].p[k], mn, mx );
				if( mx > STU_EPS && mn < -STU_EPS ) { s.Cut( pieces[i].p[k], t ); s.f.swap( t.f ); }
			}
			for( size_t k = 0; k < s.f.size(); k++ )
			{
				stuFace_t F;
				F.p = s.f[k].first;
				F.normal = Studio_NormalIndex( F.p.n );
				F.axis = Studio_MainAxis( F.p.n );
				F.neg = Studio_Canonical( F.p );
				const bool end = F.p.Axis() < 3 && F.axis == pieces[i].end, below = Studio_Normals()[F.normal][2] < 0;
				F.fine = pieces[i].fine;
				F.tex = end ? pieces[i].endTex : pieces[i].tex >= 0 ? pieces[i].tex : Studio_BlockTexture( pieces[i].block, F.axis == 2 ? ( below ? 2 : 0 ) : 1 );
				F.leaf = F.node = -1;
				Studio_PushFace( T, root, s.f[k].second, F, faces );
			}
		}
	}
}

// Trees and vehicles are made of many small blocks, the tree of the level cuts their sides in small pieces. Equal
// pieces beside each other on the same node are made one again. Only for the newer pictures: levels of older maps
// do not change. Leaves, which have the most of them, are joined on different nodes too: the box of the node that gets
// the face grows (a bullet mark may be missing there)
static void Studio_MergeFaces( std::vector<stuFace_t> &faces, int unit, stuTree_t &T )
{
	typedef std::array<int, 6> key_t; // node or place, side, picture, normal
	struct rect_t { int lo[2], hi[2]; };
	std::map<key_t, std::vector<int> > groups;
	std::vector<rect_t> rect( faces.size( ));
	for( size_t i = 0; i < faces.size(); i++ )
	{
		const stuFace_t &F = faces[i];
		if( F.tex < STUT_ART || F.p.Axis() > 2 || F.v.size() != 4 ) continue;
		const int u = F.axis == 0 ? 1 : 0, v = F.axis == 2 ? 1 : 2;
		rect_t &r = rect[i];
		for( int k = 0; k < 2; k++ ) r.lo[k] = r.hi[k] = F.v[0][k ? v : u];
		for( int c = 1; c < 4; c++ ) for( int k = 0; k < 2; k++ ) { const int q = F.v[c][k ? v : u]; r.lo[k] = std::min( r.lo[k], q ); r.hi[k] = std::max( r.hi[k], q ); }
		bool box = true;
		for( int c = 0; c < 4; c++ ) for( int k = 0; k < 2; k++ ) { const int q = F.v[c][k ? v : u]; box &= q == r.lo[k] || q == r.hi[k]; }
		if( !box ) continue;
		const bool leaves = F.tex >= STUT_LEAFDARK && F.tex <= STUT_LEAFPINE;
		const key_t key = { { leaves ? -1 : F.node, leaves ? F.p.d : 0, F.neg, F.tex, F.normal, F.fine } };
		groups[key].push_back( (int)i );
	}
	std::vector<char> gone( faces.size(), 0 );
	for( std::map<key_t, std::vector<int> >::iterator g = groups.begin(); g != groups.end(); ++g )
	{
		std::vector<int> &l = g->second;
		bool again = true;
		for( int k = 0; again || k & 1; k ^= 1 ) // joined along k
		{
			if( !k ) again = false;
			std::map<std::array<int, 3>, int> begin; // place across, both ends, where it begins
			for( size_t i = 0; i < l.size(); i++ ) { const rect_t &r = rect[l[i]]; begin[std::array<int, 3>{ { r.lo[k], r.lo[1 - k], r.hi[1 - k] } }] = l[i]; }
			for( std::map<std::array<int, 3>, int>::iterator b = begin.begin(); b != begin.end(); ++b )
			{
				const int a = b->second;
				if( gone[a] ) continue;
				rect_t &r = rect[a];
				for( ;; )
				{
					const std::map<std::array<int, 3>, int>::iterator n = begin.find( std::array<int, 3>{ { r.hi[k], r.lo[1 - k], r.hi[1 - k] } } );
					if( n == begin.end() || gone[n->second] || rect[n->second].hi[k] - r.lo[k] > unit * STU_FIX * ( faces[a].fine ? MAXFACE / 2 : MAXFACE )) break;
					const stuFace_t &o = faces[n->second];
					r.hi[k] = rect[n->second].hi[k];
					gone[n->second] = 1;
					faces[a].also.push_back( o.leaf );
					faces[a].also.insert( faces[a].also.end(), o.also.begin(), o.also.end( ));
					again = true;
				}
			}
			l.erase( std::remove_if( l.begin(), l.end(), [&gone]( int i ) { return gone[i] != 0; } ), l.end( ));
		}
		for( size_t i = 0; i < l.size(); i++ )
		{
			stuFace_t &F = faces[l[i]];
			if( F.also.empty( )) continue;
			const rect_t &r = rect[l[i]];
			const int u = F.axis == 0 ? 1 : 0, v = F.axis == 2 ? 1 : 2, at = F.v[0][F.axis];
			stuPoly_t q( 4 );
			for( int k = 0; k < 4; k++ ) { q[k][F.axis] = (double)at / STU_FIX; q[k][u] = (double)(( k == 1 || k == 2 ) ? r.hi[0] : r.lo[0] ) / STU_FIX; q[k][v] = (double)( k >= 2 ? r.hi[1] : r.lo[1] ) / STU_FIX; }
			Studio_SetPoly( F, q );
			std::sort( F.also.begin(), F.also.end( ));
			F.also.erase( std::unique( F.also.begin(), F.also.end( )), F.also.end( ));
			F.also.erase( std::remove( F.also.begin(), F.also.end(), F.leaf ), F.also.end( ));
		}
	}
	std::vector<int> parent( T.nodes.size(), -1 );
	for( size_t i = 0; i < T.nodes.size(); i++ ) for( int k = 0; k < 2; k++ )
	{
		int c = T.nodes[i].ch[k];
		while( c < 0 && ( T.leafs[LEAF_BASE - c].cls == CLS_SHAPE || T.leafs[LEAF_BASE - c].cls == CLS_WET )) c = T.leafs[LEAF_BASE - c].sub;
		if( c >= 0 ) parent[c] = (int)i;
	}
	for( size_t i = 0; i < faces.size(); i++ )
	{
		const stuFace_t &F = faces[i];
		if( gone[i] || F.also.empty( )) continue;
		for( int n = F.node; n >= 0; n = parent[n] ) for( size_t c = 0; c < F.v.size(); c++ ) for( int k = 0; k < 3; k++ )
		{
			T.nodes[n].lo[k] = std::min( T.nodes[n].lo[k], (int)floorf( (float)F.v[c][k] / STU_FIX ));
			T.nodes[n].hi[k] = std::max( T.nodes[n].hi[k], (int)ceilf( (float)F.v[c][k] / STU_FIX ));
		}
	}
	size_t n = 0;
	for( size_t i = 0; i < faces.size(); i++ ) if( !gone[i] ) { if( n != i ) faces[n] = faces[i]; n++; }
	faces.resize( n );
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
	std::vector<stuFace_t> faces;
	bool ofWorld;          // hull 0 is the one of the level: water where the level has water
	bool turns;            // turns around org, everything in the file is relative to it
	int org[3];
	stuBrushEnt_t() : ofWorld( false ), turns( false ) { memset( org, 0, sizeof( org )); memset( lo, 0, sizeof( lo )); memset( hi, 0, sizeof( hi )); }
};

// at most "most" colors: the box of colors with the longest side is cut in two halves again and again
static void Studio_Palette( const uint8_t *rgba, int num, bool alpha, size_t most, std::vector<std::array<uint8_t, 3> > &pal )
{
	typedef std::array<uint8_t, 3> color_t;
	std::vector<color_t> all;
	for( int i = 0; i < num; i++ )
	{
		if( alpha && rgba[i * 4 + 3] < 128 ) continue;
		const color_t c = { { rgba[i * 4], rgba[i * 4 + 1], rgba[i * 4 + 2] } };
		all.push_back( c );
	}
	std::vector<color_t> single = all;
	std::sort( single.begin(), single.end( ));
	single.erase( std::unique( single.begin(), single.end( )), single.end( ));
	if( single.size() <= most ) { pal = single; return; }

	std::vector<std::pair<int, int> > box( 1, std::make_pair( 0, (int)all.size( )));
	while( box.size() < most )
	{
		int best = -1, axis = 0;
		double score = 0;
		for( size_t i = 0; i < box.size(); i++ )
		{
			int lo[3] = { 255, 255, 255 }, hi[3] = { 0, 0, 0 };
			for( int k = box[i].first; k < box[i].second; k++ ) for( int a = 0; a < 3; a++ ) { lo[a] = std::min( lo[a], (int)all[k][a] ); hi[a] = std::max( hi[a], (int)all[k][a] ); }
			for( int a = 0; a < 3; a++ )
			{
				const double s = ( hi[a] - lo[a] ) * sqrt( (double)( box[i].second - box[i].first ));
				if( s > score ) { score = s; best = (int)i; axis = a; }
			}
		}
		if( best < 0 ) break;
		const int f = box[best].first, e = box[best].second, mid = ( f + e ) / 2;
		std::nth_element( all.begin() + f, all.begin() + mid, all.begin() + e, [axis]( const color_t &a, const color_t &b ) { return a[axis] < b[axis]; } );
		box[best].second = mid;
		box.push_back( std::make_pair( mid, e ));
	}
	for( size_t i = 0; i < box.size(); i++ )
	{
		const int n = box[i].second - box[i].first;
		if( n < 1 ) continue;
		color_t c;
		for( int a = 0; a < 3; a++ ) { int s = 0; for( int k = box[i].first; k < box[i].second; k++ ) s += all[k][a]; c[a] = (uint8_t)( s / n ); }
		pal.push_back( c );
	}
}

// mip levels and palette. fog (water): color and density below the surface, kept in entries 3 and 4
static void Studio_Palettize( bytes_t &out, const uint8_t *rgba, int w, bool alpha, const uint8_t *fog = NULL )
{
	std::vector<std::array<uint8_t, 3> > pal;
	std::vector<bytes_t> mips( 4 );
	std::vector<float> cur( w * w * 4 );
	for( int i = 0; i < w * w * 4; i++ ) cur[i] = rgba[i];
	Studio_Palette( rgba, w * w, alpha, alpha ? 255 : ( fog ? 250 : 256 ), pal );
	if( fog )
	{
		const std::array<uint8_t, 3> black = { { 0, 0, 0 } }, color = { { fog[0], fog[1], fog[2] } }, dens = { { fog[3], 0, 0 } };
		pal.insert( pal.begin(), 3, black );
		pal.insert( pal.begin() + 3, color );
		pal.insert( pal.begin() + 4, dens );
	}
	int s = w;
	for( int m = 0; m < 4; m++, s /= 2 )
	{
		for( int i = 0; i < s * s; i++ )
		{
			if( alpha && cur[i * 4 + 3] < 128 ) { mips[m].push_back( 255 ); continue; }
			int best = fog ? 5 : 0;
			float bd = 1e30f;
			for( size_t j = best; j < pal.size(); j++ )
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
	const double step = unit / ( F.fine ? 4.0 : 2.0 ); // between two light samples
	double lo[3] = { 1e30, 1e30, 1e30 }, hi[3] = { -1e30, -1e30, -1e30 }, mid[3] = { 0, 0, 0 };
	for( size_t i = 0; i < F.v.size(); i++ ) for( int x = 0; x < 3; x++ )
	{
		const double q = (double)F.v[i][x] / STU_FIX;
		lo[x] = std::min( lo[x], q ); hi[x] = std::max( hi[x], q ); mid[x] += q / F.v.size();
	}
	if( F.tex == STUT_FALL )
	{
		// here s goes down (the engine moves pictures along s) and a sample stands for 16 units; one light for all
		float p[3];
		for( int x = 0; x < 3; x++ ) p[x] = ( (float)mid[x] + light.normal[F.normal][x] ) / unit;
		uint8_t c[3];
		light.At( p, F.normal, NULL, c );
		int n = 1;
		for( int i = 0; i < 2; i++ )
		{
			const int x = i ? v : u;
			n *= (int)ceil(( hi[x] + off[x] ) / 16 - 1e-4 ) - (int)floor(( lo[x] + off[x] ) / 16 + 1e-4 ) + 1;
		}
		for( int i = 0; i < n; i++ ) out.insert( out.end(), c, c + 3 );
		return;
	}
	// the same grid as in the engine (t goes down)
	const int s0 = (int)floor(( lo[u] + off[u] ) / step + 1e-4 ), s1 = (int)ceil(( hi[u] + off[u] ) / step - 1e-4 );
	const int t0 = (int)floor( -( hi[v] + off[v] ) / step + 1e-4 ), t1 = (int)ceil( -( lo[v] + off[v] ) / step - 1e-4 );
	const int nu = s1 - s0 + 1, nv = t1 - t0 + 1;
	if( Studio_IsLightTexture( F.tex )) { out.assign( nu * nv * 3, 250 ); return; }
	out.resize( nu * nv * 3 );

	std::vector<int> nearLamps;
	if( !light.lamps.empty( ))
	{
		std::vector<std::pair<float, int> > l;
		const float r = STU_LAMP_RANGE + 0.71f * (float)std::max( hi[u] - lo[u], hi[v] - lo[v] ) / unit + 1;
		for( size_t i = 0; i < light.lamps.size(); i++ )
		{
			float d = 0;
			for( int x = 0; x < 3; x++ ) { float e = light.lamps[i].p[x] - (float)( lo[x] + hi[x] ) * 0.5f / unit; d += e * e; }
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
		q[u] = ( s0 + i ) * step - off[u];
		q[v] = -( t0 + j ) * step - off[v];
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
		if( z + k >= m.sz || ( m.Blocked( x, y, z + k ) && !( k == 0 && Studio_IsCarpet( m.Get( x, y, z ))))) return false;
	return m.Solid( x, y, z - 1 ) || m.Shape( x, y, z - 1 );
}
static bool Studio_Standable( const CStudioMap &m, int x, int y, int z )
{
	return Studio_Walkable( m, x, y, z ) && m.Solid( x, y, z - 1 ) && !m.Shape( x, y, z ); // no carpet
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
			for( int k = 0; k < m.Headroom() && ok; k++ ) ok = !m.Blocked( u, v, z + k ) && !Studio_IsDoor( m.Get( u, v, z + k ));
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

// --- see-through things: entities, because the level itself has only solid pictures ------------------------
#define STU_REGION 32  // blocks: plants and water of one entity, so that the engine can skip far ones
#define WATER_DROP 5   // units from the edge of the block down to the surface: room for the waves

// joins equal cells (value > 0) of a layer to rectangles
template<class T> static void Studio_Rects( std::vector<int> &g, int nu, int nv, int most, T add )
{
	for( int j = 0; j < nv; j++ ) for( int i = 0; i < nu; i++ )
	{
		const int t = g[j * nu + i];
		if( !t ) continue;
		int e = 1, f = 1;
		while( i + e < nu && e < most && g[j * nu + i + e] == t ) e++;
		for( ; j + f < nv && f < most; f++ )
		{
			bool ok = true;
			for( int k = 0; k < e && ok; k++ ) ok = g[( j + f ) * nu + i + k] == t;
			if( !ok ) break;
		}
		for( int b = 0; b < f; b++ ) for( int k = 0; k < e; k++ ) g[( j + b ) * nu + i + k] = 0;
		add( i, j, e, f, t );
	}
}

static void Studio_Water( const CStudioMap &m, const std::vector<uint8_t> &cls, std::vector<stuBrushEnt_t> &ents )
{
	const int size[3] = { m.sx, m.sy, m.sz };
	#define WET( x, y, z ) ( m.Inside( x, y, z ) && Studio_OpenClass( cls[m.Index( x, y, z )] ) == CLS_WATER )
	#define FREE( x, y, z ) ( m.Inside( x, y, z ) && Studio_OpenClass( cls[m.Index( x, y, z )] ) == CLS_EMPTY )
	for( int ry = 0; ry < m.sy; ry += STU_REGION ) for( int rx = 0; rx < m.sx; rx += STU_REGION )
	{
		const int lo[3] = { rx, ry, 0 }, hi[3] = { std::min( rx + STU_REGION, m.sx ), std::min( ry + STU_REGION, m.sy ), m.sz };
		const int nx = hi[0] - lo[0], ny = hi[1] - lo[1];
		stuBrushEnt_t top, side;
		int zTop = 0;
		for( int z = 0; z < m.sz; z++ )
		{
			std::vector<int> g( nx * ny, 0 );
			bool any = false;
			for( int y = 0; y < ny; y++ ) for( int x = 0; x < nx; x++ )
				if( WET( lo[0] + x, lo[1] + y, z ) && FREE( lo[0] + x, lo[1] + y, z + 1 )) { g[y * nx + x] = 1; any = true; }
			if( !any ) continue;
			zTop = z + 1;
			const int at = zTop * m.unit - WATER_DROP;
			Studio_Rects( g, nx, ny, 16, [&]( int x, int y, int e, int f, int ) {
				top.faces.push_back( Studio_RectFace( 2, 0, at, ( lo[0] + x ) * m.unit, ( lo[1] + y ) * m.unit, ( lo[0] + x + e ) * m.unit, ( lo[1] + y + f ) * m.unit, STUT_WATER ));
			} );
		}
		// falls and water that hangs in the air: seen from both sides
		for( int s = 0; s < 6; s++ )
		{
			if( s == 4 ) continue; // the surface
			const int a = s / 2, dir = ( s & 1 ) ? -1 : 1, u = a == 0 ? 1 : 0, v = a == 2 ? 1 : 2, nu = hi[u] - lo[u], nv = hi[v] - lo[v];
			for( int d = lo[a]; d < hi[a]; d++ )
			{
				std::vector<int> g( nu * nv, 0 );
				for( int j = 0; j < nv; j++ ) for( int i = 0; i < nu; i++ )
				{
					int p[3];
					p[a] = d; p[u] = lo[u] + i; p[v] = lo[v] + j;
					if( !WET( p[0], p[1], p[2] )) continue;
					const bool surface = !WET( p[0], p[1], p[2] + 1 );
					p[a] += dir;
					if( p[a] >= 0 && p[a] < size[a] && FREE( p[0], p[1], p[2] ) && !m.Shape( p[0], p[1], p[2] )) g[j * nu + i] = surface && a < 2 ? 1000 + p[2] : 1;
				}
				Studio_Rects( g, nu, nv, MAXFACE, [&]( int i, int j, int e, int f, int t ) {
					for( int neg = 0; neg < 2; neg++ )
						side.faces.push_back( Studio_RectFace( a, neg, ( d + ( dir > 0 )) * m.unit, ( lo[u] + i ) * m.unit, ( lo[v] + j ) * m.unit,
							( lo[u] + i + e ) * m.unit, ( lo[v] + j + f ) * m.unit - ( t >= 1000 ? WATER_DROP : 0 ), STUT_FALL ));
				} );
			}
		}
		for( int a = 0; a < 3; a++ ) { top.lo[a] = side.lo[a] = lo[a] * m.unit; top.hi[a] = side.hi[a] = hi[a] * m.unit; }
		top.hi[2] = zTop * m.unit;
		// skin -3 = water: the engine looks here for the color of the fog below the surface
		top.keys = "\"classname\" \"func_illusionary\"\n\"rendermode\" \"2\"\n\"renderamt\" \"165\"\n\"skin\" \"-3\"\n\"scale\" \"0.17\"\n";
		top.ofWorld = true;
		side.keys = "\"classname\" \"func_illusionary\"\n\"rendermode\" \"2\"\n\"renderamt\" \"170\"\n\"skin\" \"-1\"\n\"rendercolor\" \"0 5 0\"\n";
		if( !top.faces.empty( )) ents.push_back( top );
		if( !side.faces.empty( )) ents.push_back( side );
	}
	#undef WET
	#undef FREE
}

static void Studio_Plants( const CStudioMap &m, std::vector<stuBrushEnt_t> &ents )
{
	for( int ry = 0; ry < m.sy; ry += STU_REGION ) for( int rx = 0; rx < m.sx; rx += STU_REGION )
	{
		stuBrushEnt_t e;
		int zl = m.sz, zh = 0;
		for( int z = 0; z < m.sz; z++ ) for( int y = ry; y < std::min( ry + STU_REGION, m.sy ); y++ ) for( int x = rx; x < std::min( rx + STU_REGION, m.sx ); x++ )
		{
			const int b = m.cells[m.Index( x, y, z )], u = m.unit;
			if( !Studio_IsPlant( b )) continue;
			const int model = m.Model( x, y, z ), up = model < STU_JOIN ? -1 : 1, down = b == STU_HIGHGRASS && m.Get( x, y, z - 1 ) == b;
			// not the last unit: the filter mixes in the other end of the picture. High plants: the lower picture
			// goes on for one unit instead, it has no end
			zl = std::min( zl, z ); zh = std::max( zh, z + 1 );
			for( int k = 0; k < 4; k++ ) // two planes, both sides
			{
				const int s = ( k & 1 ) ? -1 : 1;
				stuFace_t F;
				const stuPlane_t p = { { 1, s, 0 }, x * u + s * y * u + ( s > 0 ? u : 0 ) };
				F.p = p;
				F.neg = k >> 1; F.axis = 0; F.normal = 4; F.tex = Studio_PlantTexture( model ); F.leaf = F.node = -1; // light as on the ground
				stuPoly_t q( 4 );
				for( int i = 0; i < 4; i++ )
				{
					const int far_ = i == 1 || i == 2;
					q[i][0] = ( x + ( s > 0 ? 1 - far_ : far_ )) * u; q[i][1] = ( y + far_ ) * u; q[i][2] = i >= 2 ? ( z + 1 ) * u + up : z * u + down;
				}
				Studio_SetPoly( F, q );
				e.faces.push_back( F );
			}
		}
		if( e.faces.empty( )) continue;
		e.lo[0] = rx * m.unit; e.lo[1] = ry * m.unit; e.lo[2] = zl * m.unit;
		e.hi[0] = std::min( rx + STU_REGION, m.sx ) * m.unit; e.hi[1] = std::min( ry + STU_REGION, m.sy ) * m.unit; e.hi[2] = zh * m.unit;
		e.keys = "\"classname\" \"func_illusionary\"\n\"rendermode\" \"4\"\n\"renderamt\" \"255\"\n\"skin\" \"-1\"\n";
		ents.push_back( e );
	}
}

// small blocks that are nothing but the newer kinds of leaves: number of them. Their edges are too fine for the way of a
// player; he is stopped by a cell that is half full, and goes through the others
static int Studio_SmallLeaves( int b )
{
	if( !Studio_IsMini( b )) return 0;
	studioPart_t part[8];
	Studio_MiniParts( b, part );
	int n = 0;
	for( int i = 0; i < 8; i++ )
	{
		if( !part[i] ) continue;
		const int mat = Studio_ShapeMaterial( part[i] );
		if( mat == STU_LEAVES || !Studio_IsLeaves( mat )) return 0;
		n++;
	}
	return n;
}

// cages, wire fences: closed walls for a player (not for bullets). Straight ones are joined to big boxes
static void Studio_BarsClip( const CStudioMap &m, std::vector<stuBrush_t> &out, std::vector<std::pair<int, int> > &cells )
{
	std::vector<uint8_t> way( m.cells.size(), 0 ); // 1 along x, 2 along y
	for( int z = 0; z < m.sz; z++ ) for( int y = 0; y < m.sy; y++ ) for( int x = 0; x < m.sx; x++ )
	{
		const int idx = m.Index( x, y, z ), b = m.cells[idx];
		if( !Studio_IsBars( b )) continue;
		cells.push_back( std::make_pair( idx, (int)CLS_SHAPE ));
		const int model = m.Model( x, y, z ), arms = model / STU_JOIN & 15;
		if( arms == 0 || arms == 5 ) way[idx] = 1;
		else if( arms == 10 ) way[idx] = 2;
		else Studio_Brushes( model, x, y, z, 0, 1, m.unit, out, true );
	}
	const int size[3] = { m.sx, m.sy, m.sz };
	for( int a = 0; a < 2; a++ )
	{
		const int o = 1 - a; // across the wall
		for( int d = 0; d < size[o]; d++ )
		{
			std::vector<int> g( size[a] * m.sz, 0 );
			bool any = false;
			for( int z = 0; z < m.sz; z++ ) for( int i = 0; i < size[a]; i++ )
				if( way[a ? m.Index( d, i, z ) : m.Index( i, d, z )] == a + 1 ) { g[z * size[a] + i] = 1; any = true; }
			if( !any ) continue;
			Studio_Rects( g, size[a], m.sz, 1000, [&]( int i, int z, int e, int f, int ) {
				stuBrush_t b;
				b.block = STU_ITEM( STU_I_BARS, 0 ); b.tex = STUT_IRON; b.end = -1; b.endTex = 0; b.fine = false;
				b.lo[a] = i * m.unit; b.hi[a] = ( i + e ) * m.unit;
				b.lo[o] = d * m.unit + m.unit * 3 / 8; b.hi[o] = d * m.unit + m.unit * 5 / 8;
				b.lo[2] = z * m.unit; b.hi[2] = ( z + f ) * m.unit;
				for( int k = 0; k < 3; k++ )
				{
					b.p.push_back( Studio_AxisPlane( k, b.hi[k] ));
					stuPlane_t p = Studio_AxisPlane( k, -b.lo[k] );
					p.n[k] = -1;
					b.p.push_back( p );
				}
				out.push_back( b );
			} );
		}
	}
}

// wire fences and vines: flat pictures with holes
static void Studio_Sheets( const CStudioMap &m, std::vector<stuBrushEnt_t> &ents )
{
	for( int ry = 0; ry < m.sy; ry += STU_REGION ) for( int rx = 0; rx < m.sx; rx += STU_REGION )
	{
		stuBrushEnt_t e;
		int zl = m.sz, zh = 0;
		const int lo[2] = { rx, ry }, n[2] = { std::min( STU_REGION, m.sx - rx ), std::min( STU_REGION, m.sy - ry ) };
		const auto add = [&]( int a, int at, int u0, int z0, int u1, int z1, int tex ) {
			for( int neg = 0; neg < 2; neg++ ) e.faces.push_back( Studio_RectFace( a, neg, at, u0, z0, u1, z1, tex ));
		};
		// whole cells are joined: one layer for each place across
		std::map<std::pair<int, int>, std::vector<int> > layers;
		for( int z = 0; z < m.sz; z++ ) for( int y = ry; y < ry + n[1]; y++ ) for( int x = rx; x < rx + n[0]; x++ )
		{
			const int b = m.cells[m.Index( x, y, z )];
			if( !Studio_IsSheet( b )) continue;
			zl = std::min( zl, z ); zh = std::max( zh, z + 1 );
			studioQuad_t quads[5];
			const int num = Studio_ShapeQuads( m.Model( x, y, z ), quads );
			for( int i = 0; i < num; i++ )
			{
				const studioQuad_t &q = quads[i];
				const int a = q.axis, u = 1 - a, c[2] = { x, y }, at = (int)floorf(( c[a] + q.p[0][a] ) * m.unit + 0.5f );
				if( q.p[0][u] > 0.01f || q.p[1][u] < 0.99f )
				{
					add( a, at, (int)(( c[u] + q.p[0][u] ) * m.unit + 0.5f ), z * m.unit, (int)(( c[u] + q.p[1][u] ) * m.unit + 0.5f ), ( z + 1 ) * m.unit, q.tex );
					continue;
				}
				std::vector<int> &g = layers[std::make_pair( a, at )];
				if( g.empty( )) g.assign( n[u] * m.sz, 0 );
				g[z * n[u] + c[u] - lo[u]] = q.tex;
			}
		}
		for( std::map<std::pair<int, int>, std::vector<int> >::iterator l = layers.begin(); l != layers.end(); ++l )
		{
			const int a = l->first.first, u = 1 - a;
			Studio_Rects( l->second, n[u], m.sz, MAXFACE, [&]( int i, int z, int w, int h, int tex ) {
				add( a, l->first.second, ( lo[u] + i ) * m.unit, z * m.unit, ( lo[u] + i + w ) * m.unit, ( z + h ) * m.unit, tex );
			} );
		}
		if( e.faces.empty( )) continue;
		e.lo[0] = rx * m.unit; e.lo[1] = ry * m.unit; e.lo[2] = zl * m.unit;
		e.hi[0] = ( rx + n[0] ) * m.unit; e.hi[1] = ( ry + n[1] ) * m.unit; e.hi[2] = zh * m.unit;
		e.keys = "\"classname\" \"func_illusionary\"\n\"rendermode\" \"4\"\n\"renderamt\" \"255\"\n\"skin\" \"-1\"\n";
		ents.push_back( e );
	}
}

// Panes of a few blocks, each one breaks alone and is whole again in the next round
static void Studio_Glass( const CStudioMap &m, std::vector<stuBrushEnt_t> &ents )
{
	struct box_t { int lo[3], hi[3]; };
	std::vector<box_t> boxes;
	const int step[3] = { 1, m.sx, m.sx * m.sy };
	for( int most = 3; ; most *= 2 ) // very much glass: bigger panes, the number of entities is limited
	{
		boxes.clear();
		std::vector<int> g( m.cells.size(), 0 );
		for( int z = 0; z < m.sz; z++ ) for( int y = 0; y < m.sy; y++ ) for( int x = 0; x < m.sx; x++ )
		{
			const int b = m.Get( x, y, z );
			if( b == STU_GLASS ) g[m.Index( x, y, z )] = 1;
			else if( b == STU_WINDOW ) { studioPiece_t pc[STU_PIECES]; Studio_ShapePieces( m.Model( x, y, z ), pc ); g[m.Index( x, y, z )] = pc[0].lo[0] ? 3 : 2; } // 2: along x, 3: along y
		}
		for( int z = 0; z < m.sz; z++ ) for( int y = 0; y < m.sy; y++ ) for( int x = 0; x < m.sx; x++ )
		{
			const int t = g[m.Index( x, y, z )];
			if( !t ) continue;
			box_t q = { { x, y, z }, { x + 1, y + 1, z + 1 } };
			const int size[3] = { m.sx, m.sy, m.sz };
			for( int k = 0; k < 3; k++ )
			{
				static const int order[3] = { 0, 1, 2 };
				const int a = order[k];
				if(( t == 2 && a == 1 ) || ( t == 3 && a == 0 )) continue;
				while( q.hi[a] < size[a] && q.hi[a] - q.lo[a] < most )
				{
					bool ok = true;
					int lo[3] = { q.lo[0], q.lo[1], q.lo[2] }, hi[3] = { q.hi[0], q.hi[1], q.hi[2] };
					lo[a] = q.hi[a]; hi[a] = lo[a] + 1;
					for( int c = lo[2]; c < hi[2] && ok; c++ ) for( int b = lo[1]; b < hi[1] && ok; b++ ) for( int i = lo[0]; i < hi[0] && ok; i++ ) ok = g[c * step[2] + b * step[1] + i] == t;
					if( !ok ) break;
					q.hi[a]++;
				}
			}
			for( int c = q.lo[2]; c < q.hi[2]; c++ ) for( int b = q.lo[1]; b < q.hi[1]; b++ ) for( int i = q.lo[0]; i < q.hi[0]; i++ ) g[c * step[2] + b * step[1] + i] = 0;
			boxes.push_back( q );
		}
		if( boxes.size() <= 160 || most > 40 ) break;
	}
	for( size_t i = 0; i < boxes.size() && i < 300; i++ )
	{
		const box_t &q = boxes[i];
		const int b = m.Get( q.lo[0], q.lo[1], q.lo[2] );
		stuBrushEnt_t e;
		for( int a = 0; a < 3; a++ ) { e.lo[a] = q.lo[a] * m.unit; e.hi[a] = q.hi[a] * m.unit; }
		int thin = -1;
		if( b == STU_WINDOW )
		{
			studioPiece_t pc[STU_PIECES];
			Studio_ShapePieces( m.Model( q.lo[0], q.lo[1], q.lo[2] ), pc );
			thin = pc[0].lo[0] ? 0 : 1;
			e.hi[thin] = e.lo[thin] + pc[0].hi[thin] * m.unit / 8;
			e.lo[thin] += pc[0].lo[thin] * m.unit / 8;
		}
		for( int s = 0; s < 6; s++ )
		{
			const int a = s / 2, u = a == 0 ? 1 : 0, v = a == 2 ? 1 : 2, neg = s & 1;
			// the side is left out when it lies on blocks or on more glass
			bool open = a == thin;
			for( int j = q.lo[v]; j < q.hi[v] && !open; j++ ) for( int k = q.lo[u]; k < q.hi[u] && !open; k++ )
			{
				int p[3];
				p[a] = neg ? q.lo[a] - 1 : q.hi[a]; p[u] = k; p[v] = j;
				open = m.Inside( p[0], p[1], p[2] ) && !m.Solid( p[0], p[1], p[2] ) && m.Get( p[0], p[1], p[2] ) != b;
			}
			if( !open ) continue;
			for( int j = e.lo[v]; j < e.hi[v]; j += m.unit * MAXFACE ) for( int k = e.lo[u]; k < e.hi[u]; k += m.unit * MAXFACE )
				e.faces.push_back( Studio_RectFace( a, neg, neg ? e.lo[a] : e.hi[a], k, j, std::min( k + m.unit * MAXFACE, e.hi[u] ), std::min( j + m.unit * MAXFACE, e.hi[v] ), Studio_BlockTexture( b, 1 )));
		}
		e.keys = std::string( "\"classname\" \"func_breakable\"\n\"rendermode\" \"2\"\n\"renderamt\" \"" ) + ( b == STU_WINDOW ? "150" : "110" ) + "\"\n\"material\" \"0\"\n\"health\" \"20\"\n";
		ents.push_back( e );
	}
}

// Doors: open when a player or a bot walks against them and close again after a while. With the change
// of patch_studio.py (spawn flag 4096) the use button opens and closes them too
static void Studio_Doors( const CStudioMap &m, std::vector<stuBrushEnt_t> &ents )
{
	std::vector<uint8_t> done( m.cells.size(), 0 );
	for( int z = 0; z < m.sz; z++ ) for( int y = 0; y < m.sy; y++ ) for( int x = 0; x < m.sx; x++ )
	{
		const int b = m.Get( x, y, z );
		if( !Studio_IsDoor( b ) || done[m.Index( x, y, z )] ) continue;
		int lo[3], hi[3];
		m.DoorRect( x, y, z, lo, hi );
		const int a = m.DoorAxis( x, y, z ), o = 1 - a, w = hi[a] - lo[a], u = m.unit;
		for( int k = lo[2]; k < hi[2]; k++ ) for( int j = lo[1]; j < hi[1]; j++ ) for( int i = lo[0]; i < hi[0]; i++ ) done[m.Index( i, j, k )] = 1;

		const bool wood = b != STU_DOORIRON; // it turns
		const int wings = wood && w >= 3 ? 2 : 1;
		for( int g = 0; g < wings; g++ )
		{
			stuBrushEnt_t e;
			for( int k = 0; k < 3; k++ ) { e.lo[k] = lo[k] * u; e.hi[k] = hi[k] * u; }
			if( wings == 2 ) { const int mid = ( lo[a] + hi[a] ) * u / 2; if( g ) e.lo[a] = mid; else e.hi[a] = mid; }
			e.lo[o] = lo[o] * u + u * 3 / 8; e.hi[o] = lo[o] * u + u * 5 / 8;
			for( int s = 0; s < 6; s++ )
			{
				const int c = s / 2, p = c == 0 ? 1 : 0, q = c == 2 ? 1 : 2, neg = s & 1;
				for( int j = e.lo[q]; j < e.hi[q]; j += u * MAXFACE ) for( int i = e.lo[p]; i < e.hi[p]; i += u * MAXFACE )
					e.faces.push_back( Studio_RectFace( c, neg, neg ? e.lo[c] : e.hi[c], i, j, std::min( i + u * MAXFACE, e.hi[p] ), std::min( j + u * MAXFACE, e.hi[q] ), Studio_BlockTexture( b, 1 )));
			}
			// the handles are only seen, the body stays a flat box
			for( int k = lo[a]; k < hi[a]; k++ )
			{
				int c[3] = { lo[0], lo[1], std::min( lo[2] + 1, hi[2] - 1 ) };
				c[a] = k;
				if( wings == 2 && ( k * 2 + 1 > lo[a] + hi[a] ) != ( g != 0 )) continue;
				studioPiece_t pc[STU_PIECES];
				if( Studio_ShapePieces( m.Model( c[0], c[1], c[2] ), pc ) < 2 ) continue;
				for( int s = 0; s < 6; s++ )
				{
					const int t = s / 2, p = t == 0 ? 1 : 0, q = t == 2 ? 1 : 2, neg = s & 1;
					#define AT( v, k ) ( c[k] * u + pc[1].v[k] * u / 8 )
					e.faces.push_back( Studio_RectFace( t, neg, neg ? AT( lo, t ) : AT( hi, t ), AT( lo, p ), AT( lo, q ), AT( hi, p ), AT( hi, q ), STUT_IRON ));
					#undef AT
				}
			}
			if( wood )
			{
				e.turns = true;
				e.org[a] = g ? e.hi[a] : e.lo[a]; e.org[o] = lo[o] * u + u / 2; e.org[2] = e.lo[2];
				int off[3];
				m.OriginOffset( off );
				Studio_AddKey( e.keys, "classname", "func_door_rotating" );
				Studio_AddKey( e.keys, "origin", Studio_Vec( e.org[0] + off[0], e.org[1] + off[1], e.org[2] + off[2] ));
				e.keys += "\"distance\" \"90\"\n\"speed\" \"220\"\n\"movesnd\" \"9\"\n\"stopsnd\" \"4\"\n";
			}
			else
				e.keys = "\"classname\" \"func_door\"\n\"angles\" \"0 -1 0\"\n\"lip\" \"6\"\n\"speed\" \"160\"\n\"movesnd\" \"6\"\n\"stopsnd\" \"6\"\n";
			if( b == STU_CAGEDOOR ) e.keys += "\"rendermode\" \"4\"\n\"renderamt\" \"255\"\n";
			e.keys += "\"wait\" \"4\"\n\"dmg\" \"0\"\n\"spawnflags\" \"4096\"\n";
			ents.push_back( e );
		}
	}
}

// Highest layer a player can stand in when he comes from the start points: steps of one block and
// ladders. -1 = no start point
static int Studio_HighestPlace( const CStudioMap &m )
{
	std::vector<uint8_t> seen( m.cells.size(), 0 );
	std::vector<std::array<int, 3> > q;
	int top = -1;
	for( int z = 0; z < m.sz; z++ ) for( int y = 0; y < m.sy; y++ ) for( int x = 0; x < m.sx; x++ )
	{
		const int b = m.Get( x, y, z );
		if( b != STU_DEV_CT && b != STU_DEV_T && b != STU_DEV_RANDOM ) continue;
		seen[m.Index( x, y, z )] = 1;
		q.push_back( std::array<int, 3>{ { x, y, z } } );
	}
	for( size_t i = 0; i < q.size(); i++ )
	{
		const std::array<int, 3> p = q[i];
		top = std::max( top, p[2] );
		for( int k = 0; k < 5; k++ )
		{
			const int x = p[0] + ( k < 4 ? s_dirX[k] : 0 ), y = p[1] + ( k < 4 ? s_dirY[k] : 0 );
			int z = p[2] + 1;
			if( k == 4 ) { if( m.Get( x, y, p[2] ) != STU_DEV_LADDER ) continue; z = p[2] + 1; }
			if( !m.Inside( x, y, 0 )) continue;
			z = std::min( z, m.sz - 1 );
			while( z > 0 && m.Blocked( x, y, z ) && !m.Shape( x, y, z )) z--;
			while( z > 0 && !m.Blocked( x, y, z - 1 ) && m.Get( x, y, z ) != STU_DEV_LADDER ) z--;
			const int c = m.Index( x, y, z );
			if( seen[c] || ( m.Blocked( x, y, z ) && !m.Shape( x, y, z ))) continue;
			seen[c] = 1;
			q.push_back( std::array<int, 3>{ { x, y, z } } );
		}
	}
	return top;
}

// roof: from this layer on the level is closed for players (not for bullets and grenades), 0 = nowhere
static bool Studio_WriteBSP( const CStudioMap &m, bytes_t &bsp, const char *skyName, bool shell, bool bsp2, studioCompileInfo_t &info, int roof = 0 )
{
	const int size[3] = { m.sx, m.sy, m.sz };
	stuWriter_t W;
	W.bsp2 = bsp2;
	m.OriginOffset( W.off );
	W.edges.push_back( std::make_pair( 0, 0 ));

	std::vector<uint8_t> cls( m.cells.size( )), paint( m.cells.size(), 0 );
	for( size_t i = 0; i < cls.size(); i++ )
		cls[i] = Studio_IsSolid( m.cells[i] ) ? CLS_SOLID : ( m.cells[i] == STU_WATER ? CLS_WATER : CLS_EMPTY );
	// what stops a player can be simpler than what is seen: clsP, piecesP
	std::vector<stuBrush_t> pieces, piecesP;
	std::vector<std::pair<int, int> > other; // cells where clsP is not the same
	if( !shell ) Studio_BarsClip( m, piecesP, other );
	for( int z = 0; z < m.sz; z++ ) for( int y = 0; y < m.sy; y++ ) for( int x = 0; x < m.sx; x++ )
	{
		const int b = m.Get( x, y, z );
		const int leaves = Studio_SmallLeaves( b );
		if( leaves ) other.push_back( std::make_pair( m.Index( x, y, z ), leaves > 3 ? (int)CLS_SOLID : (int)CLS_EMPTY ));
		if( !Studio_IsModel( b )) continue;
		const bool wet = m.Get( x + 1, y, z ) == STU_WATER || m.Get( x - 1, y, z ) == STU_WATER || m.Get( x, y + 1, z ) == STU_WATER ||
			m.Get( x, y - 1, z ) == STU_WATER || m.Get( x, y, z + 1 ) == STU_WATER;
		cls[m.Index( x, y, z )] = wet ? CLS_WET : CLS_SHAPE;
		// a row of the same shape (any material) is one piece
		const int al = Studio_ShapeAlong( b ), v = Studio_ShapeForm( m, x, y, z ), dx = al == 0, dy = al == 1, dz = al == 2;
		int num = 1;
		#define SAME( i ) ( v >= 0 && Studio_ShapeForm( m, x + dx * ( i ), y + dy * ( i ), z + dz * ( i )) == v )
		if( SAME( -1 )) continue;
		while( SAME( num )) num++;
		#undef SAME
		Studio_Brushes( m.Model( x, y, z ), x, y, z, al, num, m.unit, pieces );
		if( !leaves && !Studio_IsBars( b )) Studio_Brushes( m.Model( x, y, z ), x, y, z, al, num, m.unit, piecesP, true );
	}

	// shapes between wet shapes are wet too, unless dry air touches their side
	for( bool more = true; more; )
	{
		more = false;
		for( int z = 0; z < m.sz; z++ ) for( int y = 0; y < m.sy; y++ ) for( int x = 0; x < m.sx; x++ )
		{
			uint8_t &c = cls[m.Index( x, y, z )];
			if( c != CLS_SHAPE ) continue;
			bool wet = z + 1 < m.sz && cls[m.Index( x, y, z + 1 )] == CLS_WET, dry = false;
			for( int k = 0; k < 4; k++ )
			{
				if( !m.Inside( x + s_dirX[k], y + s_dirY[k], z )) continue;
				const int n = cls[m.Index( x + s_dirX[k], y + s_dirY[k], z )];
				wet |= n == CLS_WET;
				dry |= n == CLS_EMPTY;
			}
			if( wet && !dry ) { c = CLS_WET; more = true; }
		}
	}

	std::vector<uint8_t> clsP = cls;
	for( size_t i = 0; i < other.size(); i++ ) clsP[other[i].first] = (uint8_t)other[i].second;
	if( roof > 0 && roof < m.sz ) std::fill( clsP.begin() + m.Index( 0, 0, roof ), clsP.end(), (uint8_t)CLS_SOLID );

	// --- devices -------------------------------------------------------------
	std::vector<stuBrushEnt_t> ents;
	std::vector<std::array<int, 3> > spawn[2], anywhere;
	info.bombSites = 0;
	for( int z = 0; z < m.sz; z++ ) for( int y = 0; y < m.sy; y++ ) for( int x = 0; x < m.sx; x++ )
	{
		const int b = m.cells[m.Index( x, y, z )];
		if( !Studio_IsDevice( b )) continue;
		stuBrushEnt_t e;
		if( b == STU_DEV_CT || b == STU_DEV_T )
			spawn[b == STU_DEV_T].push_back( std::array<int, 3>{ { x, y, z } } );
		else if( b == STU_DEV_RANDOM )
			anywhere.push_back( std::array<int, 3>{ { x, y, z } } );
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
			const int neg = ( best & 1 ) ? 0 : 1;
			for( int i = e.lo[2]; i < e.hi[2]; i += m.unit * 4 ) // short pieces: size of the light map
				e.faces.push_back( Studio_RectFace( a, neg, neg ? e.lo[a] : e.hi[a], e.lo[o], i, e.hi[o], std::min( i + m.unit * 4, e.hi[2] ), STUT_LADDER ));
			e.keys = "\"classname\" \"func_illusionary\"\n\"rendermode\" \"4\"\n\"renderamt\" \"255\"\n\"skin\" \"-1\"\n";
			ents.push_back( e );
		}
	}

	if( !shell )
	{
		Studio_Doors( m, ents );
		Studio_Plants( m, ents );
		Studio_Sheets( m, ents );
		Studio_Glass( m, ents );
		Studio_Water( m, cls, ents ); // last: drawn over what is behind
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
	if( !shell ) Studio_MergeFaces( raw, m.unit, T );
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
	std::vector<const int *> faceOff( faces.size(), W.off ); // added to the corners in the file
	std::vector<std::array<int, 3> > entOff( ents.size( ));
	for( size_t i = 0; i < ents.size(); i++ )
	{
		entFaces[i] = std::make_pair( (int)faces.size(), (int)ents[i].faces.size( ));
		for( int k = 0; k < 3; k++ ) entOff[i][k] = ents[i].turns ? -ents[i].org[k] : W.off[k];
		faces.insert( faces.end(), ents[i].faces.begin(), ents[i].faces.end( ));
		faceOff.resize( faces.size(), &entOff[i][0] );
	}

	// --- light -----------------------------------------------------------------
	std::vector<bytes_t> lm( faces.size( ));
	if( !shell )
	{
		const stuLight_t light( m );
		int threads = Clamp( (int)std::thread::hardware_concurrency(), 1, 6 );
		std::vector<std::thread> pool;
		for( int t = 0; t < threads; t++ )
			pool.push_back( std::thread( [&faces, &lm, &light, &faceOff, t, threads]() {
				for( size_t i = t; i < faces.size(); i += threads )
					if( faces[i].tex != TEX_SKY && faces[i].tex != STUT_WATER )
						Studio_LightFace( light, faces[i], faceOff[i], lm[i] );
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
			std::array<int, 3> at = p; // all corners are moved by W.off in the end
			for( int x = 0; x < 3; x++ ) at[x] += ( faceOff[i][x] - W.off[x] ) * STU_FIX;
			poly.push_back( W.Vert( at ));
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

		const int texinfo = F.tex * 3 + F.axis + ( F.fine ? NUM_BSPTEX * 3 : 0 ), plane = W.planes.Get( F.p.Moved( faceOff[i] ));
		bytes_t &f = W.L[7];
		if( bsp2 ) { Put<int32_t>( f, plane ); Put<int32_t>( f, F.neg ); Put<int32_t>( f, firstEdge ); Put<int32_t>( f, (int)poly.size( )); Put<int32_t>( f, texinfo ); }
		else { Put<uint16_t>( f, (uint16_t)plane ); Put<int16_t>( f, (int16_t)F.neg ); Put<int32_t>( f, firstEdge ); Put<int16_t>( f, (int16_t)poly.size( )); Put<int16_t>( f, (int16_t)texinfo ); }
		Put<uint32_t>( f, lightOfs >= 0 ? 0xFFFFFF00u : 0xFFFFFFFFu ); // light styles
		Put<int32_t>( f, lightOfs );
		leafFaces[F.leaf >= 0 ? leafNum[F.leaf] : entLeaf].push_back( (int)i );
		for( size_t k = 0; k < F.also.size(); k++ ) leafFaces[leafNum[F.also[k]]].push_back( (int)i );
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
		for( size_t i = 0; i < piecesP.size(); i++ ) grown.push_back( piecesP[i].Grown( H[h] + 3 ));
		const int r = Q.Build( clsP, size, H[h], H[h] + 3, true, m.unit, grown );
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
	{
		// how far the engine draws: at least from one corner to the other
		const float x = (float)m.sx * m.unit, y = (float)m.sy * m.unit, z = (float)m.sz * m.unit;
		char range[16];
		snprintf( range, sizeof( range ), "%d", std::max( 8192, ( (int)sqrtf( x * x + y * y + z * z ) / 1024 + 1 ) * 1024 ));
		Studio_AddKey( text, "MaxRange", range );
	}
	Studio_AddKey( text, "skyname", skyName && skyName[0] ? skyName : "desert" );
	Studio_AddKey( text, "wad", "" );
	Studio_AddKey( text, "studio_version", STU_COMPILER_VERSION );
	if( !shell )
	{
		char hash[16];
		snprintf( hash, sizeof( hash ), "%08x", (unsigned)Studio_TextureHash( ));
		Studio_AddKey( text, "studio_textures", hash ); // other pictures = compiled again
	}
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
		const std::array<int, 3> &off = entOff[i];
		int head[4];
		// box: six planes in a row; hull 0 as nodes, the others as clip nodes
		for( int h = 0; h < 4; h++ )
		{
			head[h] = h ? numClip : numNodes;
			for( int k = 0; k < 6; k++ )
			{
				const int a = k / 2;
				const bool hi = ( k & 1 ) != 0;
				int d = ( hi ? e.hi[a] : e.lo[a] ) + off[a];
				if( h ) d += hi ? -H[h - 1][a] : -H[h - 1][a + 3]; // grown by the player box
				const int out = h ? -1 : -( entLeaf + 1 );
				const int in = k == 5 ? ( h ? -2 : -1 ) : head[h] + k + 1;
				bytes_t &o = h ? W.L[9] : W.L[5];
				Put<int32_t>( o, W.planes.Get( a, d ));
				W.Child( o, hi ? out : in );  // front = greater
				W.Child( o, hi ? in : out );
				if( h ) { numClip++; continue; }
				for( int q = 0; q < 3; q++ ) W.Bound( o, e.lo[q] + off[q] );
				for( int q = 0; q < 3; q++ ) W.Bound( o, e.hi[q] + off[q] );
				W.Count( o, k ? 0 : entFaces[i].first );
				W.Count( o, k ? 0 : entFaces[i].second );
				numNodes++;
			}
		}
		for( int k = 0; k < 3; k++ ) Put<float>( M, (float)( e.lo[k] + off[k] ));
		for( int k = 0; k < 3; k++ ) Put<float>( M, (float)( e.hi[k] + off[k] ));
		for( int k = 0; k < 3; k++ ) Put<float>( M, 0 );
		for( int k = 0; k < 4; k++ ) Put<int32_t>( M, k == 0 && e.ofWorld ? heads[0] : head[k] );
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
	// Places for modes with random starts. The game takes its own points from the .nav file when the map has none (see
	// patch_studio.py, which also keeps these: spawn flag 4096)
	info.randomSpawns = 0;
	{
		std::vector<std::array<int, 3> > used;
		for( size_t i = 0; i < anywhere.size() && info.randomSpawns < 128; i++ )
		{
			std::vector<std::array<int, 3> > spot( 1, anywhere[i] );
			Studio_Spawns( m, spot, 1, used );
			if( spot.empty( )) continue;
			const std::array<int, 3> &p = spot[0];
			int shift[2] = { 0, 0 };
			Studio_SpawnPlace( m, p[0], p[1], p[2], shift );
			// to where there is most to see
			float far_ = -1;
			int yaw = 0;
			for( int k = 0; k < 16; k++ )
			{
				const float w = k * 0.392699f, dir[3] = { cosf( w ), sinf( w ), 0 }, org[3] = { p[0] + 0.5f, p[1] + 0.5f, p[2] + 1.9f };
				studioHit_t h;
				const float d = m.Ray( org, dir, 60.0f, h ) ? h.dist : 60.0f - 0.5f * fabsf( hypotf( org[0] + dir[0] * 20 - m.sx * 0.5f, org[1] + dir[1] * 20 - m.sy * 0.5f )) / ( m.sx + m.sy );
				if( d > far_ ) { far_ = d; yaw = k * 45 / 2; }
			}
			text += "{\n";
			Studio_AddKey( text, "classname", "info_spawn_point" );
			Studio_AddKey( text, "origin", Studio_Vec( p[0] * m.unit + m.unit / 2 + shift[0] + W.off[0], p[1] * m.unit + m.unit / 2 + shift[1] + W.off[1], p[2] * m.unit + 38 + W.off[2] ));
			Studio_AddKey( text, "angles", Studio_Vec( 0, yaw, 0 ));
			Studio_AddKey( text, "spawnflags", "4096" );
			text += "}\n";
			info.randomSpawns++;
		}
	}
	info.ctSpawns = (int)spawn[0].size(); info.tSpawns = (int)spawn[1].size();
	W.L[0].assign( text.begin(), text.end( ));
	W.L[0].push_back( 0 );

	// --- textures ---------------------------------------------------------------------------
	std::vector<uint8_t> usedTex( NUM_BSPTEX, 0 );
	// Big pictures need another step between the light samples (extra part of the file), which is
	// only known for version 30
	const auto texSize = [bsp2]( int t ) { const int w = Studio_TextureSize( t ), most = t == STUT_WATER || t == STUT_FALL ? STU_WATERTEX : STU_TEX; return bsp2 ? ( Studio_TextureSpan( t ) > 1 ? STU_TEX * Studio_TextureSpan( t ) : std::min( w, most )) : w; };
	std::vector<int> steps; // texels between two samples, when it is not 16
	for( size_t i = 0; i < faces.size(); i++ ) usedTex[faces[i].tex] = 1;
	{
		bytes_t &t = W.L[2];
		std::vector<bytes_t> tex( NUM_BSPTEX );
		for( int i = 0; i < NUM_BSPTEX; i++ )
		{
			if( !usedTex[i] ) continue;
			char name[16];
			memset( name, 0, sizeof( name ));
			strncpy( name, i == TEX_SKY ? "sky" : Studio_LevelName( i ), 15 );
			const int w = i == TEX_SKY ? 16 : texSize( i );
			tex[i].insert( tex[i].end(), name, name + 16 );
			Put<int32_t>( tex[i], w ); Put<int32_t>( tex[i], w );
			for( int k = 0, o = 40, s = w; k < 4; k++, s /= 2 ) { Put<int32_t>( tex[i], o ); o += s * s; }
			if( i == TEX_SKY ) { std::vector<uint8_t> blue( 16 * 16 * 4, 200 ); Studio_Palettize( tex[i], &blue[0], 16, false ); }
			else
			{
				bytes_t px( w * w * 4 );
				Studio_ScaleImage( Studio_TextureRGBA( i ), Studio_TextureSize( i ), Studio_TextureSize( i ), &px[0], w, w );
				uint8_t fog[4] = { 0, 0, 0, 48 };
				float c[3];
				Studio_Average( i, c );
				for( int k = 0; k < 3; k++ ) fog[k] = (uint8_t)( c[k] * 0.8f );
				Studio_Palettize( tex[i], &px[0], w, Studio_HasHoles( i ), i == STUT_WATER ? fog : NULL );
			}
			while( tex[i].size() & 3 ) tex[i].push_back( 0 );
		}
		Put<int32_t>( t, NUM_BSPTEX );
		int o = 4 + NUM_BSPTEX * 4;
		for( int i = 0; i < NUM_BSPTEX; i++ ) { Put<int32_t>( t, usedTex[i] ? o : -1 ); o += (int)tex[i].size(); }
		for( int i = 0; i < NUM_BSPTEX; i++ ) t.insert( t.end(), tex[i].begin(), tex[i].end( ));
	}
	bool fine = false; // a second set for pictures at half the size
	for( size_t i = 0; i < faces.size(); i++ ) fine |= faces[i].fine;
	for( int set = 0; set <= (int)fine; set++ ) for( int t = 0; t < NUM_BSPTEX; t++ ) for( int a = 0; a < 3; a++ )
	{
		float r[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
		const bool water = t == STUT_WATER || t == STUT_FALL, special = t == TEX_SKY || t == STUT_WATER;
		const int w = t == TEX_SKY ? STU_TEX : texSize( t );
		const float k = (float)w / ( water ? STU_WATERTEX : m.unit * Studio_TextureSpan( t == TEX_SKY ? 0 : t )) * ( set + 1 );
		if( t == STUT_FALL && a < 2 ) { r[2] = -k; r[a == 0 ? 5 : 4] = k; } // s goes down: the way it moves
		else
		{
			r[a == 0 ? 1 : 0] = k;
			r[4 + ( a == 2 ? 1 : 2 )] = -k;
		}
		for( int i = 0; i < 8; i++ ) Put<float>( W.L[6], r[i] );
		Put<int32_t>( W.L[6], t );
		Put<int16_t>( W.L[6], special ? 1 : 0 );
		int info16 = -1;
		const int step = t == STUT_FALL ? w / 4 : w / ( 2 * ( t == TEX_SKY ? 1 : Studio_TextureSpan( t )));
		if( !special && step != 16 && !bsp2 )
		{
			info16 = (int)( std::find( steps.begin(), steps.end(), step ) - steps.begin( ));
			if( info16 == (int)steps.size( )) steps.push_back( step );
		}
		Put<int16_t>( W.L[6], (int16_t)info16 );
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
		Put<int32_t>( W.L[1], p.Axis() < 3 ? p.Axis() : ( abs( p.n[2] ) > abs( p.n[0] ) + abs( p.n[1] ) ? 5 : ( abs( p.n[0] ) >= abs( p.n[1] ) ? 3 : 4 )));
	}

	info.faces = (int)faces.size(); info.nodes = numNodes; info.leafs = numLeafs; info.clipnodes = numClip; info.verts = (int)W.verts.size();
	info.bsp2 = bsp2;
	if( !bsp2 && ( numNodes > 32000 || numLeafs > 32000 || numClip > 32000 || W.verts.size() > 65000 || W.edges.size() > 250000 ||
		faces.size() > 65000 || marks.size() > 65000 || W.planes.list.size() > 65000 ))
		return false; // too big for version 30

	bytes_t faceInfo;
	for( size_t i = 0; i < steps.size(); i++ )
	{
		faceInfo.resize( faceInfo.size() + 16, 0 ); // name
		Put<uint16_t>( faceInfo, (uint16_t)steps[i] ); Put<uint16_t>( faceInfo, 16 ); Put<int16_t>( faceInfo, -1 );
	}

	bsp.clear();
	Put<int32_t>( bsp, bsp2 ? ( 'B' | 'S' << 8 | 'P' << 16 | '2' << 24 ) : 30 );
	const int extra = faceInfo.empty() ? 0 : 8 + 12 * 8; // second header, right after the first
	int ofs = 4 + 15 * 8 + extra;
	for( int i = 0; i < 15; i++ ) { Put<int32_t>( bsp, ofs ); Put<int32_t>( bsp, (int)W.L[i].size( )); ofs += ( (int)W.L[i].size() + 3 ) & ~3; }
	if( extra )
	{
		Put<int32_t>( bsp, 'X' | 'A' << 8 | 'S' << 16 | 'H' << 24 ); Put<int32_t>( bsp, 4 );
		for( int i = 0; i < 12; i++ ) { Put<int32_t>( bsp, i == 1 ? ofs : 0 ); Put<int32_t>( bsp, i == 1 ? (int)faceInfo.size() : 0 ); }
	}
	for( int i = 0; i < 15; i++ ) { while( W.L[i].size() & 3 ) W.L[i].push_back( 0 ); bsp.insert( bsp.end(), W.L[i].begin(), W.L[i].end( )); }
	bsp.insert( bsp.end(), faceInfo.begin(), faceInfo.end( ));
	return true;
}

#define STU_FREEROOF 10 // free blocks above the highest place a player can walk to
bool CStudioMap::Compile( bytes_t &bsp, const char *skyName, studioCompileInfo_t *info ) const
{
	studioCompileInfo_t tmp;
	memset( &tmp, 0, sizeof( tmp ));
	Studio_TextureRGBA( 0 );
	bool ok = Studio_WriteBSP( *this, bsp, skyName, false, false, tmp );
	// too many nodes for version 30. A high hall or a big roof: nobody gets there, so the players need no walls up there
	if( !ok && tmp.clipnodes && tmp.nodes <= 32000 )
	{
		const int high = Studio_HighestPlace( *this );
		if( high >= 0 && high + STU_FREEROOF < sz ) ok = Studio_WriteBSP( *this, bsp, skyName, false, false, tmp, high + STU_FREEROOF );
	}
	if( !ok && tmp.clipnodes ) // too many nodes for version 30: BSP2, which Xash3D also reads
		ok = Studio_WriteBSP( *this, bsp, skyName, false, true, tmp );
	if( info ) *info = tmp;
	return ok;
}

bool CStudioMap::CompileShell( bytes_t &bsp, const char *skyName )
{
	CStudioMap m;
	studioCompileInfo_t tmp;
	memset( &tmp, 0, sizeof( tmp ));
	m.sx = m.sy = STU_MAXXY / 4; m.sz = STU_MAXZ / 4; // four times as large blocks: much faster
	m.unit = STU_LARGE * 4;
	m.cells.assign( m.sx * m.sy * m.sz, STU_AIR );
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

	explicit CStudioWalk( const CStudioMap &map ) : full( false ), m( map ), q( map.unit / 4 ), nx( map.sx * 4 ), ny( map.sy * 4 ), reach( 0 ) {}
	bool Make( void );
	bool MakeNear( int blocks );            // only the land around the way between the starts and bomb places
	bool full;                              // more points were needed than there can be
	void Floors( std::vector<float> &out ); // highest floor a player gets to in every column, -1 = none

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
	int reach;                           // blocks, 0 = the whole map
	std::vector<std::array<int, 2> > marks;
	bool Far( int x, int y ) const;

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

bool CStudioWalk::MakeNear( int blocks )
{
	first.clear(); gaps.clear(); cells.clear(); column.clear(); grid.clear(); nodes.clear(); marks.clear();
	full = false;
	reach = blocks;
	bool start[2] = { false, false };
	for( int z = 0; z < m.sz; z++ ) for( int y = 0; y < m.sy; y++ ) for( int x = 0; x < m.sx; x++ )
	{
		const int b = m.Get( x, y, z );
		if(( b < STU_DEV_CT || b > STU_DEV_BOMBB ) && b != STU_DEV_RANDOM ) continue;
		if( b == STU_DEV_CT || b == STU_DEV_T ) start[b == STU_DEV_T] = true;
		const std::array<int, 2> p = { { x, y } };
		marks.push_back( p );
	}
	for( int t = 0; t < 2; t++ )
	{
		std::vector<std::array<int, 3> > spot;
		if( start[t] || !Studio_AutoSpawn( m, t == 1, spot )) continue;
		const std::array<int, 2> p = { { spot[0][0], spot[0][1] } };
		marks.push_back( p );
	}
	return Make();
}

// away from all lines between the marks
bool CStudioWalk::Far( int x, int y ) const
{
	if( !reach ) return false;
	for( size_t i = 0; i < marks.size(); i++ ) for( size_t k = i; k < marks.size(); k++ )
	{
		const float dx = (float)( marks[k][0] - marks[i][0] ), dy = (float)( marks[k][1] - marks[i][1] );
		const float px = (float)( x - marks[i][0] ), py = (float)( y - marks[i][1] ), l = dx * dx + dy * dy;
		const float t = l > 0 ? Clamp(( px * dx + py * dy ) / l, 0.0f, 1.0f ) : 0.0f;
		if( hypotf( px - dx * t, py - dy * t ) <= reach ) return false;
	}
	return true;
}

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
			if( Studio_IsOpen( b ))
			{
				// free space can lie between the small blocks
				float span[STU_PIECES][2];
				const int num = Studio_ShapeFill( m.Model( x / 4, y / 4, z ), ( x & 3 ) * 0.25f, ( y & 3 ) * 0.25f, ( x & 3 ) * 0.25f + 0.25f, ( y & 3 ) * 0.25f + 0.25f, span );
				if( !num ) open = true;
				for( int i = 0; i < num; i++ )
				{
					const float lo = ( z + span[i][0] ) * m.unit;
					if( lo > floor && ( open || span[i][0] > 0 )) { const gap_t g = { floor, lo }; gaps.push_back( g ); }
					floor = ( z + span[i][1] ) * m.unit;
					open = span[i][1] < 1;
				}
				continue;
			}
			float h = Studio_IsSolid( b ) || Studio_IsGlass( b ) ? 1.0f : 0.0f; // filled from below up to here
			if( Studio_IsModel( b ) || b == STU_WINDOW ) h = Studio_ShapeTop( m.Model( x / 4, y / 4, z ), ( x & 3 ) * 0.25f, ( y & 3 ) * 0.25f, ( x & 3 ) * 0.25f + 0.25f, ( y & 3 ) * 0.25f + 0.25f );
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
		if( Far( x, y )) continue;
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
		if( b == STU_DEV_CT || b == STU_DEV_T || b == STU_DEV_RANDOM ) open.push_back( cells[c].comp );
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
	full = nodes.size() >= WALK_MAX;
	if( full ) return false;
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
	full = nodes.size() >= WALK_MAX;
	if( full ) return false;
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

// everything a player can get to from the starts, without looking at every way as exactly as the bots need it
void CStudioWalk::Floors( std::vector<float> &out )
{
	Columns();
	Cells();
	out.assign( m.sx * m.sy, -1.0f );
	std::vector<int> queue;
	std::vector<char> seen( cells.size(), 0 ), ladder( m.sx * m.sy, 0 );
	std::vector<float> swim( cells.size( )); // height a player can jump from: the surface of the water
	for( size_t i = 0; i < cells.size(); i++ )
	{
		int z = (int)( cells[i].z / m.unit );
		swim[i] = cells[i].z;
		while( m.Get( cells[i].x, cells[i].y, z ) == STU_WATER ) swim[i] = (float)( ++z * m.unit );
	}
	for( int z = 0; z < m.sz; z++ ) for( int y = 0; y < m.sy; y++ ) for( int x = 0; x < m.sx; x++ )
	{
		const int b = m.Get( x, y, z );
		if( b == STU_DEV_LADDER ) ladder[y * m.sx + x] = 1;
		if( b != STU_DEV_CT && b != STU_DEV_T && b != STU_DEV_RANDOM ) continue;
		const int c = CellAt( x, y, (float)( z * m.unit ), m.unit * 2.0f );
		if( c >= 0 && !seen[c] ) { seen[c] = 1; queue.push_back( c ); }
	}
	if( queue.empty() && !cells.empty( )) // no starts yet: the largest place
	{
		std::vector<int> count( cells.size(), 0 );
		int best = 0;
		for( size_t i = 0; i < cells.size(); i++ )
			if( ++count[cells[i].comp] > count[cells[best].comp] ) best = (int)i;
		seen[best] = 1; queue.push_back( best );
	}
	for( size_t h = 0; h < queue.size(); h++ )
	{
		const cell_t &c = cells[queue[h]];
		float &top = out[c.y * m.sx + c.x];
		top = std::max( top, c.z );
		for( int k = 0; k < 4; k++ )
		{
			const int x = c.x + s_walkSide[k][0], y = c.y + s_walkSide[k][1];
			if( x < 0 || y < 0 || x >= m.sx || y >= m.sy ) continue;
			const bool climb = ladder[y * m.sx + x] || ladder[c.y * m.sx + c.x];
			const std::vector<int> &col = column[y * m.sx + x];
			for( size_t i = 0; i < col.size(); i++ )
			{
				const int n = col[i];
				if( seen[n] || ( !climb && cells[n].z > swim[queue[h]] + WALK_JUMP )) continue;
				// down: only when nothing is between the two heights
				bool open = true;
				for( int z = (int)( swim[n] / m.unit ) + 1; z < (int)( c.z / m.unit ) && open; z++ )
					open = !m.Blocked( x, y, z );
				if( open ) { seen[n] = 1; queue.push_back( n ); }
			}
		}
	}
}

// ---------------------------------------------------------------------------
// picture for the radar: overviews/studio/<id>.bmp + .txt, format of the pictures of the game
// ---------------------------------------------------------------------------
// The floors a player can walk on are bright (higher = brighter), walls and roofs are dark, so a
// tunnel or a house shows its floor and not its roof.
void CStudioMap::RadarMap( bytes_t &out, std::string &text, const char *image ) const
{
	enum { W = 1024, H = 768, MATS = 17, SHADES = 5, LINE = 253, KEY = 255 };
	enum { OPEN = 0, SHADE, WALL }; // SHADE: floor below leaves
	std::vector<float> floors;
	CStudioWalk walk( *this );
	walk.Floors( floors );

	// the picture covers 8192 x 6144 units at zoom 1; the map keeps a small empty border
	const float zoom = std::min( 8.0f, std::min( 8192.0f / (( sx + 2 ) * unit ), 6144.0f / (( sy + 2 ) * unit )));
	const float step = 8.0f / zoom / unit; // blocks per pixel
	char buf[512];
	snprintf( buf, sizeof( buf ), "// made by the map builder\nglobal\n{\n\tZOOM\t%.4f\n\tORIGIN\t0 0 0\n\tROTATED\t1\n}\n\nlayer\n{\n\tIMAGE\t\"%s\"\n\tHEIGHT\t0\n}\n", zoom, image );
	text = buf;

	uint8_t pal[256][4]; // b g r 0
	memset( pal, 0, sizeof( pal ));
	float leafs[3];
	Studio_Average( STUT_LEAVES, leafs );

	// the materials that are used most get a color, the others the nearest one
	std::vector<int> amount( STU_DECOR2_END, 0 );
	for( size_t i = 0; i < cells.size(); i++ ) amount[Studio_ShapeMaterial( cells[i] )]++;
	std::vector<std::pair<int, int> > order;
	for( int b = 1; b < STU_DECOR2_END; b++ )
		if( amount[b] && !Studio_IsDevice( b ) && !Studio_IsPlant( b )) order.push_back( std::make_pair( -amount[b], b ));
	std::sort( order.begin(), order.end( ));
	std::vector<int> number( STU_DECOR2_END, 1 );
	std::vector<std::array<float, 3> > colors;
	for( size_t i = 0; i < order.size(); i++ )
	{
		std::array<float, 3> c;
		Studio_Average( Studio_BlockTexture( order[i].second, 0 ), &c[0] );
		if( i < MATS - 1 ) { colors.push_back( c ); number[order[i].second] = (int)i + 1; continue; }
		float best = 1e30f;
		for( int k = 0; k < MATS - 1; k++ )
		{
			float d = 0;
			for( int j = 0; j < 3; j++ ) d += ( c[j] - colors[k][j] ) * ( c[j] - colors[k][j] );
			if( d < best ) { best = d; number[order[i].second] = k + 1; }
		}
	}
	for( int b = 1; b <= (int)colors.size(); b++ )
	{
		const float *c = &colors[b - 1][0];
		const float gray = ( c[0] + c[1] + c[2] ) / 3;
		for( int kind = 0; kind < 3; kind++ ) for( int s = 0; s < SHADES; s++ )
			for( int k = 0; k < 3; k++ )
			{
				float v;
				if( kind == WALL ) v = ( c[k] * 0.5f + gray * 0.5f ) * ( 0.30f + 0.03f * s );
				else v = ( kind == SHADE ? c[k] * 0.55f + leafs[k] * 0.45f : c[k] ) * ( 0.82f + 0.11f * s ) + 14;
				pal[(( b - 1 ) * 3 + kind ) * SHADES + s][2 - k] = (uint8_t)std::max( 0.0f, std::min( 225.0f, v )); // below 232: pure green is the empty color
			}
	}
	pal[LINE][0] = 20; pal[LINE][1] = 18; pal[LINE][2] = 18;
	pal[KEY][1] = 255;

	float lo = 1e6f, hi = 0;
	for( size_t i = 0; i < floors.size(); i++ ) if( floors[i] >= 0 ) { lo = std::min( lo, floors[i] ); hi = std::max( hi, floors[i] ); }
	const float range = std::max( hi - lo, unit * 4.0f );
	std::vector<uint8_t> color( sx * sy, (uint8_t)KEY );
	for( int y = 0; y < sy; y++ ) for( int x = 0; x < sx; x++ )
	{
		const float f = floors[y * sx + x];
		int z = sz - 1, kind = OPEN;
		if( f >= 0 )
		{
			bool leaves = false;
			for( z = sz - 1; z > 0 && ( z + 0.01f ) * unit >= f; z-- )
			{
				const int b = Get( x, y, z );
				if( Studio_IsLeaves( b ) || Studio_SmallLeaves( b )) { leaves = true; continue; }
				if( b == STU_WATER || Studio_IsModel( b )) break;
			}
			if( leaves ) kind = SHADE;
		}
		else kind = WALL;
		while( z > 0 && ( !Get( x, y, z ) || Studio_IsDevice( Get( x, y, z )) || Studio_IsPlant( Get( x, y, z )))) z--;
		int b = Get( x, y, z );
		if( !b || Studio_IsDevice( b ) || Studio_IsPlant( b )) continue;
		b = number[Studio_ShapeMaterial( b )];
		const float h = f >= 0 ? ( f - lo ) / range : (float)z / sz;
		color[y * sx + x] = (uint8_t)((( b - 1 ) * 3 + kind ) * SHADES + std::max( 0, std::min( SHADES - 1, (int)( h * SHADES ))));
	}

	out.clear();
	const int head = 14 + 40 + 1024;
	out.push_back( 'B' ); out.push_back( 'M' );
	Put<int32_t>( out, head + W * H ); Put<int32_t>( out, 0 ); Put<int32_t>( out, head );
	Put<int32_t>( out, 40 ); Put<int32_t>( out, W ); Put<int32_t>( out, H );
	Put<uint16_t>( out, 1 ); Put<uint16_t>( out, 8 );
	Put<int32_t>( out, 0 ); Put<int32_t>( out, W * H ); Put<int32_t>( out, 0 ); Put<int32_t>( out, 0 ); Put<int32_t>( out, 256 ); Put<int32_t>( out, 0 );
	out.insert( out.end(), &pal[0][0], &pal[0][0] + 1024 );
	out.resize( head + W * H, (uint8_t)KEY );
	for( int j = 0; j < H; j++ ) for( int i = 0; i < W; i++ ) // rows from below, like the map
	{
		const float px = ( i + 0.5f - W / 2 ) * step + sx * 0.5f, py = ( j + 0.5f - H / 2 ) * step + sy * 0.5f;
		const int x = (int)floorf( px ), y = (int)floorf( py );
		if( x < 0 || y < 0 || x >= sx || y >= sy ) continue;
		uint8_t c = color[y * sx + x];
		// line on the floor along walls and deep edges
		const float f = floors[y * sx + x];
		if( f >= 0 )
		{
			const float w = std::max( 0.22f, step * 1.01f );
			const int nx = px - x < w ? x - 1 : px - x > 1 - w ? x + 1 : x, ny = py - y < w ? y - 1 : py - y > 1 - w ? y + 1 : y;
			for( int k = 0; k < 2; k++ )
			{
				const int ax = k ? x : nx, ay = k ? ny : y;
				if( ax < 0 || ay < 0 || ax >= sx || ay >= sy || ( ax == x && ay == y )) continue;
				const float g = floors[ay * sx + ax];
				if( g < 0 || f - g > unit * 1.3f ) c = LINE;
			}
		}
		out[head + j * W + i] = c;
	}
}

bool CStudioMap::BotGraph( bytes_t &out ) const
{
	CStudioWalk w( *this );
	bool ok = w.Make();
	// a very large map: leave out the land far away from where the teams play
	for( int reach = 80; !ok && w.full && reach >= 10; reach = reach * 2 / 3 ) ok = w.MakeNear( reach );
	if( !ok ) return false;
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
