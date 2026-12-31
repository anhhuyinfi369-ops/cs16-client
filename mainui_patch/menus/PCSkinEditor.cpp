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

// layout, 1000 x 450: pages and buttons, the gun between its layers and the view buttons, the panel
#define ED_BAR    36
#define ED_TOP    70
#define ED_STAGE  227       // height of the picture
#define ED_PANEL  ( ED_TOP + ED_STAGE )
#define ED_BOTTOM 449
#define ED_X      128       // the gun
#define ED_W      766
#define ED_ROW    304       // tabs of the panel
#define ED_IN     338       // what is in it
#define ED_INW    816
#define ED_SX     627       // sliders on the right
#define ED_SW     200

enum { TAB_PATTERN = 0, TAB_COLOR, TAB_STICKER, TAB_PAINT, TAB_COUNT };
enum { PANEL_NORMAL = 0, PANEL_TEXT, PANEL_FILES, PANEL_PICK, PANEL_SAVE };
enum { TOOL_BRUSH = 0, TOOL_SPRAY, TOOL_ERASE, TOOL_FILL, TOOL_TAKE, TOOL_COUNT };
enum { DRAG_NONE = 0, DRAG_VIEW, DRAG_PAINT, DRAG_MOVE, DRAG_TURN, DRAG_SIZE };
enum { PICK_PAINT = 0, PICK_TEXT, PICK_SOLID };

#define ID_STAGE 700
#define ID_STRIP 701
#define ID_LAYERS 702
#define MSG_LEAVE 1
#define POP_LAYER 1
#define MAX_FILES 60

static const char *s_tabs[TAB_COUNT] = { "Ready patterns", "Colors", "Stickers", "Draw" };
static const char *s_tools[TOOL_COUNT] = { "Brush", "Spray", "Eraser", "Pour color", "Take a color" };
static const unsigned int s_colors[] =
{
	SK_RGB( 255, 255, 255 ), SK_RGB( 20, 20, 22 ), SK_RGB( 230, 45, 40 ), SK_RGB( 255, 140, 20 ), SK_RGB( 255, 225, 60 ), SK_RGB( 120, 255, 75 ),
	SK_RGB( 30, 130, 60 ), SK_RGB( 60, 230, 255 ), SK_RGB( 50, 85, 235 ), SK_RGB( 28, 38, 110 ), SK_RGB( 150, 60, 220 ), SK_RGB( 255, 70, 165 ),
	SK_RGB( 110, 14, 24 ), SK_RGB( 125, 80, 45 ), SK_RGB( 190, 194, 200 ), SK_RGB( 95, 98, 104 )
};
#define COLORS (int)( sizeof( s_colors ) / sizeof( s_colors[0] ))

static unsigned int MenuColor( unsigned int c ) { return PackRGBA( c & 255, c >> 8 & 255, c >> 16 & 255, 255 ); }

class CMenuPCSkin : public CSkinWindow
{
public:
	CMenuPCSkin() : CSkinWindow( "CMenuPCSkin", "Skin design" ), m_stage( "#skin_view.tga" )
	{
		m_done = NULL;
		Reset();
	}
	void InitWindow( void ) override { m_iNumFields = 1; }
	void Open( const skinStart_t &start, void ( *done )( const char *id, int page ));
	void DrawContents( void ) override;
	void OnClose( void ) override;
	void OnMessage( int id, int button ) override;

private:
	void Reset( void );
	void Leave( const char *id );
	void Top( void );
	void Tabs( void );
	void Buttons( void );
	void Layers( void );
	void LayerMenu( int line );
	void StageRect( int r[4] );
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
	void PanelPick( void );
	void PanelSave( void );
	void Pick( int what, unsigned int color );
	bool Swatches( float x, float y, float w, float h, int inRow, unsigned int &color );
	bool Range( int id, float x, int row, float w, const char *label, float &value, float mn, float mx, float step, const char *fmt, float show = 1 );
	void Undo( void );
	void Redo( void );
	void Mark( bool pattern );          // the design is about to be changed: keep it for Undo
	void AddSticker( const char *src );
	skLayer_t *Sel( void );
	HIMAGE PicOf( int pic );
	void FreeCards( void );
	void ReadFiles( void );

	CSkinStage m_stage;
	skinInfo_t m_info;
	char m_szTitleBuf[96];
	void ( *m_done )( const char *id, int page );
	int m_iPage;            // where to go after this window
	std::string m_copy;     // a new design starts like this one
	bool m_bRandom;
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

	skScroll_t m_patScroll, m_layScroll, m_fileScroll, m_stickScroll;
	bool m_bShowLayer;      // move the column to the chosen layer
	int m_iStrokes;         // the last so many steps were strokes
	int m_iUndone;          // so many strokes were taken back by Undo

	int m_layer;            // chosen one, -1 = none
	int m_drag;
	int m_lastX, m_lastY, m_lastTexel;
	float m_grabX, m_grabZ, m_grabA, m_grabB;

	unsigned int m_color, m_textColor;
	int m_pickFor, m_pickBack;
	float m_pick[3];        // hue, strength, brightness
	float m_size, m_alpha, m_soft;

	skDesign_t m_before;    // when the finger went down
	bool m_bMarked;
};

void CMenuPCSkin::Reset( void )
{
	m_iLoad = m_iSave = -1;
	m_tab = m_panel = m_tool = 0;
	m_bMoveView = m_bChanged = m_bMarked = m_bRandom = false;
	m_bShowLayer = true;
	m_iStrokes = m_iUndone = m_pickFor = m_pickBack = 0;
	m_pick[0] = m_pick[1] = m_pick[2] = 0;
	m_iPage = SKIN_PAGE_BACK;
	m_copy.clear();
	m_iPopup = 0;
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
	m_patScroll = m_layScroll = m_fileScroll = m_stickScroll = skScroll_t();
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

void CMenuPCSkin::Open( const skinStart_t &start, void ( *done )( const char *id, int page ))
{
	Reset();
	m_done = done;
	if( !start.id || !Skin_Info( start.id, m_info ))
	{
		memset( &m_info, 0, sizeof( m_info ));
		Q_strncpy( m_info.model, start.model, sizeof( m_info.model ));
		if( start.name ) Q_strncpy( m_info.name, start.name, sizeof( m_info.name ));
		if( start.copy ) m_copy = start.copy;
		m_bRandom = start.random;
	}
	Q_strncpy( m_info.gun, start.key, sizeof( m_info.gun ));
	snprintf( m_szTitleBuf, sizeof( m_szTitleBuf ), "%s: %s", L( "Skin design" ), start.gunName );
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
	Leaving();
	FreeCards();
	m_stage.Close();
	Hide();
	if( m_done ) m_done( id ? keep : NULL, m_iPage );
}

void CMenuPCSkin::OnClose( void )
{
	if( m_iSave >= 0 ) return;
	if( m_bChanged ) Message( MSG_LEAVE, "Skin design", "Close without saving the skin?", "Close", "Go on" );
	else Leave( NULL );
}

void CMenuPCSkin::OnMessage( int id, int button )
{
	if( id != MSG_LEAVE ) return;
	if( button == 0 ) Leave( NULL );
	else m_iPage = SKIN_PAGE_BACK;
}

// ---------------------------------------------------------------------------
// the design
// ---------------------------------------------------------------------------
void CMenuPCSkin::Mark( bool pattern )
{
	if( !m_bMarked ) m_stage.gun.PushUndo( &m_before );
	m_bMarked = m_bChanged = true;
	m_iStrokes = m_iUndone = 0;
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
	int r[4];
	StageRect( r );
	const int cx = r[0] + r[2] / 2, cy = r[1] + r[3] / 2;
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
	m_bShowLayer = true;
}

void CMenuPCSkin::Undo( void )
{
	m_stage.gun.Undo();
	if( m_iStrokes > 0 ) { m_iStrokes--; m_iUndone++; }
	m_bChanged = true;
	m_stage.Dirty();
}

void CMenuPCSkin::Redo( void )
{
	m_stage.gun.Redo();
	if( m_iUndone > 0 ) { m_iUndone--; m_iStrokes++; }
	else m_iStrokes = 0;
	m_bChanged = true;
	m_stage.Dirty();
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
	const int x = X( 1 ), y = Y( 30 ), w = X( 999 ) - x, h = Y( ED_BOTTOM ) - y;

	if( m_iLoad >= 0 )
	{
		if( m_iLoad-- > 0 )
		{
			Skin_Background( x, y, w, h );
			PC_Text( Font(), x, y, w, h, "Reading the gun...", s.textBright, QM_CENTER );
			return;
		}
		Skin_LoadGun( gun, m_info.gun, m_info.model, m_info.id[0] ? m_info.id : ( m_copy.empty() ? NULL : m_copy.c_str( )));
		// the usual gun may have been replaced since its picture was made
		if( gun.Loaded() && !m_info.id[0] && m_copy.empty( )) Skin_ModelPics( m_info.gun, m_info.model, true );
		if( gun.Loaded() && m_bRandom )
		{
			gun.design.pattern = 1 + (int)( (unsigned int)uiStatic.realTime * 2654435761u >> 8 ) % ( SKP_COUNT - 1 );
			if( gun.design.pattern == SKP_SOLID ) gun.design.pattern = SKP_NONE + 1;
			gun.Changed();
		}
		m_bChanged = !m_info.id[0] && ( m_bRandom || !m_copy.empty( ));
		m_before = gun.design;
	}
	if( in.pressed )
	{
		m_before = gun.design;
		m_bMarked = false;
		if( m_iActive > 0 ) m_iActive = 0; // a button that was left with the finger down
	}

	if( !gun.Loaded( ))
	{
		Skin_Background( x, y, w, h );
		PC_Text( Font(), x, y, w, h, gun.szError, s.textBright, QM_CENTER );
		if( Button( 902, 836, 399, 157, 42, "Cancel" )) Leave( NULL );
		return;
	}
	if( m_iPopup == POP_LAYER ) LayerMenu( Popup( ));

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

	UI_FillRect( x, y, w, h, SKC_PAGE );
	if( m_layer >= (int)gun.design.layers.size( )) m_layer = -1;
	const bool hand = m_stage.view.hand;
	Stage();
	if( !hand )
	{
		Tabs();
		switch( m_panel )
		{
		case PANEL_SAVE: PanelSave(); break;
		case PANEL_TEXT: PanelText(); break;
		case PANEL_FILES: PanelFiles(); break;
		case PANEL_PICK: PanelPick(); break;
		default:
			if( m_tab == TAB_PATTERN ) PanelPattern();
			else if( m_tab == TAB_COLOR ) PanelColor();
			else if( m_tab == TAB_STICKER ) PanelSticker();
			else PanelPaint();
			break;
		}
		if( m_iSave == -1 && !gun.Loaded( )) return; // the skin was saved and the window closed
		Buttons();
		if( !gun.Loaded( )) return;
	}
	Top();
	DrawPopup();
}

// pages of the Inventory and the last steps
void CMenuPCSkin::Top( void )
{
	const pcScheme_t &s = g_pcScheme;
	CSkinGun &gun = m_stage.gun;
	const bool saving = m_iSave >= 0;
	if( Button( 710, 740, ED_BAR, 70, 29, "Undo", false, gun.CanUndo() && !saving )) Undo();
	if( Button( 711, 815, ED_BAR, 70, 29, "Redo", false, gun.CanRedo() && !saving )) Redo();
	const bool hand = m_stage.view.hand;
	if( Button( 712, 900, ED_BAR, 93, 29, hand ? "From the side" : "In the hand", false, !saving ))
	{
		m_stage.view.Reset();
		m_stage.view.hand = !hand;
		m_stage.Dirty();
	}
	PC_Text( Font(), X( 316 ), Y( ED_BAR ), U( 418 ), U( 29 ), m_info.name[0] ? m_info.name : g_skPatternNames[gun.design.pattern], s.textBright, QM_LEFT );
	Flat( 208, ED_BAR, 95, 29, "Design", true );
	const bool equip = Flat( 8, ED_BAR, 95, 29, "Equipment", false, !saving ), store = Flat( 108, ED_BAR, 95, 29, "Collection", false, !saving );
	if( !equip && !store ) return;
	m_iPage = equip ? SKIN_PAGE_EQUIP : SKIN_PAGE_STORE;
	OnClose();
}

void CMenuPCSkin::Tabs( void )
{
	if( m_panel == PANEL_SAVE )
	{
		Label( 9, ED_ROW + 6, "Name of the skin:", false, 400 );
		return;
	}
	for( int i = 0; i < TAB_COUNT; i++ )
	{
		if( !Flat( 8 + i * 75.0f, ED_ROW, 70, 28, s_tabs[i], m_tab == i )) continue;
		if( i == TAB_STICKER && m_tab != i && ( m_stage.view.yaw || m_stage.view.pitch ))
		{
			m_stage.view.yaw = m_stage.view.pitch = 0;
			m_stage.Dirty();
		}
		m_tab = i;
		m_panel = PANEL_NORMAL;
		// the chosen layer goes with the tab
		const std::vector<skLayer_t> &l = m_stage.gun.design.layers;
		const int type = i == TAB_STICKER ? SKL_STICKER : SKL_PAINT;
		if( i < TAB_STICKER ) m_layer = -1;
		else if( m_layer < 0 || l[m_layer].type != type )
		{
			m_layer = -1;
			for( size_t n = 0; n < l.size(); n++ ) if( l[n].type == type ) m_layer = (int)n;
		}
		m_bShowLayer = true;
	}
}

void CMenuPCSkin::Buttons( void )
{
	if( m_panel == PANEL_SAVE )
	{
		const char *t = fields[0].GetBuffer();
		while( *t == ' ' ) t++;
		if( Skin_MainButton( this, 770, 836, ED_IN, 157, 55, "Save", *t != 0 && m_iSave < 0 )) m_iSave = 2;
		if( Button( 771, 836, 399, 157, 42, "Back", false, m_iSave < 0 )) m_panel = PANEL_NORMAL;
		return;
	}
	if( Skin_MainButton( this, 901, 836, ED_IN, 157, 55, "Save skin" ))
	{
		char name[48];
		m_panel = PANEL_SAVE;
		if( m_info.name[0] ) Q_strncpy( name, m_info.name, sizeof( name ));
		else Q_strncpy( name, L( g_skPatternNames[m_stage.gun.design.pattern] ), sizeof( name ));
		fields[0].iMaxLength = 40;
		fields[0].SetBuffer( name );
	}
	if( Button( 902, 836, 399, 157, 42, "Cancel" ))
	{
		m_iPage = SKIN_PAGE_BACK;
		OnClose();
	}
}

// ---------------------------------------------------------------------------
// layers: a column, the bottom one first
// ---------------------------------------------------------------------------
void CMenuPCSkin::Layers( void )
{
	const pcScheme_t &s = g_pcScheme;
	const std::vector<skLayer_t> &d = m_stage.gun.design.layers;
	const int x = X( 8 ), y = Y( ED_TOP + 6 ), w = U( 115 ), h = Y( ED_PANEL - 5 ) - y, step = U( 54 ), rh = U( 49 );
	const int count = (int)d.size() + 2, total = count * step - U( 5 );
	int tx, ty;
	if( m_bShowLayer )
	{
		const float top = ( m_layer + 1 ) * step / k, seen = h / k;
		if( top < m_layScroll.pos || top + 49 > m_layScroll.pos + seen ) m_layScroll.pos = top - ( seen - 49 ) / 2;
	}
	m_bShowLayer = false;
	if( Scroll( ID_LAYERS, x, y, w, h, total, m_layScroll, false, tx, ty ) && ty % step < rh && ty / step < count && m_iSave < 0 )
	{
		const int n = ty / step;
		EngFuncs::PlayLocalSound( uiStatic.sounds[SND_MOVE] );
		if( n == count - 1 ) // + Add
		{
			m_tab = TAB_STICKER;
			m_panel = PANEL_NORMAL;
			m_layer = -1;
		}
		else if( n - 1 == m_layer && n )
		{
			static const char *names[4];
			names[0] = d[m_layer].show ? "Hide" : "Show";
			names[1] = "One up";
			names[2] = "One down";
			names[3] = "Delete";
			OpenPopup( POP_LAYER, x + w + U( 4 ), y + n * step - (int)( m_layScroll.pos * k ), names, 4 );
		}
		else
		{
			m_layer = n - 1;
			m_tab = !n ? TAB_PATTERN : ( d[m_layer].type == SKL_PAINT ? TAB_PAINT : TAB_STICKER );
			m_panel = PANEL_NORMAL;
			m_bShowSel = true;
		}
	}
	Clip( x, y, w, h );
	for( int i = 0; i < count; i++ )
	{
		const int cy = y + i * step - (int)( m_layScroll.pos * k );
		if( !Seen( x, cy, w, rh )) continue;
		Box( x, cy, w, rh, SKC_FLAT );
		if( i == count - 1 )
		{
			PC_Text( Font(), x, cy, w, rh, "+ Add", s.text, QM_CENTER );
			continue;
		}
		const char *name = "Background";
		const bool on = i - 1 == m_layer;
		if( !i )
		{
			const int p = m_stage.gun.design.pattern;
			if( !m_bCard[p] && m_iCard < 0 ) m_iCard = p;
			DrawPicIn( m_card[p], x + U( 4 ), cy, U( 44 ), rh );
		}
		else
		{
			const skLayer_t &l = d[i - 1];
			if( l.type == SKL_PAINT )
			{
				name = "Strokes";
				for( int n = 0; n < 4; n++ ) Box( x + U( 11 + n * 7.0f ), cy + U( 33 - n * 6.0f ), U( 9 ), U( 5 ), MenuColor( m_color ));
			}
			else
			{
				DrawPicIn( PicOf( l.pic ), x + U( 6 ), cy + U( 5 ), U( 40 ), rh - U( 10 ));
				name = !l.src.compare( 0, 5, "text:" ) && l.src.size() > 12 ? l.src.c_str() + 12 : "Sticker";
			}
		}
		const bool hidden = i && !d[i - 1].show;
		PC_Text( Font(), x + U( 52 ), cy, w - U( 54 ), hidden ? rh - U( 14 ) : rh, name, hidden ? s.textDisabled : ( on ? s.textBright : s.text ), QM_LEFT );
		if( hidden ) PC_Text( Font(), x + U( 52 ), cy + U( 24 ), w - U( 54 ), U( 16 ), "hidden", s.textDim, QM_LEFT );
		if( on ) Edge( x, cy, w, rh );
	}
	Unclip();
	Bar( X( 124 ), y, U( 3 ), h, h, total, m_layScroll, false );
}

void CMenuPCSkin::LayerMenu( int line )
{
	std::vector<skLayer_t> &d = m_stage.gun.design.layers;
	skLayer_t *l = Sel();
	if( line < 0 || !l ) return;
	if( line == 1 && m_layer + 1 >= (int)d.size( )) return;
	if( line == 2 && m_layer < 1 ) return;
	m_bMarked = false;
	m_before = m_stage.gun.design;
	Mark( false );
	if( line == 0 ) l->show = !l->show;
	else if( line == 3 )
	{
		if( l->type == SKL_PAINT ) m_stage.gun.ClearPaint();
		d.erase( d.begin() + m_layer );
		m_layer = -1;
	}
	else
	{
		const int to = m_layer + ( line == 1 ? 1 : -1 );
		std::swap( d[m_layer], d[to] );
		m_layer = to;
	}
	m_bShowLayer = true;
}

// ---------------------------------------------------------------------------
// picture of the gun
// ---------------------------------------------------------------------------
void CMenuPCSkin::StageRect( int r[4] )
{
	const bool hand = m_stage.view.hand;
	r[0] = X( hand ? 1 : ED_X );
	r[1] = Y( ED_TOP );
	r[2] = hand ? X( 999 ) - r[0] : U( ED_W );
	r[3] = Y( hand ? ED_BOTTOM : ED_PANEL ) - r[1];
}

void CMenuPCSkin::Stage( void )
{
	int r[4];
	const bool hand = m_stage.view.hand;
	StageRect( r );
	Skin_Background( X( 1 ), r[1], X( 999 ) - X( 1 ), r[3] );
	EngFuncs::PIC_EnableScissor( r[0], r[1], r[2], r[3] );
	m_stage.Draw( r[0], r[1], r[2], r[3] );
	EngFuncs::PIC_DisableScissor();
	if( !hand )
	{
		if( m_tab == TAB_STICKER && m_panel != PANEL_SAVE ) Handles();
		if( Button( 716, 900, ED_TOP + 6, 93, 49, m_bMoveView ? "Drag: move" : "Drag: turn" )) m_bMoveView = !m_bMoveView;
		if( Button( 714, 900, ED_TOP + 60, 93, 49, "+" )) m_stage.Zoom( 1.4f );
		if( Button( 715, 900, ED_TOP + 114, 93, 49, "-" )) m_stage.Zoom( 1 / 1.4f );
		if( Button( 713, 900, ED_TOP + 168, 93, 49, "Whole gun" )) { m_stage.view.Reset(); m_stage.Dirty(); }
		Layers();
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
	int r4[4];
	StageRect( r4 );
	const int x0 = r4[0], y0 = r4[1], x1 = x0 + r4[2], y1 = y0 + r4[3], t = std::max( 1, U( 1.2f ));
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
	int r4[4];
	StageRect( r4 );
	const int x = r4[0], y = r4[1], w = r4[2], h = r4[3];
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
				m_iStrokes++;
				m_iUndone = 0;
				for( size_t i = 0; i < gun.design.layers.size(); i++ )
					if( gun.design.layers[i].type == SKL_PAINT && m_layer != (int)i ) { m_layer = (int)i; m_bShowLayer = true; }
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
					if( m_layer != i ) m_bShowLayer = true;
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
// slider with its number, three rows fit; true = changed
bool CMenuPCSkin::Range( int id, float fx, int row, float fw, const char *label, float &value, float mn, float mx, float step, const char *fmt, float show )
{
	const pcScheme_t &s = g_pcScheme;
	const float fy = ED_IN + row * 36.0f;
	const int x = X( fx ), y = Y( fy ), w = U( fw ), tw = U( 10 );
	char txt[32];
	bool changed = false;
	if( !Modal() && m_iActive == 0 && PressedIn( x - U( 6 ), y, w + U( 12 ), U( 36 ))) m_iActive = id;
	if( m_iActive == id )
	{
		const float t = std::max( 0.0f, std::min( 1.0f, (float)( uiStatic.cursorX - x - tw / 2 ) / std::max( 1, w - tw )));
		const float v = std::max( mn, std::min( mx, mn + (float)floor( t * ( mx - mn ) / step + .5f ) * step ));
		if( fabs( v - value ) > step * .01f )
		{
			value = v;
			changed = true;
		}
		if( !in.down ) { m_iActive = 0; in.released = false; }
	}
	snprintf( txt, sizeof( txt ), fmt, value * show );
	PC_Text( Font(), x, y, w, U( 16 ), label, s.text, QM_LEFT );
	PC_Text( Font(), x, y, w, U( 16 ), txt, s.textDim, QM_RIGHT );
	const float t = std::max( 0.0f, std::min( 1.0f, ( value - mn ) / ( mx - mn )));
	UI_FillRect( x, y + U( 25 ), w, std::max( 2, U( 1.5f )), s.borderLight );
	PC_Box( x + (int)( t * ( w - tw )), y + U( 17 ), tw, U( 17 ), s.bg, false );
	return changed;
}

bool CMenuPCSkin::Swatches( float fx, float fy, float fw, float fh, int inRow, unsigned int &color )
{
	bool hit = false;
	const int w = U( fw ), h = U( fh ), t = std::max( 2, U( 2 ));
	for( int i = 0; i < COLORS; i++ )
	{
		const int x = X( fx + i % inRow * ( fw + 4 )), y = Y( fy + i / inRow * ( fh + 5 ));
		if( s_colors[i] == color ) UI_FillRect( x - t, y - t, w + t * 2, h + t * 2, g_pcScheme.accent );
		UI_FillRect( x, y, w, h, g_pcScheme.borderLight );
		UI_FillRect( x + 1, y + 1, w - 2, h - 2, MenuColor( s_colors[i] ));
		if( Modal() || !ClickedIn( x, y, w, h )) continue;
		in.released = false;
		color = s_colors[i];
		hit = true;
		EngFuncs::PlayLocalSound( uiStatic.sounds[SND_MOVE] );
	}
	return hit;
}

void CMenuPCSkin::PanelPattern( void )
{
	const pcScheme_t &s = g_pcScheme;
	skDesign_t &d = m_stage.gun.design;
	// as wide as the words, the rest of the room is shared
	float room = 678, at = 316;
	for( int i = 0; i < SK_THEMES; i++ ) room -= PC_TextW( Font(), L( g_skThemeNames[i] )) / k;
	room = std::max( 0.0f, room / SK_THEMES );
	for( int i = 0; i < SK_THEMES; i++ )
	{
		const float tw = PC_TextW( Font(), L( g_skThemeNames[i] )) / k + room, tx = at;
		at += tw;
		if( !Word( tx, ED_ROW, tw, 28, g_skThemeNames[i], i == m_theme )) continue;
		m_theme = i;
		m_patScroll.pos = 0;
		m_bShowSel = true;
	}
	const unsigned char *list = g_skThemes[m_theme];
	int count = 0, sel = -1, tx, ty;
	for( ; list[count] != SKP_COUNT; count++ ) if( list[count] == d.pattern ) sel = count;
	if( m_bShowSel && sel >= 0 ) m_patScroll.pos = sel * 117 - 350; // Scroll keeps it inside
	m_bShowSel = false;
	const int x = X( 8 ), y = Y( ED_IN ), w = U( ED_INW ), h = U( 96 ), step = U( 117 ), cw = U( 112 ), total = count * step - U( 5 );
	if( Scroll( ID_STRIP, x, y, w, h, total, m_patScroll, true, tx, ty ) && tx % step < cw && tx / step < count )
	{
		EngFuncs::PlayLocalSound( uiStatic.sounds[SND_MOVE] );
		if( list[tx / step] != d.pattern )
		{
			d.pattern = list[tx / step];
			Mark( true );
			sel = tx / step;
		}
	}
	Clip( x, y, w, h );
	for( int i = 0; i < count; i++ )
	{
		const int cx = x + i * step - (int)( m_patScroll.pos * k ), p = list[i];
		int r[4];
		if( !Seen( cx, y, cw, h )) continue;
		Card( cx, y, cw, h, L( g_skPatternNames[p] ), NULL, i == sel, r );
		if( !m_bCard[p] && m_iCard < 0 ) m_iCard = p;
		if( m_card[p] ) DrawPicIn( m_card[p], r[0], r[1], r[2], r[3] );
		else PC_Text( Font(), r[0], r[1], r[2], r[3], "...", s.textDim, QM_CENTER );
		CardEnd( cx, y, cw, h, i == sel, false );
	}
	Unclip();
	Bar( x, Y( ED_IN + 101 ), w, U( 4 ), w, total, m_patScroll, true );
}

void CMenuPCSkin::PanelColor( void )
{
	skDesign_t &d = m_stage.gun.design;
	unsigned int c = d.pattern == SKP_SOLID ? d.solid : 0;
	bool on = false;
	Label( 321, ED_ROW + 6, "One color for the whole gun: tap a color on the left", true, 600 );
	if( Swatches( 8, ED_IN, 33, 31, 8, c ))
	{
		d.pattern = SKP_SOLID;
		d.solid = c;
		on = true;
	}
	if( Button( 725, 8, 414, 145, 28, "Own color..." )) Pick( PICK_SOLID, d.pattern == SKP_SOLID ? d.solid : s_colors[2] );
	if( Button( 726, 157, 414, 143, 28, "Usual colors" ))
	{
		const skDesign_t usual;
		if( d.pattern == SKP_SOLID ) d.pattern = SKP_NONE;
		d.hue = usual.hue;
		d.sat = usual.sat;
		d.val = usual.val;
		d.scale = usual.scale;
		d.keep = usual.keep;
		on = true;
	}
	on |= Range( 720, 321, 0, 270, "Hue", d.hue, -180, 180, 2, "%.0f" );
	on |= Range( 721, 321, 1, 270, "Strength of the colors", d.sat, 0, 2, .02f, "%.0f%%", 100 );
	on |= Range( 722, 321, 2, 270, "Brightness", d.val, .3f, 2, .02f, "%.0f%%", 100 );
	on |= Range( 723, ED_SX, 0, ED_SW, "Size of the pattern", d.scale, .4f, 2.5f, .05f, "%.0f%%", 100 );
	on |= Range( 724, ED_SX, 1, ED_SW, "Keep the usual picture", d.keep, 0, 1, .02f, "%.0f%%", 100 );
	if( on ) Mark( true );
}

// ---- any color ----
static unsigned int FromHSV( const float v[3] )
{
	float c[3];
	for( int i = 0; i < 3; i++ )
	{
		const float a = (float)fabs( fmod( v[0] / 60 + ( i ? ( i == 1 ? 4 : 2 ) : 0 ), 6 ) - 3 ) - 1;
		c[i] = 255 * v[2] * ( 1 - v[1] + v[1] * std::max( 0.0f, std::min( 1.0f, a )));
	}
	return SK_RGB( (int)( c[0] + .5f ), (int)( c[1] + .5f ), (int)( c[2] + .5f ));
}

void CMenuPCSkin::Pick( int what, unsigned int color )
{
	const float c[3] = { ( color & 255 ) / 255.0f, ( color >> 8 & 255 ) / 255.0f, ( color >> 16 & 255 ) / 255.0f };
	const float most = std::max( c[0], std::max( c[1], c[2] )), d = most - std::min( c[0], std::min( c[1], c[2] ));
	float h = 0;
	if( d > 0 ) h = most == c[0] ? ( c[1] - c[2] ) / d : ( most == c[1] ? 2 + ( c[2] - c[0] ) / d : 4 + ( c[0] - c[1] ) / d );
	m_pick[0] = h < 0 ? h * 60 + 360 : h * 60;
	m_pick[1] = most > 0 ? d / most : 0;
	m_pick[2] = most;
	m_pickFor = what;
	m_pickBack = m_panel;
	m_panel = PANEL_PICK;
}

void CMenuPCSkin::PanelPick( void )
{
	Range( 727, 8, 0, 400, "Hue", m_pick[0], 0, 360, 2, "%.0f" );
	Range( 728, 8, 1, 400, "Strength of the colors", m_pick[1], 0, 1, .02f, "%.0f%%", 100 );
	Range( 729, 8, 2, 400, "Brightness", m_pick[2], 0, 1, .02f, "%.0f%%", 100 );
	const unsigned int c = FromHSV( m_pick );
	PC_Box( X( 430 ), Y( ED_IN ), U( 180 ), U( 104 ), MenuColor( c ), true );
	if( Skin_MainButton( this, 744, ED_SX, ED_IN, ED_SW, 50, "Take this color" ))
	{
		m_panel = m_pickBack;
		if( m_pickFor == PICK_TEXT ) m_textColor = c;
		else if( m_pickFor == PICK_PAINT )
		{
			m_color = c;
			if( m_tool == TOOL_ERASE || m_tool == TOOL_TAKE ) m_tool = TOOL_BRUSH;
		}
		else
		{
			m_stage.gun.design.pattern = SKP_SOLID;
			m_stage.gun.design.solid = c;
			Mark( true );
		}
	}
	if( Button( 745, ED_SX, ED_IN + 61, ED_SW, 42, "Back" )) m_panel = m_pickBack;
}

// ---- stickers ----
#define STICKER_TABS \
	if( Word( 316, ED_ROW, 90, 28, "Built in", m_panel == PANEL_NORMAL )) m_panel = PANEL_NORMAL; \
	if( Word( 412, ED_ROW, 100, 28, "Your pictures", m_panel == PANEL_FILES )) { ReadFiles(); m_panel = PANEL_FILES; } \
	if( Word( 518, ED_ROW, 118, 28, "+ Your words", m_panel == PANEL_TEXT )) \
	{ \
		m_panel = PANEL_TEXT; \
		fields[0].iMaxLength = 20; \
		fields[0].SetBuffer( "" ); \
	}

void CMenuPCSkin::PanelSticker( void )
{
	const pcScheme_t &s = g_pcScheme;
	CSkinGun &gun = m_stage.gun;
	const bool files = m_panel == PANEL_FILES;
	skLayer_t *l = Sel();
	if( l && l->type != SKL_STICKER ) l = NULL;

	const int count = files ? (int)m_files.size() : SK_STICKERS;
	skScroll_t &st = files ? m_fileScroll : m_stickScroll;
	const int x = X( 8 ), y = Y( ED_IN ), w = U( 606 ), h = U( 66 ), step = U( 76 ), cw = U( 71 ), total = count * step - U( 5 );
	int tx, ty;
	if( files && !count )
	{
		LabelWrap( 9, ED_IN, 480, 64, "No pictures yet. Copy .png, .tga or .bmp files (up to 2048x2048) to cstrike/models/skin/sticker/ on the phone, then press \"Read again\"." );
		if( Button( 743, 500, ED_IN + 6, 113, 34, "Read again" )) ReadFiles();
	}
	else if( Scroll( ID_STRIP, x, y, w, h, total, st, true, tx, ty ) && tx % step < cw && tx / step < count )
	{
		const int n = tx / step;
		EngFuncs::PlayLocalSound( uiStatic.sounds[SND_LAUNCH] );
		if( !files ) AddSticker( g_skStickerNames[n] );
		else if( m_filePic[n] >= 0 ) AddSticker(( "file:" + m_files[n] ).c_str( ));
		return;
	}
	bool read = in.down; // one file in each frame, not while the finger moves
	Clip( x, y, w, h );
	for( int i = 0; i < count; i++ )
	{
		const int cx = x + i * step - (int)( st.pos * k );
		if( !Seen( cx, y, cw, h )) continue;
		if( files && m_filePic[i] == -2 && !read )
		{
			m_filePic[i] = Skin_StickerPic( gun, ( "file:" + m_files[i] ).c_str( ));
			read = true;
		}
		const int pic = files ? m_filePic[i] : Skin_StickerPic( gun, g_skStickerNames[i] );
		Box( cx, y, cw, h, SKC_FLAT );
		if( pic >= 0 ) DrawPicIn( PicOf( pic ), cx + U( 5 ), y + U( 4 ), cw - U( 10 ), h - U( 8 ));
		else PC_Text( Font(), cx, y, cw, h, pic == -2 ? "..." : "?", s.textDim, QM_CENTER );
		if( l && l->src == ( files ? "file:" + m_files[i] : std::string( g_skStickerNames[i] ))) Edge( cx, y, cw, h );
	}
	Unclip();
	Bar( x, Y( ED_IN + 68 ), w, U( 3 ), w, total, st, true );
	STICKER_TABS

	const float by = 412;
	if( Button( 732, 8, by, 148, 31, "Mirror", false, l != NULL ))
	{
		Mark( false );
		l->flip = !l->flip;
	}
	if( Button( 733, 160, by, 148, 31, "Double", false, l && gun.design.layers.size() < 64 ))
	{
		skLayer_t copy = *l;
		copy.x += copy.x > .3f ? -.08f : .08f;
		Mark( false );
		gun.design.layers.push_back( copy );
		m_layer = (int)gun.design.layers.size() - 1;
		m_bShowLayer = true;
		return;
	}
	if( Button( 737, 312, by, 148, 31, "One up", false, l && m_layer + 1 < (int)gun.design.layers.size( ))) { LayerMenu( 1 ); return; }
	if( Button( 738, 464, by, 148, 31, "Delete", false, l != NULL )) { LayerMenu( 3 ); return; }
	if( !l )
	{
		LabelWrap( ED_SX, ED_IN + 4, ED_SW, 90, "Tap a sticker to put it on the gun, then drag it to its place." );
		return;
	}
	bool on = Range( 734, ED_SX, 0, ED_SW, "Size", l->size, .02f, .6f, .005f, "%.0f%%", 100 );
	on |= Range( 735, ED_SX, 1, ED_SW, "Turn", l->rot, -180, 180, 1, "%.0f" );
	on |= Range( 736, ED_SX, 2, ED_SW, "Opacity", l->alpha, .1f, 1, .01f, "%.0f%%", 100 );
	if( on ) Mark( false );
}

void CMenuPCSkin::PanelText( void )
{
	Label( 9, ED_IN - 1, "Your words (up to 20 letters):", false, 400 );
	Field( 0, 8, ED_IN + 18, 600, 34 );
	Swatches( 8, 401, 33, 31, COLORS, m_textColor );
	STICKER_TABS
	if( m_panel != PANEL_TEXT ) return;
	const char *t = fields[0].GetBuffer();
	while( *t == ' ' ) t++;
	PC_Box( X( ED_SX ), Y( ED_IN + 18 ), U( ED_SW ), U( 34 ), MenuColor( m_textColor ), true );
	if( Button( 742, ED_SX, 399, 96, 42, "Own color..." )) { Pick( PICK_TEXT, m_textColor ); return; }
	if( !Skin_MainButton( this, 740, ED_SX + 102, 399, 98, 42, "Put it on", *t != 0 )) return;
	char src[300];
	snprintf( src, sizeof( src ), "text:%02X%02X%02X:%s", m_textColor & 255, m_textColor >> 8 & 255, m_textColor >> 16 & 255, t );
	m_panel = PANEL_NORMAL;
	AddSticker( src );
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
	m_fileScroll = skScroll_t();
}

void CMenuPCSkin::PanelFiles( void ) { PanelSticker(); }

void CMenuPCSkin::PanelPaint( void )
{
	std::vector<skLayer_t> &d = m_stage.gun.design.layers;
	for( int i = 0; i < TOOL_COUNT; i++ )
		if( Flat( 8 + i * 121.5f, ED_IN, 117, 37, s_tools[i], i == m_tool )) m_tool = i;
	if( Swatches( 8, 382, 34, 27, COLORS, m_color ) && ( m_tool == TOOL_ERASE || m_tool == TOOL_TAKE )) m_tool = TOOL_BRUSH;
	if( Button( 753, 8, 416, 150, 28, "Own color..." )) { Pick( PICK_PAINT, m_color ); return; }
	PC_Box( X( 162 ), Y( 416 ), U( 40 ), U( 28 ), MenuColor( m_color ), true );
	if( Button( 754, 206, 416, 200, 28, "Remove the last stroke", false, m_iStrokes > 0 && m_stage.gun.CanUndo( ))) Undo();
	int at = -1;
	for( size_t i = 0; i < d.size(); i++ ) if( d[i].type == SKL_PAINT ) at = (int)i;
	if( Button( 755, 410, 416, 201, 28, "Remove all strokes", false, at >= 0 ))
	{
		m_layer = at;
		LayerMenu( 3 );
	}
	Label( 321, ED_ROW + 6, "Drag on the gun to draw, next to the gun to turn it.", true, 660 );
	Range( 750, ED_SX, 0, ED_SW, "Size", m_size, 1, 30, 1, "%.0f" );
	Range( 751, ED_SX, 1, ED_SW, "Opacity", m_alpha, .05f, 1, .01f, "%.0f%%", 100 );
	Range( 752, ED_SX, 2, ED_SW, "Softness", m_soft, .04f, 1, .01f, "%.0f%%", 100 );
}

void CMenuPCSkin::PanelSave( void )
{
	if( m_iSave < 0 )
	{
		Field( 0, 8, ED_IN, 600, 40 );
		Label( 9, ED_IN + 52, "The skin is put on your gun when you press OK in the Inventory.", true, 700 );
		return;
	}
	Label( 9, ED_IN + 10, "Saving...", false, 300 );
	if( m_iSave-- ) return;
	const char *t = fields[0].GetBuffer();
	while( *t == ' ' ) t++;
	Q_strncpy( m_info.name, t, sizeof( m_info.name ));
	m_iPage = SKIN_PAGE_BACK;
	if( Skin_Save( m_stage.gun, m_info )) Leave( m_info.id );
	else Message( 0, "Skin design", "The skin could not be saved, is the memory full?", "OK" );
}

// ---------------------------------------------------------------------------
void UI_SkinDesign_Menu( void );
static CMenuPCSkin *s_pPCSkin = NULL;

static void PCSkin_Precache( void ) { s_pPCSkin = new CMenuPCSkin(); }
static void PCSkin_Shutdown( void ) { delete s_pPCSkin; s_pPCSkin = NULL; }

ADD_MENU4( ui_skindesign, PCSkin_Precache, UI_SkinDesign_Menu, PCSkin_Shutdown );

void Skin_Design( const skinStart_t &start, void ( *done )( const char *id, int page ))
{
	if( s_pPCSkin ) s_pPCSkin->Open( start, done );
}

// console: opens the usual M4A1
void UI_SkinDesign_Menu( void )
{
	skinStart_t s;
	s.key = "m4a1";
	s.gunName = "M4A1";
	Skin_Design( s, NULL );
}
