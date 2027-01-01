/*
PCStudioModels.cpp -- [cs16-studio] map builder: ready-made models (trees, vehicles, houses, things of a street).
See PCStudioMap.h. Trees and vehicles are made of half blocks (16 units), houses of whole blocks.
Front of everything: +x.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "PCStudioMap.h"

#include <math.h>
#include <string.h>
#include <algorithm>

// ---------------------------------------------------------------------------
// tools. Size in blocks; lower case coordinates of Half() are half blocks, of Cell() whole blocks
// ---------------------------------------------------------------------------
struct maker_t
{
	int sx, sy, sz;
	std::vector<studioPart_t> half;
	std::vector<int> cell; // whole cells, in place of the half blocks
	uint32_t seed;

	maker_t( int x, int y, int z, uint32_t s = 1 ) : sx( x ), sy( y ), sz( z ), half( x * y * z * 8, 0 ), cell( x * y * z, 0 ), seed( s * 7919u + 17u ) {}
	float Rnd( void ) { seed = seed * 1664525u + 1013904223u; return ( seed >> 12 & 0xfffff ) / 1048576.0f; }
	float Rnd( float lo, float hi ) { return lo + Rnd() * ( hi - lo ); }
	bool In( int x, int y, int z ) const { return x >= 0 && y >= 0 && z >= 0 && x < sx * 2 && y < sy * 2 && z < sz * 2; }
	int At( int x, int y, int z ) const { return In( x, y, z ) ? half[( z * sy * 2 + y ) * sx * 2 + x] : 0; }
	void Half( int x, int y, int z, int b ) { if( In( x, y, z )) half[( z * sy * 2 + y ) * sx * 2 + x] = (studioPart_t)b; }
	void Leaf( int x, int y, int z, int b ) { if( !At( x, y, z )) Half( x, y, z, b ); }
	// end not included
	void Box( int x0, int y0, int z0, int x1, int y1, int z1, int b ) { for( int z = z0; z < z1; z++ ) for( int y = y0; y < y1; y++ ) for( int x = x0; x < x1; x++ ) Half( x, y, z, b ); }
	void Cell( int x, int y, int z, int b ) { if( x >= 0 && y >= 0 && z >= 0 && x < sx && y < sy && z < sz ) cell[( z * sy + y ) * sx + x] = b ? b : -1; }
	void Cells( int x0, int y0, int z0, int x1, int y1, int z1, int b ) { for( int z = z0; z < z1; z++ ) for( int y = y0; y < y1; y++ ) for( int x = x0; x < x1; x++ ) Cell( x, y, z, b ); }

	// ball of leaves, in half blocks; rough: share of the outer leaves that are missing
	void Ball( float cx, float cy, float cz, float r, float rz, int leaf, int leaf2, float rough = 0.2f )
	{
		for( int z = (int)floorf( cz - rz ); z <= (int)( cz + rz ); z++ ) for( int y = (int)floorf( cy - r ); y <= (int)( cy + r ); y++ ) for( int x = (int)floorf( cx - r ); x <= (int)( cx + r ); x++ )
		{
			const float dx = ( x + 0.5f - cx ) / r, dy = ( y + 0.5f - cy ) / r, dz = ( z + 0.5f - cz ) / rz, d = dx * dx + dy * dy + dz * dz;
			// uneven in lumps, not leaf by leaf: every single cube costs up to five faces
			const float lump = sinf( x * 1.1f + cy ) * sinf( y * 1.05f + cx ) * cosf( z * 0.9f + cx );
			if( d > 1.0f + rough * ( lump - 0.15f )) continue;
			Leaf( x, y, z, leaf2 && dz > 0.45f ? leaf2 : leaf );
		}
	}
	// branch of half blocks; w: radius in half blocks, gets thinner
	void Limb( float x0, float y0, float z0, float x1, float y1, float z1, float w0, float w1, int b )
	{
		const int n = (int)( 2 * std::max( fabsf( x1 - x0 ), std::max( fabsf( y1 - y0 ), fabsf( z1 - z0 )))) + 1;
		for( int i = 0; i <= n; i++ )
		{
			const float t = (float)i / n, x = x0 + ( x1 - x0 ) * t, y = y0 + ( y1 - y0 ) * t, z = z0 + ( z1 - z0 ) * t, w = w0 + ( w1 - w0 ) * t;
			if( w <= 0.75f ) { Half( (int)floorf( x ), (int)floorf( y ), (int)floorf( z ), b ); continue; }
			for( int k = (int)floorf( z - w ); k <= (int)( z + w ); k++ ) for( int j = (int)floorf( y - w ); j <= (int)( y + w ); j++ ) for( int q = (int)floorf( x - w ); q <= (int)( x + w ); q++ )
				if(( q + 0.5f - x ) * ( q + 0.5f - x ) + ( j + 0.5f - y ) * ( j + 0.5f - y ) + ( k + 0.5f - z ) * ( k + 0.5f - z ) * 0.7f <= w * w ) Half( q, j, k, b );
		}
	}
	void Out( CStudioMap &m ) const
	{
		m.sx = sx; m.sy = sy; m.sz = sz;
		m.unit = STU_SMALL;
		m.cells.assign( sx * sy * sz, STU_AIR );
		for( int z = 0; z < sz; z++ ) for( int y = 0; y < sy; y++ ) for( int x = 0; x < sx; x++ )
		{
			const int whole = cell[( z * sy + y ) * sx + x];
			if( whole ) { m.Set( x, y, z, std::max( whole, 0 )); continue; }
			studioPart_t part[8];
			for( int i = 0; i < 8; i++ ) part[i] = (studioPart_t)At( x * 2 + ( i & 1 ), y * 2 + ( i >> 1 & 1 ), z * 2 + ( i >> 2 ));
			m.Set( x, y, z, std::max( Studio_MiniCell( part ), 0 ));
		}
		// no empty layers above
		bool empty = true;
		while( m.sz > 1 && empty )
		{
			for( int i = m.Index( 0, 0, m.sz - 1 ); i < m.sx * m.sy * m.sz && empty; i++ ) empty = m.cells[i] == STU_AIR;
			if( empty ) { m.sz--; m.cells.resize( m.sx * m.sy * m.sz ); }
		}
	}
};
#define SHAPE( b, kind, dir ) Studio_MakeShape( b, kind, dir )
#define UNDER( b, kind, dir ) Studio_MakeShape( b, kind, dir, true )
enum { PX = 0, PY, NX, NY }; // directions of shapes (they go up to it) and items

// ---------------------------------------------------------------------------
// trees
// ---------------------------------------------------------------------------
static void Roots( maker_t &k, float x, float y, int num, float len, float w, int b, float turn = 0.4f )
{
	for( int i = 0; i < num; i++ )
	{
		const float g = turn + i * 6.2831853f / num, l = len * k.Rnd( 0.75f, 1.1f );
		k.Limb( x, y, len * 0.55f, x + cosf( g ) * l, y + sinf( g ) * l, 0, w, 0.5f, b );
	}
}

static void Tree_Young( CStudioMap &m )
{
	maker_t k( 5, 5, 6, 3 );
	k.Limb( 5, 5, 0, 5, 5, 6, 0.5f, 0.5f, STU_LOG );
	k.Limb( 5, 5, 4, 6, 5, 5, 0.5f, 0.5f, STU_LOG );
	k.Ball( 5.5f, 5.5f, 8, 3.4f, 3.2f, STU_LEAFLIGHT, 0, 0.45f );
	k.Ball( 4.5f, 6, 6, 2.6f, 1.8f, STU_LEAFLIGHT, 0, 0.5f );
	k.Out( m );
}

static void Broad( CStudioMap &m, int bark, int leaf, int leaf2, uint32_t seed, float high = 1.0f )
{
	maker_t k( 11, 11, 13, seed );
	const float c = 11, top = 11 * high;
	k.Box( 10, 10, 0, 12, 12, (int)top + 4, bark );
	Roots( k, c, c, 5, 3.2f, 0.8f, bark );
	static const float crown[6][4] = { { 0, 0, 6.5f, 5.6f }, { 5.2f, 1.2f, 2.6f, 4.3f }, { -4.4f, 3.6f, 3.0f, 4.4f }, { -3.4f, -5.0f, 2.2f, 4.2f }, { 3.2f, -4.2f, 4.4f, 4.0f }, { 1.0f, 5.6f, 1.2f, 3.6f } };
	for( int i = 1; i < 6; i++ ) k.Limb( c, c, top - 2 + ( i & 1 ), c + crown[i][0], c + crown[i][1], top + crown[i][2], 0.9f, 0.5f, bark );
	for( int i = 0; i < 6; i++ ) k.Ball( c + crown[i][0], c + crown[i][1], top + crown[i][2], crown[i][3], crown[i][3] * 0.74f, leaf, leaf2, 0.2f );
	k.Out( m );
}
static void Tree_Broad( CStudioMap &m ) { Broad( m, STU_LOG, STU_LEAFDARK, STU_LEAFLIGHT, 11 ); }
static void Tree_Maple( CStudioMap &m ) { Broad( m, STU_LOG, STU_LEAFAUTUMN, 0, 23 ); }

static void Tree_Birch( CStudioMap &m )
{
	maker_t k( 7, 7, 12, 31 );
	k.Box( 6, 6, 0, 8, 8, 17, STU_BIRCH );
	k.Limb( 7, 7, 10, 11, 8, 14, 0.5f, 0.5f, STU_BIRCH ); k.Limb( 7, 7, 12, 3, 5, 16, 0.5f, 0.5f, STU_BIRCH );
	k.Ball( 7, 7, 18.5f, 4.2f, 4.6f, STU_LEAFLIGHT, 0 ); k.Ball( 10, 8, 14.5f, 3.2f, 2.8f, STU_LEAFLIGHT, 0 ); k.Ball( 3.6f, 5.4f, 16, 3.2f, 2.8f, STU_LEAFLIGHT, 0 ); k.Ball( 7, 10, 12.5f, 2.6f, 2, STU_LEAFLIGHT, 0 );
	k.Out( m );
}

static void Tree_Pine( CStudioMap &m )
{
	maker_t k( 9, 9, 14, 5 );
	k.Box( 8, 8, 0, 10, 10, 22, STU_OLDBARK );
	Roots( k, 9, 9, 4, 2.6f, 0.7f, STU_OLDBARK, 0 );
	for( int z = 5; z < 26; z++ )
	{
		const int step = ( z - 5 ) % 4; // skirts of branches
		const float r = z > 19 ? ( 26.5f - z ) * 0.5f : ( 28 - z ) * 0.34f + 1.0f - step * 0.95f;
		if( step == 3 && z < 20 ) continue;
		for( int y = 0; y < 18; y++ ) for( int x = 0; x < 18; x++ )
		{
			const float d = hypotf( x - 8.5f, y - 8.5f );
			if( d > r + ( step == 0 && z < 20 && (( x ^ y ) & 2 ) ? -1.0f : 0.0f )) continue;
			k.Leaf( x, y, z, STU_LEAFPINE );
		}
	}
	k.Out( m );
}

static void Tree_Palm( CStudioMap &m )
{
	maker_t k( 11, 11, 11, 7 );
	float x = 8, y = 10;
	for( int z = 0; z < 17; z++ )
	{
		x = 8 + 4.0f * powf( z / 17.0f, 1.6f );
		const int ix = (int)x, iy = (int)y;
		k.Half( ix, iy, z, STU_PALMBARK ); k.Half( ix + 1, iy, z, STU_PALMBARK );
		if( z < 12 ) { k.Half( ix, iy + 1, z, STU_PALMBARK ); k.Half( ix + 1, iy + 1, z, STU_PALMBARK ); }
	}
	Roots( k, 9, 11, 4, 1.8f, 0.5f, STU_PALMBARK );
	x = 12; y = 10.5f;
	for( int i = 0; i < 9; i++ )
	{
		const float g = i * 0.698f, l = i & 1 ? 8.0f : 9.5f, rise = i & 1 ? 2.6f : 1.4f;
		for( float d = 0; d <= l; d += 0.5f )
		{
			const float t = d / l, z = 17 + rise * sinf( t * 2.0f ) * 1.4f - 6.5f * t * t;
			const int px = (int)floorf( x + cosf( g ) * d ), py = (int)floorf( y + sinf( g ) * d ), pz = (int)floorf( z );
			k.Leaf( px, py, pz, STU_LEAFLIGHT );
			if( t > 0.2f && t < 0.75f ) k.Leaf( (int)floorf( px + 0.5f - sinf( g ) * 0.9f ), (int)floorf( py + 0.5f + cosf( g ) * 0.9f ), pz, STU_LEAFLIGHT );
		}
	}
	for( int i = 0; i < 4; i++ ) k.Half( 12 + ( i < 2 ? 1 : -1 ), 10 + ( i & 1 ? 1 : -1 ), 15, SHAPE( STU_LOG, STU_ROUND, 2 )); // coconuts
	k.Out( m );
}

static void Tree_Sakura( CStudioMap &m )
{
	maker_t k( 12, 11, 11, 13 );
	k.Limb( 11, 11, 0, 9.5f, 11, 5, 1.1f, 1, STU_OLDBARK ); k.Limb( 9.5f, 11, 5, 12, 11, 10, 1, 0.9f, STU_OLDBARK );
	Roots( k, 11, 11, 5, 3, 0.7f, STU_OLDBARK );
	static const float c[6][4] = { { 12, 11, 15, 5 }, { 18, 9, 11.5f, 4.4f }, { 5, 13.5f, 11.5f, 4.4f }, { 8, 5, 13, 4 }, { 16, 16.5f, 13, 4 }, { 12, 7, 11, 3 } };
	for( int i = 1; i < 6; i++ ) k.Limb( 11, 11, 7, c[i][0], c[i][1], c[i][2] - 0.5f, 0.8f, 0.5f, STU_OLDBARK );
	for( int i = 0; i < 6; i++ ) k.Ball( c[i][0], c[i][1], c[i][2], c[i][3], c[i][3] * 0.62f, STU_LEAFPINK, 0, 0.22f );
	k.Out( m );
}

static void Tree_Willow( CStudioMap &m )
{
	maker_t k( 12, 12, 11, 17 );
	k.Limb( 12, 12, 0, 12, 12, 13, 1.4f, 1, STU_OLDBARK );
	Roots( k, 12, 12, 6, 3.6f, 0.8f, STU_OLDBARK );
	for( int i = 0; i < 5; i++ ) { const float g = i * 1.2566f; k.Limb( 12, 12, 10, 12 + cosf( g ) * 6, 12 + sinf( g ) * 6, 15, 0.8f, 0.5f, STU_OLDBARK ); }
	k.Ball( 12, 12, 16, 9.5f, 4.6f, STU_LEAFLIGHT, STU_LEAFDARK, 0.25f );
	for( int i = 0; i < 34; i++ ) // hanging twigs
	{
		const float g = i * 1.1f, r = i % 3 == 0 ? 7.2f : 9.3f;
		const int x = (int)( 12 + cosf( g ) * r ), y = (int)( 12 + sinf( g ) * r ), low = 3 + (int)k.Rnd( 0, 7 );
		for( int z = low; z < 16; z++ ) k.Leaf( x, y, z, STU_LEAFLIGHT );
	}
	k.Out( m );
}

static void Tree_Ancient( CStudioMap &m )
{
	maker_t k( 19, 19, 17, 41 );
	const float c = 19;
	// thick trunk, leaning a little, with a hole at the foot
	for( int z = 0; z < 17; z++ )
	{
		const float r = 3.0f + 2.6f * expf( -z * 0.35f ) + ( z > 13 ? ( z - 13 ) * 0.25f : 0 ), cx = c + 0.8f * sinf( z * 0.35f ), cy = c + 0.6f * cosf( z * 0.3f );
		for( int y = 10; y < 28; y++ ) for( int x = 10; x < 28; x++ )
		{
			const float dx = x + 0.5f - cx, dy = y + 0.5f - cy, g = atan2f( dy, dx );
			if( hypotf( dx, dy ) < r * ( 1.0f + 0.16f * sinf( g * 5 + z * 0.25f ))) k.Half( x, y, z, STU_OLDBARK );
		}
	}
	for( int i = 0; i < 9; i++ ) // roots above the ground
	{
		const float g = 0.35f + i * 0.698f, l = k.Rnd( 7.5f, 11.5f ), b = k.Rnd( -0.35f, 0.35f );
		const float mx = c + cosf( g ) * l * 0.55f, my = c + sinf( g ) * l * 0.55f;
		k.Limb( c + cosf( g ) * 3, c + sinf( g ) * 3, 4, mx, my, 1.2f, 1.5f, 1.0f, STU_OLDBARK );
		k.Limb( mx, my, 1.2f, c + cosf( g + b ) * l, c + sinf( g + b ) * l, 0, 1.0f, 0.5f, STU_OLDBARK );
	}
	k.Box( 22, 18, 0, 30, 21, 5, 0 ); k.Box( 22, 18, 5, 30, 20, 6, 0 ); // hollow, open to +x
	static const float crown[9][4] = { { 0, 0, 27, 7.5f }, { 11, 1, 20, 6.6f }, { 7.5f, 9, 22, 6.4f }, { -2.5f, 11.2f, 20, 6.4f }, { -11, 4, 22, 6.6f }, { -9, -7, 20, 6.4f }, { 0, -11.4f, 22, 6.4f }, { 9, -8, 21, 6.2f }, { -3, 2, 24, 7 } };
	for( int i = 1; i < 9; i++ )
	{
		const float x = c + crown[i][0], y = c + crown[i][1], z = crown[i][2];
		k.Limb( c, c, 13, c + crown[i][0] * 0.5f, c + crown[i][1] * 0.5f, 17 + ( i & 1 ), 2.1f, 1.3f, STU_OLDBARK );
		k.Limb( c + crown[i][0] * 0.5f, c + crown[i][1] * 0.5f, 17 + ( i & 1 ), x, y, z, 1.3f, 0.5f, STU_OLDBARK );
	}
	for( int i = 0; i < 9; i++ ) k.Ball( c + crown[i][0], c + crown[i][1], crown[i][2], crown[i][3], crown[i][3] * 0.55f, STU_LEAFDARK, STU_LEAFLIGHT, 0.16f );
	for( int i = 0; i < 18; i++ ) // roots from the branches
	{
		const float g = i * 2.4f, r = 5.5f + ( i % 6 ) * 1.3f;
		const int x = (int)( c + cosf( g ) * r ), y = (int)( c + sinf( g ) * r ), low = i % 5 == 0 ? 0 : 7 + (int)k.Rnd( 0, 8 );
		int z = 24;
		while( z > low && k.At( x, y, z ) != STU_OLDBARK && k.At( x, y, z ) != STU_LEAFDARK ) z--;
		for( ; z >= low; z-- ) k.Leaf( x, y, z, i % 3 ? (int)STU_LEAFDARK : (int)STU_OLDBARK );
	}
	k.Out( m );
}

static void Tree_Bamboo( CStudioMap &m )
{
	maker_t k( 5, 5, 10, 19 );
	static const int at[9][3] = { { 4, 4, 18 }, { 6, 5, 15 }, { 2, 6, 14 }, { 7, 2, 16 }, { 3, 1, 13 }, { 5, 8, 17 }, { 8, 7, 12 }, { 1, 3, 11 }, { 8, 4, 13 } };
	for( int i = 0; i < 9; i++ )
	{
		const int x = at[i][0], y = at[i][1], h = at[i][2];
		for( int z = 0; z < h; z++ ) k.Half( x, y, z, STU_BAMBOO );
		for( int q = 0; q < 6; q++ )
		{
			const int z = h - 1 - q * 2, d = ( i + q ) & 3;
			if( z > h / 2 ) k.Leaf( x + ( d == 0 ) - ( d == 2 ), y + ( d == 1 ) - ( d == 3 ), z, q & 1 ? (int)STU_LEAFLIGHT : (int)STU_LEAFDARK );
		}
		k.Leaf( x, y, h, STU_LEAFLIGHT );
	}
	k.Out( m );
}

static void Tree_Dead( CStudioMap &m )
{
	maker_t k( 9, 9, 10, 29 );
	k.Limb( 9, 9, 0, 9.5f, 9, 9, 1.3f, 0.9f, STU_OLDBARK );
	Roots( k, 9, 9, 6, 4, 0.8f, STU_OLDBARK );
	static const float b[6][3] = { { 15.5f, 10, 15 }, { 3, 12, 14 }, { 7, 2.5f, 15 }, { 12, 15, 17 }, { 10, 8, 19 }, { 14, 4, 12 } };
	for( int i = 0; i < 6; i++ )
	{
		const float mx = 9 + ( b[i][0] - 9 ) * 0.5f, my = 9 + ( b[i][1] - 9 ) * 0.5f, mz = 8 + ( b[i][2] - 8 ) * 0.4f;
		k.Limb( 9, 9, 7, mx, my, mz, 0.8f, 0.6f, STU_OLDBARK ); k.Limb( mx, my, mz, b[i][0], b[i][1], b[i][2], 0.5f, 0.5f, STU_OLDBARK );
		k.Limb( mx, my, mz, mx + ( b[i][1] - 9 ) * 0.35f, my - ( b[i][0] - 9 ) * 0.35f, mz + 4, 0.5f, 0.5f, STU_OLDBARK );
	}
	k.Out( m );
}

// ---------------------------------------------------------------------------
// vehicles: 1 m is about 40 units; wheels are one block high. Wide as 3 blocks
// ---------------------------------------------------------------------------
static void Axle( maker_t &k, int x )
{
	k.Box( x * 2, 2, 1, x * 2 + 2, 4, 2, STU_CARBLACK );
	k.Cell( x, 0, 0, STU_ITEM( STU_I_WHEEL, NY )); k.Cell( x, k.sy - 1, 0, STU_ITEM( STU_I_WHEEL, PY ));
}
// glass cabin between x0 and x1 (half blocks) from z on, two half blocks high, slanted in front and behind
static void Cabin( maker_t &k, int x0, int x1, int z, int body, bool slant0 )
{
	const int g = STU_CARGLASS;
	for( int i = 0; i < 2; i++ ) for( int y = 0; y < 6; y++ )
	{
		for( int x = x0 + ( slant0 ? i : 0 ); x < x1 - i; x++ ) k.Half( x, y, z + i, g );
		if( slant0 ) k.Half( x0 + i, y, z + i, SHAPE( g, STU_SLOPE, PX ));
		k.Half( x1 - 1 - i, y, z + i, SHAPE( g, STU_SLOPE, NX ));
	}
	for( int i = 0; i < 2; i++ ) for( int s = 0; s < 6; s += 5 ) { k.Half( ( x0 + x1 ) / 2, s, z + i, body ); if( !slant0 ) k.Half( x0, s, z + i, body ); }
	for( int y = 0; y < 6; y++ ) for( int x = x0 + ( slant0 ? 2 : 0 ); x < x1 - 2; x++ ) k.Half( x, y, z + 2, SHAPE( body, STU_HALF, 0 ));
}
static void Lights( maker_t &k, int front, int z )
{
	for( int s = 0; s < 6; s += 5 ) { k.Half( front, s, z, STU_HEADLIGHT ); k.Half( 0, s, z, STU_TAILLIGHT ); }
}
// kind: 0 private, 1 taxi, 2 police
static void Sedan( CStudioMap &m, int body, int kind )
{
	maker_t k( 7, 3, 4 );
	k.Box( 0, 0, 1, 14, 6, 3, body );
	k.Box( 0, 0, 1, 1, 6, 2, STU_CARBLACK ); k.Box( 13, 0, 1, 14, 6, 2, STU_CARBLACK ); // bumpers
	if( kind == 2 ) { k.Box( 5, 0, 1, 9, 1, 3, STU_CARBLACK ); k.Box( 5, 5, 1, 9, 6, 3, STU_CARBLACK ); }
	if( kind == 1 ) for( int x = 4; x < 10; x++ ) for( int s = 0; s < 6; s += 5 ) k.Half( x, s, 1, x & 1 ? (int)STU_CARBLACK : (int)STU_CARWHITE );
	Axle( k, 1 ); Axle( k, 5 );
	Lights( k, 13, 2 );
	k.Box( 13, 2, 2, 14, 4, 3, STU_GRILLE );
	Cabin( k, 2, 11, 3, body, true );
	if( kind == 1 ) k.Box( 6, 2, 5, 7, 4, 6, STU_LAMP );
	if( kind == 2 ) { k.Box( 6, 1, 5, 7, 3, 6, STU_TAILLIGHT ); k.Box( 6, 3, 5, 7, 5, 6, STU_NEONBLUE ); }
	k.Out( m );
}
static void Car_Red( CStudioMap &m ) { Sedan( m, STU_CARRED, 0 ); }
static void Car_Blue( CStudioMap &m ) { Sedan( m, STU_CARBLUE, 0 ); }
static void Car_Taxi( CStudioMap &m ) { Sedan( m, STU_CARYELLOW, 1 ); }
static void Car_Police( CStudioMap &m ) { Sedan( m, STU_CARWHITE, 2 ); }

static void Car_Pickup( CStudioMap &m )
{
	maker_t k( 8, 3, 4 );
	const int b = STU_CARBLACK, c = STU_CARBLUE;
	k.Box( 0, 0, 1, 16, 6, 3, c );
	k.Box( 0, 0, 1, 1, 6, 2, b ); k.Box( 15, 0, 1, 16, 6, 2, b );
	k.Box( 0, 0, 3, 7, 6, 4, c ); k.Box( 1, 1, 2, 6, 5, 4, 0 ); k.Box( 1, 1, 1, 6, 5, 2, STU_STEELPLATE ); // loading space
	Axle( k, 1 ); Axle( k, 6 );
	Lights( k, 15, 2 );
	k.Box( 15, 2, 2, 16, 4, 3, STU_GRILLE );
	Cabin( k, 7, 13, 3, c, false );
	k.Box( 2, 1, 2, 4, 3, 4, STU_CRATE );
	k.Out( m );
}
static void Car_Van( CStudioMap &m )
{
	maker_t k( 8, 3, 4 );
	const int c = STU_CARWHITE;
	k.Box( 0, 0, 1, 16, 6, 3, c ); k.Box( 0, 0, 3, 13, 6, 6, c );
	k.Box( 0, 0, 1, 1, 6, 2, STU_CARBLACK ); k.Box( 15, 0, 1, 16, 6, 2, STU_CARBLACK );
	for( int s = 0; s < 6; s += 5 )
	{
		k.Box( 0, s, 2, 15, s + 1, 3, STU_CARRED );
		k.Box( 10, s, 3, 13, s + 1, 5, STU_CARGLASS );
		k.Half( 4, s, 4, STU_CARRED ); k.Half( 3, s, 4, STU_CARRED ); k.Half( 5, s, 4, STU_CARRED ); k.Half( 4, s, 3, STU_CARRED ); k.Half( 4, s, 5, STU_CARRED ); // cross
	}
	for( int y = 0; y < 6; y++ ) { k.Half( 14, y, 3, SHAPE( STU_CARGLASS, STU_SLOPE, NX )); k.Half( 13, y, 3, STU_CARGLASS ); k.Half( 13, y, 4, SHAPE( STU_CARGLASS, STU_SLOPE, NX )); k.Half( 12, y, 4, STU_CARGLASS ); k.Half( 12, y, 5, SHAPE( c, STU_SLOPE, NX )); }
	k.Box( 0, 1, 4, 1, 5, 5, STU_CARGLASS );
	Axle( k, 1 ); Axle( k, 6 );
	Lights( k, 15, 2 );
	k.Box( 15, 2, 2, 16, 4, 3, STU_GRILLE );
	k.Box( 10, 1, 6, 11, 3, 7, STU_TAILLIGHT ); k.Box( 10, 3, 6, 11, 5, 7, STU_NEONBLUE );
	k.Out( m );
}
// cab of a truck in front: x0 .. x0 + 6 half blocks
static void Cab( maker_t &k, int x0, int c )
{
	k.Box( x0, 0, 1, x0 + 6, 6, 8, c );
	k.Box( x0 + 5, 0, 1, x0 + 6, 6, 2, STU_CARBLACK );
	k.Box( x0 + 5, 1, 2, x0 + 6, 5, 4, STU_GRILLE );
	k.Half( x0 + 5, 0, 2, STU_HEADLIGHT ); k.Half( x0 + 5, 5, 2, STU_HEADLIGHT );
	for( int y = 0; y < 6; y++ ) { k.Half( x0 + 5, y, 4, SHAPE( STU_CARGLASS, STU_SLOPE_HIGH, NX )); k.Half( x0 + 5, y, 5, SHAPE( STU_CARGLASS, STU_SLOPE_LOW, NX )); k.Half( x0 + 5, y, 6, 0 ); k.Half( x0 + 5, y, 7, 0 ); k.Half( x0 + 4, y, 7, SHAPE( c, STU_SLOPE, NX )); k.Box( x0 + 4, y, 5, x0 + 5, y + 1, 7, STU_CARGLASS ); }
	for( int s = 0; s < 6; s += 5 ) k.Box( x0 + 2, s, 4, x0 + 4, s + 1, 6, STU_CARGLASS );
}
static void Car_Truck( CStudioMap &m )
{
	maker_t k( 10, 3, 5 );
	k.Box( 0, 1, 1, 14, 5, 2, STU_CARBLACK );
	k.Box( 0, 0, 2, 13, 6, 3, STU_STEELPLATE );
	k.Box( 0, 0, 3, 13, 6, 9, STU_CARWHITE );
	for( int s = 0; s < 6; s += 5 ) { k.Box( 0, s, 5, 13, s + 1, 6, STU_CARBLUE ); k.Half( 0, s, 2, STU_TAILLIGHT ); }
	k.Box( 0, 1, 3, 1, 5, 8, STU_SHUTTER );
	Cab( k, 14, STU_CARBLUE );
	k.Box( 13, 2, 2, 14, 4, 5, STU_CARBLACK );
	Axle( k, 1 ); Axle( k, 2 ); Axle( k, 8 );
	k.Out( m );
}
static void Car_Container( CStudioMap &m )
{
	maker_t k( 15, 3, 5 );
	k.Box( 0, 1, 1, 24, 5, 2, STU_CARBLACK );
	k.Box( 0, 0, 2, 22, 6, 3, STU_CARBLACK );
	k.Box( 0, 0, 3, 22, 6, 9, STU_CONTRED );
	k.Box( 0, 2, 3, 1, 3, 9, STU_STEELPLATE ); k.Box( 0, 3, 3, 1, 4, 9, STU_STEELPLATE );
	for( int s = 0; s < 6; s += 5 ) k.Half( 0, s, 2, STU_TAILLIGHT );
	Cab( k, 24, STU_CARRED );
	k.Box( 23, 0, 5, 24, 1, 9, STU_STEELPLATE ); k.Box( 23, 5, 5, 24, 6, 9, STU_STEELPLATE );
	Axle( k, 1 ); Axle( k, 2 ); Axle( k, 3 ); Axle( k, 10 ); Axle( k, 13 );
	k.Out( m );
}
static void Car_Bus( CStudioMap &m )
{
	maker_t k( 12, 3, 5 );
	const int c = STU_CARBLUE;
	k.Box( 0, 0, 1, 24, 6, 9, c );
	k.Box( 0, 0, 8, 24, 6, 9, STU_CARWHITE );
	k.Box( 0, 0, 3, 24, 6, 4, STU_CARWHITE );
	for( int s = 0; s < 6; s += 5 )
	{
		k.Box( 1, s, 5, 23, s + 1, 7, STU_CARGLASS );
		for( int x = 4; x < 22; x += 4 ) k.Box( x, s, 5, x + 1, s + 1, 7, c );
	}
	k.Box( 0, 1, 5, 1, 5, 7, STU_CARGLASS );
	k.Box( 23, 0, 4, 24, 6, 7, STU_CARGLASS ); k.Box( 23, 1, 7, 24, 5, 8, STU_LAMP );
	k.Box( 20, 5, 2, 22, 6, 7, STU_CARGLASS ); k.Box( 11, 5, 2, 13, 6, 7, STU_CARGLASS ); // doors
	k.Box( 23, 0, 1, 24, 6, 2, STU_CARBLACK ); k.Box( 0, 0, 1, 1, 6, 2, STU_CARBLACK );
	for( int y = 0; y < 6; y++ ) { k.Half( 23, y, 8, SHAPE( STU_CARWHITE, STU_SLOPE, NX )); k.Half( 0, y, 8, SHAPE( STU_CARWHITE, STU_SLOPE, PX )); }
	Lights( k, 23, 2 );
	k.Box( 5, 1, 9, 11, 5, 10, SHAPE( STU_CARWHITE, STU_HALF, 0 )); // air conditioning
	Axle( k, 2 ); Axle( k, 9 );
	k.Out( m );
}
static void Car_Bike( CStudioMap &m )
{
	maker_t k( 4, 2, 3 );
	const int c = STU_CARRED, b = STU_CARBLACK;
	k.Cell( 0, 0, 0, STU_ITEM( STU_I_WHEEL, PY )); k.Cell( 3, 0, 0, STU_ITEM( STU_I_WHEEL, PY ));
	k.Box( 2, 1, 0, 6, 2, 1, STU_STEELPLATE ); k.Box( 2, 1, 1, 6, 2, 2, c ); // engine
	k.Half( 1, 1, 2, c ); k.Half( 0, 1, 2, SHAPE( STU_TAILLIGHT, STU_SLOPE, PX )); k.Half( 2, 1, 2, c ); k.Half( 4, 1, 2, c ); k.Half( 5, 1, 2, c ); k.Half( 3, 1, 2, c );
	for( int x = 1; x < 4; x++ ) k.Half( x, 1, 3, SHAPE( b, STU_HALF, 0 )); // seat
	k.Half( 4, 1, 3, SHAPE( c, STU_SLOPE, PX )); k.Half( 5, 1, 3, c );
	k.Half( 6, 1, 2, SHAPE( c, STU_SLOPE_HIGH, NX )); k.Half( 6, 1, 3, STU_HEADLIGHT );
	k.Half( 5, 0, 4, SHAPE( b, STU_HALF, 0 )); k.Half( 5, 1, 4, SHAPE( b, STU_HALF, 0 )); k.Half( 5, 2, 4, SHAPE( b, STU_HALF, 0 )); // handle
	k.Out( m );
}

// ---------------------------------------------------------------------------
// houses: layer 0 is the floor (goes into the ground), rooms are 3 blocks high and can be entered
// ---------------------------------------------------------------------------
static void Walls( maker_t &k, int x0, int y0, int z0, int x1, int y1, int z1, int b )
{
	k.Cells( x0, y0, z0, x1, y0 + 1, z1, b ); k.Cells( x0, y1 - 1, z0, x1, y1, z1, b );
	k.Cells( x0, y0, z0, x0 + 1, y1, z1, b ); k.Cells( x1 - 1, y0, z0, x1, y1, z1, b );
}

static void House_Tiled( CStudioMap &m )
{
	maker_t k( 12, 11, 11 );
	const int w = STU_PAINTYELLOW;
	k.Cells( 1, 1, 0, 11, 10, 1, STU_REDTILE );
	Walls( k, 1, 1, 1, 10, 10, 5, w );
	k.Cells( 1, 1, 0, 10, 10, 1, STU_REDTILE );
	k.Cells( 9, 4, 1, 10, 6, 4, STU_DOORWOOD ); // front
	k.Cells( 9, 7, 2, 10, 9, 4, STU_WINDOW ); k.Cells( 9, 2, 2, 10, 3, 4, STU_WINDOW );
	for( int y = 1; y < 10; y += 8 ) { k.Cells( 3, y, 2, 5, y + 1, 4, STU_WINDOW ); k.Cells( 6, y, 2, 8, y + 1, 4, STU_WINDOW ); }
	k.Cells( 1, 4, 2, 2, 6, 4, STU_WINDOW );
	k.Cells( 1, 1, 5, 10, 10, 6, STU_PLANK ); // ceiling
	// roof over the long side, 1 block over the walls
	for( int i = 0; i < 6; i++ )
	{
		const int z = 5 + i;
		for( int x = 0; x < 12; x++ )
		{
			if( i == 5 ) { k.Cell( x, 5, z, SHAPE( STU_ROOF, STU_HALF, 0 )); continue; }
			k.Cell( x, i, z, SHAPE( STU_ROOF, STU_SLOPE, PY )); k.Cell( x, 10 - i, z, SHAPE( STU_ROOF, STU_SLOPE, NY ));
			if( i ) { k.Cell( x, i, z - 1, UNDER( STU_ROOF, STU_SLOPE, NY )); k.Cell( x, 10 - i, z - 1, UNDER( STU_ROOF, STU_SLOPE, PY )); }
		}
		if( i && i < 5 ) for( int y = i + 1; y < 10 - i; y++ ) { k.Cell( 1, y, z, w ); k.Cell( 9, y, z, w ); } // gable
	}
	for( int x = 0; x < 12; x++ ) k.Cell( x, 5, 9, STU_ROOF );
	k.Cells( 1, 1, 5, 10, 10, 6, STU_PLANK );
	for( int x = 0; x < 12; x++ ) { k.Cell( x, 1, 6, SHAPE( STU_ROOF, STU_SLOPE, PY )); k.Cell( x, 9, 6, SHAPE( STU_ROOF, STU_SLOPE, NY )); }
	// porch, chimney
	k.Cell( 10, 2, 1, STU_ITEM( STU_I_POLE, 0 )); k.Cell( 10, 8, 1, STU_ITEM( STU_I_POLE, 0 ));
	for( int z = 2; z < 5; z++ ) { k.Cell( 10, 2, z, STU_ITEM( STU_I_POLE, 0 )); k.Cell( 10, 8, z, STU_ITEM( STU_I_POLE, 0 )); }
	k.Cells( 3, 7, 7, 4, 8, 11, STU_BRICK );
	k.Cell( 5, 5, 4, STU_LAMP );
	k.Out( m );
}

// stairs inside along the wall y = 1, 4 high
static void StairsUp( maker_t &k, int x, int y, int z, int b ) { for( int i = 0; i < 4; i++ ) { k.Cell( x + i, y, z + i, SHAPE( b, STU_STAIRS, PX )); k.Cell( x + i, y + 1, z + i, SHAPE( b, STU_STAIRS, PX )); if( i ) { k.Cell( x + i, y, z + i - 1, UNDER( b, STU_STAIRS, NX )); k.Cell( x + i, y + 1, z + i - 1, UNDER( b, STU_STAIRS, NX )); } } }

static void House_Tube( CStudioMap &m ) // narrow town house with three floors
{
	maker_t k( 13, 7, 15 );
	k.Cells( 0, 0, 0, 12, 7, 1, STU_REDTILE );
	static const int color[3] = { STU_PAINTGREEN, STU_PAINTWHITE, STU_PAINTWHITE };
	for( int f = 0; f < 3; f++ )
	{
		const int z = 1 + f * 4;
		Walls( k, 0, 0, z, 11, 7, z + 4, color[f] );
		k.Cells( 0, 0, z + 3, 11, 7, z + 4, f == 2 ? STU_CONCRETE : STU_PARQUET ); // ceiling = next floor
		if( f < 2 )
		{
			StairsUp( k, 2, 1, z, STU_PLANK );
			k.Cells( 2, 1, z + 3, 5, 3, z + 4, 0 );
		}
		if( f ) { k.Cells( 10, 1, z, 11, 3, z + 3, STU_DOORWOOD ); k.Cells( 10, 4, z + 1, 11, 6, z + 3, STU_WINDOW ); k.Cells( 11, 0, z - 1, 13, 7, z, STU_CONCRETE ); k.Cells( 12, 0, z, 13, 7, z + 1, STU_RAILING ); k.Cell( 11, 0, z, STU_RAILING ); k.Cell( 11, 6, z, STU_RAILING ); }
		k.Cells( 0, 4, z + 1, 1, 6, z + 3, STU_WINDOW );
		k.Cell( 6, 3, z + 3, STU_LAMP );
	}
	k.Cells( 10, 1, 1, 11, 6, 4, 0 ); // open ground floor: garage
	k.Cells( 10, 1, 3, 11, 6, 4, SHAPE( STU_SHUTTER, STU_UPRIGHT, PX ));
	k.Cells( 11, 1, 0, 13, 6, 1, STU_SIDEWALK );
	for( int y = 0; y < 7; y++ ) for( int x = 0; x < 11; x++ ) if( !x || !y || x == 10 || y == 6 ) k.Cell( x, y, 13, SHAPE( STU_PAINTWHITE, STU_HALF, 0 )); // roof
	k.Cells( 2, 2, 13, 5, 5, 15, SHAPE( STU_CARBLUE, STU_ROUND, 0 )); k.Cells( 2, 2, 13, 5, 5, 15, 0 );
	k.Cells( 2, 3, 13, 4, 4, 14, SHAPE( STU_STEELPLATE, STU_ROUND, 0 )); // water tank
	k.Cell( 11, 5, 7, STU_ITEM( STU_I_AIRCON, NX ));
	k.Cells( 12, 1, 7, 13, 2, 8, 0 ); k.Cell( 12, 1, 5, STU_RAILING );
	k.Out( m );
}

static void House_Shop( CStudioMap &m )
{
	maker_t k( 10, 10, 7 );
	k.Cells( 0, 0, 0, 8, 10, 1, STU_CHECKER ); k.Cells( 8, 0, 0, 10, 10, 1, STU_SIDEWALK );
	Walls( k, 0, 0, 1, 8, 10, 5, STU_PAINTPINK );
	k.Cells( 7, 1, 1, 8, 5, 4, STU_GLASS ); k.Cells( 7, 5, 1, 8, 7, 4, STU_DOORIRON ); k.Cells( 7, 7, 1, 8, 9, 4, STU_GLASS );
	k.Cells( 0, 0, 5, 8, 10, 6, STU_CONCRETE );
	k.Cells( 8, 2, 5, 9, 8, 7, STU_SCREEN ); k.Cells( 8, 1, 5, 9, 2, 7, STU_NEONPINK ); k.Cells( 8, 8, 5, 9, 9, 7, STU_NEONBLUE );
	for( int y = 0; y < 10; y++ ) { k.Cell( 8, y, 4, SHAPE( y & 1 ? (int)STU_CLOTHRED : (int)STU_PAINTWHITE, STU_SLOPE, NX )); k.Cell( 9, y, 4, 0 ); } // awning
	for( int y = 2; y < 9; y += 3 ) { k.Cells( 2, y, 1, 5, y + 1, 2, STU_BOOKS ); k.Cells( 2, y, 2, 5, y + 1, 3, SHAPE( STU_PLANK, STU_HALF, 0 )); }
	k.Cell( 3, 3, 5, STU_NEON ); k.Cell( 3, 7, 5, STU_NEON );
	k.Cell( 2, 2, 6, STU_ITEM( STU_I_AIRCON, NX )); k.Cell( 2, 4, 6, STU_ITEM( STU_I_AIRCON, NX ));
	k.Cell( 8, 9, 1, STU_ITEM( STU_I_TRASH, 0 )); k.Cell( 8, 2, 1, STU_ITEM( STU_I_BENCH, NX ));
	k.Out( m );
}

static void House_Flats( CStudioMap &m ) // only to look at: filled
{
	maker_t k( 11, 9, 17, 3 );
	k.Cells( 1, 0, 0, 10, 9, 1, STU_CONCRETE );
	k.Cells( 1, 0, 1, 10, 9, 3, STU_GRANITE );
	for( int z = 3; z < 16; z++ )
	{
		k.Cells( 1, 0, z, 10, 9, z + 1, z % 4 == 3 ? (int)STU_CONCRETE : (int)STU_PAINTWHITE );
		if( z % 4 == 3 ) continue;
		for( int y = 1; y < 8; y++ ) if( y != 4 && z % 4 != 2 ) { k.Cell( 9, y, z, k.Rnd() < 0.3f ? STU_FLATSLIT : STU_FLATS ); k.Cell( 1, y, z, k.Rnd() < 0.3f ? STU_FLATSLIT : STU_FLATS ); }
		for( int x = 2; x < 9; x++ ) if( x % 3 && z % 4 != 2 ) { k.Cell( x, 0, z, k.Rnd() < 0.3f ? STU_FLATSLIT : STU_FLATS ); k.Cell( x, 8, z, k.Rnd() < 0.3f ? STU_FLATSLIT : STU_FLATS ); }
		if( z % 4 == 0 ) { k.Cell( 10, 2, z, STU_ITEM( STU_I_AIRCON, NX )); k.Cell( 10, 6, z + 1, STU_ITEM( STU_I_AIRCON, NX )); }
	}
	k.Cells( 9, 3, 1, 10, 6, 3, STU_CARGLASS );
	k.Cells( 10, 2, 3, 11, 7, 4, SHAPE( STU_CONCRETE, STU_HALF, 0 ));
	k.Cells( 2, 1, 16, 4, 3, 17, STU_SHUTTER );
	for( int y = 0; y < 9; y++ ) { k.Cell( 9, y, 16, STU_RAILING ); k.Cell( 1, y, 16, STU_RAILING ); }
	for( int x = 1; x < 10; x++ ) { k.Cell( x, 0, 16, STU_RAILING ); k.Cell( x, 8, 16, STU_RAILING ); }
	k.Out( m );
}

static void House_Tower( CStudioMap &m ) // office tower, filled
{
	maker_t k( 10, 10, 18 );
	k.Cells( 0, 0, 0, 10, 10, 1, STU_GRANITE );
	k.Cells( 1, 1, 1, 9, 9, 17, STU_OFFICE );
	k.Cells( 1, 1, 1, 9, 9, 2, STU_GRANITE ); k.Cells( 1, 1, 5, 9, 9, 6, STU_GRANITE ); k.Cells( 1, 1, 16, 9, 9, 17, STU_STEELPLATE );
	for( int i = 0; i < 4; i++ ) for( int z = 1; z < 17; z++ )
		k.Cell( i & 1 ? 8 : 1, i & 2 ? 8 : 1, z, SHAPE( STU_GRANITE, STU_QUARTER, 8 + ( i ^ 3 ) )); // round corners
	k.Cells( 8, 4, 1, 9, 6, 4, STU_CARGLASS ); k.Cells( 9, 3, 4, 10, 7, 5, SHAPE( STU_STEELPLATE, STU_HALF, 0 ));
	k.Cells( 9, 3, 1, 10, 4, 4, STU_ITEM( STU_I_POLE, 0 )); k.Cells( 9, 6, 1, 10, 7, 4, STU_ITEM( STU_I_POLE, 0 ));
	k.Cells( 8, 3, 13, 9, 7, 15, STU_SCREEN );
	k.Cell( 4, 4, 17, STU_ITEM( STU_I_POLE, 0 ));
	k.Out( m );
}

static void House_Store( CStudioMap &m ) // warehouse
{
	maker_t k( 14, 12, 8 );
	k.Cells( 0, 0, 0, 14, 12, 1, STU_CONCRETE );
	Walls( k, 0, 0, 1, 14, 12, 6, STU_CONTBLUE );
	for( int x = 0; x < 14; x += 13 ) { k.Cells( x, 4, 1, x + 1, 8, 5, 0 ); k.Cells( x, 4, 4, x + 1, 8, 5, STU_SHUTTER ); }
	for( int y = 0; y < 12; y++ ) for( int x = 0; x < 14; x++ )
	{
		const int s = std::min( y, 11 - y ), dir = y < 6 ? PY : NY; // low roof: 1 up for 2
		if( s < 2 ) k.Cell( x, y, 6, SHAPE( STU_STEELPLATE, s ? STU_SLOPE_HIGH : STU_SLOPE_LOW, dir ));
		else if( s < 4 ) { k.Cell( x, y, 7, SHAPE( STU_STEELPLATE, s & 1 ? STU_SLOPE_HIGH : STU_SLOPE_LOW, dir )); k.Cell( x, y, 6, STU_STEELPLATE ); }
		else { k.Cell( x, y, 7, STU_STEELPLATE ); }
	}
	for( int y = 4; y < 8; y++ ) for( int x = 0; x < 14; x += 13 ) k.Cell( x, y, 6, STU_CONTBLUE );
	k.Cells( 2, 1, 1, 4, 3, 2, STU_CRATE ); k.Cell( 2, 1, 2, STU_CRATE ); k.Cells( 9, 9, 1, 12, 11, 3, STU_CONTGREEN ); k.Cells( 6, 10, 1, 8, 11, 2, STU_AMMO );
	k.Cell( 5, 1, 1, STU_BARREL ); k.Cell( 6, 1, 1, STU_BARREL );
	k.Cell( 4, 5, 7, STU_NEON ); k.Cell( 9, 6, 7, STU_NEON );
	k.Out( m );
}

static void House_Kiosk( CStudioMap &m )
{
	maker_t k( 5, 5, 5 );
	k.Cells( 0, 0, 0, 5, 5, 1, STU_SIDEWALK );
	Walls( k, 0, 0, 1, 4, 5, 2, STU_PAINTBLUE ); k.Cells( 3, 1, 2, 4, 4, 3, 0 );
	for( int i = 0; i < 4; i++ ) k.Cells( i & 1 ? 3 : 0, i & 2 ? 4 : 0, 2, ( i & 1 ? 3 : 0 ) + 1, ( i & 2 ? 4 : 0 ) + 1, 4, STU_ITEM( STU_I_POLE, 0 ));
	k.Cells( 0, 1, 1, 1, 3, 4, 0 );
	k.Cells( 0, 3, 2, 1, 4, 4, STU_BOOKS );
	for( int y = 0; y < 5; y++ ) { k.Cell( 4, y, 4, SHAPE( y & 1 ? (int)STU_CLOTHBLUE : (int)STU_PAINTWHITE, STU_SLOPE_LOW, NX )); for( int x = 0; x < 4; x++ ) k.Cell( x, y, 4, SHAPE( y & 1 ? (int)STU_CLOTHBLUE : (int)STU_PAINTWHITE, STU_HALF, 0 )); }
	k.Out( m );
}

// ---------------------------------------------------------------------------
// street, cages
// ---------------------------------------------------------------------------
static void Street_Lamp( CStudioMap &m )
{
	maker_t k( 1, 1, 6 );
	k.Cell( 0, 0, 0, SHAPE( STU_GRANITE, STU_ROUND, 2 ));
	k.Cells( 0, 0, 1, 1, 1, 5, STU_ITEM( STU_I_POLE, 0 ));
	k.Cell( 0, 0, 5, STU_ITEM( STU_I_STREETLAMP, 0 ));
	k.Out( m );
}
static void Street_Light( CStudioMap &m ) // traffic light over the road
{
	maker_t k( 1, 5, 7 );
	k.Cells( 0, 0, 0, 1, 1, 6, STU_ITEM( STU_I_POLE, 0 ));
	k.Cells( 0, 0, 6, 1, 5, 7, STU_RAILING ); k.Cell( 0, 0, 6, STU_RAILING );
	k.Cell( 0, 0, 3, STU_ITEM( STU_I_TRAFFIC, NX )); k.Cell( 0, 4, 5, STU_ITEM( STU_I_TRAFFIC, NX )); k.Cell( 0, 2, 5, STU_ITEM( STU_I_TRAFFIC, NX ));
	k.Out( m );
}
static void Street_Stop( CStudioMap &m )
{
	maker_t k( 3, 8, 5 );
	k.Cells( 0, 0, 0, 3, 8, 1, STU_SIDEWALK );
	k.Cells( 0, 1, 1, 1, 7, 4, STU_WINDOW );
	k.Cells( 0, 0, 1, 1, 1, 4, STU_ITEM( STU_I_POLE, 0 )); k.Cells( 0, 7, 1, 1, 8, 4, STU_ITEM( STU_I_POLE, 0 ));
	k.Cells( 0, 0, 4, 2, 8, 5, SHAPE( STU_STEELPLATE, STU_HALF, 0 ));
	k.Cells( 1, 2, 1, 2, 5, 2, STU_ITEM( STU_I_BENCH, NX ));
	k.Cells( 1, 7, 1, 2, 8, 2, STU_ITEM( STU_I_TRASH, 0 ));
	k.Cells( 1, 0, 1, 2, 1, 4, SHAPE( STU_SCREEN, STU_UPRIGHT, NY ));
	k.Cells( 2, 7, 1, 3, 8, 4, STU_ITEM( STU_I_POLE, 0 )); k.Cell( 2, 7, 4, STU_ITEM( STU_I_SIGN, NX ));
	k.Out( m );
}
static void Cage( CStudioMap &m, int n, int h, bool wire )
{
	maker_t k( n, n, h + 1 );
	k.Cells( 0, 0, 0, n, n, 1, STU_STEELPLATE );
	Walls( k, 0, 0, 1, n, n, h, STU_ITEM( STU_I_BARS, 0 ));
	const int d = n / 2 - 1;
	k.Cells( n - 1, d, 1, n, d + 2, 4, STU_CAGEDOOR );
	// roof: a frame and beams
	for( int y = 0; y < n; y++ ) for( int x = 0; x < n; x++ )
		if( !x || !y || x == n - 1 || y == n - 1 || !( x & 1 )) k.Cell( x, y, h, SHAPE( STU_STEELPLATE, STU_HALF, 0 ));
	if( wire ) Walls( k, 0, 0, h + 1 - 1, n, n, h + 1, SHAPE( STU_STEELPLATE, STU_HALF, 0 ));
	k.Out( m );
}
static void Cage_Small( CStudioMap &m ) { Cage( m, 5, 4, false ); }
static void Cage_Big( CStudioMap &m ) { Cage( m, 11, 6, false ); }
static void Cage_Yard( CStudioMap &m ) // prison yard: wire fence with barbed wire on top
{
	maker_t k( 13, 13, 6 );
	k.Cells( 0, 0, 0, 13, 13, 1, STU_CONCRETE );
	Walls( k, 0, 0, 1, 13, 13, 5, STU_ITEM( STU_I_MESH, 0 )); Walls( k, 0, 0, 5, 13, 13, 6, STU_ITEM( STU_I_BARBED, 0 ));
	for( int i = 0; i < 4; i++ ) for( int z = 1; z < 6; z++ ) k.Cell( i & 1 ? 12 : 0, i & 2 ? 12 : 0, z, STU_ITEM( STU_I_BARS, 0 ));
	k.Cells( 12, 5, 1, 13, 6, 5, STU_ITEM( STU_I_BARS, 0 )); k.Cells( 12, 8, 1, 13, 9, 5, STU_ITEM( STU_I_BARS, 0 ));
	k.Cells( 12, 6, 1, 13, 8, 4, STU_CAGEDOOR );
	k.Out( m );
}
static void Street_Fountain( CStudioMap &m )
{
	maker_t k( 9, 9, 5 );
	for( int y = 0; y < 9; y++ ) for( int x = 0; x < 9; x++ )
	{
		const float d = hypotf( x - 4.0f, y - 4.0f );
		if( d < 4.5f ) k.Cell( x, y, 0, STU_TILE );
		if( d < 3.6f ) k.Cell( x, y, 1, STU_WATER );
		else if( d < 4.5f ) k.Cell( x, y, 1, STU_MARBLE );
	}
	for( int i = 0; i < 4; i++ ) k.Cell( i & 1 ? 1 : 7, i & 2 ? 1 : 7, 1, STU_MARBLE );
	k.Cells( 4, 4, 1, 5, 5, 4, SHAPE( STU_MARBLE, STU_ROUND, 2 ));
	for( int i = 0; i < 4; i++ ) k.Cell( 4 + ( i == 0 ) - ( i == 2 ), 4 + ( i == 1 ) - ( i == 3 ), 3, UNDER( STU_MARBLE, STU_SLOPE, ( i + 2 ) & 3 ));
	k.Cell( 4, 4, 4, SHAPE( STU_MARBLE, STU_HALF, 0 ));
	k.Out( m );
}
static void Street_Flowers( CStudioMap &m )
{
	maker_t k( 8, 5, 2 );
	for( int y = 0; y < 5; y++ ) for( int x = 0; x < 8; x++ )
	{
		const bool rim = !x || !y || x == 7 || y == 4;
		k.Cell( x, y, 0, rim ? (int)STU_BRICK : (int)STU_MEADOW );
		static const int f[8] = { STU_I_SUNFLOWER, STU_I_TULIPRED, STU_I_LAVENDER, STU_I_TULIPYELLOW, STU_I_HYDRANGEA, STU_I_MARIGOLD, STU_I_LILY, STU_I_FERN };
		if( !rim ) k.Cell( x, y, 1, y == 2 ? STU_ITEM( f[x & 7], 0 ) : ( x & 1 ? STU_ITEM( f[( x + y ) & 7], 0 ) : ( y == 1 ? (int)STU_ROSE : (int)STU_DAISY )));
	}
	k.Out( m );
}
static void Street_Road( CStudioMap &m ) // along x, layer 0 goes into the ground
{
	maker_t k( 8, 12, 2 );
	k.Cells( 0, 0, 0, 8, 12, 1, STU_ASPHALT );
	for( int x = 0; x < 8; x++ ) if(( x & 3 ) < 2 ) { k.Cell( x, 4, 0, STU_LANEX ); k.Cell( x, 7, 0, STU_LANEX ); }
	k.Cells( 0, 5, 0, 8, 6, 1, STU_ASPHALT ); k.Cells( 0, 6, 0, 8, 7, 1, STU_YELLOWX );
	for( int s = 0; s < 12; s += 10 ) k.Cells( 0, s, 1, 8, s + 2, 2, SHAPE( STU_SIDEWALK, STU_HALF, 0 ));
	k.Cell( 3, 8, 0, STU_ASPHALT );
	k.Out( m );
}
static void Street_Cross( CStudioMap &m )
{
	maker_t k( 18, 18, 2 );
	k.Cells( 0, 0, 0, 18, 18, 1, STU_ASPHALT );
	for( int i = 0; i < 4; i++ )
	{
		const int x = i & 1 ? 13 : 0, y = i & 2 ? 13 : 0;
		k.Cells( x, y, 1, x + 5, y + 5, 2, SHAPE( STU_SIDEWALK, STU_HALF, 0 ));
	}
	for( int s = 0; s < 18; s += 16 )
	{
		for( int i = 5; i < 13; i++ ) for( int q = 0; q < 2; q++ ) { k.Cell( s ? 15 + q - 1 : 2 + q, i, 0, STU_ZEBRAX ); k.Cell( i, s ? 15 + q - 1 : 2 + q, 0, STU_ZEBRAY ); }
		for( int q = 0; q < 2; q++ ) { k.Cell( s ? 16 + q : q, 9, 0, STU_YELLOWX ); k.Cell( 9, s ? 16 + q : q, 0, STU_YELLOWY ); }
	}
	k.Out( m );
}
static void Street_Containers( CStudioMap &m )
{
	maker_t k( 9, 7, 6 );
	k.Cells( 0, 0, 0, 7, 3, 3, STU_CONTRED );
	k.Cells( 2, 4, 0, 9, 7, 3, STU_CONTBLUE ); k.Cells( 3, 5, 0, 9, 6, 3, 0 ); k.Cells( 3, 5, 2, 9, 6, 3, STU_CONTBLUE ); // one is open
	k.Cells( 1, 0, 3, 8, 3, 6, STU_CONTGREEN );
	k.Cells( 0, 1, 0, 1, 2, 3, STU_SHUTTER );
	k.Out( m );
}

// ---------------------------------------------------------------------------
static const studioModel_t s_models[] =
{
	{ "Ancient tree", STU_TAB_TREES, 0, Tree_Ancient },
	{ "Broadleaf tree", STU_TAB_TREES, 0, Tree_Broad },
	{ "Young tree", STU_TAB_TREES, 0, Tree_Young },
	{ "Pine tree", STU_TAB_TREES, 0, Tree_Pine },
	{ "Palm tree", STU_TAB_TREES, 0, Tree_Palm },
	{ "Cherry tree", STU_TAB_TREES, 0, Tree_Sakura },
	{ "Maple tree", STU_TAB_TREES, 0, Tree_Maple },
	{ "Willow", STU_TAB_TREES, 0, Tree_Willow },
	{ "Birch tree", STU_TAB_TREES, 0, Tree_Birch },
	{ "Bamboo grove", STU_TAB_TREES, 0, Tree_Bamboo },
	{ "Dead tree", STU_TAB_TREES, 0, Tree_Dead },
	{ "Red car", STU_TAB_CARS, 0, Car_Red },
	{ "Blue car", STU_TAB_CARS, 0, Car_Blue },
	{ "Taxi", STU_TAB_CARS, 0, Car_Taxi },
	{ "Police car", STU_TAB_CARS, 0, Car_Police },
	{ "Pickup truck", STU_TAB_CARS, 0, Car_Pickup },
	{ "Ambulance", STU_TAB_CARS, 0, Car_Van },
	{ "Box truck", STU_TAB_CARS, 0, Car_Truck },
	{ "Container truck", STU_TAB_CARS, 0, Car_Container },
	{ "Bus", STU_TAB_CARS, 0, Car_Bus },
	{ "Motorbike", STU_TAB_CARS, 0, Car_Bike },
	{ "Tiled-roof house", STU_TAB_HOUSES, 1, House_Tiled },
	{ "Town house", STU_TAB_HOUSES, 1, House_Tube },
	{ "Shop", STU_TAB_HOUSES, 1, House_Shop },
	{ "Apartment block", STU_TAB_HOUSES, 1, House_Flats },
	{ "Office tower", STU_TAB_HOUSES, 1, House_Tower },
	{ "Warehouse", STU_TAB_HOUSES, 1, House_Store },
	{ "Kiosk", STU_TAB_HOUSES, 1, House_Kiosk },
	{ "Straight road", STU_TAB_STREET, 1, Street_Road },
	{ "Crossroads", STU_TAB_STREET, 1, Street_Cross },
	{ "Street lamp post", STU_TAB_STREET, 0, Street_Lamp },
	{ "Traffic lights", STU_TAB_STREET, 0, Street_Light },
	{ "Bus stop", STU_TAB_STREET, 1, Street_Stop },
	{ "Small cage", STU_TAB_STREET, 1, Cage_Small },
	{ "Big cage", STU_TAB_STREET, 1, Cage_Big },
	{ "Prison yard", STU_TAB_STREET, 1, Cage_Yard },
	{ "Fountain", STU_TAB_STREET, 0, Street_Fountain },
	{ "Flower bed", STU_TAB_STREET, 0, Street_Flowers },
	{ "Containers", STU_TAB_STREET, 0, Street_Containers },
};

int Studio_NumModels( void ) { return (int)( sizeof( s_models ) / sizeof( s_models[0] )); }
const studioModel_t &Studio_ModelInfo( int i ) { return s_models[i]; }
void Studio_MakeModel( int i, CStudioMap &m ) { s_models[i].make( m ); }
