/*
PCSkinCore.h -- [cs16-gunskin] the working part of the gun skin designer

Reads a view model (.mdl) by itself, leaves out the hands, knows for every pixel of the gun's
textures where it is on the gun, puts patterns, stickers and strokes there and draws the gun
without the engine: no model is loaded into the game for the menu.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#ifndef PCSKINCORE_H
#define PCSKINCORE_H

#include <vector>
#include <string>

typedef unsigned char skByte;

#define SK_RUN      64        // paint is kept, searched and undone in pieces of 64 texels
#define SK_MAX_TEXELS ( 1200 * 1024 )
#define SK_RGB( r, g, b ) ( (unsigned int)( r ) | (unsigned int)( g ) << 8 | (unsigned int)( b ) << 16 | 0xFF000000u )

enum
{
	SKP_NONE = 0, SKP_CAMO, SKP_TIGER, SKP_LAVA, SKP_SUNSET, SKP_GOLD, SKP_SAKURA, SKP_HEX, SKP_ICE, SKP_SOLID,
	SKP_SPEED, SKP_MANGA, SKP_AURA, SKP_MAGIC, SKP_EYES, SKP_NIGHT,           // anime
	SKP_DIGITAL, SKP_DESERT, SKP_SNOW, SKP_OCEAN,                             // camouflage
	SKP_STEEL, SKP_CARBON, SKP_DAMASCUS, SKP_TITAN,                           // metal
	SKP_RED, SKP_BLACK, SKP_CHROME, SKP_HOLO,                                 // glossy
	SKP_GOLDPLATE, SKP_SILVER, SKP_ROSE,                                      // plated
	SKP_DREAM, SKP_GALAXY,                                                    // purple
	SKP_DIAMOND, SKP_RUBY, SKP_SAPPHIRE, SKP_EMERALD, SKP_AMETHYST,           // stones
	SKP_ROTTEN, SKP_SLIME, SKP_BLOOD, SKP_INFECTED,                           // zombie
	SKP_COUNT
};
extern const char *g_skPatternNames[SKP_COUNT]; // also what is written into the files
// themes: the patterns in the order they are shown, SKP_COUNT ends a list
#define SK_THEMES 9
extern const char *g_skThemeNames[SK_THEMES];
extern const unsigned char g_skThemes[SK_THEMES][SKP_COUNT + 1];

#define SK_STICKERS 8
extern const char *g_skStickerNames[SK_STICKERS]; // the "src" of a sticker

struct skPic_t
{
	std::string src;
	int w, h;
	std::vector<skByte> rgba;
	skPic_t() : w( 0 ), h( 0 ) {}
};

enum { SKL_STICKER = 0, SKL_PAINT };

struct skLayer_t
{
	int type;
	std::string src;     // built in name, "file:<name>" or "text:<color>:<words>"
	int pic;             // in CSkinGun::pics, -1 = missing
	float x, z;          // place on the gun seen from the side, 0 = middle, 1 = length of the gun
	float size, rot, alpha;
	bool flip, show;
	skLayer_t() : type( SKL_STICKER ), pic( -1 ), x( 0 ), z( 0 ), size( .11f ), rot( 0 ), alpha( .95f ), flip( false ), show( true ) {}
};

struct skDesign_t
{
	int pattern;
	unsigned int solid;
	float hue, sat, val; // -180..180, 0..2, 0.3..2
	float scale;         // of the pattern, 0.4..2.5
	float keep;          // 0..1 of the usual picture
	std::vector<skLayer_t> layers; // from the bottom to the top
	skDesign_t() { Reset(); }
	void Reset( void ) { pattern = SKP_NONE; solid = SK_RGB( 230, 45, 40 ); hue = 0; sat = val = scale = 1; keep = 0; layers.clear(); }
};

struct skTex_t
{
	std::string name;
	int number;          // in the .mdl
	int srcW, srcH;      // in the .mdl
	int w, h;            // here
	int first;           // first texel
	bool masked;
};

struct skView_t
{
	bool hand;           // as in the game, else from the side
	float yaw, pitch, zoom, panX, panY;
	skView_t() { Reset(); }
	void Reset( void ) { hand = false; yaw = pitch = panX = panY = 0; zoom = 1; }
};

struct skFrame_t
{
	int w, h;
	std::vector<int> texel;     // -1 = nothing
	std::vector<skByte> shade;  // 128 = 1.0
	std::vector<float> depth;
	skFrame_t() : w( 0 ), h( 0 ) {}
};

class CSkinGun
{
public:
	// a picture that is not in the .mdl (name "#..."): the caller finds it
	typedef bool ( *findPic_t )( const char *name, skPic_t &out );

	CSkinGun() { Clear(); }
	void Clear( void );
	// GUN: a v_ model, shown mirrored by the game. KNIFE: a v_ model that is not mirrored, laid
	// flat along x with the tip in front. OUTER: a p_ or w_ model, Follow has to be called next.
	enum { GUN = 0, KNIFE, OUTER };
	// false: szError. onlyLook: faster, for a picture of the usual gun, nothing can be changed.
	// most: texels at the most
	bool Load( const skByte *data, int size, findPic_t find, int kind = GUN, bool onlyLook = false, int most = SK_MAX_TEXELS );
	bool Loaded( void ) const { return !tris.empty(); }
	// The same weapon seen from outside: finds out how this model lies on the one of the design
	// and takes the design over. Returns how far they are apart, in lengths of the gun (.01 = good).
	float Follow( const CSkinGun &from );
	const char *szError;

	// ---- the design ----
	skDesign_t design;
	std::vector<skPic_t> pics;
	int FindPic( const char *src ) const;
	void Changed( void );            // after every change of pattern or colours
	void Color( int texel, skByte out[3] );
	void BakeTexture( int tex, std::vector<skByte> &png ); // finished picture as a .png file

	// ---- drawing ----
	void Raster( const skView_t &v, int w, int h, skFrame_t &f ) const;
	void Shade( const skFrame_t &f, int row0, int row1, std::vector<skByte> &rgba ); // rows of f
	// everything in one call: ss = 2 draws twice as large and makes it smaller
	void Picture( const skView_t &v, int w, int h, int ss, bool shadow, std::vector<skByte> &rgba );

	// gun units <-> picture pixels of the side view; false = the hand view
	bool Project( const skView_t &v, int w, int h, const float p[3], float &x, float &y ) const;
	void StickerPoint( const skLayer_t &l, float u, float v, float out[3] ) const; // u, v -.5...5
	bool Unproject( const skView_t &v, int w, int h, float x, float y, float &gx, float &gz ) const; // on the middle plane
	void TexelPlace( int texel, float &gx, float &gz ) const;
	void GoodPlace( float gx, float gz, float w, float h, float &ox, float &oz ) const; // for a new sticker
	float Length( void ) const { return len; }

	// ---- paint ----
	enum { BRUSH = 0, SPRAY, ERASE };
	void StrokeBegin( void );        // Undo goes back to here
	void Stroke( int from, int to, float radius, int kind, unsigned int color, float alpha, float soft );
	void Fill( int texel, unsigned int color, float alpha );
	bool HasPaint( void ) const;
	void SavePaint( std::vector<skByte> &png ) const;
	bool LoadPaint( const skByte *data, int size );
	void ClearPaint( void );

	void PushUndo( const skDesign_t *before = NULL ); // for every other change
	bool Undo( void ) { return Swap( undo, redo ); }
	bool Redo( void ) { return Swap( redo, undo ); }
	bool CanUndo( void ) const { return !undo.empty(); }
	bool CanRedo( void ) const { return !redo.empty(); }

	std::vector<skTex_t> tex;

private:
	struct tri_t { float p[3][3], n[3][3], uv[3][2]; int tex; };
	struct undo_t
	{
		skDesign_t design;
		std::vector<int> runs;
		std::vector<unsigned int> data;
	};
	struct camera_t { float eye[3], f[3], r[3], u[3], scale; bool persp; };

	struct same_t { float r[9], t[3], s; }; // turned, moved and made larger

	static int Groups( const std::vector<tri_t> &got, const std::vector<bool> &draw, std::vector<int> &group, std::vector<float> &areas );
	static void FindAway( const std::vector<tri_t> &got, const std::vector<bool> &draw, std::vector<bool> &away );
	void LayFlat( std::vector<tri_t> &got, const std::vector<float> &hands );
	static void Sample( const std::vector<tri_t> &from, const std::vector<int> &which, int n, std::vector<float> &out );
	static float Match( const std::vector<tri_t> &a, const std::vector<int> &wa, const std::vector<tri_t> &b, const std::vector<int> &wb, same_t &best );
	void TakePaint( const CSkinGun &from );
	void Bake( void );
	void Under( int texel, skByte out[3] );
	float Pattern( int texel, float out[3] ) const; // PCSkinPattern.cpp; returns how much of the usual light and dark stays
	void Camera( const skView_t &v, int w, int h, camera_t &c ) const;
	bool Swap( std::vector<undo_t> &from, std::vector<undo_t> &to );
	unsigned int *Touch( int run );  // the paint before this stroke

	std::vector<tri_t> tris;
	float mins[3], maxs[3], center[3], len;
	float turn[9], move[3];          // LayFlat: place in the game -> place here

	// for every texel
	int count;
	std::vector<float> pos;          // 3 each
	std::vector<signed char> side;   // normal.y * 127
	std::vector<signed char> nrm;    // 3 each, * 127
	std::vector<skByte> cover;       // 1 = used by the gun
	std::vector<unsigned short> island;
	std::vector<skByte> base;        // 3 each
	std::vector<skByte> det;         // light and dark of the usual picture, 64 = 1.0
	std::vector<skByte> hole;        // see-through
	std::vector<skByte> under;       // 3 each, pattern and colours, made when needed
	std::vector<unsigned short> stamp;
	unsigned short now;
	float tint[9];

	std::vector<unsigned int> paint; // r g b a
	std::vector<float> runBox;       // 6 each
	std::vector<undo_t> undo, redo;
	std::vector<int> saved;          // run -> place in the running stroke, -1
	std::vector<skByte> mask;        // of the running stroke, 64 each saved run
	unsigned int seed;
};

// pictures
bool Sk_Decode( const skByte *d, int size, skPic_t &out ); // .bmp .tga .png
void Sk_WriteTGA( const skByte *rgba, int w, int h, bool alpha, bool rle, std::vector<skByte> &out );
void Sk_WritePNG( const skByte *rgba, int w, int h, std::vector<skByte> &out ); // alpha only when it is used

// Packs a .png in small steps, so that the menu does not stop. Nothing is lost.
class skPng_t
{
public:
	void Begin( const skByte *rgba, int w, int h );
	bool Step( void ); // true: done, the file is in out
	std::vector<skByte> out;

private:
	void Filter( int y );
	void Block( const std::vector<unsigned int> &sym, bool last );
	void Put( unsigned int v, int bits );
	void Chunk( const char *type, const std::vector<skByte> &data );

	std::vector<skByte> m_px, m_raw, m_z; // pixels, filtered rows, packed
	std::vector<int> m_head, m_prev;
	int m_w, m_h, m_n, m_y;
	size_t m_at;
	unsigned int m_buf;
	int m_have;
};
bool Sk_Sticker( const char *name, skPic_t &out ); // also the handles: "ui_x", "ui_turn", "ui_size"
void Sk_Shrink( skPic_t &p, int most );         // not larger than this
void Sk_Finish( const std::vector<skByte> &in, int w, int h, int ss, bool shadow, std::vector<skByte> &out );
void Sk_Outline( skPic_t &p, int width, unsigned int color ); // around what is there, inside the picture

#endif // PCSKINCORE_H
