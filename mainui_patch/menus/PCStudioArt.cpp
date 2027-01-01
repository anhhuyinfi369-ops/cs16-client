/*
PCStudioArt.cpp -- [cs16-studio] map builder: pictures, names and sounds of the newer blocks (city, vehicles,
trees, cages) and plants. See PCStudioMap.h. Everything is drawn by code, so no game file has to be copied.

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
// tables
// ---------------------------------------------------------------------------
#define ALL( t ) t, t, t
// order of the numbers from STU_BLOCK2_FIRST on
const studioBlock2_t s_blocks2[STU_LASTBLOCK2 - STU_BLOCK2_FIRST + 1] =
{
	{ "Asphalt", ALL( STUT_ASPHALT ), "Concrete", false },
	{ "Road line", STUT_LANEX, STUT_ASPHALT, STUT_ASPHALT, "Concrete", false },
	{ "Road line", STUT_LANEY, STUT_ASPHALT, STUT_ASPHALT, "Concrete", false },
	{ "Yellow road line", STUT_YELLOWX, STUT_ASPHALT, STUT_ASPHALT, "Concrete", false },
	{ "Yellow road line", STUT_YELLOWY, STUT_ASPHALT, STUT_ASPHALT, "Concrete", false },
	{ "Zebra crossing", STUT_ZEBRAX, STUT_ASPHALT, STUT_ASPHALT, "Concrete", false },
	{ "Zebra crossing", STUT_ZEBRAY, STUT_ASPHALT, STUT_ASPHALT, "Concrete", false },
	{ "Sidewalk", STUT_SIDEWALK, STUT_CURB, STUT_CONCRETE, "Concrete", false },
	{ "Curb", STUT_CONCRETE, STUT_CURB, STUT_CONCRETE, "Concrete", false },
	{ "White wall", ALL( STUT_PAINTWHITE ), "Concrete", false },
	{ "Yellow wall", ALL( STUT_PAINTYELLOW ), "Concrete", false },
	{ "Blue wall", ALL( STUT_PAINTBLUE ), "Concrete", false },
	{ "Green wall", ALL( STUT_PAINTGREEN ), "Concrete", false },
	{ "Pink wall", ALL( STUT_PAINTPINK ), "Concrete", false },
	{ "Office glass", STUT_CONCRETE, STUT_OFFICE, STUT_CONCRETE, "Tile", false },
	{ "Apartment window", STUT_CONCRETE, STUT_FLATS, STUT_CONCRETE, "Concrete", false },
	{ "Lit apartment window", STUT_CONCRETE, STUT_FLATSLIT, STUT_CONCRETE, "Concrete", false },
	{ "Roller shutter", STUT_STEELPLATE, STUT_SHUTTER, STUT_STEELPLATE, "Metal", false },
	{ "Granite", ALL( STUT_GRANITE ), "Tile", false },
	{ "Red floor tiles", ALL( STUT_REDTILE ), "Tile", false },
	{ "Parquet", ALL( STUT_PARQUET ), "Wood", false },
	{ "Steel plate", ALL( STUT_STEELPLATE ), "Metal", false },
	{ "Red container", ALL( STUT_CONTRED ), "Metal", false },
	{ "Blue container", ALL( STUT_CONTBLUE ), "Metal", false },
	{ "Green container", ALL( STUT_CONTGREEN ), "Metal", false },
	{ "Red car body", ALL( STUT_CARRED ), "Metal", false },
	{ "Blue car body", ALL( STUT_CARBLUE ), "Metal", false },
	{ "White car body", ALL( STUT_CARWHITE ), "Metal", false },
	{ "Black car body", ALL( STUT_CARBLACK ), "Metal", false },
	{ "Yellow car body", ALL( STUT_CARYELLOW ), "Metal", false },
	{ "Car glass", ALL( STUT_CARGLASS ), "Tile", false },
	{ "Tyre rubber", ALL( STUT_RUBBER ), "Dirt", false },
	{ "Headlight", ALL( STUT_HEADLIGHT ), "Tile", true },
	{ "Tail light", ALL( STUT_TAILLIGHT ), "Tile", true },
	{ "Radiator grille", ALL( STUT_GRILLE ), "Metal", true },
	{ "Pink neon", ALL( STUT_NEONPINK ), "Tile", true },
	{ "Blue neon", ALL( STUT_NEONBLUE ), "Tile", true },
	{ "Advertising screen", STUT_STEELPLATE, STUT_SCREEN, STUT_STEELPLATE, "Tile", false },
	{ "Dark leaves", ALL( STUT_LEAFDARK ), "Dirt", false },
	{ "Light leaves", ALL( STUT_LEAFLIGHT ), "Dirt", false },
	{ "Cherry blossom", ALL( STUT_LEAFPINK ), "Dirt", false },
	{ "Autumn leaves", ALL( STUT_LEAFAUTUMN ), "Dirt", false },
	{ "Pine needles", ALL( STUT_LEAFPINE ), "Dirt", false },
	{ "Birch trunk", STUT_LOGTOP, STUT_BIRCH, STUT_LOGTOP, "Wood", false },
	{ "Old tree bark", ALL( STUT_OLDBARK ), "Wood", false },
	{ "Palm trunk", STUT_LOGTOP, STUT_PALMBARK, STUT_LOGTOP, "Wood", false },
	{ "Bamboo", ALL( STUT_BAMBOO ), "Wood", false },
	{ "Flower meadow", STUT_MEADOW, STUT_GRASSSIDE, STUT_DIRT, "Dirt", false },
};

static const studioItem_t s_items[STU_I_NUM] =
{
	{ "Cage bars", STUT_IRON, STUT_IRON, "Metal" },
	{ "Wire fence", STUT_MESH, STUT_MESH, "Metal" },
	{ "Barbed wire", STUT_BARBED, STUT_BARBED, "Metal" },
	{ "Vines", STUT_VINE, STUT_VINE, "-" },
	{ "Wheel", STUT_RUBBER, STUT_RUBBER, "Dirt" },
	{ "Steel pole", STUT_IRON, STUT_IRON, "Metal" },
	{ "Street lamp", STUT_IRON, STUT_STREETLAMP, "Metal" },
	{ "Traffic light", STUT_RUBBER, STUT_TRAFFIC, "Metal" },
	{ "Bench", STUT_PLANK, STUT_PLANK, "Wood" },
	{ "Trash can", STUT_TRASH, STUT_TRASH, "Metal" },
	{ "Fire hydrant", STUT_HYDRANT, STUT_HYDRANT, "Metal" },
	{ "Traffic cone", STUT_CONE, STUT_CONE, "Dirt" },
	{ "Air conditioner", STUT_CARWHITE, STUT_AIRCON, "Metal" },
	{ "Manhole cover", STUT_MANHOLE, STUT_MANHOLE, "Metal" },
	{ "Road sign", STUT_IRON, STUT_SIGN, "Metal" },
	{ "Cage door", STUT_BARS, STUT_BARS, "Metal" },
};
static const studioItem_t s_plants[STU_I_LASTPLANT - STU_I_PLANTS + 1] =
{
	{ "Sunflower", STUT_SUNFLOWER, STUT_SUNFLOWER, "-" },
	{ "Red tulips", STUT_TULIPRED, STUT_TULIPRED, "-" },
	{ "Yellow tulips", STUT_TULIPYELLOW, STUT_TULIPYELLOW, "-" },
	{ "Lavender", STUT_LAVENDER, STUT_LAVENDER, "-" },
	{ "Hydrangea", STUT_HYDRANGEA, STUT_HYDRANGEA, "-" },
	{ "Marigold", STUT_MARIGOLD, STUT_MARIGOLD, "-" },
	{ "Lily", STUT_LILY, STUT_LILY, "-" },
	{ "Fern", STUT_FERN, STUT_FERN, "-" },
	{ "Mushrooms", STUT_MUSHROOM, STUT_MUSHROOM, "-" },
	{ "Wheat", STUT_WHEAT, STUT_WHEAT, "-" },
};

const studioItem_t *Studio_ItemInfo( int i )
{
	if( i >= 0 && i < STU_I_NUM ) return &s_items[i];
	return i >= STU_I_PLANTS && i <= STU_I_LASTPLANT ? &s_plants[i - STU_I_PLANTS] : NULL;
}

// name in the level (15 letters at most, "stu_<surface>_", "{" = with holes), name of an own picture in gfx/studio
static const char *const s_artName[STUT_ARTEND - STUT_ART + 1][2] =
{
	{ "stu_C_asphalt", "asphalt" }, { "stu_C_lanex", "lane_x" }, { "stu_C_laney", "lane_y" }, { "stu_C_yelx", "yellow_x" }, { "stu_C_yely", "yellow_y" },
	{ "stu_C_zebrax", "zebra_x" }, { "stu_C_zebray", "zebra_y" }, { "stu_C_sidew", "sidewalk" }, { "stu_C_curb", "curb" },
	{ "stu_C_pwhite", "paint_white" }, { "stu_C_pyellow", "paint_yellow" }, { "stu_C_pblue", "paint_blue" }, { "stu_C_pgreen", "paint_green" }, { "stu_C_ppink", "paint_pink" },
	{ "stu_T_office", "office" }, { "stu_C_flats", "flats" }, { "stu_C_flatslit", "flats_lit" }, { "stu_M_shutter", "shutter" }, { "stu_T_granite", "granite" },
	{ "stu_T_redtile", "red_tile" }, { "stu_W_parquet", "parquet" }, { "stu_M_plate", "steel_plate" },
	{ "stu_M_contr", "container_red" }, { "stu_M_contb", "container_blue" }, { "stu_M_contg", "container_green" },
	{ "stu_M_carr", "car_red" }, { "stu_M_carb", "car_blue" }, { "stu_M_carw", "car_white" }, { "stu_M_cark", "car_black" }, { "stu_M_cary", "car_yellow" },
	{ "stu_T_carglass", "car_glass" }, { "stu_D_rubber", "rubber" }, { "stu_T_headl", "headlight" }, { "stu_T_taill", "taillight" }, { "stu_M_grille", "grille" },
	{ "stu_T_neonp", "neon_pink" }, { "stu_T_neonb", "neon_blue" }, { "stu_T_screen", "screen" },
	{ "stu_D_leafd", "leaves_dark" }, { "stu_D_leafl", "leaves_light" }, { "stu_D_leafp", "leaves_pink" }, { "stu_D_leafa", "leaves_autumn" }, { "stu_D_leafn", "leaves_pine" },
	{ "stu_W_birch", "birch" }, { "stu_W_oldbark", "old_bark" }, { "stu_W_palm", "palm_bark" }, { "stu_W_bamboo", "bamboo" }, { "stu_D_meadow", "meadow" },
	{ "stu_D_wheel", "wheel" }, { "stu_T_slamp", "street_lamp" }, { "stu_M_traffic", "traffic_light" }, { "stu_M_trash", "trash" }, { "stu_M_hydrant", "hydrant" },
	{ "stu_D_cone", "cone" }, { "stu_M_aircon", "aircon" }, { "stu_M_manhole", "manhole" }, { "stu_M_sign", "sign" },
	{ "{stu_M_mesh", "mesh" }, { "{stu_M_barbed", "barbed" }, { "{stu_D_vine", "vine" }, { "{stu_M_bars", "bars" },
	{ "{stu_D_sunfl", "sunflower" }, { "{stu_D_tulipr", "tulip_red" }, { "{stu_D_tulipy", "tulip_yellow" }, { "{stu_D_lavend", "lavender" }, { "{stu_D_hydra", "hydrangea" },
	{ "{stu_D_marig", "marigold" }, { "{stu_D_lily", "lily" }, { "{stu_D_fern", "fern" }, { "{stu_D_mushr", "mushroom" }, { "{stu_D_wheat", "wheat" },
};
const char *Studio_ArtName( int t, bool file ) { return t < STUT_ART || t > STUT_ARTEND ? "" : s_artName[t - STUT_ART][file]; }

// ---------------------------------------------------------------------------
// drawing, 64 x 64. Pictures of blocks go on without a seam at the border
// ---------------------------------------------------------------------------
#define W 64

struct rgb_t { float r, g, b; };
static inline rgb_t C( int hex ) { const rgb_t c = { (float)( hex >> 16 & 255 ), (float)( hex >> 8 & 255 ), (float)( hex & 255 ) }; return c; }
static inline rgb_t operator*( const rgb_t &c, float m ) { const rgb_t o = { c.r * m, c.g * m, c.b * m }; return o; }
static inline rgb_t Mix( const rgb_t &a, const rgb_t &b, float t ) { const rgb_t o = { a.r + ( b.r - a.r ) * t, a.g + ( b.g - a.g ) * t, a.b + ( b.b - a.b ) * t }; return o; }

struct canvas_t
{
	uint8_t *p;
	uint32_t seed;
	bool wrap;

	float Rnd( void ) { seed = seed * 1664525u + 1013904223u; return ( seed >> 12 & 0xfffff ) / 1048576.0f; }
	float Rnd( float lo, float hi ) { return lo + Rnd() * ( hi - lo ); }
	int Int( int n ) { return (int)( Rnd() * n ); }
	void Px( int x, int y, const rgb_t &c, float a = 1.0f )
	{
		if( wrap ) { x &= W - 1; y &= W - 1; }
		else if( x < 0 || y < 0 || x >= W || y >= W ) return;
		uint8_t *o = p + ( y * W + x ) * 4;
		const float v[3] = { c.r, c.g, c.b };
		if( !o[3] ) { if( a < 0.45f ) return; a = 1.0f; }
		for( int i = 0; i < 3; i++ ) o[i] = (uint8_t)std::max( 0.0f, std::min( 255.0f, o[i] + ( v[i] - o[i] ) * a ));
		o[3] = 255;
	}
	void Dark( int x, int y, float m )
	{
		if( wrap ) { x &= W - 1; y &= W - 1; }
		else if( x < 0 || y < 0 || x >= W || y >= W ) return;
		uint8_t *o = p + ( y * W + x ) * 4;
		for( int i = 0; i < 3; i++ ) o[i] = (uint8_t)std::min( 255.0f, o[i] * m );
	}
	void Fill( const rgb_t &c ) { for( int y = 0; y < W; y++ ) for( int x = 0; x < W; x++ ) Px( x, y, c ); }
	void Clear( const rgb_t &c ) // open; the color is seen only in the smoothed border
	{
		for( int i = 0; i < W * W; i++ ) { p[i * 4] = (uint8_t)c.r; p[i * 4 + 1] = (uint8_t)c.g; p[i * 4 + 2] = (uint8_t)c.b; p[i * 4 + 3] = 0; }
	}
	// clouds that repeat, n cells over the picture, and grain
	void Noise( float amount, int n )
	{
		float g[33][33];
		for( int y = 0; y < n; y++ ) for( int x = 0; x < n; x++ ) g[y][x] = Rnd( -1, 1 );
		for( int y = 0; y < W; y++ ) for( int x = 0; x < W; x++ )
		{
			float fx = (float)x * n / W, fy = (float)y * n / W;
			const int ix = (int)fx, iy = (int)fy, jx = ( ix + 1 ) % n, jy = ( iy + 1 ) % n;
			fx -= ix; fy -= iy; fx = fx * fx * ( 3 - 2 * fx ); fy = fy * fy * ( 3 - 2 * fy );
			const float v = ( g[iy][ix] * ( 1 - fx ) + g[iy][jx] * fx ) * ( 1 - fy ) + ( g[jy][ix] * ( 1 - fx ) + g[jy][jx] * fx ) * fy;
			Dark( x, y, 1 + v * amount );
		}
	}
	void Grain( float amount ) { for( int y = 0; y < W; y++ ) for( int x = 0; x < W; x++ ) Dark( x, y, 1 + Rnd( -amount, amount )); }
	void Rect( int x0, int y0, int w, int h, const rgb_t &c, float a = 1.0f ) { for( int y = 0; y < h; y++ ) for( int x = 0; x < w; x++ ) Px( x0 + x, y0 + y, c, a ); }
	void Shade( int x0, int y0, int w, int h, float m ) { for( int y = 0; y < h; y++ ) for( int x = 0; x < w; x++ ) Dark( x0 + x, y0 + y, m ); }
	// raised plate: light above and left, dark below and right
	void Bevel( int x0, int y0, int w, int h, float m, int size = 1 )
	{
		for( int i = 0; i < size; i++ )
		{
			Shade( x0 + i, y0 + i, w - 2 * i, 1, 1 + m ); Shade( x0 + i, y0 + i + 1, 1, h - 2 * i - 1, 1 + m );
			Shade( x0 + i, y0 + h - 1 - i, w - 2 * i, 1, 1 - m ); Shade( x0 + w - 1 - i, y0 + i, 1, h - 2 * i - 1, 1 - m );
		}
	}
	// leaf, petal: an ellipse with its long side along ang, brighter towards the top left
	void Oval( float cx, float cy, float a, float b, float ang, const rgb_t &c, float light = 0.25f )
	{
		const float co = cosf( ang ), si = sinf( ang ), r = std::max( a, b ) + 1;
		for( int y = (int)floorf( cy - r ); y <= (int)( cy + r ); y++ ) for( int x = (int)floorf( cx - r ); x <= (int)( cx + r ); x++ )
		{
			const float dx = x + 0.5f - cx, dy = y + 0.5f - cy, u = ( dx * co + dy * si ) / a, v = ( dy * co - dx * si ) / b, d = u * u + v * v;
			if( d <= 1.0f ) Px( x, y, c * ( 1.0f - light * ( dx + dy * 1.6f ) / r ));
		}
	}
	void Disc( float x, float y, float r, const rgb_t &c, float light = 0.25f ) { Oval( x, y, r, r, 0, c, light ); }
	void Line( float x0, float y0, float x1, float y1, float w, const rgb_t &c, float a = 1.0f )
	{
		const float dx = x1 - x0, dy = y1 - y0, l = std::max( dx * dx + dy * dy, 0.001f );
		for( int y = (int)floorf( std::min( y0, y1 ) - w ); y <= (int)( std::max( y0, y1 ) + w ); y++ )
			for( int x = (int)floorf( std::min( x0, x1 ) - w ); x <= (int)( std::max( x0, x1 ) + w ); x++ )
		{
			const float t = std::max( 0.0f, std::min( 1.0f, (( x + 0.5f - x0 ) * dx + ( y + 0.5f - y0 ) * dy ) / l ));
			const float ex = x + 0.5f - x0 - dx * t, ey = y + 0.5f - y0 - dy * t;
			if( ex * ex + ey * ey <= w * w * 0.25f + 0.12f ) Px( x, y, c, a );
		}
	}
	// stem or blade from the ground: bends, gets thinner
	void Blade( float x, float top, float bend, float w, const rgb_t &low, const rgb_t &high, float ground = W )
	{
		const int n = (int)( ground - top );
		for( int i = 0; i <= n; i++ )
		{
			const float t = (float)i / std::max( n, 1 ), px = x + bend * t * t, h = w * ( 1.0f - 0.75f * t );
			for( int k = (int)floorf( px - h / 2 + 0.5f ); k < std::max( px + h / 2, floorf( px - h / 2 + 0.5f ) + 1 ); k++ ) Px( k, (int)( ground - i ), Mix( low, high, t ) * ( k > px ? 0.88f : 1.0f ));
		}
	}
	void Grass( int num, float lo, float hi, const rgb_t &low, const rgb_t &high )
	{
		for( int i = 0; i < num; i++ )
		{
			const float d = Rnd( 0.8f, 1.15f );
			Blade( 3 + ( W - 6 ) * ( i + Rnd() ) / num, W - Rnd( lo, hi ), Rnd( -9, 9 ), 2.6f, low * d, high * d );
		}
	}
};

static void Asphalt( canvas_t &a )
{
	a.Fill( C( 0x4a4c50 )); a.Noise( 0.10f, 4 ); a.Grain( 0.13f );
	for( int i = 0; i < 70; i++ ) a.Px( a.Int( W ), a.Int( W ), C( a.Int( 3 ) ? 0x6c6e72 : 0x303236 ), 0.8f );
}
// along x; turned for the other way
static void RoadLine( canvas_t &a, int kind, bool alongY )
{
	Asphalt( a );
	static const int bands[3][4][2] = { { { 27, 10 }, { 0, 0 }, { 0, 0 }, { 0, 0 } }, { { 23, 6 }, { 35, 6 }, { 0, 0 }, { 0, 0 } }, { { 0, 16 }, { 32, 16 }, { 0, 0 }, { 0, 0 } } };
	const rgb_t c = C( kind == 1 ? 0xe2b432 : 0xe6e6e2 );
	for( int k = 0; k < 4; k++ ) for( int y = 0; y < bands[kind][k][1]; y++ ) for( int x = 0; x < W; x++ )
	{
		const bool rim = y == 0 || y == bands[kind][k][1] - 1;
		if( a.Rnd() < ( rim ? 0.35f : 0.05f )) continue; // worn
		const int v = bands[kind][k][0] + y;
		a.Px( alongY ? v : x, alongY ? x : v, c * a.Rnd( 0.9f, 1.02f ), 0.93f );
	}
}
static void Paint( canvas_t &a, int hex )
{
	a.Fill( C( hex )); a.Noise( 0.035f, 4 ); a.Noise( 0.03f, 16 ); a.Grain( 0.025f );
}
static void CarPaint( canvas_t &a, int hex )
{
	a.Fill( C( hex )); a.Noise( 0.03f, 4 ); a.Grain( 0.012f );
	for( int y = 0; y < W; y++ ) a.Shade( 0, y, W, 1, 1.0f + 0.05f * cosf( y * 6.2831853f / W )); // soft shine
}
static void Container( canvas_t &a, int hex )
{
	a.Fill( C( hex )); a.Noise( 0.06f, 8 ); a.Grain( 0.03f );
	for( int x = 0; x < W; x += 16 ) { a.Shade( x, 0, 2, W, 1.28f ); a.Shade( x + 2, 0, 6, W, 1.08f ); a.Shade( x + 8, 0, 2, W, 0.62f ); a.Shade( x + 10, 0, 6, W, 0.84f ); }
	for( int i = 0; i < 7; i++ ) { const int x = a.Int( W ), y = a.Int( W ); for( int k = 0; k < 6; k++ ) a.Px( x + a.Int( 3 ), y + k, C( 0x6e3c22 ), 0.5f ); }
}
static void Flats( canvas_t &a, bool lit )
{
	Paint( a, 0xc9c2b4 );
	a.Rect( 0, 60, W, 4, C( 0xa79f90 )); a.Shade( 0, 60, W, 1, 1.2f ); // floor line
	a.Rect( 11, 10, 42, 42, C( 0xf0eee8 )); a.Bevel( 11, 10, 42, 42, 0.14f, 1 );
	a.Rect( 9, 52, 46, 4, C( 0xdcd8ce )); a.Shade( 9, 56, 46, 2, 0.72f );
	for( int k = 0; k < 2; k++ )
	{
		const int x0 = 14 + k * 19;
		for( int y = 0; y < 36; y++ ) for( int x = 0; x < 17; x++ )
		{
			rgb_t c = lit ? Mix( C( 0xffe9a8 ), C( 0xe89c3e ), y / 40.0f ) : Mix( C( 0x8fb4cc ), C( 0x35505f ), y / 36.0f );
			if( !lit && (( x + y + k * 7 ) % 22 ) < 5 ) c = c * 1.22f;
			a.Px( x0 + x, 13 + y, c );
		}
		if( lit ) { a.Rect( x0 + ( k ? 11 : 0 ), 13, 6, 36, C( 0xb64a3a ), 0.75f ); for( int x = 0; x < 6; x += 2 ) a.Shade( x0 + ( k ? 11 : 0 ) + x, 13, 1, 36, 0.8f ); }
		a.Shade( x0, 13, 17, 2, 0.7f );
		a.Rect( x0, 26, 17, 2, C( 0xf0eee8 ));
	}
}
static void Leaves( canvas_t &a, int hex, int second, float size, int num, bool needles = false )
{
	a.Fill( C( hex ) * 0.38f ); a.Noise( 0.2f, 8 );
	for( int i = 0; i < num; i++ )
	{
		const float t = (float)i / num, l = 0.52f + 0.58f * t;
		const rgb_t c = Mix( C( hex ), C( second ), a.Rnd() * 0.7f ) * ( l * a.Rnd( 0.88f, 1.12f ));
		const float x = a.Rnd( 0, W ), y = a.Rnd( 0, W ), ang = needles ? 1.57f + a.Rnd( -0.9f, 0.9f ) : a.Rnd( 0, 6.28f );
		a.Oval( x, y, size, needles ? 0.8f : size * 0.55f, ang, c, 0.22f );
		if( !needles && i > num / 2 ) a.Line( x - cosf( ang ) * size * 0.6f, y - sinf( ang ) * size * 0.6f, x + cosf( ang ) * size * 0.6f, y + sinf( ang ) * size * 0.6f, 0.4f, c * 1.25f, 0.45f );
	}
}
static void Bark( canvas_t &a, int hex, int dark, int lines )
{
	a.Fill( C( hex )); a.Noise( 0.16f, 8 ); a.Grain( 0.07f );
	for( int i = 0; i < lines; i++ )
	{
		const float x0 = ( i + a.Rnd() * 0.7f ) * W / lines, ph = a.Rnd( 0, 6.28f ), am = a.Rnd( 1, 3 );
		const int from = a.Int( W ), len = 34 + a.Int( 30 );
		for( int k = 0; k < len; k++ )
		{
			const int y = from + k, x = (int)( x0 + am * sinf( ( y & 63 ) * 6.2831853f / W + ph ));
			a.Px( x, y, C( dark ), 0.85f ); a.Px( x + 1, y, C( dark ), 0.5f ); a.Dark( x - 1, y, 1.22f );
		}
	}
}

// flowers -----------------------------------------------------------------------------------------------------
static const rgb_t STEM1 = { 52, 96, 38 }, STEM2 = { 104, 158, 66 };

static void LongLeaf( canvas_t &a, float x, float y, float dx, float h, float w, const rgb_t &c )
{
	for( int i = 0; i <= (int)h; i++ )
	{
		const float t = i / h, px = x + dx * t * t, r = w * sinf( 3.0f * ( 0.12f + 0.88f * t )) * 0.5f;
		for( int k = (int)floorf( px - r ); k <= (int)( px + r ); k++ ) a.Px( k, (int)( y - i ), c * (( k < px ? 1.1f : 0.86f ) * ( 0.8f + 0.35f * t )));
	}
}
static void Petals( canvas_t &a, float x, float y, int n, float r, float w, const rgb_t &c, float turn = 0 )
{
	for( int i = 0; i < n; i++ )
	{
		const float g = turn + i * 6.2831853f / n;
		a.Oval( x + cosf( g ) * r * 0.58f, y + sinf( g ) * r * 0.58f, r * 0.5f, w, g, c * ( 0.94f + 0.12f * ( i & 1 )) * ( sinf( g ) > 0.3f ? 0.86f : 1.0f ), 0.2f );
	}
}
static void Plant( canvas_t &a, int t )
{
	a.wrap = false;
	a.Clear( C( 0x4c7a34 ));
	switch( t )
	{
	case STUT_ROSE:
	{
		static const float at[4][2] = { { 14, 25 }, { 47, 15 }, { 31, 33 }, { 53, 38 } };
		a.Grass( 14, 6, 15, C( 0x2e5a26 ), C( 0x5f9a44 ));
		for( int i = 0; i < 4; i++ )
		{
			const float x = at[i][0], y = at[i][1], foot = 32 + ( x - 32 ) * 0.45f;
			a.Blade( foot, y + 3, x - foot, 3.0f, STEM1, STEM2 );
			for( int k = 0; k < 3; k++ )
			{
				const float ly = y + 12 + k * ( 56 - y - 12 ) / 3.2f, s = k & 1 ? -1.0f : 1.0f, lx = foot + ( x - foot ) * powf(( 64 - ly ) / ( 64 - y ), 2 );
				a.Oval( lx + s * 5.5f, ly, 5.5f, 2.7f, s * -0.45f, C( 0x3f7f34 ) * ( 1.1f - 0.1f * k ));
				a.Line( lx, ly + 1.5f, lx + s * 8, ly - 1.8f, 0.5f, C( 0x7ab65a ), 0.7f );
			}
			a.Oval( x - 4, y + 5, 4, 1.6f, 2.4f, C( 0x4f8a3c )); a.Oval( x + 4, y + 5, 4, 1.6f, 0.7f, C( 0x4f8a3c ));
			const float r = i == 2 ? 6.3f : 7.6f;
			for( int k = 0; k < 6; k++ ) a.Disc( x + cosf( k * 1.05f ) * r * 0.5f, y + sinf( k * 1.05f ) * r * 0.45f, r * 0.55f, C( 0xb01c2c ) * ( k & 1 ? 1.0f : 0.84f ), 0.35f );
			a.Disc( x, y - 0.5f, r * 0.62f, C( 0xd8303c ), 0.3f );
			for( int k = 0; k < 22; k++ ) { const float g = k * 0.5f, q = r * 0.58f * ( 1 - k / 24.0f ); a.Px( (int)( x + cosf( g ) * q ), (int)( y - 0.5f + sinf( g ) * q * 0.85f ), C( k < 12 ? 0x8a1020 : 0x6c0a18 ), 0.85f ); }
			a.Disc( x - 2, y - 3, 1.3f, C( 0xff7a78 ), 0 );
		}
		break;
	}
	case STUT_DAISY:
	case STUT_MARIGOLD:
	{
		const bool daisy = t == STUT_DAISY;
		static const float at[7][3] = { { 12, 30, 7 }, { 28, 18, 8 }, { 47, 24, 7.5f }, { 38, 39, 6.5f }, { 56, 43, 6 }, { 19, 46, 6 }, { 6, 47, 4.5f } };
		a.Grass( 20, 8, 20, C( 0x356628 ), C( 0x73ae4c ));
		for( int i = 0; i < 7; i++ )
		{
			const float x = at[i][0], y = at[i][1], r = at[i][2], foot = 32 + ( x - 32 ) * 0.65f;
			a.Blade( foot, y, x - foot, 2.2f, STEM1, STEM2 );
			LongLeaf( a, foot, 63, i & 1 ? 7.0f : -7.0f, 13, 4, C( 0x4c8a38 ));
			if( daisy )
			{
				Petals( a, x, y, 13, r * 1.12f, r * 0.19f, C( 0xf4f2ea ), i * 0.4f );
				a.Disc( x, y, r * 0.33f, C( 0xeeb422 ), 0.4f ); a.Px( (int)x, (int)y + 1, C( 0xb87a10 ), 0.7f );
			}
			else
			{
				Petals( a, x, y, 11, r, r * 0.3f, C( 0xd86a10 ), i * 0.3f ); Petals( a, x, y, 9, r * 0.72f, r * 0.26f, C( 0xf39a1c ), i * 0.9f );
				Petals( a, x, y, 6, r * 0.42f, r * 0.2f, C( 0xffc640 )); a.Disc( x, y, 1.1f, C( 0xa84a08 ));
			}
		}
		break;
	}
	case STUT_TALLGRASS:
		a.Grass( 46, 14, 34, C( 0x2f5c24 ), C( 0x5c9a3e ));
		a.Grass( 34, 26, 56, C( 0x3c7230 ), C( 0x86c058 ));
		for( int i = 0; i < 5; i++ )
		{
			const float x = 9 + i * 11.5f, y = a.Rnd( 7, 20 ), b = a.Rnd( -5, 5 );
			a.Blade( x, y, b, 1.4f, C( 0x5c8a3c ), C( 0xb8b070 ));
			for( int k = 0; k < 7; k++ ) a.Oval( x + b + ( k & 1 ? 1.4f : -1.4f ), y + k * 1.9f, 1.9f, 0.9f, k & 1 ? -1.0f : 1.0f + 3.14f, C( 0xcabf82 ) * a.Rnd( 0.85f, 1.05f ));
		}
		break;
	case STUT_REED:
		a.Grass( 26, 30, 58, C( 0x4c6c2c ), C( 0x9cb45c ));
		for( int i = 0; i < 6; i++ )
		{
			const float x = 7 + i * 10 + a.Rnd( -2, 2 ), y = a.Rnd( 4, 20 ), b = a.Rnd( -3, 3 );
			a.Blade( x, y - 3, b, 1.8f, C( 0x5c7a34 ), C( 0xa8b868 ));
			for( int k = 0; k < 13; k++ ) { const float w = k == 0 || k == 12 ? 1 : 2; for( float d = -w; d <= w; d++ ) a.Px( (int)( x + b + d ), (int)( y + k ), C( 0x7a4a24 ) * ( d < 0 ? 1.2f : 0.85f ) * a.Rnd( 0.9f, 1.1f )); }
		}
		break;
	case STUT_BUSH:
		for( int i = 0; i < 6; i++ ) a.Line( 32, 64, 8 + i * 9.5f, 36, 1.6f, C( 0x5a4028 ));
		for( int i = 0; i < 420; i++ )
		{
			const float q = i / 420.0f, g = a.Rnd( 0, 6.28f ), r = sqrtf( a.Rnd() ), x = 32 + cosf( g ) * r * 29, y = 37 + sinf( g ) * r * 23;
			if( y > 61 ) continue;
			const float l = ( 0.55f + 0.5f * q ) * ( 1.12f - 0.4f * ( y - 14 ) / 48 ) * a.Rnd( 0.88f, 1.12f );
			a.Oval( x, y, 3.3f, 1.8f, a.Rnd( 0, 6.28f ), Mix( C( 0x3c7a30 ), C( 0x74a842 ), a.Rnd() * 0.6f ) * l );
		}
		for( int i = 0; i < 11; i++ )
		{
			const float g = i * 2.4f, r = 6 + i * 1.8f, x = 32 + cosf( g ) * r, y = 36 + sinf( g ) * r * 0.75f;
			a.Disc( x, y, 2.1f, C( 0xc42c30 ), 0.5f ); a.Px( (int)x - 1, (int)y - 1, C( 0xff9c94 ));
		}
		break;
	case STUT_SUNFLOWER:
	{
		static const float at[3][3] = { { 20, 15, 13.5f }, { 47, 25, 12 }, { 30, 42, 9 } };
		a.Grass( 14, 6, 14, C( 0x356628 ), C( 0x6ca448 ));
		for( int i = 0; i < 3; i++ )
		{
			const float x = at[i][0], y = at[i][1], r = at[i][2], foot = 32 + ( x - 32 ) * 0.5f;
			a.Blade( foot, y, x - foot, 4, STEM1, STEM2 );
			if( i < 2 )
			{
				a.Oval( foot - 8, 47 - i * 3, 8, 4.2f, 0.35f, C( 0x3e7c30 )); a.Oval( foot + 8, 52 - i * 2, 8, 4.2f, -0.4f, C( 0x4b8c3a ));
				a.Line( foot, 50 - i * 3.0f, foot - 14, 45 - i * 3.0f, 0.5f, C( 0x86bc62 ), 0.7f ); a.Line( foot, 55 - i * 2.0f, foot + 14, 49 - i * 2.0f, 0.5f, C( 0x86bc62 ), 0.7f );
			}
			Petals( a, x, y, 15, r, r * 0.17f, C( 0xe29a12 )); Petals( a, x, y, 15, r * 0.95f, r * 0.16f, C( 0xffcc28 ), 0.21f );
			a.Disc( x, y, r * 0.43f, C( 0x5a3414 ), 0.35f );
			for( int k = 0; k < 26; k++ ) { const float g = k * 2.4f, q = r * 0.4f * sqrtf( k / 26.0f ); a.Px( (int)( x + cosf( g ) * q ), (int)( y + sinf( g ) * q ), C( k & 1 ? 0x8a5a22 : 0x341c0a )); }
		}
		break;
	}
	case STUT_TULIPRED:
	case STUT_TULIPYELLOW:
	{
		const rgb_t c = C( t == STUT_TULIPRED ? 0xd42a3a : 0xf6c022 ), d = C( t == STUT_TULIPRED ? 0x98142a : 0xd88a10 ), l = C( t == STUT_TULIPRED ? 0xff7468 : 0xffe67c );
		static const float at[5][2] = { { 10, 27 }, { 24, 14 }, { 39, 23 }, { 54, 13 }, { 32, 37 } };
		for( int i = 0; i < 5; i++ )
		{
			const float x = at[i][0], y = at[i][1], foot = 32 + ( x - 32 ) * 0.75f;
			LongLeaf( a, foot, 63, -8, 29, 6.5f, C( 0x4a8c46 )); LongLeaf( a, foot, 63, 8, 24, 6.5f, C( 0x62a452 ));
			a.Blade( foot, y + 6, x - foot, 2.8f, STEM1, STEM2 );
			a.Oval( x - 4, y, 7.5f, 3.2f, 1.35f, d ); a.Oval( x + 4, y, 7.5f, 3.2f, 1.8f, d );
			a.Oval( x, y + 1, 7.6f, 4.6f, 1.57f, c, 0.3f ); a.Oval( x - 1.6f, y - 1, 4.6f, 1.1f, 1.6f, l, 0 );
			a.Line( x + 2.6f, y - 4, x + 2.2f, y + 6, 0.5f, d, 0.8f );
		}
		break;
	}
	case STUT_LAVENDER:
		a.Grass( 30, 12, 30, C( 0x4a6e4a ), C( 0x8cae80 ));
		for( int i = 0; i < 12; i++ )
		{
			const float x = 5 + i * 4.9f, y = 5 + ( i * 7 % 5 ) * 4 + a.Rnd( 0, 3 ), b = ( x - 32 ) * 0.1f;
			a.Blade( x - b, y, b, 1.6f, C( 0x4a6e4a ), C( 0x7ca070 ));
			for( int k = 0; k < 11; k++ )
			{
				const float w = k < 3 ? 1.3f : 2.2f;
				a.Oval( x + ( k & 1 ? 1.5f : -1.5f ), y + k * 2.0f, w, 1.3f, k & 1 ? -0.5f : 0.5f, Mix( C( 0x8a5cc8 ), C( 0xc09af0 ), a.Rnd( )) * ( 1.08f - 0.025f * k ));
			}
		}
		break;
	case STUT_HYDRANGEA:
	{
		static const float at[3][3] = { { 17, 24, 13 }, { 46, 20, 14 }, { 33, 41, 12 } };
		static const int color[3] = { 0x6f8ce4, 0xc078d4, 0xee86b4 };
		for( int i = 0; i < 9; i++ ) a.Oval( 7 + i * 6.3f, 52 + ( i & 1 ) * 4, 8, 5, i & 1 ? 0.6f : -0.6f + 3.14f, C( 0x3a7434 ) * a.Rnd( 0.85f, 1.15f ));
		for( int i = 0; i < 3; i++ )
		{
			const float x = at[i][0], y = at[i][1], r = at[i][2];
			a.Blade( 32 + ( x - 32 ) * 0.5f, y, ( x - 32 ) * 0.5f, 3, STEM1, STEM2 );
			a.Oval( x - r * 0.8f, y + r * 0.75f, 8, 4, -0.5f, C( 0x4b8c3e )); a.Oval( x + r * 0.8f, y + r * 0.75f, 8, 4, 0.5f, C( 0x3f7c34 ));
			a.Disc( x, y, r * 0.9f, C( color[i] ) * 0.62f );
			for( int k = 0; k < 46; k++ )
			{
				const float g = k * 2.4f, q = r * 0.92f * sqrtf( ( 45 - k ) / 45.0f ), fx = x + cosf( g ) * q, fy = y + sinf( g ) * q;
				const rgb_t c = Mix( C( color[i] ), C( 0xffffff ), a.Rnd( 0.05f, 0.35f )) * ( 1.08f - 0.3f * ( fy - y + r ) / ( 2 * r ));
				for( int m = 0; m < 4; m++ ) a.Disc( fx + ( m == 0 ? 1.1f : m == 1 ? -1.1f : 0 ), fy + ( m == 2 ? 1.1f : m == 3 ? -1.1f : 0 ), 1.1f, c, 0 );
				a.Px( (int)fx, (int)fy, C( 0xfff4c8 ), 0.85f );
			}
		}
		break;
	}
	case STUT_LILY:
	{
		static const float at[4][3] = { { 15, 21, 10.5f }, { 45, 14, 11 }, { 52, 36, 8.5f }, { 29, 37, 9 } };
		for( int i = 0; i < 4; i++ )
		{
			const float x = at[i][0], y = at[i][1], r = at[i][2], foot = 32 + ( x - 32 ) * 0.5f;
			a.Blade( foot, y + 2, x - foot, 2.8f, STEM1, STEM2 );
			for( int k = 0; k < 5; k++ ) { const float ly = 62 - k * 5, s = k & 1 ? -1.0f : 1.0f; a.Oval( foot + s * 5, ly - 3, 6.5f, 1.7f, s * -0.7f, C( 0x4c8e3e ) * a.Rnd( 0.9f, 1.15f )); }
			Petals( a, x, y, 3, r * 1.1f, r * 0.24f, C( 0xe8d8e4 ), 0.5f ); Petals( a, x, y, 3, r * 1.1f, r * 0.26f, C( 0xffffff ), 0.5f + 1.047f );
			for( int k = 0; k < 6; k++ ) { const float g = 0.5f + k * 1.047f; a.Line( x, y, x + cosf( g ) * r * 0.75f, y + sinf( g ) * r * 0.75f, 0.5f, C( 0xe884b0 ), 0.75f ); }
			a.Disc( x, y, 1.7f, C( 0xb8d070 ));
			for( int k = 0; k < 5; k++ ) { const float g = k * 1.256f - 1.5f; a.Line( x, y, x + cosf( g ) * r * 0.45f, y + sinf( g ) * r * 0.45f, 0.4f, C( 0xe0e8a0 )); a.Disc( x + cosf( g ) * r * 0.47f, y + sinf( g ) * r * 0.47f, 1, C( 0xb85a1c ), 0 ); }
		}
		break;
	}
	case STUT_FERN:
		for( int i = 0; i < 9; i++ )
		{
			const float g = ( i - 4 ) * 0.33f + ( i & 1 ? 0.08f : 0 ), len = 50 - fabsf( g ) * 11;
			const rgb_t c = Mix( C( 0x2f6a2a ), C( 0x6cae48 ), ( i * 4 % 9 ) / 9.0f );
			float px = 32, py = 64;
			for( int k = 1; k <= 17; k++ )
			{
				const float u = k / 17.0f, w = g * ( 0.45f + 0.9f * u ), x = px + sinf( w ) * len / 17, y = py - cosf( w ) * len / 17, s = 8.2f * sinf( 3.0f * ( 1.02f - u )) + 0.8f;
				a.Line( px, py, x, y, 1, c * 0.7f );
				if( k > 2 ) for( int q = -1; q < 2; q += 2 ) a.Oval( x + cosf( w ) * q * s * 0.5f, y + sinf( w ) * q * s * 0.5f - s * 0.16f, s * 0.55f, 1.15f, w - q * 0.35f, c * ( q < 0 ? 1.14f : 0.9f ));
				px = x; py = y;
			}
		}
		break;
	case STUT_MUSHROOM:
	{
		static const float at[4][4] = { { 40, 24, 15, 1 }, { 17, 37, 11, 1 }, { 53, 47, 8, 0 }, { 30, 51, 6.5f, 0 } };
		a.Grass( 30, 5, 13, C( 0x356628 ), C( 0x73ae4c ));
		for( int i = 0; i < 4; i++ )
		{
			const float x = at[i][0], y = at[i][1], r = at[i][2];
			for( int k = (int)y; k < W; k++ ) { const float h = r * ( 0.24f + 0.12f * ( k - y ) / ( W - y )); for( float d = -h; d <= h; d++ ) a.Px( (int)( x + d ), k, C( 0xeee4cc ) * ( 1.0f - 0.22f * d / h )); }
			a.Oval( x, y + 1, r * 0.95f, r * 0.24f, 0, C( 0xc8b898 ), 0 );
			for( int py = (int)( y - r * 0.85f ); py <= (int)y; py++ ) for( int px = (int)( x - r ); px <= (int)( x + r ); px++ )
			{
				const float dx = ( px + 0.5f - x ) / r, dy = ( py + 0.5f - y ) / ( r * 0.85f );
				if( dx * dx + dy * dy <= 1 ) a.Px( px, py, C( at[i][3] > 0 ? 0xcc2c24 : 0xb8783c ) * ( 1.05f - 0.25f * dx + 0.2f * -dy - 0.2f ));
			}
			if( at[i][3] > 0 ) { static const float dot[6][3] = { { -0.5f, -0.3f, 0.14f }, { 0, -0.65f, 0.16f }, { 0.45f, -0.35f, 0.13f }, { -0.05f, -0.2f, 0.11f }, { -0.76f, -0.14f, 0.09f }, { 0.76f, -0.14f, 0.09f } }; for( int k = 0; k < 6; k++ ) a.Disc( x + dot[k][0] * r, y + dot[k][1] * r, std::max( dot[k][2] * r, 0.9f ), C( 0xfcf4e8 ), 0.1f ); }
		}
		break;
	}
	case STUT_WHEAT:
		a.Grass( 30, 20, 38, C( 0x8a7a34 ), C( 0xc8b054 ));
		for( int i = 0; i < 13; i++ )
		{
			const float x = 4 + i * 4.7f, y = 6 + ( i * 5 % 7 ) * 2.3f, b = a.Rnd( -4, 4 );
			a.Blade( x, y + 6, b, 1.5f, C( 0xa08c40 ), C( 0xd8bc60 ));
			for( int k = 0; k < 8; k++ )
			{
				const float s = k & 1 ? 1.0f : -1.0f;
				a.Oval( x + b + s * 1.5f, y + 2 + k * 1.9f, 2.2f, 1.1f, s * -1.0f, C( 0xe8c04c ) * a.Rnd( 0.85f, 1.1f ));
				if( k < 5 ) a.Line( x + b + s * 2, y + 1 + k * 1.9f, x + b + s * 3.5f, y - 5 + k * 1.9f, 0.4f, C( 0xd8b858 ));
			}
		}
		break;
	}
	// nothing may float over the ground
	for( int x = 0; x < W; x++ ) if( a.p[(( W - 2 ) * W + x ) * 4 + 3] && !a.p[(( W - 1 ) * W + x ) * 4 + 3] ) memcpy( &a.p[(( W - 1 ) * W + x ) * 4], &a.p[(( W - 2 ) * W + x ) * 4], 4 );
}

static void Draw( canvas_t &a, int t )
{
	switch( t )
	{
	case STUT_ASPHALT: Asphalt( a ); break;
	case STUT_LANEX: case STUT_LANEY: RoadLine( a, 0, t == STUT_LANEY ); break;
	case STUT_YELLOWX: case STUT_YELLOWY: RoadLine( a, 1, t == STUT_YELLOWY ); break;
	case STUT_ZEBRAX: case STUT_ZEBRAY: RoadLine( a, 2, t == STUT_ZEBRAY ); break;
	case STUT_SIDEWALK:
		for( int i = 0; i < 4; i++ )
		{
			const int x = ( i & 1 ) * 32, y = ( i >> 1 ) * 32;
			a.Rect( x, y, 32, 32, C( 0xa9a69f ) * ( i == 0 || i == 3 ? 1.0f : 0.94f ));
			a.Rect( x + 4, y + 4, 24, 24, C( 0xb2afa8 ) * ( i == 0 || i == 3 ? 0.96f : 1.0f ));
		}
		a.Noise( 0.05f, 8 ); a.Grain( 0.06f );
		for( int i = 0; i < 4; i++ ) { const int x = ( i & 1 ) * 32, y = ( i >> 1 ) * 32; a.Bevel( x, y, 32, 32, 0.22f, 1 ); a.Bevel( x + 4, y + 4, 24, 24, 0.09f, 1 ); }
		break;
	case STUT_CURB:
		a.Fill( C( 0xa5a29b )); a.Noise( 0.06f, 8 ); a.Grain( 0.07f );
		a.Shade( 0, 0, W, 3, 1.16f ); a.Shade( 0, 58, W, 6, 0.8f ); a.Shade( 0, 0, 1, W, 0.62f ); a.Shade( 1, 0, 1, W, 1.12f );
		break;
	case STUT_PAINTWHITE: Paint( a, 0xe9e6de ); break;
	case STUT_PAINTYELLOW: Paint( a, 0xe3bd6a ); break;
	case STUT_PAINTBLUE: Paint( a, 0x86aec6 ); break;
	case STUT_PAINTGREEN: Paint( a, 0x93b890 ); break;
	case STUT_PAINTPINK: Paint( a, 0xdda39c ); break;
	case STUT_OFFICE:
		for( int y = 0; y < W; y++ ) for( int x = 0; x < W; x++ )
		{
			const int px = x & 31, py = y & 31;
			rgb_t c = Mix( C( 0x7fb2cc ), C( 0x2d536a ), ( py + ( y > 31 ? 6 : 0 )) / 40.0f );
			if((( px + py ) % 38 ) > 30 ) c = c * 1.2f;
			a.Px( x, y, px < 2 || py < 2 ? C( 0xaeb6bc ) : c );
		}
		a.Shade( 0, 2, W, 1, 0.66f ); a.Shade( 0, 34, W, 1, 0.66f ); a.Shade( 2, 0, 1, W, 0.72f ); a.Shade( 34, 0, 1, W, 0.72f );
		break;
	case STUT_FLATS: case STUT_FLATSLIT: Flats( a, t == STUT_FLATSLIT ); break;
	case STUT_SHUTTER:
		a.Fill( C( 0x9ba3a8 )); a.Noise( 0.04f, 4 ); a.Grain( 0.02f );
		for( int y = 0; y < W; y += 8 ) { a.Shade( 0, y, W, 2, 1.18f ); a.Shade( 0, y + 5, W, 1, 0.84f ); a.Shade( 0, y + 6, W, 2, 0.6f ); }
		break;
	case STUT_GRANITE:
		a.Fill( C( 0x6e6a70 )); a.Noise( 0.1f, 8 );
		for( int i = 0; i < 1500; i++ ) { static const int c[4] = { 0x9a949c, 0x3c383e, 0xb4a8a4, 0x56525a }; a.Px( a.Int( W ), a.Int( W ), C( c[i & 3] ), 0.75f ); }
		a.Bevel( 0, 0, W, W, 0.25f, 1 );
		break;
	case STUT_REDTILE:
		for( int i = 0; i < 16; i++ ) { const int x = ( i & 3 ) * 16, y = ( i >> 2 ) * 16; a.Rect( x, y, 16, 16, C( 0xa8503a ) * a.Rnd( 0.88f, 1.1f )); }
		a.Noise( 0.07f, 16 ); a.Grain( 0.05f );
		for( int i = 0; i < 16; i++ ) { const int x = ( i & 3 ) * 16, y = ( i >> 2 ) * 16; a.Bevel( x + 1, y + 1, 15, 15, 0.14f ); a.Rect( x, y, 16, 1, C( 0xc0b09c )); a.Rect( x, y, 1, 16, C( 0xc0b09c )); }
		break;
	case STUT_PARQUET:
		for( int k = 0; k < 4; k++ ) for( int i = 0; i < 4; i++ )
		{
			const int x0 = ( k & 1 ) * 32, y0 = ( k >> 1 ) * 32;
			const bool flat = k == 0 || k == 3;
			const rgb_t c = C( 0xa8703c ) * a.Rnd( 0.82f, 1.14f );
			const int x = flat ? x0 : x0 + i * 8, y = flat ? y0 + i * 8 : y0, w = flat ? 32 : 8, h = flat ? 8 : 32;
			a.Rect( x, y, w, h, c );
			for( int q = 0; q < 5; q++ ) { const int o = 1 + a.Int( 6 ), s = a.Int( 20 ); if( flat ) a.Shade( x + s, y + o, 12, 1, 0.88f ); else a.Shade( x + o, y + s, 1, 12, 0.88f ); }
			a.Bevel( x, y, w, h, 0.17f );
		}
		a.Grain( 0.03f );
		break;
	case STUT_STEELPLATE:
		a.Fill( C( 0x7c8288 )); a.Noise( 0.07f, 4 ); a.Grain( 0.03f );
		for( int k = 0; k < 32; k++ )
		{
			const int x = ( k & 7 ) * 8 + 4, y = ( k >> 3 ) * 16 + (( k & 1 ) ? 12 : 4 ), s = ( k & 1 ) ? 1 : -1;
			for( int i = -3; i < 4; i++ ) { a.Dark( x + i, y + i * s, 1.38f ); a.Dark( x + i, y + i * s + 1, 1.12f ); a.Dark( x + i, y + i * s + 2, 0.68f ); }
		}
		break;
	case STUT_CONTRED: Container( a, 0xa83c2e ); break;
	case STUT_CONTBLUE: Container( a, 0x2f628f ); break;
	case STUT_CONTGREEN: Container( a, 0x3e7a52 ); break;
	case STUT_CARRED: CarPaint( a, 0xbc2020 ); break;
	case STUT_CARBLUE: CarPaint( a, 0x2456a4 ); break;
	case STUT_CARWHITE: CarPaint( a, 0xe2e4e6 ); break;
	case STUT_CARBLACK: CarPaint( a, 0x2a2c30 ); break;
	case STUT_CARYELLOW: CarPaint( a, 0xf0b418 ); break;
	case STUT_CARGLASS:
		for( int y = 0; y < W; y++ ) for( int x = 0; x < W; x++ )
		{
			const int d = ( x + y ) & 63;
			a.Px( x, y, C( 0x263642 ) * ( d < 12 ? 1.7f : d > 17 && d < 22 ? 1.4f : 1.0f + 0.1f * cosf( y * 6.2831853f / W )));
		}
		break;
	case STUT_RUBBER:
		a.Fill( C( 0x26272a )); a.Noise( 0.1f, 8 ); a.Grain( 0.08f );
		for( int y = 0; y < W; y += 8 ) { a.Shade( 0, y, W, 2, 0.6f ); a.Shade( 0, y + 2, W, 1, 1.35f ); }
		a.Shade( 30, 0, 3, W, 0.6f );
		break;
	case STUT_HEADLIGHT:
		a.Fill( C( 0xb8bcc0 )); a.Bevel( 0, 0, W, W, 0.3f, 3 );
		for( int y = 0; y < W; y++ ) for( int x = 0; x < W; x++ )
		{
			const float r = hypotf( x - 31.5f, y - 31.5f );
			if( r < 27 ) a.Px( x, y, r > 24 ? C( 0x6c7074 ) : Mix( C( 0xffffff ), C( 0xffeaa4 ), r / 24 ) * ( 1.0f - 0.10f * (( x / 5 ) & 1 ) * ( r > 9 )));
		}
		break;
	case STUT_TAILLIGHT:
		a.Fill( C( 0xc81414 )); a.Bevel( 0, 0, W, W, 0.35f, 3 );
		for( int y = 4; y < W - 4; y += 6 ) for( int x = 4; x < W - 4; x += 6 ) { a.Rect( x, y, 5, 5, C( 0xff3024 )); a.Rect( x + 1, y + 1, 2, 2, C( 0xff9c80 )); }
		a.Rect( 4, 40, W - 8, 10, C( 0xffb040 ));
		for( int x = 4; x < W - 4; x += 4 ) a.Shade( x, 40, 1, 10, 0.8f );
		break;
	case STUT_GRILLE:
		a.Fill( C( 0x1c1e20 ));
		for( int y = 6; y < W - 4; y += 8 ) { a.Rect( 4, y, W - 8, 4, C( 0xa4aab0 )); a.Shade( 4, y + 2, W - 8, 2, 0.6f ); }
		for( int i = 0; i < 4; i++ ) { a.Rect( i, i, W - 2 * i, 1, C( 0xc8ccd0 )); a.Rect( i, W - 1 - i, W - 2 * i, 1, C( 0x888c90 )); a.Rect( i, i, 1, W - 2 * i, C( 0xc8ccd0 )); a.Rect( W - 1 - i, i, 1, W - 2 * i, C( 0x888c90 )); }
		break;
	case STUT_NEONPINK: case STUT_NEONBLUE:
		for( int y = 0; y < W; y++ ) for( int x = 0; x < W; x++ )
		{
			const float d = std::min( std::min( x, W - 1 - x ), std::min( y, W - 1 - y )) + 0.5f, tube = 1.0f - std::min( 1.0f, fabsf( d - 10 ) / 7 ); // a tube round the side
			const rgb_t c = C( t == STUT_NEONPINK ? 0xff3cae : 0x2c9cff );
			a.Px( x, y, tube > 0.55f ? Mix( c, C( 0xffffff ), ( tube - 0.55f ) * 1.9f ) : c * ( 0.42f + tube * 0.9f ));
		}
		break;
	case STUT_SCREEN:
		for( int y = 0; y < W; y++ ) for( int x = 0; x < W; x++ ) a.Px( x, y, Mix( C( 0x3a1c8c ), C( 0xe8408c ), ( x + y ) / 126.0f ));
		a.Disc( 44, 22, 13, C( 0xffc83c ), 0.15f ); a.Disc( 44, 22, 8, C( 0xff8a3c ), 0.1f );
		for( int i = 0; i < 9; i++ ) a.Rect( i * 7, 64 - 8 - ( i * 5 % 4 ) * 5, 6, 30, C( 0x1c1040 ));
		for( int i = 0; i < 24; i++ ) a.Rect( ( i % 9 ) * 7 + 1 + ( i & 1 ) * 3, 50 + ( i / 9 ) * 5, 1, 2, C( 0xffe890 ));
		a.Rect( 6, 9, 22, 4, C( 0xffffff )); a.Rect( 6, 16, 15, 4, C( 0x6cf0ff )); a.Rect( 6, 23, 19, 2, C( 0xffffff ), 0.7f );
		for( int y = 0; y < W; y += 4 ) a.Shade( 0, y, W, 1, 0.84f );
		a.wrap = false; for( int i = 0; i < 2; i++ ) { a.Rect( i, 0, 1, W, C( 0x202226 )); a.Rect( W - 1 - i, 0, 1, W, C( 0x202226 )); a.Rect( 0, i, W, 1, C( 0x202226 )); a.Rect( 0, W - 1 - i, W, 1, C( 0x202226 )); }
		break;
	case STUT_LEAFDARK: Leaves( a, 0x2f6a2c, 0x4c8a38, 4.4f, 330 ); break;
	case STUT_LEAFLIGHT: Leaves( a, 0x6aa83a, 0x9cc850, 4.2f, 340 ); break;
	case STUT_LEAFPINK: Leaves( a, 0xee9cba, 0xffdce6, 3.4f, 460 ); break;
	case STUT_LEAFAUTUMN: Leaves( a, 0xd06a22, 0xe8b030, 4.6f, 320 ); break;
	case STUT_LEAFPINE: Leaves( a, 0x2a5e40, 0x4a8452, 5.5f, 620, true ); break;
	case STUT_BIRCH:
		a.Fill( C( 0xe2ded2 )); a.Noise( 0.07f, 8 ); a.Grain( 0.05f );
		for( int i = 0; i < 26; i++ ) { const int x = a.Int( W ), y = a.Int( W ), l = 5 + a.Int( 14 ); a.Rect( x, y, l, 1, C( 0x38342e ), 0.85f ); if( l > 11 ) a.Rect( x + 2, y + 1, l - 5, 1 + ( l > 15 ), C( 0x2c2824 ), 0.85f ); }
		break;
	case STUT_OLDBARK:
		Bark( a, 0x6a5036, 0x2e2014, 15 );
		for( int i = 0; i < 60; i++ ) a.Disc( a.Rnd( 0, W ), 6 + a.Rnd( 0, 20 ), a.Rnd( 0.8f, 2.2f ), C( 0x64803c ) * a.Rnd( 0.75f, 1.1f ), 0.2f ); // moss
		break;
	case STUT_PALMBARK:
		a.Fill( C( 0x9c7c50 )); a.Noise( 0.08f, 8 ); a.Grain( 0.08f );
		for( int y = 0; y < W; y += 16 ) for( int x = 0; x < W; x++ ) { const int d = y + ( abs(( x + ( y & 16 )) % 32 - 16 ) >> 2 ); a.Dark( x, d, 0.5f ); a.Dark( x, d + 1, 0.64f ); a.Dark( x, d + 2, 1.24f ); a.Dark( x, d + 3, 1.16f ); a.Dark( x, d + 14, 0.84f ); }
		break;
	case STUT_BAMBOO:
		for( int k = 0; k < 4; k++ ) for( int x = 0; x < 16; x++ ) for( int y = 0; y < W; y++ )
		{
			const float s = sinf(( x + 0.5f ) / 16 * 3.14159f );
			const int j = ( y + k * 19 ) & 63;
			a.Px( k * 16 + x, y, C( k & 1 ? 0x86a840 : 0x9cb850 ) * (( x < 1 ? 0.35f : 0.55f + 0.5f * s ) * ( j < 2 ? 0.55f : j < 4 ? 1.25f : 1.0f )));
		}
		a.Grain( 0.03f );
		break;
	case STUT_MEADOW:
		a.Fill( C( 0x4f8a34 )); a.Noise( 0.14f, 8 );
		for( int i = 0; i < 360; i++ ) { const float x = a.Rnd( 0, W ), y = a.Rnd( 0, W ); a.Line( x, y, x + a.Rnd( -2, 2 ), y - a.Rnd( 2, 5 ), 0.5f, C( i & 1 ? 0x74b048 : 0x3c7428 ), 0.8f ); }
		for( int i = 0; i < 22; i++ )
		{
			static const int c[5] = { 0xf8f4ea, 0xf4c430, 0xe8508c, 0xa070e0, 0xe84838 };
			const float x = a.Rnd( 0, W ), y = a.Rnd( 0, W );
			for( int k = 0; k < 4; k++ ) a.Disc( x + ( k == 0 ? 1.5f : k == 1 ? -1.5f : 0 ), y + ( k == 2 ? 1.5f : k == 3 ? -1.5f : 0 ), 1.2f, C( c[i % 5] ), 0.1f );
			a.Px( (int)x, (int)y, C( i % 5 == 1 ? 0xa86410 : 0xffe060 ));
		}
		break;
	case STUT_WHEEL:
		for( int y = 0; y < W; y++ ) for( int x = 0; x < W; x++ )
		{
			const float dx = x - 31.5f, dy = y - 31.5f, r = hypotf( dx, dy ), g = atan2f( dy, dx );
			rgb_t c = C( 0x242528 );
			if( r > 29 ) c = c * ( ((int)( g * 11 + 40 ) & 1 ) ? 0.75f : 1.3f );
			else if( r > 21 ) c = c * ( r > 24 && r < 25.2f ? 1.6f : 1.15f );
			else if( r > 18.5f ) c = C( 0xc8ccd2 ) * ( 1.0f - 0.25f * ( dy / 20 ));
			else
			{
				const float w = fabsf( fmodf( g + 6.2831853f, 1.2566371f ) - 0.62831853f ) * r; // five spokes
				c = w < 3.6f || r < 6 ? C( 0xb4bac0 ) * ( 1.1f - 0.3f * ( dx + dy ) / 30 ) : C( 0x34363a );
				if( r < 2.4f ) c = C( 0x50545a );
				else if( r < 5.2f && r > 4 ) c = c * 0.7f;
			}
			a.Px( x, y, c );
		}
		break;
	case STUT_STREETLAMP:
		for( int y = 0; y < W; y++ ) for( int x = 0; x < W; x++ ) { const int d = abs( x - 32 ); a.Px( x, y, ( x & 15 ) < 1 || ( y & 31 ) < 1 ? C( 0x50483c ) : Mix( C( 0xfffbe8 ), C( 0xffd070 ), std::min( 1.0f, d / 22.0f + fabsf( y - 32.0f ) / 60 ))); }
		break;
	case STUT_TRAFFIC:
		a.Fill( C( 0x24282a )); a.Grain( 0.05f ); a.Bevel( 16, 0, 32, W, 0.4f, 2 );
		for( int k = 0; k < 3; k++ )
		{
			static const int c[3] = { 0xff3020, 0xffb818, 0x28e060 };
			a.Disc( 32, 11 + k * 21, 9.6f, C( 0x0c0e10 ), 0 );
			a.Disc( 32, 12 + k * 21, 8, C( c[k] ), 0.2f ); a.Disc( 30, 9 + k * 21, 2.4f, Mix( C( c[k] ), C( 0xffffff ), 0.7f ), 0 );
		}
		break;
	case STUT_TRASH:
		a.Fill( C( 0x3c6a4a )); a.Noise( 0.06f, 8 ); a.Grain( 0.03f );
		for( int x = 0; x < W; x += 8 ) { a.Shade( x, 0, 2, W, 0.6f ); a.Shade( x + 2, 0, 1, W, 1.25f ); }
		a.Rect( 0, 30, W, 4, C( 0x2c5038 )); a.Shade( 0, 30, W, 1, 1.4f );
		break;
	case STUT_HYDRANT:
		a.Fill( C( 0xc42a20 )); a.Noise( 0.07f, 8 ); a.Grain( 0.03f );
		for( int y = 7; y < W; y += 16 ) { a.Shade( 0, y, W, 2, 1.25f ); a.Shade( 0, y + 2, W, 2, 0.68f ); }
		a.Disc( 32, 36, 4, C( 0xe8d8a0 ), 0.4f );
		break;
	case STUT_CONE:
		a.Fill( C( 0xee6420 )); a.Noise( 0.05f, 8 );
		a.Rect( 0, 22, W, 10, C( 0xf4f2ee )); a.Rect( 0, 42, W, 7, C( 0xf4f2ee )); a.Shade( 0, 56, W, 8, 0.8f );
		break;
	case STUT_AIRCON:
		a.Fill( C( 0xdcdedc )); a.Noise( 0.02f, 4 ); a.Bevel( 0, 8, W, 48, 0.2f, 2 );
		for( int y = 10; y < 54; y++ ) for( int x = 3; x < 48; x++ )
		{
			const float dx = x - 25, dy = y - 32, r = hypotf( dx, dy ), g = atan2f( dy, dx );
			if( r < 20 ) a.Px( x, y, C( r > 18.4f ? 0x8c9094 : ( (int)r % 4 == 0 || r < 3.5f ) ? 0xb0b4b8 : ( sinf( g * 3 + r * 0.12f ) > 0.1f ? 0x54585c : 0x282a2e )));
		}
		for( int y = 14; y < 50; y += 4 ) { a.Rect( 50, y, 10, 2, C( 0x7c8084 )); a.Rect( 50, y + 2, 10, 1, C( 0xf4f4f4 )); }
		break;
	case STUT_MANHOLE:
		a.Fill( C( 0x56585a )); a.Noise( 0.1f, 8 ); a.Grain( 0.06f );
		for( int y = 0; y < W; y += 8 ) for( int x = 0; x < W; x += 8 ) { a.Shade( x + 1, y + 1, 5, 5, 1.24f ); a.Shade( x + 1, y + 6, 6, 1, 0.55f ); a.Shade( x + 6, y + 1, 1, 6, 0.6f ); }
		for( int y = 0; y < W; y++ ) for( int x = 0; x < W; x++ ) { const float r = hypotf( x - 31.5f, y - 31.5f ); if( r > 25 && r < 29 ) a.Px( x, y, C( 0x78797a ) * ( r > 27.5f ? 0.7f : 1.1f )); }
		break;
	case STUT_SIGN:
		a.Fill( C( 0xe8eaec )); a.Bevel( 0, 0, W, W, 0.2f, 1 );
		a.Rect( 3, 3, 58, 58, C( 0x1c56a8 )); a.Noise( 0.02f, 4 );
		for( int i = 0; i < 15; i++ ) a.Rect( 32 - i, 10 + i, i * 2, 1, C( 0xffffff )); // arrow ahead
		a.Rect( 27, 25, 10, 28, C( 0xffffff ));
		break;
	case STUT_MESH:
		a.Clear( C( 0x8a9096 ));
		for( int i = 0; i < 2 * W; i++ ) for( int k = 0; k < 8; k++ )
		{
			const int x = i & 63;
			a.Px( x, x + k * 16, C( 0xaab0b6 )); a.Px( x + 1, x + k * 16, C( 0x6c7278 ));
			a.Px( x, -x + k * 16, C( 0xc0c6cc )); a.Px( x + 1, -x + k * 16, C( 0x787e84 ));
		}
		a.Rect( 0, 0, W, 2, C( 0x9aa0a6 )); a.Rect( 0, 2, W, 1, C( 0x5c6268 ));
		break;
	case STUT_BARBED:
		a.Clear( C( 0x7c7468 ));
		for( int k = 0; k < 4; k++ ) for( int x = 0; x < W; x++ )
		{
			const float s = sinf( x * 6.2831853f / 16 ) * 1.6f;
			a.Px( x, (int)( 8 + k * 16 + s ), C( 0xa8a094 )); a.Px( x, (int)( 8 + k * 16 - s ), C( 0x6e665c )); a.Px( x, (int)( 9 + k * 16 + s ), C( 0x585048 ));
			if( x % 16 == 4 ) for( int q = -4; q < 5; q++ ) { a.Px( x + q, 8 + k * 16 + q, C( 0xbcb4a8 )); a.Px( x + q, 8 + k * 16 - q, C( 0x8a8276 )); }
		}
		break;
	case STUT_VINE:
		a.Clear( C( 0x2f6a2c ));
		for( int k = 0; k < 6; k++ ) for( int y = 0; y < W; y++ ) a.Px( (int)( 5 + k * 11 + 3 * sinf( y * 6.2831853f / W + k )), y, C( 0x5c4428 ));
		for( int i = 0; i < 150; i++ )
		{
			const int k = a.Int( 6 );
			const float y = a.Rnd( 0, W ), x = 5 + k * 11 + 3 * sinf( y * 6.2831853f / W + k ) + a.Rnd( -5, 5 ), l = 0.6f + 0.5f * i / 150;
			const rgb_t c = Mix( C( 0x2f6e2c ), C( 0x6aa83e ), a.Rnd( )) * l;
			a.Disc( x - 1.3f, y, 1.9f, c ); a.Disc( x + 1.3f, y, 1.9f, c ); a.Oval( x, y + 1.7f, 2.6f, 1.6f, 1.57f, c );
		}
		break;
	case STUT_BARS:
		a.Clear( C( 0x4c5054 ));
		for( int k = 0; k < 4; k++ ) for( int x = 0; x < 6; x++ ) a.Rect( 5 + k * 16 + x, 0, 1, W, C( 0x868c92 ) * ( 1.1f - 0.13f * x ));
		for( int k = 0; k < 2; k++ ) { a.Rect( 0, k ? 57 : 0, W, 7, C( 0x7a8086 )); a.Shade( 0, k ? 57 : 0, W, 2, 1.25f ); a.Shade( 0, k ? 62 : 5, W, 2, 0.66f ); }
		break;
	default: Plant( a, t ); break;
	}
}

bool Studio_DrawArt2( int t, std::vector<uint8_t> &rgba, int &size )
{
	if( t != STUT_ROSE && t != STUT_DAISY && t != STUT_TALLGRASS && t != STUT_BUSH && t != STUT_REED && ( t < STUT_ART || t > STUT_ARTEND )) return false;
	size = W;
	rgba.assign( W * W * 4, 0 );
	canvas_t a;
	a.p = &rgba[0];
	a.seed = 9176u * ( t + 3 ) + 77u;
	a.wrap = true;
	Draw( a, t );
	if( t < STUT_ART || t >= STUT_SUNFLOWER ) // plants: nothing on the edge, or a thin line shows on the other side of the picture
	{
		for( int i = 0; i < W; i++ )
			rgba[i * 4 + 3] = rgba[i * W * 4 + 3] = rgba[( i * W + W - 1 ) * 4 + 3] = 0;
	}
	return true;
}
