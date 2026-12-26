/*
bsp_minimap.cpp - makes the overview picture of a map from its .bsp file

For the maps that come without overviews/<map>.bmp. Two steps:
 1. walk: from the start points of both teams, a (ducked) player goes everywhere it can go: steps,
    jumps, ladders, water, falling. The result is the highest floor at every place of the map.
 2. draw: every pixel of the picture is one line going down from the head of a player on that floor,
    so a house or a tunnel shows its floor and not its roof. Color = texture and light of the map.
    Places nobody can reach (roofs, scenery) are dark.
*/

#include "bsp_minimap.h"

#include <algorithm>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <map>

namespace
{

enum { LUMP_ENTITIES, LUMP_PLANES, LUMP_TEXTURES, LUMP_VERTEXES, LUMP_VISIBILITY, LUMP_NODES, LUMP_TEXINFO,
	LUMP_FACES, LUMP_LIGHTING, LUMP_CLIPNODES, LUMP_LEAFS, LUMP_MARKSURFACES, LUMP_EDGES, LUMP_SURFEDGES, LUMP_MODELS, LUMPS };

enum { C_EMPTY = -1, C_SOLID = -2, C_WATER = -3, C_LAVA = -5 };

const int BSP2 = ( 'B' | ( 'S' << 8 ) | ( 'P' << 16 ) | ( '2' << 24 ));
const int MAX_DEPTH = 1200;       // of a tree, against broken files
const float CELL = 16.0f;         // units between two places of the walk

struct vec_t3
{
	float x, y, z;
	vec_t3() : x( 0 ), y( 0 ), z( 0 ) {}
	vec_t3( float a, float b, float c ) : x( a ), y( b ), z( c ) {}
	float operator[]( int i ) const { return i == 0 ? x : i == 1 ? y : z; }
	vec_t3 operator+( const vec_t3 &o ) const { return vec_t3( x + o.x, y + o.y, z + o.z ); }
	vec_t3 operator-( const vec_t3 &o ) const { return vec_t3( x - o.x, y - o.y, z - o.z ); }
};

struct plane_t  { vec_t3 n; float d; int type; };
struct node_t   { int plane, child[2], face, faces; };       // child < 0: contents (hull) or leaf (drawing)
struct texinfo_t{ float v[2][4]; int tex; };
struct face_t   { int plane, texinfo, light; int edge, edges; int mins[2], size[2]; bool ready, ok; };
struct model_t  { vec_t3 mins, maxs, origin; int head, clip, face, faces; };
struct trace_t  { float fraction; bool startsolid, allsolid; float nz; };

struct texture_t
{
	std::string name;
	int w, h, off[4];
	const unsigned char *data, *pal; // NULL: not found
	float avg[3];
	bool water;
};

inline int   I16( const unsigned char *p ) { return (int16_t)( p[0] | ( p[1] << 8 )); }
inline int   U16( const unsigned char *p ) { return p[0] | ( p[1] << 8 ); }
inline int   I32( const unsigned char *p ) { int v; memcpy( &v, p, 4 ); return v; }
inline float F32( const unsigned char *p ) { float v; memcpy( &v, p, 4 ); return v; }

struct lumps_t
{
	const unsigned char *p[LUMPS];
	size_t len[LUMPS];
	bool big; // BSP2: 32 bit numbers

	bool Read( const unsigned char *bsp, size_t size )
	{
		if( !bsp || size < 4 + LUMPS * 8 ) return false;
		const int version = I32( bsp );
		if( version != 30 && version != BSP2 ) return false;
		big = version == BSP2;
		for( int i = 0; i < LUMPS; i++ )
		{
			const int ofs = I32( bsp + 4 + i * 8 ), n = I32( bsp + 8 + i * 8 );
			if( ofs < 0 || n < 0 || (size_t)ofs + (size_t)n > size ) return false;
			p[i] = bsp + ofs; len[i] = n;
		}
		// Blue Shift: the first two are swapped
		if( len[LUMP_PLANES] && p[LUMP_PLANES][0] == '{' && ( !len[LUMP_ENTITIES] || p[LUMP_ENTITIES][0] != '{' ))
		{
			std::swap( p[0], p[1] ); std::swap( len[0], len[1] );
		}
		return true;
	}
};

typedef std::map<std::string, std::string> entity_t;

const char *NextToken( const char *s, const char *end, std::string &out )
{
	out.clear();
	while( s < end && (unsigned char)*s <= ' ' ) s++;
	if( s >= end || !*s ) return NULL;
	if( *s == '"' )
	{
		for( s++; s < end && *s && *s != '"'; s++ ) out += *s;
		return s < end ? s + 1 : s;
	}
	if( *s == '{' || *s == '}' ) { out = *s; return s + 1; }
	while( s < end && (unsigned char)*s > ' ' && *s != '{' && *s != '}' && *s != '"' ) out += *s++;
	return s;
}

bool TextureHeader( const unsigned char *t, size_t len, int &w, int &h )
{
	if( len < 40 ) return false;
	w = I32( t + 16 ); h = I32( t + 20 );
	return w > 0 && h > 0 && w <= 4096 && h <= 4096;
}

// ---------------------------------------------------------------------------
class CMap
{
public:
	lumps_t l;
	std::vector<plane_t> planes;
	std::vector<node_t> nodes, clips;
	std::vector<int> leafs;
	std::vector<vec_t3> verts;
	std::vector<texinfo_t> infos;
	std::vector<face_t> faces;
	std::vector<model_t> models;
	std::vector<texture_t> textures;
	std::vector<entity_t> ents;

	bool Load( const unsigned char *bsp, size_t len );
	void SetTexture( texture_t &t, const unsigned char *data, size_t len );

	// contents of a place; clip: for the middle of a ducked player
	int  Contents( const model_t &m, bool clip, vec_t3 p ) const;
	void Trace( const model_t &m, bool clip, vec_t3 a, vec_t3 b, trace_t &tr ) const;

	struct down_t { float z; int node; float waterZ; int waterNode; bool hit; };
	void Down( const model_t &m, float x, float y, float z0, float z1, down_t &out ) const;
	// color (0..255) and light (0..255) of the face of this node at a place
	bool FaceColor( int node, const vec_t3 &p, float texel, float color[3], float light[3], bool &water );

private:
	int  Child( bool clip, int c ) const { return clip ? c : c >= 0 ? c : ( -1 - c < (int)leafs.size() ? leafs[-1 - c] : C_SOLID ); }
	int  PointIn( bool clip, int num, const vec_t3 &p ) const;
	bool Rec( bool clip, int first, int num, float f1, float f2, const vec_t3 &a, const vec_t3 &b, trace_t &tr, int depth ) const;
	bool DownRec( int num, float x, float y, float zt, float zb, down_t &out, int last, bool &wet, int depth ) const;
	void Prepare( face_t &f );
	bool Vertex( int surfedge, vec_t3 &v ) const;
	static float Dist( const plane_t &pl, const vec_t3 &p ) { return pl.type < 3 ? p[pl.type] - pl.d : pl.n.x * p.x + pl.n.y * p.y + pl.n.z * p.z - pl.d; }
};

void CMap::SetTexture( texture_t &t, const unsigned char *data, size_t len )
{
	int w, h;
	if( !TextureHeader( data, len, w, h )) return;
	int off[4];
	for( int i = 0; i < 4; i++ )
	{
		off[i] = I32( data + 24 + i * 4 );
		if( off[i] < 40 || (size_t)off[i] + (size_t)( w >> i ) * ( h >> i ) > len ) return;
	}
	const size_t pal = (size_t)off[3] + ( w >> 3 ) * ( h >> 3 ) + 2;
	if( pal + 768 > len || w < 8 || h < 8 ) return;
	t.w = w; t.h = h; t.data = data; t.pal = data + pal;
	memcpy( t.off, off, sizeof( off ));

	const int n = ( w >> 3 ) * ( h >> 3 );
	double sum[3] = { 0, 0, 0 };
	int used = 0;
	for( int i = 0; i < n; i++ )
	{
		const int c = data[off[3] + i];
		if( c == 255 && t.name[0] == '{' ) continue;
		for( int k = 0; k < 3; k++ ) sum[k] += t.pal[c * 3 + k];
		used++;
	}
	for( int k = 0; used && k < 3; k++ ) t.avg[k] = (float)( sum[k] / used );
}

bool CMap::Load( const unsigned char *bsp, size_t len )
{
	if( !l.Read( bsp, len )) return false;
	const bool big = l.big;

	planes.resize( l.len[LUMP_PLANES] / 20 );
	for( size_t i = 0; i < planes.size(); i++ )
	{
		const unsigned char *p = l.p[LUMP_PLANES] + i * 20;
		planes[i].n = vec_t3( F32( p ), F32( p + 4 ), F32( p + 8 ));
		planes[i].d = F32( p + 12 );
		planes[i].type = I32( p + 16 );
		if( planes[i].type < 0 ) planes[i].type = 5;
	}

	const size_t ns = big ? 44 : 24;
	nodes.resize( l.len[LUMP_NODES] / ns );
	for( size_t i = 0; i < nodes.size(); i++ )
	{
		const unsigned char *p = l.p[LUMP_NODES] + i * ns;
		node_t &n = nodes[i];
		n.plane = I32( p );
		for( int k = 0; k < 2; k++ ) n.child[k] = big ? I32( p + 4 + k * 4 ) : I16( p + 4 + k * 2 );
		n.face = big ? I32( p + 36 ) : U16( p + 20 );
		n.faces = big ? I32( p + 40 ) : U16( p + 22 );
	}

	const size_t cs = big ? 12 : 8;
	clips.resize( l.len[LUMP_CLIPNODES] / cs );
	for( size_t i = 0; i < clips.size(); i++ )
	{
		const unsigned char *p = l.p[LUMP_CLIPNODES] + i * cs;
		node_t &n = clips[i];
		n.plane = I32( p ); n.face = n.faces = 0;
		for( int k = 0; k < 2; k++ )
		{
			n.child[k] = big ? I32( p + 4 + k * 4 ) : U16( p + 4 + k * 2 );
			// more than 32767 of them: only the numbers past the end are contents
			if( !big && n.child[k] >= (int)clips.size( )) n.child[k] -= 65536;
		}
	}

	const size_t ls = big ? 44 : 28;
	leafs.resize( l.len[LUMP_LEAFS] / ls );
	for( size_t i = 0; i < leafs.size(); i++ ) leafs[i] = std::min( -1, I32( l.p[LUMP_LEAFS] + i * ls ));

	verts.resize( l.len[LUMP_VERTEXES] / 12 );
	for( size_t i = 0; i < verts.size(); i++ )
	{
		const unsigned char *p = l.p[LUMP_VERTEXES] + i * 12;
		verts[i] = vec_t3( F32( p ), F32( p + 4 ), F32( p + 8 ));
	}

	infos.resize( l.len[LUMP_TEXINFO] / 40 );
	for( size_t i = 0; i < infos.size(); i++ )
	{
		const unsigned char *p = l.p[LUMP_TEXINFO] + i * 40;
		for( int k = 0; k < 8; k++ ) infos[i].v[k / 4][k % 4] = F32( p + k * 4 );
		infos[i].tex = I32( p + 32 );
	}

	const size_t fs = big ? 28 : 20;
	faces.resize( l.len[LUMP_FACES] / fs );
	for( size_t i = 0; i < faces.size(); i++ )
	{
		const unsigned char *p = l.p[LUMP_FACES] + i * fs;
		face_t &f = faces[i];
		memset( &f, 0, sizeof( f ));
		f.plane = big ? I32( p ) : U16( p );
		f.edge = big ? I32( p + 8 ) : I32( p + 4 );
		f.edges = big ? I32( p + 12 ) : I16( p + 8 );
		f.texinfo = big ? I32( p + 16 ) : I16( p + 10 );
		f.light = p[fs - 8] == 255 ? -1 : I32( p + fs - 4 );
	}

	models.resize( l.len[LUMP_MODELS] / 64 );
	for( size_t i = 0; i < models.size(); i++ )
	{
		const unsigned char *p = l.p[LUMP_MODELS] + i * 64;
		model_t &m = models[i];
		m.mins = vec_t3( F32( p ), F32( p + 4 ), F32( p + 8 ));
		m.maxs = vec_t3( F32( p + 12 ), F32( p + 16 ), F32( p + 20 ));
		m.head = I32( p + 36 ); m.clip = I32( p + 48 ); // hull 3: ducked player
		m.face = I32( p + 56 ); m.faces = I32( p + 60 );
	}
	if( models.empty() || nodes.empty() || planes.empty() || leafs.empty( )) return false;

	const size_t tl = l.len[LUMP_TEXTURES];
	const unsigned char *t = l.p[LUMP_TEXTURES];
	const int count = tl >= 4 ? I32( t ) : 0;
	for( int i = 0; i < count && ( i + 2 ) * 4 <= (int)tl; i++ )
	{
		texture_t x;
		x.w = x.h = 64; x.data = x.pal = NULL;
		x.avg[0] = x.avg[1] = x.avg[2] = 128;
		const int ofs = I32( t + 4 + i * 4 );
		if( ofs > 0 && (size_t)ofs + 40 <= tl )
		{
			char name[17];
			memcpy( name, t + ofs, 16 ); name[16] = 0;
			x.name = name;
			TextureHeader( t + ofs, tl - ofs, x.w, x.h );
			if( I32( t + ofs + 24 ) > 0 ) SetTexture( x, t + ofs, tl - ofs );
		}
		x.water = !x.name.empty() && ( x.name[0] == '!' || x.name[0] == '*' );
		textures.push_back( x );
	}

	const char *s = (const char *)l.p[LUMP_ENTITIES], *end = s + l.len[LUMP_ENTITIES];
	std::string key, value;
	while(( s = NextToken( s, end, key )) != NULL )
	{
		if( key != "{" ) continue;
		entity_t e;
		while(( s = NextToken( s, end, key )) != NULL && key != "}" )
		{
			if(( s = NextToken( s, end, value )) == NULL ) break;
			e[key] = value;
		}
		ents.push_back( e );
		if( !s ) break;
	}
	return true;
}

int CMap::PointIn( bool clip, int num, const vec_t3 &p ) const
{
	const std::vector<node_t> &t = clip ? clips : nodes;
	for( int i = 0; num >= 0; i++ )
	{
		if( num >= (int)t.size() || i > MAX_DEPTH ) return C_SOLID;
		const node_t &n = t[num];
		if( n.plane < 0 || n.plane >= (int)planes.size( )) return C_SOLID;
		num = Child( clip, n.child[Dist( planes[n.plane], p ) < 0] );
	}
	return num;
}

int CMap::Contents( const model_t &m, bool clip, vec_t3 p ) const
{
	return PointIn( clip, clip ? m.clip : m.head, p - m.origin );
}

bool CMap::Rec( bool clip, int first, int num, float f1, float f2, const vec_t3 &a, const vec_t3 &b, trace_t &tr, int depth ) const
{
	if( num < 0 )
	{
		if( num != C_SOLID ) tr.allsolid = false;
		else tr.startsolid = true;
		return true;
	}
	const std::vector<node_t> &t = clip ? clips : nodes;
	if( num >= (int)t.size() || depth > MAX_DEPTH ) { tr.fraction = f1; return false; }
	const node_t &n = t[num];
	if( n.plane < 0 || n.plane >= (int)planes.size( )) { tr.fraction = f1; return false; }
	const plane_t &pl = planes[n.plane];
	const float t1 = Dist( pl, a ), t2 = Dist( pl, b );
	if( t1 >= 0 && t2 >= 0 ) return Rec( clip, first, Child( clip, n.child[0] ), f1, f2, a, b, tr, depth + 1 );
	if( t1 < 0 && t2 < 0 ) return Rec( clip, first, Child( clip, n.child[1] ), f1, f2, a, b, tr, depth + 1 );

	const float EPS = 0.03125f;
	float frac = ( t1 < 0 ? t1 + EPS : t1 - EPS ) / ( t1 - t2 );
	frac = std::max( 0.0f, std::min( 1.0f, frac ));
	float midf = f1 + ( f2 - f1 ) * frac;
	vec_t3 mid( a.x + ( b.x - a.x ) * frac, a.y + ( b.y - a.y ) * frac, a.z + ( b.z - a.z ) * frac );
	const int side = t1 < 0;

	if( !Rec( clip, first, Child( clip, n.child[side] ), f1, midf, a, mid, tr, depth + 1 )) return false;
	const int other = Child( clip, n.child[side ^ 1] );
	if( PointIn( clip, other, mid ) != C_SOLID ) return Rec( clip, first, other, midf, f2, mid, b, tr, depth + 1 );
	if( tr.allsolid ) return false;

	tr.nz = side ? -pl.n.z : pl.n.z;
	while( PointIn( clip, first, mid ) == C_SOLID )
	{
		frac -= 0.1f;
		if( frac < 0 ) break;
		midf = f1 + ( f2 - f1 ) * frac;
		mid = vec_t3( a.x + ( b.x - a.x ) * frac, a.y + ( b.y - a.y ) * frac, a.z + ( b.z - a.z ) * frac );
	}
	tr.fraction = midf;
	return false;
}

void CMap::Trace( const model_t &m, bool clip, vec_t3 a, vec_t3 b, trace_t &tr ) const
{
	tr.fraction = 1; tr.startsolid = false; tr.allsolid = true; tr.nz = 0;
	const int head = clip ? m.clip : m.head;
	Rec( clip, head, head, 0, 1, a - m.origin, b - m.origin, tr, 0 );
	if( tr.allsolid ) tr.fraction = 0;
}

bool CMap::DownRec( int num, float x, float y, float zt, float zb, down_t &out, int last, bool &wet, int depth ) const
{
	if( num < 0 )
	{
		if( num == C_SOLID ) { out.hit = true; out.z = zt; out.node = last; return true; }
		const bool now = num <= C_WATER && num >= C_LAVA;
		if( now && !wet && out.waterNode < 0 && last >= 0 ) { out.waterZ = zt; out.waterNode = last; }
		wet = now;
		return false;
	}
	if( num >= (int)nodes.size() || depth > MAX_DEPTH ) return false;
	const node_t &n = nodes[num];
	if( n.plane < 0 || n.plane >= (int)planes.size( )) return false;
	const plane_t &pl = planes[n.plane];
	const float dt = Dist( pl, vec_t3( x, y, zt )), db = Dist( pl, vec_t3( x, y, zb ));
	if( dt >= 0 && db >= 0 ) return DownRec( Child( false, n.child[0] ), x, y, zt, zb, out, last, wet, depth + 1 );
	if( dt < 0 && db < 0 ) return DownRec( Child( false, n.child[1] ), x, y, zt, zb, out, last, wet, depth + 1 );
	const int side = dt < 0;
	const float mid = zt + ( zb - zt ) * ( dt / ( dt - db ));
	if( DownRec( Child( false, n.child[side] ), x, y, zt, mid, out, last, wet, depth + 1 )) return true;
	return DownRec( Child( false, n.child[side ^ 1] ), x, y, mid, zb, out, num, wet, depth + 1 );
}

void CMap::Down( const model_t &m, float x, float y, float z0, float z1, down_t &out ) const
{
	out.hit = false; out.node = out.waterNode = -1; out.z = z1; out.waterZ = z1;
	bool wet = false;
	DownRec( m.head, x - m.origin.x, y - m.origin.y, z0 - m.origin.z, z1 - m.origin.z, out, -1, wet, 0 );
	out.z += m.origin.z; out.waterZ += m.origin.z;
}

bool CMap::Vertex( int surfedge, vec_t3 &v ) const
{
	if( surfedge < 0 || ( (size_t)surfedge + 1 ) * 4 > l.len[LUMP_SURFEDGES] ) return false;
	const int e = I32( l.p[LUMP_SURFEDGES] + (size_t)surfedge * 4 );
	const size_t es = l.big ? 8 : 4, i = (size_t)( e < 0 ? -(int64_t)e : e );
	if(( i + 1 ) * es > l.len[LUMP_EDGES] ) return false;
	const unsigned char *p = l.p[LUMP_EDGES] + i * es + ( e < 0 ? es / 2 : 0 );
	const unsigned n = l.big ? (unsigned)I32( p ) : (unsigned)U16( p );
	if( n >= verts.size( )) return false;
	v = verts[n];
	return true;
}

// size of the light picture of a face
void CMap::Prepare( face_t &f )
{
	f.ready = true;
	if( f.texinfo < 0 || f.texinfo >= (int)infos.size() || f.plane < 0 || f.plane >= (int)planes.size() || f.edges < 3 ) return;
	const texinfo_t &ti = infos[f.texinfo];
	float lo[2] = { 1e30f, 1e30f }, hi[2] = { -1e30f, -1e30f };
	for( int i = 0; i < f.edges; i++ )
	{
		vec_t3 v;
		if( !Vertex( f.edge + i, v )) return;
		for( int k = 0; k < 2; k++ )
		{
			const float s = v.x * ti.v[k][0] + v.y * ti.v[k][1] + v.z * ti.v[k][2] + ti.v[k][3];
			lo[k] = std::min( lo[k], s ); hi[k] = std::max( hi[k], s );
		}
	}
	for( int k = 0; k < 2; k++ )
	{
		if( !( fabsf( lo[k] ) < 1e8f && fabsf( hi[k] ) < 1e8f )) return;
		f.mins[k] = (int)floorf( lo[k] / 16 );
		f.size[k] = (int)ceilf( hi[k] / 16 ) - f.mins[k] + 1;
	}
	f.ok = true;
}

bool CMap::FaceColor( int node, const vec_t3 &p, float texel, float color[3], float light[3], bool &water )
{
	if( node < 0 || node >= (int)nodes.size( )) return false;
	const node_t &n = nodes[node];
	for( int i = n.face; i < n.face + n.faces && i >= 0 && i < (int)faces.size(); i++ )
	{
		face_t &f = faces[i];
		if( !f.ready ) Prepare( f );
		if( !f.ok ) continue;
		const texinfo_t &ti = infos[f.texinfo];
		if( ti.tex < 0 || ti.tex >= (int)textures.size( )) continue;
		float st[2];
		bool in = true;
		for( int k = 0; k < 2; k++ )
		{
			st[k] = p.x * ti.v[k][0] + p.y * ti.v[k][1] + p.z * ti.v[k][2] + ti.v[k][3];
			const float c = st[k] / 16 - f.mins[k];
			if( c < -0.1f || c > f.size[k] - 0.9f ) in = false;
		}
		if( !in ) continue;
		// inside of the outline, seen from above
		bool odd = false;
		vec_t3 a, b;
		if( !Vertex( f.edge + f.edges - 1, a )) continue;
		for( int k = 0; k < f.edges; k++, a = b )
		{
			if( !Vertex( f.edge + k, b )) break;
			if(( a.y > p.y ) != ( b.y > p.y ) && p.x < ( b.x - a.x ) * ( p.y - a.y ) / ( b.y - a.y ) + a.x ) odd = !odd;
		}
		if( !odd ) continue;

		const texture_t &t = textures[ti.tex];
		water = t.water;
		for( int k = 0; k < 3; k++ ) color[k] = t.avg[k];
		if( t.data )
		{
			// a texel of about the size of a pixel, half of the average: less noise
			const float scale = sqrtf( ti.v[0][0] * ti.v[0][0] + ti.v[0][1] * ti.v[0][1] + ti.v[0][2] * ti.v[0][2] ) * texel;
			const int mip = scale >= 6 ? 3 : scale >= 3 ? 2 : scale >= 1.5f ? 1 : 0;
			const int w = t.w >> mip, h = t.h >> mip;
			int u = (int)floorf( fmodf( st[0], (float)t.w )) >> mip, v = (int)floorf( fmodf( st[1], (float)t.h )) >> mip;
			u = (( u % w ) + w ) % w; v = (( v % h ) + h ) % h;
			const int c = t.data[t.off[mip] + v * w + u];
			if( c != 255 || t.name[0] != '{' )
				for( int k = 0; k < 3; k++ ) color[k] = color[k] * 0.45f + t.pal[c * 3 + k] * 0.55f;
		}

		light[0] = light[1] = light[2] = water ? 128.0f : 0.0f; // water has no light picture
		const int64_t bytes = (int64_t)f.size[0] * f.size[1] * 3;
		if( !water && f.light >= 0 && f.light + bytes <= (int64_t)l.len[LUMP_LIGHTING] )
		{
			const float x = std::max( 0.0f, st[0] / 16 - f.mins[0] ), y = std::max( 0.0f, st[1] / 16 - f.mins[1] );
			const int x0 = std::min( (int)x, f.size[0] - 1 ), y0 = std::min( (int)y, f.size[1] - 1 );
			const int x1 = std::min( x0 + 1, f.size[0] - 1 ), y1 = std::min( y0 + 1, f.size[1] - 1 );
			const float fx = std::min( 1.0f, x - x0 ), fy = std::min( 1.0f, y - y0 );
			const unsigned char *d = l.p[LUMP_LIGHTING] + f.light;
			for( int k = 0; k < 3; k++ )
				light[k] = ( d[( y0 * f.size[0] + x0 ) * 3 + k] * ( 1 - fx ) + d[( y0 * f.size[0] + x1 ) * 3 + k] * fx ) * ( 1 - fy )
					+ ( d[( y1 * f.size[0] + x0 ) * 3 + k] * ( 1 - fx ) + d[( y1 * f.size[0] + x1 ) * 3 + k] * fx ) * fy;
		}
		return true;
	}
	return false;
}

// ---------------------------------------------------------------------------
class CWalk
{
public:
	struct place_t { float x, y, z; int next; unsigned char kind; };
	enum { STAND, SLIDE, FLOAT }; // on a floor, on a steep slope, in water or on a ladder

	CWalk( CMap &map, const std::atomic<bool> &stop ) : m( map ), m_stop( stop ) {}

	CMap &m;
	std::vector<model_t> solid;  // solid entities
	std::vector<model_t> drawn;  // entities that can be a floor in the picture
	std::vector<model_t> water;  // func_water
	std::vector<model_t> climb;  // ladders, and the ways of lifts
	std::vector<place_t> places;
	std::vector<int> head;       // first place of every cell
	int sx, sy;
	float ox, oy;
	float bottom, top;

	bool Run();
	void Move( const vec_t3 &a, const vec_t3 &b, trace_t &tr ) const { Trace( true, a, b, tr ); }
	bool Clear( const vec_t3 &a, const vec_t3 &b ) const
	{
		trace_t tr;
		Trace( false, a, b, tr );
		return !tr.startsolid && tr.fraction >= 1;
	}
	int Cell( float x, float y ) const
	{
		const int cx = (int)floorf(( x - ox ) / CELL ), cy = (int)floorf(( y - oy ) / CELL );
		return cx < 0 || cy < 0 || cx >= sx || cy >= sy ? -1 : cy * sx + cx;
	}

private:
	const std::atomic<bool> &m_stop;
	enum { MAX_PLACES = 1500000 };

	void Entities( std::vector<vec_t3> &starts );
	void Trace( bool clip, const vec_t3 &a, const vec_t3 &b, trace_t &tr ) const;
	bool Add( const vec_t3 &p, int kind );
	bool Medium( const vec_t3 &p ) const;
	bool Land( const place_t &from, const vec_t3 &p, bool lower );
	bool Step( const place_t &from, float tx, float ty );
};

void CWalk::Trace( bool clip, const vec_t3 &a, const vec_t3 &b, trace_t &tr ) const
{
	m.Trace( m.models[0], clip, a, b, tr );
	const float hx = clip ? 17.0f : 1.0f, hz = clip ? 19.0f : 1.0f;
	for( size_t i = 0; i < solid.size(); i++ )
	{
		const model_t &s = solid[i];
		if( std::max( a.x, b.x ) < s.mins.x + s.origin.x - hx || std::min( a.x, b.x ) > s.maxs.x + s.origin.x + hx ) continue;
		if( std::max( a.y, b.y ) < s.mins.y + s.origin.y - hx || std::min( a.y, b.y ) > s.maxs.y + s.origin.y + hx ) continue;
		if( std::max( a.z, b.z ) < s.mins.z + s.origin.z - hz || std::min( a.z, b.z ) > s.maxs.z + s.origin.z + hz ) continue;
		trace_t t;
		m.Trace( s, clip, a, b, t );
		if( t.startsolid ) tr.startsolid = true;
		if( t.fraction < tr.fraction ) { tr.fraction = t.fraction; tr.nz = t.nz; }
	}
}

// in water or on a ladder: can go up
bool CWalk::Medium( const vec_t3 &p ) const
{
	const int c = m.Contents( m.models[0], false, vec_t3( p.x, p.y, p.z ));
	if( c <= C_WATER && c != -6 && c > -16 ) return true;
	for( int k = 0; k < 2; k++ )
	{
		const std::vector<model_t> &v = k ? climb : water;
		const float r = k ? 18.0f : 0.0f;
		for( size_t i = 0; i < v.size(); i++ )
			if( p.x > v[i].mins.x + v[i].origin.x - r && p.x < v[i].maxs.x + v[i].origin.x + r
				&& p.y > v[i].mins.y + v[i].origin.y - r && p.y < v[i].maxs.y + v[i].origin.y + r
				&& p.z > v[i].mins.z + v[i].origin.z - r && p.z < v[i].maxs.z + v[i].origin.z + r ) return true;
	}
	return false;
}

bool CWalk::Add( const vec_t3 &p, int kind )
{
	const int c = Cell( p.x, p.y );
	if( c < 0 || places.size() >= MAX_PLACES ) return false;
	for( int i = head[c]; i >= 0; i = places[i].next )
		if( fabsf( places[i].z - p.z ) < 12.0f && ( places[i].kind == STAND || places[i].kind == kind )) return true;
	place_t n;
	n.x = p.x; n.y = p.y; n.z = p.z; n.kind = (unsigned char)kind; n.next = head[c];
	head[c] = (int)places.size();
	places.push_back( n );
	return true;
}

// falls down from p; lower: only if this is below the place it came from
bool CWalk::Land( const place_t &from, const vec_t3 &p, bool lower )
{
	trace_t tr;
	Move( p, vec_t3( p.x, p.y, bottom ), tr );
	if( tr.startsolid ) return false;
	bool any = false;
	if( tr.fraction < 1 )
	{
		const float z = p.z + ( bottom - p.z ) * tr.fraction;
		const bool steep = tr.nz < 0.7f;
		if( !( steep || lower ) || z < from.z - 1 ) any = Add( vec_t3( p.x, p.y, z ), steep ? SLIDE : STAND );
	}
	if( Medium( p )) any |= Add( p, FLOAT );
	return any;
}

bool CWalk::Step( const place_t &from, float tx, float ty )
{
	// walk, step up, jump, jump and duck
	static const float up[4] = { 0, 18, 45, 60 };
	const vec_t3 p( from.x, from.y, from.z );
	for( int i = 0; i < ( from.kind == SLIDE ? 1 : 4 ); i++ )
	{
		trace_t tr;
		const vec_t3 a( p.x, p.y, p.z + up[i] ), b( tx, ty, p.z + up[i] );
		if( i )
		{
			Move( p, a, tr );
			if( tr.startsolid || tr.fraction < 1 ) return false;
		}
		Move( a, b, tr );
		if( tr.startsolid || tr.fraction < 1 ) continue;
		return Land( from, b, from.kind == SLIDE ); // free, but maybe a slope that is too steep
	}
	return false;
}

void CWalk::Entities( std::vector<vec_t3> &starts )
{
	std::vector<vec_t3> other;
	for( size_t i = 0; i < m.ents.size(); i++ )
	{
		entity_t &e = m.ents[i];
		const std::string &c = e["classname"];
		vec_t3 org;
		sscanf( e["origin"].c_str(), "%f %f %f", &org.x, &org.y, &org.z );
		const std::string &mdl = e["model"];
		if( mdl.size() > 1 && mdl[0] == '*' )
		{
			const int n = atoi( mdl.c_str() + 1 );
			if( n < 1 || n >= (int)m.models.size( )) continue;
			model_t b = m.models[n];
			b.origin = org;
			const int flags = atoi( e["spawnflags"].c_str( ));
			const bool hidden = atoi( e["rendermode"].c_str( )) != 0 && atoi( e["renderamt"].c_str( )) < 30;
			if( c == "func_wall" || c == "func_conveyor" || ( c == "func_wall_toggle" && !( flags & 1 )))
			{
				solid.push_back( b );
				if( !hidden ) drawn.push_back( b );
			}
			else if( c == "func_illusionary" || c == "func_breakable" || c == "func_pushable" )
			{
				if( !hidden ) drawn.push_back( b );
			}
			else if( c == "func_water" )
			{
				water.push_back( b );
				drawn.push_back( b );
			}
			else if( c == "func_ladder" ) climb.push_back( b );
			else if( c == "func_plat" || c == "func_door" )
			{
				float pitch = 0, yaw = 0;
				sscanf( e["angles"].c_str(), "%f %f", &pitch, &yaw );
				const float angle = (float)atof( e["angle"].c_str( ));
				const bool lift = c == "func_plat" || angle == -1 || angle == -2 || fabsf( fabsf( pitch ) - 90 ) < 1;
				const float move = c == "func_plat" ? (float)fabs( atof( e["height"].c_str( ))) : b.maxs.z - b.mins.z;
				// a flat one that goes up or down carries players
				if( lift && b.maxs.x - b.mins.x > 40 && b.maxs.y - b.mins.y > 40 )
				{
					b.mins.z -= move; b.maxs.z += move;
					climb.push_back( b );
				}
			}
			continue;
		}
		if( e["origin"].empty( )) continue;
		org.z += 2;
		if( c == "info_player_start" || c == "info_player_deathmatch" || c == "info_vip_start" ) starts.push_back( org );
		else if( c == "info_teleport_destination" || c == "hostage_entity" || c == "monster_scientist"
			|| c == "armoury_entity" || c == "info_bomb_target" || c == "info_hostage_rescue" ) other.push_back( org );
	}
	starts.insert( starts.end(), other.begin(), other.end( ));
}

bool CWalk::Run()
{
	const model_t &w = m.models[0];
	ox = floorf( w.mins.x / CELL ) * CELL - CELL; oy = floorf( w.mins.y / CELL ) * CELL - CELL;
	const float ex = w.maxs.x - ox, ey = w.maxs.y - oy;
	if( !( ex > 0 && ey > 0 && ex < 70000 && ey < 70000 )) return false;
	sx = (int)( ex / CELL ) + 2; sy = (int)( ey / CELL ) + 2;
	bottom = w.mins.z - 64; top = w.maxs.z + 64;
	head.assign( (size_t)sx * sy, -1 );

	std::vector<vec_t3> starts;
	Entities( starts );
	for( size_t i = 0; i < starts.size(); i++ )
	{
		// a start may touch the floor or a wall a little
		static const float lift[4] = { 0, 18, -16, 36 };
		for( int k = 0; k < 4; k++ )
		{
			vec_t3 p = starts[i];
			p.z += lift[k];
			trace_t tr;
			Move( p, vec_t3( p.x, p.y, bottom ), tr );
			if( tr.startsolid || tr.fraction >= 1 ) continue;
			Add( vec_t3( p.x, p.y, p.z + ( bottom - p.z ) * tr.fraction ), STAND );
			break;
		}
	}

	static const int side[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
	static const float slip[4] = { -4, 4, -7, 7 };
	for( size_t i = 0; i < places.size(); i++ )
	{
		if( !( i & 255 ) && m_stop ) return false;
		const place_t p = places[i];
		const float mx = ox + ( floorf(( p.x - ox ) / CELL ) + 0.5f ) * CELL, my = oy + ( floorf(( p.y - oy ) / CELL ) + 0.5f ) * CELL;

		if( p.kind == FLOAT || Medium( vec_t3( p.x, p.y, p.z )))
		{
			trace_t tr;
			const vec_t3 a( p.x, p.y, p.z ), b( p.x, p.y, p.z + 24 );
			Move( a, b, tr );
			if( !tr.startsolid && tr.fraction >= 1 ) Add( b, Medium( b ) ? (int)FLOAT : (int)SLIDE );
		}

		for( int d = 0; d < 4; d++ )
		{
			const float tx = mx + side[d][0] * CELL, ty = my + side[d][1] * CELL;
			// into the middle of the next cell; at walls also beside of it, for narrow ways
			bool ok = Step( p, tx, ty ) || Step( p, side[d][0] ? tx : p.x, side[d][1] ? ty : p.y );
			for( int k = 0; k < 4 && !ok; k++ )
				ok = Step( p, side[d][0] ? tx : mx + slip[k], side[d][1] ? ty : my + slip[k] );

			// jump over a gap
			if( p.kind != STAND ) continue;
			const vec_t3 a( p.x, p.y, p.z + 45 ), near_( p.x + side[d][0] * 32.0f, p.y + side[d][1] * 32.0f, p.z );
			trace_t tr;
			Move( vec_t3( p.x, p.y, p.z ), near_, tr );
			if( tr.fraction < 1 ) continue;
			Move( near_, vec_t3( near_.x, near_.y, p.z - 48 ), tr );
			if( tr.fraction < 1 ) continue;
			Move( vec_t3( p.x, p.y, p.z ), a, tr );
			if( tr.fraction < 1 ) continue;
			for( float len = 64; len <= 160; len += 32 )
			{
				const vec_t3 b( p.x + side[d][0] * len, p.y + side[d][1] * len, p.z + 45 );
				Move( a, b, tr );
				if( tr.startsolid || tr.fraction < 1 ) break;
				Move( b, vec_t3( b.x, b.y, p.z - 48 ), tr );
				if( tr.fraction >= 1 || tr.nz < 0.7f ) continue;
				Add( vec_t3( b.x, b.y, b.z - 93 * tr.fraction ), STAND );
				break;
			}
		}
	}
	return !places.empty();
}

} // namespace

// ---------------------------------------------------------------------------
void CBspMinimap::ExternalTextures( const unsigned char *bsp, size_t len, std::vector<std::string> &names )
{
	lumps_t l;
	names.clear();
	if( !l.Read( bsp, len ) || l.len[LUMP_TEXTURES] < 4 ) return;
	const unsigned char *t = l.p[LUMP_TEXTURES];
	const size_t tl = l.len[LUMP_TEXTURES];
	const int count = I32( t );
	for( int i = 0; i < count && ( (size_t)i + 2 ) * 4 <= tl; i++ )
	{
		const int ofs = I32( t + 4 + i * 4 );
		if( ofs <= 0 || (size_t)ofs + 40 > tl || I32( t + ofs + 24 ) > 0 ) continue;
		char name[17];
		memcpy( name, t + ofs, 16 ); name[16] = 0;
		if( name[0] ) names.push_back( name );
	}
}

unsigned CBspMinimap::Checksum( const unsigned char *bsp, size_t len )
{
	unsigned h = 2166136261u ^ (unsigned)len;
	for( size_t i = 0; i + 4 <= len; i += 4 )
	{
		unsigned v;
		memcpy( &v, bsp + i, 4 );
		h = ( h ^ v ) * 16777619u;
		h ^= h >> 15;
	}
	return h;
}

void CBspMinimap::AddTexture( const std::string &name, const unsigned char *miptex, size_t len )
{
	m_Wad.push_back( std::make_pair( name, std::vector<unsigned char>( miptex, miptex + len )));
}

bool CBspMinimap::Make( const unsigned char *bsp, size_t len )
{
	const int W = WIDTH, H = HEIGHT;
	enum { EMPTY, FLOOR, ROOF, WALL };

	CMap map;
	if( !map.Load( bsp, len )) return false;
	for( size_t i = 0; i < map.textures.size(); i++ )
		for( size_t k = 0; k < m_Wad.size() && !map.textures[i].data; k++ )
			if( map.textures[i].name == m_Wad[k].first && !m_Wad[k].second.empty( ))
				map.SetTexture( map.textures[i], &m_Wad[k].second[0], m_Wad[k].second.size( ));

	CWalk walk( map, m_bStop );
	if( !walk.Run( )) return false;

	// highest place of every cell, and what the picture has to show
	std::vector<int> top( walk.head.size(), -1 );
	float lo[2] = { 1e30f, 1e30f }, hi[2] = { -1e30f, -1e30f };
	for( size_t c = 0; c < top.size(); c++ )
		for( int i = walk.head[c]; i >= 0; i = walk.places[i].next )
		{
			const CWalk::place_t &p = walk.places[i];
			lo[0] = std::min( lo[0], p.x ); hi[0] = std::max( hi[0], p.x );
			lo[1] = std::min( lo[1], p.y ); hi[1] = std::max( hi[1], p.y );
			if( p.kind == CWalk::STAND || p.kind == CWalk::SLIDE || walk.places[i].next < 0 )
				if( top[c] < 0 || p.z > walk.places[top[c]].z ) top[c] = i;
		}

	const float border = 160;
	const float ex = std::max( 512.0f, hi[0] - lo[0] + border * 2 ), ey = std::max( 512.0f, hi[1] - lo[1] + border * 2 );
	m_flOrigin[0] = floorf(( lo[0] + hi[0] ) * 0.5f ); m_flOrigin[1] = floorf(( lo[1] + hi[1] ) * 0.5f );
	// the picture covers 8192 x 6144 units at zoom 1; rotated: x of the map goes to the right
	m_bRotated = ex >= ey;
	m_flZoom = m_bRotated ? std::min( 8192.0f / ex, 6144.0f / ey ) : std::min( 8192.0f / ey, 6144.0f / ex );
	m_flZoom = floorf( std::min( m_flZoom, 8.0f ) * 1000.0f ) / 1000.0f;
	if( m_flZoom < 0.05f ) return false;
	const float step = 8.0f / m_flZoom; // units per pixel

	std::vector<unsigned char> kind( W * H, (unsigned char)EMPTY ), color( W * H * 3, 0 ), light( W * H * 3, 0 );
	std::vector<float> height( W * H, 0.0f );
	const int reach = 2;
	for( int j = 0; j < H; j++ )
	{
		if( m_bStop ) return false;
		for( int i = 0; i < W; i++ )
		{
			const float px = ( i + 0.5f - W / 2 ) * step, py = ( j + 0.5f - H / 2 ) * step;
			const float x = m_flOrigin[0] + ( m_bRotated ? px : -py ), y = m_flOrigin[1] + ( m_bRotated ? -py : -px );
			const int at = j * W + i;

			// where can a player see this place from
			float start = -1e30f;
			const int cx = (int)floorf(( x - walk.ox ) / CELL ), cy = (int)floorf(( y - walk.oy ) / CELL );
			float best = 1e30f;
			for( int b = std::max( 0, cy - reach ); b <= std::min( walk.sy - 1, cy + reach ); b++ )
				for( int a = std::max( 0, cx - reach ); a <= std::min( walk.sx - 1, cx + reach ); a++ )
				{
					const int n = top[b * walk.sx + a];
					if( n < 0 ) continue;
					const CWalk::place_t &p = walk.places[n];
					const float d = std::max( fabsf( p.x - x ), fabsf( p.y - y ));
					if( d <= 16 && p.z > start ) { start = p.z; best = 0; } // the body of the player is here
				}
			if( best > 0 )
			{
				float skip = 1e30f;
				for( int tries = 0; tries < 4 && start < -1e29f; tries++ )
				{
					int found = -1;
					float dist = 32;
					for( int b = std::max( 0, cy - reach ); b <= std::min( walk.sy - 1, cy + reach ); b++ )
						for( int a = std::max( 0, cx - reach ); a <= std::min( walk.sx - 1, cx + reach ); a++ )
						{
							const int n = top[b * walk.sx + a];
							if( n < 0 ) continue;
							const CWalk::place_t &p = walk.places[n];
							const float d = std::max( fabsf( p.x - x ), fabsf( p.y - y )) + ( a + b * 8 ) * 0.0001f;
							if( d < dist && ( tries == 0 || d > skip )) { dist = d; found = n; }
						}
					if( found < 0 ) break;
					skip = dist;
					const CWalk::place_t &p = walk.places[found];
					if( walk.Clear( vec_t3( p.x, p.y, p.z + 14 ), vec_t3( x, y, p.z + 14 ))) start = p.z;
				}
			}

			const bool floor_ = start > -1e29f;
			float from = floor_ ? start + 14 : walk.top;
			if( !floor_ )
			{
				// from above: down to the first free space, then on to the first solid thing
				const model_t &w = map.models[0];
				from = -1e30f;
				for( float z = w.maxs.z - 1; z > w.mins.z; z -= 32 )
					if( map.Contents( w, false, vec_t3( x, y, z )) != C_SOLID ) { from = z; break; }
				if( from < -1e29f ) continue;
			}

			CMap::down_t hit, h2;
			map.Down( map.models[0], x, y, from, walk.bottom, hit );
			vec_t3 org;
			for( size_t k = 0; k < walk.drawn.size(); k++ )
			{
				const model_t &e = walk.drawn[k];
				if( x < e.mins.x + e.origin.x || x > e.maxs.x + e.origin.x || y < e.mins.y + e.origin.y || y > e.maxs.y + e.origin.y ) continue;
				if( e.mins.z + e.origin.z > from || e.maxs.z + e.origin.z < hit.z - 1 ) continue;
				map.Down( e, x, y, from, walk.bottom, h2 );
				if( h2.waterNode >= 0 && hit.waterNode < 0 && h2.waterZ > hit.z ) { hit.waterNode = h2.waterNode; hit.waterZ = h2.waterZ; }
				if( h2.hit && h2.node >= 0 && h2.z > hit.z - 0.1f ) { hit.hit = true; hit.z = h2.z; hit.node = h2.node; org = e.origin; }
			}
			float col[3] = { 110, 110, 110 }, lit[3] = { 100, 100, 100 };
			bool liquid = false;
			const bool face = hit.hit && map.FaceColor( hit.node, vec_t3( x - org.x, y - org.y, hit.z - org.z ), step, col, lit, liquid );
			if( hit.waterNode >= 0 && hit.waterZ > hit.z )
			{
				float wc[3] = { 60, 90, 110 }, wl[3];
				map.FaceColor( hit.waterNode, vec_t3( x, y, hit.waterZ ), step, wc, wl, liquid );
				for( int k = 0; k < 3; k++ ) { col[k] = col[k] * 0.3f + wc[k] * 0.7f; lit[k] = lit[k] * 0.4f + 128 * 0.6f; }
				hit.z = hit.waterZ;
			}
			else if( !hit.hit || ( !floor_ && !face )) continue; // open sky below, or a hidden side

			kind[at] = floor_ ? FLOOR : ROOF;
			height[at] = hit.z;
			for( int k = 0; k < 3; k++ )
			{
				color[at * 3 + k] = (unsigned char)std::min( 255.0f, col[k] );
				light[at * 3 + k] = (unsigned char)std::min( 255.0f, lit[k] );
			}
		}
	}

	// walls around the floors
	const int thick = std::max( 2, std::min( 8, (int)( 24 / step )));
	std::vector<unsigned char> near_( W * H, 0 );
	for( int pass = 0; pass < 2; pass++ ) // left-right, then up-down
	{
		const std::vector<unsigned char> old = near_;
		for( int j = 0; j < H; j++ ) for( int i = 0; i < W; i++ )
			for( int d = -thick; d <= thick && !near_[j * W + i]; d++ )
			{
				const int a = pass ? i : i + d, b = pass ? j + d : j;
				if( a < 0 || b < 0 || a >= W || b >= H ) continue;
				if( pass ? old[b * W + a] : kind[b * W + a] == FLOOR ) near_[j * W + i] = 1;
			}
	}
	for( int i = 0; i < W * H; i++ ) if( near_[i] && kind[i] == EMPTY ) kind[i] = WALL;

	// dark and bright maps: the floors get about the same brightness
	double sum = 0;
	int floors = 0;
	std::vector<int> histogram( 256, 0 );
	for( int i = 0; i < W * H; i++ )
		if( kind[i] == FLOOR )
		{
			const int v = ( light[i * 3] * 3 + light[i * 3 + 1] * 6 + light[i * 3 + 2] ) / 10;
			histogram[v]++; sum += v; floors++;
		}
	if( floors < 50 ) return false;
	const float mean = std::max( 6.0f, (float)( sum / floors ));
	std::vector<float> work( W * H * 3, 0.0f );
	double bright = 0;
	for( int i = 0; i < W * H; i++ )
	{
		if( kind[i] != FLOOR && kind[i] != ROOF ) continue;
		const float lum = std::max( 1.0f, ( light[i * 3] * 3 + light[i * 3 + 1] * 6 + light[i * 3 + 2] ) / 10.0f );
		const float f = std::max( 0.55f, std::min( 1.5f, powf( lum / mean, 0.5f )));
		for( int k = 0; k < 3; k++ )
		{
			const float tint = 0.6f + 0.4f * std::min( 1.6f, ( light[i * 3 + k] + 1 ) / lum ); // color of the light
			work[i * 3 + k] = color[i * 3 + k] * f * tint;
		}
		if( kind[i] == FLOOR ) bright += ( work[i * 3] * 3 + work[i * 3 + 1] * 6 + work[i * 3 + 2] ) / 10;
	}
	const float gain = std::max( 0.7f, std::min( 3.0f, 125.0f / std::max( 1.0f, (float)( bright / floors ))));

	std::vector<unsigned char> rgba( W * H * 4, 0 );
	for( int j = 0; j < H; j++ ) for( int i = 0; i < W; i++ )
	{
		const int at = j * W + i;
		if( kind[at] == EMPTY ) continue;
		float c[3] = { 38, 38, 42 };
		if( kind[at] != WALL )
		{
			for( int k = 0; k < 3; k++ ) c[k] = work[at * 3 + k] * gain;
			bool edge = false;
			for( int k = 0; k < 4 && kind[at] == FLOOR; k++ )
			{
				const int a = i + ( k == 0 ) - ( k == 1 ), b = j + ( k == 2 ) - ( k == 3 );
				if( a < 0 || b < 0 || a >= W || b >= H ) continue;
				const int o = b * W + a;
				if( kind[o] != FLOOR || height[at] - height[o] > 36 + step * 1.2f ) edge = true;
			}
			if( kind[at] == ROOF )
			{
				const float gray = ( c[0] + c[1] + c[2] ) / 3;
				for( int k = 0; k < 3; k++ ) c[k] = ( c[k] * 0.5f + gray * 0.5f ) * 0.36f + 10;
			}
			else if( edge ) c[0] = c[1] = c[2] = 20;
		}
		for( int k = 0; k < 3; k++ ) rgba[at * 4 + k] = (unsigned char)std::max( 0.0f, std::min( 228.0f, c[k] )); // 232: pure green is empty
		rgba[at * 4 + 3] = 255;
	}
	if( m_bStop ) return false;
	WriteBmp( rgba );
	return true;
}

// 255 colors that fit the picture (median cut), number 255 = empty
void CBspMinimap::WriteBmp( const std::vector<unsigned char> &rgba )
{
	const int W = WIDTH, H = HEIGHT;
	struct bin_t { int n; unsigned char c[3]; };
	struct box_t { int a, b, n, side, size; };
	std::vector<int> count( 32768, 0 );
	for( int i = 0; i < W * H; i++ )
		if( rgba[i * 4 + 3] ) count[( rgba[i * 4] >> 3 << 10 ) | ( rgba[i * 4 + 1] >> 3 << 5 ) | ( rgba[i * 4 + 2] >> 3 )]++;
	std::vector<bin_t> bins;
	for( int i = 0; i < 32768; i++ )
	{
		if( !count[i] ) continue;
		bin_t b;
		b.n = count[i]; b.c[0] = (unsigned char)( i >> 10 ); b.c[1] = ( i >> 5 ) & 31; b.c[2] = i & 31;
		bins.push_back( b );
	}
	struct measure
	{
		static void Box( const std::vector<bin_t> &bins, box_t &x )
		{
			int lo[3] = { 99, 99, 99 }, hi[3] = { 0, 0, 0 };
			x.n = 0;
			for( int i = x.a; i < x.b; i++ )
			{
				x.n += bins[i].n;
				for( int k = 0; k < 3; k++ ) { lo[k] = std::min( lo[k], (int)bins[i].c[k] ); hi[k] = std::max( hi[k], (int)bins[i].c[k] ); }
			}
			x.side = 0;
			for( int k = 1; k < 3; k++ ) if( hi[k] - lo[k] > hi[x.side] - lo[x.side] ) x.side = k;
			x.size = hi[x.side] - lo[x.side];
		}
	};
	std::vector<box_t> boxes;
	if( !bins.empty( ))
	{
		box_t all;
		all.a = 0; all.b = (int)bins.size();
		measure::Box( bins, all );
		boxes.push_back( all );
	}
	while( !boxes.empty() && boxes.size() < 255 )
	{
		int pick = -1;
		double most = 0;
		for( size_t i = 0; i < boxes.size(); i++ )
		{
			const double v = sqrt( (double)boxes[i].n ) * boxes[i].size;
			if( boxes[i].b - boxes[i].a > 1 && v > most ) { most = v; pick = (int)i; }
		}
		if( pick < 0 ) break;
		box_t x = boxes[pick], y = x;
		const int s = x.side;
		std::sort( bins.begin() + x.a, bins.begin() + x.b, [s]( const bin_t &p, const bin_t &q ) { return p.c[s] < q.c[s]; } );
		int half = 0, cut = x.a;
		while( cut < x.b - 1 && ( half < x.n / 2 || cut == x.a )) half += bins[cut++].n;
		x.b = y.a = cut;
		measure::Box( bins, x ); measure::Box( bins, y );
		boxes[pick] = x;
		boxes.push_back( y );
	}

	unsigned char pal[256][4]; // b g r 0
	memset( pal, 0, sizeof( pal ));
	std::vector<unsigned char> number( 32768, 0 );
	for( size_t i = 0; i < boxes.size(); i++ )
	{
		double sum[3] = { 0, 0, 0 };
		for( int b = boxes[i].a; b < boxes[i].b; b++ )
		{
			for( int k = 0; k < 3; k++ ) sum[k] += (double)( bins[b].c[k] * 8 + 4 ) * bins[b].n;
			number[( bins[b].c[0] << 10 ) | ( bins[b].c[1] << 5 ) | bins[b].c[2]] = (unsigned char)i;
		}
		for( int k = 0; k < 3; k++ ) pal[i][2 - k] = (unsigned char)( sum[k] / std::max( 1, boxes[i].n ));
	}
	pal[255][1] = 255;

	const int head = 14 + 40 + 1024;
	m_Bmp.assign( head + W * H, 0 );
	unsigned char *o = &m_Bmp[0];
	const struct { int at, v; } fields[] = { { 2, head + W * H }, { 10, head }, { 14, 40 }, { 18, W }, { 22, H }, { 34, W * H }, { 46, 256 } };
	o[0] = 'B'; o[1] = 'M'; o[26] = 1; o[28] = 8;
	for( size_t i = 0; i < sizeof( fields ) / sizeof( fields[0] ); i++ )
		for( int k = 0; k < 4; k++ ) o[fields[i].at + k] = (unsigned char)( fields[i].v >> ( k * 8 ));
	memcpy( o + 54, pal, 1024 );
	for( int j = 0; j < H; j++ ) for( int i = 0; i < W; i++ ) // rows from below
	{
		const unsigned char *c = &rgba[( j * W + i ) * 4];
		o[head + ( H - 1 - j ) * W + i] = c[3] ? number[( c[0] >> 3 << 10 ) | ( c[1] >> 3 << 5 ) | ( c[2] >> 3 )] : 255;
	}
}
