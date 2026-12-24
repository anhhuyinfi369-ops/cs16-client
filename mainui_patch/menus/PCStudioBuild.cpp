/*
PCStudioBuild.cpp -- [cs16-studio] map builder: the build screen

The builder runs in an empty level (maps/studio/_xay.bsp, a sky box). The client asks this file
for the camera and the triangles of the blocks (public/cl_dll/IStudioBuild.h) and passes every
finger to it; the buttons are drawn here, over the game, with the classic window style.

Positions of the camera and of the player are in blocks, map corner = 0.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "extdll_menu.h"
#include "BaseMenu.h"
#include "Utils.h"
#include "keydefs.h"
#include "PCScheme.h"
#include "PCStudio.h"
#include "cl_dll/IStudioBuild.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>

#define SHELL_NAME   "studio/_xay"
#define TOUCH_TMP    "studio_touch_tmp.cfg"
#define CHUNK        16
#define MAX_FINGERS  10
#define UNDO_STEPS   200
#define UNDO_CELLS   3000000
#define REACH        40.0f
#define PLAYER_R     16.0f   // units
#define PLAYER_H     72.0f
#define PLAYER_EYE   64.0f
#define PLAYER_STEP  18.0f
#define AUTOSAVE_SEC 45.0f

enum { SHAPE_FULL = 0, SHAPE_STAIRS, SHAPE_SLOPE, SHAPE_GENTLE, SHAPE_HALF, SHAPE_COUNT }; // buttons of the build screen
enum { TOOL_SINGLE = 0, TOOL_FILL, TOOL_COPY, TOOL_PICK, TOOL_COUNT };
enum { MODAL_NONE = 0, MODAL_BLOCKS, MODAL_SETTINGS, MODAL_LEAVE };
enum { TAKEN_LOOK = -2, TAKEN_STICK = -3, TAKEN_UI = -4 }; // finger owners that are not buttons

struct studioFinger_t
{
	bool used, down, pressed, released;
	int id;
	int owner;         // 0 = nobody yet, > 0 button, < 0 see above
	float x, y;        // pixels
	float sx, sy;      // where it went down
	float dx, dy;      // moved since the last frame
	float rawY;        // last y as the engine gave it
};

struct studioChange_t { int index; uint8_t before, after; };
typedef std::vector<studioChange_t> studioStep_t;

struct studioChunk_t
{
	bool dirty;
	std::vector<std::vector<studioVert_t> > verts; // one list per texture
	float mins[3], maxs[3];
};

static int Clamp( int v, int lo, int hi ) { return v < lo ? lo : ( v > hi ? hi : v ); }
static float ClampF( float v, float lo, float hi ) { return v < lo ? lo : ( v > hi ? hi : v ); }

class CStudioBuild : public IStudioBuild
{
public:
	CStudioBuild();

	// IStudioBuild
	bool Running( const char *levelName ) override;
	void Touch( int type, int finger, float x, float y, float dx, float dy ) override;
	bool Key( int key, bool down ) override;
	void Camera( float origin[3], float angles[3] ) override;
	int  Batches( const studioBatch_t **list ) override;
	int  NumTextures( void ) override { return STUT_COUNT; }
	const unsigned char *GetTexture( int index, int *w, int *h ) override { *w = *h = STU_TEX; return Studio_TextureRGBA( index ); }

	bool Start( const char *mapId );
	void Frame( void );
	bool IsActive( void ) const { return m_bActive || m_bPending; }

private:
	// map and editing
	CStudioMap m_map;
	std::string m_id;
	bool m_bPending;            // the level is loading
	bool m_bActive;
	bool m_bDirty;              // not saved yet
	int  m_iBlocks;
	double m_flAutosave;
	std::vector<studioStep_t> m_undo, m_redo;
	studioStep_t m_step;
	void SetCell( int x, int y, int z, int b );
	void EndStep( void );
	void Revert( bool redo );
	void MarkDirty( int x, int y );

	// view
	float m_pos[3], m_vel[3], m_yaw, m_pitch; // m_pos: the eye
	bool m_bFly, m_bGround;
	double m_flLastMove;
	float m_stick[2];
	bool m_bUp, m_bDown, m_bJump;
	bool m_keys[256];
	void Move( float dt );
	bool Blocked( const float p[3] ) const;
	float Eye( void ) const { return PLAYER_EYE / m_map.unit; }

	// tools
	int m_iTool, m_iSlot;
	int m_hotbar[8];
	int m_iShape, m_iTurn;      // shape of the new blocks, quarter turns added to the view direction
	int BlockAt( const int cell[3] ) const; // block with the chosen shape for this cell
	int ShapeDir( void ) const;
	int m_iMarks;               // corners set for fill / copy
	int m_mark[2][3];
	std::vector<uint8_t> m_clip;
	int m_clipSize[3];
	bool m_bTarget, m_bHit;
	int m_target[3];            // cell for a new block
	int m_hitCell[3];           // block under the crosshair
	double m_flNextAct;
	void Aim( void );
	void Act( bool place );
	void SetTool( int tool );
	void SaveMap( void );
	void PlayMap( void );
	void Leave( void );

	// triangles
	std::vector<studioChunk_t> m_chunks;
	int m_cx, m_cy;
	std::vector<studioBatch_t> m_batches;
	std::vector<studioVert_t> m_lines, m_devs;
	bool m_bDevsDirty;
	void BuildChunk( int cx, int cy );
	void AddShape( std::vector<std::vector<studioVert_t> > &out, int x, int y, int z, int block, const uint8_t col[4], bool hidden );
	void BuildDevices( void );
	void AddBox( std::vector<studioVert_t> &out, const float lo[3], const float hi[3], const uint8_t col[4], bool textured );
	void AddWireBox( const int lo[3], const int hi[3], const uint8_t col[4] );

	// fingers and buttons
	studioFinger_t m_fingers[MAX_FINGERS];
	float m_flTouchScale;       // engine y -> 0..1 of the screen
	bool m_bTouchScaleKnown;
	double m_flReadProfile;
	float m_k;                  // pixels per design unit (2000 x 920 screen)
	int m_iModal, m_iModalDrawing;
	int m_iTab, m_iPick;
	int U( float v ) const { return (int)( v * m_k + 0.5f ); }
	bool Held( int id, int x, int y, int w, int h, bool *pressed, bool *clicked );
	bool Btn( int id, int x, int y, int w, int h, const char *label, bool on = false, int px = 21, bool *held = NULL, bool *pressed = NULL );
	bool BlockCell( int id, int x, int y, int w, int h, int block, bool on );
	void DrawHud( void );
	void DrawBlocks( void );
	void DrawSettings( void );
	void DrawLeave( void );
	void Dialog( int x, int y, int w, int h, const char *title );
	void GroupBox( int x, int y, int w, int h, const char *title );
	void Text( int x, int y, int w, int h, const char *s, int px, unsigned int col, unsigned int justify );

	pcFont_t m_fonts[12];
	HFont Font( int px );
	HIMAGE Icon( int block );
	HIMAGE m_icons[256];
	HIMAGE m_hRing, m_hKnob;

	char m_szNote[128];
	double m_flNoteEnd;
	void Note( const char *text, float sec = 2.5f );
	int m_iPlayDelay;           // frames until the map is compiled (the note is drawn first)
};

static CStudioBuild s_Build;
EXPOSE_SINGLE_INTERFACE_GLOBALVAR( CStudioBuild, IStudioBuild, STUDIOBUILD_INTERFACE_VERSION, s_Build );

bool UI_PCStudio_Build( const char *id ) { return s_Build.Start( id ); }
bool UI_PCStudio_Building( void ) { return s_Build.IsActive(); }
void UI_PCStudio_Frame( void ) { s_Build.Frame(); }

CStudioBuild::CStudioBuild()
{
	static const int def[8] = { STU_STONE, STU_BRICK, STU_PLANK, STU_CRATE, STU_SANDSTONE, STU_GRASS, STU_LAMP, STU_CONCRETE };
	memcpy( m_hotbar, def, sizeof( m_hotbar ));
	m_bPending = m_bActive = m_bDirty = false;
	m_iBlocks = 0;
	m_flAutosave = m_flLastMove = m_flNextAct = m_flReadProfile = m_flNoteEnd = 0;
	memset( m_pos, 0, sizeof( m_pos )); memset( m_vel, 0, sizeof( m_vel ));
	m_yaw = m_pitch = 0;
	m_bFly = true; m_bGround = false;
	m_stick[0] = m_stick[1] = 0;
	m_bUp = m_bDown = m_bJump = false;
	memset( m_keys, 0, sizeof( m_keys ));
	m_iTool = 0; m_iSlot = 0; m_iMarks = 0; m_iShape = SHAPE_FULL; m_iTurn = 0;
	memset( m_mark, 0, sizeof( m_mark )); memset( m_clipSize, 0, sizeof( m_clipSize ));
	m_bTarget = m_bHit = false;
	memset( m_target, 0, sizeof( m_target )); memset( m_hitCell, 0, sizeof( m_hitCell ));
	m_cx = m_cy = 0;
	m_bDevsDirty = true;
	memset( m_fingers, 0, sizeof( m_fingers ));
	m_flTouchScale = 1.0f; m_bTouchScaleKnown = false;
	m_k = 1.0f;
	m_iModal = m_iModalDrawing = MODAL_NONE;
	m_iTab = 0; m_iPick = STU_STONE;
	memset( m_icons, 0, sizeof( m_icons ));
	m_hRing = m_hKnob = 0;
	m_szNote[0] = 0;
	m_iPlayDelay = 0;
}

// ---------------------------------------------------------------------------
// start / end
// ---------------------------------------------------------------------------
bool CStudioBuild::Start( const char *mapId )
{
	CStudioMap map;
	if( !Studio_LoadMap( mapId, map ))
		return false;

	// newer copy written by the autosave (the game was closed before Save)
	bool recovered = false;
	char path[128];
	snprintf( path, sizeof( path ), "maps/studio/%s.auto", mapId );
	CStudioMap autosave;
	if( EngFuncs::FileExists( path, true ) && Studio_LoadFile( path, autosave ))
	{
		map = autosave;
		recovered = true;
	}

	std::vector<uint8_t> bsp;
	if( !CStudioMap::CompileShell( bsp, map.sx, map.sy, map.sz, Studio_SkyName( map.sky )))
		return false;
	if( !EngFuncs::COM_SaveFile( "maps/" SHELL_NAME ".bsp", &bsp[0], (int)bsp.size( )))
		return false;

	m_map = map;
	m_id = mapId;
	m_iBlocks = m_map.NumBlocks();
	m_undo.clear(); m_redo.clear(); m_step.clear();
	m_bDirty = recovered;
	m_iMarks = 0;
	m_iTool = TOOL_SINGLE;
	m_iModal = MODAL_NONE;
	m_clip.clear();

	// chunks
	m_cx = ( m_map.sx + CHUNK - 1 ) / CHUNK;
	m_cy = ( m_map.sy + CHUNK - 1 ) / CHUNK;
	m_chunks.assign( m_cx * m_cy, studioChunk_t( ));
	for( size_t i = 0; i < m_chunks.size(); i++ ) m_chunks[i].dirty = true;
	m_bDevsDirty = true;

	// look at the map from a corner
	int top = 0;
	for( int z = 0; z < m_map.sz; z++ ) for( int y = 0; y < m_map.sy / 4; y++ ) for( int x = 0; x < m_map.sx / 4; x++ )
		if( m_map.Get( x, y, z )) top = z;
	m_pos[0] = m_map.sx * 0.2f; m_pos[1] = m_map.sy * 0.14f; m_pos[2] = std::min( top + 4.5f, m_map.sz - 0.5f );
	m_yaw = 47; m_pitch = 14;
	m_vel[0] = m_vel[1] = m_vel[2] = 0;
	m_bFly = true;

	m_bPending = true;
	m_bActive = false;
	m_iPlayDelay = 0;
	m_flReadProfile = 0;
	m_bTouchScaleKnown = false;

	if( EngFuncs::GetCvarFloat( "host_serverstate" ))
		EngFuncs::HostEndGame( "map builder" );
	EngFuncs::CvarSetValue( "deathmatch", 1.0f );

	// no bots, no round end, nobody else
	const char *cfg = "// written by the map builder (cs16-client)\nbot_quota 0\nyb_quota 0\nmp_timelimit 0\nmp_fraglimit 0\nmp_autokick 0\nsv_restartround 0\n";
	EngFuncs::COM_SaveFile( "pcmenu_studio.cfg", cfg, (int)strlen( cfg ));
	EngFuncs::CvarSetString( "_ui_autojoin", "0" );
	EngFuncs::PlayBackgroundTrack( NULL, NULL );
	EngFuncs::ClientCmd( false, "disconnect;menu_connectionprogress localserver\n" );
	UI_PCLoading_StartMap( "sv_lan 1;maxplayers 2;latch;map " SHELL_NAME ";exec pcmenu_studio.cfg\n" );

	Note( recovered ? "The copy that was saved automatically is open" : "Hold Place to build a row of blocks", 5.0f );
	m_iShape = SHAPE_FULL; m_iTurn = 0;
	return true;
}

bool CStudioBuild::Running( const char *levelName )
{
	if( !m_bPending && !m_bActive ) return false;
	const bool ours = levelName && strstr( levelName, SHELL_NAME );
	if( m_bPending && ours )
	{
		m_bPending = false;
		m_bActive = true;
		m_flLastMove = 0;
		m_flAutosave = gpGlobals->time + AUTOSAVE_SEC;
		memset( m_fingers, 0, sizeof( m_fingers ));
		memset( m_keys, 0, sizeof( m_keys ));
		// the touch profile gives the scale of y (see Touch)
		EngFuncs::ClientCmd( false, "touch_exportconfig \"" TOUCH_TMP "\"\n" );
		m_flReadProfile = gpGlobals->time + 0.3;
	}
	else if( m_bActive && !ours )
		m_bActive = false;
	return m_bActive;
}

void CStudioBuild::Leave( void )
{
	char path[128];
	snprintf( path, sizeof( path ), "maps/studio/%s.auto", m_id.c_str( ));
	if( EngFuncs::FileExists( path, true )) EngFuncs::DeleteFile( path );
	m_bActive = m_bPending = false;
	m_iModal = MODAL_NONE;
	m_chunks.clear();
	m_undo.clear(); m_redo.clear();
}

void CStudioBuild::SaveMap( void )
{
	if( Studio_SaveMap( m_id.c_str(), m_map ))
	{
		m_bDirty = false;
		char path[128];
		snprintf( path, sizeof( path ), "maps/studio/%s.auto", m_id.c_str( ));
		if( EngFuncs::FileExists( path, true )) EngFuncs::DeleteFile( path );
		Note( "Map saved" );
	}
	else Note( "The map could not be saved (storage full or not writable)", 5.0f );
}

void CStudioBuild::PlayMap( void )
{
	SaveMap();
	if( m_bDirty ) return;
	CStudioMap map = m_map;
	std::string id = m_id;
	if( Studio_Play( id.c_str(), &map ))
		Leave();
	else
		Note( "There is no place to stand: put some solid blocks on the map first", 5.0f );
}

void CStudioBuild::Note( const char *text, float sec )
{
	Q_strncpy( m_szNote, text, sizeof( m_szNote ));
	m_flNoteEnd = gpGlobals->time + sec;
}

// ---------------------------------------------------------------------------
// editing
// ---------------------------------------------------------------------------
void CStudioBuild::MarkDirty( int x, int y )
{
	// the light in the corners also depends on the cells next to a chunk
	for( int j = ( y - 1 ) / CHUNK; j <= ( y + 1 ) / CHUNK; j++ ) for( int i = ( x - 1 ) / CHUNK; i <= ( x + 1 ) / CHUNK; i++ )
		if( i >= 0 && j >= 0 && i < m_cx && j < m_cy ) m_chunks[j * m_cx + i].dirty = true;
}

void CStudioBuild::SetCell( int x, int y, int z, int b )
{
	if( !m_map.Inside( x, y, z )) return;
	studioChange_t c;
	c.index = m_map.Index( x, y, z );
	c.before = m_map.cells[c.index];
	c.after = (uint8_t)b;
	if( c.before == c.after ) return;
	m_map.cells[c.index] = c.after;
	m_iBlocks += ( c.after != 0 ) - ( c.before != 0 );
	m_step.push_back( c );
	MarkDirty( x, y );
	m_bDevsDirty |= Studio_IsDevice( c.before ) || Studio_IsDevice( c.after );
}

void CStudioBuild::EndStep( void )
{
	if( m_step.empty( )) return;
	m_undo.push_back( m_step );
	m_step.clear();
	m_redo.clear();
	m_bDirty = true;
	size_t total = 0;
	for( size_t i = 0; i < m_undo.size(); i++ ) total += m_undo[i].size();
	while( m_undo.size() > 1 && ( m_undo.size() > UNDO_STEPS || total > UNDO_CELLS ))
	{
		total -= m_undo[0].size();
		m_undo.erase( m_undo.begin( ));
	}
}

void CStudioBuild::Revert( bool redo )
{
	std::vector<studioStep_t> &from = redo ? m_redo : m_undo, &to = redo ? m_undo : m_redo;
	if( from.empty( )) return;
	studioStep_t s = from.back();
	from.pop_back();
	for( size_t n = 0; n < s.size(); n++ )
	{
		const studioChange_t &c = s[redo ? n : s.size() - 1 - n];
		const uint8_t old = m_map.cells[c.index], v = redo ? c.after : c.before;
		m_map.cells[c.index] = v;
		m_iBlocks += ( v != 0 ) - ( old != 0 );
		MarkDirty( c.index % m_map.sx, c.index / m_map.sx % m_map.sy );
		m_bDevsDirty |= Studio_IsDevice( old ) || Studio_IsDevice( v );
	}
	to.push_back( s );
	m_bDirty = true;
}

void CStudioBuild::SetTool( int tool )
{
	m_iTool = tool;
	m_iMarks = 0;
	switch( tool )
	{
	case TOOL_FILL: Note( m_iShape != SHAPE_FULL && m_iShape != SHAPE_HALF ? "Low corner, then high corner: builds the whole stairs or ramp" : "Place = first corner, then second corner. Break = clear the area", 5.0f ); break;
	case TOOL_COPY: Note( "Place = first corner, second corner, then paste. Break = start again", 5.0f ); break;
	case TOOL_PICK: Note( "Place = take the block under the crosshair", 4.0f ); break;
	default: break;
	}
}

// what the crosshair points at
void CStudioBuild::Aim( void )
{
	const float d2r = 3.14159265f / 180.0f;
	const float dir[3] = { cosf( m_pitch * d2r ) * cosf( m_yaw * d2r ), cosf( m_pitch * d2r ) * sinf( m_yaw * d2r ), -sinf( m_pitch * d2r ) };
	studioHit_t h;
	m_bHit = m_map.Ray( m_pos, dir, REACH, h, true, true );
	m_bTarget = false;
	if( m_bHit )
	{
		for( int a = 0; a < 3; a++ ) m_target[a] = m_hitCell[a] = h.cell[a];
		m_target[h.axis] += h.dir;
		m_bTarget = m_map.Inside( m_target[0], m_target[1], m_target[2] );
		return;
	}
	// nothing there: the floor of an empty map, or a free cell in front of the player
	if( dir[2] < -0.02f )
	{
		float t = m_pos[2] / -dir[2];
		if( t < REACH )
		{
			m_target[0] = (int)floorf( m_pos[0] + dir[0] * t ); m_target[1] = (int)floorf( m_pos[1] + dir[1] * t ); m_target[2] = 0;
			m_bTarget = m_map.Inside( m_target[0], m_target[1], 0 );
		}
	}
	if( !m_bTarget )
	{
		for( int a = 0; a < 3; a++ ) m_target[a] = (int)floorf( m_pos[a] + dir[a] * 5.0f );
		m_bTarget = m_map.Inside( m_target[0], m_target[1], m_target[2] );
	}
}

// direction in which new stairs go up: where the player looks, plus the turns
int CStudioBuild::ShapeDir( void ) const
{
	return ( (int)floorf( m_yaw / 90.0f + 0.5f ) + m_iTurn ) & 3;
}

static int GentleHalf( int block, bool high, int dir ) { return Studio_MakeShape( block, high ? STU_SLOPE_HIGH : STU_SLOPE_LOW, dir ); }

int CStudioBuild::BlockAt( const int c[3] ) const
{
	const int block = m_hotbar[m_iSlot], dir = ShapeDir();
	if( m_iShape == SHAPE_FULL || !Studio_MakeShape( block, STU_HALF, 0 )) return block;
	if( m_iShape == SHAPE_STAIRS ) return Studio_MakeShape( block, STU_STAIRS, dir );
	if( m_iShape == SHAPE_SLOPE ) return Studio_MakeShape( block, STU_SLOPE, dir );
	if( m_iShape == SHAPE_HALF ) return Studio_MakeShape( block, STU_HALF, 0 );
	// the gentle slope needs two blocks: the second half is put behind a first half
	static const int dx[4] = { 1, 0, -1, 0 }, dy[4] = { 0, 1, 0, -1 };
	const int b = m_map.Get( c[0] - dx[dir], c[1] - dy[dir], c[2] );
	return GentleHalf( block, Studio_IsShape( b ) && Studio_ShapeKind( b ) == STU_SLOPE_LOW && Studio_ShapeDir( b ) == dir, dir );
}

void CStudioBuild::Act( bool place )
{
	Aim();
	const int block = BlockAt( m_target );

	if( m_iTool == TOOL_PICK && place )
	{
		if( !m_bHit ) return;
		const int b = m_map.Get( m_hitCell[0], m_hitCell[1], m_hitCell[2] );
		m_hotbar[m_iSlot] = Studio_ShapeMaterial( b );
		static const int shapes[STU_KINDS] = { SHAPE_STAIRS, SHAPE_SLOPE, SHAPE_GENTLE, SHAPE_GENTLE, SHAPE_HALF };
		m_iShape = Studio_IsShape( b ) ? shapes[Studio_ShapeKind( b )] : SHAPE_FULL;
		SetTool( TOOL_SINGLE );
		return;
	}
	if( m_iTool == TOOL_COPY && !place )
	{
		m_iMarks = 0;
		m_clip.clear();
		return;
	}
	if( m_iTool == TOOL_FILL || m_iTool == TOOL_COPY )
	{
		// corners: the block itself when copying or clearing, the free cell when filling
		const bool onBlock = m_bHit && ( m_iTool == TOOL_COPY ? m_iMarks < 2 : !place );
		if( !onBlock && !m_bTarget ) return;
		const int *c = onBlock ? m_hitCell : m_target;

		if( m_iMarks < 2 ) memcpy( m_mark[m_iMarks], c, sizeof( m_mark[0] ));
		if( m_iMarks == 0 ) { m_iMarks = 1; return; }

		int lo[3], hi[3];
		if( m_iMarks == 1 )
			for( int a = 0; a < 3; a++ ) { lo[a] = std::min( m_mark[0][a], m_mark[1][a] ); hi[a] = std::max( m_mark[0][a], m_mark[1][a] ) + 1; }

		if( m_iTool == TOOL_FILL )
		{
			const int dir = ShapeDir(), a = dir & 1;
			const bool sloped = place && Studio_IsShape( block ) && m_iShape != SHAPE_HALF, flight = sloped && hi[2] - lo[2] > 1;
			for( int z = lo[2]; z < hi[2]; z++ ) for( int y = lo[1]; y < hi[1]; y++ ) for( int x = lo[0]; x < hi[0]; x++ )
			{
				if( !sloped ) { SetCell( x, y, z, place ? block : STU_AIR ); continue; }
				// one layer: all blocks; more layers: stairs or a ramp over the whole area, solid below,
				// and the blocks that are already there stay
				const int t = dir >= 2 ? hi[a] - 1 - ( a ? y : x ) : ( a ? y : x ) - lo[a];
				const int shape = m_iShape == SHAPE_GENTLE ? GentleHalf( block, ( t & 1 ) != 0, dir ) : block;
				const int top = lo[2] + ( m_iShape == SHAPE_GENTLE ? t / 2 : t );
				if( !flight ) SetCell( x, y, z, shape );
				else if( z <= top && !m_map.Get( x, y, z )) SetCell( x, y, z, z == top ? shape : Studio_ShapeMaterial( block ));
			}
			m_iMarks = 0;
			EndStep();
		}
		else if( m_iMarks == 1 )
		{
			m_clip.clear();
			for( int z = lo[2]; z < hi[2]; z++ ) for( int y = lo[1]; y < hi[1]; y++ ) for( int x = lo[0]; x < hi[0]; x++ )
				m_clip.push_back( (uint8_t)m_map.Get( x, y, z ));
			for( int a = 0; a < 3; a++ ) m_clipSize[a] = hi[a] - lo[a];
			m_iMarks = 2;
			Note( "Copied. Place = paste here", 4.0f );
		}
		else if( !m_clip.empty( ))
		{
			size_t i = 0;
			for( int z = 0; z < m_clipSize[2]; z++ ) for( int y = 0; y < m_clipSize[1]; y++ ) for( int x = 0; x < m_clipSize[0]; x++, i++ )
				if( m_clip[i] ) SetCell( c[0] + x, c[1] + y, c[2] + z, m_clip[i] );
			EndStep();
		}
		return;
	}

	if( place )
	{
		if( !m_bTarget || m_iTool == TOOL_PICK ) return;
		if( !m_bFly && ( Studio_IsSolid( block ) || Studio_IsShape( block )))
		{
			// not into the player
			const int old = m_map.Get( m_target[0], m_target[1], m_target[2] );
			m_map.Set( m_target[0], m_target[1], m_target[2], block );
			const bool in = Blocked( m_pos );
			m_map.Set( m_target[0], m_target[1], m_target[2], old );
			if( in ) return;
		}
		SetCell( m_target[0], m_target[1], m_target[2], block );
	}
	else if( m_bHit )
		SetCell( m_hitCell[0], m_hitCell[1], m_hitCell[2], STU_AIR );
	EndStep();
}

// ---------------------------------------------------------------------------
// camera
// ---------------------------------------------------------------------------
bool CStudioBuild::Blocked( const float p[3] ) const
{
	const float r = PLAYER_R / m_map.unit, feet = p[2] - Eye() + 0.001f, head = feet + PLAYER_H / m_map.unit - 0.002f;
	for( int z = (int)floorf( feet ); z <= (int)floorf( head ); z++ )
		for( int y = (int)floorf( p[1] - r ); y <= (int)floorf( p[1] + r ); y++ )
			for( int x = (int)floorf( p[0] - r ); x <= (int)floorf( p[0] + r ); x++ )
			{
				if( z < 0 || m_map.Solid( x, y, z )) return true;
				const int b = m_map.Get( x, y, z );
				if( Studio_IsShape( b ) && feet < z + Studio_ShapeTop( b, p[0] - r - x, p[1] - r - y, p[0] + r - x, p[1] + r - y )) return true;
			}
	return false;
}

void CStudioBuild::Move( float dt )
{
	const float d2r = 3.14159265f / 180.0f;
	float f = m_stick[1], s = m_stick[0];
	if( m_keys['w'] ) f += 1; 
	if( m_keys['s'] ) f -= 1;
	if( m_keys['d'] ) s += 1;
	if( m_keys['a'] ) s -= 1;
	const float l = sqrtf( f * f + s * s );
	if( l > 1.0f ) { f /= l; s /= l; }
	const bool up = m_bUp || m_keys[K_SPACE], down = m_bDown || m_keys[K_CTRL];

	const float speed = m_bFly ? ClampF( EngFuncs::GetCvarFloat( "ui_studio_speed" ), 2.0f, 40.0f ) : 250.0f / m_map.unit;
	const float cy = cosf( m_yaw * d2r ), sy = sinf( m_yaw * d2r );
	const float want[2] = { ( cy * f + sy * s ) * speed, ( sy * f - cy * s ) * speed };

	if( m_bFly )
	{
		const float a = ClampF( dt * 12.0f, 0.0f, 1.0f );
		m_vel[0] += ( want[0] - m_vel[0] ) * a;
		m_vel[1] += ( want[1] - m_vel[1] ) * a;
		m_vel[2] += (( up ? speed * 0.7f : 0.0f ) - ( down ? speed * 0.7f : 0.0f ) - m_vel[2] ) * a;
		const float lim[3] = { (float)m_map.sx, (float)m_map.sy, (float)m_map.sz };
		for( int k = 0; k < 3; k++ )
			m_pos[k] = ClampF( m_pos[k] + m_vel[k] * dt, 0.3f, lim[k] - 0.3f );
		return;
	}

	// walking: same sizes, gravity and jump as in the game
	const float unit = (float)m_map.unit, step = ( PLAYER_STEP + 0.5f ) / unit, radius = PLAYER_R / unit;
	m_vel[0] = want[0]; m_vel[1] = want[1];
	bool stood = m_bGround; // follows stairs and slopes down
	if( m_bGround && ( m_bJump || up )) { m_vel[2] = 268.3f / unit; stood = false; }
	m_vel[2] -= 800.0f / unit * dt;
	m_vel[2] = std::max( m_vel[2], -1600.0f / unit );
	const int steps = 1 + (int)( std::max( std::max( fabsf( m_vel[0] ), fabsf( m_vel[1] )), fabsf( m_vel[2] )) * dt / 0.2f );
	const float h = dt / steps;
	m_bGround = false;
	for( int i = 0; i < steps; i++ )
	{
		for( int a = 0; a < 2; a++ )
		{
			float p[3] = { m_pos[0], m_pos[1], m_pos[2] };
			p[a] = ClampF( p[a] + m_vel[a] * h, radius, ( a ? m_map.sy : m_map.sx ) - radius );
			if( Blocked( p ))
			{
				// up a step or a slope, by no more than needed
				float lo = 0.0f, hi = step;
				p[2] = m_pos[2] + hi;
				if( !( stood || m_bGround ) || Blocked( p )) continue;
				for( int k = 0; k < 8; k++ )
				{
					const float mid = ( lo + hi ) * 0.5f;
					p[2] = m_pos[2] + mid;
					if( Blocked( p )) lo = mid; else hi = mid;
				}
				p[2] = m_pos[2] + hi;
			}
			m_pos[a] = p[a]; m_pos[2] = p[2];
		}
		float down = -m_vel[2] * h;
		if( stood && m_vel[2] <= 0 ) down = std::max( down, step );
		float p[3] = { m_pos[0], m_pos[1], m_pos[2] - down };
		if( !Blocked( p )) { m_pos[2] -= stood && m_vel[2] <= 0 ? -m_vel[2] * h : down; stood = false; continue; }
		if( m_vel[2] <= 0 )
		{
			m_bGround = stood = true;
			float lo = 0.0f, hi = down; // lo is free, hi is blocked
			for( int k = 0; k < 10; k++ )
			{
				const float mid = ( lo + hi ) * 0.5f;
				p[2] = m_pos[2] - mid;
				if( Blocked( p )) hi = mid; else lo = mid;
			}
			if( !Blocked( m_pos )) m_pos[2] -= lo;
		}
		m_vel[2] = 0;
	}
	m_pos[2] = std::min( m_pos[2], m_map.sz - 0.3f );
}

void CStudioBuild::Camera( float org[3], float ang[3] )
{
	const double now = gpGlobals->time;
	const float dt = m_flLastMove > 0 ? ClampF( (float)( now - m_flLastMove ), 0.0f, 0.1f ) : 0.0f;
	m_flLastMove = now;
	Move( dt );
	int off[3];
	m_map.OriginOffset( off );
	for( int a = 0; a < 3; a++ ) org[a] = m_pos[a] * m_map.unit + off[a];
	ang[0] = m_pitch; ang[1] = m_yaw; ang[2] = 0;
}

// ---------------------------------------------------------------------------
// triangles
// ---------------------------------------------------------------------------
static const float s_shade[6] = { 0.80f, 0.80f, 0.68f, 0.68f, 1.0f, 0.55f }; // by side

static void AddQuad( std::vector<studioVert_t> &out, int side, float at, float u0, float v0, float u1, float v1,
	const int off[3], int unit, const uint8_t bright[4], uint8_t alpha )
{
	const int a = side / 2, u = a == 0 ? 1 : 0, v = a == 2 ? 1 : 2;
	const float uu[4] = { u0, u1, u1, u0 }, vv[4] = { v0, v0, v1, v1 };
	// the diagonal goes through the brighter pair, so dark corners look the same everywhere
	const int rot = ( bright[0] + bright[2] < bright[1] + bright[3] ) ? 1 : 0;
	for( int i = 0; i < 4; i++ )
	{
		const int c = ( i + rot ) & 3;
		studioVert_t q;
		float p[3];
		p[a] = at; p[u] = uu[c]; p[v] = vv[c];
		for( int k = 0; k < 3; k++ ) q.pos[k] = p[k] * unit + off[k];
		q.uv[0] = a == 0 ? p[1] : p[0];
		q.uv[1] = a == 2 ? -p[1] : -p[2];
		q.color[0] = q.color[1] = q.color[2] = bright[c];
		q.color[3] = alpha;
		q.side = (uint8_t)side;
		out.push_back( q );
	}
}

// hidden: leave out the sides that lie on a whole block or on the same shape next to it
void CStudioBuild::AddShape( std::vector<std::vector<studioVert_t> > &out, int x, int y, int z, int block, const uint8_t col[4], bool hidden )
{
	int off[3];
	m_map.OriginOffset( off );
	studioQuad_t quads[20];
	const int n = Studio_ShapeQuads( block, quads ), cell[3] = { x, y, z };
	for( int i = 0; i < n; i++ )
	{
		const studioQuad_t &q = quads[i];
		const int a = q.side == 6 ? 2 : q.side / 2;
		if( hidden && q.border )
		{
			int c[3] = { x, y, z };
			c[a] += ( q.side & 1 ) ? -1 : 1;
			if( m_map.Solid( c[0], c[1], c[2] ) || c[2] < 0 ) continue;
			if( a < 2 && a != ( Studio_ShapeDir( block ) & 1 ) && m_map.Get( c[0], c[1], c[2] ) == block ) continue;
		}
		const int tex = Studio_BlockTexture( block, a == 2 ? ( q.side == 5 ? 2 : 0 ) : 1 );
		const float shade = q.side == 6 ? 0.92f : s_shade[q.side];
		for( int k = 0; k < 4; k++ )
		{
			studioVert_t v;
			float p[3];
			for( int j = 0; j < 3; j++ ) { p[j] = cell[j] + q.p[k][j]; v.pos[j] = p[j] * m_map.unit + off[j]; }
			v.uv[0] = a == 0 ? p[1] : p[0];
			v.uv[1] = a == 2 ? -p[1] : -p[2];
			for( int j = 0; j < 3; j++ ) v.color[j] = (uint8_t)( col[j] * shade );
			v.color[3] = col[3];
			v.side = (uint8_t)q.side;
			out[tex].push_back( v );
		}
	}
}

void CStudioBuild::BuildChunk( int cx, int cy )
{
	studioChunk_t &c = m_chunks[cy * m_cx + cx];
	c.dirty = false;
	c.verts.assign( STUT_COUNT, std::vector<studioVert_t>( ));

	int off[3];
	m_map.OriginOffset( off );
	const int lo[3] = { cx * CHUNK, cy * CHUNK, 0 };
	const int hi[3] = { std::min( lo[0] + CHUNK, m_map.sx ), std::min( lo[1] + CHUNK, m_map.sy ), m_map.sz };
	int topZ = 0;

	// highest solid block of every column: what is below it is drawn darker, like a shadow
	int roof[CHUNK + 2][CHUNK + 2];
	for( int y = -1; y <= CHUNK; y++ ) for( int x = -1; x <= CHUNK; x++ )
	{
		int z = m_map.sz - 1;
		while( z >= 0 && !m_map.Solid( lo[0] + x, lo[1] + y, z ) && !m_map.Shape( lo[0] + x, lo[1] + y, z )) z--;
		roof[y + 1][x + 1] = z;
	}

	for( int side = 0; side < 6; side++ )
	{
		const int a = side / 2, dir = ( side & 1 ) ? -1 : 1, u = a == 0 ? 1 : 0, v = a == 2 ? 1 : 2;
		const int nu = hi[u] - lo[u], nv = hi[v] - lo[v];
		std::vector<uint32_t> mask( nu * nv );
		for( int d = lo[a]; d < hi[a]; d++ )
		{
			bool any = false;
			for( int j = 0; j < nv; j++ ) for( int i = 0; i < nu; i++ )
			{
				int p[3], q[3];
				p[a] = d; p[u] = lo[u] + i; p[v] = lo[v] + j;
				q[0] = p[0]; q[1] = p[1]; q[2] = p[2];
				q[a] += dir;
				uint32_t &m = mask[j * nu + i];
				m = 0;
				const int b = m_map.Get( p[0], p[1], p[2] ), n = m_map.Get( q[0], q[1], q[2] );
				if( !b || Studio_IsDevice( b ) || Studio_IsShape( b )) continue; // shapes: below
				if( b == STU_WATER ? ( n == STU_WATER || Studio_IsSolid( n )) : Studio_IsSolid( n )) continue;
				if( q[2] < 0 ) continue; // under the map

				uint32_t ao = 0; // 2 bits for each corner, 3 = open
				if( b == STU_WATER || b == STU_LAMP ) ao = 0xFF;
				else for( int k = 0; k < 4; k++ )
				{
					const int du = ( k == 1 || k == 2 ) ? 1 : -1, dv = k >= 2 ? 1 : -1;
					int r[3] = { q[0], q[1], q[2] };
					r[u] += du; const bool s1 = m_map.Solid( r[0], r[1], r[2] );
					r[v] += dv; const bool s3 = m_map.Solid( r[0], r[1], r[2] );
					r[u] -= du; const bool s2 = m_map.Solid( r[0], r[1], r[2] );
					ao |= (uint32_t)( s1 && s2 ? 0 : 3 - s1 - s2 - s3 ) << ( k * 2 );
				}
				const bool shadow = b != STU_LAMP && b != STU_WATER && q[2] < roof[Clamp( q[1] - lo[1], -1, CHUNK ) + 1][Clamp( q[0] - lo[0], -1, CHUNK ) + 1];
				m = ( Studio_BlockTexture( b, a == 2 ? ( side & 1 ? 2 : 0 ) : 1 ) + 1 ) | ao << 8 | (uint32_t)shadow << 16 | (uint32_t)( b == STU_LAMP ) << 17;
				any = true;
				topZ = std::max( topZ, p[2] + 1 );
			}
			if( !any ) continue;

			for( int j = 0; j < nv; j++ ) for( int i = 0; i < nu; i++ )
			{
				const uint32_t m = mask[j * nu + i];
				if( !m ) continue;
				const uint32_t ao = ( m >> 8 ) & 0xFF;
				int e = 1, f = 1;
				if( ao == 0 || ao == 0x55 || ao == 0xAA || ao == 0xFF ) // same light in all corners: can be joined
				{
					while( i + e < nu && mask[j * nu + i + e] == m ) e++;
					for( ; j + f < nv; f++ )
					{
						bool ok = true;
						for( int k = 0; k < e && ok; k++ ) ok = mask[( j + f ) * nu + i + k] == m;
						if( !ok ) break;
					}
				}
				for( int y = 0; y < f; y++ ) for( int x = 0; x < e; x++ ) mask[( j + y ) * nu + i + x] = 0;

				static const float aoLight[4] = { 0.52f, 0.68f, 0.84f, 1.0f };
				const float base = ( m >> 17 & 1 ) ? 255.0f : 255.0f * s_shade[side] * (( m >> 16 & 1 ) ? 0.70f : 1.0f );
				uint8_t br[4];
				for( int k = 0; k < 4; k++ ) br[k] = (uint8_t)( base * aoLight[( ao >> ( k * 2 )) & 3] );
				const int tex = (int)( m & 0xFF ) - 1;
				AddQuad( c.verts[tex], side, (float)( d + ( dir > 0 )), (float)( lo[u] + i ), (float)( lo[v] + j ),
					(float)( lo[u] + i + e ), (float)( lo[v] + j + f ), off, m_map.unit, br, tex == STUT_WATER ? 190 : 255 );
			}
		}
	}
	for( int z = 0; z < hi[2]; z++ ) for( int y = lo[1]; y < hi[1]; y++ ) for( int x = lo[0]; x < hi[0]; x++ )
	{
		const int b = m_map.cells[m_map.Index( x, y, z )];
		if( !Studio_IsShape( b )) continue;
		const uint8_t l = z < roof[y - lo[1] + 1][x - lo[0] + 1] ? 178 : 255, col[4] = { l, l, l, 255 };
		AddShape( c.verts, x, y, z, b, col, true );
		topZ = std::max( topZ, z + 1 );
	}
	for( int k = 0; k < 3; k++ ) { c.mins[k] = (float)( lo[k] * m_map.unit + off[k] ); c.maxs[k] = (float)( hi[k] * m_map.unit + off[k] ); }
	c.maxs[2] = (float)( topZ * m_map.unit );
}

void CStudioBuild::AddBox( std::vector<studioVert_t> &out, const float lo[3], const float hi[3], const uint8_t col[4], bool textured )
{
	int off[3];
	m_map.OriginOffset( off );
	for( int side = 0; side < 6; side++ )
	{
		const int a = side / 2, u = a == 0 ? 1 : 0, v = a == 2 ? 1 : 2;
		const float at = ( side & 1 ) ? lo[a] : hi[a];
		const float uu[4] = { lo[u], hi[u], hi[u], lo[u] }, vv[4] = { lo[v], lo[v], hi[v], hi[v] };
		// letters must not be mirrored on the far sides
		const bool flip = side == 1 || side == 2;
		for( int i = 0; i < 4; i++ )
		{
			studioVert_t q;
			float p[3];
			p[a] = at; p[u] = uu[i]; p[v] = vv[i];
			for( int k = 0; k < 3; k++ ) q.pos[k] = p[k] * m_map.unit + off[k];
			q.uv[0] = ( i == 1 || i == 2 ) != flip ? 1.0f : 0.0f;
			q.uv[1] = i >= 2 ? 0.0f : 1.0f;
			const float s = textured ? 0.4f + 0.6f * s_shade[side] : 1.0f;
			for( int k = 0; k < 3; k++ ) q.color[k] = (uint8_t)( col[k] * s );
			q.color[3] = col[3];
			q.side = (uint8_t)side;
			out.push_back( q );
		}
	}
}

// edges of a box as thin bars (lines are one pixel wide on phones)
void CStudioBuild::AddWireBox( const int lo[3], const int hi[3], const uint8_t col[4] )
{
	const float o = 0.012f;
	const float a0[3] = { lo[0] - o, lo[1] - o, lo[2] - o }, a1[3] = { hi[0] + o, hi[1] + o, hi[2] + o };
	const float c[3] = { ClampF( m_pos[0], a0[0], a1[0] ) - m_pos[0], ClampF( m_pos[1], a0[1], a1[1] ) - m_pos[1], ClampF( m_pos[2], a0[2], a1[2] ) - m_pos[2] };
	const float t = ClampF( 0.0022f * sqrtf( c[0] * c[0] + c[1] * c[1] + c[2] * c[2] ), 0.008f, 0.06f );
	for( int a = 0; a < 3; a++ )
	{
		const int u = ( a + 1 ) % 3, v = ( a + 2 ) % 3;
		for( int k = 0; k < 4; k++ )
		{
			float b0[3], b1[3];
			b0[a] = a0[a]; b1[a] = a1[a];
			const float pu = ( k & 1 ) ? a1[u] : a0[u], pv = ( k & 2 ) ? a1[v] : a0[v];
			b0[u] = pu - t; b1[u] = pu + t; b0[v] = pv - t; b1[v] = pv + t;
			AddBox( m_lines, b0, b1, col, false );
		}
	}
}

void CStudioBuild::BuildDevices( void )
{
	m_bDevsDirty = false;
	m_devs.clear();
	const uint8_t white[4] = { 255, 255, 255, 255 };
	for( int z = 0; z < m_map.sz; z++ ) for( int y = 0; y < m_map.sy; y++ ) for( int x = 0; x < m_map.sx; x++ )
	{
		const int b = m_map.cells[m_map.Index( x, y, z )];
		if( !Studio_IsDevice( b )) continue;
		const float lo[3] = { x + 0.12f, y + 0.12f, z + 0.12f }, hi[3] = { x + 0.88f, y + 0.88f, z + 0.88f };
		const size_t first = m_devs.size();
		AddBox( m_devs, lo, hi, white, true );
		// the texture is kept in "side" of the list below: sort key
		for( size_t i = first; i < m_devs.size(); i++ ) m_devs[i].uv[0] += 2.0f * ( b - STU_DEV_CT );
	}
}

int CStudioBuild::Batches( const studioBatch_t **list )
{
	m_batches.clear();
	*list = NULL;
	if( !m_bActive || m_chunks.empty( )) return 0;

	for( int y = 0; y < m_cy; y++ ) for( int x = 0; x < m_cx; x++ )
		if( m_chunks[y * m_cx + x].dirty ) BuildChunk( x, y );

	static std::vector<studioVert_t> dev[STU_LASTDEV - STU_DEV_CT + 1];
	if( m_bDevsDirty )
	{
		BuildDevices();
		for( int i = 0; i <= STU_LASTDEV - STU_DEV_CT; i++ ) dev[i].clear();
		for( size_t i = 0; i < m_devs.size(); i++ )
		{
			const int t = (int)( m_devs[i].uv[0] * 0.5f + 0.01f );
			studioVert_t v = m_devs[i];
			v.uv[0] -= 2.0f * t;
			dev[Clamp( t, 0, STU_LASTDEV - STU_DEV_CT )].push_back( v );
		}
	}

	studioBatch_t b;
	for( int pass = 0; pass < 2; pass++ )
		for( size_t i = 0; i < m_chunks.size(); i++ )
		{
			const studioChunk_t &c = m_chunks[i];
			for( int t = 0; t < (int)c.verts.size(); t++ )
			{
				if( c.verts[t].empty() || ( t == STUT_WATER ) != ( pass == 1 )) continue;
				b.verts = &c.verts[t][0]; b.numVerts = (int)c.verts[t].size(); b.texture = t; b.blend = pass == 1;
				memcpy( b.mins, c.mins, sizeof( b.mins )); memcpy( b.maxs, c.maxs, sizeof( b.maxs ));
				m_batches.push_back( b );
			}
		}

	int off[3];
	m_map.OriginOffset( off );
	for( int k = 0; k < 3; k++ ) { b.mins[k] = -16000; b.maxs[k] = 16000; }
	for( int i = 0; i <= STU_LASTDEV - STU_DEV_CT; i++ )
	{
		if( dev[i].empty( )) continue;
		b.verts = &dev[i][0]; b.numVerts = (int)dev[i].size(); b.texture = STUT_DEV_CT + i; b.blend = false;
		m_batches.push_back( b );
	}

	// cell under the crosshair, area of the tool, zones of the devices
	static std::vector<std::vector<studioVert_t> > ghost; // one list per texture
	m_lines.clear();
	if( m_iModal == MODAL_NONE )
	{
		const uint8_t white[4] = { 255, 255, 255, 255 }, yellow[4] = { 255, 210, 60, 255 }, green[4] = { 90, 230, 110, 255 }, orange[4] = { 255, 130, 50, 255 };
		Aim();
		const bool onBlock = m_bHit && ( m_iTool == TOOL_PICK || ( m_iTool == TOOL_COPY && m_iMarks < 2 ));
		const int *c = onBlock ? m_hitCell : m_target;
		if( onBlock || m_bTarget )
		{
			int lo[3], hi[3];
			for( int a = 0; a < 3; a++ ) { lo[a] = c[a]; hi[a] = c[a] + 1; }
			if( m_iMarks == 1 )
				for( int a = 0; a < 3; a++ ) { lo[a] = std::min( m_mark[0][a], c[a] ); hi[a] = std::max( m_mark[0][a], c[a] ) + 1; }
			else if( m_iMarks == 2 && m_iTool == TOOL_COPY )
				for( int a = 0; a < 3; a++ ) hi[a] = lo[a] + m_clipSize[a];
			AddWireBox( lo, hi, m_iMarks ? yellow : white );

			const int shape = BlockAt( m_target );
			for( size_t t = 0; t < ghost.size(); t++ ) ghost[t].clear();
			if( m_iTool == TOOL_SINGLE && m_bTarget && Studio_IsShape( shape ))
			{
				// the shape as it would be placed
				const uint8_t glass[4] = { 255, 255, 255, 150 };
				ghost.resize( STUT_COUNT );
				AddShape( ghost, c[0], c[1], c[2], shape, glass, false );
				for( size_t t = 0; t < ghost.size(); t++ )
				{
					if( ghost[t].empty( )) continue;
					b.verts = &ghost[t][0]; b.numVerts = (int)ghost[t].size(); b.texture = (int)t; b.blend = true;
					m_batches.push_back( b );
				}
			}

			const int d = m_hotbar[m_iSlot];
			if( m_iTool == TOOL_SINGLE && d >= STU_DEV_BOMBA && d <= STU_DEV_BUY )
			{
				const int r = d == STU_DEV_BUY ? 2 : 1;
				const int zl[3] = { c[0] - r, c[1] - r, c[2] }, zh[3] = { c[0] + r + 1, c[1] + r + 1, c[2] + 2 };
				AddWireBox( zl, zh, d == STU_DEV_BUY ? green : orange );
			}
		}
	}
	if( !m_lines.empty( ))
	{
		b.verts = &m_lines[0]; b.numVerts = (int)m_lines.size(); b.texture = -1; b.blend = false;
		m_batches.push_back( b );
	}
	if( m_batches.empty( )) return 0;
	*list = &m_batches[0];
	return (int)m_batches.size();
}

// ---------------------------------------------------------------------------
// input
// ---------------------------------------------------------------------------
// The engine divides y by the aspect ratio stored in the touch profile, dy it leaves alone.
// The ratio is read from the exported profile, and corrected by comparing y with dy.
void CStudioBuild::Touch( int type, int finger, float x, float y, float dx, float dy )
{
	studioFinger_t *f = NULL, *freeSlot = NULL;
	for( int i = 0; i < MAX_FINGERS; i++ )
	{
		if( m_fingers[i].used && m_fingers[i].id == finger ) { f = &m_fingers[i]; break; }
		if( !m_fingers[i].used && !freeSlot ) freeSlot = &m_fingers[i];
	}
	if( type == 0 && ( !f || !f->down ))
	{
		if( !f ) f = freeSlot;
		if( !f ) return;
		memset( f, 0, sizeof( *f ));
		f->used = f->down = f->pressed = true;
		f->id = finger;
		f->x = f->sx = x * ScreenWidth;
		f->y = f->sy = y * m_flTouchScale * ScreenHeight;
		f->rawY = y;
		return;
	}
	if( !f ) return;

	const float moved = y - f->rawY;
	if( fabsf( dy ) > 0.004f && fabsf( moved ) > 0.004f )
	{
		const float s = dy / moved;
		if( s > 0.3f && s < 3.0f && fabsf( s - m_flTouchScale ) > 0.03f * m_flTouchScale )
			m_flTouchScale += ( s - m_flTouchScale ) * ( m_bTouchScaleKnown ? 0.25f : 1.0f );
		m_bTouchScaleKnown = true;
	}
	f->rawY = y;
	const float nx = x * ScreenWidth, ny = y * m_flTouchScale * ScreenHeight;
	f->dx += dx * ScreenWidth;
	f->dy += dy * ScreenHeight;
	f->x = nx; f->y = ny;
	if( type == 1 ) { f->down = false; f->released = true; }
}

bool CStudioBuild::Key( int key, bool down )
{
	if( key == K_ESCAPE )
	{
		if( !down ) return m_iModal != MODAL_NONE;
		if( m_iModal != MODAL_NONE ) { m_iModal = MODAL_NONE; return true; }
		return false; // the main menu opens
	}
	if( key < 0 || key >= 256 ) return false;
	if( key >= K_MOUSE1 && key <= K_MOUSE1 + 4 ) return false; // comes as a finger
	const bool ctrl = m_keys[K_CTRL];
	m_keys[key] = down;
	if( !down ) return true;

	if( key >= '1' && key <= '8' ) m_iSlot = key - '1';
	else if( key == 'z' && ctrl ) Revert( false );
	else if( key == 'y' && ctrl ) Revert( true );
	else if( key == 'e' ) Act( true );
	else if( key == 'q' ) Act( false );
	else if( key == 'f' ) { m_bFly = !m_bFly; m_vel[2] = 0; }
	else if( key == 'r' ) m_iTurn = ( m_iTurn + 1 ) & 3;
	else if( key == 'g' ) m_iShape = ( m_iShape + 1 ) % SHAPE_COUNT;
	else if( key == 'b' ) m_iModal = m_iModal == MODAL_BLOCKS ? MODAL_NONE : MODAL_BLOCKS;
	else if( !strchr( "wasd", key ) && key != K_SPACE && key != K_CTRL ) { m_keys[key] = false; return false; }
	return true;
}

// ---------------------------------------------------------------------------
// buttons
// ---------------------------------------------------------------------------
HFont CStudioBuild::Font( int px )
{
	const int h = std::max( 8, U( (float)px ));
	// one slot per size, so a font is not made again every time the size changes
	static int sizes[sizeof( m_fonts ) / sizeof( m_fonts[0] )];
	int i = 0;
	while( i < (int)( sizeof( sizes ) / sizeof( sizes[0] )) - 1 && sizes[i] && sizes[i] != px ) i++;
	sizes[i] = px;
	return m_fonts[i].GetPx( g_pcScheme.font, h );
}

void CStudioBuild::Text( int x, int y, int w, int h, const char *s, int px, unsigned int col, unsigned int justify )
{
	PC_Text( Font( px ), x, y, w, h, s, col, justify );
}

// a finger that went down in the rectangle belongs to the button until it goes up
bool CStudioBuild::Held( int id, int x, int y, int w, int h, bool *pressed, bool *clicked )
{
	bool held = false;
	if( pressed ) *pressed = false;
	if( clicked ) *clicked = false;
	if( m_iModalDrawing != m_iModal ) return false; // under a dialog
	for( int i = 0; i < MAX_FINGERS; i++ )
	{
		studioFinger_t &f = m_fingers[i];
		if( !f.used ) continue;
		if( f.pressed && !f.owner && f.sx >= x && f.sx < x + w && f.sy >= y && f.sy < y + h )
		{
			f.owner = id;
			if( pressed ) *pressed = true;
		}
		if( f.owner != id ) continue;
		const bool in = f.x >= x && f.x < x + w && f.y >= y && f.y < y + h;
		held |= f.down && in;
		if( f.released && in && clicked ) *clicked = true;
	}
	return held;
}

bool CStudioBuild::Btn( int id, int x, int y, int w, int h, const char *label, bool on, int px, bool *held, bool *pressed )
{
	const pcScheme_t &s = g_pcScheme;
	bool click;
	const bool hl = Held( id, x, y, w, h, pressed, &click );
	PC_Box( x, y, w, h, on ? s.bgDark : s.bg, on || hl );
	Text( x, y, w, h, label, px, hl || on ? s.textBright : s.text, QM_CENTER );
	if( held ) *held = hl;
	if( click ) EngFuncs::PlayLocalSound( uiStatic.sounds[SND_LAUNCH] );
	return click;
}

HIMAGE CStudioBuild::Icon( int block )
{
	if( block <= 0 || block >= 256 ) return 0;
	if( !m_icons[block] )
	{
		const int size = 128;
		std::vector<uint8_t> px( size * size * 4 );
		Studio_RenderIcon( block, &px[0], size );
		char name[32];
		snprintf( name, sizeof( name ), "#studio_icon%d.tga", block );
		m_icons[block] = Studio_MakePicture( name, &px[0], size, size );
	}
	return m_icons[block];
}

static void DrawPic( HIMAGE h, int x, int y, int w, int hh, int alpha = 255 )
{
	if( !h ) return;
	EngFuncs::PIC_Set( h, 255, 255, 255, alpha );
	EngFuncs::PIC_DrawTrans( x, y, w, hh );
}

bool CStudioBuild::BlockCell( int id, int x, int y, int w, int h, int block, bool on )
{
	const pcScheme_t &s = g_pcScheme;
	bool click;
	const bool hl = Held( id, x, y, w, h, NULL, &click );
	PC_Box( x, y, w, h, on ? s.selBg : s.bgDark, on || hl );
	return click;
}

void CStudioBuild::Dialog( int x, int y, int w, int h, const char *title )
{
	PC_Window( x, y, w, h, title, Font( 24 ), U( 54 ));
}

void CStudioBuild::GroupBox( int x, int y, int w, int h, const char *title )
{
	const pcScheme_t &s = g_pcScheme;
	UI_DrawRectangleExt( x, y, w, h, s.borderDark, 1 );
	UI_DrawRectangleExt( x + 1, y + 1, w, h, s.borderLight, 1 );
	const int tw = PC_TextW( Font( 20 ), L( title ));
	UI_FillRect( x + U( 14 ), y - U( 10 ), tw + U( 14 ), U( 22 ), s.bg );
	Text( x + U( 21 ), y - U( 11 ), tw + U( 40 ), U( 24 ), title, 20, s.text, QM_LEFT );
}

// thousands with a dot: 11.092
static void FormatCount( char *out, int size, int n )
{
	if( n >= 1000 ) snprintf( out, size, "%d.%03d", n / 1000, n % 1000 );
	else snprintf( out, size, "%d", n );
}

static HIMAGE MakeDisc( const char *name, bool knob )
{
	const int size = 128;
	std::vector<uint8_t> px( size * size * 4 );
	for( int y = 0; y < size; y++ ) for( int x = 0; x < size; x++ )
	{
		const float r = hypotf( x + 0.5f - size * 0.5f, y + 0.5f - size * 0.5f ), R = size * 0.5f - 1;
		const float edge = ClampF( R - r, 0, 1 ), ring = r > R - ( knob ? 4 : 2 ) ? 1.0f : 0.0f;
		uint8_t *p = &px[( y * size + x ) * 4];
		const uint8_t in = knob ? 62 : 20, bd = 112;
		p[0] = p[1] = p[2] = ring > 0 ? bd : in;
		p[3] = (uint8_t)( edge * ( ring > 0 ? 255 : ( knob ? 225 : 100 )));
	}
	return Studio_MakePicture( name, &px[0], size, size );
}

// ids of the buttons
enum
{
	ID_UNDO = 1, ID_REDO, ID_SETTINGS, ID_SAVE, ID_PLAY, ID_MENU, ID_UP, ID_DOWN, ID_FLY, ID_PLACE, ID_BREAK, ID_BLOCKS,
	ID_CLOSE, ID_USE, ID_TOBAR, ID_A, ID_B, ID_C, ID_D, ID_E, ID_F, ID_G, ID_H, ID_I,
	ID_TURN,
	ID_TOOL = 40, ID_SLOT = 50, ID_TAB = 60, ID_SHAPE = 70, ID_CELL = 100
};

void CStudioBuild::DrawHud( void )
{
	const pcScheme_t &s = g_pcScheme;
	const int W = (int)ScreenWidth, H = (int)ScreenHeight;
	const int left = std::max( uiStatic.safeLeft, 0 ), right = W - std::max( uiStatic.safeRight, 0 );
	m_iModalDrawing = MODAL_NONE;

	// top bar
	const int barH = U( 60 );
	PC_Box( 0, 0, W, barH, s.bg, false );
	UI_FillRect( left + U( 18 ), U( 22 ), U( 16 ), U( 16 ), s.accent );
	char title[128], count[64], n[32];
	snprintf( title, sizeof( title ), "%s: %s%s", L( "Build map" ), m_map.title.c_str(), m_bDirty ? " *" : "" );
	const int tw = PC_TextW( Font( 24 ), title );
	const int buttons = right - U( 990 );
	Text( left + U( 46 ), 0, std::max( U( 100 ), buttons - left - U( 56 )), barH, title, 24, s.text, QM_LEFT );
	FormatCount( n, sizeof( n ), m_iBlocks );
	snprintf( count, sizeof( count ), "%s %s", n, L( "blocks" ));
	const int cx = left + U( 46 ) + tw + U( 40 );
	if( cx + PC_TextW( Font( 20 ), count ) < buttons - U( 10 ))
		Text( cx, 0, U( 300 ), barH, count, 20, s.textDim, QM_LEFT );

	const int by = U( 6 ), bh = U( 48 );
	if( Btn( ID_UNDO, right - U( 990 ), by, U( 140 ), bh, "Undo" )) Revert( false );
	if( Btn( ID_REDO, right - U( 842 ), by, U( 130 ), bh, "Redo" )) Revert( true );
	if( Btn( ID_SETTINGS, right - U( 704 ), by, U( 130 ), bh, "Settings" )) m_iModal = MODAL_SETTINGS;
	if( Btn( ID_SAVE, right - U( 566 ), by, U( 110 ), bh, "Save" )) SaveMap();
	if( Btn( ID_PLAY, right - U( 448 ), by, U( 250 ), bh, "Save and play" ) && !m_iPlayDelay )
	{
		Note( "Making the map...", 60.0f );
		m_iPlayDelay = 3;
	}
	if( Btn( ID_MENU, right - U( 190 ), by, U( 180 ), bh, "To menu" ))
		m_iModal = MODAL_LEAVE;

	// tools
	static const char *const tools[TOOL_COUNT] = { "Single block", "Fill area", "Copy area", "Pick block" };
	for( int i = 0; i < TOOL_COUNT; i++ )
		if( Btn( ID_TOOL + i, left + U( 20 ), U( 84.0f + i * 66 ), U( 200 ), U( 58 ), tools[i], m_iTool == i )) SetTool( i );

	// shapes, drawn with the chosen block
	static const char *const shapes[SHAPE_COUNT] = { "Whole block", "Stairs", "Slope", "Gentle slope", "Half block" };
	static const int kinds[SHAPE_COUNT] = { -1, STU_STAIRS, STU_SLOPE, STU_SLOPE_LOW, STU_HALF };
	const int slot = m_hotbar[m_iSlot];
	const bool canShape = Studio_MakeShape( slot, STU_HALF, 0 ) != 0;
	for( int i = 0; i < SHAPE_COUNT; i++ )
	{
		const int x = left + U( 230 ), y = U( 84.0f + i * 66 ), w = U( 220 ), h = U( 58 ), ic = U( 46 );
		const bool on = canShape ? m_iShape == i : i == 0;
		bool click;
		const bool hl = Held( ID_SHAPE + i, x, y, w, h, NULL, &click );
		PC_Box( x, y, w, h, on ? s.bgDark : s.bg, on || hl );
		DrawPic( Icon( i == 0 ? slot : Studio_MakeShape( canShape ? slot : STU_CONCRETE, kinds[i], 0 )), x + U( 8 ), y + ( h - ic ) / 2, ic, ic, canShape || i == 0 ? 255 : 90 );
		Text( x + U( 62 ), y, w - U( 66 ), h, shapes[i], 20, !canShape && i ? s.textDim : ( on || hl ? s.textBright : s.text ), QM_LEFT );
		if( !click ) continue;
		EngFuncs::PlayLocalSound( uiStatic.sounds[SND_LAUNCH] );
		if( i && !canShape ) { Note( "This block has no stairs or slopes, choose another one", 4.0f ); continue; }
		m_iShape = i;
		if( m_iTool == TOOL_FILL ) SetTool( TOOL_FILL ); // its help text
		else if( i == SHAPE_GENTLE ) Note( "Two blocks long: place the second one behind the first", 4.0f );
		else if( i == SHAPE_STAIRS || i == SHAPE_SLOPE ) Note( "It goes up in the direction you look. Turn = another direction", 4.0f );
	}
	if( canShape && m_iShape != SHAPE_FULL && m_iShape != SHAPE_HALF &&
		Btn( ID_TURN, left + U( 230 ), U( 84.0f + SHAPE_COUNT * 66 ), U( 220 ), U( 58 ), "Turn" )) m_iTurn = ( m_iTurn + 1 ) & 3;

	// up / down
	bool up, down;
	Btn( ID_UP, left + U( 340 ), H - U( 256 ), U( 120 ), U( 76 ), m_bFly ? "Up" : "Jump", false, 21, &up );
	Btn( ID_DOWN, left + U( 340 ), H - U( 168 ), U( 120 ), U( 76 ), "Down", false, 21, &down );
	m_bUp = up; m_bDown = down && m_bFly;

	// place / break: a finger held down repeats
	if( Btn( ID_FLY, right - U( 240 ), H - U( 450 ), U( 210 ), U( 60 ), m_bFly ? "Fly: On" : "Fly: Off", m_bFly )) { m_bFly = !m_bFly; m_vel[2] = 0; }
	bool hp, hb, pp, pb;
	Btn( ID_PLACE, right - U( 240 ), H - U( 372 ), U( 210 ), U( 150 ), m_iTool == TOOL_COPY && m_iMarks == 2 ? "Paste" : "Place", false, 35, &hp, &pp );
	Btn( ID_BREAK, right - U( 410 ), H - U( 322 ), U( 154 ), U( 100 ), "Break", false, 28, &hb, &pb );
	const double now = gpGlobals->time;
	if( pp || pb )
	{
		Act( pp );
		EngFuncs::PlayLocalSound( uiStatic.sounds[SND_KEY] );
		m_flNextAct = now + 0.35;
	}
	else if(( hp || hb ) && m_iTool == TOOL_SINGLE && now >= m_flNextAct )
	{
		Act( hp );
		m_flNextAct = now + 0.12;
	}

	// quick bar
	const int hw = U( 984 ), hx = ( W - hw ) / 2, hy = H - U( 122 );
	PC_Box( hx, hy, hw, U( 110 ), s.bg, false );
	for( int i = 0; i < 8; i++ )
	{
		const int x = hx + U( 12.0f + i * 104 ), y = hy + U( 12 ), w = U( 94 ), h = U( 86 );
		if( BlockCell( ID_SLOT + i, x, y, w, h, m_hotbar[i], m_iSlot == i )) m_iSlot = i;
		const int ic = U( 72 );
		DrawPic( Icon( m_hotbar[i] ), x + ( w - ic ) / 2, y + ( h - ic ) / 2, ic, ic );
	}
	if( Btn( ID_BLOCKS, hx + U( 848 ), hy + U( 12 ), U( 124 ), U( 86 ), "All blocks", false, 20 ))
	{
		m_iModal = MODAL_BLOCKS;
		m_iPick = m_hotbar[m_iSlot];
	}

	// stick
	if( !m_hRing ) m_hRing = MakeDisc( "#studio_ring.tga", false );
	if( !m_hKnob ) m_hKnob = MakeDisc( "#studio_knob.tga", true );
	const int rx = left + U( 185 ), ry = H - U( 185 ), R = U( 125 ), K = U( 48 );
	DrawPic( m_hRing, rx - R, ry - R, R * 2, R * 2 );
	DrawPic( m_hKnob, rx + (int)( m_stick[0] * U( 80 )) - K, ry - (int)( m_stick[1] * U( 80 )) - K, K * 2, K * 2 );

	// crosshair
	const int g = U( 6 ), l = U( 12 ), t = std::max( 1, U( 2 ));
	const unsigned int cc = PackRGBA( 60, 240, 80, 255 );
	UI_FillRect( W / 2 - g - l, H / 2 - t / 2, l, t, cc ); UI_FillRect( W / 2 + g, H / 2 - t / 2, l, t, cc );
	UI_FillRect( W / 2 - t / 2, H / 2 - g - l, t, l, cc ); UI_FillRect( W / 2 - t / 2, H / 2 + g, t, l, cc );

	// note
	if( now < m_flNoteEnd && m_szNote[0] )
	{
		const int w = PC_TextW( Font( 21 ), L( m_szNote )) + U( 40 ), x = ( W - w ) / 2, y = H - U( 180 );
		PC_Box( x, y, w, U( 44 ), s.bg, false );
		Text( x, y, w, U( 44 ), m_szNote, 21, s.textBright, QM_CENTER );
	}

	// fingers that touched no button: stick on the left bottom, everything else turns the view
	m_stick[0] = m_stick[1] = 0;
	for( int i = 0; i < MAX_FINGERS; i++ )
	{
		studioFinger_t &f = m_fingers[i];
		if( !f.used ) continue;
		if( f.pressed && !f.owner && m_iModal == MODAL_NONE )
		{
			if( f.sy < barH || ( f.sx >= hx && f.sx < hx + hw && f.sy >= hy )) f.owner = TAKEN_UI;
			else f.owner = hypotf( f.sx - rx, f.sy - ry ) < R * 1.25f ? TAKEN_STICK : TAKEN_LOOK;
		}
		if( f.owner == TAKEN_STICK && f.down )
		{
			float dx = ( f.x - rx ) / U( 80 ), dy = ( ry - f.y ) / U( 80 ), len = hypotf( dx, dy );
			if( len > 1.0f ) { dx /= len; dy /= len; }
			if( len > 0.12f ) { m_stick[0] = dx; m_stick[1] = dy; }
		}
		else if( f.owner == TAKEN_LOOK )
		{
			const float sens = ClampF( EngFuncs::GetCvarFloat( "ui_studio_sens" ), 0.2f, 4.0f ) * 200.0f / ScreenWidth;
			m_yaw -= f.dx * sens;
			m_pitch = ClampF( m_pitch + f.dy * sens, -89.0f, 89.0f );
			while( m_yaw > 180 ) m_yaw -= 360;
			while( m_yaw < -180 ) m_yaw += 360;
		}
	}
}

struct studioCategory_t { const char *name; int blocks[17]; };
static const studioCategory_t s_categories[] =
{
	{ "All", { STU_GRASS, STU_DIRT, STU_STONE, STU_BRICK, STU_PLANK, STU_CRATE, STU_METAL, STU_SANDSTONE,
		STU_SAND, STU_LOG, STU_LEAVES, STU_CONCRETE, STU_LAMP, STU_GRAYBRICK, STU_WATER, STU_SNOW, 0 } },
	{ "Earth and rock", { STU_GRASS, STU_DIRT, STU_STONE, STU_SANDSTONE, STU_SAND, STU_SNOW, STU_WATER, 0 } },
	{ "Building", { STU_BRICK, STU_GRAYBRICK, STU_PLANK, STU_CONCRETE, STU_METAL, STU_STONE, STU_SANDSTONE, 0 } },
	{ "Decoration", { STU_CRATE, STU_LAMP, STU_LOG, STU_LEAVES, STU_WATER, 0 } },
	{ "Devices", { 0 } },
};

void CStudioBuild::DrawBlocks( void )
{
	const pcScheme_t &s = g_pcScheme;
	const int W = (int)ScreenWidth, H = (int)ScreenHeight;
	const int x0 = ( W - U( 1340 )) / 2, y0 = ( H - U( 780 )) / 2;
	m_iModalDrawing = MODAL_BLOCKS;

	Dialog( x0, y0, U( 1340 ), U( 780 ), "Block store" );

	// tabs
	const int py = y0 + U( 106 ), tw = U( 170 );
	PC_Box( x0 + U( 20 ), py, U( 1300 ), U( 590 ), s.bg, false );
	for( int i = 0; i < 5; i++ )
	{
		const int x = x0 + U( 20 ) + i * ( tw + U( 4 )), h = U( i == m_iTab ? 46 : 42 );
		bool click;
		Held( ID_TAB + i, x, py - h, tw, h, NULL, &click );
		PC_Box( x, py - h, tw, h, i == m_iTab ? s.bg : s.bgDark, false );
		if( i == m_iTab ) UI_FillRect( x + 2, py - 2, tw - 4, 4, s.bg );
		Text( x, py - h, tw, h, s_categories[i].name, 21, i == m_iTab ? s.text : s.textDim, QM_CENTER );
		if( click ) { m_iTab = i; EngFuncs::PlayLocalSound( uiStatic.sounds[SND_LAUNCH] ); }
	}

	const studioCategory_t &cat = s_categories[m_iTab];
	for( int i = 0; cat.blocks[i]; i++ )
	{
		const int b = cat.blocks[i], x = x0 + U( 40.0f + i % 8 * 122 ), y = y0 + U( 124.0f + i / 8 * 150 ), w = U( 112 ), h = U( 140 );
		if( BlockCell( ID_CELL + b, x, y, w, h, b, b == m_iPick )) m_iPick = b;
		DrawPic( Icon( b ), x + U( 12 ), y + U( 10 ), U( 88 ), U( 88 ));
		Text( x, y + U( 104 ), w, U( 28 ), Studio_BlockName( b ), 16, b == m_iPick ? s.selText : s.text, QM_CENTER );
	}

	if( m_iTab == 0 || m_iTab == 4 )
	{
		const int gy = y0 + U( m_iTab == 0 ? 446.0f : 140.0f );
		GroupBox( x0 + U( 40 ), gy, U( 966 ), U( 232 ), "Devices" );
		for( int i = 0; i < 6; i++ )
		{
			const int b = STU_DEV_CT + i, x = x0 + U( 58.0f + i * 157 ), y = gy + U( 22 ), w = U( 146 ), h = U( 196 );
			if( BlockCell( ID_CELL + b, x, y, w, h, b, b == m_iPick )) m_iPick = b;
			DrawPic( Icon( b ), x + U( 25 ), y + U( 10 ), U( 96 ), U( 96 ));
			Text( x, y + U( 128 ), w, U( 40 ), Studio_BlockName( b ), 16, b == m_iPick ? s.selText : s.text, QM_CENTER );
		}
		if( m_iTab == 4 )
		{
			static const char *const help[] = {
				"Spawn points: one is enough, the others are put around it.",
				"Bomb site: 3 x 3 blocks. Without one there is no bomb on the map.",
				"Buy zone: 5 x 5 blocks. Without one, players buy where they spawn.",
				"Ladder: put it next to a wall, one above the other." };
			for( int i = 0; i < 4; i++ )
				Text( x0 + U( 44 ), gy + U( 252.0f + i * 34 ), U( 960 ), U( 30 ), help[i], 18, s.textDim, QM_LEFT );
		}
	}

	// selected block
	const int gx = x0 + U( 1030 );
	GroupBox( gx, y0 + U( 134 ), U( 270 ), U( 544 ), "Selected" );
	DrawPic( Icon( m_iPick ), gx + U( 50 ), y0 + U( 164 ), U( 170 ), U( 170 ));
	Text( gx, y0 + U( 352 ), U( 270 ), U( 40 ), Studio_BlockName( m_iPick ), 24, s.text, QM_CENTER );
	static const char *const sounds[STU_LASTBLOCK + 1] = { "", "Dirt", "Dirt", "Concrete", "Concrete", "Wood", "Wood", "Metal", "Concrete", "Dirt", "Wood", "Dirt", "Concrete", "Tile", "Concrete", "Water", "Snow" };
	const char *rows[4][2] = { { "Size", "1 block" }, { "Solid", Studio_IsSolid( m_iPick ) ? "Yes" : "No" }, { "Surface", m_iPick <= STU_LASTBLOCK ? sounds[m_iPick] : "-" },
		{ "Stairs and slopes", Studio_MakeShape( m_iPick, STU_HALF, 0 ) ? "Yes" : "No" } };
	if( m_iPick == STU_DEV_BOMBA || m_iPick == STU_DEV_BOMBB ) rows[0][1] = "3 x 3";
	if( m_iPick == STU_DEV_BUY ) rows[0][1] = "5 x 5";
	for( int i = 0; i < 4; i++ )
	{
		Text( gx + U( 16 ), y0 + U( 400.0f + i * 38 ), U( 238 ), U( 36 ), rows[i][0], 18, s.textDim, QM_LEFT );
		Text( gx + U( 16 ), y0 + U( 400.0f + i * 38 ), U( 238 ), U( 36 ), rows[i][1], 18, s.text, QM_RIGHT );
	}

	bool close = false;
	if( Btn( ID_TOBAR, gx + U( 16 ), y0 + U( 566 ), U( 240 ), U( 52 ), "To the quick bar", false, 19 ))
	{
		// the next slot, so several blocks can be put there one after the other
		m_hotbar[m_iSlot] = m_iPick;
		m_iSlot = ( m_iSlot + 1 ) % 8;
		Note( "Added to the quick bar" );
	}
	if( Btn( ID_USE, x0 + U( 980 ), y0 + U( 712 ), U( 170 ), U( 50 ), "Use now" )) { m_hotbar[m_iSlot] = m_iPick; close = true; }
	if( Btn( ID_CLOSE, x0 + U( 1160 ), y0 + U( 712 ), U( 160 ), U( 50 ), "Close" )) close = true;
	if( close ) m_iModal = MODAL_NONE;
}

void CStudioBuild::DrawSettings( void )
{
	const pcScheme_t &s = g_pcScheme;
	const int x0 = ( (int)ScreenWidth - U( 760 )) / 2, y0 = ( (int)ScreenHeight - U( 516 )) / 2;
	m_iModalDrawing = MODAL_SETTINGS;
	Dialog( x0, y0, U( 760 ), U( 516 ), "Settings" );

	static const char *const skies[STU_SKY_COUNT] = { "Day", "Dusk", "Night" };
	const char *cv[2] = { "ui_studio_speed", "ui_studio_sens" }, *lb[2] = { "Flying speed", "Look speed" };
	const float step[2] = { 2.0f, 0.2f }, mn[2] = { 4.0f, 0.4f }, mx[2] = { 30.0f, 3.0f };

	Text( x0 + U( 40 ), y0 + U( 90 ), U( 300 ), U( 52 ), "Sky", 21, s.text, QM_LEFT );
	for( int i = 0; i < STU_SKY_COUNT; i++ )
		if( Btn( ID_A + i, x0 + U( 330.0f + i * 134 ), y0 + U( 90 ), U( 128 ), U( 52 ), skies[i], m_map.sky == i ) && m_map.sky != i )
		{
			m_map.sky = i;
			m_bDirty = true;
		}
	static const char *const units[2] = { "Small", "Large" };
	Text( x0 + U( 40 ), y0 + U( 166 ), U( 300 ), U( 52 ), "Block size", 21, s.text, QM_LEFT );
	for( int i = 0; i < 2; i++ )
	{
		const int u = i ? STU_LARGE : STU_SMALL;
		if( !Btn( ID_H + i, x0 + U( 330.0f + i * 134 ), y0 + U( 166 ), U( 128 ), U( 52 ), units[i], m_map.unit == u ) || m_map.unit == u ) continue;
		m_map.unit = u;
		m_bDirty = m_bDevsDirty = true;
		for( size_t k = 0; k < m_chunks.size(); k++ ) m_chunks[k].dirty = true;
		if( !i ) Note( "Small blocks: doors and halls must be 3 blocks high", 6.0f );
	}
	for( int i = 0; i < 2; i++ )
	{
		const int y = y0 + U( 242.0f + i * 76 );
		float v = EngFuncs::GetCvarFloat( cv[i] );
		char b[32];
		Text( x0 + U( 40 ), y, U( 300 ), U( 52 ), lb[i], 21, s.text, QM_LEFT );
		if( Btn( ID_D + i * 2, x0 + U( 330 ), y, U( 60 ), U( 52 ), "-", false, 26 )) v = ClampF( v - step[i], mn[i], mx[i] );
		if( Btn( ID_E + i * 2, x0 + U( 532 ), y, U( 60 ), U( 52 ), "+", false, 26 )) v = ClampF( v + step[i], mn[i], mx[i] );
		if( v != EngFuncs::GetCvarFloat( cv[i] )) EngFuncs::CvarSetValue( cv[i], v );
		snprintf( b, sizeof( b ), i ? "%.1f" : "%.0f", v );
		PC_Box( x0 + U( 396 ), y, U( 130 ), U( 52 ), s.bgDark, true );
		Text( x0 + U( 396 ), y, U( 130 ), U( 52 ), b, 21, s.text, QM_CENTER );
	}
	Text( x0 + U( 40 ), y0 + U( 394 ), U( 680 ), U( 36 ), "The new sky and the real shadows are seen when you play the map.", 18, s.textDim, QM_LEFT );
	if( Btn( ID_CLOSE, x0 + U( 560 ), y0 + U( 448 ), U( 160 ), U( 50 ), "Close" )) m_iModal = MODAL_NONE;
}

void CStudioBuild::DrawLeave( void )
{
	const pcScheme_t &s = g_pcScheme;
	const int x0 = ( (int)ScreenWidth - U( 760 )) / 2, y0 = ( (int)ScreenHeight - U( 240 )) / 2;
	m_iModalDrawing = MODAL_LEAVE;
	Dialog( x0, y0, U( 760 ), U( 240 ), "To menu" );
	Text( x0 + U( 30 ), y0 + U( 76 ), U( 700 ), U( 50 ), m_bDirty ? "Save the map before leaving?" : "Leave the map builder?", 21, s.text, QM_LEFT );
	int leave = 0;
	if( m_bDirty )
	{
		if( Btn( ID_A, x0 + U( 180 ), y0 + U( 166 ), U( 170 ), U( 52 ), "Save" )) leave = 1;
		if( Btn( ID_B, x0 + U( 360 ), y0 + U( 166 ), U( 190 ), U( 52 ), "Don't save" )) leave = 2;
	}
	else if( Btn( ID_B, x0 + U( 360 ), y0 + U( 166 ), U( 190 ), U( 52 ), "Leave" )) leave = 2;
	if( Btn( ID_CLOSE, x0 + U( 560 ), y0 + U( 166 ), U( 170 ), U( 52 ), "Cancel" )) m_iModal = MODAL_NONE;
	if( !leave ) return;
	if( leave == 1 )
	{
		SaveMap();
		if( m_bDirty ) { m_iModal = MODAL_NONE; return; }
	}
	Leave();
	UI_SetActiveMenu( true ); // with -dev the engine would show the console instead of the menu
	EngFuncs::ClientCmd( false, "disconnect\n" );
}

// ---------------------------------------------------------------------------
void CStudioBuild::Frame( void )
{
	static bool wasActive = false;
	if( !m_bActive )
	{
		if( wasActive ) { wasActive = false; memset( m_fingers, 0, sizeof( m_fingers )); }
		return;
	}
	wasActive = true;
	if( !EngFuncs::ClientInGame( )) { m_bActive = false; return; }

	PCScheme_Load();
	const double now = gpGlobals->time;

	if( m_flReadProfile > 0 && now > m_flReadProfile )
	{
		m_flReadProfile = 0;
		int len = 0;
		char *f = (char *)EngFuncs::COM_LoadFile( TOUCH_TMP, &len );
		if( f )
		{
			const char *p = strstr( f, "touch_aspectratio " );
			const float asp = p ? (float)atof( p + 18 ) : 0.0f;
			if( asp > 0.2f && asp < 2.0f && !m_bTouchScaleKnown )
				m_flTouchScale = asp * ScreenWidth / ScreenHeight;
			EngFuncs::COM_FreeFile( f );
			EngFuncs::DeleteFile( TOUCH_TMP );
		}
	}

	if( m_bDirty && now > m_flAutosave )
	{
		m_flAutosave = now + AUTOSAVE_SEC;
		std::vector<uint8_t> out;
		m_map.Save( out );
		char path[128];
		snprintf( path, sizeof( path ), "maps/studio/%s.auto", m_id.c_str( ));
		EngFuncs::COM_SaveFile( path, &out[0], (int)out.size( ));
	}

	m_k = std::min( ScreenHeight / 920.0f, ( ScreenWidth - uiStatic.safeLeft - uiStatic.safeRight ) / 1900.0f );
	const int modal = m_iModal;
	DrawHud();
	if( m_bActive && modal == m_iModal ) // a dialog opened now gets its first finger in the next frame
	{
		if( modal == MODAL_BLOCKS ) DrawBlocks();
		else if( modal == MODAL_SETTINGS ) DrawSettings();
		else if( modal == MODAL_LEAVE ) DrawLeave();
	}

	for( int i = 0; i < MAX_FINGERS; i++ )
	{
		studioFinger_t &f = m_fingers[i];
		if( !f.used ) continue;
		if( !f.owner ) f.owner = TAKEN_UI;
		f.pressed = false;
		f.dx = f.dy = 0;
		if( f.released || !f.down ) f.used = false;
	}

	if( m_bActive && m_iPlayDelay && --m_iPlayDelay == 0 )
		PlayMap();
}
