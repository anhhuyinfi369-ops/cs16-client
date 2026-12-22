/*
PCWindow.cpp -- [cs16-pcmenu] toolkit for CS 1.6 PC style windows

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "PCWindow.h"
#include "keydefs.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#define PCW_ID_DRAG  -100
#define PCW_ID_CLOSE -101
#define PCW_ID_LIST  -200 // + list id (finger on a list)

static int s_wheel = 0; // mouse wheel steps since the last frame

// ---------------------------------------------------------------------------
void CPCWindowField::Place( const Point &off, int x, int y, int w, int h, HFont f )
{
	iFlags |= QMF_DISABLESCAILING;
	pos.x = x - off.x;
	pos.y = y - off.y;
	size.w = w;
	size.h = h;
	font = f;
	charSize = g_FontMgr->GetFontTall( f );
	if( bNoBack ) szBackground = 0;
	else szBackground = PC_ClearPic();
	px = x; py = y; pw = w; ph = h;
}

// The place is known in screen pixels. The menu counts it from the left side of the safe
// area, so a field that starts left of it (phones with a camera hole) got a negative
// position, and that means "from the right side" there: the field went off the screen
void CPCWindowField::VidInit( void )
{
	CMenuField::VidInit();
	if( px != -1 )
	{
		m_scPos.x = px;
		m_scPos.y = py;
	}
}

// The menu opens the on-screen keyboard only when a field gets the focus. When the
// player closed the keyboard the field still has the focus and the engine still thinks
// that it is open, so another tap did nothing. Setting the text makes the engine show
// it again (older engines don't have this call: text input goes off and on there)
void CPCWindowField::ShowKeyboard( void )
{
	EngFuncs::SetTextInputRect( m_scPos.x, m_scPos.y, m_scSize.w, m_scSize.h );
	if( EngFuncs::textfuncs.pfnSetTextInputBuffer )
		EngFuncs::SetTextInputBuffer( GetBuffer( ));
	else
		UI_EnableTextInput( false );
	UI_EnableTextInput( true );
}

bool CPCWindowField::KeyUp( int key )
{
	if( key == K_MOUSE1 && !( iFlags & ( QMF_GRAYED | QMF_INACTIVE )) && UI_CursorInRect( m_scPos, m_scSize ))
	{
		ShowKeyboard();
		return true;
	}
	return CMenuField::KeyUp( key );
}

void CPCWindowField::Draw( void )
{
	if( !bNoBack )
	{
		CMenuField::Draw();
		return;
	}
	const unsigned int bg = uiInputBgColor, fg = uiInputFgColor;
	uiInputBgColor = uiInputFgColor = PackRGBA( 0, 0, 0, 0 );
	CMenuField::Draw();
	uiInputBgColor = bg;
	uiInputFgColor = fg;
}

void CPCWindowPanel::VidInit( void )
{
	CMenuBaseItem::VidInit();
	m_scPos.x = 0;
	m_scPos.y = 0;
	m_scSize.w = (int)ScreenWidth;
	m_scSize.h = (int)ScreenHeight;
}

void CPCWindowPanel::Draw( void )
{
	if( owner ) owner->DrawAll();
}

bool CPCWindowPanel::KeyDown( int key )
{
	return owner ? owner->PanelKey( key, true ) : false;
}

bool CPCWindowPanel::KeyUp( int key )
{
	return owner ? owner->PanelKey( key, false ) : false;
}

void CPCWindowOverlay::VidInit( void )
{
	CMenuBaseItem::VidInit();
	m_scPos.x = m_scPos.y = 0;
	m_scSize.w = m_scSize.h = 1;
	iFlags |= QMF_INACTIVE;
}

void CPCWindowOverlay::Draw( void )
{
	if( owner ) owner->DrawOverlay();
}

// ---------------------------------------------------------------------------
CPCWindow::CPCWindow( const char *name, const char *title, float dw, float dh ) : CMenuFramework( name )
{
	m_szTitle = title;
	m_dw = dw;
	m_dh = dh;
	m_fScaleRefH = 0.0f;
	k = 1.0f;
	wx = wy = ww = wh = 0;
	m_iNumFields = 0;
	memset( &in, 0, sizeof( in ));
	in.lastClickId = -1;
	m_iActive = 0;
	m_iDragX = m_iDragY = 0;
	m_iDragStartX = m_iDragStartY = 0;
	m_iDropId = -1;
	m_pDropLabels = NULL;
	m_iDropScroll = m_iDropDragY = m_iDropDragScroll = 0;
	m_bDropDragging = m_bDropDragged = false;
	m_iDropCount = m_iDropSel = 0;
	m_iDropHot = -1;
	m_iDropResultId = -1;
	m_iDropResult = -1;
	m_iMsgId = -1;
	m_iMsgPressed = -1;
	m_iNumSaved = 0;
}

void CPCWindow::_Init( void )
{
	PC_SetNoFrame( this );

	m_panel.owner = this;
	m_panel.SetRect( 0, 0, 1024, 768 );
	m_overlay.owner = this;
	m_overlay.SetRect( 0, 0, 1024, 768 );

	InitWindow();

	AddItem( m_panel );
	for( int i = 0; i < m_iNumFields; i++ )
	{
		fields[i].szName = "";
		fields[i].eTextAlignment = QM_LEFT;
		fields[i].px = fields[i].py = fields[i].pw = fields[i].ph = -1;
		AddItem( fields[i] );
	}
	AddItem( m_overlay );
}

void CPCWindow::Layout( void )
{
	float user = PCWin_Scale(); // ui_pc_scale * ui_pc_winscale

	k = ScreenHeight / (( m_fScaleRefH > 0.0f ? m_fScaleRefH : m_dh ) + 140.0f ) * user;
	float kw = ScreenWidth * 0.98f / m_dw;
	float kh = ScreenHeight * 0.98f / m_dh;
	if( k > kw ) k = kw;
	if( k > kh ) k = kh;

	ww = U( m_dw );
	wh = U( m_dh );
	wx = ( (int)ScreenWidth - ww ) / 2 + m_iDragX;
	wy = ( (int)ScreenHeight - wh ) / 2 + m_iDragY;

	// keep the title bar reachable
	int minVisible = U( 60 );
	if( wx > ScreenWidth - minVisible ) wx = (int)ScreenWidth - minVisible;
	if( wx + ww < minVisible ) wx = minVisible - ww;
	if( wy < 0 ) wy = 0;
	if( wy > ScreenHeight - U( 26 )) wy = (int)ScreenHeight - U( 26 );
}

void CPCWindow::_VidInit( void )
{
	Layout();
	PCScheme_Load();
	for( int i = 0; i < m_iNumFields; i++ )
		fields[i].px = -1; // placed again on the next frame
}

void CPCWindow::Show( void )
{
	PCScheme_Load();
	m_iDropId = -1;
	m_iMsgId = -1;
	m_iActive = 0;
	memset( &in, 0, sizeof( in ));
	in.lastClickId = -1;
	BaseClass::Show();
}

bool CPCWindow::KeyDown( int key )
{
	if( OnKey( key, true ))
		return true;

	if( key == K_ESCAPE )
	{
		if( m_iDropId >= 0 ) { m_iDropId = -1; return true; }
		if( m_iMsgId >= 0 ) { int id = m_iMsgId; m_iMsgId = -1; OnMessage( id, -1 ); return true; }
		OnClose();
		return true;
	}
	return BaseClass::KeyDown( key );
}

HFont CPCWindow::Font( void )
{
	return m_fText.GetPx( g_pcScheme.font, U( 12.5f ));
}

HFont CPCWindow::TitleFont( void )
{
	return m_fTitle.GetPx( g_pcScheme.titleFont, U( 13.5f ));
}

// ---------------------------------------------------------------------------
// input
// ---------------------------------------------------------------------------
bool CPCWindow::InRect( int x, int y, int w, int h ) const
{
	return uiStatic.cursorX >= x && uiStatic.cursorX < x + w && uiStatic.cursorY >= y && uiStatic.cursorY < y + h;
}

bool CPCWindow::PressedIn( int x, int y, int w, int h ) const
{
	return in.pressed && in.px >= x && in.px < x + w && in.py >= y && in.py < y + h;
}

bool CPCWindow::ClickedIn( int x, int y, int w, int h ) const
{
	return in.released && in.rx >= x && in.rx < x + w && in.ry >= y && in.ry < y + h
		&& in.px >= x && in.px < x + w && in.py >= y && in.py < y + h;
}

bool CPCWindow::PanelKey( int key, bool down )
{
	if( key == K_MWHEELUP || key == K_MWHEELDOWN )
	{
		if( down ) s_wheel += ( key == K_MWHEELUP ) ? -1 : 1;
		return true;
	}

	if( key != K_MOUSE1 )
		return false;

	if( down )
	{
		in.down = true;
		in.pressed = true;
		in.px = uiStatic.cursorX;
		in.py = uiStatic.cursorY;
	}
	else
	{
		in.down = false;
		in.released = true;
		in.rx = uiStatic.cursorX;
		in.ry = uiStatic.cursorY;
	}
	return true;
}

// ---------------------------------------------------------------------------
// widgets
// ---------------------------------------------------------------------------
bool CPCWindow::Button( int id, float fx, float fy, float fw, float fh, const char *label, bool isDefault, bool enabled )
{
	const pcScheme_t &s = g_pcScheme;
	int x = X( fx ), y = Y( fy ), w = U( fw ), h = U( fh );

	bool active = enabled && !Modal();
	if( active && PressedIn( x, y, w, h )) m_iActive = id;
	bool held = active && m_iActive == id && in.down && InRect( x, y, w, h );

	PC_Box( x, y, w, h, s.bg, held );
	if( isDefault )
		UI_DrawRectangleExt( x - 1, y - 1, w + 2, h + 2, s.borderOuter, 1 );
	PC_Text( Font(), x, y, w, h, label, !enabled ? s.textDisabled : ( held ? s.textBright : s.text ), QM_CENTER );

	if( active && ClickedIn( x, y, w, h ))
	{
		in.released = false; // consumed
		m_iActive = 0;
		EngFuncs::PlayLocalSound( uiStatic.sounds[SND_LAUNCH] );
		return true;
	}
	return false;
}

void CPCWindow::Label( float fx, float fy, const char *str, bool dim, float fw )
{
	const pcScheme_t &s = g_pcScheme;
	PC_Text( Font(), X( fx ), Y( fy ), U( fw ), U( 16 ), str, dim ? s.textDim : s.text, QM_LEFT );
}

void CPCWindow::LabelWrap( float fx, float fy, float fw, float fh, const char *str, bool dim )
{
	const pcScheme_t &s = g_pcScheme;
	HFont f = Font();
	int ch = PC_FontH( f );
	if( ch > 0 )
		UI_DrawString( f, X( fx ), Y( fy ), U( fw ), U( fh ), L( str ), dim ? s.textDim : s.text, ch, QM_TOP | QM_LEFT, ETF_FORCECOL );
}

bool CPCWindow::Check( int id, float fx, float fy, const char *label, bool &value, bool enabled )
{
	const pcScheme_t &s = g_pcScheme;
	int x = X( fx ), y = Y( fy ), box = U( 13 );
	int hitW = U( 22 ) + PC_TextW( Font(), label ), hitH = U( 20 );
	bool active = enabled && !Modal();

	PC_Box( x, y, box, box, s.bgDark, true );
	if( value )
	{
		int t = box / 6 + 1;
		unsigned int c = enabled ? s.accent : s.textDisabled;
		for( int i = 0; i <= box / 4; i++ )
			UI_FillRect( x + box / 5 + i, y + box / 2 + i - t / 2, t, t, c );
		for( int i = 0; i <= box / 2; i++ )
			UI_FillRect( x + box / 5 + box / 4 + i, y + box / 2 + box / 4 - i - t / 2, t, t, c );
	}
	PC_Text( Font(), x + box + U( 7 ), y - U( 2 ), U( 300 ), box + U( 4 ), label, enabled ? s.text : s.textDisabled, QM_LEFT );

	if( active && ClickedIn( x - U( 4 ), y - U( 4 ), hitW, hitH ))
	{
		in.released = false;
		value = !value;
		EngFuncs::PlayLocalSound( uiStatic.sounds[SND_LAUNCH] );
		return true;
	}
	return false;
}

bool CPCWindow::CheckCvar( int id, float x, float y, const char *label, const char *cvar, bool invert )
{
	bool v = EngFuncs::GetCvarFloat( cvar ) != 0.0f;
	if( invert ) v = !v;
	if( Check( id, x, y, label, v ))
	{
		bool w = invert ? !v : v;
		SetCvarValue( cvar, w ? 1.0f : 0.0f );
		return true;
	}
	return false;
}

bool CPCWindow::Slider( int id, float fx, float fy, float fw, const char *label, float &value, float mn, float mx, float step, const char *valueText )
{
	const pcScheme_t &s = g_pcScheme;
	int x = X( fx ), y = Y( fy ), w = U( fw ), h = U( 20 );
	bool active = !Modal();

	if( label )
		PC_Text( Font(), x, y - U( 18 ), w, U( 16 ), label, s.text, QM_LEFT );
	if( valueText )
		PC_Text( Font(), x, y - U( 18 ), w, U( 16 ), valueText, s.textDim, QM_RIGHT );

	// groove + ticks
	int gy = y + h / 2 - U( 2 );
	PC_Box( x, gy, w, U( 4 ) < 3 ? 3 : U( 4 ), s.borderDark, true );
	for( int i = 0; i <= 10; i++ )
		UI_FillRect( x + ( w - 1 ) * i / 10, y + h + U( 1 ), 1, U( 4 ), s.textDim );

	bool changed = false;
	if( active && PressedIn( x - U( 8 ), y - U( 4 ), w + U( 16 ), h + U( 8 )))
		m_iActive = id;
	if( active && m_iActive == id && ( in.down || in.released ))
	{
		float t = (float)( uiStatic.cursorX - x ) / ( w > 0 ? w : 1 );
		if( t < 0 ) t = 0;
		if( t > 1 ) t = 1;
		float v = mn + t * ( mx - mn );
		if( step > 0 ) v = mn + floor(( v - mn ) / step + 0.5f ) * step;
		if( v < mn ) v = mn;
		if( v > mx ) v = mx;
		if( fabs( v - value ) > step * 0.01f )
		{
			value = v;
			changed = true;
		}
		if( in.released ) { m_iActive = 0; in.released = false; }
	}

	float t = ( mx > mn ) ? ( value - mn ) / ( mx - mn ) : 0;
	if( t < 0 ) t = 0;
	if( t > 1 ) t = 1;
	int tw = U( 9 );
	int tx = x + (int)( w * t ) - tw / 2;
	PC_Box( tx, y, tw, h, s.bg, false );
	return changed;
}

bool CPCWindow::SliderCvar( int id, float x, float y, float w, const char *label, const char *cvar, float mn, float mx, float step, int decimals, bool percent )
{
	float v = EngFuncs::GetCvarFloat( cvar );
	char txt[32];
	if( percent )
		snprintf( txt, sizeof( txt ), "%d%%", (int)(( v - mn ) / ( mx - mn ) * 100.0f + 0.5f ));
	else
		snprintf( txt, sizeof( txt ), "%.*f", decimals, v );
	if( Slider( id, x, y, w, label, v, mn, mx, step, txt ))
	{
		char b[32];
		snprintf( b, sizeof( b ), "%.*f", decimals < 2 ? 2 : decimals, v );
		SetCvarString( cvar, b );
		return true;
	}
	return false;
}

bool CPCWindow::Drop( int id, float fx, float fy, float fw, const char *label, const char *const *labels, int count, int &sel )
{
	const pcScheme_t &s = g_pcScheme;
	int x = X( fx ), y = Y( fy ), w = U( fw ), h = U( 22 );

	// result from the popup
	bool changed = false;
	if( m_iDropResultId == id )
	{
		if( m_iDropResult >= 0 && m_iDropResult < count && m_iDropResult != sel )
		{
			sel = m_iDropResult;
			changed = true;
		}
		m_iDropResultId = -1;
	}

	if( label && label[0] )
		PC_Text( Font(), x, y - U( 18 ), U( 300 ), U( 16 ), label, s.text, QM_LEFT );

	PC_Box( x, y, w, h, s.bgDark, true );
	const char *txt = ( sel >= 0 && sel < count ) ? labels[sel] : "";
	PC_Text( Font(), x + U( 6 ), y, w - U( 26 ), h, txt, s.textBright, QM_LEFT );

	int bw = U( 18 );
	PC_Box( x + w - bw - 1, y + 1, bw, h - 2, s.bg, m_iDropId == id );
	int cx = x + w - bw / 2 - 1, cy = y + h / 2, a = U( 3.5f );
	for( int i = 0; i <= a; i++ )
		UI_FillRect( cx - a + i, cy - a / 2 + i, ( a - i ) * 2 + 1, 1, s.text );

	if( !Modal() && ClickedIn( x, y, w, h ))
	{
		in.released = false;
		m_iDropId = id;
		m_iDropCount = count < PCW_MAX_DROP ? count : PCW_MAX_DROP;
		for( int i = 0; i < m_iDropCount; i++ )
			m_dropLabels[i] = labels[i]; // copy: the caller's array may be a local one
		m_pDropLabels = m_dropLabels;
		m_iDropSel = sel;
		m_iDropHot = -1;
		m_dropBox[0] = x; m_dropBox[1] = y; m_dropBox[2] = w; m_dropBox[3] = h;
		// long lists scroll: start with the current choice in the middle
		{
			int vis = DropVisibleRows();
			int sc = sel - vis / 2;
			if( sc > m_iDropCount - vis ) sc = m_iDropCount - vis;
			if( sc < 0 ) sc = 0;
			m_iDropScroll = sc;
			m_bDropDragging = m_bDropDragged = false;
		}
		EngFuncs::PlayLocalSound( uiStatic.sounds[SND_LAUNCH] );
	}
	return changed;
}

bool CPCWindow::DropCvar( int id, float x, float y, float w, const char *label, const char *const *labels, const char *const *values, int count, const char *cvar )
{
	const char *cur = EngFuncs::GetCvarString( cvar );
	int sel = -1;
	for( int i = 0; i < count; i++ )
	{
		if( !stricmp( cur, values[i] )) { sel = i; break; }
		if( atof( cur ) != 0.0f && fabs( atof( cur ) - atof( values[i] )) < 0.001 ) { sel = i; break; }
	}
	int old = sel;
	if( Drop( id, x, y, w, label, labels, count, sel ) && sel != old && sel >= 0 )
	{
		SetCvarString( cvar, values[sel] );
		return true;
	}
	return false;
}

int CPCWindow::Tabs( float fx, float fy, const char *const *names, int count, int current )
{
	const pcScheme_t &s = g_pcScheme;
	int x = X( fx );
	int result = current;

	// many tabs: shrink the side padding so the row stays inside the window
	int pad = U( 24 ), textSum = 0;
	for( int i = 0; i < count; i++ )
		textSum += PC_TextW( Font(), names[i] ) + U( 2 );
	int avail = wx + ww - x - U( 10 );
	if( count > 0 && textSum + pad * count > avail )
	{
		pad = ( avail - textSum ) / count;
		if( pad < U( 6 )) pad = U( 6 );
	}

	for( int i = 0; i < count; i++ )
	{
		int tw = PC_TextW( Font(), names[i] ) + pad;
		int ty = Y( fy ), th = U( 25 );
		bool on = ( i == current );
		int y = ty, h = th;
		if( !on ) { y += U( 2 ); h -= U( 2 ); }
		UI_FillRect( x, y, tw, h + ( on ? 1 : 0 ), on ? s.bg : s.bgDark );
		int t = (int)( k * 0.9f ); if( t < 1 ) t = 1;
		UI_FillRect( x, y, tw, t, s.borderLight );
		UI_FillRect( x, y, t, h, s.borderLight );
		UI_FillRect( x + tw - t, y, t, h, s.borderDark );
		PC_Text( Font(), x, y, tw, h, names[i], on ? s.textBright : s.textDim, QM_CENTER );

		if( !Modal() && ClickedIn( x, ty, tw, th ) && i != current )
		{
			in.released = false;
			result = i;
			EngFuncs::PlayLocalSound( uiStatic.sounds[SND_LAUNCH] );
		}
		x += tw + U( 2 );
	}
	return result;
}

void CPCWindow::Group( float x, float y, float w, float h )
{
	PC_Bevel( X( x ), Y( y ), U( w ), U( h ), true );
}

int CPCWindow::List( int id, float fx, float fy, float fw, float fh, int rows, float frh, int selected, pcListState_t &st, bool &doubleClick )
{
	const pcScheme_t &s = g_pcScheme;
	int x = X( fx ), y = Y( fy ), w = U( fw ), h = U( fh ), rh = U( frh );
	int sbw = U( 16 );
	doubleClick = false;

	PC_Box( x, y, w, h, s.bgDark, true );

	int total = rows * rh;
	float maxScroll = total - h + 2 > 0 ? total - h + 2 : 0;

	bool active = !Modal();
	int clicked = -1;

	if( active && InRect( x, y, w, h ) && s_wheel )
	{
		st.scroll += s_wheel * rh * 3;
		s_wheel = 0;
	}

	if( active && PressedIn( x, y, w, h ))
	{
		st.down = true;
		st.moved = false;
		st.downY = in.py;
		st.downScroll = st.scroll;
		m_iActive = PCW_ID_LIST - id;
	}
	if( st.down && m_iActive == PCW_ID_LIST - id )
	{
		int dy = uiStatic.cursorY - st.downY;
		if( abs( dy ) > U( 6 )) st.moved = true;
		if( st.moved ) st.scroll = st.downScroll - dy;
		if( in.released || !in.down )
		{
			if( !st.moved && in.released && in.rx < x + w - sbw )
			{
				int r = (int)(( in.ry - y - 1 + st.scroll ) / rh );
				if( r >= 0 && r < rows )
				{
					clicked = r;
					float now = uiStatic.realTime / 1000.0f;
					if( in.lastClickId == r && now - in.lastClickTime < 0.4f )
						doubleClick = true;
					in.lastClickId = r;
					in.lastClickTime = now;
					EngFuncs::PlayLocalSound( uiStatic.sounds[SND_MOVE] );
				}
			}
			st.down = false;
			m_iActive = 0;
			if( in.released ) in.released = false;
		}
	}

	if( st.scroll > maxScroll ) st.scroll = maxScroll;
	if( st.scroll < 0 ) st.scroll = 0;

	EngFuncs::PIC_EnableScissor( x + 1, y + 1, w - sbw - 2, h - 2 );
	int first = (int)( st.scroll / rh );
	for( int i = first; i < rows; i++ )
	{
		int ry = y + 1 + i * rh - (int)st.scroll;
		if( ry > y + h ) break;
		if( i == selected )
			UI_FillRect( x + 1, ry, w - sbw - 2, rh, s.selBg );
		DrawListRow( id, i, x + 1, ry, w - sbw - 2, rh, i == selected );
	}
	EngFuncs::PIC_DisableScissor();

	int sx = x + w - sbw - 1;
	UI_FillRect( sx, y + 1, sbw, h - 2, s.bg );
	UI_FillRect( sx, y + 1, 1, h - 2, s.borderDark );
	if( total > h && maxScroll > 0 )
	{
		int th = (int)( (float)h * h / total );
		if( th < U( 20 )) th = U( 20 );
		int ty = y + 1 + (int)(( h - 2 - th ) * ( st.scroll / maxScroll ));
		PC_Box( sx + 1, ty, sbw - 2, th, s.bg, false );
	}
	return clicked;
}

void CPCWindow::Field( int index, float fx, float fy, float fw, float fh )
{
	if( index < 0 || index >= m_iNumFields )
		return;
	const pcScheme_t &s = g_pcScheme;
	int x = X( fx ), y = Y( fy ), w = U( fw ), h = U( fh );
	PC_Box( x, y, w, h, s.bgDark, true );

	CPCWindowField &f = fields[index];
	int ix = x + U( 5 ), iw = w - U( 8 );
	if( f.px != ix || f.py != y || f.pw != iw || f.ph != h )
	{
		f.Place( pos.Scale(), ix, y, iw, h, Font() );
		f.VidInit();
	}
	m_bFieldUsed[index] = true;
	if( Modal() ) f.iFlags |= QMF_INACTIVE;
	else f.iFlags &= ~QMF_INACTIVE;
}

// ---------------------------------------------------------------------------
// cvars
// ---------------------------------------------------------------------------
void CPCWindow::SetCvarString( const char *cvar, const char *value )
{
	bool known = false;
	for( int i = 0; i < m_iNumSaved; i++ )
		if( !stricmp( m_saved[i].cvar, cvar )) { known = true; break; }
	if( !known && m_iNumSaved < PCW_MAX_SAVED )
	{
		Q_strncpy( m_saved[m_iNumSaved].cvar, cvar, sizeof( m_saved[0].cvar ));
		Q_strncpy( m_saved[m_iNumSaved].value, EngFuncs::GetCvarString( cvar ), sizeof( m_saved[0].value ));
		m_iNumSaved++;
	}
	EngFuncs::CvarSetString( cvar, value );
}

void CPCWindow::SetCvarValue( const char *cvar, float value )
{
	char b[32];
	if( value == (int)value ) snprintf( b, sizeof( b ), "%d", (int)value );
	else snprintf( b, sizeof( b ), "%g", value );
	SetCvarString( cvar, b );
}

void CPCWindow::RestoreCvars( void )
{
	for( int i = m_iNumSaved - 1; i >= 0; i-- )
		EngFuncs::CvarSetString( m_saved[i].cvar, m_saved[i].value );
	m_iNumSaved = 0;
}

// ---------------------------------------------------------------------------
// message box
// ---------------------------------------------------------------------------
void CPCWindow::Message( int id, const char *title, const char *text, const char *b1, const char *b2 )
{
	m_iMsgId = id;
	Q_strncpy( m_szMsgTitle, title ? title : "", sizeof( m_szMsgTitle ));
	Q_strncpy( m_szMsgText, text ? text : "", sizeof( m_szMsgText ));
	Q_strncpy( m_szMsgBtn[0], b1 ? b1 : "OK", sizeof( m_szMsgBtn[0] ));
	Q_strncpy( m_szMsgBtn[1], b2 ? b2 : "", sizeof( m_szMsgBtn[1] ));
	m_iMsgPressed = -1;
	in.released = false;
}

void CPCWindow::MsgRects( int win[4], int b[2][4] ) const
{
	int w = U( 360 ), h = U( 130 );
	win[0] = wx + ( ww - w ) / 2;
	win[1] = wy + ( wh - h ) / 2;
	win[2] = w; win[3] = h;
	int bw = U( 80 ), bh = U( 24 );
	int by = win[1] + h - U( 10 ) - bh;
	b[1][0] = win[0] + w - U( 10 ) - bw; b[1][1] = by; b[1][2] = bw; b[1][3] = bh;
	if( m_szMsgBtn[1][0] )
	{
		b[0][0] = b[1][0] - U( 6 ) - bw; b[0][1] = by; b[0][2] = bw; b[0][3] = bh;
	}
	else
	{
		b[0][0] = b[1][0]; b[0][1] = by; b[0][2] = bw; b[0][3] = bh;
		b[1][2] = 0;
	}
}

// ---------------------------------------------------------------------------
// frame
// ---------------------------------------------------------------------------
void CPCWindow::DrawAll( void )
{
	PCScheme_Load();
	const pcScheme_t &s = g_pcScheme;

	// window drag by the title bar
	if( m_iActive == PCW_ID_DRAG )
	{
		m_iDragX = m_iDragStartX + ( uiStatic.cursorX - in.px );
		m_iDragY = m_iDragStartY + ( uiStatic.cursorY - in.py );
		if( !in.down ) m_iActive = 0;
	}

	Layout();

	for( int i = 0; i < m_iNumFields; i++ )
		m_bFieldUsed[i] = false; // DrawContents marks the used ones

	// [cs16-touchmenu] full screen part under the window (touch button editor)
	DrawBehind();
	if( HideWindow( ))
	{
		for( int i = 0; i < m_iNumFields; i++ )
			if( fields[i].IsVisible( )) fields[i].SetVisibility( false );
		return;
	}

	// [cs16-console] window with its own frame: no title bar, close button and drag
	if( DrawFrame( ))
	{
		DrawContents();
		for( int i = 0; i < m_iNumFields; i++ )
			if( fields[i].IsVisible() != m_bFieldUsed[i] )
				fields[i].SetVisibility( m_bFieldUsed[i] );
		return;
	}

	PC_Window( wx, wy, ww, wh, m_szTitle, TitleFont(), U( 26 ));

	// close button
	int cx = X( m_dw - 24 ), cy = Y( 5 ), cs = U( 16 );
	bool closeHeld = m_iActive == PCW_ID_CLOSE && in.down && InRect( cx, cy, cs, cs );
	PC_Box( cx, cy, cs, cs, s.bg, closeHeld );
	{
		int c = cs / 4, t = U( 1.4f ) < 1 ? 1 : U( 1.4f );
		for( int i = c; i < cs - c; i++ )
		{
			UI_FillRect( cx + i, cy + i, t, t, s.text );
			UI_FillRect( cx + cs - 1 - i, cy + i, t, t, s.text );
		}
	}

	if( !Modal() )
	{
		if( PressedIn( cx, cy, cs, cs )) m_iActive = PCW_ID_CLOSE;
		else if( PressedIn( wx, wy, ww, U( 26 )))
		{
			m_iActive = PCW_ID_DRAG;
			m_iDragStartX = m_iDragX;
			m_iDragStartY = m_iDragY;
		}
	}

	bool closeClicked = !Modal() && m_iActive == PCW_ID_CLOSE && ClickedIn( cx, cy, cs, cs );
	if( in.released && m_iActive == PCW_ID_CLOSE ) m_iActive = 0;

	DrawContents();

	for( int i = 0; i < m_iNumFields; i++ )
	{
		if( fields[i].IsVisible() != m_bFieldUsed[i] )
			fields[i].SetVisibility( m_bFieldUsed[i] );
	}

	if( closeClicked )
	{
		in.released = false;
		EngFuncs::PlayLocalSound( uiStatic.sounds[SND_LAUNCH] );
		OnClose();
	}
}

int CPCWindow::DropVisibleRows( void ) const
{
	int rh = U( 20 );
	int fit = rh > 0 ? ( (int)ScreenHeight - U( 8 ) - 2 ) / rh : m_iDropCount;
	if( fit < 3 ) fit = 3;
	return m_iDropCount < fit ? m_iDropCount : fit;
}

void CPCWindow::DropListRect( int r[4] ) const
{
	int rh = U( 20 );
	r[0] = m_dropBox[0];
	r[2] = m_dropBox[2];
	r[3] = DropVisibleRows() * rh + 2;
	r[1] = m_dropBox[1] + m_dropBox[3];
	if( r[1] + r[3] > ScreenHeight - U( 4 ))
		r[1] = m_dropBox[1] - r[3];
	if( r[1] < 0 )
	{
		// fits neither below nor above the box: as high as needed, inside the screen
		r[1] = (int)ScreenHeight - U( 4 ) - r[3];
		if( r[1] < 0 ) r[1] = 0;
	}
}

void CPCWindow::DrawOverlay( void )
{
	const pcScheme_t &s = g_pcScheme;
	HFont f = Font();

	if( m_iDropId >= 0 )
	{
		int r[4];
		DropListRect( r );
		int rh = U( 20 );
		UI_FillRect( r[0] - 1, r[1] - 1, r[2] + 2, r[3] + 2, s.borderOuter );
		PC_Box( r[0], r[1], r[2], r[3], s.bg, false );

		const int vis = DropVisibleRows();
		const int maxScroll = m_iDropCount - vis > 0 ? m_iDropCount - vis : 0;

		// scrolling: drag with the finger / mouse, or the mouse wheel
		if( maxScroll > 0 )
		{
			if( in.pressed && InRect( r[0], r[1], r[2], r[3] ))
			{
				m_bDropDragging = true;
				m_bDropDragged = false;
				m_iDropDragY = uiStatic.cursorY;
				m_iDropDragScroll = m_iDropScroll;
			}
			if( m_bDropDragging && in.down )
			{
				int dy = uiStatic.cursorY - m_iDropDragY;
				if( dy > U( 6 ) || dy < -U( 6 ))
					m_bDropDragged = true;
				if( m_bDropDragged && rh > 0 )
					m_iDropScroll = m_iDropDragScroll - dy / rh;
			}
			if( s_wheel && InRect( r[0], r[1], r[2], r[3] ))
			{
				m_iDropScroll += s_wheel * 3;
				s_wheel = 0;
			}
			if( m_iDropScroll > maxScroll ) m_iDropScroll = maxScroll;
			if( m_iDropScroll < 0 ) m_iDropScroll = 0;
		}
		else m_iDropScroll = 0;

		if( in.down && !m_bDropDragged && InRect( r[0], r[1], r[2], r[3] ))
			m_iDropHot = m_iDropScroll + ( uiStatic.cursorY - r[1] - 1 ) / rh;
		else if( m_bDropDragged )
			m_iDropHot = -1;

		for( int row = 0; row < vis; row++ )
		{
			int i = m_iDropScroll + row;
			if( i >= m_iDropCount ) break;
			int y = r[1] + 1 + row * rh;
			bool hot = ( i == m_iDropHot ) || ( m_iDropHot < 0 && i == m_iDropSel );
			if( hot ) UI_FillRect( r[0] + 1, y, r[2] - 2, rh, s.selBg );
			PC_Text( f, r[0] + U( 6 ), y, r[2] - U( 14 ), rh, m_pDropLabels[i], hot ? s.selText : s.text, QM_LEFT );
		}

		// scroll bar
		if( maxScroll > 0 )
		{
			int th = r[3] - 2, bh = th * vis / m_iDropCount;
			if( bh < U( 12 )) bh = U( 12 );
			int by = r[1] + 1 + ( th - bh ) * m_iDropScroll / maxScroll;
			UI_FillRect( r[0] + r[2] - U( 5 ), r[1] + 1, U( 4 ), th, s.bgDark );
			UI_FillRect( r[0] + r[2] - U( 5 ), by, U( 4 ), bh, s.text );
		}

		if( in.released )
		{
			bool inside = in.rx >= r[0] && in.rx < r[0] + r[2] && in.ry >= r[1] && in.ry < r[1] + r[3];
			if( m_bDropDragged )
			{
				// a scroll, not a choice: keep the list open
				m_bDropDragging = m_bDropDragged = false;
				in.released = false;
			}
			else
			{
				if( inside )
				{
					int i = m_iDropScroll + ( in.ry - r[1] - 1 ) / rh;
					if( i >= 0 && i < m_iDropCount )
					{
						m_iDropResultId = m_iDropId;
						m_iDropResult = i;
						EngFuncs::PlayLocalSound( uiStatic.sounds[SND_LAUNCH] );
					}
				}
				m_bDropDragging = false;
				m_iDropId = -1;
				in.released = false;
			}
		}
	}

	if( m_iMsgId >= 0 )
	{
		UI_FillRect( 0, 0, (int)ScreenWidth, (int)ScreenHeight, PackRGBA( 0, 0, 0, 90 ));
		int win[4], b[2][4];
		MsgRects( win, b );
		PC_Window( win[0], win[1], win[2], win[3], m_szMsgTitle, TitleFont(), U( 26 ));
		int ch = PC_FontH( f );
		if( ch > 0 )
			UI_DrawString( f, win[0] + U( 14 ), win[1] + U( 34 ), win[2] - U( 28 ), U( 60 ), L( m_szMsgText ), s.text, ch, QM_TOP | QM_LEFT, ETF_FORCECOL );

		for( int i = 0; i < 2; i++ )
		{
			if( b[i][2] <= 0 ) continue;
			bool held = in.down && m_iMsgPressed == i && InRect( b[i][0], b[i][1], b[i][2], b[i][3] );
			PC_Box( b[i][0], b[i][1], b[i][2], b[i][3], s.bg, held );
			if( i == 0 )
				UI_DrawRectangleExt( b[i][0] - 1, b[i][1] - 1, b[i][2] + 2, b[i][3] + 2, s.borderOuter, 1 );
			PC_Text( f, b[i][0], b[i][1], b[i][2], b[i][3], m_szMsgBtn[i], s.text, QM_CENTER );
			if( PressedIn( b[i][0], b[i][1], b[i][2], b[i][3] )) m_iMsgPressed = i;
		}
		if( in.released )
		{
			for( int i = 0; i < 2; i++ )
			{
				if( b[i][2] > 0 && m_iMsgPressed == i && ClickedIn( b[i][0], b[i][1], b[i][2], b[i][3] ))
				{
					int id = m_iMsgId;
					m_iMsgId = -1;
					EngFuncs::PlayLocalSound( uiStatic.sounds[SND_LAUNCH] );
					OnMessage( id, i );
					break;
				}
			}
			m_iMsgPressed = -1;
		}
	}

	// events are used up at the end of the frame
	in.pressed = false;
	in.released = false;
	s_wheel = 0;
}
