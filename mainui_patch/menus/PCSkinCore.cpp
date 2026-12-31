/*
PCSkinCore.cpp -- [cs16-gunskin] the working part of the gun skin designer, see PCSkinCore.h

How it works: every texel (pixel of a texture) gets its place on the gun in the first picture of
the idle animation. A pattern is a function of that place, a sticker is laid on from the side, a
stroke colours all texels near the finger. The light and dark of the usual picture is kept, so
screws and edges stay visible. Most guns use the same texels for the left and the right side:
what is put on one side is then seen on the other side too, mirrored.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include <algorithm>
#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "PCSkinCore.h"

const char *g_skPatternNames[SKP_COUNT] = { "Usual look", "Camouflage", "Tiger", "Lava", "Sunset", "Pure gold", "Cherry blossom", "Hexagon", "Cracked ice", "One color" };

static inline float Clamp( float v, float a, float b ) { return v < a ? a : ( v > b ? b : v ); }
static inline float Dot3( const float *a, const float *b ) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

// ---------------------------------------------------------------------------
// the .mdl file, only what is needed; every offset is checked
// ---------------------------------------------------------------------------
struct mdl_t
{
	const skByte *d;
	int size;
	bool Has( int ofs, int n ) const { return ofs >= 0 && n >= 0 && ofs <= size && n <= size - ofs; }
	int I( int ofs ) const { int v = 0; if( Has( ofs, 4 )) memcpy( &v, d + ofs, 4 ); return v; }
	float F( int ofs ) const { float v = 0; if( Has( ofs, 4 )) memcpy( &v, d + ofs, 4 ); return v == v && fabs( v ) < 1e6f ? v : 0; }
	int S( int ofs ) const { short v = 0; if( Has( ofs, 2 )) memcpy( &v, d + ofs, 2 ); return v; }
	std::string Str( int ofs, int n ) const
	{
		std::string s;
		for( int i = 0; i < n && Has( ofs + i, 1 ) && d[ofs + i]; i++ ) s += (char)d[ofs + i];
		return s;
	}
};

enum { H_BONES = 140, H_SEQ = 164, H_TEX = 180, H_SKIN = 192, H_BODY = 204 }; // of studiohdr_t
#define BONE_SIZE 112
#define SEQ_SIZE  176
#define TEX_SIZE  80
#define PART_SIZE 76
#define SUB_SIZE  112

static bool Has( const std::string &s, const char *what ) { return s.find( what ) != std::string::npos; }

// texture or body part of the hands, by its name
static bool IsHand( const std::string &name )
{
	std::string s;
	for( size_t i = 0; i < name.size(); i++ ) s += (char)tolower( (skByte)name[i] );
	if( Has( s, "hand" ) && !Has( s, "handl" ) && !Has( s, "handg" ) && !Has( s, "hand_g" )) return true;
	if( Has( s, "arm" ) && !Has( s, "firearm" ) && !Has( s, "armor" ) && !Has( s, "charm" )) return true;
	static const char *words[] = { "glove", "finger", "thumb", "sleeve", "palm", "wrist", "elbow", "view_skin", "femaleshort" };
	for( size_t i = 0; i < sizeof( words ) / sizeof( words[0] ); i++ )
		if( Has( s, words[i] )) return true;
	if( s[0] == '#' ) s.erase( 0, 1 );
	return !s.compare( 0, 3, "m_s" ) || !s.compare( 0, 3, "f_s" );
}

static void BoneMatrix( const float *pos, const float *rot, float m[12] ) // rot = turns around x y z
{
	const float sr = sin( rot[0] ), cr = cos( rot[0] ), sp = sin( rot[1] ), cp = cos( rot[1] ), sy = sin( rot[2] ), cy = cos( rot[2] );
	m[0] = cp * cy; m[1] = sr * sp * cy - cr * sy; m[2] = cr * sp * cy + sr * sy; m[3] = pos[0];
	m[4] = cp * sy; m[5] = sr * sp * sy + cr * cy; m[6] = cr * sp * sy - sr * cy; m[7] = pos[1];
	m[8] = -sp; m[9] = sr * cp; m[10] = cr * cp; m[11] = pos[2];
}

void CSkinGun::Clear( void )
{
	szError = "";
	design.Reset();
	pics.clear();
	tex.clear();
	tris.clear();
	std::vector<float>().swap( pos );
	std::vector<unsigned int>().swap( paint );
	side.clear(); cover.clear(); island.clear(); base.clear(); det.clear(); hole.clear(); under.clear(); stamp.clear();
	runBox.clear(); undo.clear(); redo.clear(); saved.clear(); mask.clear();
	count = 0;
	now = 1;
	seed = 1;
	len = 1;
	for( int i = 0; i < 3; i++ ) mins[i] = maxs[i] = center[i] = 0;
	for( int i = 0; i < 9; i++ ) tint[i] = turn[i] = i % 4 ? 0.0f : 1.0f;
	move[0] = move[1] = move[2] = 0;
}

bool CSkinGun::Load( const skByte *data, int size, findPic_t find, int kind, bool onlyLook, int most )
{
	Clear();
	const mdl_t m = { data, size };
	szError = "This model cannot be shown";
	if( !data || size < 244 || memcmp( data, "IDST", 4 ) || m.I( 4 ) != 10 ) return false;

	const int nb = m.I( H_BONES ), bo = m.I( H_BONES + 4 ), nt = m.I( H_TEX ), to = m.I( H_TEX + 4 );
	const int ns = m.I( H_SEQ ), so = m.I( H_SEQ + 4 ), np = m.I( H_BODY ), po = m.I( H_BODY + 4 );
	const int nref = m.I( H_SKIN ), sk = m.I( H_SKIN + 8 );
	if( nb < 1 || nb > 128 || !m.Has( bo, nb * BONE_SIZE ) || nt < 0 || nt > 256 || !m.Has( to, nt * TEX_SIZE )) return false;
	if( np < 1 || np > 64 || !m.Has( po, np * PART_SIZE ) || nref < 0 || nref > 1024 || !m.Has( sk, nref * 2 )) return false;
	if( !nt ) { szError = "The pictures of this model are in a second file, it cannot be changed"; return false; }

	// ---- bones, first picture of the first animation ----
	std::vector<float> world( nb * 12 );
	const int anim = ns > 0 && m.Has( so, SEQ_SIZE ) && !m.I( so + 156 ) ? m.I( so + 124 ) : 0;
	for( int b = 0; b < nb; b++ )
	{
		const int o = bo + b * BONE_SIZE, parent = m.I( o + 32 );
		float v[6];
		for( int j = 0; j < 6; j++ )
		{
			v[j] = m.F( o + 64 + j * 4 );
			const int ao = anim + b * 12, ofs = anim > 0 && m.Has( ao, 12 ) ? m.S( ao + j * 2 ) & 0xFFFF : 0;
			if( ofs && m.Has( ao + ofs, 4 ) && data[ao + ofs + 1] ) v[j] += m.S( ao + ofs + 2 ) * m.F( o + 88 + j * 4 );
		}
		float l[12], *w = &world[b * 12];
		BoneMatrix( v, v + 3, l );
		if( parent < 0 || parent >= b ) { memcpy( w, l, sizeof( l )); continue; }
		const float *p = &world[parent * 12];
		for( int r = 0; r < 3; r++ )
			for( int c = 0; c < 4; c++ )
				w[r * 4 + c] = p[r * 4] * l[c] + p[r * 4 + 1] * l[4 + c] + p[r * 4 + 2] * l[8 + c] + ( c == 3 ? p[r * 4 + 3] : 0 );
	}

	// ---- which textures ----
	std::vector<int> use( nt, -1 ); // -> tex
	std::vector<skPic_t> outside( nt );
	std::vector<bool> hand( nt );
	for( int i = 0; i < nt; i++ ) hand[i] = IsHand( m.Str( to + i * TEX_SIZE, 55 ));

	std::vector<tri_t> got;
	std::vector<bool> draw;
	for( int pass = 0; pass < 2 && got.empty(); pass++ ) // second time: nothing but "hands", then take them
		for( int p = 0; p < np; p++ )
		{
			const int part = po + p * PART_SIZE, subs = m.I( part + 64 ), subOfs = m.I( part + 72 );
			if( subs < 1 || subs > 256 || !m.Has( subOfs, subs * SUB_SIZE ) || ( !pass && IsHand( m.Str( part, 64 )))) continue;
			for( int s = 0; s < subs; s++ )
			{
				const int o = subOfs + s * SUB_SIZE;
				const int nm = m.I( o + 72 ), mo = m.I( o + 76 ), nv = m.I( o + 80 ), vi = m.I( o + 84 ), vo = m.I( o + 88 );
				const int nn = m.I( o + 92 ), ni = m.I( o + 96 ), no = m.I( o + 100 );
				if( nm < 1 || nm > 1024 || nv < 1 || nv > 65535 || nn < 1 || nn > 65535 ) continue;
				if( !m.Has( mo, nm * 20 ) || !m.Has( vi, nv ) || !m.Has( vo, nv * 12 ) || !m.Has( ni, nn ) || !m.Has( no, nn * 12 )) continue;
				std::vector<float> P( nv * 3 ), N( nn * 3 );
				for( int k = 0; k < nv + nn; k++ )
				{
					const bool isN = k >= nv;
					const int i = isN ? k - nv : k, bone = data[( isN ? ni : vi ) + i];
					if( bone >= nb ) continue;
					const float *w = &world[bone * 12];
					const int src = ( isN ? no : vo ) + i * 12;
					const float v[3] = { m.F( src ), m.F( src + 4 ), m.F( src + 8 ) };
					float *t = isN ? &N[i * 3] : &P[i * 3];
					for( int r = 0; r < 3; r++ ) t[r] = Dot3( w + r * 4, v ) + ( isN ? 0 : w[r * 4 + 3] );
					if( kind == GUN ) t[1] = -t[1]; // the game shows these mirrored
				}
				for( int k = 0; k < nm; k++ )
				{
					const int ref = m.I( mo + k * 20 + 8 );
					if( ref < 0 || ref >= nref ) continue;
					const int t = m.S( sk + ref * 2 );
					if( t < 0 || t >= nt || ( !pass && hand[t] )) continue;
					const int flags = m.I( to + t * TEX_SIZE + 64 );
					if( flags & ( 2 | 32 )) continue; // chrome, shine
					if( use[t] < 0 )
					{
						use[t] = (int)tex.size();
						skTex_t x;
						x.name = m.Str( to + t * TEX_SIZE, 55 );
						x.number = t;
						x.srcW = m.I( to + t * TEX_SIZE + 68 );
						x.srcH = m.I( to + t * TEX_SIZE + 72 );
						x.masked = ( flags & 64 ) != 0;
						x.w = x.h = x.first = 0;
						if( x.srcW < 1 || x.srcH < 1 || x.srcW > 4096 || x.srcH > 4096 ) { tex.clear(); return false; }
						if( x.name[0] == '#' || x.srcW * x.srcH <= 64 )
						{
							if( !find || !find( x.name.c_str(), outside[t] )) outside[t].w = 0;
							else
							{
								// the size may be in the name: "#512512name"
								bool coded = x.name.size() > 7;
								for( int i = 1; i <= 6 && coded; i++ ) coded = isdigit( (skByte)x.name[i] ) != 0;
								x.srcW = coded ? atoi( x.name.substr( 1, 3 ).c_str( )) : outside[t].w;
								x.srcH = coded ? atoi( x.name.substr( 4, 3 ).c_str( )) : outside[t].h;
								if( x.srcW < 1 || x.srcH < 1 ) { tex.clear(); return false; }
							}
						}
						else if( !m.Has( m.I( to + t * TEX_SIZE + 76 ), x.srcW * x.srcH + 768 )) { tex.clear(); return false; }
						tex.push_back( x );
					}
					// strips and fans
					for( int c = m.I( mo + k * 20 + 4 ); m.Has( c, 2 ); )
					{
						int n = m.S( c );
						c += 2;
						if( !n ) break;
						const bool fan = n < 0;
						if( fan ) n = -n;
						if( !m.Has( c, n * 8 )) break;
						for( int i = 2; i < n; i++ )
						{
							const int q[3] = { fan ? 0 : i - 2 + ( i & 1 ), fan ? i - 1 : i - 1 - ( i & 1 ), i };
							tri_t tr;
							bool ok = true;
							tr.tex = use[t];
							for( int j = 0; j < 3 && ok; j++ )
							{
								const int a = c + q[j] * 8, v = m.S( a ), nr = m.S( a + 2 );
								ok = v >= 0 && v < nv && nr >= 0 && nr < nn;
								if( !ok ) break;
								memcpy( tr.p[j], &P[v * 3], 12 );
								memcpy( tr.n[j], &N[nr * 3], 12 );
								tr.uv[j][0] = (float)m.S( a + 4 );
								tr.uv[j][1] = (float)m.S( a + 6 );
							}
							if( !ok || got.size() >= 60000 ) continue;
							got.push_back( tr );
							draw.push_back( s == 0 );
						}
						c += n * 8;
					}
				}
			}
		}
	if( got.empty( )) { tex.clear(); return false; }

	// ---- size here: small pictures get more texels, stickers and strokes look finer ----
	size_t total = 0;
	bool big = false;
	for( size_t i = 0; i < tex.size(); i++ )
	{
		total += (size_t)tex[i].srcW * tex[i].srcH;
		if( tex[i].srcW > 512 || tex[i].srcH > 512 ) big = true;
	}
	int mul = 1, div = 1;
	while( !big && !onlyLook && mul < 4 && total * mul * mul * 4 <= (size_t)most ) mul *= 2;
	while( total / ( div * div ) > (size_t)most ) div *= 2;
	for( size_t i = 0; i < tex.size(); i++ )
	{
		skTex_t &x = tex[i];
		x.w = std::max( 1, x.srcW * mul / div );
		x.h = std::max( 1, x.srcH * mul / div );
		x.first = count;
		count += x.w * x.h;
	}

	base.assign( count * 3, 128 );
	hole.assign( count, 0 );
	for( size_t i = 0; i < tex.size(); i++ )
	{
		const skTex_t &x = tex[i];
		const skPic_t &o = outside[x.number];
		const int head = to + x.number * TEX_SIZE;
		const bool in = !( x.name[0] == '#' || m.I( head + 68 ) * m.I( head + 72 ) <= 64 );
		if( !in && !o.w ) continue; // its picture was not found: grey
		const int W = in ? x.srcW : o.w, H = in ? x.srcH : o.h;
		const skByte *px = in ? data + m.I( head + 76 ) : NULL, *pal = px ? px + W * H : NULL;
		for( int y = 0; y < x.h; y++ )
			for( int c = 0; c < x.w; c++ )
			{
				const float fx = Clamp(( c + .5f ) * W / x.w - .5f, 0, W - 1.0f ), fy = Clamp(( y + .5f ) * H / x.h - .5f, 0, H - 1.0f );
				const int x0 = (int)fx, y0 = (int)fy, x1 = std::min( x0 + 1, W - 1 ), y1 = std::min( y0 + 1, H - 1 );
				const float a = fx - x0, b = fy - y0, k[4] = { ( 1 - a ) * ( 1 - b ), a * ( 1 - b ), ( 1 - a ) * b, a * b };
				const int s[4] = { y0 * W + x0, y0 * W + x1, y1 * W + x0, y1 * W + x1 };
				const int t = x.first + y * x.w + c;
				for( int j = 0; j < 3; j++ )
				{
					float v = 0;
					for( int q = 0; q < 4; q++ ) v += k[q] * ( px ? pal[px[s[q]] * 3 + j] : o.rgba[s[q] * 4 + j] );
					base[t * 3 + j] = (skByte)( v + .5f );
				}
				if( x.masked )
				{
					const int n = (int)( fy + .5f ) * W + (int)( fx + .5f );
					hole[t] = px ? px[n] == 255 : o.rgba[n * 4 + 3] < 128;
				}
			}
	}

	// ---- parts put away from the gun (a second magazine under the floor...) are not drawn ----
	std::vector<bool> away( got.size(), false );
	if( kind != OUTER ) FindAway( got, draw, away );

	// ---- a knife is held in any direction ----
	if( kind == KNIFE )
	{
		std::vector<float> hands; // places of the fingers
		for( int b = 0; b < nb; b++ )
		{
			std::string s = m.Str( bo + b * BONE_SIZE, 32 );
			for( size_t i = 0; i < s.size(); i++ ) s[i] = (char)tolower( (skByte)s[i] );
			if( Has( s, "hand" ) || Has( s, "finger" ) || Has( s, "thumb" ))
				for( int q = 0; q < 3; q++ ) hands.push_back( world[b * 12 + q * 4 + 3] );
		}
		std::vector<tri_t> held;
		for( size_t i = 0; i < got.size(); i++ ) if( draw[i] && !away[i] ) held.push_back( got[i] );
		LayFlat( held, hands );
		for( size_t i = 0; i < got.size(); i++ )
			for( int j = 0; j < 3; j++ )
			{
				const float p[3] = { got[i].p[j][0], got[i].p[j][1], got[i].p[j][2] }, n[3] = { got[i].n[j][0], got[i].n[j][1], got[i].n[j][2] };
				for( int q = 0; q < 3; q++ )
				{
					got[i].p[j][q] = Dot3( turn + q * 3, p ) + move[q];
					got[i].n[j][q] = Dot3( turn + q * 3, n );
				}
			}
	}

	bool any = false;
	for( size_t i = 0; i < got.size(); i++ )
	{
		tri_t &t = got[i];
		const skTex_t &x = tex[t.tex];
		for( int j = 0; j < 3; j++ )
		{
			t.uv[j][0] *= (float)x.w / x.srcW;
			t.uv[j][1] *= (float)x.h / x.srcH;
		}
		if( !draw[i] || away[i] ) { t.tex = -1 - t.tex; continue; } // only its texels
		for( int j = 0; j < 3; j++ )
			for( int q = 0; q < 3; q++ )
			{
				if( !any || t.p[j][q] < mins[q] ) mins[q] = t.p[j][q];
				if( !any || t.p[j][q] > maxs[q] ) maxs[q] = t.p[j][q];
				if( q == 2 ) any = true;
			}
	}
	if( !any ) { tex.clear(); return false; }
	for( int q = 0; q < 3; q++ ) center[q] = ( mins[q] + maxs[q] ) / 2;
	len = std::max( std::max( maxs[0] - mins[0], ( maxs[2] - mins[2] ) * .8f ), .5f );
	tris.swap( got );
	if( kind == OUTER ) { szError = ""; return true; }
	if( !onlyLook ) Bake();
	else
	{
		cover.assign( count, 0 );
		under.assign( count * 3, 0 );
		stamp.assign( count, 0 );
	}
	Changed();
	szError = "";
	return true;
}

static int Root( std::vector<int> &up, int i )
{
	while( up[i] != i ) i = up[i] = up[up[i]];
	return i;
}

// faces that share a point are one part; parts close to each other are one group. The first
// group is the one with the largest part. Faces that are not drawn get -1.
int CSkinGun::Groups( const std::vector<tri_t> &got, const std::vector<bool> &draw, std::vector<int> &group, std::vector<float> &areas )
{
	struct point_t { float p[3]; int tri; bool operator<( const point_t &o ) const { return p[0] != o.p[0] ? p[0] < o.p[0] : ( p[1] != o.p[1] ? p[1] < o.p[1] : p[2] < o.p[2] ); } };
	struct part_t { float box[6], area; int group; };
	std::vector<point_t> pts;
	std::vector<int> up( got.size( ));
	for( size_t i = 0; i < got.size(); i++ )
	{
		up[i] = (int)i;
		for( int j = 0; j < 3 && draw[i]; j++ )
		{
			const point_t q = {{ got[i].p[j][0], got[i].p[j][1], got[i].p[j][2] }, (int)i };
			pts.push_back( q );
		}
	}
	std::sort( pts.begin(), pts.end( ));
	for( size_t i = 1; i < pts.size(); i++ )
		if( !memcmp( pts[i].p, pts[i - 1].p, sizeof( pts[i].p ))) up[Root( up, pts[i].tri )] = Root( up, pts[i - 1].tri );

	std::vector<part_t> parts;
	std::vector<int> part( got.size(), -1 );
	for( size_t i = 0; i < got.size(); i++ )
	{
		if( !draw[i] ) continue;
		int &n = part[Root( up, (int)i )];
		if( n < 0 )
		{
			const part_t e = {{ 1e9f, 1e9f, 1e9f, -1e9f, -1e9f, -1e9f }, 0, -1 };
			n = (int)parts.size();
			parts.push_back( e );
		}
		part_t &e = parts[n];
		const tri_t &t = got[i];
		float a[3], b[3];
		for( int q = 0; q < 3; q++ )
		{
			a[q] = t.p[1][q] - t.p[0][q];
			b[q] = t.p[2][q] - t.p[0][q];
			for( int j = 0; j < 3; j++ )
			{
				e.box[q] = std::min( e.box[q], t.p[j][q] );
				e.box[q + 3] = std::max( e.box[q + 3], t.p[j][q] );
			}
		}
		const float c[3] = { a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0] };
		e.area += sqrt( Dot3( c, c ));
	}
	group.assign( got.size(), -1 );
	areas.clear();
	if( parts.empty( )) return 0;

	float gap = 0;
	for( ;; )
	{
		int main = -1;
		for( size_t i = 0; i < parts.size(); i++ )
			if( parts[i].group < 0 && ( main < 0 || parts[i].area > parts[main].area )) main = (int)i;
		if( main < 0 ) break;
		const int id = (int)areas.size();
		if( !id ) gap = .04f * std::max( parts[main].box[3] - parts[main].box[0], std::max( parts[main].box[4] - parts[main].box[1], parts[main].box[5] - parts[main].box[2] )) + .05f;
		areas.push_back( parts[main].area );
		parts[main].group = id;
		std::vector<int> todo( 1, main );
		while( !todo.empty( ))
		{
			const part_t p = parts[todo.back( )];
			todo.pop_back();
			for( size_t i = 0; i < parts.size(); i++ )
			{
				bool near = parts[i].group < 0;
				for( int q = 0; q < 3 && near; q++ )
					near = parts[i].box[q] < p.box[q + 3] + gap && parts[i].box[q + 3] > p.box[q] - gap;
				if( !near ) continue;
				parts[i].group = id;
				areas[id] += parts[i].area;
				todo.push_back( (int)i );
			}
		}
	}
	for( size_t i = 0; i < got.size(); i++ )
		if( draw[i] ) group[i] = parts[part[Root( up, (int)i )]].group;
	return (int)areas.size();
}

void CSkinGun::FindAway( const std::vector<tri_t> &got, const std::vector<bool> &draw, std::vector<bool> &away )
{
	std::vector<int> group;
	std::vector<float> areas;
	float total = 0;
	const int n = Groups( got, draw, group, areas );
	away.assign( got.size(), false );
	for( int i = 0; i < n; i++ ) total += areas[i];
	if( !n || areas[0] < total * .7f ) return; // two guns, one in each hand
	for( size_t i = 0; i < got.size(); i++ ) away[i] = group[i] > 0;
}

// ---------------------------------------------------------------------------
// how a model lies
// ---------------------------------------------------------------------------
// eigenvectors of a symmetric n x n matrix, in the rows of v, the largest value first
static void Eigen( float *a, int n, float *v )
{
	for( int i = 0; i < n * n; i++ ) v[i] = i % ( n + 1 ) ? 0.0f : 1.0f;
	for( int sweep = 0; sweep < 24; sweep++ )
		for( int p = 0; p < n; p++ )
			for( int q = p + 1; q < n; q++ )
			{
				const float apq = a[p * n + q];
				if( fabs( apq ) < 1e-12f ) continue;
				const float th = ( a[q * n + q] - a[p * n + p] ) / ( 2 * apq );
				const float t = ( th < 0 ? -1 : 1 ) / ( (float)fabs( th ) + (float)sqrt( th * th + 1 )), c = 1 / (float)sqrt( t * t + 1 ), s = t * c;
				for( int k = 0; k < n; k++ )
				{
					const float x = a[k * n + p], y = a[k * n + q];
					a[k * n + p] = c * x - s * y;
					a[k * n + q] = s * x + c * y;
				}
				for( int k = 0; k < n; k++ )
				{
					const float x = a[p * n + k], y = a[q * n + k];
					a[p * n + k] = c * x - s * y;
					a[q * n + k] = s * x + c * y;
					const float X = v[p * n + k], Y = v[q * n + k];
					v[p * n + k] = c * X - s * Y;
					v[q * n + k] = s * X + c * Y;
				}
			}
	for( int i = 0; i < n; i++ )
	{
		int m = i;
		for( int k = i + 1; k < n; k++ ) if( a[k * n + k] > a[m * n + m] ) m = k;
		if( m == i ) continue;
		std::swap( a[i * n + i], a[m * n + m] );
		for( int k = 0; k < n; k++ ) std::swap( v[i * n + k], v[m * n + k] );
	}
}

static void Cross( const float *a, const float *b, float *o )
{
	o[0] = a[1] * b[2] - a[2] * b[1]; o[1] = a[2] * b[0] - a[0] * b[2]; o[2] = a[0] * b[1] - a[1] * b[0];
}

// middle, size and the long, the high and the flat direction (rows, right handed) of a cloud of points
static float Axes( const std::vector<float> &p, float mid[3], float ax[9] )
{
	const int n = (int)p.size() / 3;
	float c[9] = { 0 };
	mid[0] = mid[1] = mid[2] = 0;
	for( int i = 0; i < n * 3; i++ ) mid[i % 3] += p[i] / n;
	for( int i = 0; i < n; i++ )
		for( int j = 0; j < 9; j++ ) c[j] += ( p[i * 3 + j / 3] - mid[j / 3] ) * ( p[i * 3 + j % 3] - mid[j % 3] ) / n;
	const float size = sqrt( c[0] + c[4] + c[8] );
	Eigen( c, 3, ax );
	Cross( ax, ax + 3, ax + 6 );
	return std::max( size, 1e-4f );
}

// n points spread evenly over the faces
void CSkinGun::Sample( const std::vector<tri_t> &from, const std::vector<int> &which, int n, std::vector<float> &out )
{
	std::vector<float> sum;
	float total = 0;
	for( size_t i = 0; i < which.size(); i++ )
	{
		const tri_t &t = from[which[i]];
		float a[3], b[3], c[3];
		for( int q = 0; q < 3; q++ ) { a[q] = t.p[1][q] - t.p[0][q]; b[q] = t.p[2][q] - t.p[0][q]; }
		Cross( a, b, c );
		sum.push_back( total += sqrt( Dot3( c, c )));
	}
	out.clear();
	if( total <= 0 ) return;
	size_t at = 0;
	for( int i = 0; i < n; i++ )
	{
		const float want = ( i + .5f ) * total / n;
		while( at + 1 < sum.size() && sum[at] < want ) at++;
		const tri_t &t = from[which[at]];
		float u = (float)fmod( i * .7548777f + .5f, 1.0f ), v = (float)fmod( i * .5698403f + .5f, 1.0f );
		if( u + v > 1 ) { u = 1 - u; v = 1 - v; }
		for( int q = 0; q < 3; q++ ) out.push_back( t.p[0][q] + u * ( t.p[1][q] - t.p[0][q] ) + v * ( t.p[2][q] - t.p[0][q] ));
	}
}

// long side along x with the tip in front, flat side to the viewer, not upside down
void CSkinGun::LayFlat( std::vector<tri_t> &got, const std::vector<float> &hands )
{
	std::vector<int> all;
	std::vector<float> pts;
	float mid[3], ax[9];
	for( size_t i = 0; i < got.size(); i++ ) all.push_back( (int)i );
	Sample( got, all, 1500, pts );
	if( pts.empty( )) return;
	Axes( pts, mid, ax );

	// the handle is where the fingers are: those near the knife, the other hand is farther away
	float sum = 0, weight = 0;
	for( size_t h = 0; h + 2 < hands.size(); h += 3 )
	{
		float best = 1e9f;
		for( size_t i = 0; i < pts.size(); i += 3 )
		{
			const float d[3] = { pts[i] - hands[h], pts[i + 1] - hands[h + 1], pts[i + 2] - hands[h + 2] };
			best = std::min( best, Dot3( d, d ));
		}
		const float d[3] = { hands[h] - mid[0], hands[h + 1] - mid[1], hands[h + 2] - mid[2] }, w = 1 / ( .3f + best );
		sum += w * Dot3( d, ax );
		weight += w;
	}
	const float away = weight > 0 ? -sum : ( fabs( ax[2] ) > .5f ? ax[2] : ax[0] ); // no bones with such names: up or in front
	if( away < 0 ) for( int q = 0; q < 3; q++ ) ax[q] = -ax[q];
	if( ax[5] < 0 ) for( int q = 0; q < 3; q++ ) ax[3 + q] = -ax[3 + q];
	// x = long, z = high, y = z cross x
	Cross( ax + 3, ax, ax + 6 );
	for( int q = 0; q < 3; q++ )
	{
		turn[q] = ax[q];
		turn[3 + q] = ax[6 + q];
		turn[6 + q] = ax[3 + q];
	}
	for( int q = 0; q < 3; q++ ) move[q] = -Dot3( turn + q * 3, mid );
}

static void Put( const float *r, const float *t, float s, const float *p, float *o )
{
	for( int q = 0; q < 3; q++ ) o[q] = s * Dot3( r + q * 3, p ) + t[q];
}

// nearest points of b for all of a; returns the middle distance without the worst fifth
static float Nearest( const std::vector<float> &a, const std::vector<float> &b, std::vector<int> &to, std::vector<float> &dist, float &limit )
{
	const size_t n = a.size() / 3;
	to.resize( n );
	dist.resize( n );
	for( size_t i = 0; i < n; i++ )
	{
		float best = 1e18f;
		const float x = a[i * 3], y = a[i * 3 + 1], z = a[i * 3 + 2];
		for( size_t j = 0; j < b.size(); j += 3 )
		{
			const float dx = b[j] - x, dy = b[j + 1] - y, dz = b[j + 2] - z, d = dx * dx + dy * dy + dz * dz;
			if( d < best ) { best = d; to[i] = (int)j; }
		}
		dist[i] = sqrt( best );
	}
	std::vector<float> s( dist );
	std::sort( s.begin(), s.end( ));
	const size_t keep = std::max( (size_t)1, n * 4 / 5 );
	float sum = 0;
	for( size_t i = 0; i < keep; i++ ) sum += s[i];
	limit = s[keep - 1];
	return sum / keep;
}

// Turns, moves and sizes b so that it lies on a. The two may be made by different people and one
// may miss parts (many v_ guns have no stock): the points that fit worst are left out.
float CSkinGun::Match( const std::vector<tri_t> &a, const std::vector<int> &wa, const std::vector<tri_t> &b, const std::vector<int> &wb, same_t &best )
{
	struct try_t { same_t m; float score; bool operator<( const try_t &o ) const { return score < o.score; } };
	std::vector<try_t> tries;
	float am[3], bm[3], aa[9], ba[9], la = 1;
	for( int i = 0; i < 9; i++ ) best.r[i] = i % 4 ? 0.0f : 1.0f;
	best.t[0] = best.t[1] = best.t[2] = 0;
	best.s = 1;

	for( int pass = 0; pass < 2; pass++ )
	{
		std::vector<float> A, B;
		Sample( a, wa, pass ? 450 : 110, A );
		Sample( b, wb, pass ? 450 : 110, B );
		if( A.empty() || B.empty( )) return 1;
		if( !pass )
		{
			std::vector<float> P;
			Sample( b, wb, 1500, P );
			const float bs = Axes( P, bm, ba );
			Sample( a, wa, 1500, P );
			const float as = Axes( P, am, aa );
			la = as * 3.4f; // about the length
			for( int way = 0; way < 4; way++ )
				for( int lean = -1; lean <= 1; lean++ )
					for( int size = -1; size <= 1; size++ )
						for( int shift = -1; shift <= 1; shift++ )
						{
							const float x = way & 1 ? -1.0f : 1.0f, y = way & 2 ? -1.0f : 1.0f, an = lean * .45f, c = cos( an ), s = sin( an );
							try_t t;
							float to[9]; // the directions b gets
							for( int q = 0; q < 3; q++ )
							{
								to[q] = x * ( c * aa[q] + s * aa[3 + q] );
								to[3 + q] = y * ( -s * aa[q] + c * aa[3 + q] );
							}
							Cross( to, to + 3, to + 6 );
							for( int r = 0; r < 3; r++ )
								for( int q = 0; q < 3; q++ )
									t.m.r[r * 3 + q] = to[r] * ba[q] + to[3 + r] * ba[3 + q] + to[6 + r] * ba[6 + q];
							t.m.s = as / bs * ( size < 0 ? .8f : ( size ? 1.25f : 1.0f ));
							for( int q = 0; q < 3; q++ ) t.m.t[q] = am[q] + aa[q] * shift * .5f * as - t.m.s * Dot3( t.m.r + q * 3, bm );
							t.score = 0;
							tries.push_back( t );
						}
		}
		for( size_t n = 0; n < tries.size(); n++ )
		{
			same_t &m = tries[n].m;
			const float s0 = m.s;
			std::vector<float> C( B.size( )), da, db;
			std::vector<int> ta, tb;
			for( int step = 0; ; step++ )
			{
				float ca, cb;
				for( size_t i = 0; i < B.size(); i += 3 ) Put( m.r, m.t, m.s, &B[i], &C[i] );
				tries[n].score = Nearest( A, C, ta, da, ca ) + Nearest( C, A, tb, db, cb );
				if( step == ( pass ? 18 : 10 )) break;

				// the best turn, move and size for these pairs
				float w = 0, ma[3] = { 0 }, mb[3] = { 0 };
				for( int go = 0; go < 2; go++ )
				{
					static float H[9], ss;
					if( go ) { for( int q = 0; q < 9; q++ ) H[q] = 0; ss = 0; for( int q = 0; q < 3; q++ ) { ma[q] /= w; mb[q] /= w; } }
					for( size_t i = 0; i < da.size() + db.size(); i++ )
					{
						const bool first = i < da.size();
						const size_t k = first ? i : i - da.size();
						if( first ? da[k] > ca : db[k] > cb ) continue;
						const float *p = first ? &A[k * 3] : &A[tb[k]], *q = first ? &B[ta[k]] : &B[k * 3];
						if( !go )
						{
							for( int j = 0; j < 3; j++ ) { ma[j] += p[j]; mb[j] += q[j]; }
							w++;
							continue;
						}
						for( int r = 0; r < 3; r++ )
						{
							for( int j = 0; j < 3; j++ ) H[r * 3 + j] += ( q[r] - mb[r] ) * ( p[j] - ma[j] );
							ss += ( q[r] - mb[r] ) * ( q[r] - mb[r] );
						}
					}
					if( !go ) continue;
					float K[16] = {
						H[0] + H[4] + H[8], H[5] - H[7], H[6] - H[2], H[1] - H[3],
						H[5] - H[7], H[0] - H[4] - H[8], H[1] + H[3], H[6] + H[2],
						H[6] - H[2], H[1] + H[3], H[4] - H[0] - H[8], H[5] + H[7],
						H[1] - H[3], H[6] + H[2], H[5] + H[7], H[8] - H[0] - H[4] }, V[16];
					Eigen( K, 4, V );
					const float e = V[0], x = V[1], y = V[2], z = V[3];
					const float R[9] = {
						e * e + x * x - y * y - z * z, 2 * ( x * y - e * z ), 2 * ( x * z + e * y ),
						2 * ( x * y + e * z ), e * e - x * x + y * y - z * z, 2 * ( y * z - e * x ),
						2 * ( x * z - e * y ), 2 * ( y * z + e * x ), e * e - x * x - y * y + z * z };
					float top = 0;
					for( int r = 0; r < 3; r++ )
						for( int j = 0; j < 3; j++ ) top += R[r * 3 + j] * H[j * 3 + r];
					memcpy( m.r, R, sizeof( R ));
					m.s = Clamp( ss > 0 ? top / ss : s0, s0 * .7f, s0 * 1.4f );
					for( int q = 0; q < 3; q++ ) m.t[q] = ma[q] - m.s * Dot3( m.r + q * 3, mb );
				}
			}
		}
		std::sort( tries.begin(), tries.end( ));
		if( !pass && tries.size() > 4 ) tries.resize( 4 );
	}
	best = tries[0].m;
	return tries[0].score / 2 / la;
}

float CSkinGun::Follow( const CSkinGun &from )
{
	std::vector<bool> draw;
	std::vector<int> ga, gb, wa;
	std::vector<float> areaA, areaB;
	for( size_t i = 0; i < from.tris.size(); i++ ) draw.push_back( from.tris[i].tex >= 0 );
	Groups( from.tris, draw, ga, areaA );
	draw.clear();
	for( size_t i = 0; i < tris.size(); i++ ) draw.push_back( tris[i].tex >= 0 );
	const int n = Groups( tris, draw, gb, areaB );
	if( areaA.empty() || !n ) return 1;

	// one gun for each hand: every one of them gets the design of the first one
	float totalA = 0, totalB = 0, worst = 0;
	for( size_t i = 0; i < areaA.size(); i++ ) totalA += areaA[i];
	for( int i = 0; i < n; i++ ) totalB += areaB[i];
	const bool two = areaB[0] < totalB * .7f;
	for( size_t i = 0; i < ga.size(); i++ ) if( areaA[0] < totalA * .7f ? ga[i] == 0 : ga[i] >= 0 ) wa.push_back( (int)i );
	std::vector<same_t> how( n );
	std::vector<bool> done( n, false );
	for( int g = 0; g < n; g++ )
	{
		if( g && ( !two || areaB[g] < areaB[0] * .4f )) continue;
		std::vector<int> wb;
		for( size_t i = 0; i < gb.size(); i++ ) if( two ? gb[i] == g : gb[i] >= 0 ) wb.push_back( (int)i );
		worst = std::max( worst, Match( from.tris, wa, tris, wb, how[g] ));
		done[g] = true;
	}
	for( size_t i = 0; i < tris.size(); i++ )
	{
		const same_t &m = how[gb[i] >= 0 && done[gb[i]] ? gb[i] : 0];
		for( int j = 0; j < 3; j++ )
		{
			const float p[3] = { tris[i].p[j][0], tris[i].p[j][1], tris[i].p[j][2] }, d[3] = { tris[i].n[j][0], tris[i].n[j][1], tris[i].n[j][2] };
			Put( m.r, m.t, m.s, p, tris[i].p[j] );
			for( int q = 0; q < 3; q++ ) tris[i].n[j][q] = Dot3( m.r + q * 3, d );
		}
	}
	memcpy( mins, from.mins, sizeof( mins ));
	memcpy( maxs, from.maxs, sizeof( maxs ));
	memcpy( center, from.center, sizeof( center ));
	len = from.len;
	Bake();
	design = from.design;
	pics = from.pics;
	TakePaint( from );
	Changed();
	return worst;
}

// strokes go over by their place: the space around the gun is cut into small boxes
void CSkinGun::TakePaint( const CSkinGun &from )
{
	if( !from.HasPaint( )) return;
	struct box_t { float c[4], n; };
	const float cell = from.len / 180;
	int d[3];
	for( int q = 0; q < 3; q++ ) d[q] = std::min( 260, (int)(( from.maxs[q] - from.mins[q] ) / cell ) + 3 );
	std::vector<box_t> grid( (size_t)d[0] * d[1] * d[2] );
	if( !grid.empty( )) memset( &grid[0], 0, grid.size() * sizeof( box_t ));
	#define BOX( p, q ) ( (int)floor(( ( p )[q] - from.mins[q] ) / cell ) + 1 )
	for( int t = 0; t < from.count; t++ )
	{
		if( !from.cover[t] ) continue;
		const int x = BOX( &from.pos[t * 3], 0 ), y = BOX( &from.pos[t * 3], 1 ), z = BOX( &from.pos[t * 3], 2 );
		if( x < 0 || y < 0 || z < 0 || x >= d[0] || y >= d[1] || z >= d[2] ) continue;
		box_t &b = grid[( (size_t)z * d[1] + y ) * d[0] + x];
		const unsigned int c = from.paint[t];
		const float a = (float)( c >> 24 );
		for( int i = 0; i < 3; i++ ) b.c[i] += a * ( c >> ( i * 8 ) & 255 );
		b.c[3] += a;
		b.n++;
	}
	paint.assign( saved.size() * SK_RUN, 0 );
	for( int t = 0; t < count; t++ )
	{
		if( !cover[t] ) continue;
		const int at[3] = { BOX( &pos[t * 3], 0 ), BOX( &pos[t * 3], 1 ), BOX( &pos[t * 3], 2 ) };
		box_t s = {{ 0, 0, 0, 0 }, 0 };
		for( int r = 1; r <= 4 && s.n <= 0; r++ )
			for( int z = std::max( 0, at[2] - r ); z <= std::min( d[2] - 1, at[2] + r ); z++ )
				for( int y = std::max( 0, at[1] - r ); y <= std::min( d[1] - 1, at[1] + r ); y++ )
					for( int x = std::max( 0, at[0] - r ); x <= std::min( d[0] - 1, at[0] + r ); x++ )
					{
						const box_t &b = grid[( (size_t)z * d[1] + y ) * d[0] + x];
						if( b.n <= 0 ) continue;
						// near boxes count more
						const float e[3] = { ( x - .5f ) * cell + from.mins[0] - pos[t * 3], ( y - .5f ) * cell + from.mins[1] - pos[t * 3 + 1], ( z - .5f ) * cell + from.mins[2] - pos[t * 3 + 2] };
						const float w = 1 / ( b.n * ( .3f + Dot3( e, e ) / ( cell * cell ))), k = w * w * b.n;
						for( int i = 0; i < 4; i++ ) s.c[i] += k * b.c[i];
						s.n += k * b.n;
					}
		if( s.n <= 0 || s.c[3] < s.n ) continue;
		unsigned int o = (unsigned int)Clamp( s.c[3] / s.n + .5f, 0, 255 ) << 24;
		for( int i = 0; i < 3; i++ ) o |= (unsigned int)Clamp( s.c[i] / s.c[3] + .5f, 0, 255 ) << ( i * 8 );
		paint[t] = o;
	}
	#undef BOX
}

// ---------------------------------------------------------------------------
// the place of every texel
// ---------------------------------------------------------------------------
static bool SideLess( const std::pair<float, int> &a, const std::pair<float, int> &b ) { return a.first < b.first; }

void CSkinGun::Bake( void )
{
	pos.assign( count * 3, 0 );
	side.assign( count, 0 );
	cover.assign( count, 0 );
	island.assign( count, 0 );

	// faces that look at the viewer are written last
	std::vector<std::pair<float, int> > order;
	std::vector<int> up( tris.size( ));
	for( size_t i = 0; i < tris.size(); i++ )
	{
		const tri_t &t = tris[i];
		const float ny = t.n[0][1] + t.n[1][1] + t.n[2][1];
		order.push_back( std::make_pair( t.tex < 0 ? -9.0f : ny, (int)i )); // not drawn ones first
		up[i] = (int)i;
	}
	std::sort( order.begin(), order.end(), SideLess );

	// islands: faces that share a corner in the texture
	{
		struct key_t { int tex, u, v, tri; bool operator<( const key_t &o ) const { return tex != o.tex ? tex < o.tex : ( u != o.u ? u < o.u : ( v != o.v ? v < o.v : tri < o.tri )); } };
		std::vector<key_t> keys;
		for( size_t i = 0; i < tris.size(); i++ )
			for( int j = 0; j < 3; j++ )
			{
				const key_t k = { tris[i].tex < 0 ? -1 - tris[i].tex : tris[i].tex, (int)( tris[i].uv[j][0] * 4 ), (int)( tris[i].uv[j][1] * 4 ), (int)i };
				keys.push_back( k );
			}
		std::sort( keys.begin(), keys.end( ));
		for( size_t i = 1; i < keys.size(); i++ )
			if( keys[i].tex == keys[i - 1].tex && keys[i].u == keys[i - 1].u && keys[i].v == keys[i - 1].v )
				up[Root( up, keys[i].tri )] = Root( up, keys[i - 1].tri );
	}

	for( size_t o = 0; o < order.size(); o++ )
	{
		const tri_t &t = tris[order[o].second];
		const skTex_t &x = tex[t.tex < 0 ? -1 - t.tex : t.tex];
		const float *a = t.uv[0], *b = t.uv[1], *c = t.uv[2];
		const float A = ( b[0] - a[0] ) * ( c[1] - a[1] ) - ( b[1] - a[1] ) * ( c[0] - a[0] );
		if( fabs( A ) < 1e-6f ) continue;
		const int x0 = (int)floor( std::min( a[0], std::min( b[0], c[0] ))), y0 = (int)floor( std::min( a[1], std::min( b[1], c[1] )));
		const int x1 = std::min( x0 + x.w * 2, (int)ceil( std::max( a[0], std::max( b[0], c[0] ))));
		const int y1 = std::min( y0 + x.h * 2, (int)ceil( std::max( a[1], std::max( b[1], c[1] ))));
		float n[3];
		for( int q = 0; q < 3; q++ ) n[q] = t.n[0][q] + t.n[1][q] + t.n[2][q];
		const float nl = sqrt( Dot3( n, n ));
		const signed char s = (signed char)( nl > 0 ? 127 * n[1] / nl : 0 );
		const unsigned short isl = (unsigned short)( 1 + Root( up, order[o].second ));
		for( int y = y0; y <= y1; y++ )
			for( int i = x0; i <= x1; i++ )
			{
				const float X = i + .5f, Y = y + .5f;
				const float u = (( b[0] - X ) * ( c[1] - Y ) - ( b[1] - Y ) * ( c[0] - X )) / A;
				const float v = (( c[0] - X ) * ( a[1] - Y ) - ( c[1] - Y ) * ( a[0] - X )) / A, w = 1 - u - v;
				if( u < -.02f || v < -.02f || w < -.02f ) continue;
				const int k = x.first + (( y % x.h + x.h ) % x.h ) * x.w + ( i % x.w + x.w ) % x.w;
				for( int q = 0; q < 3; q++ ) pos[k * 3 + q] = u * t.p[0][q] + v * t.p[1][q] + w * t.p[2][q];
				side[k] = s;
				cover[k] = 1;
				island[k] = isl;
			}
	}

	// a few texels around, for the smooth and the smaller versions of the texture
	for( size_t i = 0; i < tex.size(); i++ )
	{
		const skTex_t &x = tex[i];
		std::vector<int> edge, next;
		for( int k = 0; k < x.w * x.h; k++ ) if( cover[x.first + k] ) edge.push_back( k );
		for( int ring = 0; ring < 8; ring++ )
		{
			next.clear();
			for( size_t e = 0; e < edge.size(); e++ )
			{
				const int c = edge[e] % x.w, r = edge[e] / x.w, from = x.first + edge[e];
				const int to[4][2] = {{ c - 1, r }, { c + 1, r }, { c, r - 1 }, { c, r + 1 }};
				for( int q = 0; q < 4; q++ )
				{
					if( to[q][0] < 0 || to[q][0] >= x.w || to[q][1] < 0 || to[q][1] >= x.h ) continue;
					const int k = to[q][1] * x.w + to[q][0], t = x.first + k;
					if( cover[t] ) continue;
					memcpy( &pos[t * 3], &pos[from * 3], 12 );
					side[t] = side[from];
					island[t] = island[from];
					cover[t] = 1;
					next.push_back( k );
				}
			}
			edge.swap( next );
		}
	}

	// light and dark: how bright a texel is next to its surroundings
	det.assign( count, 64 );
	for( size_t i = 0; i < tex.size(); i++ )
	{
		const skTex_t &x = tex[i];
		const int r = std::max( 2, std::max( x.w, x.h ) * 24 / 1024 );
		std::vector<float> a( x.w * x.h ), b( std::max( x.w, x.h ));
		for( int k = 0; k < x.w * x.h; k++ )
		{
			const skByte *c = &base[( x.first + k ) * 3];
			a[k] = ( c[0] + c[1] + c[2] ) / 3.0f;
		}
		std::vector<float> lum( a );
		for( int pass = 0; pass < 6; pass++ )
		{
			const bool down = pass & 1;
			const int n = down ? x.h : x.w, lines = down ? x.w : x.h, step = down ? x.w : 1;
			for( int l = 0; l < lines; l++ )
			{
				float *p = &a[down ? l : l * x.w];
				float sum = 0;
				for( int k = -r; k <= r; k++ ) sum += p[std::max( 0, std::min( n - 1, k )) * step];
				for( int k = 0; k < n; k++ )
				{
					b[k] = sum / ( 2 * r + 1 );
					sum += p[std::min( n - 1, k + r + 1 ) * step] - p[std::max( 0, k - r ) * step];
				}
				for( int k = 0; k < n; k++ ) p[k * step] = b[k];
			}
		}
		for( int k = 0; k < x.w * x.h; k++ )
			det[x.first + k] = (skByte)( 64 * pow( Clamp( lum[k] / ( std::max( a[k], 0.0f ) + 12 ), .25f, 2.2f ), .75f ) + .5f );
	}

	// boxes around the runs of texels
	const int runs = ( count + SK_RUN - 1 ) / SK_RUN;
	runBox.resize( runs * 6 );
	for( int r = 0; r < runs; r++ )
	{
		float *b = &runBox[r * 6];
		b[0] = b[1] = b[2] = 1e9f;
		b[3] = b[4] = b[5] = -1e9f;
		for( int k = r * SK_RUN; k < std::min( count, ( r + 1 ) * SK_RUN ); k++ )
			for( int q = 0; q < 3 && cover[k]; q++ )
			{
				b[q] = std::min( b[q], pos[k * 3 + q] );
				b[q + 3] = std::max( b[q + 3], pos[k * 3 + q] );
			}
	}
	saved.assign( runs, -1 );
	under.assign( count * 3, 0 );
	stamp.assign( count, 0 );
}

// ---------------------------------------------------------------------------
// patterns
// ---------------------------------------------------------------------------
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

void CSkinGun::Pattern( int texel, float o[3] ) const
{
	const float k = 1 / ( len * Clamp( design.scale, .2f, 5 ));
	const float *g = &pos[texel * 3];
	const float p[3] = { ( g[0] - mins[0] ) * k, ( g[1] - mins[1] ) * k, ( g[2] - mins[2] ) * k };
	const float x = p[0], z = p[2], fx = ( g[0] - mins[0] ) / len, fz = ( g[2] - mins[2] ) / len; // f: over the whole gun
	float id;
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
}

void CSkinGun::Changed( void )
{
	if( ++now == 0 )
	{
		std::fill( stamp.begin(), stamp.end(), 0 );
		now = 1;
	}
	// turn of the colour circle, strength and brightness in one matrix
	const float a = design.hue * 3.14159265f / 180, c = cos( a ), s = sin( a ), sat = design.sat;
	static const float L[3] = { .299f, .587f, .114f };
	static const float C[9] = { .701f, -.587f, -.114f, -.299f, .413f, -.114f, -.300f, -.588f, .886f };
	static const float S[9] = { .168f, .330f, -.497f, -.328f, .035f, .292f, 1.250f, -1.050f, -.203f };
	for( int r = 0; r < 3; r++ )
		for( int i = 0; i < 3; i++ )
			tint[r * 3 + i] = design.val * ( L[i] + sat * ( c * C[r * 3 + i] + s * S[r * 3 + i] ));
}

void CSkinGun::Under( int t, skByte out[3] )
{
	skByte *u = &under[t * 3];
	if( stamp[t] != now )
	{
		float c[3], r[3];
		const skByte *b = &base[t * 3];
		if( design.pattern == SKP_NONE || !cover[t] )
			for( int i = 0; i < 3; i++ ) c[i] = b[i];
		else
		{
			Pattern( t, c );
			const float d = det[t] / 64.0f;
			for( int i = 0; i < 3; i++ ) c[i] = std::min( c[i] * d, 255.0f );
		}
		for( int i = 0; i < 3; i++ ) r[i] = tint[i * 3] * c[0] + tint[i * 3 + 1] * c[1] + tint[i * 3 + 2] * c[2];
		for( int i = 0; i < 3; i++ )
		{
			if( design.pattern != SKP_NONE ) r[i] += ( b[i] - r[i] ) * design.keep;
			u[i] = (skByte)Clamp( r[i], 0, 255 );
		}
		stamp[t] = now;
	}
	out[0] = u[0]; out[1] = u[1]; out[2] = u[2];
}

int CSkinGun::FindPic( const char *src ) const
{
	for( size_t i = 0; i < pics.size(); i++ )
		if( pics[i].src == src ) return (int)i;
	return -1;
}

void CSkinGun::Color( int t, skByte o[3] )
{
	Under( t, o );
	if( !cover[t] ) return;
	for( size_t n = 0; n < design.layers.size(); n++ )
	{
		const skLayer_t &l = design.layers[n];
		if( !l.show ) continue;
		if( l.type == SKL_PAINT )
		{
			if( paint.empty( )) continue;
			const unsigned int c = paint[t], a = ( c >> 24 ) * 257;
			if( !a ) continue;
			for( int i = 0; i < 3; i++ ) o[i] = (skByte)(( o[i] * ( 65535 - a ) + ( c >> ( i * 8 ) & 255 ) * a ) >> 16 );
			continue;
		}
		if( l.pic < 0 || l.pic >= (int)pics.size() || abs( side[t] ) < 44 ) continue;
		const skPic_t &p = pics[l.pic];
		const float X = ( center[0] - pos[t * 3] ) / len - l.x, Y = ( pos[t * 3 + 2] - center[2] ) / len - l.z;
		if( fabs( X ) > l.size * 1.5f || fabs( Y ) > l.size * 1.5f ) continue;
		const float a = l.rot * 3.14159265f / 180, c = cos( a ), s = sin( a );
		const float W = p.w >= p.h ? l.size : l.size * p.w / p.h, H = p.w >= p.h ? l.size * p.h / p.w : l.size;
		float u = ( X * c + Y * s ) / W + .5f;
		const float v = .5f - ( Y * c - X * s ) / H;
		if( u < 0 || v < 0 || u >= 1 || v >= 1 ) continue;
		if( l.flip ) u = 1 - u;
		const float px = Clamp( u * p.w - .5f, 0, p.w - 1.001f ), py = Clamp( v * p.h - .5f, 0, p.h - 1.001f );
		const int ix = (int)px, iy = (int)py, dx = ix + 1 < p.w ? 4 : 0, dy = iy + 1 < p.h ? p.w * 4 : 0;
		const float fx = px - ix, fy = py - iy;
		const skByte *q = &p.rgba[( (size_t)iy * p.w + ix ) * 4];
		const float k[4] = { ( 1 - fx ) * ( 1 - fy ), fx * ( 1 - fy ), ( 1 - fx ) * fy, fx * fy };
		const skByte *f[4] = { q, q + dx, q + dy, q + dx + dy };
		float col[3] = { 0, 0, 0 }, al = 0;
		for( int j = 0; j < 4; j++ )
		{
			const float w = k[j] * f[j][3];
			al += w;
			for( int i = 0; i < 3; i++ ) col[i] += w * f[j][i];
		}
		if( al < 1 ) continue;
		const float light = .8f + .2f * std::min( det[t] / 64.0f, 1.3f ), mix = al / 255 * l.alpha;
		for( int i = 0; i < 3; i++ ) o[i] = (skByte)( o[i] + ( std::min( col[i] / al * light, 255.0f ) - o[i] ) * mix );
	}
}

void CSkinGun::BakeTexture( int n, std::vector<skByte> &tga )
{
	const skTex_t &x = tex[n];
	std::vector<skByte> px( (size_t)x.w * x.h * 4, 255 );
	for( int i = 0; i < x.w * x.h; i++ )
	{
		Color( x.first + i, &px[(size_t)i * 4] );
		if( hole[x.first + i] ) px[(size_t)i * 4 + 3] = 0;
	}
	Sk_WriteTGA( &px[0], x.w, x.h, x.masked, false, tga );
}

// ---------------------------------------------------------------------------
// drawing
// ---------------------------------------------------------------------------
void CSkinGun::Camera( const skView_t &v, int w, int h, camera_t &c ) const
{
	c.persp = v.hand;
	const float yaw = v.yaw * 3.14159265f / 180, pitch = v.pitch * 3.14159265f / 180;
	// from the side the player sees: forward -y, right -x, up z
	const float fy = v.hand ? yaw - 1.5707963f : yaw; // hand: forward x
	const float f0[3] = { (float)( -sin( fy )), (float)( -cos( fy )), 0 };
	const float cp = cos( pitch ), sp = sin( pitch );
	c.f[0] = f0[0] * cp; c.f[1] = f0[1] * cp; c.f[2] = -sp;
	c.r[0] = f0[1]; c.r[1] = -f0[0]; c.r[2] = 0;
	c.u[0] = c.r[1] * c.f[2] - c.r[2] * c.f[1];
	c.u[1] = c.r[2] * c.f[0] - c.r[0] * c.f[2];
	c.u[2] = c.r[0] * c.f[1] - c.r[1] * c.f[0];
	if( v.hand )
	{
		// a knife was laid flat, the eye goes along
		float o[3][3];
		for( int q = 0; q < 3; q++ )
		{
			o[0][q] = Dot3( turn + q * 3, c.f );
			o[1][q] = Dot3( turn + q * 3, c.r );
			o[2][q] = Dot3( turn + q * 3, c.u );
			c.eye[q] = move[q];
		}
		memcpy( c.f, o[0], sizeof( c.f ));
		memcpy( c.r, o[1], sizeof( c.r ));
		memcpy( c.u, o[2], sizeof( c.u ));
		c.scale = h * .5f / .75f; // the 90 degrees of the game at 4:3
		return;
	}
	for( int q = 0; q < 3; q++ ) c.eye[q] = center[q] - ( c.r[q] * v.panX + c.u[q] * v.panY ) * len;
	c.scale = std::min( w / ( len * 1.1f ), h / (( maxs[2] - mins[2] ) * 1.25f + len * .02f )) * v.zoom;
}

bool CSkinGun::Project( const skView_t &v, int w, int h, const float p[3], float &x, float &y ) const
{
	camera_t c;
	Camera( v, w, h, c );
	const float d[3] = { p[0] - c.eye[0], p[1] - c.eye[1], p[2] - c.eye[2] };
	const float z = c.persp ? Dot3( d, c.f ) : 1;
	if( z < .1f ) return false;
	x = w * .5f + Dot3( d, c.r ) * c.scale / z;
	y = h * .5f - Dot3( d, c.u ) * c.scale / z;
	return true;
}

void CSkinGun::StickerPoint( const skLayer_t &l, float u, float v, float o[3] ) const
{
	const skPic_t *p = l.pic >= 0 ? &pics[l.pic] : NULL;
	const float W = p && p->w < p->h ? l.size * p->w / p->h : l.size, H = p && p->w > p->h ? l.size * p->h / p->w : l.size;
	const float a = l.rot * 3.14159265f / 180, x = u * W, y = -v * H;
	o[0] = center[0] - ( l.x + x * cos( a ) - y * sin( a )) * len;
	o[1] = center[1];
	o[2] = center[2] + ( l.z + x * sin( a ) + y * cos( a )) * len;
}

bool CSkinGun::Unproject( const skView_t &v, int w, int h, float x, float y, float &gx, float &gz ) const
{
	camera_t c;
	Camera( v, w, h, c );
	const float a = ( x - w * .5f ) / c.scale, b = ( h * .5f - y ) / c.scale;
	float o[3], d[3];
	for( int q = 0; q < 3; q++ )
	{
		o[q] = c.eye[q] + ( c.persp ? 0 : c.r[q] * a + c.u[q] * b );
		d[q] = c.f[q] + ( c.persp ? c.r[q] * a + c.u[q] * b : 0 );
	}
	if( fabs( d[1] ) < .15f ) return false;
	const float t = ( center[1] - o[1] ) / d[1];
	gx = ( center[0] - o[0] - d[0] * t ) / len;
	gz = ( o[2] + d[2] * t - center[2] ) / len;
	return true;
}

void CSkinGun::TexelPlace( int t, float &gx, float &gz ) const
{
	gx = ( center[0] - pos[t * 3] ) / len;
	gz = ( pos[t * 3 + 2] - center[2] ) / len;
}

// near gx gz, where a picture of this size has most of the gun under it
void CSkinGun::GoodPlace( float gx, float gz, float w, float h, float &ox, float &oz ) const
{
	enum { GW = 100, GH = 60 }; // cells of 1/100 of the gun
	skByte on[GH][GW];
	memset( on, 0, sizeof( on ));
	for( int t = 0; t < count; t += 3 )
	{
		if( !cover[t] || abs( side[t] ) < 44 ) continue;
		float x, z;
		TexelPlace( t, x, z );
		const int i = (int)( x * 100 + GW / 2 ), j = (int)( z * 100 + GH / 2 );
		if( i >= 0 && j >= 0 && i < GW && j < GH ) on[j][i] = 1;
	}
	const int rw = std::max( 1, (int)( w * 50 )), rh = std::max( 1, (int)( h * 50 ));
	float best = -1e9f;
	ox = oz = 0;
	for( int j = 0; j < GH; j++ )
		for( int i = 0; i < GW; i++ )
		{
			int n = 0;
			for( int b = std::max( 0, j - rh ); b <= std::min( GH - 1, j + rh ); b++ )
				for( int a = std::max( 0, i - rw ); a <= std::min( GW - 1, i + rw ); a++ ) n += on[b][a];
			const float x = ( i + .5f - GW / 2 ) / 100, z = ( j + .5f - GH / 2 ) / 100;
			const float v = (float)n / (( 2 * rw + 1 ) * ( 2 * rh + 1 )) - 2 * (float)hypot( x - gx, z - gz );
			if( v > best ) { best = v; ox = x; oz = z; }
		}
}

void CSkinGun::Raster( const skView_t &view, int W, int H, skFrame_t &f ) const
{
	camera_t c;
	Camera( view, W, H, c );
	f.w = W;
	f.h = H;
	f.texel.assign( W * H, -1 );
	f.shade.resize( W * H );
	f.depth.assign( W * H, -1e9f );
	float lt[3];
	for( int q = 0; q < 3; q++ ) lt[q] = ( -c.f[q] * .6f + c.u[q] * .7f - c.r[q] * .3f ) / .9695f;

	struct vert_t { float v[6]; }; // x y z u v shade
	for( size_t i = 0; i < tris.size(); i++ )
	{
		const tri_t &t = tris[i];
		if( t.tex < 0 ) continue;
		const skTex_t &x = tex[t.tex];
		vert_t in[3], poly[4];
		int n = 3;
		for( int j = 0; j < 3; j++ )
		{
			const float d[3] = { t.p[j][0] - c.eye[0], t.p[j][1] - c.eye[1], t.p[j][2] - c.eye[2] };
			in[j].v[0] = Dot3( d, c.r ); in[j].v[1] = Dot3( d, c.u ); in[j].v[2] = Dot3( d, c.f );
			in[j].v[3] = t.uv[j][0]; in[j].v[4] = t.uv[j][1];
			in[j].v[5] = .55f + .6f * Clamp( Dot3( t.n[j], lt ), 0, 1 );
			poly[j] = in[j];
		}
		if( c.persp )
		{
			n = 0;
			for( int j = 0; j < 3; j++ )
			{
				const vert_t &a = in[j], &b = in[( j + 1 ) % 3];
				const float za = a.v[2] - .7f, zb = b.v[2] - .7f;
				if( za > 0 ) poly[n++] = a;
				if(( za > 0 ) == ( zb > 0 )) continue;
				const float k = za / ( za - zb );
				for( int q = 0; q < 6; q++ ) poly[n].v[q] = a.v[q] + ( b.v[q] - a.v[q] ) * k;
				n++;
			}
			if( n < 3 ) continue;
		}
		for( int j = 0; j < n; j++ )
		{
			float *v = poly[j].v;
			const float iz = c.persp ? 1 / v[2] : 1;
			v[0] = W * .5f + v[0] * c.scale * iz;
			v[1] = H * .5f - v[1] * c.scale * iz;
			v[2] = c.persp ? iz : -v[2]; // greater = nearer
			for( int q = 3; q < 6; q++ ) v[q] *= iz;
		}
		for( int j = 2; j < n; j++ )
		{
			const float *a = poly[0].v, *b = poly[j - 1].v, *e = poly[j].v;
			const float A = ( b[0] - a[0] ) * ( e[1] - a[1] ) - ( b[1] - a[1] ) * ( e[0] - a[0] );
			if( fabs( A ) < 1e-6f ) continue;
			const int y0 = std::max( 0, (int)ceil( std::min( a[1], std::min( b[1], e[1] )) - .5f )), y1 = std::min( H - 1, (int)floor( std::max( a[1], std::max( b[1], e[1] )) - .5f ));
			const int x0 = std::max( 0, (int)ceil( std::min( a[0], std::min( b[0], e[0] )) - .5f )), x1 = std::min( W - 1, (int)floor( std::max( a[0], std::max( b[0], e[0] )) - .5f ));
			if( x0 > x1 ) continue;
			// weights of b and e grow evenly along a line
			const float kb = ( e[1] - a[1] ) / A, ke = -( b[1] - a[1] ) / A;
			for( int y = y0; y <= y1; y++ )
			{
				const float Y = y + .5f - a[1], X0 = x0 + .5f - a[0];
				const float wb0 = ( X0 * ( e[1] - a[1] ) - Y * ( e[0] - a[0] )) / A, we0 = ( Y * ( b[0] - a[0] ) - X0 * ( b[1] - a[1] )) / A;
				int s = 0, en = x1 - x0;
				// the part of the line inside: wb >= 0, we >= 0, wb + we <= 1
				const float g[3] = { wb0, we0, 1 - wb0 - we0 }, k[3] = { kb, ke, -kb - ke };
				bool out = false;
				for( int q = 0; q < 3; q++ )
				{
					if( fabs( k[q] ) < 1e-9f ) { if( g[q] < 0 ) out = true; continue; }
					const float z = -g[q] / k[q];
					if( k[q] > 0 ) { if( z > s ) s = z > en ? en + 1 : (int)ceil( z ); }
					else if( z < en ) en = z < 0 ? -1 : (int)floor( z );
				}
				if( out ) continue;
				for( int q = s; q <= en; q++ )
				{
					const float wb = wb0 + kb * q, we = we0 + ke * q, wa = 1 - wb - we;
					const float z = wa * a[2] + wb * b[2] + we * e[2];
					const int at = y * W + x0 + q;
					if( z <= f.depth[at] ) continue;
					const float iz = c.persp ? 1 / z : 1;
					int u = (int)floor(( wa * a[3] + wb * b[3] + we * e[3] ) * iz ), v = (int)floor(( wa * a[4] + wb * b[4] + we * e[4] ) * iz );
					if( (unsigned int)u >= (unsigned int)x.w ) u = ( u % x.w + x.w ) % x.w;
					if( (unsigned int)v >= (unsigned int)x.h ) v = ( v % x.h + x.h ) % x.h;
					const int tx = x.first + v * x.w + u;
					if( hole[tx] ) continue;
					f.depth[at] = z;
					f.texel[at] = tx;
					f.shade[at] = (skByte)Clamp(( wa * a[5] + wb * b[5] + we * e[5] ) * iz * 128, 0, 255 );
				}
			}
		}
	}
}

void CSkinGun::Shade( const skFrame_t &f, int row0, int row1, std::vector<skByte> &px )
{
	if( px.size() != (size_t)f.w * f.h * 4 ) px.assign( (size_t)f.w * f.h * 4, 0 );
	int last = -1;
	skByte c[3] = { 0, 0, 0 };
	for( int i = row0 * f.w; i < std::min( row1, f.h ) * f.w; i++ )
	{
		skByte *o = &px[(size_t)i * 4];
		const int t = f.texel[i];
		if( t < 0 ) { o[0] = o[1] = o[2] = o[3] = 0; continue; }
		if( t != last ) Color( last = t, c );
		for( int q = 0; q < 3; q++ ) o[q] = (skByte)std::min( 255, c[q] * f.shade[i] >> 7 );
		o[3] = 255;
	}
}

// half the size, and a soft shadow under the gun
void Sk_Finish( const std::vector<skByte> &in, int w, int h, int ss, bool shadow, std::vector<skByte> &out )
{
	const int W = w * ss;
	out.resize( (size_t)w * h * 4 );
	for( int y = 0; y < h; y++ )
		for( int x = 0; x < w; x++ )
		{
			int c[3] = { 0, 0, 0 }, n = 0;
			for( int j = 0; j < ss * ss; j++ )
			{
				const skByte *s = &in[( (size_t)( y * ss + j / ss ) * W + x * ss + j % ss ) * 4];
				if( !s[3] ) continue;
				n++;
				for( int q = 0; q < 3; q++ ) c[q] += s[q];
			}
			skByte *o = &out[( (size_t)y * w + x ) * 4];
			for( int q = 0; q < 3; q++ ) o[q] = (skByte)( n ? c[q] / n : 0 );
			o[3] = (skByte)( 255 * n / ( ss * ss ));
		}
	if( !shadow ) return;

	const int r = std::max( 1, h / 60 ), dx = h / 90, dy = h / 45 + 1;
	std::vector<int> a( (size_t)w * h ), b( std::max( w, h ));
	for( size_t i = 0; i < a.size(); i++ ) a[i] = out[i * 4 + 3];
	for( int pass = 0; pass < 4; pass++ )
	{
		const bool down = pass & 1;
		const int n = down ? h : w, lines = down ? w : h, step = down ? w : 1;
		for( int l = 0; l < lines; l++ )
		{
			int *p = &a[down ? l : l * w], sum = 0;
			for( int k = 0; k <= r && k < n; k++ ) sum += p[k * step];
			for( int k = 0; k < n; k++ )
			{
				b[k] = sum / ( 2 * r + 1 );
				if( k + r + 1 < n ) sum += p[( k + r + 1 ) * step];
				if( k - r >= 0 ) sum -= p[( k - r ) * step];
			}
			for( int k = 0; k < n; k++ ) p[k * step] = b[k];
		}
	}
	for( int y = dy; y < h; y++ )
		for( int x = dx; x < w; x++ )
		{
			skByte *o = &out[( (size_t)y * w + x ) * 4];
			if( o[3] == 255 ) continue;
			const int s = a[(size_t)( y - dy ) * w + x - dx] * 115 / 255 * ( 255 - o[3] ) / 255, sum = o[3] + s;
			if( !sum ) continue;
			for( int q = 0; q < 3; q++ ) o[q] = (skByte)( o[q] * o[3] / sum );
			o[3] = (skByte)sum;
		}
}

void CSkinGun::Picture( const skView_t &v, int w, int h, int ss, bool shadow, std::vector<skByte> &rgba )
{
	skFrame_t f;
	std::vector<skByte> px;
	Raster( v, w * ss, h * ss, f );
	Shade( f, 0, f.h, px );
	Sk_Finish( px, w, h, ss, shadow, rgba );
}

// ---------------------------------------------------------------------------
// paint and undo
// ---------------------------------------------------------------------------
#define UNDO_STEPS 40
#define UNDO_BYTES ( 40 * 1024 * 1024 )

void CSkinGun::PushUndo( const skDesign_t *before )
{
	redo.clear();
	undo.push_back( undo_t( ));
	undo.back().design = before ? *before : design;
	size_t bytes = 0, keep = 0;
	for( size_t i = undo.size(); i-- > 0; keep++ )
	{
		bytes += undo[i].data.size() * 4;
		if( keep >= UNDO_STEPS || ( bytes > UNDO_BYTES && keep )) { undo.erase( undo.begin(), undo.begin() + i + 1 ); break; }
	}
}

bool CSkinGun::Swap( std::vector<undo_t> &from, std::vector<undo_t> &to )
{
	if( from.empty( )) return false;
	undo_t u;
	std::swap( u, from.back( ));
	from.pop_back();
	std::swap( u.design, design );
	for( size_t i = 0; i < u.runs.size() && !paint.empty(); i++ )
	{
		unsigned int *p = &paint[u.runs[i] * SK_RUN];
		std::swap_ranges( p, p + SK_RUN, u.data.begin() + i * SK_RUN );
	}
	to.push_back( undo_t( ));
	std::swap( to.back(), u );
	Changed();
	return true;
}

void CSkinGun::StrokeBegin( void )
{
	PushUndo();
	std::fill( saved.begin(), saved.end(), -1 );
	mask.clear();
	if( paint.empty( )) paint.assign( saved.size() * SK_RUN, 0 );
	bool have = false;
	for( size_t i = 0; i < design.layers.size(); i++ ) have |= design.layers[i].type == SKL_PAINT;
	if( have ) return;
	skLayer_t l;
	l.type = SKL_PAINT;
	design.layers.push_back( l );
}

unsigned int *CSkinGun::Touch( int run )
{
	undo_t &u = undo.back();
	if( saved[run] < 0 )
	{
		saved[run] = (int)u.runs.size();
		u.runs.push_back( run );
		u.data.insert( u.data.end(), paint.begin() + run * SK_RUN, paint.begin() + ( run + 1 ) * SK_RUN );
		mask.resize( mask.size() + SK_RUN, 0 );
	}
	return &u.data[saved[run] * SK_RUN];
}

// colour over (or taken from) what was there before the stroke; k 0..1
static unsigned int Lay( unsigned int old, unsigned int color, float k, bool erase )
{
	const float a = ( old >> 24 ) / 255.0f;
	if( erase ) return ( old & 0xFFFFFF ) | (unsigned int)( a * ( 1 - k ) * 255 + .5f ) << 24;
	const float n = k + a * ( 1 - k );
	if( n <= 0 ) return 0;
	unsigned int out = (unsigned int)( n * 255 + .5f ) << 24;
	for( int i = 0; i < 24; i += 8 )
		out |= (unsigned int)((( color >> i & 255 ) * k + ( old >> i & 255 ) * a * ( 1 - k )) / n + .5f ) << i;
	return out;
}

void CSkinGun::Stroke( int from, int to, float radius, int kind, unsigned int color, float alpha, float soft )
{
	if( undo.empty() || paint.empty() || to < 0 || to >= count || from >= count ) return;
	const float *b = &pos[to * 3], *a = from >= 0 ? &pos[from * 3] : b;
	const float r = std::max( radius * len, .001f );
	float d[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
	float dd = Dot3( d, d );
	if( dd > len * len * .04f ) { a = b; dd = 0; d[0] = d[1] = d[2] = 0; } // jumped to another part
	soft = kind == SPRAY ? 1 : Clamp( soft, .04f, 1 );
	for( int run = 0; run < (int)saved.size(); run++ )
	{
		const float *q = &runBox[run * 6];
		bool away = false;
		for( int i = 0; i < 3; i++ ) away |= q[i] > std::max( a[i], b[i] ) + r || q[i + 3] < std::min( a[i], b[i] ) - r;
		if( away ) continue;
		for( int k = run * SK_RUN; k < std::min( count, ( run + 1 ) * SK_RUN ); k++ )
		{
			if( !cover[k] ) continue;
			const float e[3] = { pos[k * 3] - a[0], pos[k * 3 + 1] - a[1], pos[k * 3 + 2] - a[2] };
			const float t = dd > 0 ? Clamp( Dot3( e, d ) / dd, 0, 1 ) : 0;
			const float g[3] = { e[0] - d[0] * t, e[1] - d[1] * t, e[2] - d[2] * t }, dist = Dot3( g, g );
			if( dist >= r * r ) continue;
			float c = std::min( 1.0f, ( 1 - (float)sqrt( dist ) / r ) / soft );
			if( kind == SPRAY )
			{
				seed = seed * 1664525u + 1013904223u;
				c = ( seed >> 16 & 1023 ) < 1023 * c * .3f ? .5f : 0;
			}
			if( c <= 0 ) continue;
			const unsigned int *old = Touch( run );
			skByte &m = mask[saved[run] * SK_RUN + k % SK_RUN];
			const int n = kind == SPRAY ? std::min( 255, m + (int)( c * 255 )) : std::max( (int)m, (int)( c * 255 ));
			if( n == m ) continue;
			m = (skByte)n;
			paint[k] = Lay( old[k % SK_RUN], color, n / 255.0f * alpha, kind == ERASE );
		}
	}
}

void CSkinGun::Fill( int texel, unsigned int color, float alpha )
{
	if( undo.empty() || paint.empty() || texel < 0 || texel >= count || !cover[texel] ) return;
	for( int k = 0; k < count; k++ )
		if( cover[k] && island[k] == island[texel] )
			paint[k] = Lay( Touch( k / SK_RUN )[k % SK_RUN], color, alpha, false );
}

bool CSkinGun::HasPaint( void ) const
{
	for( size_t i = 0; i < paint.size(); i++ ) if( paint[i] >> 24 ) return true;
	return false;
}

void CSkinGun::ClearPaint( void ) // after PushUndo
{
	if( undo.empty( )) return;
	std::fill( saved.begin(), saved.end(), -1 );
	mask.clear();
	for( int run = 0; run < (int)saved.size() && !paint.empty(); run++ )
	{
		bool used = false;
		for( int i = 0; i < SK_RUN; i++ ) used |= paint[run * SK_RUN + i] != 0;
		if( !used ) continue;
		Touch( run );
		std::fill( paint.begin() + run * SK_RUN, paint.begin() + ( run + 1 ) * SK_RUN, 0 );
	}
}

#define PAINT_W 1024

void CSkinGun::SavePaint( std::vector<skByte> &tga ) const
{
	const int h = ( count + PAINT_W - 1 ) / PAINT_W;
	std::vector<skByte> px( (size_t)PAINT_W * h * 4, 0 );
	for( int i = 0; i < count && i < (int)paint.size(); i++ )
		if( paint[i] >> 24 )
			for( int q = 0; q < 4; q++ ) px[(size_t)i * 4 + q] = (skByte)( paint[i] >> ( q * 8 ));
	Sk_WriteTGA( &px[0], PAINT_W, h, true, true, tga );
}

bool CSkinGun::LoadPaint( const skByte *data, int size )
{
	skPic_t p;
	if( !Sk_Decode( data, size, p ) || p.w != PAINT_W || p.h != ( count + PAINT_W - 1 ) / PAINT_W ) return false;
	paint.assign( saved.size() * SK_RUN, 0 );
	for( int i = 0; i < count; i++ )
		for( int q = 0; q < 4; q++ ) paint[i] |= (unsigned int)p.rgba[(size_t)i * 4 + q] << ( q * 8 );
	return true;
}
