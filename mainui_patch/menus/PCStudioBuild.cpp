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
#include <array>
#include <map>

#define SHELL_NAME   "studio/_xay"
#define TOUCH_TMP    "studio_touch_tmp.cfg"
#define CHUNK        16
#define MAX_FINGERS  10
#define UNDO_STEPS   200
#define UNDO_CELLS   3000000
#define REACH        40.0f
#define GROW_NEAR    32.0f   // endless map: land is added when a side is closer than this
#define PLAYER_R     16.0f   // units
#define PLAYER_H     72.0f
#define PLAYER_EYE   64.0f
#define PLAYER_STEP  18.0f
#define AUTOSAVE_SEC 45.0f

enum { SHAPE_FULL = 0, SHAPE_STAIRS, SHAPE_SLOPE, SHAPE_GENTLE, SHAPE_HALF, SHAPE_UPRIGHT, SHAPE_ROUND, SHAPE_CORNER, SHAPE_COUNT }; // buttons of the build screen
enum { TOOL_SINGLE = 0, TOOL_FILL, TOOL_COPY, TOOL_PICK, TOOL_MODEL, TOOL_COUNT };
enum { FILL_FREE = 0, FILL_WALL, FILL_FLAT, FILL_COUNT }; // area between any two blocks, upright, lying
enum { MODAL_NONE = 0, MODAL_BLOCKS, MODAL_SETTINGS, MODAL_LEAVE, MODAL_SKY, MODAL_MODELS };
enum { AFTER_NOTHING = 0, AFTER_PLAY, AFTER_LEAVE }; // what comes after saving
#define SHOT_FILE    "maps/studio/_shot.tga"
#define SHOT_FRAMES  40      // longest wait for the picture of the engine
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

struct studioChange_t { int index; studioCell_t before, after; };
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
	int  TextureVersion( void ) override { return Studio_TextureVersion(); }
	const unsigned char *GetTexture( int index, int *w, int *h ) override { *w = *h = Studio_TextureSize( index ); return Studio_TextureRGBA( index ); }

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
	void DoorDirty( int x, int y, int before, int after );
	void Grow( void );          // endless map: more land around the player
	void GrowSide( int side );
	bool m_bEdgeNote;           // the note about the end of the world was shown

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
	int m_iShape, m_iTurn;      // shape of the new blocks, turns added to the view direction (0..11: round blocks have more)
	bool m_bFlip;               // upside down
	int m_iFill;                // FILL_*
	int m_iWall;                // axis across the upright area, chosen at the first corner
	bool m_bSmall;              // blocks of half the size. Then cells, corners and areas of the tools are counted in small blocks
	bool Small( void ) const { return m_bSmall && ( m_iTool == TOOL_SINGLE || m_iTool == TOOL_FILL ) && Studio_IsSolid( m_hotbar[m_iSlot] ); }
	int GetUnit( const int c[3] ) const; // block of the current size
	void SetUnit( int x, int y, int z, int b );
	bool Free( const int c[3] ) const;   // a small block can be put there
	void DoorPlace( std::vector<std::array<int, 3> > &cells ) const; // blocks of a new door
	void RemoveWhole( const int c[3] );  // all of a door, of a high plant
	int BlockAt( const int cell[3] ) const; // block with the chosen shape for this cell
	int ShapeDir( void ) const;
	int m_iMarks;               // corners set for fill / copy
	int m_mark[2][3];
	bool m_bMarkSmall;          // the first corner is counted in small blocks
	CStudioMap m_clip;          // copied area (TOOL_COPY) or ready-made model (TOOL_MODEL), sx 0 = none
	int m_iModel;               // number of the model
	std::vector<std::vector<studioVert_t> > m_clipVerts; // its triangles, map corner = 0
	bool m_bClipDirty;
	void ClipOrigin( const int c[3], int out[3] ) const; // cell of its corner when it is placed at c
	void TurnClip( int turn, int mirror );
	void PasteClip( const int c[3] );
	void ChooseModel( int model );
	void TurnBlock( void );
	bool m_bTarget, m_bHit;
	int m_target[3];            // cell for a new block
	int m_hitCell[3];           // block under the crosshair
	int m_hitSmall[3];          // small block under the crosshair
	double m_flNextAct;
	void Aim( void );
	void Act( bool place );
	void SetTool( int tool );
	bool SaveMap( int after = AFTER_NOTHING );
	void TakePicture( void );   // while m_iShot is set the buttons are hidden
	int m_iShot, m_iAfterShot;
	void PlayMap( void );
	void Leave( void );

	// triangles
	std::vector<studioChunk_t> m_chunks;
	int m_cx, m_cy;
	std::vector<studioBatch_t> m_batches;
	std::vector<studioVert_t> m_lines, m_devs;
	bool m_bDevsDirty;
	void BuildChunk( int cx, int cy );
	typedef std::vector<std::vector<studioVert_t> > mesh_t; // one list per texture
	static int BuildMesh( const CStudioMap &map, const int lo[3], const int hi[3], const int off[3], mesh_t &out ); // returns the highest layer
	static void AddShape( const CStudioMap &map, const int off[3], std::vector<std::vector<studioVert_t> > &out, int x, int y, int z, int block, const uint8_t col[4], bool hidden );
	static void AddPlant( const CStudioMap &map, const int off[3], std::vector<std::vector<studioVert_t> > &out, int x, int y, int z, int block, const uint8_t col[4] );
	void BuildDevices( void );
	void AddBox( std::vector<studioVert_t> &out, const float lo[3], const float hi[3], const uint8_t col[4], bool textured );
	void AddWireBox( const int lo[3], const int hi[3], const uint8_t col[4], bool small = false );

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
	void DrawModels( void );
	void DrawPanel( int left );
	int m_iModelTab;
	std::map<int, HIMAGE> m_modelPics;
	void DrawSettings( void );
	void DrawSky( void );
	void ShowSky( void );
	enum { SKIES = 8 };         // on one page
	int m_iSkyPage, m_iIconVersion;
	void DrawLeave( void );
	void Dialog( int x, int y, int w, int h, const char *title );
	void GroupBox( int x, int y, int w, int h, const char *title );
	void Text( int x, int y, int w, int h, const char *s, int px, unsigned int col, unsigned int justify );

	void Label( int x, int y, int w, int h, const char *s, int px, unsigned int col );

	pcFont_t m_fonts[12];
	HFont Font( int px );
	HIMAGE Icon( int block );
	std::map<int, HIMAGE> m_icons;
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
	m_iTool = 0; m_iSlot = 0; m_iMarks = 0; m_iShape = SHAPE_FULL; m_iTurn = 0; m_bSmall = m_bMarkSmall = false;
	memset( m_mark, 0, sizeof( m_mark )); m_bFlip = false; m_iFill = FILL_FREE; m_iWall = 0; m_iModel = 0; m_bClipDirty = true; m_iModelTab = 0;
	m_bTarget = m_bHit = false;
	memset( m_target, 0, sizeof( m_target )); memset( m_hitCell, 0, sizeof( m_hitCell ));
	m_cx = m_cy = 0;
	m_bDevsDirty = true;
	memset( m_fingers, 0, sizeof( m_fingers ));
	m_flTouchScale = 1.0f; m_bTouchScaleKnown = false;
	m_k = 1.0f;
	m_iModal = m_iModalDrawing = MODAL_NONE;
	m_iTab = 0; m_iPick = STU_STONE;
	m_hRing = m_hKnob = 0;
	m_szNote[0] = 0;
	m_iPlayDelay = 0;
	m_iShot = m_iAfterShot = 0;
	m_iSkyPage = 0; m_iIconVersion = 0;
	m_bEdgeNote = false;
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
	if( !CStudioMap::CompileShell( bsp, Studio_SkyName( map )))
		return false;
	if( !EngFuncs::COM_SaveFile( "maps/" SHELL_NAME ".bsp", &bsp[0], (int)bsp.size( )))
		return false;

	Studio_LoadTextures( mapId );
	if( m_iIconVersion != Studio_TextureVersion( )) { m_iIconVersion = Studio_TextureVersion(); m_icons.clear(); m_modelPics.clear(); }

	m_map = map;
	m_id = mapId;
	m_iShot = 0;
	m_iBlocks = m_map.NumBlocks();
	m_bEdgeNote = false;
	m_undo.clear(); m_redo.clear(); m_step.clear();
	m_bDirty = recovered;
	m_iMarks = 0;
	m_iTool = TOOL_SINGLE;
	m_iModal = MODAL_NONE;
	m_clip = CStudioMap();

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
	m_iShape = SHAPE_FULL; m_iTurn = 0; m_bFlip = false;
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

bool CStudioBuild::SaveMap( int after )
{
	if( m_iShot ) return false;
	if( !Studio_SaveMap( m_id.c_str(), m_map ))
	{
		Note( "The map could not be saved (storage full or not writable)", 5.0f );
		return false;
	}
	m_bDirty = false;
	char path[128];
	snprintf( path, sizeof( path ), "maps/studio/%s.auto", m_id.c_str( ));
	if( EngFuncs::FileExists( path, true )) EngFuncs::DeleteFile( path );
	Note( "Map saved" );

	// The next frame is drawn without buttons, and the engine keeps it as a picture for the list
	m_iAfterShot = after;
	m_iShot = 1;
	m_iModal = MODAL_NONE;
	if( EngFuncs::FileExists( SHOT_FILE, true )) EngFuncs::DeleteFile( SHOT_FILE );
	EngFuncs::ClientCmd( false, "screenshot " SHOT_FILE "\n" );
	return true;
}

void CStudioBuild::TakePicture( void )
{
	if( ++m_iShot < 3 ) return; // the engine writes the file at the end of the next frame
	int len = 0, w = 0, h = 0;
	std::vector<uint8_t> px;
	byte *f = EngFuncs::FileExists( SHOT_FILE, true ) ? EngFuncs::COM_LoadFile( SHOT_FILE, &len ) : NULL;
	bool ok = f && Studio_ReadTGA( f, len, px, w, h );
	if( f ) EngFuncs::COM_FreeFile( f );
	if( !ok && m_iShot < SHOT_FRAMES ) return;
	if( f ) EngFuncs::DeleteFile( SHOT_FILE );
	if( !ok )
	{
		// an engine that cannot do it: the same view, drawn by the map code
		w = STUDIO_PICW; h = STUDIO_PICH;
		px.resize( w * h * 4 );
		m_map.Render( &px[0], w, h, m_pos, m_yaw, -m_pitch, 90.0f );
	}
	Studio_SavePicture( m_id.c_str(), &px[0], w, h );
	m_iShot = 0;
	const int after = m_iAfterShot;
	m_iAfterShot = AFTER_NOTHING;
	if( after == AFTER_PLAY )
	{
		Note( "Making the map...", 60.0f );
		m_iPlayDelay = 3;
	}
	else if( after == AFTER_LEAVE )
	{
		Leave();
		UI_SetActiveMenu( true ); // with -dev the engine would show the console instead of the menu
		EngFuncs::ClientCmd( false, "disconnect\n" );
	}
}

void CStudioBuild::PlayMap( void )
{
	CStudioMap map = m_map;
	map.Trim(); // the same as in the file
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

// the look of a door depends on all its blocks
void CStudioBuild::DoorDirty( int x, int y, int before, int after )
{
	if( !Studio_IsDoor( before ) && !Studio_IsDoor( after )) return;
	for( int k = -8; k <= 8; k += 4 ) { MarkDirty( Clamp( x + k, 0, m_map.sx - 1 ), y ); MarkDirty( x, Clamp( y + k, 0, m_map.sy - 1 )); }
}

// ---------------------------------------------------------------------------
// endless maps
// ---------------------------------------------------------------------------
void CStudioBuild::GrowSide( int side )
{
	const int sx = m_map.sx, sy = m_map.sy;
	int before[3], after[3];
	m_map.OriginOffset( before );
	if( !m_map.Grow( side )) return;
	m_map.OriginOffset( after );
	const int dx = side == CStudioMap::GROW_X0 ? STU_GROW : 0, dy = side == CStudioMap::GROW_Y0 ? STU_GROW : 0;

	// everything that is kept as a place on the map
	if( side != CStudioMap::GROW_UP )
	{
		std::vector<studioStep_t> *const list[2] = { &m_undo, &m_redo };
		for( int k = 0; k < 3; k++ ) for( size_t i = 0; i < ( k < 2 ? list[k]->size() : 1 ); i++ )
		{
			studioStep_t &s = k < 2 ? ( *list[k] )[i] : m_step;
			for( size_t n = 0; n < s.size(); n++ )
			{
				const int at = s[n].index;
				s[n].index = m_map.Index( at % sx + dx, at / sx % sy + dy, at / ( sx * sy ));
			}
		}
		const int d[2] = { dx, dy };
		for( int a = 0; a < 2; a++ )
		{
			m_pos[a] += d[a];
			for( int k = 0; k < 2; k++ ) m_mark[k][a] += d[a] * ( m_bMarkSmall ? 2 : 1 );
			m_target[a] += d[a] * ( Small() ? 2 : 1 );
			m_hitCell[a] += d[a]; m_hitSmall[a] += d[a] * 2;
		}
	}
	m_iBlocks = m_map.NumBlocks();
	m_bDevsDirty = true;

	// the chunks move, only the new ones and their neighbours are made again
	const int ox = dx / CHUNK, oy = dy / CHUNK, cx = m_cx, cy = m_cy;
	m_cx = ( m_map.sx + CHUNK - 1 ) / CHUNK;
	m_cy = ( m_map.sy + CHUNK - 1 ) / CHUNK;
	std::vector<studioChunk_t> old;
	old.swap( m_chunks );
	m_chunks.assign( m_cx * m_cy, studioChunk_t( ));
	for( size_t i = 0; i < m_chunks.size(); i++ ) m_chunks[i].dirty = true;
	const float move[3] = { (float)( after[0] - before[0] + dx * m_map.unit ), (float)( after[1] - before[1] + dy * m_map.unit ), 0.0f };
	for( int y = 0; y < cy; y++ ) for( int x = 0; x < cx; x++ )
	{
		studioChunk_t &from = old[y * cx + x], &to = m_chunks[( y + oy ) * m_cx + x + ox];
		if( from.dirty || from.verts.empty( )) continue;
		if(( side == CStudioMap::GROW_X0 && !x ) || ( side == CStudioMap::GROW_X1 && x == cx - 1 ) ||
			( side == CStudioMap::GROW_Y0 && !y ) || ( side == CStudioMap::GROW_Y1 && y == cy - 1 )) continue;
		to.verts.swap( from.verts );
		for( size_t t = 0; t < to.verts.size(); t++ ) for( size_t v = 0; v < to.verts[t].size(); v++ )
			for( int k = 0; k < 2; k++ ) to.verts[t][v].pos[k] += move[k];
		for( int k = 0; k < 3; k++ ) { to.mins[k] = from.mins[k] + move[k]; to.maxs[k] = from.maxs[k] + move[k]; }
		to.dirty = false;
	}
}

void CStudioBuild::Grow( void )
{
	if( !m_map.endless ) return;
	if( m_pos[2] > m_map.sz - 8 && m_map.sz < STU_MAXZ ) { GrowSide( CStudioMap::GROW_UP ); return; }
	float nearest = 1000.0f;
	for( int side = 0; side < 4; side++ )
	{
		const int a = side / 2, size = a ? m_map.sy : m_map.sx;
		const float d = ( side & 1 ) ? size - m_pos[a] : m_pos[a];
		if( d < GROW_NEAR && size + STU_GROW <= m_map.MaxSize( )) { GrowSide( side ); return; } // one per frame
		nearest = std::min( nearest, d );
	}
	if( nearest < 1.0f && !m_bEdgeNote ) Note( "This is the end of the world of the game: the map cannot grow further here", 6.0f );
	m_bEdgeNote = nearest < 4.0f && ( m_bEdgeNote || nearest < 1.0f );
}

int CStudioBuild::GetUnit( const int c[3] ) const
{
	if( !Small( )) return m_map.Get( c[0], c[1], c[2] );
	if( c[0] < 0 || c[1] < 0 || c[2] < 0 ) return STU_AIR;
	const int b = m_map.Get( c[0] >> 1, c[1] >> 1, c[2] >> 1 );
	studioPart_t part[8];
	return Studio_MiniParts( b, part ) ? part[( c[0] & 1 ) + 2 * ( c[1] & 1 ) + 4 * ( c[2] & 1 )] : b;
}

bool CStudioBuild::Free( const int c[3] ) const
{
	studioPart_t part[8];
	return c[0] >= 0 && c[1] >= 0 && c[2] >= 0 && m_map.Inside( c[0] >> 1, c[1] >> 1, c[2] >> 1 ) &&
		Studio_MiniParts( m_map.Get( c[0] >> 1, c[1] >> 1, c[2] >> 1 ), part ) && !GetUnit( c );
}

void CStudioBuild::SetUnit( int x, int y, int z, int b )
{
	studioPart_t part[8];
	if( x < 0 || y < 0 || z < 0 || !Studio_MiniParts( m_map.Get( x >> 1, y >> 1, z >> 1 ), part )) return;
	part[( x & 1 ) + 2 * ( y & 1 ) + 4 * ( z & 1 )] = (studioPart_t)b;
	const int cell = Studio_MiniCell( part );
	if( cell < 0 ) { Note( "Too many different small blocks on this map", 4.0f ); return; }
	SetCell( x >> 1, y >> 1, z >> 1, cell );
}

// a door is two blocks wide and high enough to walk through, across the direction of the view
void CStudioBuild::DoorPlace( std::vector<std::array<int, 3> > &cells ) const
{
	cells.clear();
	const int a = ( (int)floorf( m_yaw / 90.0f + 0.5f ) & 1 ) ? 0 : 1; // axis of the door
	int side = 0;
	for( int s = 1; s >= -1 && !side; s -= 2 )
		if( !m_map.Get( m_target[0] + ( a ? 0 : s ), m_target[1] + ( a ? s : 0 ), m_target[2] ) &&
			m_map.Inside( m_target[0] + ( a ? 0 : s ), m_target[1] + ( a ? s : 0 ), m_target[2] )) side = s;
	for( int k = 0; k < ( side ? 2 : 1 ); k++ ) for( int z = 0; z < m_map.Headroom(); z++ )
	{
		const std::array<int, 3> c = { { m_target[0] + ( a ? 0 : k * side ), m_target[1] + ( a ? k * side : 0 ), m_target[2] + z } };
		if( !m_map.Inside( c[0], c[1], c[2] ) || m_map.Get( c[0], c[1], c[2] )) break;
		cells.push_back( c );
	}
}

void CStudioBuild::RemoveWhole( const int c[3] )
{
	const int b = m_map.Get( c[0], c[1], c[2] );
	int lo[3] = { c[0], c[1], c[2] }, hi[3] = { c[0] + 1, c[1] + 1, c[2] + 1 };
	if( Studio_IsDoor( b )) m_map.DoorRect( c[0], c[1], c[2], lo, hi );
	else if( b == STU_HIGHGRASS ) while( m_map.Get( c[0], c[1], hi[2] ) == b ) hi[2]++;
	for( int z = lo[2]; z < hi[2]; z++ ) for( int y = lo[1]; y < hi[1]; y++ ) for( int x = lo[0]; x < hi[0]; x++ ) SetCell( x, y, z, STU_AIR );
}

void CStudioBuild::SetCell( int x, int y, int z, int b )
{
	if( !m_map.Inside( x, y, z )) return;
	studioChange_t c;
	c.index = m_map.Index( x, y, z );
	c.before = m_map.cells[c.index];
	c.after = (studioCell_t)b;
	if( c.before == c.after ) return;
	m_map.cells[c.index] = c.after;
	m_iBlocks += ( c.after != 0 ) - ( c.before != 0 );
	m_step.push_back( c );
	MarkDirty( x, y );
	DoorDirty( x, y, c.before, c.after );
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
		const studioCell_t old = m_map.cells[c.index], v = redo ? c.after : c.before;
		m_map.cells[c.index] = v;
		m_iBlocks += ( v != 0 ) - ( old != 0 );
		MarkDirty( c.index % m_map.sx, c.index / m_map.sx % m_map.sy );
		DoorDirty( c.index % m_map.sx, c.index / m_map.sx % m_map.sy, old, v );
		m_bDevsDirty |= Studio_IsDevice( old ) || Studio_IsDevice( v );
	}
	to.push_back( s );
	m_bDirty = true;
}

void CStudioBuild::SetTool( int tool )
{
	if( m_iTool == TOOL_MODEL || tool == TOOL_MODEL || ( tool == TOOL_COPY && m_iTool != tool )) { if( tool != m_iTool ) m_clip = CStudioMap(); }
	m_iTool = tool; m_flNoteEnd = 0.0;
	m_iMarks = 0;
	switch( tool )
	{
	case TOOL_FILL: 
		Note( m_iFill == FILL_WALL ? "Upright area: first corner on the ground, then look up and place the second corner" :
			m_iShape == SHAPE_STAIRS || m_iShape == SHAPE_SLOPE || m_iShape == SHAPE_GENTLE ? "Low corner, then high corner: builds the whole stairs or ramp" : "Place = first corner, then second corner. Break = clear the area", 5.0f );
		break;
	case TOOL_COPY: Note( "Place = first corner, second corner, then paste. Break = start again", 5.0f ); break;
	case TOOL_PICK: Note( "Place = take the block under the crosshair", 4.0f ); break;
	case TOOL_MODEL: Note( "Place = put the model here. Turn it with the buttons on the left", 5.0f ); break;
	default: break;
	}
}

// what the crosshair points at
void CStudioBuild::Aim( void )
{
	if( m_iMarks == 1 && m_bMarkSmall != Small( )) m_iMarks = 0; // another size since the first corner
	const float d2r = 3.14159265f / 180.0f;
	const float dir[3] = { cosf( m_pitch * d2r ) * cosf( m_yaw * d2r ), cosf( m_pitch * d2r ) * sinf( m_yaw * d2r ), -sinf( m_pitch * d2r ) };
	studioHit_t h;
	m_bHit = m_map.Ray( m_pos, dir, REACH, h, true, true, true );
	m_bTarget = false;
	if( m_iTool == TOOL_FILL && m_iMarks == 1 && m_iFill != FILL_FREE )
	{
		// the second corner lies in the plane of the first one, also where there is no block
		const int a = m_iFill == FILL_FLAT ? 2 : m_iWall, f = m_bMarkSmall ? 2 : 1, size[3] = { m_map.sx * f, m_map.sy * f, m_map.sz * f };
		const float at = ( m_mark[0][a] + 0.5f ) / f, t = fabsf( dir[a] ) > 0.001f ? ( at - m_pos[a] ) / dir[a] : -1.0f;
		if( t > 0.0f ) for( int k = 0; k < 3; k++ )
		{
			const float far_ = std::min( t, 2.0f * REACH );
			m_target[k] = Clamp( (int)floorf(( m_pos[k] + dir[k] * far_ ) * f ), 0, size[k] - 1 );
		}
		m_target[a] = m_mark[0][a];
		m_bHit = false;
		m_bTarget = true;
		return;
	}
	if( m_bHit )
	{
		for( int a = 0; a < 3; a++ ) m_target[a] = m_hitCell[a] = h.cell[a];
		m_target[h.axis] += h.dir;
		m_bTarget = m_map.Inside( m_target[0], m_target[1], m_target[2] );
		for( int a = 0; a < 3; a++ )
		{
			const float p = m_pos[a] + dir[a] * h.dist; // a little inside the side that was hit
			m_hitSmall[a] = Clamp( (int)floorf(( p - h.n[a] * 0.01f ) * 2.0f ), h.cell[a] * 2, h.cell[a] * 2 + 1 );
		}
		if( Small( ))
		{
			for( int a = 0; a < 3; a++ ) m_target[a] = m_hitSmall[a];
			m_target[h.axis] += h.dir;
			// the upper half of a slope
			if( GetUnit( m_target ) && h.axis == 2 ) m_target[2] += h.dir;
			m_bTarget = Free( m_target );
		}
		return;
	}
	const int f = Small() ? 2 : 1;
	// nothing there: the floor of an empty map, or a free cell in front of the player
	if( dir[2] < -0.02f )
	{
		float t = m_pos[2] / -dir[2];
		if( t < REACH )
		{
			m_target[0] = (int)floorf(( m_pos[0] + dir[0] * t ) * f ); m_target[1] = (int)floorf(( m_pos[1] + dir[1] * t ) * f ); m_target[2] = 0;
			m_bTarget = f == 2 ? Free( m_target ) : m_map.Inside( m_target[0], m_target[1], 0 );
		}
	}
	if( !m_bTarget )
	{
		for( int a = 0; a < 3; a++ ) m_target[a] = (int)floorf(( m_pos[a] + dir[a] * 5.0f ) * f );
		m_bTarget = f == 2 ? Free( m_target ) : m_map.Inside( m_target[0], m_target[1], m_target[2] );
	}
}

// direction in which new stairs go up: where the player looks, plus the turns
int CStudioBuild::ShapeDir( void ) const
{
	return ( (int)floorf( m_yaw / 90.0f + 0.5f ) + m_iTurn ) & 3;
}

void CStudioBuild::TurnBlock( void )
{
	if( m_iTool == TOOL_FILL && m_iMarks == 1 && m_iFill == FILL_WALL ) { m_iWall ^= 1; return; } // the wall the other way
	m_iTurn = ( m_iTurn + 1 ) % 12;
}

static int GentleHalf( int block, bool high, int dir ) { return Studio_MakeShape( block, high ? STU_SLOPE_HIGH : STU_SLOPE_LOW, dir ); }

int CStudioBuild::BlockAt( const int c[3] ) const
{
	const int block = m_hotbar[m_iSlot], dir = ShapeDir();
	if( Studio_Turns( block )) return ( block & ~3 ) | dir;
	if( block == STU_LANEX || block == STU_YELLOWX || block == STU_ZEBRAX ) return block + ( dir & 1 ); // along the view
	if( m_iShape == SHAPE_FULL || !Studio_MakeShape( block, STU_HALF, 0 )) return block;
	int b = block;
	switch( m_iShape )
	{
	case SHAPE_STAIRS: b = Studio_MakeShape( block, STU_STAIRS, dir ); break;
	case SHAPE_SLOPE: b = Studio_MakeShape( block, STU_SLOPE, dir ); break;
	case SHAPE_HALF: b = Studio_MakeShape( block, STU_HALF, 0 ); break;
	case SHAPE_UPRIGHT: b = Studio_MakeShape( block, STU_UPRIGHT, dir ); break;
	case SHAPE_ROUND: // seen from the front (a wheel, a pipe), lying across, standing
		b = Studio_MakeShape( block, STU_ROUND, m_iTurn % 3 == 2 ? 2 : ( ShapeDir() - m_iTurn + m_iTurn % 3 ) & 1 );
		break;
	case SHAPE_CORNER: // four corners seen from above, then four across the view, then four from the front
	{
		static const int round[4] = { 0, 1, 3, 2 };
		const int base = ( dir - m_iTurn ) & 1;
		if( m_iTurn < 4 ) b = Studio_MakeShape( block, STU_QUARTER, 8 + round[dir] );
		else b = Studio_MakeShape( block, STU_QUARTER, ( m_iTurn < 8 ? 1 - base : base ) * 4 + round[m_iTurn & 3] );
		break;
	}
	default:
	{
		// the gentle slope needs two blocks: the second half is put behind a first half
		static const int dx[4] = { 1, 0, -1, 0 }, dy[4] = { 0, 1, 0, -1 };
		const int before[3] = { c[0] - dx[dir], c[1] - dy[dir], c[2] }, b0 = GetUnit( before );
		b = GentleHalf( block, Studio_IsShape( b0 ) && Studio_ShapeKind( b0 ) == STU_SLOPE_LOW && Studio_ShapeDir( b0 ) == dir && Studio_ShapeFlipped( b0 ) == m_bFlip, dir );
	}
	}
	return m_bFlip ? Studio_Transform( b, 0, 4 ) : b;
}

// ---------------------------------------------------------------------------
// copied areas and ready-made models
// ---------------------------------------------------------------------------
void CStudioBuild::ClipOrigin( const int c[3], int out[3] ) const
{
	for( int a = 0; a < 3; a++ ) out[a] = c[a];
	if( m_iTool != TOOL_MODEL ) return;
	out[0] -= m_clip.sx / 2; out[1] -= m_clip.sy / 2;
	out[2] -= Studio_ModelInfo( m_iModel ).sink;
}

// turn: quarter turns. mirror: 1 = left and right of the view change places, 2 = upside down
void CStudioBuild::TurnClip( int turn, int mirror )
{
	const int across = ( (int)floorf( m_yaw / 90.0f + 0.5f ) & 1 ) ? 1 : 2;
	m_clip.Turn(( mirror & 1 ? across : 0 ) | ( mirror & 2 ? 4 : 0 ), turn );
	m_bClipDirty = true;
}

void CStudioBuild::ChooseModel( int model )
{
	SetTool( TOOL_MODEL );
	m_iModel = model;
	Studio_MakeModel( model, m_clip );
	m_clip.unit = m_map.unit;
	m_clip.Turn( 0, ( (int)floorf( m_yaw / 90.0f + 0.5f ) + 2 ) & 3 ); // the front looks at the player
	m_bClipDirty = true;
}

void CStudioBuild::PasteClip( const int c[3] )
{
	int o[3];
	ClipOrigin( c, o );
	bool cut = false;
	for( int z = 0; z < m_clip.sz; z++ ) for( int y = 0; y < m_clip.sy; y++ ) for( int x = 0; x < m_clip.sx; x++ )
	{
		const int b = m_clip.cells[m_clip.Index( x, y, z )];
		if( !b ) continue;
		if( m_map.Inside( o[0] + x, o[1] + y, o[2] + z )) SetCell( o[0] + x, o[1] + y, o[2] + z, b );
		else cut |= o[2] + z >= 0;
	}
	EndStep();
	if( cut ) Note( "A part of it does not fit on the map", 4.0f );
	if( !m_bFly && Blocked( m_pos )) m_bFly = true; // not buried
}

void CStudioBuild::Act( bool place )
{
	Aim();
	const int block = BlockAt( m_target );

	if( m_iTool == TOOL_PICK && place )
	{
		if( !m_bHit ) return;
		int b = m_map.Get( m_hitCell[0], m_hitCell[1], m_hitCell[2] );
		m_bSmall = Studio_IsMini( b );
		if( m_bSmall )
		{
			studioPart_t part[8];
			Studio_MiniParts( b, part );
			b = part[( m_hitSmall[0] & 1 ) + 2 * ( m_hitSmall[1] & 1 ) + 4 * ( m_hitSmall[2] & 1 )];
			if( !b ) return;
		}
		int mat = Studio_ShapeMaterial( b );
		if( mat == STU_LANEY || mat == STU_YELLOWY || mat == STU_ZEBRAY ) mat--;
		m_hotbar[m_iSlot] = Studio_Turns( mat ) ? mat & ~3 : mat;
		static const int shapes[STU_KINDS2] = { SHAPE_STAIRS, SHAPE_SLOPE, SHAPE_GENTLE, SHAPE_GENTLE, SHAPE_HALF, SHAPE_UPRIGHT, SHAPE_ROUND, SHAPE_CORNER };
		m_bFlip = Studio_IsShape( b ) && Studio_ShapeFlipped( b );
		m_iShape = Studio_IsShape( b ) ? shapes[Studio_ShapeKind( b )] : SHAPE_FULL;
		SetTool( TOOL_SINGLE );
		return;
	}
	if( m_iTool == TOOL_COPY && !place )
	{
		m_iMarks = 0;
		m_clip = CStudioMap();
		return;
	}
	if( m_iTool == TOOL_MODEL )
	{
		if( !place ) { m_iTool = TOOL_SINGLE; m_clip = CStudioMap(); return; } // put away
		if( m_bTarget && m_clip.sx ) PasteClip( m_target );
		return;
	}
	if( m_iTool == TOOL_FILL || m_iTool == TOOL_COPY )
	{
		// corners: the block itself when copying or clearing, the free cell when filling
		const bool onBlock = m_bHit && ( m_iTool == TOOL_COPY ? m_iMarks < 2 : !place );
		if( !onBlock && !m_bTarget ) return;
		const bool small = Small();
		const int *c = onBlock ? ( small ? m_hitSmall : m_hitCell ) : m_target;

		if( m_iMarks < 2 ) memcpy( m_mark[m_iMarks], c, sizeof( m_mark[0] ));
		if( m_iMarks == 0 )
		{
			m_iMarks = 1; m_bMarkSmall = small;
			m_iWall = ( (int)floorf( m_yaw / 90.0f + 0.5f ) & 1 ); // the wall stands across the view
			return;
		}

		int lo[3], hi[3];
		if( m_iMarks == 1 )
			for( int a = 0; a < 3; a++ ) { lo[a] = std::min( m_mark[0][a], m_mark[1][a] ); hi[a] = std::max( m_mark[0][a], m_mark[1][a] ) + 1; }

		if( m_iTool == TOOL_FILL )
		{
			const int dir = ShapeDir(), a = dir & 1;
			const bool sloped = place && Studio_IsShape( block ) && Studio_ShapeKind( block ) <= STU_SLOPE_HIGH, flight = sloped && hi[2] - lo[2] > 1;
			const int f = small ? 2 : 1;
			for( int cz = lo[2] / f; cz * f < hi[2]; cz++ ) for( int cy = lo[1] / f; cy * f < hi[1]; cy++ ) for( int cx = lo[0] / f; cx * f < hi[0]; cx++ )
			{
			studioPart_t part[8];
			if( small && !Studio_MiniParts( m_map.Get( cx, cy, cz ), part ))
			{
				if( place ) continue;
				memset( part, 0, sizeof( part )); // cannot be divided: cleared as a whole
			}
			for( int k = 0; k < f * f * f; k++ )
			{
				const int x = cx * f + ( k & 1 ), y = cy * f + ( k >> 1 & 1 ), z = cz * f + ( k >> 2 );
				if( x < lo[0] || y < lo[1] || z < lo[2] || x >= hi[0] || y >= hi[1] || z >= hi[2] ) continue;
				const auto set = [&]( int b ) { if( small ) part[k] = (studioPart_t)b; else SetCell( x, y, z, b ); };
				if( !sloped ) { set( place ? block : STU_AIR ); continue; }
				// one layer: all blocks; more layers: stairs or a ramp over the whole area, solid below,
				// and the blocks that are already there stay
				const int t = dir >= 2 ? hi[a] - 1 - ( a ? y : x ) : ( a ? y : x ) - lo[a];
				const int shape = m_iShape == SHAPE_GENTLE ? Studio_Transform( GentleHalf( m_hotbar[m_iSlot], ( t & 1 ) != 0, dir ), 0, m_bFlip ? 4 : 0 ) : block;
				const int step = m_iShape == SHAPE_GENTLE ? t / 2 : t, top = m_bFlip ? hi[2] - 1 - step : lo[2] + step; // flipped: below a ceiling
				if( !flight ) set( shape );
				else if(( m_bFlip ? z >= top : z <= top ) && !( small ? part[k] : m_map.Get( x, y, z ))) set( z == top ? shape : Studio_ShapeMaterial( block ));
			}
			if( !small ) continue;
			const int cell = Studio_MiniCell( part );
			if( cell >= 0 ) SetCell( cx, cy, cz, cell );
			else Note( "Too many different small blocks on this map", 4.0f );
			}
			m_iMarks = 0;
			EndStep();
		}
		else if( m_iMarks == 1 )
		{
			m_clip = CStudioMap();
			m_clip.sx = hi[0] - lo[0]; m_clip.sy = hi[1] - lo[1]; m_clip.sz = hi[2] - lo[2];
			m_clip.unit = m_map.unit;
			m_clip.cells.reserve( m_clip.sx * m_clip.sy * m_clip.sz );
			for( int z = lo[2]; z < hi[2]; z++ ) for( int y = lo[1]; y < hi[1]; y++ ) for( int x = lo[0]; x < hi[0]; x++ )
				m_clip.cells.push_back( (studioCell_t)m_map.Get( x, y, z ));
			m_bClipDirty = true;
			m_iMarks = 2;
			Note( "Copied. Place = paste here", 4.0f );
		}
		else if( m_clip.sx ) PasteClip( c );
		return;
	}

	if( place )
	{
		if( !m_bTarget || m_iTool == TOOL_PICK ) return;
		if( Studio_IsDoor( block ))
		{
			std::vector<std::array<int, 3> > door;
			DoorPlace( door );
			for( size_t i = 0; i < door.size(); i++ ) SetCell( door[i][0], door[i][1], door[i][2], block );
			if( (int)door.size() < 2 * m_map.Headroom( )) Note( "There is not enough room: a door needs 2 free blocks in width", 5.0f );
			EndStep();
			return;
		}
		const bool small = Small();
		const int cell[3] = { m_target[0] / ( small ? 2 : 1 ), m_target[1] / ( small ? 2 : 1 ), m_target[2] / ( small ? 2 : 1 ) };
		int put = block;
		if( small )
		{
			studioPart_t part[8];
			Studio_MiniParts( m_map.Get( cell[0], cell[1], cell[2] ), part );
			part[( m_target[0] & 1 ) + 2 * ( m_target[1] & 1 ) + 4 * ( m_target[2] & 1 )] = (studioPart_t)block;
			put = std::max( Studio_MiniCell( part ), 0 );
		}
		if( !m_bFly && ( Studio_IsSolid( block ) || Studio_IsModel( block ) || Studio_IsGlass( block )))
		{
			// not into the player
			const int old = m_map.Get( cell[0], cell[1], cell[2] );
			const bool before = Blocked( m_pos );
			m_map.Set( cell[0], cell[1], cell[2], put );
			const bool in = Blocked( m_pos ) && !before;
			m_map.Set( cell[0], cell[1], cell[2], old );
			if( in ) return;
		}
		if( small ) SetUnit( m_target[0], m_target[1], m_target[2], block );
		else SetCell( cell[0], cell[1], cell[2], block );
		if( block == STU_HIGHGRASS && !m_map.Get( cell[0], cell[1], cell[2] + 1 )) SetCell( cell[0], cell[1], cell[2] + 1, block );
	}
	else if( m_bHit )
	{
		studioPart_t part[8];
		const int b = m_map.Get( m_hitCell[0], m_hitCell[1], m_hitCell[2] );
		if( m_bSmall && ( Studio_IsMini( b ) || Studio_IsSolid( b ) || Studio_IsShape( b )) && Studio_MiniParts( b, part ))
			SetUnit( m_hitSmall[0], m_hitSmall[1], m_hitSmall[2], STU_AIR );
		else RemoveWhole( m_hitCell );
	}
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
				const int b = m_map.Get( x, y, z );
				if( z < 0 || Studio_IsSolid( b ) || b == STU_GLASS ) return true;
				if( Studio_IsOpen( b ) && !Studio_IsSheet( b ))
				{
					float span[STU_PIECES][2];
					const int n = Studio_ShapeFill( m_map.Model( x, y, z ), p[0] - r - x, p[1] - r - y, p[0] + r - x, p[1] + r - y, span );
					for( int i = 0; i < n; i++ ) if( feet < z + span[i][1] && head > z + span[i][0] ) return true;
				}
				else if( Studio_IsBars( b )) // wire: as thick as in the game
				{
					const int arms = m_map.Model( x, y, z ) / STU_JOIN & 15;
					const float t = 0.125f;
					const bool alongX = ( arms & 5 ) || !arms, alongY = ( arms & 10 ) != 0;
					if(( alongX && p[1] + r > y + 0.5f - t && p[1] - r < y + 0.5f + t ) || ( alongY && p[0] + r > x + 0.5f - t && p[0] - r < x + 0.5f + t )) return true;
				}
				else if(( Studio_IsModel( b ) || b == STU_WINDOW ) && feet < z + Studio_ShapeTop( m_map.Model( x, y, z ), p[0] - r - x, p[1] - r - y, p[0] + r - x, p[1] + r - y )) return true;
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
	Grow();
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
	const int off[3], int unit, const uint8_t bright[4], uint8_t alpha, float scale )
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
		q.uv[0] = ( a == 0 ? p[1] : p[0] ) * scale;
		q.uv[1] = ( a == 2 ? -p[1] : -p[2] ) * scale;
		q.color[0] = q.color[1] = q.color[2] = bright[c];
		q.color[3] = alpha;
		q.side = (uint8_t)side;
		out.push_back( q );
	}
}

// hidden: leave out the sides that lie on a whole block or on the same shape next to it
void CStudioBuild::AddShape( const CStudioMap &map, const int off[3], std::vector<std::vector<studioVert_t> > &out, int x, int y, int z, int block, const uint8_t col[4], bool hidden )
{
	studioQuad_t quads[STU_QUADS];
	const int model = block, cell[3] = { x, y, z };
	const int n = Studio_ShapeQuads( model, quads );
	block %= STU_JOIN;
	// axes along which the same block goes on in the same form
	const bool sheet = Studio_IsSheet( block );
	int same = 0;
	if( Studio_IsShape( block ))
	{
		const int kind = Studio_ShapeKind( block ), dir = Studio_ShapeDir( block );
		same = kind == STU_ROUND ? 1 << dir : ( kind == STU_QUARTER ? 1 << ( dir >> 2 ) : ( kind == STU_UPRIGHT ? 4 : 0 ) | 1 << ( 1 - ( dir & 1 )));
	}
	else if( !Studio_IsMini( block ) && block != STU_BOX && block != STU_LANTERN ) same = Studio_Item( block ) == STU_I_MANHOLE ? 3 : 7;
	for( int i = 0; i < n; i++ )
	{
		const studioQuad_t &q = quads[i];
		const int a = q.axis;
		if( hidden && q.border )
		{
			int c[3] = { x, y, z };
			c[q.side / 2] += ( q.side & 1 ) ? -1 : 1;
			if( map.Solid( c[0], c[1], c[2] ) || c[2] < 0 ) continue;
			if(( same >> ( q.side / 2 ) & 1 ) && map.Get( c[0], c[1], c[2] ) == block ) continue;
		}
		const float shade = q.side != 6 ? s_shade[q.side] : ( sheet ? 0.92f : q.n[0] * q.n[0] * 0.8f + q.n[1] * q.n[1] * 0.68f + q.n[2] * q.n[2] * ( q.n[2] > 0 ? 1.0f : 0.55f ));
		for( int k = 0; k < 4; k++ )
		{
			studioVert_t v;
			float p[3];
			for( int j = 0; j < 3; j++ ) { p[j] = cell[j] + q.p[k][j]; v.pos[j] = p[j] * map.unit + off[j]; }
			v.uv[0] = a == 0 ? p[1] : p[0];
			v.uv[1] = a == 2 ? -p[1] : -p[2];
			if( q.fine ) { v.uv[0] *= 2; v.uv[1] *= 2; }
			const int span = Studio_TextureSpan( q.tex );
			if( span > 1 ) { v.uv[0] /= span; v.uv[1] /= span; }
			for( int j = 0; j < 3; j++ ) v.color[j] = Studio_IsLightTexture( q.tex ) ? 255 : (uint8_t)( col[j] * shade );
			v.color[3] = col[3];
			v.side = (uint8_t)q.side;
			out[q.tex].push_back( v );
		}
	}
}

void CStudioBuild::AddPlant( const CStudioMap &map, const int off[3], std::vector<std::vector<studioVert_t> > &out, int x, int y, int z, int block, const uint8_t col[4] )
{
	// the pictures of a high plant meet one unit above the edge, see Studio_Plants
	const float top = block > STU_JOIN ? 1.03f : 0.97f, low = block % STU_JOIN == STU_HIGHGRASS && map.Get( x, y, z - 1 ) == STU_HIGHGRASS ? 0.03f : 0.0f;
	for( int k = 0; k < 2; k++ ) for( int i = 0; i < 4; i++ )
	{
		const float f = i == 1 || i == 2 ? 1.0f : 0.0f, t = i >= 2 ? top : low;
		studioVert_t v;
		v.pos[0] = ( x + ( k ? f : 1.0f - f )) * map.unit + off[0];
		v.pos[1] = ( y + f ) * map.unit + off[1];
		v.pos[2] = ( z + t ) * map.unit + off[2];
		v.uv[0] = f; v.uv[1] = 1.0f - t;
		memcpy( v.color, col, 4 );
		v.side = 6;
		out[block > STU_JOIN ? (int)STUT_HIGHSTEM : Studio_BlockTexture( block, 1 )].push_back( v );
	}
}

// how a texture is drawn
static int TextureKind( int t )
{
	if( t == STUT_WATER ) return STUDIO_WATER;
	if( t == STUT_FALL ) return STUDIO_FALL;
	if( t == STUT_GLASS || t == STUT_WINDOW ) return STUDIO_BLEND;
	return Studio_IsCutTexture( t ) ? STUDIO_CUT : STUDIO_SOLID;
}

void CStudioBuild::BuildChunk( int cx, int cy )
{
	studioChunk_t &c = m_chunks[cy * m_cx + cx];
	c.dirty = false;
	int off[3];
	m_map.OriginOffset( off );
	const int lo[3] = { cx * CHUNK, cy * CHUNK, 0 };
	const int hi[3] = { std::min( lo[0] + CHUNK, m_map.sx ), std::min( lo[1] + CHUNK, m_map.sy ), m_map.sz };
	const int topZ = BuildMesh( m_map, lo, hi, off, c.verts );
	for( int k = 0; k < 3; k++ ) { c.mins[k] = (float)( lo[k] * m_map.unit + off[k] ); c.maxs[k] = (float)( hi[k] * m_map.unit + off[k] ); }
	c.maxs[2] = (float)( topZ * m_map.unit );
}

int CStudioBuild::BuildMesh( const CStudioMap &map, const int lo[3], const int hi[3], const int off[3], mesh_t &out )
{
	out.assign( STUT_COUNT, std::vector<studioVert_t>( ));
	int topZ = 0;

	// highest solid block of every column: what is below it is drawn darker, like a shadow
	const int wide = hi[0] - lo[0] + 2, deep = hi[1] - lo[1] + 2;
	std::vector<int> roof( wide * deep );
	for( int y = -1; y < deep - 1; y++ ) for( int x = -1; x < wide - 1; x++ )
	{
		int z = map.sz - 1;
		while( z >= 0 && !map.Solid( lo[0] + x, lo[1] + y, z ) && !map.Shape( lo[0] + x, lo[1] + y, z )) z--;
		roof[( y + 1 ) * wide + x + 1] = z;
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
				const int b = map.Get( p[0], p[1], p[2] ), n = map.Get( q[0], q[1], q[2] );
				if( !Studio_IsSolid( b ) && b != STU_WATER && b != STU_GLASS ) continue; // shapes, decoration: below
				if( Studio_IsSolid( n ) || (( b == STU_WATER || b == STU_GLASS ) && n == b )) continue;
				if( q[2] < 0 ) continue; // under the map

				uint32_t ao = 0; // 2 bits for each corner, 3 = open
				const bool bright = b == STU_WATER || b == STU_GLASS || Studio_IsLight( b );
				if( bright ) ao = 0xFF;
				else for( int k = 0; k < 4; k++ )
				{
					const int du = ( k == 1 || k == 2 ) ? 1 : -1, dv = k >= 2 ? 1 : -1;
					int r[3] = { q[0], q[1], q[2] };
					r[u] += du; const bool s1 = map.Solid( r[0], r[1], r[2] );
					r[v] += dv; const bool s3 = map.Solid( r[0], r[1], r[2] );
					r[u] -= du; const bool s2 = map.Solid( r[0], r[1], r[2] );
					ao |= (uint32_t)( s1 && s2 ? 0 : 3 - s1 - s2 - s3 ) << ( k * 2 );
				}
				const bool shadow = !bright && q[2] < roof[( Clamp( q[1] - lo[1], -1, deep - 2 ) + 1 ) * wide + Clamp( q[0] - lo[0], -1, wide - 2 ) + 1];
				m = ( Studio_BlockTexture( b, a == 2 ? ( side & 1 ? 2 : 0 ) : 1 ) + 1 ) | ao << 8 | (uint32_t)shadow << 16 | (uint32_t)( Studio_IsLight( b ) || b == STU_WATER ) << 17;
				if( b == STU_WATER )
				{
					// the surface lies a bit below the edge, as in the finished level
					if( side != 4 ) m = ( m & ~0xFFu ) | ( STUT_FALL + 1 );
					if( a < 2 && map.Get( p[0], p[1], p[2] + 1 ) != STU_WATER ) m |= 1u << 18;
				}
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
					for( ; j + f < nv && !( m >> 18 & 1 ); f++ )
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
				const bool water = tex == STUT_WATER || tex == STUT_FALL;
				const float drop = 5.0f / map.unit;
				AddQuad( out[tex], side, (float)( d + ( dir > 0 )) - ( tex == STUT_WATER ? drop : 0.0f ), (float)( lo[u] + i ), (float)( lo[v] + j ),
					(float)( lo[u] + i + e ), (float)( lo[v] + j + f ) - (( m >> 18 & 1 ) ? drop : 0.0f ), off, map.unit, br,
					water ? 125 : ( tex == STUT_GLASS ? 100 : 255 ), water ? map.unit / (float)STU_WATERTEX : 1.0f / Studio_TextureSpan( tex ));
			}
		}
	}
	for( int z = 0; z < hi[2]; z++ ) for( int y = lo[1]; y < hi[1]; y++ ) for( int x = lo[0]; x < hi[0]; x++ )
	{
		const int b = map.cells[map.Index( x, y, z )];
		if( !Studio_IsShape( b ) && !Studio_IsDecor( b ) && !Studio_IsMini( b )) continue;
		const uint8_t l = z < roof[( y - lo[1] + 1 ) * wide + x - lo[0] + 1] && !Studio_IsLight( b ) ? 178 : 255, col[4] = { l, l, l, (uint8_t)( b == STU_WINDOW ? 160 : 255 ) };
		if( Studio_IsPlant( b )) AddPlant( map, off, out, x, y, z, map.Model( x, y, z ), col );
		else AddShape( map, off, out, x, y, z, map.Model( x, y, z ), col, true );
		topZ = std::max( topZ, z + 1 );
	}
	return topZ;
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
void CStudioBuild::AddWireBox( const int lo[3], const int hi[3], const uint8_t col[4], bool small )
{
	const float o = 0.012f, f = small ? 0.5f : 1.0f;
	const float a0[3] = { lo[0] * f - o, lo[1] * f - o, lo[2] * f - o }, a1[3] = { hi[0] * f + o, hi[1] * f + o, hi[2] * f + o };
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
		for( size_t i = first; i < m_devs.size(); i++ ) m_devs[i].uv[0] += 2.0f * Studio_DevIndex( b );
	}
}

int CStudioBuild::Batches( const studioBatch_t **list )
{
	m_batches.clear();
	*list = NULL;
	if( !m_bActive || m_chunks.empty( )) return 0;

	for( int y = 0; y < m_cy; y++ ) for( int x = 0; x < m_cx; x++ )
		if( m_chunks[y * m_cx + x].dirty ) BuildChunk( x, y );

	static std::vector<studioVert_t> dev[STU_NUM_DEVS];
	if( m_bDevsDirty )
	{
		BuildDevices();
		for( int i = 0; i < STU_NUM_DEVS; i++ ) dev[i].clear();
		for( size_t i = 0; i < m_devs.size(); i++ )
		{
			const int t = (int)( m_devs[i].uv[0] * 0.5f + 0.01f );
			studioVert_t v = m_devs[i];
			v.uv[0] -= 2.0f * t;
			dev[Clamp( t, 0, STU_NUM_DEVS - 1 )].push_back( v );
		}
	}

	studioBatch_t b;
	// solid, plants, then what can be seen through, far parts first
	std::vector<std::pair<float, int> > order;
	for( size_t i = 0; i < m_chunks.size(); i++ )
	{
		const float dx = ( (int)i % m_cx + 0.5f ) * CHUNK - m_pos[0], dy = ( (int)i / m_cx + 0.5f ) * CHUNK - m_pos[1];
		order.push_back( std::make_pair( -( dx * dx + dy * dy ), (int)i ));
	}
	std::sort( order.begin(), order.end( ));
	for( int pass = STUDIO_SOLID; pass <= STUDIO_BLEND; pass++ )
		for( size_t i = 0; i < order.size(); i++ )
		{
			const studioChunk_t &c = m_chunks[order[i].second];
			for( int t = 0; t < (int)c.verts.size(); t++ )
			{
				if( c.verts[t].empty( )) continue;
				b.kind = TextureKind( t );
				if( std::min( b.kind, (int)STUDIO_BLEND ) != pass ) continue;
				b.verts = &c.verts[t][0]; b.numVerts = (int)c.verts[t].size(); b.texture = t;
				memcpy( b.mins, c.mins, sizeof( b.mins )); memcpy( b.maxs, c.maxs, sizeof( b.maxs ));
				m_batches.push_back( b );
			}
		}

	int off[3];
	m_map.OriginOffset( off );
	for( int k = 0; k < 3; k++ ) { b.mins[k] = -16000; b.maxs[k] = 16000; }
	for( int i = 0; i < STU_NUM_DEVS; i++ )
	{
		if( dev[i].empty() || m_iShot ) continue; // not on the picture of the map
		b.verts = &dev[i][0]; b.numVerts = (int)dev[i].size(); b.texture = STUT_DEV_CT + i; b.kind = STUDIO_SOLID;
		m_batches.push_back( b );
	}

	// cell under the crosshair, area of the tool, zones of the devices
	static std::vector<std::vector<studioVert_t> > ghost; // one list per texture
	m_lines.clear();
	if( m_iModal == MODAL_NONE && !m_iShot )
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
			else if( m_clip.sx && (( m_iMarks == 2 && m_iTool == TOOL_COPY ) || m_iTool == TOOL_MODEL ))
			{
				ClipOrigin( c, lo );
				hi[0] = lo[0] + m_clip.sx; hi[1] = lo[1] + m_clip.sy; hi[2] = lo[2] + m_clip.sz;
				if( m_bClipDirty )
				{
					m_bClipDirty = false;
					const int zero[3] = { 0, 0, 0 }, size[3] = { m_clip.sx, m_clip.sy, m_clip.sz };
					m_clip.unit = m_map.unit;
					BuildMesh( m_clip, zero, size, zero, m_clipVerts );
				}
				static std::vector<std::vector<studioVert_t> > moved;
				moved = m_clipVerts;
				for( size_t t = 0; t < moved.size(); t++ )
				{
					if( moved[t].empty( )) continue;
					for( size_t v = 0; v < moved[t].size(); v++ )
						for( int a = 0; a < 3; a++ ) moved[t][v].pos[a] += lo[a] * m_map.unit + off[a] + ( a == 2 ? 0.4f : 0.0f ); // a bit over the ground it will replace
					b.verts = &moved[t][0]; b.numVerts = (int)moved[t].size(); b.texture = (int)t; b.kind = TextureKind( (int)t );
					m_batches.push_back( b );
				}
			}
			const bool small = Small();
			std::vector<std::array<int, 3> > door;
			if( m_iTool == TOOL_SINGLE && m_bTarget && Studio_IsDoor( m_hotbar[m_iSlot] ))
			{
				DoorPlace( door );
				for( size_t i = 0; i < door.size(); i++ ) for( int a = 0; a < 3; a++ ) { lo[a] = std::min( lo[a], door[i][a] ); hi[a] = std::max( hi[a], door[i][a] + 1 ); }
			}
			AddWireBox( lo, hi, m_iMarks || m_iTool == TOOL_MODEL ? yellow : white, small );

			const int shape = BlockAt( m_target );
			for( size_t t = 0; t < ghost.size(); t++ ) ghost[t].clear();
			if( m_iTool == TOOL_SINGLE && m_bTarget && ( Studio_IsShape( shape ) || Studio_IsDecor( shape )) && !Studio_IsDoor( shape ))
			{
				// the shape as it would be placed
				const uint8_t glass[4] = { 255, 255, 255, 150 };
				ghost.resize( STUT_COUNT );
				if( Studio_IsPlant( shape )) AddPlant( m_map, off, ghost, c[0], c[1], c[2], shape, glass );
				else if( small )
				{
					studioPart_t part[8];
					memset( part, 0, sizeof( part ));
					part[( c[0] & 1 ) + 2 * ( c[1] & 1 ) + 4 * ( c[2] & 1 )] = (studioPart_t)shape;
					const int one = Studio_MiniCell( part );
					if( one > 0 ) AddShape( m_map, off, ghost, c[0] >> 1, c[1] >> 1, c[2] >> 1, one, glass, false );
				}
				else
				{
					// joined with its neighbours like after placing it
					const int old = m_map.Get( c[0], c[1], c[2] );
					m_map.Set( c[0], c[1], c[2], shape );
					AddShape( m_map, off, ghost, c[0], c[1], c[2], m_map.Model( c[0], c[1], c[2] ), glass, false );
					m_map.Set( c[0], c[1], c[2], old );
				}
				for( size_t t = 0; t < ghost.size(); t++ )
				{
					if( ghost[t].empty( )) continue;
					b.verts = &ghost[t][0]; b.numVerts = (int)ghost[t].size(); b.texture = (int)t; b.kind = STUDIO_BLEND;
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
		b.verts = &m_lines[0]; b.numVerts = (int)m_lines.size(); b.texture = -1; b.kind = STUDIO_SOLID;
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
	else if( key == 'r' ) { if( m_clip.sx && ( m_iTool == TOOL_MODEL || m_iMarks == 2 )) TurnClip( 1, 0 ); else TurnBlock(); }
	else if( key == 't' ) { if( m_clip.sx && ( m_iTool == TOOL_MODEL || m_iMarks == 2 )) TurnClip( 0, 2 ); else m_bFlip = !m_bFlip; }
	else if( key == 'm' ) m_iModal = m_iModal == MODAL_MODELS ? MODAL_NONE : MODAL_MODELS;
	else if( key == 'h' ) { m_bSmall = !m_bSmall; m_iMarks = 0; }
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

// name under a block picture: a long one goes on two lines
void CStudioBuild::Label( int x, int y, int w, int h, const char *name, int px, unsigned int col )
{
	char a[96];
	Q_strncpy( a, L( name ), sizeof( a ));
	if( PC_TextW( Font( px ), a ) > w - U( 6 ))
	{
		const int len = (int)strlen( a );
		int cut = -1;
		for( int i = 1; i < len - 1; i++ )
			if( a[i] == ' ' && ( cut < 0 || abs( i * 2 - len ) < abs( cut * 2 - len ))) cut = i;
		if( cut > 0 )
		{
			a[cut] = 0;
			Text( x, y, w, h / 2, a, px, col, QM_CENTER );
			Text( x, y + h / 2, w, h / 2, a + cut + 1, px, col, QM_CENTER );
			return;
		}
	}
	Text( x, y, w, h, a, px, col, QM_CENTER );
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
	if( block <= 0 || !Studio_IsValid( block )) return 0;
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
	ID_TURN, ID_SKY, ID_SMALL, ID_FLIP, ID_MIRROR, ID_PANEL, ID_FILLMODE,
	ID_TOOL = 40, ID_SLOT = 50, ID_TAB = 60, ID_SHAPE = 70, ID_SIZE = 90, ID_BAR = 92, ID_CELL = 100 // + number of the block
};

// the two columns on the left. They can be put away, then only one button stays (and the turning of what needs it)
void CStudioBuild::DrawPanel( int left )
{
	const pcScheme_t &s = g_pcScheme;
	const float rowH = 60.0f;
	const int bh = U( 54 ), x1 = left + U( 20 ), w1 = U( 200 ), x2 = left + U( 230 ), w2 = U( 220 );
	#define ROW( i ) U( 74.0f + ( i ) * rowH )
	const int slot = m_hotbar[m_iSlot];
	const bool canShape = Studio_MakeShape( slot, STU_HALF, 0 ) != 0, clip = m_clip.sx && ( m_iTool == TOOL_MODEL || ( m_iTool == TOOL_COPY && m_iMarks == 2 ));
	const bool road = slot == STU_LANEX || slot == STU_YELLOWX || slot == STU_ZEBRAX;
	const bool wall = m_iTool == TOOL_FILL && m_iMarks == 1 && m_iFill == FILL_WALL;
	const bool canTurn = clip || wall || Studio_Turns( slot ) || road || ( canShape && m_iShape != SHAPE_FULL && m_iShape != SHAPE_HALF );
	const bool canFlip = clip || ( canShape && m_iShape != SHAPE_FULL && m_iShape != SHAPE_UPRIGHT && m_iShape != SHAPE_ROUND );
	const bool open = EngFuncs::GetCvarFloat( "ui_studio_panel" ) != 0.0f;

	if( Btn( ID_PANEL, x1, ROW( 0 ), open ? w1 : U( 150 ), bh, open ? "< Hide tools" : "Tools >", !open )) EngFuncs::CvarSetValue( "ui_studio_panel", open ? 0.0f : 1.0f );

	int turnX = x2, turnY = ROW( SHAPE_COUNT );
	if( open )
	{
		static const char *const tools[TOOL_COUNT] = { "Single block", "Fill area", "Copy area", "Pick block", "Models" };
		for( int i = 0; i < TOOL_COUNT; i++ )
		{
			if( !Btn( ID_TOOL + i, x1, ROW( 1 + i ), w1, bh, tools[i], m_iTool == i )) continue;
			if( i == TOOL_MODEL ) m_iModal = MODAL_MODELS;
			else SetTool( i );
		}
		if( Btn( ID_SMALL, x1, ROW( 1 + TOOL_COUNT ), w1, bh, m_bSmall ? "Block size: 0.5" : "Block size: 1", m_bSmall ))
		{
			m_bSmall = !m_bSmall;
			if( m_bSmall ) Note( Studio_IsSolid( m_hotbar[m_iSlot] ) ? "Blocks of half the size, also stairs and slopes. Break takes away a small piece" : "This block has no small size, choose another one", 5.0f );
		}
		if( m_iTool == TOOL_FILL )
		{
			static const char *const modes[FILL_COUNT] = { "Area: free", "Area: upright", "Area: flat" };
			if( Btn( ID_FILLMODE, x1, ROW( 2 + TOOL_COUNT ), w1, bh, modes[m_iFill], m_iFill != FILL_FREE ))
			{
				m_iFill = ( m_iFill + 1 ) % FILL_COUNT;
				Note( m_iFill == FILL_WALL ? "Upright area: first corner on the ground, then look up and place the second corner" :
					m_iFill == FILL_FLAT ? "Flat area: both corners at the same height, also in the air" : "Place = first corner, then second corner. Break = clear the area", 5.0f );
			}
		}

		// shapes, drawn with the chosen block
		static const char *const shapes[SHAPE_COUNT] = { "Whole block", "Stairs", "Slope", "Gentle slope", "Half block", "Upright half", "Round block", "Rounded corner" };
		static const int kinds[SHAPE_COUNT] = { -1, STU_STAIRS, STU_SLOPE, STU_SLOPE_LOW, STU_HALF, STU_UPRIGHT, STU_ROUND, STU_QUARTER }, dirs[SHAPE_COUNT] = { 0, 0, 0, 0, 0, 0, 1, 1 };
		for( int i = 0; i < SHAPE_COUNT && !clip; i++ )
		{
			const int y = ROW( i ), ic = U( 44 );
			const bool on = canShape ? m_iShape == i : i == 0;
			bool click;
			const bool hl = Held( ID_SHAPE + i, x2, y, w2, bh, NULL, &click );
			PC_Box( x2, y, w2, bh, on ? s.bgDark : s.bg, on || hl );
			DrawPic( Icon( i == 0 ? slot : Studio_MakeShape( canShape ? slot : STU_CONCRETE, kinds[i], dirs[i] )), x2 + U( 8 ), y + ( bh - ic ) / 2, ic, ic, canShape || i == 0 ? 255 : 90 );
			Text( x2 + U( 60 ), y, w2 - U( 64 ), bh, shapes[i], 20, !canShape && i ? s.textDim : ( on || hl ? s.textBright : s.text ), QM_LEFT );
			if( !click ) continue;
			EngFuncs::PlayLocalSound( uiStatic.sounds[SND_LAUNCH] );
			if( i && !canShape ) { Note( "This block has no stairs or slopes, choose another one", 4.0f ); continue; }
			m_iShape = i;
			m_iTurn = 0;
			if( m_iTool == TOOL_FILL ) SetTool( TOOL_FILL ); // its help text
			else if( i == SHAPE_GENTLE ) Note( "Two blocks long: place the second one behind the first", 4.0f );
			else if( i == SHAPE_STAIRS || i == SHAPE_SLOPE ) Note( "It goes up in the direction you look. Turn = another direction", 4.0f );
			else if( i >= SHAPE_ROUND ) Note( "Press Turn until it lies the way you want", 4.0f );
		}
		if( clip ) turnY = ROW( 0 );
	}
	else { turnX = x1; turnY = ROW( 1 ); }

	if( clip )
	{
		if( Btn( ID_TURN, turnX, turnY, w2, bh, "Turn" )) TurnClip( 1, 0 );
		if( Btn( ID_MIRROR, turnX, turnY + U( rowH ), w2, bh, "Swap left and right" )) TurnClip( 0, 1 );
		if( Btn( ID_FLIP, turnX, turnY + U( 2 * rowH ), w2, bh, "Upside down" )) TurnClip( 0, 2 );
		if( m_iTool == TOOL_MODEL )
		{
			if( Btn( ID_SHAPE, turnX, turnY + U( 3 * rowH ), w2, bh, "Other model" )) m_iModal = MODAL_MODELS;
			if( Btn( ID_SHAPE + 1, turnX, turnY + U( 4 * rowH ), w2, bh, "Put away" )) SetTool( TOOL_SINGLE );
		}
	}
	else
	{
		const int half = ( w2 - U( 6 )) / 2;
		if( canTurn && Btn( ID_TURN, turnX, turnY, half, bh, "Turn" )) TurnBlock();
		if( canFlip && Btn( ID_FLIP, turnX + half + U( 6 ), turnY, half, bh, "Flip", m_bFlip )) m_bFlip = !m_bFlip;
	}
	#undef ROW
}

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
	if( Btn( ID_PLAY, right - U( 448 ), by, U( 250 ), bh, "Save and play" ) && !m_iPlayDelay ) SaveMap( AFTER_PLAY );
	if( Btn( ID_MENU, right - U( 190 ), by, U( 180 ), bh, "To menu" ))
		m_iModal = MODAL_LEAVE;

	DrawPanel( left );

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
		if( !hp || !Studio_IsDoor( m_hotbar[m_iSlot] )) Act( hp ); // one door for each press
		m_flNextAct = now + 0.12;
	}

	// quick bar
	const int hw = U( 984 ), hx = ( W - hw ) / 2, hy = H - U( 122 );
	PC_Box( hx, hy, hw, U( 110 ), s.bg, false );
	for( int i = 0; i < 8; i++ )
	{
		const int x = hx + U( 12.0f + i * 104 ), y = hy + U( 12 ), w = U( 94 ), h = U( 86 );
		if( BlockCell( ID_SLOT + i, x, y, w, h, m_hotbar[i], m_iSlot == i ))
		{
			// the chosen slot again: the store, for another block in it
			if( m_iSlot == i ) { m_iModal = MODAL_BLOCKS; m_iPick = m_hotbar[i]; }
			m_iSlot = i;
			if( m_iTool == TOOL_MODEL || m_iTool == TOOL_PICK ) { m_iTool = TOOL_SINGLE; m_clip = CStudioMap(); }
		}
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

	// size of the area
	if( m_iMarks == 1 && ( m_bTarget || m_bHit ))
	{
		const int *c = m_iTool == TOOL_COPY && m_bHit ? m_hitCell : m_target;
		char size[48];
		int d[3];
		for( int a = 0; a < 3; a++ ) d[a] = abs( c[a] - m_mark[0][a] ) + 1;
		snprintf( size, sizeof( size ), "%d x %d x %d", d[0], d[1], d[2] );
		const int w = PC_TextW( Font( 21 ), size ) + U( 30 );
		PC_Box(( W - w ) / 2, H / 2 + U( 34 ), w, U( 38 ), s.bg, false );
		Text(( W - w ) / 2, H / 2 + U( 34 ), w, U( 38 ), size, 21, s.textBright, QM_CENTER );
	}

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

struct studioCategory_t { const char *name; const char *help[3]; int blocks[37]; };
static const studioCategory_t s_categories[] =
{
	{ "Earth and rock", { "Water: players can swim in it, and it falls down where its side is open.", NULL, NULL },
		{ STU_GRASS, STU_MEADOW, STU_DIRT, STU_STONE, STU_MOSS, STU_SANDSTONE, STU_SAND, STU_SNOW, STU_GRANITE, STU_WATER, 0 } },
	{ "Building", { "Fences, railings and windows join with the blocks next to them.", "Glass and windows break when they are shot, and are whole again in the next round.",
			"Doors open when somebody walks against them, and close by themselves." },
		{ STU_BRICK, STU_GRAYBRICK, STU_PLANK, STU_PARQUET, STU_CONCRETE, STU_METAL, STU_STEELPLATE, STU_STONE, STU_SANDSTONE, STU_MARBLE, STU_TILE, STU_REDTILE, STU_CHECKER, STU_ROOF,
		STU_PAINTWHITE, STU_PAINTYELLOW, STU_PAINTBLUE, STU_PAINTGREEN, STU_PAINTPINK, STU_GLASS, STU_WINDOW, STU_FENCE, STU_RAILING, STU_DOORWOOD, STU_DOORIRON, 0 } },
	{ "City", { "Road lines and crossings are put down in the direction you look. Turn = the other way", "Bulbs of the street lamps and neon give light.", NULL },
		{ STU_ASPHALT, STU_LANEX, STU_YELLOWX, STU_ZEBRAX, STU_SIDEWALK, STU_CURB, STU_OFFICE, STU_FLATS, STU_FLATSLIT, STU_SHUTTER, STU_SCREEN, STU_NEONPINK, STU_NEONBLUE,
		STU_ITEM( STU_I_POLE, 0 ), STU_ITEM( STU_I_STREETLAMP, 0 ), STU_ITEM( STU_I_TRAFFIC, 0 ), STU_ITEM( STU_I_SIGN, 0 ), STU_ITEM( STU_I_BENCH, 0 ), STU_ITEM( STU_I_TRASH, 0 ), STU_ITEM( STU_I_HYDRANT, 0 ),
		STU_ITEM( STU_I_CONE, 0 ), STU_ITEM( STU_I_AIRCON, 0 ), STU_ITEM( STU_I_MANHOLE, 0 ), 0 } },
	{ "Vehicles", { "Wheel: half a block thick. Any block can also be round: shape Round block.", "Build with block size 0.5 and slopes for a fine car body.", NULL },
		{ STU_ITEM( STU_I_WHEEL, 0 ), STU_CARRED, STU_CARBLUE, STU_CARWHITE, STU_CARBLACK, STU_CARYELLOW, STU_CARGLASS, STU_RUBBER, STU_HEADLIGHT, STU_TAILLIGHT, STU_GRILLE,
		STU_CONTRED, STU_CONTBLUE, STU_CONTGREEN, STU_STEELPLATE, STU_HAZARD, 0 } },
	{ "Decoration", { "Lamps and lanterns light the blocks around them.", NULL, NULL },
		{ STU_LAMP, STU_NEON, STU_NEONPINK, STU_NEONBLUE, STU_LANTERN, STU_CRATE, STU_AMMO, STU_BARREL, STU_BOX, STU_SANDBAG, STU_TABLE, STU_BOOKS, STU_HAY, STU_CLOTHRED, STU_CLOTHBLUE, STU_CARPETRED, STU_CARPETBLUE, 0 } },
	{ "Plants", { "Players and bullets go through plants. High grass hides a player, put more of it on top to make it higher.", NULL, NULL },
		{ STU_ROSE, STU_DAISY, STU_ITEM( STU_I_SUNFLOWER, 0 ), STU_ITEM( STU_I_TULIPRED, 0 ), STU_ITEM( STU_I_TULIPYELLOW, 0 ), STU_ITEM( STU_I_LAVENDER, 0 ), STU_ITEM( STU_I_HYDRANGEA, 0 ),
		STU_ITEM( STU_I_MARIGOLD, 0 ), STU_ITEM( STU_I_LILY, 0 ), STU_ITEM( STU_I_FERN, 0 ), STU_ITEM( STU_I_MUSHROOM, 0 ), STU_ITEM( STU_I_WHEAT, 0 ), STU_TALLGRASS, STU_HIGHGRASS, STU_BUSH, STU_REED, STU_ITEM( STU_I_VINE, 0 ), STU_HEDGE,
		STU_LOG, STU_BIRCH, STU_OLDBARK, STU_PALMBARK, STU_BAMBOO, STU_LEAVES, STU_LEAFDARK, STU_LEAFLIGHT, STU_LEAFPINK, STU_LEAFAUTUMN, STU_LEAFPINE, 0 } },
	{ "Cage", { "Bars and wire join with each other. Players cannot pass, bullets go through.", "Cage door: opens when somebody walks against it.", "Ready-made cages are in Models, tab Street and cage." },
		{ STU_ITEM( STU_I_BARS, 0 ), STU_CAGEDOOR, STU_ITEM( STU_I_MESH, 0 ), STU_ITEM( STU_I_BARBED, 0 ), STU_ITEM( STU_I_POLE, 0 ), STU_STEELPLATE, STU_RAILING, STU_FENCE, STU_DOORIRON, STU_CONCRETE, 0 } },
	{ "Devices", { NULL, NULL, NULL }, { 0 } },
};
#define NUM_TABS ( (int)( sizeof( s_categories ) / sizeof( s_categories[0] )))

// A block that is touched goes into the chosen slot of the quick bar at once. The slots are shown below the blocks
void CStudioBuild::DrawBlocks( void )
{
	const pcScheme_t &s = g_pcScheme;
	const int W = (int)ScreenWidth, H = (int)ScreenHeight;
	const int x0 = ( W - U( 1340 )) / 2, y0 = ( H - U( 880 )) / 2;
	m_iModalDrawing = MODAL_BLOCKS;

	Dialog( x0, y0, U( 1340 ), U( 880 ), "Block store" );

	// tabs
	const int py = y0 + U( 106 ), tw = U( 159 );
	PC_Box( x0 + U( 20 ), py, U( 1300 ), U( 646 ), s.bg, false );
	for( int i = 0; i < NUM_TABS; i++ )
	{
		const int x = x0 + U( 20 ) + i * ( tw + U( 4 )), h = U( i == m_iTab ? 46 : 42 );
		bool click;
		Held( ID_TAB + i, x, py - h, tw, h, NULL, &click );
		PC_Box( x, py - h, tw, h, i == m_iTab ? s.bg : s.bgDark, false );
		if( i == m_iTab ) UI_FillRect( x + 2, py - 2, tw - 4, 4, s.bg );
		Text( x, py - h, tw, h, s_categories[i].name, 20, i == m_iTab ? s.text : s.textDim, QM_CENTER );
		if( click ) { m_iTab = i; EngFuncs::PlayLocalSound( uiStatic.sounds[SND_LAUNCH] ); }
	}

	const studioCategory_t &cat = s_categories[m_iTab];
	int chosen = 0, num = 0;
	for( ; cat.blocks[num]; num++ )
	{
		const int b = cat.blocks[num], x = x0 + U( 34.0f + num % 9 * 110 ), y = y0 + U( 120.0f + num / 9 * 130 ), w = U( 104 ), h = U( 124 );
		if( BlockCell( ID_CELL + b, x, y, w, h, b, b == m_iPick )) chosen = b;
		DrawPic( Icon( b ), x + U( 12 ), y + U( 8 ), U( 80 ), U( 80 ));
		Label( x, y + U( 88 ), w, U( 34 ), Studio_BlockName( b ), 15, b == m_iPick ? s.selText : s.text );
	}
	if( m_iTab == NUM_TABS - 1 )
	{
		static const int devs[STU_NUM_DEVS] = { STU_DEV_CT, STU_DEV_T, STU_DEV_RANDOM, STU_DEV_BOMBA, STU_DEV_BOMBB, STU_DEV_BUY, STU_DEV_LADDER };
		for( int i = 0; i < STU_NUM_DEVS; i++ )
		{
			const int b = devs[i], x = x0 + U( 34.0f + i * 141 ), y = y0 + U( 124 ), w = U( 133 ), h = U( 176 );
			if( BlockCell( ID_CELL + b, x, y, w, h, b, b == m_iPick )) chosen = b;
			DrawPic( Icon( b ), x + U( 20 ), y + U( 10 ), U( 92 ), U( 92 ));
			Label( x, y + U( 116 ), w, U( 44 ), Studio_BlockName( b ), 16, b == m_iPick ? s.selText : s.text );
		}
		static const char *const help[] = {
			"Spawn points: one is enough, the others are put around it.",
			"Random spawn: anybody can start here in the modes with random starts (DM, Gun Random).",
			"Put many of them all over the map, at least 8. The game takes one far from the enemies.",
			"Bomb site: 3 x 3 blocks. Without one there is no bomb on the map.",
			"Buy zone: 5 x 5 blocks. Without one, players buy where they spawn.",
			"Ladder: put it next to a wall, one above the other." };
		for( int i = 0; i < 6; i++ )
			Text( x0 + U( 40 ), y0 + U( 326.0f + i * 34 ), U( 980 ), U( 30 ), help[i], 18, s.textDim, QM_LEFT );
	}
	for( int i = 0; i < 3 && cat.help[i]; i++ )
		Text( x0 + U( 40 ), y0 + U( 126.0f + ( num + 8 ) / 9 * 130 + i * 30 ), U( 980 ), U( 28 ), cat.help[i], 18, s.textDim, QM_LEFT );

	// selected block
	const int gx = x0 + U( 1040 );
	GroupBox( gx, y0 + U( 134 ), U( 262 ), U( 598 ), "Selected" );
	DrawPic( Icon( m_iPick ), gx + U( 46 ), y0 + U( 164 ), U( 170 ), U( 170 ));
	Text( gx, y0 + U( 352 ), U( 262 ), U( 40 ), Studio_BlockName( m_iPick ), 22, s.text, QM_CENTER );
	const char *rows[4][2] = { { "Size", "1 block" }, { "Solid", Studio_IsSolid( m_iPick ) || Studio_IsModel( m_iPick ) || Studio_IsGlass( m_iPick ) || Studio_IsDoor( m_iPick ) || Studio_IsBars( m_iPick ) ? "Yes" : "No" },
		{ "Surface", Studio_BlockSound( m_iPick ) },
		{ "Stairs and slopes", Studio_MakeShape( m_iPick, STU_HALF, 0 ) ? "Yes" : "No" } };
	if( m_iPick == STU_DEV_BOMBA || m_iPick == STU_DEV_BOMBB ) rows[0][1] = "3 x 3";
	if( m_iPick == STU_DEV_BUY ) rows[0][1] = "5 x 5";
	if( Studio_IsDoor( m_iPick )) rows[0][1] = m_map.Headroom() == 3 ? "2 x 3" : "2 x 2";
	if( m_iPick == STU_HIGHGRASS ) rows[0][1] = "1 x 2";
	if( Studio_IsSolid( m_iPick )) rows[0][1] = "1 or 0.5";
	for( int i = 0; i < 4; i++ )
	{
		Text( gx + U( 14 ), y0 + U( 410.0f + i * 40 ), U( 234 ), U( 36 ), rows[i][0], 18, s.textDim, QM_LEFT );
		Text( gx + U( 14 ), y0 + U( 410.0f + i * 40 ), U( 234 ), U( 36 ), rows[i][1], 18, s.text, QM_RIGHT );
	}
	if( Btn( ID_USE, gx + U( 14 ), y0 + U( 664 ), U( 234 ), U( 52 ), "Ready-made models", false, 19 )) { m_iModal = MODAL_MODELS; return; }

	if( chosen )
	{
		EngFuncs::PlayLocalSound( uiStatic.sounds[SND_LAUNCH] );
		m_iPick = m_hotbar[m_iSlot] = chosen;
		if( m_iTool == TOOL_PICK || m_iTool == TOOL_MODEL ) SetTool( TOOL_SINGLE );
	}

	// the slots
	const int by = y0 + U( 768 );
	Text( x0 + U( 24 ), by, U( 250 ), U( 46 ), "Touch a slot, then a block:", 18, s.text, QM_LEFT );
	Text( x0 + U( 24 ), by + U( 40 ), U( 250 ), U( 46 ), "it goes into that slot", 18, s.textDim, QM_LEFT );
	for( int i = 0; i < 8; i++ )
	{
		const int x = x0 + U( 280.0f + i * 104 ), w = U( 94 ), h = U( 92 ), ic = U( 76 );
		if( BlockCell( ID_BAR + i, x, by, w, h, m_hotbar[i], m_iSlot == i )) { m_iSlot = i; m_iPick = m_hotbar[i]; }
		DrawPic( Icon( m_hotbar[i] ), x + ( w - ic ) / 2, by + ( h - ic ) / 2, ic, ic );
	}
	if( Btn( ID_CLOSE, x0 + U( 1140 ), by + U( 16 ), U( 180 ), U( 60 ), "Done" )) m_iModal = MODAL_NONE;
}

// ready-made models, with pictures made by the map code, one in each frame
void CStudioBuild::DrawModels( void )
{
	const pcScheme_t &s = g_pcScheme;
	const int W = (int)ScreenWidth, H = (int)ScreenHeight;
	const int x0 = ( W - U( 1340 )) / 2, y0 = ( H - U( 820 )) / 2;
	m_iModalDrawing = MODAL_MODELS;
	Dialog( x0, y0, U( 1340 ), U( 820 ), "Ready-made models" );

	static const char *const tabs[STU_TABS] = { "Trees", "Cars", "Houses", "Street and cage" };
	const int py = y0 + U( 106 ), tw = U( 220 );
	PC_Box( x0 + U( 20 ), py, U( 1300 ), U( 630 ), s.bg, false );
	for( int i = 0; i < STU_TABS; i++ )
	{
		const int x = x0 + U( 20 ) + i * ( tw + U( 4 )), h = U( i == m_iModelTab ? 46 : 42 );
		bool click;
		Held( ID_TAB + i, x, py - h, tw, h, NULL, &click );
		PC_Box( x, py - h, tw, h, i == m_iModelTab ? s.bg : s.bgDark, false );
		if( i == m_iModelTab ) UI_FillRect( x + 2, py - 2, tw - 4, 4, s.bg );
		Text( x, py - h, tw, h, tabs[i], 21, i == m_iModelTab ? s.text : s.textDim, QM_CENTER );
		if( click ) { m_iModelTab = i; EngFuncs::PlayLocalSound( uiStatic.sounds[SND_LAUNCH] ); }
	}
	int n = 0, chosen = -1;
	bool made = false;
	for( int i = 0; i < Studio_NumModels(); i++ )
	{
		const studioModel_t &info = Studio_ModelInfo( i );
		if( info.tab != m_iModelTab ) continue;
		const int x = x0 + U( 34.0f + n % 6 * 213 ), y = y0 + U( 122.0f + n / 6 * 304 ), w = U( 206 ), h = U( 296 );
		n++;
		if( BlockCell( ID_CELL + i, x, y, w, h, 0, m_iTool == TOOL_MODEL && m_iModel == i )) chosen = i;
		if( !m_modelPics[i] && !made )
		{
			made = true;
			// on a piece of grass, from the front
			CStudioMap model, land;
			Studio_MakeModel( i, model );
			land.sx = model.sx + 8; land.sy = model.sy + 8; land.sz = model.sz + 2;
			land.cells.assign( land.sx * land.sy * land.sz, STU_AIR );
			land.Fill( 0, 0, 0, land.sx, land.sy, 1, STU_GRASS );
			for( int q = 0; q < model.sz; q++ ) for( int v = 0; v < model.sy; v++ ) for( int u = 0; u < model.sx; u++ )
				if( model.Get( u, v, q )) land.Set( u + 4, v + 4, q + 1 - info.sink, model.Get( u, v, q ));
			const int size = 192;
			const float yaw = 215.0f, pitch = -22.0f, d2r = 3.14159265f / 180.0f;
			const float d = 1.05f * sqrtf( (float)( model.sx * model.sx + model.sy * model.sy + model.sz * model.sz )) + 0.5f;
			const float org[3] = { land.sx * 0.5f - cosf( yaw * d2r ) * cosf( pitch * d2r ) * d, land.sy * 0.5f - sinf( yaw * d2r ) * cosf( pitch * d2r ) * d, 1 - info.sink + model.sz * 0.5f - sinf( pitch * d2r ) * d };
			std::vector<uint8_t> px( size * size * 4 );
			land.Render( &px[0], size, size, org, yaw, pitch, 55.0f );
			char name[32];
			snprintf( name, sizeof( name ), "#studio_model%d.tga", i );
			m_modelPics[i] = Studio_MakePicture( name, &px[0], size, size );
		}
		DrawPic( m_modelPics[i], x + U( 8 ), y + U( 8 ), w - U( 16 ), w - U( 16 ));
		Text( x, y + U( 212 ), w, U( 40 ), info.name, 20, s.text, QM_CENTER );
	}
	Text( x0 + U( 30 ), y0 + U( 750 ), U( 1000 ), U( 50 ), "Touch a model, then Place puts it on the map. It can be changed afterwards like all blocks.", 18, s.textDim, QM_LEFT );
	if( Btn( ID_CLOSE, x0 + U( 1140 ), y0 + U( 748 ), U( 180 ), U( 54 ), "Close" )) m_iModal = MODAL_NONE;
	if( chosen < 0 ) return;
	EngFuncs::PlayLocalSound( uiStatic.sounds[SND_LAUNCH] );
	ChooseModel( chosen );
	m_iModal = MODAL_NONE;
}

void CStudioBuild::DrawSettings( void )
{
	const pcScheme_t &s = g_pcScheme;
	const int x0 = ( (int)ScreenWidth - U( 760 )) / 2, y0 = ( (int)ScreenHeight - U( 668 )) / 2;
	m_iModalDrawing = MODAL_SETTINGS;
	Dialog( x0, y0, U( 760 ), U( 668 ), "Settings" );

	static const char *const skies[STU_SKY_COUNT] = { "Day", "Dusk", "Night" };
	const char *cv[2] = { "ui_studio_speed", "ui_studio_sens" }, *lb[2] = { "Flying speed", "Look speed" };
	const float step[2] = { 2.0f, 0.2f }, mn[2] = { 4.0f, 0.4f }, mx[2] = { 30.0f, 3.0f };

	Text( x0 + U( 40 ), y0 + U( 90 ), U( 300 ), U( 52 ), "Light", 21, s.text, QM_LEFT );
	for( int i = 0; i < STU_SKY_COUNT; i++ )
		if( Btn( ID_A + i, x0 + U( 330.0f + i * 134 ), y0 + U( 90 ), U( 128 ), U( 52 ), skies[i], m_map.sky == i ) && m_map.sky != i )
		{
			m_map.sky = i;
			m_bDirty = true;
			ShowSky();
		}
	Text( x0 + U( 40 ), y0 + U( 166 ), U( 280 ), U( 52 ), "Sky", 21, s.text, QM_LEFT );
	char sky[64];
	snprintf( sky, sizeof( sky ), m_map.skyName.empty() ? "%s (%s)" : "%s", m_map.skyName.empty() ? L( "Automatic" ) : m_map.skyName.c_str(), Studio_SkyName( m_map ));
	PC_Box( x0 + U( 330 ), y0 + U( 166 ), U( 262 ), U( 52 ), s.bgDark, true );
	Text( x0 + U( 340 ), y0 + U( 166 ), U( 242 ), U( 52 ), sky, 19, s.text, QM_LEFT );
	if( Btn( ID_SKY, x0 + U( 598 ), y0 + U( 166 ), U( 128 ), U( 52 ), "Choose" ))
	{
		m_iModal = MODAL_SKY;
		m_iSkyPage = 0;
		const std::vector<std::string> &all = Studio_Skies( true );
		for( size_t i = 0; i < all.size(); i++ ) if( !stricmp( all[i].c_str(), m_map.skyName.c_str( ))) m_iSkyPage = ( (int)i + 1 ) / SKIES;
	}
	static const char *const units[2] = { "Small", "Large" };
	Text( x0 + U( 40 ), y0 + U( 242 ), U( 300 ), U( 52 ), "Block size", 21, s.text, QM_LEFT );
	for( int i = 0; i < 2; i++ )
	{
		const int u = i ? STU_LARGE : STU_SMALL;
		if( !Btn( ID_H + i, x0 + U( 330.0f + i * 134 ), y0 + U( 242 ), U( 128 ), U( 52 ), units[i], m_map.unit == u ) || m_map.unit == u ) continue;
		if( std::max( m_map.sx, m_map.sy ) > CStudioMap::MaxSize( u )) { Note( "The map is too big for large blocks", 5.0f ); continue; }
		m_map.unit = u;
		m_bDirty = m_bDevsDirty = true;
		for( size_t k = 0; k < m_chunks.size(); k++ ) m_chunks[k].dirty = true;
		if( !i ) Note( "Small blocks: doors and halls must be 3 blocks high", 6.0f );
	}
	static const char *const sizes[2] = { "Fixed", "Unlimited" };
	Text( x0 + U( 40 ), y0 + U( 318 ), U( 300 ), U( 52 ), "Map size", 21, s.text, QM_LEFT );
	for( int i = 0; i < 2; i++ )
		if( Btn( ID_SIZE + i, x0 + U( 330.0f + i * 134 ), y0 + U( 318 ), U( 128 ), U( 52 ), sizes[i], m_map.endless == ( i == 1 )) && m_map.endless != ( i == 1 ))
		{
			m_map.endless = i == 1;
			m_bDirty = true;
			if( i ) Note( "The map grows by itself when you come near its side", 5.0f );
		}
	char size[32];
	snprintf( size, sizeof( size ), "%d x %d", m_map.sx, m_map.sy );
	Text( x0 + U( 598 ), y0 + U( 318 ), U( 128 ), U( 52 ), size, 19, s.textDim, QM_CENTER );
	for( int i = 0; i < 2; i++ )
	{
		const int y = y0 + U( 394.0f + i * 76 );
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
	Text( x0 + U( 40 ), y0 + U( 546 ), U( 680 ), U( 36 ), "The real shadows are seen when you play the map.", 18, s.textDim, QM_LEFT );
	if( Btn( ID_CLOSE, x0 + U( 560 ), y0 + U( 600 ), U( 160 ), U( 50 ), "Close" )) m_iModal = MODAL_NONE;
}

// the sky of the running level changes at once
void CStudioBuild::ShowSky( void )
{
	char cmd[128];
	const std::string sky = Studio_SkyName( m_map );
	snprintf( cmd, sizeof( cmd ), "sv_skyname \"%s\";skyname \"%s\"\n", sky.c_str(), sky.c_str( ));
	EngFuncs::ClientCmd( false, cmd );
}

// all sky boxes in the files of the game, with their picture
void CStudioBuild::DrawSky( void )
{
	const pcScheme_t &s = g_pcScheme;
	const int x0 = ( (int)ScreenWidth - U( 1040 )) / 2, y0 = ( (int)ScreenHeight - U( 700 )) / 2;
	m_iModalDrawing = MODAL_SKY;
	Dialog( x0, y0, U( 1040 ), U( 700 ), "Choose the sky" );
	const std::vector<std::string> &all = Studio_Skies( false );
	const int count = (int)all.size() + 1, pages = ( count + SKIES - 1 ) / SKIES; // the first is "Automatic"
	m_iSkyPage = Clamp( m_iSkyPage, 0, pages - 1 );
	for( int i = 0; i < SKIES; i++ )
	{
		const int n = m_iSkyPage * SKIES + i;
		if( n >= count ) break;
		const int x = x0 + U( 30.0f + i % 4 * 248 ), y = y0 + U( 80.0f + i / 4 * 268 ), w = U( 236 ), h = U( 256 );
		const char *name = n ? all[n - 1].c_str() : "";
		const bool on = !stricmp( name, m_map.skyName.c_str( ));
		CStudioMap fit;
		fit.sky = m_map.sky;
		if( BlockCell( ID_CELL + i, x, y, w, h, 0, on ) && !on )
		{
			m_map.skyName = name;
			m_bDirty = true;
			ShowSky();
		}
		const HIMAGE pic = Studio_SkyPicture( n ? name : Studio_SkyName( fit ));
		if( pic )
		{
			EngFuncs::PIC_Set( pic, 255, 255, 255, 255 );
			EngFuncs::PIC_Draw( x + U( 10 ), y + U( 10 ), w - U( 20 ), U( 202 ));
		}
		Text( x, y + U( 216 ), w, U( 34 ), n ? name : "Automatic", 19, on ? s.selText : s.text, QM_CENTER );
	}
	char page[32];
	snprintf( page, sizeof( page ), "%d / %d", m_iSkyPage + 1, pages );
	if( pages > 1 )
	{
		if( Btn( ID_A, x0 + U( 30 ), y0 + U( 630 ), U( 80 ), U( 50 ), "<", false, 26 )) m_iSkyPage = ( m_iSkyPage + pages - 1 ) % pages;
		Text( x0 + U( 116 ), y0 + U( 630 ), U( 120 ), U( 50 ), page, 21, s.text, QM_CENTER );
		if( Btn( ID_B, x0 + U( 242 ), y0 + U( 630 ), U( 80 ), U( 50 ), ">", false, 26 )) m_iSkyPage = ( m_iSkyPage + 1 ) % pages;
	}
	if( Btn( ID_CLOSE, x0 + U( 850 ), y0 + U( 630 ), U( 160 ), U( 50 ), "OK" )) m_iModal = MODAL_SETTINGS;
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
		m_iModal = MODAL_NONE;
		SaveMap( AFTER_LEAVE );
		return;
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
	if( m_iShot )
	{
		TakePicture();
		memset( m_fingers, 0, sizeof( m_fingers ));
		return;
	}
	const int modal = m_iModal;
	DrawHud();
	if( m_bActive && modal == m_iModal ) // a dialog opened now gets its first finger in the next frame
	{
		if( modal == MODAL_BLOCKS ) DrawBlocks();
		else if( modal == MODAL_MODELS ) DrawModels();
		else if( modal == MODAL_SETTINGS ) DrawSettings();
		else if( modal == MODAL_LEAVE ) DrawLeave();
		else if( modal == MODAL_SKY ) DrawSky();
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
