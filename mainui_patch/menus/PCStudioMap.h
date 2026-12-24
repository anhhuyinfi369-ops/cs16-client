/*
PCStudioMap.h -- [cs16-studio] map builder: block grid, textures, map file and .bsp compiler

A studio map is a grid of cells, one block = 40 units. It is kept in its own file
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

#define STU_UNIT   40   // size of a block (a jump of 45 climbs one block, 2 blocks are higher than a player)
#define STU_TEX    32   // texture size
#define STU_MAXXY  64
#define STU_HEIGHT 24
#define STU_COMPILER_VERSION "1" // written in the .bsp: another number = maps are compiled again

// blocks (values stored in the map file: never renumber)
enum
{
	STU_AIR = 0,
	STU_GRASS, STU_DIRT, STU_STONE, STU_BRICK, STU_PLANK, STU_CRATE, STU_METAL, STU_SANDSTONE,
	STU_SAND, STU_LOG, STU_LEAVES, STU_CONCRETE, STU_LAMP, STU_GRAYBRICK, STU_WATER, STU_SNOW,
	STU_LASTBLOCK = STU_SNOW,

	// devices: not solid, become entities
	STU_DEV_CT = 32, STU_DEV_T, STU_DEV_BOMBA, STU_DEV_BOMBB, STU_DEV_BUY, STU_DEV_LADDER,
	STU_LASTDEV = STU_DEV_LADDER
};

enum
{
	STUT_GRASS = 0, STUT_GRASSSIDE, STUT_DIRT, STUT_STONE, STUT_BRICK, STUT_PLANK, STUT_CRATE, STUT_METAL,
	STUT_SANDSTONE, STUT_SAND, STUT_LOGTOP, STUT_LOG, STUT_LEAVES, STUT_CONCRETE, STUT_LAMP, STUT_GRAYBRICK,
	STUT_WATER, STUT_SNOW, STUT_BOMBA, STUT_BOMBB, STUT_LADDER,
	STUT_DEV_CT, STUT_DEV_T, STUT_DEV_A, STUT_DEV_B, STUT_DEV_BUY, STUT_DEV_LADDER,
	STUT_COUNT
};

enum { STU_SKY_DAY = 0, STU_SKY_DUSK, STU_SKY_NIGHT, STU_SKY_COUNT };
enum { STU_GROUND_GRASS = 0, STU_GROUND_DESERT, STU_GROUND_HILLS, STU_GROUND_ISLAND, STU_GROUND_FORT, STU_GROUND_COUNT };

inline bool Studio_IsDevice( int b ) { return b >= STU_DEV_CT && b <= STU_LASTDEV; }
inline bool Studio_IsSolid( int b ) { return b > STU_AIR && b <= STU_LASTBLOCK && b != STU_WATER; }
inline bool Studio_IsValid( int b ) { return ( b >= STU_AIR && b <= STU_LASTBLOCK ) || Studio_IsDevice( b ); }

const char *Studio_BlockName( int block );              // English key, translated by the menu
int Studio_BlockTexture( int block, int side );         // side: 0 top, 1 side, 2 bottom
const uint8_t *Studio_TextureRGBA( int tex );           // STU_TEX x STU_TEX x 4

struct studioHit_t
{
	int cell[3];
	int axis, dir;     // normal of the side that was hit: dir (-1 / +1) on axis
	float dist;        // in blocks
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
	CStudioMap() : sx( 0 ), sy( 0 ), sz( 0 ), sky( 0 ) {}

	std::string title;   // name shown to the player (UTF-8)
	int sx, sy, sz;
	int sky;
	std::vector<uint8_t> cells;

	bool Inside( int x, int y, int z ) const { return x >= 0 && y >= 0 && z >= 0 && x < sx && y < sy && z < sz; }
	int Index( int x, int y, int z ) const { return ( z * sy + y ) * sx + x; }
	int Get( int x, int y, int z ) const { return Inside( x, y, z ) ? cells[Index( x, y, z )] : 0; }
	bool Solid( int x, int y, int z ) const { return Studio_IsSolid( Get( x, y, z )); }
	void Set( int x, int y, int z, int b ) { if( Inside( x, y, z )) cells[Index( x, y, z )] = (uint8_t)b; }
	void Fill( int x0, int y0, int z0, int x1, int y1, int z1, int b ); // end not included
	int NumBlocks( void ) const;
	void OriginOffset( int out[3] ) const { out[0] = -sx * STU_UNIT / 2; out[1] = -sy * STU_UNIT / 2; out[2] = 0; }

	void Create( int size, int ground, int sky );
	void Save( std::vector<uint8_t> &out ) const;
	bool Load( const uint8_t *data, int len );
	static bool PeekHeader( const uint8_t *data, int len, std::string &title, int &blocks, int &size );

	// ray in block units; devices are hit only with hitDevices
	bool Ray( const float org[3], const float dir[3], float maxDist, studioHit_t &hit, bool hitDevices = false, bool hitWater = false ) const;

	// picture of the map (software, RGBA). transparent: no sky (icons)
	void Render( uint8_t *rgba, int w, int h, const float org[3], float yaw, float pitch, float fov ) const;
	void RenderOverview( uint8_t *rgba, int w, int h ) const;

	bool Compile( std::vector<uint8_t> &bsp, const char *skyName, studioCompileInfo_t *info = 0 ) const;
	// empty sky box of the same size: the level that runs while the map is being built
	static bool CompileShell( std::vector<uint8_t> &bsp, int sx, int sy, int sz, const char *skyName );
};

// picture of one block (isometric), RGBA
void Studio_RenderIcon( int block, uint8_t *rgba, int size );
// uncompressed 32 bit TGA in memory, for PIC_Load
void Studio_MakeTGA( std::vector<uint8_t> &out, const uint8_t *rgba, int w, int h );

#endif // PCSTUDIOMAP_H
