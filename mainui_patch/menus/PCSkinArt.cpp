/*
PCSkinArt.cpp -- [cs16-gunskin] pictures of the gun skin designer: reads .bmp .tga .png,
writes .png (.tga for the engine), draws the built in stickers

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

#define ART 256
#define PIC_MAX 2048

// ---------------------------------------------------------------------------
// files
// ---------------------------------------------------------------------------
static unsigned int U16( const skByte *p ) { return p[0] | p[1] << 8; }
static unsigned int U32( const skByte *p ) { return U16( p ) | U16( p + 2 ) << 16; }
static unsigned int B32( const skByte *p ) { return (unsigned int)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }

static bool Alloc( skPic_t &o, int w, int h )
{
	if( w <= 0 || h <= 0 || w > PIC_MAX || h > PIC_MAX ) return false;
	o.w = w;
	o.h = h;
	o.rgba.assign( (size_t)w * h * 4, 255 );
	return true;
}

static bool DecodeBMP( const skByte *d, int size, skPic_t &o )
{
	if( size < 54 ) return false;
	const unsigned int start = U32( d + 10 ), head = U32( d + 14 );
	const int w = (int)U32( d + 18 ), hh = (int)U32( d + 22 ), bits = U16( d + 28 );
	const bool top = hh < 0;
	if( hh < -PIC_MAX || head > (unsigned int)size || ( U32( d + 30 ) != 0 && U32( d + 30 ) != 3 ) || ( bits != 8 && bits != 24 && bits != 32 )) return false;
	const int h = top ? -hh : hh;
	if( !Alloc( o, w, h )) return false;
	const size_t row = (( (size_t)w * bits + 31 ) / 32 ) * 4;
	if( start > (unsigned int)size || row * h > (size_t)size - start ) return false;
	const size_t pal = 14 + head;
	if( bits == 8 && pal > start ) return false;
	const size_t colors = bits == 8 ? ( start - pal ) / 4 : 0;
	for( int y = 0; y < h; y++ )
	{
		const skByte *s = d + start + row * ( top ? y : h - 1 - y );
		skByte *t = &o.rgba[(size_t)y * w * 4];
		for( int x = 0; x < w; x++, t += 4 )
		{
			const skByte *c;
			if( bits == 8 )
			{
				if( s[x] >= colors ) continue;
				c = d + pal + s[x] * 4;
			}
			else c = s + x * ( bits / 8 );
			t[0] = c[2]; t[1] = c[1]; t[2] = c[0];
		}
	}
	return true;
}

static bool DecodeTGA( const skByte *d, int size, skPic_t &o )
{
	if( size < 18 ) return false;
	const int type = d[2], bits = d[16], w = U16( d + 12 ), h = U16( d + 14 );
	const int bpp = bits / 8, kind = type & 7;
	if( type & ~0xB || ( kind != 1 && kind != 2 && kind != 3 )) return false;
	if( !( kind == 2 && ( bits == 24 || bits == 32 )) && !( kind != 2 && bits == 8 )) return false;
	const int palBytes = d[7] / 8, palCount = U16( d + 5 ), palFirst = U16( d + 3 );
	if( kind == 1 && palBytes != 3 && palBytes != 4 ) return false;
	size_t p = 18 + d[0];
	const size_t pal = p;
	if( d[1] ) p += (size_t)palCount * (( d[7] + 7 ) / 8 );
	if( p > (size_t)size || !Alloc( o, w, h )) return false;
	const bool top = ( d[17] & 0x20 ) != 0;
	int run = 0;
	bool same = false;
	const skByte *px = NULL;
	for( int y = 0; y < h; y++ )
	{
		skByte *t = &o.rgba[(size_t)( top ? y : h - 1 - y ) * w * 4];
		for( int x = 0; x < w; x++, t += 4 )
		{
			if( type & 8 )
			{
				if( !run )
				{
					if( p >= (size_t)size ) return false;
					run = ( d[p] & 127 ) + 1;
					same = d[p++] > 127;
					px = NULL;
				}
				run--;
			}
			if( !( type & 8 ) || !same || !px )
			{
				if( p + bpp > (size_t)size ) return false;
				px = d + p;
				p += bpp;
			}
			const skByte *c = px;
			if( kind == 3 ) { t[0] = t[1] = t[2] = c[0]; continue; }
			int n = bpp;
			if( kind == 1 )
			{
				const int i = c[0] - palFirst;
				if( i < 0 || i >= palCount ) continue;
				c = d + pal + i * palBytes;
				n = palBytes;
			}
			t[0] = c[2]; t[1] = c[1]; t[2] = c[0];
			if( n == 4 ) t[3] = c[3];
		}
	}
	return true;
}

// ---- the small part of zlib that a .png needs ----
struct bits_t
{
	const skByte *d;
	size_t size, at;
	unsigned int buf;
	int have;
	bool bad;
	int Get( int n )
	{
		while( have < n )
		{
			if( at >= size ) { bad = true; return 0; }
			buf |= (unsigned int)d[at++] << have;
			have += 8;
		}
		const int v = buf & (( 1u << n ) - 1 );
		buf >>= n;
		have -= n;
		return v;
	}
};

struct huff_t
{
	short count[16], symbol[288];
	void Make( const skByte *len, int n )
	{
		short ofs[16];
		memset( count, 0, sizeof( count ));
		for( int i = 0; i < n; i++ ) count[len[i]]++;
		count[0] = 0;
		ofs[1] = 0;
		for( int i = 1; i < 15; i++ ) ofs[i + 1] = ofs[i] + count[i];
		for( int i = 0; i < n; i++ ) if( len[i] ) symbol[ofs[len[i]]++] = (short)i;
	}
	int Read( bits_t &b ) const
	{
		int code = 0, first = 0, index = 0;
		for( int i = 1; i <= 15; i++ )
		{
			code |= b.Get( 1 );
			if( b.bad ) return -1;
			if( code - count[i] < first ) return symbol[index + code - first];
			index += count[i];
			first = ( first + count[i] ) << 1;
			code <<= 1;
		}
		b.bad = true;
		return -1;
	}
};

static bool Inflate( const std::vector<skByte> &in, std::vector<skByte> &out, size_t want )
{
	static const short lbase[] = { 3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258 };
	static const short lext[] = { 0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0 };
	static const short dbase[] = { 1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577 };
	static const short dext[] = { 0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13 };
	static const skByte order[] = { 16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15 };
	if( in.size() < 3 ) return false;
	bits_t b = { &in[0], in.size(), 2, 0, 0, false };
	out.reserve( want );
	for( bool last = false; !last && !b.bad && out.size() < want; )
	{
		last = b.Get( 1 ) != 0;
		const int kind = b.Get( 2 );
		if( kind == 0 )
		{
			b.buf = 0;
			b.have = 0;
			if( b.at + 4 > b.size ) return false;
			const size_t n = U16( b.d + b.at );
			b.at += 4;
			if( n > b.size - b.at || out.size() + n > want ) return false;
			out.insert( out.end(), b.d + b.at, b.d + b.at + n );
			b.at += n;
			continue;
		}
		if( kind == 3 ) return false;
		skByte len[320];
		int nl = 288, nd = 30;
		memset( len, 0, sizeof( len ));
		if( kind == 1 )
		{
			for( int i = 0; i < 288; i++ ) len[i] = i < 144 ? 8 : ( i < 256 ? 9 : ( i < 280 ? 7 : 8 ));
			for( int i = 0; i < 30; i++ ) len[288 + i] = 5;
		}
		else
		{
			nl = b.Get( 5 ) + 257;
			nd = b.Get( 5 ) + 1;
			const int nc = b.Get( 4 ) + 4;
			if( nl > 286 || nd > 30 ) return false;
			skByte cl[19];
			memset( cl, 0, sizeof( cl ));
			for( int i = 0; i < nc; i++ ) cl[order[i]] = (skByte)b.Get( 3 );
			huff_t h;
			h.Make( cl, 19 );
			for( int i = 0; i < nl + nd; )
			{
				const int s = h.Read( b );
				if( s < 0 ) return false;
				if( s < 16 ) { len[i++] = (skByte)s; continue; }
				if( s == 16 && !i ) return false;
				const skByte v = s == 16 ? len[i - 1] : 0;
				int n = s == 16 ? 3 + b.Get( 2 ) : ( s == 17 ? 3 + b.Get( 3 ) : 11 + b.Get( 7 ));
				if( i + n > nl + nd ) return false;
				while( n-- ) len[i++] = v;
			}
		}
		huff_t hl, hd;
		hl.Make( len, nl );
		hd.Make( len + nl, nd );
		while( out.size() < want )
		{
			int s = hl.Read( b );
			if( s < 0 ) return false;
			if( s < 256 ) { out.push_back( (skByte)s ); continue; }
			if( s == 256 ) break;
			s -= 257;
			if( s >= 29 ) return false;
			int n = lbase[s] + b.Get( lext[s] );
			const int ds = hd.Read( b );
			if( ds < 0 || ds >= 30 ) return false;
			const size_t dist = dbase[ds] + b.Get( dext[ds] );
			if( dist > out.size() || b.bad ) return false;
			while( n-- && out.size() < want ) out.push_back( out[out.size() - dist] );
		}
	}
	return out.size() == want;
}

static bool DecodePNG( const skByte *d, int size, skPic_t &o )
{
	std::vector<skByte> z, raw;
	const skByte *pal = NULL, *trns = NULL;
	int palN = 0, trnsN = 0, w = 0, h = 0, bits = 0, kind = 0;
	for( int p = 8; p + 12 <= size; )
	{
		const unsigned int n = B32( d + p );
		const skByte *t = d + p + 4, *c = d + p + 8;
		if( n > (unsigned int)( size - p - 12 )) return false;
		if( !memcmp( t, "IHDR", 4 ) && n >= 13 )
		{
			w = (int)B32( c );
			h = (int)B32( c + 4 );
			bits = c[8];
			kind = c[9];
			if( c[12] ) return false; // interlaced
		}
		else if( !memcmp( t, "PLTE", 4 )) { pal = c; palN = n / 3; }
		else if( !memcmp( t, "tRNS", 4 )) { trns = c; trnsN = n; }
		else if( !memcmp( t, "IDAT", 4 )) z.insert( z.end(), c, c + n );
		else if( !memcmp( t, "IEND", 4 )) break;
		p += 12 + n;
	}
	const int ch = kind == 0 || kind == 3 ? 1 : ( kind == 2 ? 3 : ( kind == 4 ? 2 : ( kind == 6 ? 4 : 0 )));
	if( !ch || ( bits != 8 && bits != 16 && !( ch == 1 && ( bits == 1 || bits == 2 || bits == 4 ))) || ( kind == 3 && ( !pal || bits > 8 ))) return false;
	if( !Alloc( o, w, h )) return false;
	const size_t row = ( (size_t)w * ch * bits + 7 ) / 8;
	const int bpp = ch * bits >= 8 ? ch * bits / 8 : 1;
	if( !Inflate( z, raw, ( row + 1 ) * h )) return false;
	for( int y = 0; y < h; y++ )
	{
		skByte *c = &raw[( row + 1 ) * y + 1];
		const skByte *up = y ? c - row - 1 : NULL;
		const int f = c[-1];
		for( size_t i = 0; f && i < row; i++ )
		{
			const int a = i >= (size_t)bpp ? c[i - bpp] : 0, b = up ? up[i] : 0, e = up && i >= (size_t)bpp ? up[i - bpp] : 0;
			int v = 0;
			if( f == 1 ) v = a;
			else if( f == 2 ) v = b;
			else if( f == 3 ) v = ( a + b ) / 2;
			else
			{
				const int pa = abs( b - e ), pb = abs( a - e ), pc = abs( a + b - 2 * e );
				v = pa <= pb && pa <= pc ? a : ( pb <= pc ? b : e );
			}
			c[i] = (skByte)( c[i] + v );
		}
		skByte *t = &o.rgba[(size_t)y * w * 4];
		const int step = bits == 16 ? 2 : 1;
		for( int x = 0; x < w; x++, t += 4 )
		{
			if( bits < 8 )
			{
				const int v = ( c[x * bits / 8] >> ( 8 - bits - ( x * bits ) % 8 )) & (( 1 << bits ) - 1 );
				if( kind != 3 ) { t[0] = t[1] = t[2] = (skByte)( v * 255 / (( 1 << bits ) - 1 )); continue; }
				if( v < palN ) memcpy( t, pal + v * 3, 3 );
				if( v < trnsN ) t[3] = trns[v];
				continue;
			}
			const skByte *s = c + (size_t)x * ch * step;
			if( kind == 3 )
			{
				if( s[0] < palN ) memcpy( t, pal + s[0] * 3, 3 );
				if( s[0] < trnsN ) t[3] = trns[s[0]];
			}
			else if( ch < 3 ) { t[0] = t[1] = t[2] = s[0]; if( ch == 2 ) t[3] = s[step]; }
			else { t[0] = s[0]; t[1] = s[step]; t[2] = s[2 * step]; if( ch == 4 ) t[3] = s[3 * step]; }
		}
	}
	return true;
}

bool Sk_Decode( const skByte *d, int size, skPic_t &out )
{
	if( !d || size < 18 ) return false;
	if( d[0] == 'B' && d[1] == 'M' ) return DecodeBMP( d, size, out );
	if( !memcmp( d, "\x89PNG", 4 )) return DecodePNG( d, size, out );
	return DecodeTGA( d, size, out );
}

// ---- .png files: deflate with its own codes for each piece ----
#define PNG_PIECE  32768    // bytes of a step, about
#define PNG_WINDOW 32768
#define PNG_HASH   32768
static const short s_lenBase[29] = { 3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258 };
static const skByte s_lenExtra[29] = { 0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0 };
static const short s_distBase[30] = { 1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577 };
static const skByte s_distExtra[30] = { 0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13 };

// code lengths of a Huffman code, none longer than most; codes are ready to be written from the low bit
static void MakeCodes( std::vector<unsigned int> freq, int most, std::vector<skByte> &len, std::vector<unsigned short> &code )
{
	const int n = (int)freq.size();
	int used = 0;
	for( int i = 0; i < n; i++ ) used += freq[i] != 0;
	for( int i = 0; i < n && used < 2; i++ ) if( !freq[i] ) { freq[i] = 1; used++; }
	for( ;; )
	{
		struct node_t { unsigned int f; int up; };
		std::vector<node_t> node;
		std::vector<std::pair<unsigned int, int> > leaf;
		for( int i = 0; i < n; i++ ) if( freq[i] ) leaf.push_back( std::make_pair( freq[i], i ));
		std::sort( leaf.begin(), leaf.end( ));
		const int m = (int)leaf.size();
		for( int i = 0; i < m; i++ ) { const node_t t = { leaf[i].first, -1 }; node.push_back( t ); }
		// the two lightest ones are joined: leaves are in order, joined ones come in order
		int a = 0, b = m;
		while( (int)node.size() < 2 * m - 1 )
		{
			node_t t = { 0, -1 };
			for( int k = 0; k < 2; k++ )
			{
				const int take = a < m && ( b >= (int)node.size() || node[a].f <= node[b].f ) ? a++ : b++;
				t.f += node[take].f;
				node[take].up = (int)node.size();
			}
			node.push_back( t );
		}
		std::vector<int> deep( node.size(), 0 );
		int longest = 0;
		for( int i = (int)node.size() - 2; i >= 0; i-- )
		{
			deep[i] = deep[node[i].up] + 1;
			longest = std::max( longest, deep[i] );
		}
		if( longest > most )
		{
			for( int i = 0; i < n; i++ ) if( freq[i] ) freq[i] = freq[i] / 2 + 1; // flatter
			continue;
		}
		len.assign( n, 0 );
		for( int i = 0; i < m; i++ ) len[leaf[i].second] = (skByte)deep[i];
		break;
	}
	int count[17] = { 0 }, next[17] = { 0 };
	for( int i = 0; i < n; i++ ) if( len[i] ) count[len[i]]++;
	for( int i = 1, v = 0; i <= 16; i++ ) { next[i] = v; v = ( v + count[i] ) << 1; }
	code.assign( n, 0 );
	for( int i = 0; i < n; i++ )
	{
		if( !len[i] ) continue;
		int v = next[len[i]]++, r = 0;
		for( int k = 0; k < len[i]; k++, v >>= 1 ) r = r << 1 | ( v & 1 );
		code[i] = (unsigned short)r;
	}
}

void skPng_t::Put( unsigned int v, int bits )
{
	m_buf |= v << m_have;
	m_have += bits;
	while( m_have >= 8 )
	{
		m_z.push_back( (skByte)m_buf );
		m_buf >>= 8;
		m_have -= 8;
	}
}

void skPng_t::Chunk( const char *type, const std::vector<skByte> &data )
{
	static unsigned int table[256];
	if( !table[1] )
		for( unsigned int i = 0; i < 256; i++ )
		{
			unsigned int v = i;
			for( int k = 0; k < 8; k++ ) v = v & 1 ? 0xEDB88320u ^ v >> 1 : v >> 1;
			table[i] = v;
		}
	const unsigned int n = (unsigned int)data.size();
	for( int k = 24; k >= 0; k -= 8 ) out.push_back( (skByte)( n >> k ));
	const size_t from = out.size();
	out.insert( out.end(), type, type + 4 );
	out.insert( out.end(), data.begin(), data.end( ));
	unsigned int crc = ~0u;
	for( size_t i = from; i < out.size(); i++ ) crc = table[( crc ^ out[i] ) & 255] ^ crc >> 8;
	crc = ~crc;
	for( int k = 24; k >= 0; k -= 8 ) out.push_back( (skByte)( crc >> k ));
}

void skPng_t::Begin( const skByte *rgba, int w, int h )
{
	m_n = 3;
	for( size_t i = 0; i < (size_t)w * h && m_n == 3; i++ ) if( rgba[i * 4 + 3] != 255 ) m_n = 4;
	m_w = w;
	m_h = h;
	m_y = 0;
	m_at = 0;
	m_buf = 0;
	m_have = 0;
	m_px.resize( (size_t)w * h * m_n );
	for( size_t i = 0; i < (size_t)w * h; i++ ) memcpy( &m_px[i * m_n], rgba + i * 4, m_n );
	m_raw.clear();
	m_raw.reserve(( (size_t)w * m_n + 1 ) * h );
	m_z.clear();
	m_z.push_back( 0x78 );
	m_z.push_back( 0x5E );
	m_head.assign( PNG_HASH, -1 );
	m_prev.assign( PNG_WINDOW, -1 );
	out.clear();
}

// the way of writing a row that leaves the smallest numbers
void skPng_t::Filter( int y )
{
	const int row = m_w * m_n;
	const skByte *c = &m_px[(size_t)y * row], *up = y ? c - row : NULL;
	const size_t to = m_raw.size();
	std::vector<skByte> t( row );
	m_raw.resize( to + row + 1 );
	int best = -1;
	for( int f = 0; f < 5; f++ )
	{
		int sum = 0;
		for( int i = 0; i < row; i++ )
		{
			const int a = i >= m_n ? c[i - m_n] : 0, b = up ? up[i] : 0, e = up && i >= m_n ? up[i - m_n] : 0;
			int v = 0;
			if( f == 1 ) v = a;
			else if( f == 2 ) v = b;
			else if( f == 3 ) v = ( a + b ) / 2;
			else if( f == 4 )
			{
				const int pa = abs( b - e ), pb = abs( a - e ), pc = abs( a + b - 2 * e );
				v = pa <= pb && pa <= pc ? a : ( pb <= pc ? b : e );
			}
			t[i] = (skByte)( c[i] - v );
			sum += t[i] < 128 ? t[i] : 256 - t[i];
		}
		if( best >= 0 && sum >= best ) continue;
		best = sum;
		m_raw[to] = (skByte)f;
		memcpy( &m_raw[to + 1], &t[0], row );
	}
}

void skPng_t::Block( const std::vector<unsigned int> &sym, bool last )
{
	static const skByte order[19] = { 16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15 };
	static skByte lenOf[259], distOf[512]; // code of a length, and of a distance: up to 256, then in steps of 128
	if( !lenOf[258] )
	{
		for( int i = 0; i < 29; i++ )
			for( int v = s_lenBase[i]; v <= 258 && v < s_lenBase[i] + ( 1 << s_lenExtra[i] ); v++ ) lenOf[v] = (skByte)i;
		for( int i = 0; i < 30; i++ )
			for( int v = s_distBase[i]; v < s_distBase[i] + ( 1 << s_distExtra[i] ); v++ )
				distOf[v <= 256 ? v - 1 : 256 + (( v - 1 ) >> 7 )] = (skByte)i;
	}
	#define DIST_CODE( d ) distOf[( d ) <= 256 ? ( d ) - 1 : 256 + ((( d ) - 1 ) >> 7 )]

	std::vector<unsigned int> fl( 286, 0 ), fd( 30, 0 ), fc( 19, 0 );
	fl[256] = 1;
	for( size_t i = 0; i < sym.size(); i++ )
	{
		if( sym[i] < 256 ) { fl[sym[i]]++; continue; }
		fl[257 + lenOf[sym[i] >> 16]]++;
		fd[DIST_CODE( (int)( sym[i] & 0xFFFF ))]++;
	}
	std::vector<skByte> ll, ld, lc;
	std::vector<unsigned short> cl, cd, cc;
	MakeCodes( fl, 15, ll, cl );
	MakeCodes( fd, 15, ld, cd );

	// the lengths of both codes, repeated ones in short: symbol | extra bits << 8
	std::vector<skByte> all( ll );
	all.insert( all.end(), ld.begin(), ld.end( ));
	std::vector<int> pack;
	for( size_t i = 0; i < all.size(); )
	{
		size_t run = 1;
		while( i + run < all.size() && all[i + run] == all[i] ) run++;
		if( !all[i] && run >= 3 )
		{
			run = std::min( run, (size_t)138 );
			pack.push_back( run < 11 ? 17 | (int)( run - 3 ) << 8 : 18 | (int)( run - 11 ) << 8 );
			i += run;
			continue;
		}
		pack.push_back( all[i] );
		i++;
		for( run--; all[i - 1] && run >= 3; )
		{
			const size_t k = std::min( run, (size_t)6 );
			pack.push_back( 16 | (int)( k - 3 ) << 8 );
			i += k;
			run -= k;
		}
	}
	for( size_t i = 0; i < pack.size(); i++ ) fc[pack[i] & 255]++;
	MakeCodes( fc, 7, lc, cc );
	int nc = 19;
	while( nc > 4 && !lc[order[nc - 1]] ) nc--;

	Put( last ? 1 : 0, 1 );
	Put( 2, 2 );
	Put( 286 - 257, 5 );
	Put( 30 - 1, 5 );
	Put( nc - 4, 4 );
	for( int i = 0; i < nc; i++ ) Put( lc[order[i]], 3 );
	for( size_t i = 0; i < pack.size(); i++ )
	{
		const int s = pack[i] & 255;
		Put( cc[s], lc[s] );
		if( s >= 16 ) Put( pack[i] >> 8, s == 16 ? 2 : ( s == 17 ? 3 : 7 ));
	}
	for( size_t i = 0; i < sym.size(); i++ )
	{
		if( sym[i] < 256 ) { Put( cl[sym[i]], ll[sym[i]] ); continue; }
		const int len = (int)( sym[i] >> 16 ), dist = (int)( sym[i] & 0xFFFF ), a = lenOf[len], b = DIST_CODE( dist );
		Put( cl[257 + a], ll[257 + a] );
		Put( len - s_lenBase[a], s_lenExtra[a] );
		Put( cd[b], ld[b] );
		Put( dist - s_distBase[b], s_distExtra[b] );
	}
	Put( cl[256], ll[256] );
	#undef DIST_CODE
}

bool skPng_t::Step( void )
{
	const size_t from = m_at;
	while( m_y < m_h && m_raw.size() < from + PNG_PIECE ) Filter( m_y++ );
	const size_t end = m_raw.size();
	const skByte *d = &m_raw[0];
	std::vector<unsigned int> sym;
	sym.reserve( end - from );
	while( m_at < end )
	{
		int len = 0, dist = 0;
		const size_t i = m_at;
		#define PNG_HASHED( p ) ((( d[p] | d[( p ) + 1] << 8 | (unsigned int)d[( p ) + 2] << 16 ) * 2654435761u ) >> 17 )
		if( i + 3 <= end )
		{
			const int most = (int)std::min( end - i, (size_t)258 );
			int at = m_head[PNG_HASHED( i )];
			for( int tries = 0; at >= 0 && tries < 32 && (int)i - at < PNG_WINDOW; tries++ )
			{
				const skByte *a = d + at, *b = d + i;
				if( a[len] == b[len] && a[0] == b[0] )
				{
					int n = 0;
					while( n < most && a[n] == b[n] ) n++;
					if( n > len ) { len = n; dist = (int)i - at; }
					if( len >= 64 || len == most ) break;
				}
				const int older = m_prev[at & ( PNG_WINDOW - 1 )];
				if( older >= at ) break;
				at = older;
			}
		}
		if( len < 3 || ( len == 3 && dist > 4096 )) len = 0;
		if( len ) sym.push_back( (unsigned int)len << 16 | dist );
		else sym.push_back( d[i] );
		for( int k = 0; k < std::max( len, 1 ); k++, m_at++ )
		{
			if( m_at + 3 > end ) continue;
			int &head = m_head[PNG_HASHED( m_at )];
			m_prev[m_at & ( PNG_WINDOW - 1 )] = head;
			head = (int)m_at;
		}
		#undef PNG_HASHED
	}
	Block( sym, m_y >= m_h );
	if( m_y < m_h ) return false;

	if( m_have ) Put( 0, 8 - m_have );
	unsigned int a = 1, b = 0;
	for( size_t i = 0; i < m_raw.size(); i++ )
	{
		a += d[i];
		if( a >= 65521 ) a -= 65521;
		b += a;
		if( b >= 65521 ) b -= 65521;
	}
	const unsigned int sum = b << 16 | a;
	for( int k = 24; k >= 0; k -= 8 ) m_z.push_back( (skByte)( sum >> k ));

	static const skByte sign[8] = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n' };
	std::vector<skByte> head( 13, 0 );
	for( int k = 0; k < 4; k++ )
	{
		head[k] = (skByte)( m_w >> ( 24 - k * 8 ));
		head[4 + k] = (skByte)( m_h >> ( 24 - k * 8 ));
	}
	head[8] = 8;
	head[9] = m_n == 4 ? 6 : 2;
	out.assign( sign, sign + 8 );
	Chunk( "IHDR", head );
	Chunk( "IDAT", m_z );
	Chunk( "IEND", std::vector<skByte>( ));
	m_px.clear();
	m_raw.clear();
	m_z.clear();
	return true;
}

void Sk_WritePNG( const skByte *rgba, int w, int h, std::vector<skByte> &out )
{
	skPng_t p;
	p.Begin( rgba, w, h );
	while( !p.Step( )) {}
	out.swap( p.out );
}

void Sk_WriteTGA( const skByte *rgba, int w, int h, bool alpha, bool rle, std::vector<skByte> &out )
{
	const int n = alpha ? 4 : 3;
	out.assign( 18, 0 );
	out[2] = rle ? 10 : 2;
	out[12] = (skByte)w; out[13] = (skByte)( w >> 8 );
	out[14] = (skByte)h; out[15] = (skByte)( h >> 8 );
	out[16] = (skByte)( n * 8 );
	out[17] = (skByte)( 0x20 | ( alpha ? 8 : 0 ));
	if( !rle )
	{
		out.resize( 18 + (size_t)w * h * n );
		skByte *t = &out[18];
		for( size_t i = 0; i < (size_t)w * h; i++, rgba += 4, t += n )
		{
			t[0] = rgba[2]; t[1] = rgba[1]; t[2] = rgba[0];
			if( alpha ) t[3] = rgba[3];
		}
		return;
	}
	for( int y = 0; y < h; y++, rgba += w * 4 )
		for( int x = 0; x < w; )
		{
			int run = 1;
			while( x + run < w && run < 128 && !memcmp( rgba + x * 4, rgba + ( x + run ) * 4, 4 )) run++;
			int raw = 1;
			if( run < 2 )
				while( x + raw < w && raw < 128 && ( x + raw + 1 >= w || memcmp( rgba + ( x + raw ) * 4, rgba + ( x + raw + 1 ) * 4, 4 ))) raw++;
			const int cnt = run > 1 ? 1 : raw;
			out.push_back( (skByte)( run > 1 ? 127 + run : raw - 1 ));
			for( int i = 0; i < cnt; i++ )
			{
				const skByte *c = rgba + ( x + i ) * 4;
				const skByte bgra[4] = { c[2], c[1], c[0], c[3] };
				out.insert( out.end(), bgra, bgra + n );
			}
			x += run > 1 ? run : raw;
		}
}

// ---------------------------------------------------------------------------
// stickers, all drawn here
// ---------------------------------------------------------------------------
const char *g_skStickerNames[SK_STICKERS] = { "star", "skull", "fire", "bolt", "heart", "flag", "cat", "aim" };

static skByte *s_art;

static void Dot( int x, int y, int cov, unsigned int c ) // cov 0..16
{
	skByte *t = s_art + ( y * ART + x ) * 4;
	const int a = cov * 255 / 16, old = t[3] * ( 255 - a ) / 255, sum = a + old;
	if( sum <= 0 ) return;
	for( int i = 0; i < 3; i++ )
		t[i] = (skByte)((( c >> ( i * 8 ) & 255 ) * a + t[i] * old ) / sum );
	t[3] = (skByte)( sum > 255 ? 255 : sum );
}

static void Poly( const float *p, int n, unsigned int c )
{
	float y0 = ART, y1 = 0, x0 = ART, x1 = 0;
	for( int i = 0; i < n; i++ )
	{
		if( p[i * 2] < x0 ) x0 = p[i * 2];
		if( p[i * 2] > x1 ) x1 = p[i * 2];
		if( p[i * 2 + 1] < y0 ) y0 = p[i * 2 + 1];
		if( p[i * 2 + 1] > y1 ) y1 = p[i * 2 + 1];
	}
	for( int y = y0 < 0 ? 0 : (int)y0; y <= y1 && y < ART; y++ )
		for( int x = x0 < 0 ? 0 : (int)x0; x <= x1 && x < ART; x++ )
		{
			int cov = 0;
			for( int s = 0; s < 16; s++ )
			{
				const float fx = x + ( s % 4 + .5f ) / 4, fy = y + ( s / 4 + .5f ) / 4;
				bool in = false;
				for( int i = 0, j = n - 1; i < n; j = i++ )
				{
					const float ay = p[i * 2 + 1], by = p[j * 2 + 1];
					if(( ay > fy ) != ( by > fy ) && fx < ( p[j * 2] - p[i * 2] ) * ( fy - ay ) / ( by - ay ) + p[i * 2] ) in = !in;
				}
				cov += in;
			}
			if( cov ) Dot( x, y, cov, c );
		}
}

static void Oval( float x0, float y0, float x1, float y1, unsigned int c )
{
	float p[96];
	for( int i = 0; i < 48; i++ )
	{
		p[i * 2] = ( x0 + x1 ) / 2 + ( x1 - x0 ) / 2 * (float)cos( i * 6.2831853 / 48 );
		p[i * 2 + 1] = ( y0 + y1 ) / 2 + ( y1 - y0 ) / 2 * (float)sin( i * 6.2831853 / 48 );
	}
	Poly( p, 48, c );
}

static void Box( float x0, float y0, float x1, float y1, unsigned int c )
{
	const float p[] = { x0, y0, x1, y0, x1, y1, x0, y1 };
	Poly( p, 4, c );
}

static void Line( float x0, float y0, float x1, float y1, float w, unsigned int c )
{
	const float dx = x1 - x0, dy = y1 - y0, l = (float)sqrt( dx * dx + dy * dy ) * 2 / w, a = -dy / l, b = dx / l;
	const float p[] = { x0 + a, y0 + b, x1 + a, y1 + b, x1 - a, y1 - b, x0 - a, y0 - b };
	Poly( p, 4, c );
}

static void Star( float r0, float r1, unsigned int c )
{
	float p[20];
	for( int i = 0; i < 10; i++ )
	{
		const double a = ( i * 36 - 90 ) * 3.14159265 / 180;
		p[i * 2] = 128 + ( i & 1 ? r1 : r0 ) * (float)cos( a );
		p[i * 2 + 1] = 128 + ( i & 1 ? r1 : r0 ) * (float)sin( a );
	}
	Poly( p, 10, c );
}

void Sk_Outline( skPic_t &p, int width, unsigned int color )
{
	std::vector<skByte> in( p.rgba );
	std::vector<skByte> solid( (size_t)p.w * p.h );
	for( size_t i = 0; i < solid.size(); i++ ) solid[i] = in[i * 4 + 3] >= 128;
	for( int y = 0; y < p.h; y++ )
		for( int x = 0; x < p.w; x++ )
		{
			skByte *t = &p.rgba[( (size_t)y * p.w + x ) * 4];
			if( t[3] == 255 ) continue;
			int best = ( width + 1 ) * ( width + 1 );
			for( int j = -width; j <= width; j++ )
			{
				const int yy = y + j;
				if( yy < 0 || yy >= p.h || j * j >= best ) continue;
				for( int i = -width; i <= width; i++ )
					if( x + i >= 0 && x + i < p.w && i * i + j * j < best && solid[(size_t)yy * p.w + x + i] ) best = i * i + j * j;
			}
			float d = ( width + .5f - (float)sqrt( (float)best )) * 255;
			const int a = t[3], o = ( d < 0 ? 0 : ( d > 255 ? 255 : (int)d )) * ( 255 - a ) / 255, sum = a + o;
			if( sum <= 0 ) continue;
			for( int i = 0; i < 3; i++ ) t[i] = (skByte)(( t[i] * a + ( color >> ( i * 8 ) & 255 ) * o ) / sum );
			t[3] = (skByte)sum;
		}
}

void Sk_Shrink( skPic_t &p, int most )
{
	int n = 1;
	while( std::max( p.w, p.h ) / n > most ) n++;
	if( n < 2 ) return;
	const int w = std::max( 1, p.w / n ), h = std::max( 1, p.h / n );
	std::vector<skByte> out( (size_t)w * h * 4 );
	for( int y = 0; y < h; y++ )
		for( int x = 0; x < w; x++ )
		{
			int c[4] = { 0, 0, 0, 0 };
			for( int j = 0; j < n * n; j++ )
			{
				const skByte *s = &p.rgba[( (size_t)std::min( y * n + j / n, p.h - 1 ) * p.w + std::min( x * n + j % n, p.w - 1 )) * 4];
				for( int q = 0; q < 3; q++ ) c[q] += s[q] * s[3];
				c[3] += s[3];
			}
			skByte *o = &out[( (size_t)y * w + x ) * 4];
			for( int q = 0; q < 3; q++ ) o[q] = (skByte)( c[3] ? c[q] / c[3] : 0 );
			o[3] = (skByte)( c[3] / ( n * n ));
		}
	p.w = w;
	p.h = h;
	p.rgba.swap( out );
}

bool Sk_Sticker( const char *name, skPic_t &o )
{
	static const char *ui[] = { "ui_x", "ui_turn", "ui_size" };
	int n = 0, h = 0;
	while( n < SK_STICKERS && strcmp( name, g_skStickerNames[n] )) n++;
	while( h < 3 && strcmp( name, ui[h] )) h++;
	if( n >= SK_STICKERS && h >= 3 ) return false;

	o.src = name;
	o.w = o.h = ART;
	o.rgba.assign( ART * ART * 4, 0 );
	s_art = &o.rgba[0];
	if( h < 3 )
	{
		const unsigned int white = SK_RGB( 255, 255, 255 );
		Oval( 4, 4, 252, 252, white );
		Oval( 18, 18, 238, 238, h ? SK_RGB( 150, 136, 48 ) : SK_RGB( 190, 45, 35 ));
		if( h == 0 )
		{
			Line( 84, 84, 172, 172, 22, white );
			Line( 172, 84, 84, 172, 22, white );
		}
		else if( h == 1 )
		{
			const float tip[] = { 150, 40, 210, 84, 144, 116 };
			for( int i = 0; i < 30; i++ )
			{
				const double a = ( i * 9 - 45 ) * 3.14159265 / 180, b = ( i * 9 - 35 ) * 3.14159265 / 180;
				Line( 128 + 54 * (float)cos( a ), 132 + 54 * (float)sin( a ), 128 + 54 * (float)cos( b ), 132 + 54 * (float)sin( b ), 20, white );
			}
			Poly( tip, 3, white );
		}
		else
		{
			const float a[] = { 70, 70, 128, 74, 74, 128 }, b[] = { 186, 186, 128, 182, 182, 128 };
			Line( 92, 92, 164, 164, 20, white );
			Poly( a, 3, white );
			Poly( b, 3, white );
		}
		return true;
	}
	const unsigned int ink = SK_RGB( 25, 20, 24 ), bone = SK_RGB( 236, 234, 224 ), red = SK_RGB( 235, 40, 40 );
	switch( n )
	{
	case 0:
		Star( 105, 44, SK_RGB( 255, 205, 30 ));
		Star( 70, 29, SK_RGB( 255, 232, 120 ));
		break;
	case 1:
		{
			const float nose[] = { 128, 140, 114, 168, 142, 168 };
			Oval( 40, 28, 216, 184, bone );
			Box( 80, 140, 176, 222, bone );
			Oval( 66, 88, 116, 142, ink );
			Oval( 140, 88, 190, 142, ink );
			Oval( 80, 102, 102, 126, red );
			Oval( 154, 102, 176, 126, red );
			Poly( nose, 3, ink );
			for( int x = 98; x <= 158; x += 20 ) Line( (float)x, 186, (float)x, 222, 6, ink );
		}
		break;
	case 2:
		{
			static const float f[] = { 128,20, 160,70, 170,105, 190,80, 208,140, 196,200, 128,232, 60,200, 48,140, 70,96, 88,120, 100,70 };
			static const float s[] = { 1, .68f, .38f };
			static const unsigned int c[] = { SK_RGB( 232, 48, 16 ), SK_RGB( 255, 140, 20 ), SK_RGB( 255, 228, 90 ) };
			for( int k = 0; k < 3; k++ )
			{
				float p[24];
				for( int i = 0; i < 12; i++ )
				{
					p[i * 2] = 128 + ( f[i * 2] - 128 ) * s[k];
					p[i * 2 + 1] = 228 + ( f[i * 2 + 1] - 228 ) * s[k];
				}
				Poly( p, 12, c[k] );
			}
		}
		break;
	case 3:
		{
			static const float p[] = { 150,14, 56,142, 116,142, 92,242, 202,104, 138,104 };
			Poly( p, 6, SK_RGB( 255, 222, 40 ));
		}
		break;
	case 4:
		{
			float p[180];
			for( int i = 0; i < 90; i++ )
			{
				const double a = i * 6.2831853 / 90, s = sin( a );
				p[i * 2] = (float)( 128 + 6.3 * 16 * s * s * s );
				p[i * 2 + 1] = (float)( 118 - 6.3 * ( 13 * cos( a ) - 5 * cos( 2 * a ) - 2 * cos( 3 * a ) - cos( 4 * a )));
			}
			Poly( p, 90, SK_RGB( 240, 50, 90 ));
			Oval( 66, 64, 100, 92, SK_RGB( 255, 170, 190 ));
		}
		break;
	case 5:
		Box( 14, 50, 242, 206, SK_RGB( 218, 37, 29 ));
		Star( 60, 23, SK_RGB( 255, 255, 0 ));
		break;
	case 6:
		{
			static const float a[] = { 48,30, 110,72, 46,120 }, b[] = { 208,30, 146,72, 210,120 }, c[] = { 118,166, 138,166, 128,178 };
			const unsigned int fur = SK_RGB( 50, 50, 60 ), eye = SK_RGB( 150, 240, 90 ), hair = SK_RGB( 230, 230, 230 );
			Poly( a, 3, fur );
			Poly( b, 3, fur );
			Oval( 36, 58, 220, 222, fur );
			Oval( 72, 116, 112, 156, eye );
			Oval( 144, 116, 184, 156, eye );
			Oval( 87, 118, 97, 154, ink );
			Oval( 159, 118, 169, 154, ink );
			Poly( c, 3, SK_RGB( 255, 150, 170 ));
			for( int y = 168; y <= 184; y += 16 )
			{
				Line( 30, y - 6.0f, 90, (float)y, 4, hair );
				Line( 226, y - 6.0f, 166, (float)y, 4, hair );
			}
		}
		break;
	default:
		for( int i = 0; i < 48; i++ )
		{
			const double a = i * 6.2831853 / 48, b = ( i + 1.1 ) * 6.2831853 / 48;
			Line( 128 + 80 * (float)cos( a ), 128 + 80 * (float)sin( a ), 128 + 80 * (float)cos( b ), 128 + 80 * (float)sin( b ), 20, red );
		}
		Box( 118, 14, 138, 96, red );
		Box( 118, 160, 138, 242, red );
		Box( 14, 118, 96, 138, red );
		Box( 160, 118, 242, 138, red );
		Oval( 114, 114, 142, 142, red );
		break;
	}
	Sk_Outline( o, 9, SK_RGB( 255, 255, 255 ));
	return true;
}
