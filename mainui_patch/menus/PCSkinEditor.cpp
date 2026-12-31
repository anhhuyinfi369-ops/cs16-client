/*
PCSkinEditor.cpp -- [cs16-gunskin] window "Skin design": pattern, colours, stickers, strokes, layers

Opened from Inventory -> Guns. The gun is drawn by the menu itself without the hands, no model
is loaded into the game. On a touch screen the menu gets only one finger, so there are buttons to
come closer; dragging next to the gun turns it.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include <algorithm>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "PCSkin.h"

// layout, 1000 x 450
#define ED_TOP    30
#define ED_H      418
#define ED_KIND_W 128
#define ED_X      130
#define ED_W      869
#define ED_STAGE  268       // height of the picture
#define ED_PANEL  ( ED_TOP + ED_STAGE )
#define ED_LX     ( ED_X + 8 )
#define ED_SX     664       // sliders
#define ED_SW     322

enum { TAB_PATTERN = 0, TAB_COLOR, TAB_STICKER, TAB_PAINT, TAB_LAYERS, TAB_COUNT };
enum { PANEL_NORMAL = 0, PANEL_TEXT, PANEL_FILES, PANEL_SAVE };
enum { TOOL_BRUSH = 0, TOOL_SPRAY, TOOL_ERASE, TOOL_FILL, TOOL_TAKE, TOOL_COUNT };
enum { DRAG_NONE = 0, DRAG_VIEW, DRAG_PAINT, DRAG_MOVE, DRAG_TURN, DRAG_SIZE };

#define ID_STAGE 700
#define ID_STRIP 701
#define MSG_LEAVE 1
#define MAX_FILES 60

static const char *s_tabs[TAB_COUNT] = { "Ready patterns", "Colors", "Stickers", "Draw", "Layers" };
static const char *s_tools[TOOL_COUNT] = { "Brush", "Spray", "Eraser", "Pour color", "Take a color from the gun" };
static const unsigned int s_colors[] =
{
	SK_RGB( 255, 255, 255 ), SK_RGB( 20, 20, 22 ), SK_RGB( 230, 45, 40 ), SK_RGB( 255, 140, 20 ), SK_RGB( 255, 225, 60 ), SK_RGB( 120, 255, 75 ),
	SK_RGB( 60, 230, 255 ), SK_RGB( 50, 85, 235 ), SK_RGB( 255, 70, 165 ), SK_RGB( 150, 60, 220 ), SK_RGB( 125, 80, 45 ), SK_RGB( 130, 134, 140 )
};
#define COLORS (int)( sizeof( s_colors ) / sizeof( s_colors[0] ))

static unsigned int MenuColor( unsigned int c ) { return PackRGBA( c & 255, c >> 8 & 255, c >> 16 & 255, 255 ); }

class CMenuPCSkin : public CPCWindow
{
public:
	CMenuPCSkin() : CPCWindow( "CMenuPCSkin", "Skin design", 1000, 450 ), m_stage( "#skin_view.tga" )
	{
		m_fScaleRefH = 316; // as large as the screen allows
		m_done = NULL;
		Reset();
	}
	void InitWindow( void ) override { m_iNumFields = 1; }
	void Open( const char *key, const char *gunName, const char *model, const char *id, void ( *done )( const char *id ));
	void DrawContents( void ) override;
	void OnClose( void ) override;
	void OnMessage( int id, int button ) override;

private:
	void Reset( void );
	void Leave( const char *id );
	void Kinds( void );
	void Stage( void );
	void Handles( void );
	void StageInput( void );
	void PaintTo( int sx, int sy );
	void PanelPattern( void );
	void PanelColor( void );
	void PanelSticker( void );
	void PanelText( void );
	void PanelFiles( void );
	void PanelPaint( void );
	void PanelLayers( void );
	void PanelSave( void );
	bool Swatches( float x, float y, unsigned int &color );
	int Strip( int count, float y, float cardW, float cardH, int sel, float &scroll );
	void DrawCard( int i, int x, int y, int w, int h, bool sel );
	void Fill( int x, int y, int w, int h, unsigned int color ) const; // inside the strip only
	bool Range( int id, int row, const char *label, float &value, float mn, float mx, float step, const char *fmt, float show = 1, bool left = false );
	void Mark( bool pattern );          // the design is about to be changed: keep it for Undo
	void AddSticker( const char *src );
	skLayer_t *Sel( void );
	HIMAGE PicOf( int pic );
	void FreeCards( void );
	void ReadFiles( void );

	CSkinStage m_stage;
	skinInfo_t m_info;
	char m_szTitleBuf[96];
	void ( *m_done )( const char *id );
	int m_iLoad;            // frames until the gun is read, -1 = done
	int m_iSave;            // the same for writing
	int m_tab, m_panel, m_tool;
	bool m_bMoveView;       // drag moves the view, not turns it
	bool m_bChanged;

	HIMAGE m_card[SKP_COUNT];
	bool m_bCard[SKP_COUNT]; // tried
	int m_iCard;            // the next picture to make, -1 = none is missing on the screen
	int m_theme;            // shown patterns
	bool m_bShowSel;        // move the strip to the chosen pattern
	std::vector<HIMAGE> m_picTex;
	HIMAGE m_handle[3];
	std::vector<std::string> m_files;
	std::vector<int> m_filePic; // -2 = not read, -1 = cannot be read

	float m_patScroll, m_layScroll, m_fileScroll, m_stripFrom;
	bool m_bStripMoved;
	int m_clip0, m_clip1;

	int m_layer;            // chosen one, -1 = none
	int m_drag;
	int m_lastX, m_lastY, m_lastTexel;
	float m_grabX, m_grabZ, m_grabA, m_grabB;

	unsigned int m_color, m_textColor;
	float m_size, m_alpha, m_soft;

	skDesign_t m_before;    // when the finger went down
	bool m_bMarked;
};

void CMenuPCSkin::Reset( void )
{
	m_iLoad = m_iSave = -1;
	m_tab = m_panel = m_tool = 0;
	m_bMoveView = m_bChanged = m_bStripMoved = m_bMarked = false;
	memset( m_card, 0, sizeof( m_card ));
	memset( m_bCard, 0, sizeof( m_bCard ));
	memset( m_handle, 0, sizeof( m_handle ));
	memset( &m_info, 0, sizeof( m_info ));
	m_iCard = -1;
	m_theme = 0;
	m_bShowSel = true;
	m_picTex.clear();
	m_files.clear();
	m_filePic.clear();
	m_patScroll = m_layScroll = m_fileScroll = m_stripFrom = 0;
	m_clip0 = 0;
	m_clip1 = 99999;
	m_layer = -1;
	m_drag = DRAG_NONE;
	m_lastX = m_lastY = 0;
	m_lastTexel = -1;
	m_grabX = m_grabZ = m_grabA = m_grabB = 0;
	m_color = s_colors[4];
	m_textColor = s_colors[0];
	m_size = 6;
	m_alpha = .95f;
	m_soft = .1f;
}

void CMenuPCSkin::Open( const char *key, const char *gunName, const char *model, const char *id, void ( *done )( const char *id ))
{
	Reset();
	m_done = done;
	if( !id || !Skin_Info( id, m_info ))
	{
		memset( &m_info, 0, sizeof( m_info ));
		Q_strncpy( m_info.model, model, sizeof( m_info.model ));
	}
	Q_strncpy( m_info.gun, key, sizeof( m_info.gun ));
	snprintf( m_szTitleBuf, sizeof( m_szTitleBuf ), "%s: %s", L( "Skin design" ), gunName );
	m_szTitle = m_szTitleBuf;
	m_iLoad = 2;
	Show();
}

void CMenuPCSkin::FreeCards( void )
{
	char name[32];
	for( int i = 0; i < SKP_COUNT; i++ )
	{
		snprintf( name, sizeof( name ), "#skin_card%d.tga", i );
		if( m_card[i] ) EngFuncs::PIC_Free( name );
		m_card[i] = 0;
	}
	for( size_t i = 0; i < m_picTex.size(); i++ )
	{
		snprintf( name, sizeof( name ), "#skin_pic%d.tga", (int)i );
		if( m_picTex[i] ) EngFuncs::PIC_Free( name );
	}
	m_picTex.clear();
	for( int i = 0; i < 3; i++ )
	{
		snprintf( name, sizeof( name ), "#skin_ui%d.tga", i );
		if( m_handle[i] ) EngFuncs::PIC_Free( name );
		m_handle[i] = 0;
	}
}

void CMenuPCSkin::Leave( const char *id )
{
	char keep[32] = "";
	if( id ) Q_strncpy( keep, id, sizeof( keep ));
	FreeCards();
	m_stage.Close();
	Hide();
	if( m_done ) m_done( id ? keep : NULL );
}

void CMenuPCSkin::OnClose( void )
{
	if( m_iSave >= 0 ) return;
	if( m_bChanged ) Message( MSG_LEAVE, "Skin design", "Close without saving the skin?", "Close", "Go on" );
	else Leave( NULL );
}

void CMenuPCSkin::OnMessage( int id, int button )
{
	if( id == MSG_LEAVE && button == 0 ) Leave( NULL );
}

// ---------------------------------------------------------------------------
// the design
// ---------------------------------------------------------------------------
void CMenuPCSkin::Mark( bool pattern )
{
	if( !m_bMarked ) m_stage.gun.PushUndo( &m_before );
	m_bMarked = m_bChanged = true;
	if( pattern ) m_stage.gun.Changed();
	m_stage.Dirty();
}

skLayer_t *CMenuPCSkin::Sel( void )
{
	std::vector<skLayer_t> &l = m_stage.gun.design.layers;
	return m_layer >= 0 && m_layer < (int)l.size() ? &l[m_layer] : NULL;
}

void CMenuPCSkin::AddSticker( const char *src )
{
	skLayer_t l;
	l.src = src;
	l.pic = Skin_StickerPic( m_stage.gun, src );
	if( l.pic < 0 || m_stage.gun.design.layers.size() >= 64 ) return;
	if( !strncmp( src, "text:", 5 )) l.size = .18f;
	// where the picture looks now, a new one is not exactly over the last one
	float gx, gz;
	skView_t &v = m_stage.view;
	if( v.hand ) v.Reset();
	v.yaw = v.pitch = 0; // stickers are laid on from the side
	const int cx = X( ED_X ) + U( ED_W ) / 2, cy = Y( ED_TOP ) + U( ED_STAGE ) / 2;
	m_stage.Dirty();
	if( m_stage.Place( cx, cy, gx, gz ))
	{
		const skPic_t &p = m_stage.gun.pics[l.pic];
		const float most = (float)std::max( p.w, p.h );
		m_stage.gun.GoodPlace( gx, gz, l.size * p.w / most, l.size * p.h / most, l.x, l.z );
	}
	const float shift = .03f * ( m_stage.gun.design.layers.size() % 4 );
	l.x += shift;
	Mark( false );
	m_stage.gun.design.layers.push_back( l );
	m_layer = (int)m_stage.gun.design.layers.size() - 1;
}

HIMAGE CMenuPCSkin::PicOf( int pic )
{
	const std::vector<skPic_t> &p = m_stage.gun.pics;
	if( pic < 0 || pic >= (int)p.size( )) return 0;
	if( m_picTex.size() < p.size( )) m_picTex.resize( p.size(), 0 );
	if( !m_picTex[pic] )
	{
		char name[32];
		skPic_t small = p[pic];
		Sk_Shrink( small, 128 );
		snprintf( name, sizeof( name ), "#skin_pic%d.tga", pic );
		m_picTex[pic] = Skin_Upload( name, &small.rgba[0], small.w, small.h );
	}
	return m_picTex[pic];
}

static void DrawPicIn( HIMAGE pic, int x, int y, int w, int h )
{
	const int iw = pic ? EngFuncs::PIC_Width( pic ) : 0, ih = pic ? EngFuncs::PIC_Height( pic ) : 0;
	if( iw <= 0 || ih <= 0 ) return;
	const float z = std::min( (float)w / iw, (float)h / ih );
	const int pw = (int)( iw * z ), ph = (int)( ih * z );
	EngFuncs::PIC_Set( pic, 255, 255, 255, 255 );
	EngFuncs::PIC_DrawTrans( x + ( w - pw ) / 2, y + ( h - ph ) / 2, pw, ph );
}

// ---------------------------------------------------------------------------
// frame
// ---------------------------------------------------------------------------
void CMenuPCSkin::DrawContents( void )
{
	const pcScheme_t &s = g_pcScheme;
	CSkinGun &gun = m_stage.gun;

	if( m_iLoad >= 0 )
	{
		if( m_iLoad-- == 0 )
		{
			Skin_LoadGun( gun, m_info.gun, m_info.model, m_info.id[0] ? m_info.id : NULL );
			// the usual gun may have been replaced since its picture was made
			if( gun.Loaded() && !m_info.id[0] ) Skin_ModelPics( m_info.gun, m_info.model, true );
			m_before = gun.design;
			for( size_t i = 0; i < gun.design.layers.size(); i++ )
				if( gun.design.layers[i].type == SKL_STICKER ) m_layer = (int)i;
		}
		else
		{
			Skin_Background( X( ED_X ), Y( ED_TOP ), U( ED_W ), U( ED_H ));
			PC_Text( Font(), X( ED_X ), Y( ED_TOP ), U( ED_W ), U( ED_H ), L( "Reading the gun..." ), s.textBright, QM_CENTER );
			return;
		}
	}
	if( in.pressed )
	{
		m_before = gun.design;
		m_bMarked = false;
		if( m_iActive > 0 ) m_iActive = 0; // a button that was left with the finger down
	}

	if( !gun.Loaded( ))
	{
		Skin_Background( X( ED_X ), Y( ED_TOP ), U( ED_W ), U( ED_H ));
		PC_Text( Font(), X( ED_X ), Y( ED_TOP ), U( ED_W ), U( ED_H ), L( gun.szError ), s.textBright, QM_CENTER );
		if( Button( 902, 8, 398, 114, 38, "Cancel" )) Leave( NULL );
		return;
	}

	// pictures of the patterns that are on the screen, one in each frame
	if( m_iLoad < 0 && m_iCard >= 0 )
	{
		const skDesign_t keep = gun.design;
		std::vector<skByte> px;
		char name[32];
		gun.design.Reset();
		gun.design.pattern = m_iCard;
		gun.Changed();
		gun.Picture( skView_t(), 266, 104, 2, false, px );
		snprintf( name, sizeof( name ), "#skin_card%d.tga", m_iCard );
		m_bCard[m_iCard] = true;
		m_card[m_iCard] = Skin_Upload( name, &px[0], 266, 104 );
		gun.design = keep;
		gun.Changed();
	}
	m_iCard = -1;

	Stage();
	UI_FillRect( X( ED_X ), Y( ED_PANEL ), U( ED_W ), U( ED_H - ED_STAGE ), PackRGBA( 34, 38, 38, 255 ));
	if( m_panel == PANEL_SAVE ) PanelSave();
	else if( m_panel == PANEL_TEXT ) PanelText();
	else if( m_panel == PANEL_FILES ) PanelFiles();
	else switch( m_tab )
	{
	case TAB_PATTERN: PanelPattern(); break;
	case TAB_COLOR: PanelColor(); break;
	case TAB_STICKER: PanelSticker(); break;
	case TAB_PAINT: PanelPaint(); break;
	default: PanelLayers(); break;
	}
	Kinds();
}

void CMenuPCSkin::Kinds( void )
{
	const pcScheme_t &s = g_pcScheme;
	UI_FillRect( X( 1 ), Y( ED_TOP ), U( ED_KIND_W ), U( ED_H ), PackRGBA( 30, 34, 28, 255 ));
	for( int i = 0; i < TAB_COUNT; i++ )
	{
		const int x = X( 8 ), y = Y( ED_TOP + 7 + i * 47 ), w = U( 114 ), h = U( 41 );
		if( !Modal() && ClickedIn( x, y, w, h ))
		{
			in.released = false;
			if( i == TAB_STICKER && m_tab != i && !m_stage.view.hand && ( m_stage.view.yaw || m_stage.view.pitch ))
			{
				m_stage.view.yaw = m_stage.view.pitch = 0;
				m_stage.Dirty();
			}
			m_tab = i;
			m_panel = PANEL_NORMAL;
			EngFuncs::PlayLocalSound( uiStatic.sounds[SND_LAUNCH] );
		}
		const bool on = m_tab == i && m_panel != PANEL_SAVE;
		UI_FillRect( x, y, w, h, on ? s.selBg : PackRGBA( 52, 59, 46, 255 ));
		PC_Text( Font(), x, y, w, h, L( s_tabs[i] ), on ? s.textBright : s.text, QM_CENTER );
	}
	if( Button( 902, 8, 352, 114, 40, "Cancel" )) OnClose();
	if( Skin_MainButton( this, 901, 8, 398, 114, 42, "Save skin" ))
	{
		m_panel = PANEL_SAVE;
		char name[48];
		if( m_info.name[0] ) Q_strncpy( name, m_info.name, sizeof( name ));
		else Q_strncpy( name, L( g_skPatternNames[m_stage.gun.design.pattern] ), sizeof( name ));
		fields[0].iMaxLength = 40;
		fields[0].SetBuffer( name );
	}
}

// ---------------------------------------------------------------------------
// picture of the gun
// ---------------------------------------------------------------------------
void CMenuPCSkin::Stage( void )
{
	CSkinGun &gun = m_stage.gun;
	const int x = X( ED_X ), y = Y( ED_TOP ), w = U( ED_W ), h = Y( ED_PANEL ) - y;
	Skin_Background( x, y, w, h );
	EngFuncs::PIC_EnableScissor( x, y, w, h );
	m_stage.Draw( x, y, w, h );
	EngFuncs::PIC_DisableScissor();

	const bool sticker = m_tab == TAB_STICKER && !m_stage.view.hand && m_panel != PANEL_SAVE;
	if( sticker ) Handles();

	if( Button( 710, ED_X + 8, ED_TOP + 7, 80, 32, "Undo", false, gun.CanUndo( ))) { gun.Undo(); m_bChanged = true; m_stage.Dirty(); }
	if( Button( 711, ED_X + 94, ED_TOP + 7, 80, 32, "Redo", false, gun.CanRedo( ))) { gun.Redo(); m_bChanged = true; m_stage.Dirty(); }
	if( m_layer >= (int)gun.design.layers.size( )) m_layer = -1;

	const bool hand = m_stage.view.hand;
	if( Button( 712, ED_X + ED_W - 138, ED_TOP + 7, 130, 32, hand ? "See from the side" : "See in the hand" ))
	{
		m_stage.view.Reset();
		m_stage.view.hand = !hand;
		m_stage.Dirty();
	}
	const float by = ED_PANEL - 39, bx = ED_X + ED_W;
	if( !hand )
	{
		if( Button( 713, bx - 90, by, 82, 32, "Whole gun" )) { m_stage.view.Reset(); m_stage.Dirty(); }
		if( Button( 714, bx - 134, by, 38, 32, "+" )) m_stage.Zoom( 1.4f );
		if( Button( 715, bx - 178, by, 38, 32, "-" )) m_stage.Zoom( 1 / 1.4f );
		if( Button( 716, bx - 266, by, 82, 32, m_bMoveView ? "Drag: move" : "Drag: turn" )) m_bMoveView = !m_bMoveView;
	}
	StageInput();
}

#define HANDLE 13 // half of its size

void CMenuPCSkin::Handles( void )
{
	const skLayer_t *l = Sel();
	if( !l || l->type != SKL_STICKER || !l->show || l->pic < 0 ) return;
	static const float at[4][2] = {{ -.5f, -.5f }, { .5f, -.5f }, { .5f, .5f }, { -.5f, .5f }}; // u right, v down
	float q[4][2], p[3];
	for( int i = 0; i < 4; i++ )
	{
		m_stage.gun.StickerPoint( *l, at[i][0], at[i][1], p );
		if( !m_stage.ToScreen( p, q[i][0], q[i][1] )) return;
	}
	const int x0 = X( ED_X ), y0 = Y( ED_TOP ), x1 = x0 + U( ED_W ), y1 = Y( ED_PANEL ), t = std::max( 1, U( 1.2f ));
	for( int i = 0; i < 4; i++ )
	{
		const float *a = q[i], *b = q[( i + 1 ) % 4];
		const int n = std::max( 1, std::min( 400, (int)( std::max( fabs( b[0] - a[0] ), fabs( b[1] - a[1] )) / ( t * 2 ))));
		for( int k = 0; k < n; k++ )
		{
			const int x = (int)( a[0] + ( b[0] - a[0] ) * k / n ), y = (int)( a[1] + ( b[1] - a[1] ) * k / n );
			if( x >= x0 && y >= y0 && x + t < x1 && y + t < y1 ) UI_FillRect( x, y, t, t, g_pcScheme.selBg );
		}
	}
	static const char *names[3] = { "ui_x", "ui_turn", "ui_size" };
	const int r = U( HANDLE );
	EngFuncs::PIC_EnableScissor( x0, y0, x1 - x0, y1 - y0 );
	for( int i = 0; i < 3; i++ )
	{
		if( !m_handle[i] )
		{
			skPic_t pic;
			char name[32];
			Sk_Sticker( names[i], pic );
			Sk_Shrink( pic, 64 );
			snprintf( name, sizeof( name ), "#skin_ui%d.tga", i );
			m_handle[i] = Skin_Upload( name, &pic.rgba[0], pic.w, pic.h );
		}
		DrawPicIn( m_handle[i], (int)q[i][0] - r, (int)q[i][1] - r, r * 2, r * 2 );
	}
	EngFuncs::PIC_DisableScissor();
}

void CMenuPCSkin::PaintTo( int sx, int sy )
{
	const int dx = sx - m_lastX, dy = sy - m_lastY, step = std::max( 2, U( 3 ));
	const int n = std::min( 60, std::max( abs( dx ), abs( dy )) / step + 1 );
	static const int kinds[] = { CSkinGun::BRUSH, CSkinGun::SPRAY, CSkinGun::ERASE };
	for( int i = 1; i <= n; i++ )
	{
		const int t = m_stage.Pick( m_lastX + dx * i / n, m_lastY + dy * i / n );
		if( t >= 0 ) m_stage.gun.Stroke( m_tool == TOOL_SPRAY ? -1 : m_lastTexel, t, m_size * .0022f, kinds[m_tool], m_color, m_alpha, m_soft );
		m_lastTexel = t;
	}
	m_lastX = sx;
	m_lastY = sy;
	m_bChanged = true;
	m_stage.Dirty();
}

void CMenuPCSkin::StageInput( void )
{
	const int x = X( ED_X ), y = Y( ED_TOP ), w = U( ED_W ), h = Y( ED_PANEL ) - y;
	const int mx = uiStatic.cursorX, my = uiStatic.cursorY;
	CSkinGun &gun = m_stage.gun;

	if( !Modal() && m_iActive == 0 && PressedIn( x, y, w, h ) && m_iSave < 0 )
	{
		m_iActive = ID_STAGE;
		m_drag = DRAG_VIEW;
		m_lastX = in.px;
		m_lastY = in.py;
		const int texel = m_stage.Pick( in.px, in.py );
		const bool work = !m_stage.view.hand && m_panel != PANEL_SAVE;

		if( work && m_tab == TAB_PAINT && texel >= 0 )
		{
			if( m_tool == TOOL_TAKE )
			{
				skByte c[3];
				gun.Color( texel, c );
				m_color = SK_RGB( c[0], c[1], c[2] );
				m_tool = TOOL_BRUSH;
				m_drag = DRAG_NONE;
			}
			else
			{
				gun.StrokeBegin();
				m_bMarked = m_bChanged = true;
				m_lastTexel = -1;
				m_drag = DRAG_PAINT;
				if( m_tool == TOOL_FILL )
				{
					gun.Fill( texel, m_color, m_alpha );
					m_stage.Dirty();
					m_drag = DRAG_NONE;
				}
				else PaintTo( in.px, in.py );
			}
		}
		else if( work && m_tab == TAB_STICKER )
		{
			skLayer_t *l = Sel();
			const float r = U( HANDLE + 5 );
			for( int i = 0; l && l->type == SKL_STICKER && l->show && l->pic >= 0 && i < 3; i++ )
			{
				static const float at[3][2] = {{ -.5f, -.5f }, { .5f, -.5f }, { .5f, .5f }};
				float p[3], hx, hy, cx, cy;
				gun.StickerPoint( *l, at[i][0], at[i][1], p );
				if( !m_stage.ToScreen( p, hx, hy ) || fabs( hx - in.px ) > r || fabs( hy - in.py ) > r ) continue;
				gun.StickerPoint( *l, 0, 0, p );
				if( !m_stage.ToScreen( p, cx, cy )) continue;
				if( i == 0 )
				{
					Mark( false );
					gun.design.layers.erase( gun.design.layers.begin() + m_layer );
					m_layer = -1;
					m_drag = DRAG_NONE;
					break;
				}
				if( !m_stage.Place( in.px, in.py, m_grabX, m_grabZ )) continue;
				m_drag = i == 1 ? DRAG_TURN : DRAG_SIZE;
				m_grabA = i == 1 ? l->rot - atan2( m_grabZ - l->z, m_grabX - l->x ) * 57.29578f
					: l->size / std::max( .002f, (float)hypot( m_grabX - l->x, m_grabZ - l->z ));
				break;
			}
			if( m_drag == DRAG_VIEW && m_stage.Place( in.px, in.py, m_grabX, m_grabZ ))
				for( int i = (int)gun.design.layers.size() - 1; i >= 0; i-- )
				{
					const skLayer_t &s = gun.design.layers[i];
					if( s.type != SKL_STICKER || !s.show || s.pic < 0 ) continue;
					const float a = s.rot / 57.29578f, dx = m_grabX - s.x, dz = m_grabZ - s.z;
					const skPic_t &pic = gun.pics[s.pic];
					const float most = (float)std::max( pic.w, pic.h );
					if( fabs( dx * cos( a ) + dz * sin( a )) > s.size * pic.w / most * .55f || fabs( dz * cos( a ) - dx * sin( a )) > s.size * pic.h / most * .55f ) continue;
					m_layer = i;
					m_grabA = dx;
					m_grabB = dz;
					m_drag = DRAG_MOVE;
					break;
				}
		}
	}
	if( m_iActive != ID_STAGE ) return;

	if( mx != m_lastX || my != m_lastY )
	{
		skLayer_t *l = Sel();
		float gx, gz;
		switch( m_drag )
		{
		case DRAG_VIEW:
			if( m_bMoveView ) m_stage.Pan( mx - m_lastX, my - m_lastY );
			else m_stage.Turn( mx - m_lastX, my - m_lastY );
			break;
		case DRAG_PAINT:
			PaintTo( mx, my );
			break;
		case DRAG_MOVE:
		case DRAG_TURN:
		case DRAG_SIZE:
			if( !l || !m_stage.Place( mx, my, gx, gz )) break;
			Mark( false );
			if( m_drag == DRAG_MOVE )
			{
				l->x = std::max( -.55f, std::min( .55f, gx - m_grabA ));
				l->z = std::max( -.5f, std::min( .5f, gz - m_grabB ));
			}
			else if( m_drag == DRAG_TURN )
			{
				l->rot = atan2( gz - l->z, gx - l->x ) * 57.29578f + m_grabA;
				while( l->rot > 180 ) l->rot -= 360;
				while( l->rot < -180 ) l->rot += 360;
				if( fabs( l->rot ) < 3 ) l->rot = 0;
			}
			else l->size = std::max( .02f, std::min( 1.0f, (float)hypot( gx - l->x, gz - l->z ) * m_grabA ));
			break;
		}
		m_lastX = mx;
		m_lastY = my;
	}
	else if( m_drag == DRAG_PAINT && m_tool == TOOL_SPRAY && in.down ) PaintTo( mx, my ); // goes on while held

	if( !in.down )
	{
		m_iActive = 0;
		m_drag = DRAG_NONE;
		in.released = false;
	}
	else if( m_drag == DRAG_PAINT || ( m_drag == DRAG_NONE && m_tab == TAB_PAINT ))
	{
		const int r = U( 5 );
		if( mx > x + r && my > y + r && mx < x + w - r && my < y + h - r ) UI_DrawRectangleExt( mx - r, my - r, r * 2, r * 2, PackRGBA( 255, 255, 255, 255 ), 1 );
	}
}

// ---------------------------------------------------------------------------
// panels
// ---------------------------------------------------------------------------
void CMenuPCSkin::Fill( int x, int y, int w, int h, unsigned int color ) const
{
	const int a = std::max( x, m_clip0 ), b = std::min( x + w, m_clip1 );
	if( b > a ) UI_FillRect( a, y, b - a, h, color );
}

// cards in a row that is moved with the finger; the card that was tapped or -1
int CMenuPCSkin::Strip( int count, float fy, float cardW, float cardH, int sel, float &scroll )
{
	const pcScheme_t &s = g_pcScheme;
	const int x = X( ED_LX ), y = Y( fy ), w = U( ED_W - 16 ), h = U( cardH ), cw = U( cardW ), gap = U( 7 );
	const float most = std::max( 0, count * ( cw + gap ) - gap - w ) / k; // kept in design units
	int hit = -1;
	if( !Modal() && PressedIn( x, y, w, h ) && m_iActive == 0 )
	{
		m_iActive = ID_STRIP;
		m_stripFrom = scroll;
		m_bStripMoved = false;
	}
	if( m_iActive == ID_STRIP )
	{
		const int dx = uiStatic.cursorX - in.px;
		if( abs( dx ) > U( 6 )) m_bStripMoved = true;
		if( m_bStripMoved ) scroll = m_stripFrom - dx / k;
		if( !in.down )
		{
			if( !m_bStripMoved )
			{
				const int at = in.rx - x + (int)( scroll * k );
				if( at >= 0 && at % ( cw + gap ) < cw && at / ( cw + gap ) < count ) hit = at / ( cw + gap );
			}
			m_iActive = 0;
			in.released = false;
			if( hit >= 0 ) EngFuncs::PlayLocalSound( uiStatic.sounds[SND_MOVE] );
		}
	}
	scroll = std::max( 0.0f, std::min( most, scroll ));

	m_clip0 = x;
	m_clip1 = x + w;
	EngFuncs::PIC_EnableScissor( x, y, w, h );
	for( int i = 0; i < count; i++ )
	{
		const int cx = x + i * ( cw + gap ) - (int)( scroll * k );
		if( cx + cw <= x || cx >= x + w ) continue;
		DrawCard( i, cx, y, cw, h, i == sel );
		if( i != sel ) continue;
		const int t = std::max( 2, U( 2 ));
		Fill( cx, y, cw, t, s.accent );
		Fill( cx, y + h - t, cw, t, s.accent );
		Fill( cx, y, t, h, s.accent );
		Fill( cx + cw - t, y, t, h, s.accent );
	}
	EngFuncs::PIC_DisableScissor();
	m_clip0 = 0;
	m_clip1 = 99999;
	if( most > 0 )
	{
		const int by = y + h + U( 6 ), bw = (int)( w * ( w / ( w + most * k )));
		UI_FillRect( x, by, w, U( 3 ), PackRGBA( 52, 59, 46, 255 ));
		UI_FillRect( x + (int)(( w - bw ) * ( scroll / most )), by, bw, U( 3 ), s.borderLight );
	}
	return hit;
}

void CMenuPCSkin::DrawCard( int i, int x, int y, int w, int h, bool sel )
{
	const pcScheme_t &s = g_pcScheme;
	const int nh = U( 24 );
	const char *name = "";
	char txt[64];
	if( m_panel == PANEL_FILES )
	{
		Fill( x, y, w, h, PackRGBA( 52, 59, 46, 255 ));
		if( m_filePic[i] == -2 && !m_bMarked ) // one in each frame, m_bMarked is free here
		{
			m_filePic[i] = Skin_StickerPic( m_stage.gun, ( "file:" + m_files[i] ).c_str( ));
			m_bMarked = true;
		}
		DrawPicIn( m_filePic[i] >= 0 ? PicOf( m_filePic[i] ) : 0, x + U( 4 ), y + U( 4 ), w - U( 8 ), h - nh - U( 6 ));
		name = m_files[i].c_str();
	}
	else if( m_tab == TAB_PATTERN )
	{
		if( x >= m_clip0 && x + w <= m_clip1 ) Skin_Background( x, y, w, h - nh );
		else Fill( x, y, w, h - nh, PackRGBA( 76, 81, 93, 255 ));
		const int p = g_skThemes[m_theme][i];
		if( !m_bCard[p] && m_iCard < 0 ) m_iCard = p;
		DrawPicIn( m_card[p], x + U( 2 ), y, w - U( 4 ), h - nh );
		name = L( g_skPatternNames[p] );
	}
	else // layers
	{
		const skDesign_t &d = m_stage.gun.design;
		Fill( x, y, w, h, PackRGBA( 52, 59, 46, 255 ));
		if( !i )
		{
			if( !m_bCard[d.pattern] ) m_iCard = d.pattern;
			DrawPicIn( m_card[d.pattern], x + U( 4 ), y + U( 2 ), w - U( 8 ), h - nh - U( 4 ));
			name = L( g_skPatternNames[d.pattern] );
		}
		else
		{
			const skLayer_t &l = d.layers[i - 1];
			if( l.type == SKL_PAINT )
			{
				name = L( "Strokes" );
				PC_Text( Font(), x, y, w, h - nh, L( "Draw" ), s.textDim, QM_CENTER );
			}
			else
			{
				DrawPicIn( PicOf( l.pic ), x + U( 4 ), y + U( 4 ), w - U( 8 ), h - nh - U( 6 ));
				if( !l.src.compare( 0, 5, "text:" ) && l.src.size() > 12 ) name = l.src.c_str() + 12;
				else name = L( "Sticker" );
			}
			if( !l.show )
			{
				snprintf( txt, sizeof( txt ), "%s (%s)", name, L( "hidden" ));
				name = txt;
			}
		}
	}
	Fill( x, y + h - nh, w, nh, sel ? s.selBg : PackRGBA( 40, 46, 38, 255 ));
	PC_Text( Font(), x + U( 2 ), y + h - nh, w - U( 4 ), nh, name, sel ? s.textBright : s.text, QM_CENTER );
}

// slider of the design with its number; true = changed
bool CMenuPCSkin::Range( int id, int row, const char *label, float &value, float mn, float mx, float step, const char *fmt, float show, bool left )
{
	char txt[32];
	float v = value;
	snprintf( txt, sizeof( txt ), fmt, v * show );
	if( !Slider( id, left ? ED_LX + 6 : ED_SX, ED_PANEL + 26 + row * 47, left ? 480 : ED_SW, L( label ), v, mn, mx, step, txt )) return false;
	value = v;
	return true;
}

bool CMenuPCSkin::Swatches( float fx, float fy, unsigned int &color )
{
	bool hit = false, known = false;
	for( int i = 0; i < COLORS; i++ ) known |= s_colors[i] == color;
	for( int i = 0; i < COLORS + ( known ? 0 : 1 ); i++ )
	{
		const unsigned int c = i < COLORS ? s_colors[i] : color;
		const int x = X( fx + i * 38 ), y = Y( fy ), w = U( 34 );
		if( c == color ) UI_FillRect( x - U( 2 ), y - U( 2 ), w + U( 4 ), w + U( 4 ), PackRGBA( 255, 255, 255, 255 ));
		if( c == color ) UI_FillRect( x - 1, y - 1, w + 2, w + 2, PackRGBA( 20, 22, 20, 255 ));
		UI_FillRect( x, y, w, w, MenuColor( c ));
		if( Modal() || !ClickedIn( x, y, w, w )) continue;
		in.released = false;
		color = c;
		hit = true;
		EngFuncs::PlayLocalSound( uiStatic.sounds[SND_MOVE] );
	}
	return hit;
}

void CMenuPCSkin::PanelPattern( void )
{
	skDesign_t &d = m_stage.gun.design;
	const float tw = ( ED_W - 16 + 5 ) / (float)SK_THEMES;
	for( int i = 0; i < SK_THEMES; i++ )
	{
		const float tx = ED_LX + i * tw;
		if( i == m_theme )
		{
			UI_FillRect( X( tx ), Y( ED_PANEL + 6 ), U( tw - 5 ), U( 32 ), g_pcScheme.selBg );
			PC_Text( Font(), X( tx ), Y( ED_PANEL + 6 ), U( tw - 5 ), U( 32 ), L( g_skThemeNames[i] ), g_pcScheme.textBright, QM_CENTER );
			continue;
		}
		if( !Button( 730 + i, tx, ED_PANEL + 6, tw - 5, 32, g_skThemeNames[i] )) continue;
		m_theme = i;
		m_patScroll = 0;
		m_bShowSel = true;
	}
	const unsigned char *list = g_skThemes[m_theme];
	int count = 0, sel = -1;
	for( ; list[count] != SKP_COUNT; count++ ) if( list[count] == d.pattern ) sel = count;
	if( m_bShowSel && sel >= 0 ) m_patScroll = sel * 140 - 350; // Strip keeps it inside
	m_bShowSel = false;
	const int hit = Strip( count, ED_PANEL + 45, 133, 88, sel, m_patScroll );
	if( hit >= 0 && list[hit] != d.pattern )
	{
		d.pattern = list[hit];
		Mark( true );
	}
}

void CMenuPCSkin::PanelColor( void )
{
	skDesign_t &d = m_stage.gun.design;
	bool on = Range( 720, 0, "Hue", d.hue, -180, 180, 2, "%.0f" );
	on |= Range( 721, 1, "Strength of the colors", d.sat, 0, 2, .02f, "%.0f%%", 100 );
	on |= Range( 722, 2, "Brightness", d.val, .3f, 2, .02f, "%.0f%%", 100 );
	on |= Range( 723, 1, "Size of the pattern", d.scale, .4f, 2.5f, .05f, "%.0f%%", 100, true );
	on |= Range( 724, 2, "Keep the usual picture", d.keep, 0, 1, .02f, "%.0f%%", 100, true );
	Label( ED_LX, ED_PANEL + 6, "One color for the whole gun:", true, 300 );
	for( int i = 0; i < COLORS; i++ )
	{
		const int x = X( ED_LX + 2 + i * 38 ), y = Y( ED_PANEL + 26 ), w = U( 34 ), h = U( 24 );
		if( d.pattern == SKP_SOLID && d.solid == s_colors[i] ) UI_FillRect( x - U( 2 ), y - U( 2 ), w + U( 4 ), h + U( 4 ), PackRGBA( 255, 255, 255, 255 ));
		UI_FillRect( x, y, w, h, MenuColor( s_colors[i] ));
		if( Modal() || !ClickedIn( x, y, w, h )) continue;
		in.released = false;
		d.pattern = SKP_SOLID;
		d.solid = s_colors[i];
		on = true;
	}
	if( on ) Mark( true );
}

void CMenuPCSkin::PanelSticker( void )
{
	const pcScheme_t &s = g_pcScheme;
	CSkinGun &gun = m_stage.gun;
	skLayer_t *l = Sel();
	if( l && l->type != SKL_STICKER ) l = NULL;

	for( int i = 0; i < SK_STICKERS; i++ )
	{
		const int x = X( ED_LX + i * 64 ), y = Y( ED_PANEL + 9 ), w = U( 58 );
		UI_FillRect( x, y, w, w, PackRGBA( 52, 59, 46, 255 ));
		DrawPicIn( PicOf( Skin_StickerPic( gun, g_skStickerNames[i] )), x + U( 5 ), y + U( 5 ), w - U( 10 ), w - U( 10 ));
		if( l && l->src == g_skStickerNames[i] ) UI_DrawRectangleExt( x, y, w, w, s.accent, std::max( 2, U( 2 )));
		if( Modal() || !ClickedIn( x, y, w, w )) continue;
		in.released = false;
		EngFuncs::PlayLocalSound( uiStatic.sounds[SND_LAUNCH] );
		AddSticker( g_skStickerNames[i] );
		return;
	}
	const float by = ED_PANEL + 76;
	if( Button( 730, ED_LX, by, 122, 38, "+ Your words" ))
	{
		m_panel = PANEL_TEXT;
		fields[0].iMaxLength = 20;
		fields[0].SetBuffer( "" );
	}
	if( Button( 731, ED_LX + 129, by, 122, 38, "+ Your picture" ))
	{
		ReadFiles();
		m_panel = PANEL_FILES;
	}
	if( Button( 732, ED_LX + 258, by, 122, 38, "Mirror", false, l != NULL ))
	{
		Mark( false );
		l->flip = !l->flip;
	}
	if( Button( 733, ED_LX + 387, by, 122, 38, "Double", false, l != NULL && gun.design.layers.size() < 64 ))
	{
		skLayer_t copy = *l;
		copy.x += copy.x > .3f ? -.08f : .08f;
		Mark( false );
		gun.design.layers.push_back( copy );
		m_layer = (int)gun.design.layers.size() - 1;
		return;
	}
	if( !l )
	{
		Label( ED_LX, ED_PANEL + 124, "Tap a sticker to put it on the gun, then drag it to its place.", true, 520 );
		return;
	}
	Label( ED_LX, ED_PANEL + 124, "Guns use one picture for both sides: the other side shows it mirrored.", true, 520 );
	bool on = Range( 734, 0, "Size", l->size, .02f, .6f, .005f, "%.0f%%", 100 );
	on |= Range( 735, 1, "Turn", l->rot, -180, 180, 1, "%.0f" );
	on |= Range( 736, 2, "Opacity", l->alpha, .1f, 1, .01f, "%.0f%%", 100 );
	if( on ) Mark( false );
}

void CMenuPCSkin::PanelText( void )
{
	Label( ED_LX, ED_PANEL + 6, "Your words (up to 20 letters):", false, 400 );
	Field( 0, ED_LX, ED_PANEL + 26, 400, 32 );
	Swatches( ED_LX + 2, ED_PANEL + 68, m_textColor );
	const char *t = fields[0].GetBuffer();
	while( *t == ' ' ) t++;
	if( Skin_MainButton( this, 740, ED_LX, ED_PANEL + 110, 150, 34, "Put it on the gun", *t != 0 ))
	{
		char src[300];
		snprintf( src, sizeof( src ), "text:%02X%02X%02X:%s", m_textColor & 255, m_textColor >> 8 & 255, m_textColor >> 16 & 255, t );
		m_panel = PANEL_NORMAL;
		AddSticker( src );
	}
	if( Button( 741, ED_LX + 158, ED_PANEL + 110, 100, 34, "Back" )) m_panel = PANEL_NORMAL;
}

void CMenuPCSkin::ReadFiles( void )
{
	int n = 0;
	m_files.clear();
	char **files = EngFuncs::GetFilesList( STICKER_DIR "*", &n, false );
	for( int i = 0; files && i < n && m_files.size() < MAX_FILES; i++ )
	{
		const char *s = strrchr( files[i], '/' );
		s = s ? s + 1 : files[i];
		const size_t len = strlen( s );
		if( len > 4 && len < 90 && ( !stricmp( s + len - 4, ".png" ) || !stricmp( s + len - 4, ".tga" ) || !stricmp( s + len - 4, ".bmp" ))) m_files.push_back( s );
	}
	std::sort( m_files.begin(), m_files.end( ));
	m_files.erase( std::unique( m_files.begin(), m_files.end( )), m_files.end( ));
	m_filePic.assign( m_files.size(), -2 );
	m_fileScroll = 0;
}

void CMenuPCSkin::PanelFiles( void )
{
	if( m_files.empty( ))
		LabelWrap( ED_LX, ED_PANEL + 14, ED_W - 20, 70, "No pictures yet. Copy .png, .tga or .bmp files (up to 2048x2048) to cstrike/models/skin/sticker/ on the phone, then press \"Read again\"." );
	else
	{
		m_bMarked = in.down; // see DrawCard
		const int hit = Strip( (int)m_files.size(), ED_PANEL + 9, 92, 84, -1, m_fileScroll );
		m_bMarked = false;
		if( hit >= 0 && m_filePic[hit] >= 0 )
		{
			const std::string src = "file:" + m_files[hit];
			m_panel = PANEL_NORMAL;
			AddSticker( src.c_str( ));
			return;
		}
	}
	if( Button( 742, ED_LX, ED_PANEL + 110, 100, 34, "Back" )) m_panel = PANEL_NORMAL;
	if( Button( 743, ED_LX + 108, ED_PANEL + 110, 120, 34, "Read again" )) ReadFiles();
}

void CMenuPCSkin::PanelPaint( void )
{
	const pcScheme_t &s = g_pcScheme;
	static const float wide[TOOL_COUNT] = { 76, 86, 76, 86, 180 };
	float fx = ED_LX;
	for( int i = 0; i < TOOL_COUNT; i++ )
	{
		const int x = X( fx ), y = Y( ED_PANEL + 9 ), w = U( wide[i] ), h = U( 40 );
		UI_FillRect( x, y, w, h, i == m_tool ? s.selBg : PackRGBA( 52, 59, 46, 255 ));
		PC_Text( Font(), x, y, w, h, L( s_tools[i] ), i == m_tool ? s.textBright : s.text, QM_CENTER );
		if( !Modal() && ClickedIn( x, y, w, h ))
		{
			in.released = false;
			m_tool = i;
			EngFuncs::PlayLocalSound( uiStatic.sounds[SND_MOVE] );
		}
		fx += wide[i] + 4;
	}
	if( Swatches( ED_LX + 2, ED_PANEL + 62, m_color ) && ( m_tool == TOOL_ERASE || m_tool == TOOL_TAKE )) m_tool = TOOL_BRUSH;
	Label( ED_LX, ED_PANEL + 108, "Drag on the gun to draw, next to the gun to turn it.", true, 520 );
	Label( ED_LX, ED_PANEL + 126, "The buttons + and - bring the gun closer for small details.", true, 520 );
	Range( 750, 0, "Size", m_size, 1, 30, 1, "%.0f" );
	Range( 751, 1, "Opacity", m_alpha, .05f, 1, .01f, "%.0f%%", 100 );
	Range( 752, 2, "Softness", m_soft, .04f, 1, .01f, "%.0f%%", 100 );
}

void CMenuPCSkin::PanelLayers( void )
{
	std::vector<skLayer_t> &d = m_stage.gun.design.layers;
	const int hit = Strip( (int)d.size() + 1, ED_PANEL + 9, 104, 84, m_layer + 1, m_layScroll );
	if( hit >= 0 ) m_layer = hit - 1;
	skLayer_t *l = Sel();
	const float by = ED_PANEL + 110;
	if( Button( 760, ED_LX, by, 90, 34, l && !l->show ? "Show" : "Hide", false, l != NULL )) { Mark( false ); l->show = !l->show; }
	if( Button( 761, ED_LX + 96, by, 110, 34, "One down", false, l && m_layer > 0 ))
	{
		Mark( false );
		std::swap( d[m_layer], d[m_layer - 1] );
		m_layer--;
	}
	if( Button( 762, ED_LX + 212, by, 110, 34, "One up", false, l && m_layer + 1 < (int)d.size( )))
	{
		Mark( false );
		std::swap( d[m_layer], d[m_layer + 1] );
		m_layer++;
	}
	if( Button( 763, ED_LX + 328, by, 90, 34, "Delete", false, l != NULL ))
	{
		Mark( false );
		if( l->type == SKL_PAINT ) m_stage.gun.ClearPaint();
		d.erase( d.begin() + m_layer );
		m_layer = -1;
	}
	Label( ED_LX + 430, by + 9, "Left is the bottom layer, right is on top.", true, 420 );
}

void CMenuPCSkin::PanelSave( void )
{
	Label( ED_LX, ED_PANEL + 6, "Name of the skin:", false, 300 );
	if( m_iSave < 0 ) Field( 0, ED_LX, ED_PANEL + 26, 400, 32 );
	const char *t = fields[0].GetBuffer();
	while( *t == ' ' ) t++;
	if( m_iSave < 0 )
	{
		if( Skin_MainButton( this, 770, ED_LX, ED_PANEL + 70, 150, 36, "Save", *t != 0 )) m_iSave = 2;
		if( Button( 771, ED_LX + 158, ED_PANEL + 70, 100, 36, "Back" )) m_panel = PANEL_NORMAL;
		return;
	}
	Label( ED_LX, ED_PANEL + 40, "Saving...", false, 300 );
	if( m_iSave-- ) return;
	Q_strncpy( m_info.name, t, sizeof( m_info.name ));
	if( Skin_Save( m_stage.gun, m_info )) Leave( m_info.id );
	else Message( 0, "Skin design", "The skin could not be saved, is the memory full?", "OK" );
}

// ---------------------------------------------------------------------------
void UI_SkinDesign_Menu( void );
static CMenuPCSkin *s_pPCSkin = NULL;

static void PCSkin_Precache( void ) { s_pPCSkin = new CMenuPCSkin(); }
static void PCSkin_Shutdown( void ) { delete s_pPCSkin; s_pPCSkin = NULL; }

ADD_MENU4( ui_skindesign, PCSkin_Precache, UI_SkinDesign_Menu, PCSkin_Shutdown );

void Skin_Design( const char *key, const char *gunName, const char *model, const char *id, void ( *done )( const char *id ))
{
	if( s_pPCSkin ) s_pPCSkin->Open( key, gunName, model, id, done );
}

// console: opens the usual M4A1
void UI_SkinDesign_Menu( void )
{
	Skin_Design( "m4a1", "M4A1", "0", NULL, NULL );
}
