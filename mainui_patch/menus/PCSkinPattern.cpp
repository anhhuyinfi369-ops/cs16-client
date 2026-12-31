/*
PCSkinPattern.cpp -- [cs16-gunskin] the ready made patterns of the gun skin designer

A pattern is a colour for every place on the gun, nothing is read from a file. A new one needs:
its number in PCSkinCore.h, its name and its theme here, a case in NewPattern, and the words for
the menu in PCLang.cpp.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include <algorithm>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "PCSkinCore.h"

const char *g_skPatternNames[SKP_COUNT] =
{
	"Usual look", "Camouflage", "Tiger", "Lava", "Sunset", "Pure gold", "Cherry blossom", "Hexagon", "Cracked ice", "One color",
	"Speed lines", "Manga", "Blue aura", "Magic stars", "Anime eyes", "Night blossom",
	"Digital camo", "Desert camo", "Snow camo", "Ocean camo",
	"Brushed steel", "Carbon fiber", "Damascus steel", "Heated titanium",
	"Candy red", "Piano black", "Chrome", "Hologram",
	"Gold plated", "Silver plated", "Rose gold",
	"Purple dream", "Purple galaxy",
	"Diamond", "Ruby", "Sapphire", "Emerald", "Amethyst",
	"Rotten flesh", "Toxic slime", "Blood splatter", "Infected"
};

const char *g_skThemeNames[SK_THEMES] = { "All", "Anime", "Camouflage", "Metal", "Glossy", "Gold and silver", "Dreamy purple", "Gemstones", "Zombie" };
const unsigned char g_skThemes[SK_THEMES][SKP_COUNT + 1] =
{
	{ SKP_NONE, SKP_SPEED, SKP_MANGA, SKP_AURA, SKP_MAGIC, SKP_EYES, SKP_NIGHT, SKP_SAKURA, SKP_CAMO, SKP_DIGITAL, SKP_DESERT, SKP_SNOW, SKP_OCEAN,
		SKP_TIGER, SKP_STEEL, SKP_CARBON, SKP_DAMASCUS, SKP_TITAN, SKP_RED, SKP_BLACK, SKP_CHROME, SKP_HOLO, SKP_GOLDPLATE, SKP_SILVER, SKP_ROSE, SKP_GOLD,
		SKP_DREAM, SKP_GALAXY, SKP_DIAMOND, SKP_RUBY, SKP_SAPPHIRE, SKP_EMERALD, SKP_AMETHYST, SKP_ICE, SKP_ROTTEN, SKP_SLIME, SKP_BLOOD, SKP_INFECTED,
		SKP_LAVA, SKP_SUNSET, SKP_HEX, SKP_SOLID, SKP_COUNT },
	{ SKP_SPEED, SKP_MANGA, SKP_AURA, SKP_MAGIC, SKP_EYES, SKP_NIGHT, SKP_SAKURA, SKP_COUNT },
	{ SKP_CAMO, SKP_DIGITAL, SKP_DESERT, SKP_SNOW, SKP_OCEAN, SKP_TIGER, SKP_COUNT },
	{ SKP_STEEL, SKP_CARBON, SKP_DAMASCUS, SKP_TITAN, SKP_COUNT },
	{ SKP_RED, SKP_BLACK, SKP_CHROME, SKP_HOLO, SKP_COUNT },
	{ SKP_GOLDPLATE, SKP_SILVER, SKP_ROSE, SKP_GOLD, SKP_COUNT },
	{ SKP_DREAM, SKP_GALAXY, SKP_AMETHYST, SKP_NIGHT, SKP_MAGIC, SKP_COUNT },
	{ SKP_DIAMOND, SKP_RUBY, SKP_SAPPHIRE, SKP_EMERALD, SKP_AMETHYST, SKP_ICE, SKP_COUNT },
	{ SKP_ROTTEN, SKP_SLIME, SKP_BLOOD, SKP_INFECTED, SKP_COUNT }
};

static inline float Clamp( float v, float a, float b ) { return v < a ? a : ( v > b ? b : v ); }

static float Hash( int a, int b, int c, int seed )
{
	unsigned int h = (unsigned int)a * 374761393u + (unsigned int)b * 668265263u + (unsigned int)c * 2147483647u + (unsigned int)seed * 1274126177u;
	h = ( h ^ ( h >> 13 )) * 1274126177u;
	return (( h ^ ( h >> 16 )) & 0xFFFF ) / 65535.0f;
}

static float Noise( const float *p, float f, int seed )
{
	float sum = 0, amp = 1;
	for( int o = 0; o < 3; o++, amp *= .5f, f *= 2 )
	{
		int i[3];
		float t[3];
		for( int q = 0; q < 3; q++ )
		{
			const float v = p[q] * f + 100;
			i[q] = (int)v;
			t[q] = v - i[q];
		}
		float v = 0;
		for( int c = 0; c < 8; c++ )
			v += Hash( i[0] + ( c & 1 ), i[1] + ( c >> 1 & 1 ), i[2] + ( c >> 2 ), seed + o ) * ( c & 1 ? t[0] : 1 - t[0] ) * ( c & 2 ? t[1] : 1 - t[1] ) * ( c & 4 ? t[2] : 1 - t[2] );
		sum += v * amp;
	}
	return sum / 1.75f;
}

// distance to the border between two cells, and a number for the cell
static float Cells( float x, float y, float size, int seed, float &id )
{
	x = x / size + 50;
	y = y / size + 50;
	const int cx = (int)floor( x ), cy = (int)floor( y );
	float d0 = 9, d1 = 9;
	id = 0;
	for( int j = cy - 1; j <= cy + 1; j++ )
		for( int i = cx - 1; i <= cx + 1; i++ )
		{
			const float dx = i + Hash( i, j, 0, seed ) - x, dy = j + Hash( i, j, 1, seed ) - y, d = sqrt( dx * dx + dy * dy );
			if( d < d0 ) { d1 = d0; d0 = d; id = Hash( i, j, 2, seed ); }
			else if( d < d1 ) d1 = d;
		}
	return ( d1 - d0 ) * size;
}

static void Set( float *o, unsigned int c ) { o[0] = (float)( c >> 16 & 255 ); o[1] = (float)( c >> 8 & 255 ); o[2] = (float)( c & 255 ); } // 0xRRGGBB
static void Mix( float *o, unsigned int c, float k )
{
	float v[3];
	Set( v, c );
	k = Clamp( k, 0, 1 );
	for( int i = 0; i < 3; i++ ) o[i] += ( v[i] - o[i] ) * k;
}
static void Ramp( float *o, float t, const unsigned int *c, int n )
{
	t = Clamp( t, 0, 1 ) * ( n - 1 );
	const int i = std::min( (int)t, n - 2 );
	Set( o, c[i] );
	Mix( o, c[i + 1], t - i );
}

// ---- helpers of the newer patterns ----
struct spot_t { float p[3], n[3], u, v, fx, fz; }; // place and direction; u v = flat on the surface; f = over the whole gun

static float Frac( float v ) { return v - (float)floor( v ); }
static float Step( float a, float b, float v ) { v = Clamp(( v - a ) / ( b - a ), 0, 1 ); return v * v * ( 3 - 2 * v ); }
static float Flat( float u, float v, float f, int seed ) { const float q[3] = { u, v, 0 }; return Noise( q, f, seed ); }
static void Scale( float *o, float k ) { for( int i = 0; i < 3; i++ ) o[i] *= k; }
static void Glow( float *o, unsigned int c, float k ) // light on top
{
	float v[3];
	Set( v, c );
	for( int i = 0; i < 3; i++ ) o[i] = 255 - ( 255 - std::min( o[i], 255.0f )) * ( 1 - v[i] / 255 * Clamp( k, 0, 1 ));
}

// a studio mirrored in a smooth surface: 0 dark .. 1 white
static float Mirror( const spot_t &s, float wave )
{
	const float w = Noise( s.p, 5, 90 ) - .5f, up = s.n[2] * .55f + ( s.u * .9f + s.v * 1.7f ) + w * wave;
	const float a = Frac( up * 1.35f );                               // wide soft lights
	float l = .30f + .38f * Step( .05f, .42f, a ) - .40f * Step( .48f, .60f, a ) + .12f * Step( .8f, .98f, a );
	l += .62f * Step( .30f, .37f, a ) * ( 1 - Step( .40f, .46f, a )); // bright line
	l += .22f * Step( .70f, .725f, a ) * ( 1 - Step( .745f, .77f, a ));
	return Clamp( l + .18f * std::max( 0.0f, s.n[2] ), 0, 1 );
}

// four pointed stars in a loose grid
static float Sparkle( float u, float v, float size, int seed, float often )
{
	const int cx = (int)floor( u / size ), cy = (int)floor( v / size );
	float most = 0;
	for( int j = cy - 1; j <= cy + 1; j++ )
		for( int i = cx - 1; i <= cx + 1; i++ )
		{
			if( Hash( i, j, 5, seed ) > often ) continue;
			const float r = size * ( .22f + .55f * Hash( i, j, 6, seed ));
			const float x = (float)fabs( u - ( i + Hash( i, j, 7, seed )) * size ) / r, y = (float)fabs( v - ( j + Hash( i, j, 8, seed )) * size ) / r;
			if( x > 1 || y > 1 ) continue;
			const float arm = ( 1 - x ) * ( 1 - y ) * .035f / ( x * y + .035f ), dot = 1 - (float)sqrt( x * x + y * y ) * 5;
			most = std::max( most, std::max( arm * ( 1 - std::max( x, y )), dot ));
		}
	return Clamp( most, 0, 1 );
}

// how deep inside of a star with five points of size 1 (greater than 0 = inside), and of a heart
static float Star( float x, float y )
{
	const float a = (float)fabs( Frac(( (float)atan2( x, y ) / 6.2831853f ) * 5 + .5f ) - .5f ) * 2, r = (float)sqrt( x * x + y * y );
	return 1 - a * .56f - r + a * ( 1 - a ) * .12f;
}
static float Heart( float x, float y )
{
	y = y * 1.15f + .18f - (float)sqrt( fabs( x )) * .62f + .1f;
	return .72f - (float)sqrt( x * x + y * y );
}

// a cut stone: flat faces with their own light, thin bright edges
static void Stone( const spot_t &s, float size, const unsigned int *c, int n, unsigned int edge, float *o )
{
	float a, b;
	const float w = Flat( s.u, s.v, 3, 141 ) * .02f;
	const float e = Cells( s.u + w, s.v * 1.25f, size, 142, a ), e2 = Cells( s.u * 1.2f - s.v * .5f, s.v + s.u * .4f, size * .62f, 143, b );
	const float slope = Frac( a * 7.3f + ( s.u * ( a - .5f ) + s.v * ( b - .5f )) / size * .55f );
	Ramp( o, .52f * slope + .42f * b + .1f * s.n[2], c, n );
	if( a > .86f || ( b > .9f && a > .4f )) Glow( o, 0xffffff, .5f );    // a face that catches the light
	Glow( o, edge, .75f * ( 1 - Step( 0, size * .055f, e )) + .30f * ( 1 - Step( 0, size * .035f, e2 )));
	Glow( o, 0xffffff, 1.2f * Sparkle( s.u, s.v, size * 2.1f, 144, .45f ));
}

// drops running down from the lines of a rough grid: > 0 = inside, in units of the width of a drop
static float Drips( float u, float v, float row, float width, int seed )
{
	float most = -9;
	const int r0 = (int)floor( v / row );
	for( int r = r0; r <= r0 + 1; r++ )
	{
		const int c0 = (int)floor( u / width + r * .37f );
		for( int c = c0 - 1; c <= c0 + 1; c++ )
		{
			const float x = ( u / width + r * .37f - c - .5f - .3f * ( Hash( c, r, 1, seed ) - .5f )), top = ( r + .97f ) * row, fall = row * ( .18f + .72f * Hash( c, r, 2, seed ) * Hash( c, r, 3, seed ));
			const float half = .30f + .2f * Hash( c, r, 4, seed ), down = ( top - v ) / width; // in widths
			if( down < -.6f ) continue;
			const float end = fall / width;
			// thin in the middle, round at the end; wide where it starts
			float w = half * ( 1 - .45f * Step( 0, .8f, down )) + .4f * ( 1 - Step( -.2f, .45f, down ));
			float in = down < end ? w - (float)fabs( x ) : half * .78f - (float)sqrt( x * x + ( down - end ) * ( down - end ));
			in = std::max( in, half * .78f - (float)sqrt( x * x + ( down - end ) * ( down - end )));
			most = std::max( most, in );
		}
	}
	return most;
}

static float NewPattern( int which, const spot_t &s, float *o )
{
	const float u = s.u, v = s.v;
	float id = 0;
	switch( which )
	{
	// ---- anime ----
	case SKP_SPEED:
		{
			static const unsigned int c[] = { 0xffffff, 0xffe94d, 0xff8a1f, 0xf0283c };
			const float x = s.p[0] - .56f, y = s.p[2] - .10f, r = (float)sqrt( x * x + y * y ), a = (float)atan2( y, x ) * 28.6f + 200;
			const float h = Hash( (int)floor( a ), 0, 0, 101 ), part = (float)fabs( Frac( a ) - .5f ) * 2;
			Ramp( o, r * 2.3f, c, 4 );
			// dots of a printed page
			const float gu = Frac(( u + v ) * 62 ) - .5f, gv = Frac(( u - v ) * 62 ) - .5f;
			if( gu * gu + gv * gv < .22f * Clamp( r * 2 - .25f, 0, 1 )) Mix( o, 0xb3123f, .75f );
			// wedges that get wider to the outside
			if( h > .38f && r > .05f + .16f * h && part < Clamp(( r - .05f ) * 3.4f, .1f, .8f ) * h ) Set( o, h > .8f ? 0xffffff : 0x1a1330 );
		}
		return .55f;
	case SKP_MANGA:
		{
			// panels with slanted borders, each one drawn in another way
			const float a = u * 5.2f + v * 1.6f, row = v * 7 + ( (int)floor( a ) & 1 ? .45f : 0 );
			const int i = (int)floor( a ), j = (int)floor( row );
			const float ex = std::min( Frac( a ), 1 - Frac( a )) / 5.2f, ey = std::min( Frac( row ), 1 - Frac( row )) / 7;
			const float kind = Hash( i, j, 0, 111 );
			const float gu = Frac(( u + v ) * 74 ) - .5f, gv = Frac(( u - v ) * 74 ) - .5f, dot = gu * gu + gv * gv;
			Set( o, 0xf6f3ee );
			if( kind < .3f )      { if( dot < .30f * ( .15f + Frac( row ))) Set( o, 0x17161b ); }
			else if( kind < .52f )
			{
				const float t = (float)atan2( Frac( row ) - .5f, ( Frac( a ) - .5f ) * 1.4f ) * 14 + 60;
				if( Hash( (int)floor( t ), i, j, 112 ) > .45f && hypot( Frac( row ) - .5f, Frac( a ) - .5f ) > .16f + .2f * Hash( (int)floor( t ), i, j, 113 )) Set( o, 0x17161b );
			}
			else if( kind < .72f ) { Set( o, 0x1b1a20 ); if( Frac(( u - v * .6f ) * 70 ) < .13f ) Set( o, 0xf6f3ee ); }
			else if( kind < .88f ) { Set( o, 0xe3263a ); if( dot < .16f * ( 1.1f - Frac( row ))) Set( o, 0x8a0f22 ); if( Star(( Frac( a ) - .5f ) * 3.4f, ( Frac( row ) - .5f ) * 2.6f ) > 0 ) Set( o, 0xffffff ); }
			if( ex < .0065f || ey < .0055f ) Set( o, 0xffffff );
			if(( ex > .0042f && ex < .0082f && ey > .0040f ) || ( ey > .0036f && ey < .0072f && ex > .0046f )) Set( o, 0x09080c );
		}
		return .5f;
	case SKP_AURA:
		{
			// flames drawn in flat colours
			const float q[3] = { s.p[0] * 1.0f + s.p[2] * .7f, s.p[1], s.p[2] * .35f - s.p[0] * .25f }, w = Noise( q, 9, 121 );
			const float t = Noise( q, 13, 122 ) * .75f + w * .55f - s.fz * .55f + .05f;
			static const unsigned int c[] = { 0x0a0f33, 0x14289c, 0x1f63ff, 0x38c8ff, 0xd9fbff };
			static const float at[] = { .42f, .53f, .64f, .75f };
			int n = 0;
			while( n < 4 && t > at[n] ) n++;
			Set( o, c[n] );
			for( int i = 0; i < 4; i++ ) if( fabs( t - at[i] ) < .010f ) Set( o, i < 2 ? 0x050820 : 0xffffff ); // drawn line
			Glow( o, 0xffffff, Sparkle( u, v, .085f, 123, .4f ));
		}
		return .55f;
	case SKP_MAGIC:
		{
			static const unsigned int c[] = { 0xff9ed2, 0xf7b8ff, 0xb9b4ff, 0x9fe0ff, 0xffd7ec };
			Ramp( o, Frac( s.fx * .98f + ( Flat( u, v, 4, 131 ) - .5f ) * .22f ), c, 5 );
			if( Frac(( u + v ) * 9 ) < .5f ) Mix( o, 0xffffff, .22f );
			const float size = .078f;
			const int cx = (int)floor( u / size ), cy = (int)floor( v / size );
			for( int j = cy - 1; j <= cy + 1; j++ )
				for( int i = cx - 1; i <= cx + 1; i++ )
				{
					const float r = size * ( .26f + .2f * Hash( i, j, 0, 132 )), an = ( Hash( i, j, 1, 132 ) - .5f ) * 1.1f, kind = Hash( i, j, 4, 132 );
					const float x = ( u - ( i + .25f + .5f * Hash( i, j, 2, 132 )) * size ) / -r, y = ( v - ( j + .25f + .5f * Hash( i, j, 3, 132 )) * size ) / r;
					const float X = x * (float)cos( an ) - y * (float)sin( an ), Y = x * (float)sin( an ) + y * (float)cos( an );
					const float in = kind < .55f ? Star( X, Y ) : Heart( X * .9f, Y * .9f );
					if( in > -.13f ) Set( o, 0xffffff );
					if( in > 0 )
					{
						Set( o, kind < .3f ? 0xffd84a : ( kind < .55f ? 0x7be3ff : 0xff4f9a ));
						if( X > .1f && Y > .08f && in > .18f ) Mix( o, 0xffffff, .55f );
					}
				}
			Glow( o, 0xffffff, 1.2f * Sparkle( u, v, .05f, 133, .4f ));
		}
		return .5f;
	case SKP_EYES:
		{
			// rows of large drawn eyes between locks of hair
			const float w = .150f, h = .088f;
			const int j = (int)floor( v / h );
			const float U = u / w + ( j & 1 ? .5f : 0 );
			const int i = (int)floor( U );
			const float x = -( Frac( U ) - .5f ) * 2.35f, y = ( Frac( v / h ) - .47f ) * 2.35f * h / w * 1.55f; // seen from the side x runs to the right
			const float hue = Hash( i, j, 0, 151 );
			static const unsigned int hair[] = { 0xff7db8, 0x8d6bff, 0x49b9ff };
			static const unsigned int iris[3][3] = {{ 0x1c0f5a, 0x4a4dff, 0x7ff3ff }, { 0x4a0a2e, 0xe22d6c, 0xffc06a }, { 0x06372f, 0x12a36d, 0xcaff70 }};
			const int k = std::min( 2, (int)( hue * 3 ));
			Set( o, hair[( j % 3 + 3 ) % 3] );
			const float lock = Frac( U * 5 + (float)sin( v * 40 ) * .35f );
			Mix( o, 0x3a1550, lock < .12f ? .55f : 0 );
			if( lock > .55f && lock < .75f ) Mix( o, 0xffffff, .28f );
			// white of the eye: round below, a flat arch above
			const float top = .60f - x * x * .62f, low = -.62f + x * x * .75f;
			if( fabs( x ) < .93f && y < top && y > low )
			{
				Set( o, y > top - .17f ? 0xd3c9ea : 0xffffff );
				const float r = (float)sqrt( x * x * 1.75f + y * y * .92f );
				if( r < .56f )
				{
					Ramp( o, .5f - y * .95f, iris[k], 3 );
					if( r > .49f ) Set( o, iris[k][0] );
					if( x * x * 2.6f + y * y < .050f ) Set( o, 0x120824 );
					if( y > top - .15f ) Scale( o, .6f );
				}
				if( hypot( x - .20f, ( y - .24f ) * .9f ) < .155f || hypot( x + .19f, y + .24f ) < .075f ) Set( o, 0xffffff );
			}
			// lashes and lids
			const float lid = y - top;
			if( fabs( x ) < 1.0f && lid > -.01f && lid < .20f - .10f * (float)fabs( x )) Set( o, 0x150a20 );
			if( fabs( x ) > .74f && fabs( x ) < 1.12f && fabs( y - top - .10f - ( (float)fabs( x ) - .74f ) * 1.05f ) < .10f ) Set( o, 0x150a20 );
			if( fabs( x ) < .62f && fabs( y - low ) < .035f ) Set( o, 0x5a2a4c );
		}
		return .45f;
	case SKP_NIGHT:
		{
			static const unsigned int c[] = { 0x3b1a63, 0x1c1546, 0x0d0b26 };
			Ramp( o, s.fz * 2.6f, c, 3 );
			const float mx = s.p[0] - .50f, my = s.p[2] - .13f, m = (float)sqrt( mx * mx + my * my );
			Glow( o, 0xffd9a0, .55f * ( 1 - Step( .05f, .17f, m )));
			if( m < .062f ) { Set( o, 0xffeebf ); if( Flat( u, v, 26, 161 ) > .58f ) Mix( o, 0xe5bd82, .6f ); }
			// branches
			const float b = Flat( u * .55f, v * 1.25f, 7, 162 );
			if( fabs( b - .5f ) < .013f + .012f * Flat( u, v, 3, 163 )) Set( o, 0x1a0b14 );
			for( int pass = 0; pass < 2; pass++ )
			{
				const float size = pass ? .046f : .070f;
				const int cx = (int)floor( u / size ), cy = (int)floor( v / size );
				for( int j = cy - 1; j <= cy + 1; j++ )
					for( int i = cx - 1; i <= cx + 1; i++ )
					{
						if( Hash( i, j, 9, 164 + pass ) > ( pass ? .75f : .6f )) continue;
						const float dx = u - ( i + Hash( i, j, 0, 164 + pass )) * size, dy = v - ( j + Hash( i, j, 1, 164 + pass )) * size;
						const float a = Hash( i, j, 3, 164 + pass ) * 6.28f, R = size * ( .26f + .14f * Hash( i, j, 2, 164 + pass ));
						if( pass ) // a petal in the wind
						{
							const float X = ( dx * (float)cos( a ) + dy * (float)sin( a )) / R, Y = ( dy * (float)cos( a ) - dx * (float)sin( a )) / R;
							if( X * X + Y * Y * 3.4f < .5f ) Set( o, X > .15f ? 0xffe3ef : 0xff9cc8 );
							continue;
						}
						const float d = (float)sqrt( dx * dx + dy * dy ), t = (float)atan2( dy, dx ) + a, e = R * ( .60f + .40f * (float)fabs( cos( t * 2.5f )));
						Glow( o, 0xff5aa8, .35f * ( 1 - Step( R * .7f, R * 1.7f, d )));
						if( d < e * 1.12f ) Set( o, 0xd1367d );
						if( d < e ) { Set( o, 0xffb3d3 ); Mix( o, 0xffffff, d / R * .9f ); }
						if( d < R * .32f ) Set( o, 0xd1367d );
						if( d < R * .20f ) Set( o, 0xffe27a );
					}
			}
			Glow( o, 0xffffff, .9f * Sparkle( u, v, .045f, 166, .3f ));
		}
		return .7f;

	// ---- camouflage ----
	case SKP_DIGITAL:
		{
			const float px = .0095f;
			const float a = ( (float)floor( u / px ) + .5f ) * px, b = ( (float)floor( v / px ) + .5f ) * px, a2 = ( (float)floor( u / px / 2 ) + .5f ) * px * 2, b2 = ( (float)floor( v / px / 2 ) + .5f ) * px * 2;
			Set( o, 0x5d6b41 );
			if( Flat( a2, b2, 10, 171 ) > .52f ) Set( o, 0x8f9563 );
			if( Flat( a, b, 12, 172 ) > .57f ) Set( o, 0x33412a );
			if( Flat( a, b, 15, 173 ) > .61f ) Set( o, 0x151a14 );
			if( Flat( a, b, 17, 174 ) > .655f ) Set( o, 0xc4bd8d );
		}
		return .9f;
	case SKP_DESERT:
		Set( o, 0xcdb384 );
		if( Flat( u * .7f, v * 1.2f, 9, 181 ) > .53f ) Set( o, 0xa98455 );
		if( Flat( u * .7f, v * 1.2f, 11, 182 ) > .58f ) Set( o, 0x7b5534 );
		{
			const float n = Flat( u, v, 14, 183 );
			if( n > .635f ) Set( o, 0xf0e2bd );
			if( n > .665f ) Set( o, 0x3d2a1c );
		}
		return .9f;
	case SKP_SNOW:
		Set( o, 0xf1f4f6 );
		if( Flat( u * .8f, v, 9, 191 ) > .53f ) Set( o, 0xc3ccd4 );
		if( Flat( u * .8f, v, 11, 192 ) > .59f ) Set( o, 0x84919d );
		if( Flat( u, v, 14, 193 ) > .63f ) Set( o, 0x2f3841 );
		Mix( o, 0xffffff, ( Flat( u, v, 90, 194 ) - .5f ) * .9f );
		return .9f;
	case SKP_OCEAN:
		Set( o, 0x1d4f86 );
		if( Flat( u * .55f, v * 1.5f, 9, 201 ) > .52f ) Set( o, 0x3f8fc4 );
		if( Flat( u * .55f, v * 1.5f, 11, 202 ) > .57f ) Set( o, 0x0c2444 );
		if( Flat( u * .55f, v * 1.5f, 14, 203 ) > .62f ) Set( o, 0x9fd8e8 );
		return .9f;

	// ---- metal ----
	case SKP_STEEL:
		{
			const float line = Flat( u * 3, v * 420, 1, 211 ) - .5f, wide = Flat( u * 1.2f, v * 60, 1, 212 ) - .5f, m = Mirror( s, .25f );
			static const unsigned int c[] = { 0x4d535b, 0x9aa2ab, 0xe9eef2 };
			Ramp( o, .18f + .62f * m + .55f * line + .25f * wide, c, 3 );
		}
		return .85f;
	case SKP_CARBON:
		{
			// two threads over, two under
			const float cell = .0080f, a = u / cell, b = v / cell;
			const int i = (int)floor( a ), j = (int)floor( b );
			const bool along = (( i + j ) % 4 + 4 ) % 4 < 2;
			const float across = along ? Frac( b ) : Frac( a );
			const float l = .20f + .8f * (float)sin( across * 3.1416f );
			Set( o, along ? 0x3a3d43 : 0x1d1f23 );
			Scale( o, .45f + .75f * l );
			const float m = Mirror( s, .4f );
			Glow( o, 0xbfd4ff, .30f * m * m );
		}
		return .7f;
	case SKP_DAMASCUS:
		{
			const float n = Flat( u * .8f, v * 1.4f, 7, 221 ) + .22f * Flat( u, v, 22, 222 ), w = .5f + .5f * (float)sin( n * 95 );
			static const unsigned int c[] = { 0x2c3036, 0x767e87, 0xdfe5ea };
			Ramp( o, .12f + .62f * Step( .25f, .75f, w ) + .30f * ( Mirror( s, .3f ) - .4f ), c, 3 );
		}
		return .9f;
	case SKP_TITAN:
		{
			static const unsigned int c[] = { 0xb9c0c6, 0xe0b04a, 0xc2582f, 0x8b2f86, 0x3a37b8, 0x2f8fe0, 0x66d7dd, 0xb9c0c6 };
			const float t = Frac( s.fx * 1.35f + ( Flat( u, v, 4, 231 ) - .5f ) * .32f + s.fz * .35f ), m = Mirror( s, .3f );
			Ramp( o, t, c, 8 );
			Scale( o, .62f + .55f * m );
			Glow( o, 0xffffff, .5f * m * m * m + .10f * ( Flat( u * 3, v * 380, 1, 232 ) - .4f ));
		}
		return .8f;

	// ---- glossy ----
	case SKP_RED:
	case SKP_BLACK:
	case SKP_CHROME:
		{
			static const unsigned int c[3][4] = {{ 0x3d0006, 0xa8020f, 0xf01a24, 0xff8a80 }, { 0x020203, 0x0c0d12, 0x23262f, 0x9fb2cc }, { 0x05070b, 0x3f4c5e, 0xcfdbe8, 0xffffff }};
			const int k = which == SKP_RED ? 0 : ( which == SKP_BLACK ? 1 : 2 );
			const float m = Mirror( s, k == 2 ? .8f : .3f );
			Ramp( o, k == 2 ? Clamp(( m - .12f ) * 1.45f, 0, 1 ) : m, c[k], 4 );
			if( k < 2 ) Glow( o, 0xffffff, 1.3f * Step( .74f, 1, m )); // the lamp in the varnish
			if( !k ) Glow( o, 0xffd0a0, .22f * Step( .62f, .9f, Flat( u, v, 230, 241 ))); // metal flakes
			if( k == 2 ) Mix( o, 0x9cc4f0, .20f * Step( 0, .8f, s.n[2] ));
		}
		return which == SKP_CHROME ? .55f : .4f;
	case SKP_HOLO:
		{
			static const unsigned int c[] = { 0xff8ad8, 0xffd68a, 0xb4ffa0, 0x7ff0ff, 0x9a9cff, 0xff8ad8 };
			const float m = Mirror( s, .6f );
			float e = Cells( u, v, .075f, 251, id );
			Ramp( o, Frac( u * 2.6f + v * 3.4f + id * .55f + .25f * m ), c, 6 );
			Mix( o, 0xdfe6f2, .25f );
			Scale( o, .62f + .5f * m );
			Glow( o, 0xffffff, .55f * m * m + .8f * ( 1 - Step( 0, .0022f, e )));
			Glow( o, 0xffffff, Sparkle( u, v, .07f, 252, .4f ));
		}
		return .5f;

	// ---- plated ----
	case SKP_GOLDPLATE:
	case SKP_SILVER:
	case SKP_ROSE:
		{
			static const unsigned int c[3][5] = {{ 0x4a2703, 0xa86a0c, 0xf0b92e, 0xffe37a, 0xfffbe0 }, { 0x23282f, 0x6d7782, 0xc9d1d9, 0xf6f9fb, 0xffffff }, { 0x4c1a18, 0xa9574a, 0xe79a86, 0xffcdbb, 0xfff4ee }};
			const int k = which - SKP_GOLDPLATE;
			const float m = Mirror( s, .7f );
			// a fine engraving: curls between two rows of lines
			const float row = .105f, y = Frac( v / row + .3f ) - .5f, a = u / row * 1.55f, side = (int)floor( a ) & 1 ? -1.0f : 1.0f;
			const float cx = Frac( a ) - .5f, cy = y * 1.55f * side - .06f, r = (float)sqrt( cx * cx + cy * cy ), t = (float)atan2( cy, cx );
			float cut = 1;
			if( r < .46f ) cut = (float)fabs( Frac( r * 4.6f - t / 6.2831853f ) - .5f ) / 4.6f;
			cut = std::min( cut, std::min( (float)fabs( fabs( y ) - .43f ), (float)fabs( fabs( y ) - .465f )) * .9f );
			const float in = 1 - Step( .006f, .020f, cut );
			Ramp( o, Clamp(( m - .10f ) * 1.32f, 0, 1 ) + ( k == 1 ? .08f : 0 ), c[k], 5 );
			Mix( o, c[k][1], .50f * in );
			Glow( o, c[k][3], .30f * ( 1 - Step( .020f, .038f, cut )) * ( 1 - in ));
			Glow( o, 0xffffff, .9f * Sparkle( u, v, .16f, 261, .35f ));
		}
		return .55f;

	// ---- purple ----
	case SKP_DREAM:
		{
			static const unsigned int c[] = { 0x3c1c9c, 0x7a3fe0, 0xc07af5, 0xf7a8ec, 0xffdcf4 };
			const float a = Flat( u * .8f, v * 1.6f, 4, 271 ), b = Flat( u, v * 1.5f, 9, 272 );
			Ramp( o, 1.5f * a + .75f * b - .82f + s.fz * .7f, c, 5 );
			for( int pass = 0; pass < 2; pass++ ) // soft round lights
			{
				const float size = pass ? .055f : .095f;
				const int cx = (int)floor( u / size ), cy = (int)floor( v / size );
				for( int j = cy - 1; j <= cy + 1; j++ )
					for( int i = cx - 1; i <= cx + 1; i++ )
					{
						const float r = size * ( .16f + .30f * Hash( i, j, 0, 273 + pass ));
						const float d = (float)hypot( u - ( i + Hash( i, j, 1, 273 + pass )) * size, v - ( j + Hash( i, j, 2, 273 + pass )) * size ) / r;
						if( d < 1 ) Glow( o, pass ? 0xffffff : 0xffc4f6, ( .16f + .20f * Step( .72f, .95f, d )) * ( 1 - Step( .95f, 1, d )));
					}
			}
			Glow( o, 0xffffff, 1.3f * Sparkle( u, v, .062f, 275, .5f ));
		}
		return .55f;
	case SKP_GALAXY:
		{
			static const unsigned int c[] = { 0x090417, 0x2a0f5c, 0x7a23b8, 0xe557c8, 0xffd3e6 };
			const float w = Flat( u, v, 6, 281 ) - .5f, a = Flat( u + w * .10f, v * 1.4f - w * .12f, 6, 282 ), b = Flat( u - w * .08f, v, 15, 283 );
			const float t = a * 1.35f + b * .35f - .42f;
			Ramp( o, t, c, 5 );
			Glow( o, 0x3f7dff, .75f * Step( .50f, .72f, Flat( u, v * 1.2f, 7, 284 )));
			const float d = Flat( u, v, 260, 285 );
			if( d > .79f ) Glow( o, 0xffffff, ( d - .79f ) * 9 );
			Glow( o, 0xffffff, 1.3f * Sparkle( u, v, .052f, 286, .45f ));
		}
		return .55f;

	// ---- stones ----
	case SKP_DIAMOND:
		{
			static const unsigned int c[] = { 0x1d3f66, 0x5fa3d0, 0xe9faff, 0x8fcdf2, 0xffffff, 0xb9a4f5, 0xf2fdff };
			Stone( s, .060f, c, 7, 0xffffff, o );
		}
		return .4f;
	case SKP_RUBY:
		{
			static const unsigned int c[] = { 0x3c0010, 0x9c0426, 0xe31546, 0xff5c7c };
			Stone( s, .056f, c, 4, 0xff9db0, o );
		}
		return .4f;
	case SKP_SAPPHIRE:
		{
			static const unsigned int c[] = { 0x020c3e, 0x0b34a8, 0x1f6cf0, 0x6cc0ff };
			Stone( s, .056f, c, 4, 0xa6d4ff, o );
		}
		return .4f;
	case SKP_EMERALD:
		{
			static const unsigned int c[] = { 0x00291a, 0x04754a, 0x12bd78, 0x7ff5b8 };
			Stone( s, .056f, c, 4, 0xb4ffd8, o );
		}
		return .4f;
	case SKP_AMETHYST:
		{
			static const unsigned int c[] = { 0x1f0640, 0x5b1fa6, 0x9b4ff0, 0xdca6ff };
			Stone( s, .056f, c, 4, 0xe9c9ff, o );
		}
		return .4f;

	// ---- zombie ----
	case SKP_ROTTEN:
		{
			static const unsigned int c[] = { 0x39452c, 0x66754a, 0x93a06a, 0xb6b98a };
			Ramp( o, Flat( u, v, 10, 291 ) * 1.5f - .35f + ( Flat( u, v, 60, 292 ) - .5f ) * .5f, c, 4 );
			const float vein = (float)fabs( Flat( u, v, 9, 293 ) - .5f );
			Mix( o, 0x4a2450, .75f * ( 1 - Step( .004f, .020f, vein )));
			// open wounds
			const float w = Flat( u * 1.05f, v * .9f, 8, 294 ) + .10f * ( Flat( u, v, 45, 295 ) - .5f );
			if( w > .575f )
			{
				static const unsigned int f[] = { 0x2b0506, 0x7d0d10, 0xb82620, 0x6e0b0d };
				Ramp( o, ( w - .575f ) * 8, f, 4 );
				const float fib = Frac(( u * .5f + v ) * 95 + Flat( u, v, 20, 296 ) * 5 );
				if( w > .605f && fib < .22f ) Mix( o, 0xe07a66, .7f );
			}
			else if( w > .555f ) Mix( o, 0xd9cf9a, .65f );
			// a seam
			const float line = v - .085f - .018f * (float)sin( u * 17 ), at = Frac( u * 34 ) - .5f;
			if( fabs( line ) < .0022f || ( fabs( at ) < .10f && fabs( line ) < .0125f )) Set( o, 0x14100d );
		}
		return .95f;
	case SKP_SLIME:
		{
			static const unsigned int c[] = { 0x1d2420, 0x303b34, 0x46534a };
			Ramp( o, Flat( u, v, 14, 301 ) * 1.4f - .2f, c, 3 );
			const float d = Drips( u, v, .115f, .030f, 302 );
			Glow( o, 0x58ff1c, .55f * Step( -.75f, 0, d ));
			if( d > 0 )
			{
				static const unsigned int g[] = { 0x1f7a00, 0x4fd40c, 0xa6ff2e, 0xe7ff9a };
				Ramp( o, .25f + d * 1.6f, g, 4 );
				if( d < .045f ) Set( o, 0x123f02 );
				const float b = Cells( u, v, .020f, 303, id );
				if( id > .72f && b > .0058f ) Mix( o, 0xf4ffc4, .65f ); // bubbles
			}
		}
		return .7f;
	case SKP_BLOOD:
		{
			static const unsigned int c[] = { 0x8d8570, 0xbdb498, 0xd9d2b8 };
			Ramp( o, Flat( u, v, 12, 311 ) * 1.6f - .3f, c, 3 );
			if( fabs( Flat( u, v, 18, 312 ) - .5f ) < .006f ) Mix( o, 0x4a4232, .6f ); // cracks
			float d = Drips( u, v, .150f, .024f, 313 ) + .02f;
			// splashes
			for( int pass = 0; pass < 2; pass++ )
			{
				const float size = pass ? .035f : .115f;
				const int cx = (int)floor( u / size ), cy = (int)floor( v / size );
				for( int j = cy - 1; j <= cy + 1; j++ )
					for( int i = cx - 1; i <= cx + 1; i++ )
					{
						if( Hash( i, j, 9, 314 + pass ) > ( pass ? .5f : .7f )) continue;
						const float dx = u - ( i + Hash( i, j, 0, 314 + pass )) * size, dy = v - ( j + Hash( i, j, 1, 314 + pass )) * size, t = (float)atan2( dy, dx ) * 2.86f + 20;
						const float a = Hash( (int)floor( t ), i, j, 316 ), b = Hash( (int)floor( t ) + 1, i, j, 316 ), k = Frac( t ), jag = a + ( b - a ) * k * k * ( 3 - 2 * k );
						const float R = size * ( .16f + .16f * Hash( i, j, 2, 314 + pass )) * ( pass ? 1 : .55f + .95f * jag );
						d = std::max( d, ( R - (float)sqrt( dx * dx + dy * dy )) / .024f );
					}
			}
			if( d > 0 )
			{
				static const unsigned int g[] = { 0x4a0206, 0x8f060c, 0xc0101a };
				Ramp( o, d * 2.2f, g, 3 );
				if( d > .22f && d < .34f && Flat( u, v, 40, 317 ) > .5f ) Glow( o, 0xffffff, .45f ); // wet
			}
		}
		return .85f;
	default: // SKP_INFECTED
		{
			static const unsigned int g[] = { 0x1b5e00, 0x64e81a, 0xeaffb0 };
			const float w = Flat( u, v, 20, 321 ) * .012f, e = Cells( u + w, v - w, .046f, 322, id );
			Set( o, 0x15171a );
			Scale( o, .8f + 1.1f * id + .8f * ( Flat( u, v, 60, 323 ) - .5f ));
			const float glow = Flat( u, v, 5, 324 );
			Glow( o, 0x4dff10, .60f * ( 1 - Step( .001f, .016f, e )) * Step( .38f, .58f, glow ));
			if( e < .0028f )
			{
				float hot[3];
				Ramp( hot, ( 1 - e / .0028f ) * Step( .30f, .55f, glow ), g, 3 );
				o[0] = hot[0]; o[1] = hot[1]; o[2] = hot[2];
			}
			// the warning sign
			const float size = .175f;
			const int i = (int)floor( u / size + .15f ), j = (int)floor( v / size + .25f );
			const float x = -( Frac( u / size + .15f ) - .5f ) * 4.6f, y = ( Frac( v / size + .25f ) - .5f ) * 4.6f, R = (float)sqrt( x * x + y * y );
			if( (( i + j ) & 1 ) == 0 && R < 1.15f )
			{
				bool on = false;
				for( int k = 0; k < 3; k++ )
				{
					const float a = 1.5708f + k * 2.0944f, ca = (float)cos( a ), sa = (float)sin( a );
					const float d = (float)hypot( x - ca * .52f, y - sa * .52f ), inner = (float)hypot( x - ca * .66f, y - sa * .66f );
					if( d < .50f && inner > .36f ) on = true;
				}
				for( int k = 0; k < 3; k++ )
				{
					const float a = 1.5708f + k * 2.0944f, along = x * (float)cos( a ) + y * (float)sin( a ), off = (float)fabs( y * (float)cos( a ) - x * (float)sin( a ));
					if( along > 0 && along < .20f && off < .045f ) on = false;
				}
				if( R > .33f && R < .42f ) on = true;
				if( R < .11f ) on = false;
				if( on ) Set( o, 0x9dff3c );
				else Mix( o, 0x0c0d0f, .5f * ( 1 - Step( .95f, 1.15f, R )));
			}
		}
		return .75f;
	}
}

float CSkinGun::Pattern( int texel, float o[3] ) const
{
	const float k = 1 / ( len * Clamp( design.scale, .2f, 5 ));
	const float *g = &pos[texel * 3];
	const float p[3] = { ( g[0] - mins[0] ) * k, ( g[1] - mins[1] ) * k, ( g[2] - mins[2] ) * k };
	const float x = p[0], z = p[2], fx = ( g[0] - mins[0] ) / len, fz = ( g[2] - mins[2] ) / len; // f: over the whole gun
	float id;
	if( design.pattern > SKP_SOLID )
	{
		// from above and from the ends the pattern is laid on from there, so it is not drawn out
		const signed char *n = &nrm[texel * 3];
		spot_t s;
		for( int i = 0; i < 3; i++ )
		{
			s.p[i] = p[i];
			s.n[i] = n[i] / 127.0f;
		}
		const float ax = (float)fabs( s.n[0] ), ay = (float)fabs( s.n[1] ), az = (float)fabs( s.n[2] );
		s.u = ax > ay && ax > az ? p[1] : x;
		s.v = az > ay && az >= ax ? p[1] : z;
		s.fx = fx;
		s.fz = fz;
		return NewPattern( design.pattern, s, o );
	}
	switch( design.pattern )
	{
	case SKP_CAMO:
		Set( o, 0x3c4a2c );
		if( Noise( p, 9, 1 ) > .54f ) Set( o, 0x75794a );
		if( Noise( p, 11, 11 ) > .58f ) Set( o, 0xa89a6c );
		if( Noise( p, 13, 21 ) > .60f ) Set( o, 0x23281e );
		break;
	case SKP_TIGER:
		{
			static const unsigned int c[] = { 0xffb03a, 0xee6a10 };
			const float w = sin(( x + z * .45f ) * 62 + Noise( p, 10, 31 ) * 9 + sin( z * 40 ) * .9f );
			Ramp( o, fz * 2.6f, c, 2 );
			Mix( o, 0x17110d, ( w - .15f ) * 6 );
		}
		break;
	case SKP_LAVA:
		{
			static const unsigned int c[] = { 0xc41e08, 0xff6a10, 0xffe070 };
			const float e = Cells( x, z, .034f, 41, id ), h = Clamp(( .008f - e ) / .007f, 0, 1 );
			float hot[3];
			Set( o, 0x2a2322 );
			Ramp( hot, h, c, 3 );
			for( int i = 0; i < 3; i++ ) o[i] = o[i] * ( 1 + .7f * id ) * ( 1 - h ) + hot[i] * h;
		}
		break;
	case SKP_SUNSET:
		{
			static const unsigned int c[] = { 0xffb347, 0xff5e62, 0xb5338a, 0x3b2a78 };
			const float s = x * 11 + z * 5;
			Ramp( o, fx * 1.02f, c, 4 );
			if( s - floor( s ) > .93f ) Set( o, 0xffe9c9 );
		}
		break;
	case SKP_GOLD:
		{
			static const unsigned int c[] = { 0xb67e1c, 0xf0c552, 0xffe9a0 };
			const float w = fabs( sin( Noise( p, 12, 51 ) * 38 ));
			Ramp( o, .5f + .5f * sin( x * 22 + z * 30 ), c, 3 );
			for( int i = 0; i < 3; i++ ) o[i] *= 1 - .6f * Clamp(( w - .9f ) * 12, 0, 1 );
		}
		break;
	case SKP_SAKURA:
		{
			static const unsigned int c[] = { 0xf7cfdc, 0xf4a5c0 };
			const float s = .05f;
			const int cx = (int)floor( x / s ), cz = (int)floor( z / s );
			Ramp( o, fz * 2.4f, c, 2 );
			for( int j = cz - 1; j <= cz + 1; j++ )
				for( int i = cx - 1; i <= cx + 1; i++ )
				{
					const float dx = x - ( i + Hash( i, j, 0, 61 )) * s, dz = z - ( j + Hash( i, j, 1, 61 )) * s;
					const float R = .013f + .012f * Hash( i, j, 2, 61 ), d = sqrt( dx * dx + dz * dz );
					if( d > R * 1.1f ) continue;
					const float e = R * ( .55f + .45f * fabs( cos(( atan2( dz, dx ) + Hash( i, j, 3, 61 ) * 6 ) * 2.5f )));
					if( d < e * 1.1f ) Set( o, 0xe2588a );
					if( d < e * .9f ) Set( o, 0xfff4f8 );
					if( d < R * .24f ) Set( o, 0xf2b632 );
				}
		}
		break;
	case SKP_HEX:
		{
			const float u = x * 52 + 200, v = z * 52 + 173.20508f, rx = 1, ry = 1.7320508f;
			const float ax = fmod( u, rx ) - .5f, ay = fmod( v, ry ) - ry / 2, bx = fmod( u - .5f, rx ) - .5f, by = fmod( v - ry / 2, ry ) - ry / 2;
			const bool a = ax * ax + ay * ay < bx * bx + by * by;
			const float gx = a ? ax : bx, gy = a ? ay : by;
			const float e = .5f - std::max( fabs( gx ), std::max( fabs( gx * .5f + gy * .8660254f ), fabs( gy * .8660254f - gx * .5f )));
			const float r = Hash( (int)floor(( u - gx ) * 2 + .5f ), (int)floor(( v - gy ) * 2 + .5f ), 0, 71 );
			if( r > .82f ) Set( o, 0x1f9fb8 );
			else
			{
				Set( o, 0x1b2838 );
				for( int i = 0; i < 3; i++ ) o[i] *= 1 + .5f * r;
			}
			Mix( o, 0x35e0ff, ( .075f - e ) / .04f );
		}
		break;
	case SKP_ICE:
		{
			static const unsigned int c[] = { 0x7cc4ea, 0xd8f2ff, 0x4a90c8 };
			const float e = Cells( x, z, .032f, 81, id );
			Ramp( o, id * .7f + fz, c, 3 );
			Mix( o, 0xffffff, ( .0035f - e ) / .003f );
		}
		break;
	default:
		for( int i = 0; i < 3; i++ ) o[i] = (float)( design.solid >> ( i * 8 ) & 255 );
		break;
	}
	return 1;
}
