/*
PCStudioMap.h -- [cs16-studio] map builder: block grid, textures, map file and .bsp compiler

A studio map is a grid of cells, one block = 32 or 40 units. It is kept in its own file
(maps/studio/<id>.stu, can be edited again) and compiled to maps/studio/<id>.bsp to play on it.
No engine or menu code here, so it can be built and tested alone.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#ifndef PCSTUDIOMAP_H
#define PCSTUDIOMAP_H

#include <stdint.h>
#include <string>
#include <vector>

#define STU_SMALL  32   // size of a block in units: a player (72) is 2.25 blocks high, doors need 3 blocks
#define STU_LARGE  40   // the size of the first version: 1.8 blocks high, doors need 2 blocks
#define STU_TEX    32   // size of the built-in textures; own ones: 32, 64 or 128
#define STU_WATERTEX 64  // the water picture covers 64 units
#define STU_MAXXY  256  // largest map: the world of the engine is 8192 units wide, see CStudioMap::MaxSize
#define STU_MAXZ   64
#define STU_HEIGHT 24
#define STU_GROW   16   // blocks added to a side of an endless map at a time (same as the chunks of the build screen)
#define STU_COMPILER_VERSION "4" // written in the .bsp: another number = maps are compiled again

// blocks (values stored in the map file: never renumber)
enum
{
	STU_AIR = 0,
	STU_GRASS, STU_DIRT, STU_STONE, STU_BRICK, STU_PLANK, STU_CRATE, STU_METAL, STU_SANDSTONE,
	STU_SAND, STU_LOG, STU_LEAVES, STU_CONCRETE, STU_LAMP, STU_GRAYBRICK, STU_WATER, STU_SNOW,
	STU_BOOKS, STU_HAY, STU_MOSS, STU_TILE, STU_CHECKER, STU_MARBLE, STU_CLOTHRED, STU_CLOTHBLUE,
	STU_HAZARD, STU_ROOF, STU_SANDBAG, STU_AMMO, STU_HEDGE, STU_GLASS, STU_NEON,
	STU_LASTBLOCK = STU_NEON,

	// devices: not solid, become entities
	STU_DEV_CT = 32, STU_DEV_T, STU_DEV_BOMBA, STU_DEV_BOMBB, STU_DEV_BUY, STU_DEV_LADDER,
	STU_LASTDEV = STU_DEV_LADDER,

	// decoration: smaller than a block. Fences, railings and windows join with their neighbours
	STU_FENCE = 38, STU_RAILING, STU_WINDOW, STU_BARREL, STU_BOX, STU_TABLE, STU_LANTERN, STU_CARPETRED, STU_CARPETBLUE,
	STU_ROSE, STU_DAISY, STU_TALLGRASS, STU_BUSH, STU_REED, // plants: two crossed pictures, not solid
	STU_DOORWOOD, STU_DOORIRON, // the blocks of a door that touch each other are one door
	STU_HIGHGRASS,              // a plant that can be put on top of itself
	STU_FIRSTDECOR = STU_FENCE, STU_LASTDECOR = STU_HIGHGRASS,

	// stairs, slopes, half blocks: STU_SHAPE_FIRST + material * STU_VARIANTS + variant
	STU_SHAPE_FIRST = 64,

	// a block divided into 2 x 2 x 2 small ones: STU_MINI_FIRST + number, see Studio_MiniCell
	STU_MINI_FIRST = 256
};
typedef uint16_t studioCell_t;

// variant = kind * 4 + direction it goes up to (0 +x, 1 +y, 2 -x, 3 -y); the half block has one
enum { STU_STAIRS = 0, STU_SLOPE, STU_SLOPE_LOW, STU_SLOPE_HIGH, STU_HALF, STU_KINDS };
#define STU_VARIANTS   17
#define STU_SHAPE_MATS 11
#define STU_SHAPE_LAST ( STU_SHAPE_FIRST + STU_SHAPE_MATS * STU_VARIANTS - 1 )

enum
{
	STUT_GRASS = 0, STUT_GRASSSIDE, STUT_DIRT, STUT_STONE, STUT_BRICK, STUT_PLANK, STUT_CRATE, STUT_METAL,
	STUT_SANDSTONE, STUT_SAND, STUT_LOGTOP, STUT_LOG, STUT_LEAVES, STUT_CONCRETE, STUT_LAMP, STUT_GRAYBRICK,
	STUT_WATER, STUT_SNOW, STUT_BOMBA, STUT_BOMBB, STUT_LADDER,
	STUT_BOOKS, STUT_HAYTOP, STUT_HAY, STUT_MOSS, STUT_TILE, STUT_CHECKER, STUT_MARBLE, STUT_CLOTHRED, STUT_CLOTHBLUE,
	STUT_HAZARD, STUT_ROOF, STUT_SANDBAG, STUT_AMMOTOP, STUT_AMMO, STUT_HEDGE, STUT_GLASS, STUT_NEON, STUT_WINDOW,
	STUT_IRON, STUT_BARRELTOP, STUT_BARREL, STUT_BOXTOP, STUT_BOX, STUT_LANTERN,
	STUT_ROSE, STUT_DAISY, STUT_TALLGRASS, STUT_BUSH, STUT_REED,
	STUT_HIGHGRASS, STUT_HIGHSTEM, // top, and the part below another one
	STUT_DOORWOOD, STUT_DOORIRON,
	STUT_FALL, // side of water: the water picture, moving down
	STUT_DEV_CT, STUT_DEV_T, STUT_DEV_A, STUT_DEV_B, STUT_DEV_BUY, STUT_DEV_LADDER,
	STUT_COUNT
};

enum { STU_SKY_DAY = 0, STU_SKY_DUSK, STU_SKY_NIGHT, STU_SKY_COUNT };
enum { STU_GROUND_GRASS = 0, STU_GROUND_DESERT, STU_GROUND_HILLS, STU_GROUND_ISLAND, STU_GROUND_FORT, STU_GROUND_COUNT, STU_GROUND_EDGE = 255 }; // edge: new land looks like the edge of the map

inline bool Studio_IsDevice( int b ) { return b >= STU_DEV_CT && b <= STU_LASTDEV; }
inline bool Studio_IsSolid( int b ) { return b > STU_AIR && b <= STU_LASTBLOCK && b != STU_WATER && b != STU_GLASS; }
inline bool Studio_IsGlass( int b ) { return b == STU_GLASS || b == STU_WINDOW; } // solid, but seen through; can be broken
inline bool Studio_IsDecor( int b ) { return b >= STU_FIRSTDECOR && b <= STU_LASTDECOR; }
inline bool Studio_IsPlant( int b ) { return ( b >= STU_ROSE && b <= STU_REED ) || b == STU_HIGHGRASS; }
inline bool Studio_IsPlantTexture( int t ) { return t >= STUT_ROSE && t <= STUT_HIGHSTEM; }
inline bool Studio_IsDoor( int b ) { return b == STU_DOORWOOD || b == STU_DOORIRON; } // an entity, open for everything that looks for a way
inline bool Studio_IsMini( int b ) { return b >= STU_MINI_FIRST; }
inline bool Studio_IsCarpet( int b ) { return b == STU_CARPETRED || b == STU_CARPETBLUE; }
inline bool Studio_IsLight( int b ) { return b == STU_LAMP || b == STU_NEON || b == STU_LANTERN; }
inline bool Studio_IsShape( int b ) { return b >= STU_SHAPE_FIRST && b <= STU_SHAPE_LAST; }
inline bool Studio_IsModel( int b ) { return Studio_IsShape( b ) || Studio_IsMini( b ) || ( Studio_IsDecor( b ) && !Studio_IsPlant( b ) && !Studio_IsDoor( b ) && b != STU_WINDOW ); } // part of the level, made of pieces
inline bool Studio_IsValid( int b ) { return ( b >= STU_AIR && b <= STU_LASTBLOCK ) || Studio_IsDevice( b ) || Studio_IsDecor( b ) || Studio_IsShape( b ); }
inline int Studio_ShapeKind( int b ) { return ( b - STU_SHAPE_FIRST ) % STU_VARIANTS / 4; }
inline int Studio_ShapeDir( int b ) { return ( b - STU_SHAPE_FIRST ) % STU_VARIANTS % 4; }
int Studio_ShapeMaterial( int b );                      // the whole block (b itself when it is no shape)
int Studio_MakeShape( int block, int kind, int dir );   // 0 = this block has no shapes

// Small blocks, half as wide and as high. A cell holds 8 of them: x + 2 * y + 4 * z. Each one is a whole block
// (no water, no glass) or a shape, 0 = empty. Cells with the same content share one number
int Studio_MiniCell( const uint8_t part[8] );           // block for this content (also 0, a whole or a half block); -1 = too many different ones
bool Studio_MiniParts( int block, uint8_t part[8] );    // false = this block cannot be divided
inline bool Studio_CanBeSmall( int b ) { return Studio_IsSolid( b ) || Studio_IsShape( b ); }

// A shape or a decoration is made of convex pieces: a box in 1/8 of a block, cut by n * p <= d.
// model: the block + STU_JOIN * sides it is joined with (CStudioMap::Model)
#define STU_JOIN   65536
#define STU_PIECES 16
#define STU_QUADS  ( STU_PIECES * 6 )
struct studioPiece_t { int lo[3], hi[3]; int n[3], d; int tex, block; bool fine; }; // n = 0 0 0: only a box; tex -1: of the block; block 0: the model; fine: picture at half the size
int Studio_ShapePieces( int model, studioPiece_t out[STU_PIECES] );
// height of the shape (0..1) below a rectangle, 0..1 of the cell; 0 = nothing there
float Studio_ShapeTop( int model, float x0, float y0, float x1, float y1 );
// the same as parts from below to above: there can be free space under small blocks. Number of parts
int Studio_ShapeFill( int model, float x0, float y0, float x1, float y1, float span[STU_PIECES][2] );

// sides of a shape for drawing: corners in blocks, side as in studioVert_t (6 = the slope)
struct studioQuad_t { float p[4][3]; int side; float n[3]; bool border; int tex; bool fine; }; // border: lies on the side of the cell
int Studio_ShapeQuads( int model, studioQuad_t out[STU_QUADS] );

const char *Studio_BlockName( int block );              // English key, translated by the menu
int Studio_BlockTexture( int block, int side );         // side: 0 top, 1 side, 2 bottom
const uint8_t *Studio_TextureRGBA( int tex );           // size x size x 4
int Studio_TextureSize( int tex );
// own pictures instead of the built-in ones: gfx/studio/<name>.tga, see PCStudio.cpp
const char *Studio_TextureFile( int tex );              // NULL = cannot be changed
bool Studio_SetTexture( int tex, const uint8_t *tga, int len ); // any size; tga NULL = built-in picture
uint32_t Studio_TextureHash( void );                    // 0 = all built-in
bool Studio_ReadTGA( const uint8_t *data, int len, std::vector<uint8_t> &rgba, int &w, int &h );
void Studio_ScaleImage( const uint8_t *src, int sw, int sh, uint8_t *dst, int dw, int dh ); // RGBA

struct studioHit_t
{
	int cell[3];
	int axis, dir;     // normal of the side that was hit: dir (-1 / +1) on axis (slopes: up)
	float n[3];        // exact normal
	float dist;        // in blocks
	int tex;           // texture of that side
	bool fine;         // at half the size
};

struct studioCompileInfo_t
{
	int faces, nodes, leafs, clipnodes, verts;
	bool bsp2;
	int ctSpawns, tSpawns;
	bool autoCT, autoT;  // no spawn point was placed: the compiler chose a place
	int bombSites;
};

class CStudioMap
{
public:
	CStudioMap() : sx( 0 ), sy( 0 ), sz( 0 ), sky( 0 ), unit( STU_SMALL ), endless( false ), ground( STU_GROUND_EDGE ) { grown[0] = grown[1] = 0; }

	std::string title;   // name shown to the player (UTF-8)
	int sx, sy, sz;
	int sky;             // light of the map: STU_SKY_*
	std::string skyName; // sky box chosen by the player, "" = one that fits the light
	int unit;            // STU_SMALL or STU_LARGE
	std::vector<studioCell_t> cells;

	// endless map: the build screen adds land when the player comes near a side, until MaxSize
	bool endless;
	int ground;          // what the new land looks like: STU_GROUND_*
	int grown[2];        // blocks added so far on the low side of x and y
	int MaxSize( void ) const { return MaxSize( unit ); }
	static int MaxSize( int unit ) { return 8192 / unit < STU_MAXXY ? 8192 / unit & ~1 : STU_MAXXY; }
	enum { GROW_X0 = 0, GROW_X1, GROW_Y0, GROW_Y1, GROW_UP };
	bool Grow( int side ); // false = as big as it can be
	void Trim( void );     // takes away added land that nobody changed

	bool Inside( int x, int y, int z ) const { return x >= 0 && y >= 0 && z >= 0 && x < sx && y < sy && z < sz; }
	int Index( int x, int y, int z ) const { return ( z * sy + y ) * sx + x; }
	int Get( int x, int y, int z ) const { return Inside( x, y, z ) ? cells[Index( x, y, z )] : 0; }
	bool Solid( int x, int y, int z ) const { return Studio_IsSolid( Get( x, y, z )); } // whole blocks only
	bool Shape( int x, int y, int z ) const { return Studio_IsModel( Get( x, y, z )); } // also decoration
	bool Glass( int x, int y, int z ) const { return Studio_IsGlass( Get( x, y, z )); }
	bool Blocked( int x, int y, int z ) const { const int b = Get( x, y, z ); return Studio_IsSolid( b ) || Studio_IsModel( b ) || Studio_IsGlass( b ); }
	int Model( int x, int y, int z ) const; // the block and the sides it is joined with
	int DoorAxis( int x, int y, int z ) const; // 0: the door goes along x, 1: along y
	void DoorRect( int x, int y, int z, int lo[3], int hi[3] ) const; // the whole door of this block, end not included
	int Headroom( void ) const { return ( 72 + unit - 1 ) / unit; } // blocks a standing player needs
	void Set( int x, int y, int z, int b ) { if( Inside( x, y, z )) cells[Index( x, y, z )] = (studioCell_t)b; }
	void Fill( int x0, int y0, int z0, int x1, int y1, int z1, int b ); // end not included
	int NumBlocks( void ) const;
	void OriginOffset( int out[3] ) const { out[0] = -sx * unit / 2; out[1] = -sy * unit / 2; out[2] = 0; }

	void Create( int size, int ground, int sky, int unit );
	void Save( std::vector<uint8_t> &out ) const;
	bool Load( const uint8_t *data, int len );
	static bool PeekHeader( const uint8_t *data, int len, std::string &title, int &blocks, int &size );

	// ray in block units; devices are hit only with hitDevices, glass and plants only with hitClear
	// (hitDevices + hitClear: plants are hit in the whole cell, to select them)
	bool Ray( const float org[3], const float dir[3], float maxDist, studioHit_t &hit, bool hitDevices = false, bool hitWater = false, bool hitClear = false ) const;

	// picture of the map (software, RGBA). transparent: no sky (icons)
	// row0, row1: only these lines (-1 = to the end), so a picture can be made over several frames
	void Render( uint8_t *rgba, int w, int h, const float org[3], float yaw, float pitch, float fov, int row0 = 0, int row1 = -1 ) const;
	void RenderOverview( uint8_t *rgba, int w, int h, int row0 = 0, int row1 = -1 ) const;

	bool Compile( std::vector<uint8_t> &bsp, const char *skyName, studioCompileInfo_t *info = 0 ) const;
	bool BotGraph( std::vector<uint8_t> &graph ) const; // walking points for YaPB
	// picture for the radar (8 bit BMP) and its text file; image: path of the picture written in the text
	void RadarMap( std::vector<uint8_t> &bmp, std::string &text, const char *image ) const;
	// empty sky box, big enough for every map: the level that runs while the map is being built
	static bool CompileShell( std::vector<uint8_t> &bsp, const char *skyName );
};

// picture of one block (isometric), RGBA
void Studio_RenderIcon( int block, uint8_t *rgba, int size );
// uncompressed 32 or 24 bit TGA in memory
void Studio_MakeTGA( std::vector<uint8_t> &out, const uint8_t *rgba, int w, int h, bool alpha = true );

#endif // PCSTUDIOMAP_H
