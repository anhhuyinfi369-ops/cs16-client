/*
PCQuickMenu.cpp -- [cs16-quickmenu] quick menu for the match (console: ui_quickmenu)

One window over the running game:
  left    1 change team, 2 bot menu, 3 command menu, 4 edit touch buttons, 5 crosshair, 6 iron sight,
          7 second page: bullet tracers (cl_tracer...) and smoke of the barrel (cl_muzzle_smoke...),
          8 small window for the HUD: score board, health + armor, ammo (cl_dll/zscore_hud.cpp), YOU WIN (zskill_hud.cpp)
          9 small window for the picture: sharper map textures, 4:3 / 16:9 (cl_dll/mapdetail.cpp)
  middle  sliders: sensitivity, map light, gamma, sound effects, music, time of dropped guns
  right   switches: aim assist, gyroscope, noclip, gun sway, ragdoll, dropped guns disappear,
          sniper rifles: hold the fire button to aim, let go to fire (cl_sniper_hold)
  bottom  main menu, quit the game at once, back to the match
Everything works at once, there is no OK / Cancel.
Look: black see-through window, white texts and bars (QM_ colors below), not the green scheme.

Opened by the touch button "quickmenu" (UI_PCTouch_Frame in PCTouchEditor.cpp adds it once),
by "Quick menu" in the main menu during a match, or by a key: bind <key> ui_quickmenu

ui_quickmenu_btn   1 = the touch button was added already (0 = add it again)
ui_quick_bob       cl_bob (the usual bob) that comes back when "gun sway" is switched off
ui_quick_guntime   seconds that come back when "dropped guns disappear" is switched on
_cl_noclip         written by the client (hud_update.cpp): 1 = flying, 0 = walking, -1 = not alive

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

void UI_QuickMenu( void );

#define QM_GUN_FOREVER 99999.0f // mp_phys_lifetime: the gun stays until the next round
#define QM_NUM_KEYS 9
#define QM_KEY_SHOTS 6 // the key of the second page
#define QM_KEY_HUD 7   // the key of the HUD window
#define QM_KEY_PIC 8   // the key of the picture window
#define QM_ID_DRAG -100 // PCW_ID_DRAG of PCWindow.cpp: CPCWindow::DrawAll moves the window
#define QM_ID_CLOSE 34

// colors: the last number is how solid it is, 0 = invisible, 255 = solid
#define QM_BACK   PackRGBA( 0, 0, 0, 165 )       // window
#define QM_KEY    PackRGBA( 255, 255, 255, 22 )  // button
#define QM_HELD   PackRGBA( 255, 255, 255, 90 )  // button under the finger
#define QM_GROOVE PackRGBA( 255, 255, 255, 55 )  // empty part of a bar, switch that is off
#define QM_LINE   PackRGBA( 255, 255, 255, 80 )  // borders
#define QM_WHITE  PackRGBA( 255, 255, 255, 255 )
#define QM_HINT   PackRGBA( 255, 255, 255, 190 )
#define QM_OFF    PackRGBA( 255, 255, 255, 100 ) // text of a switch that cannot be used
#define QM_BLACK  PackRGBA( 0, 0, 0, 255 )

static const struct { const char *label, *pic; } s_keys[QM_NUM_KEYS] =
{
	{ "Change team", "touch/gfx/change_team.png" },
	{ "Bot menu", "touch/gfx/botmenu.png" },
	{ "Command menu", "touch/gfx/cmdmenu.png" },
	{ "Edit touch buttons", "touch/gfx/settings.png" },
	{ "Crosshair", "touch/gfx/attack2.png" },
	{ "Adjust iron sight", "touch/ads/ads.png" },
	{ "Tracers and smoke", "touch/gfx/tracer.png" },
	{ "Adjust the HUD", "touch/gfx/hud_edit.png" },
	{ "Picture and textures", "touch/gfx/picture.png" },
};

enum { QS_SENS = 40, QS_LIGHT, QS_GAMMA, QS_SOUND, QS_MUSIC, QS_GUNS, QS_TR_ALPHA, QS_TR_WIDTH, QS_TR_LENGTH, QS_SM_SIZE, QS_SM_ALPHA, QS_SM_TIME, QS_HUD_SIZE, QS_HUD_X, QS_HUD_Y, QS_HUD_ALPHA };
enum { QA_NONE = -1, QA_MAIN = QM_NUM_KEYS, QA_QUIT, QA_BACK, QA_CLOSE }; // after the keys 0..5, see Run

// the parts of the HUD that can be changed, and their usual places
static const struct { const char *label, *scale, *x, *y, *alpha; float defX, defY, defSize; } s_hud[] =
{
	{ "Score board", "hud_zscore_scale", "hud_zscore_x", "hud_zscore_y", "hud_zscore_alpha", 0.5f, 0.0f, 1 },
	{ "Health and armor", "hud_zvital_hp_scale", "hud_zvital_hp_x", "hud_zvital_hp_y", "hud_zvital_hp_alpha", 0.01f, 0.985f, 1 },
	{ "Ammo count", "hud_zvital_ammo_scale", "hud_zvital_ammo_x", "hud_zvital_ammo_y", "hud_zvital_ammo_alpha", 0.99f, 0.985f, 1 },
	{ "Win banner", "hud_zresult_size", "hud_zresult_x", "hud_zresult_y", "hud_zresult_alpha", 0.5f, 0.31f, 0.7f },
};
#define QM_HUD_PARTS 4
#define QM_HUD_WIN 3 // YOU WIN

// its window: small, so the parts of the HUD around it can be seen
#define QH_X 120.0f
#define QH_Y 56.0f
#define QH_W 520.0f
#define QH_H 278.0f
#define QP_H 176.0f // the picture window

static float QM_Cvar( const char *name, float def )
{
	const char *s = EngFuncs::GetCvarString( name );
	return s && s[0] ? (float)atof( s ) : def;
}

static void QM_Set( const char *name, float v )
{
	char b[32];
	snprintf( b, sizeof( b ), "%g", floorf( v * 1000.0f + 0.5f ) / 1000.0f );
	EngFuncs::CvarSetString( name, b );
}

class CMenuPCQuick : public CPCWindow
{
public:
	CMenuPCQuick() : CPCWindow( "CMenuPCQuick", "Quick menu", 760, 400 )
	{
		m_iShade = -1;
		m_bPics = false;
		m_bCheats = false;
		m_bShots = m_bHud = m_bPicture = false;
		m_iHud = 0;
		m_flBarX = 228;
		for( int i = 0; i < QM_HUD_PARTS; i++ )
			m_flSeen[i] = 1;
		m_iFlyTime = 0;
		memset( m_hPics, 0, sizeof( m_hPics ));
	}

	void Show() override;
	void Hide() override;
	void DrawContents( void ) override;
	bool DrawFrame( void ) override;
	bool OnKey( int key, bool down ) override;

private:
	void Layout( void ) override;
	void Run( int key );
	void Frame( void );
	int Contents( void );
	bool Button( int id, float x, float y, float w, float h, const char *label, bool isDefault = false, bool enabled = true );
	void Game( const char *cmd ); // closes the menu, then runs the command in the match
	bool Key( int i, float x, float y, float w, float h );
	void Bar( int id, int row, const char *label, const char *cvar, float def, float mn, float mx, float step, int decimals, bool percent );
	void DrawBar( int id, float y, const char *label, const char *cvar, float def, float mn, float mx, float step, int decimals, bool percent );
	bool Switch( int id, int row, const char *label, bool on, bool enabled = true );
	bool SwitchAt( int id, float fx, float fy, float fw, const char *label, bool on, bool enabled = true );
	void Sliders( int only );
	void HudOpen( void );
	void HudSliders( int only );
	int Hud( void );
	int Picture( void );
	void DragTitle( void );
	void Settings( void );
	void Shots( void );
	bool Cell( int id, float x, float y, float w, const char *label, bool on );
	void Sway( bool on );
	void Light( bool hold );

	int m_iShade;         // ui_ingame_shade while the light is changed, -1 = not touched
	bool m_bCheats;       // sv_cheats was switched on by the noclip switch
	bool m_bShots;        // second page: tracers and smoke
	bool m_bHud;          // small window for the HUD
	bool m_bPicture;      // small window for the picture
	int m_iHud;           // the part of it, s_hud
	float m_flSeen[QM_HUD_PARTS]; // opacity that comes back when the part is shown again
	float m_flBarX;       // left edge of the sliders
	int m_iFlyTime;       // when the noclip switch was used
	bool m_bPics;
	HIMAGE m_hPics[QM_NUM_KEYS];
};

// the added gun sway: walking bob and lag when turning
static bool SwayOn( void )
{
	return QM_Cvar( "cl_vm_bob", 1 ) != 0 || QM_Cvar( "cl_vm_sway", 1 ) != 0;
}

// on: the added sway with cl_bob 0, off: only the usual bob of the game (cl_bob as it was)
void CMenuPCQuick::Sway( bool on )
{
	const float bob = QM_Cvar( "cl_bob", 0.01f );
	if( bob != 0 ) QM_Set( "ui_quick_bob", bob );
	else if( QM_Cvar( "ui_quick_bob", 0 ) == 0 ) QM_Set( "ui_quick_bob", 0.01f );
	QM_Set( "cl_vm_bob", on );
	QM_Set( "cl_vm_sway", on );
	QM_Set( "cl_bob", on ? 0 : QM_Cvar( "ui_quick_bob", 0.01f ));
}

void CMenuPCQuick::Show( void )
{
	if( !m_bPics ) // once: looking for a missing file is slow
	{
		m_bPics = true;
		for( int i = 0; i < QM_NUM_KEYS; i++ )
			m_hPics[i] = EngFuncs::FileExists( s_keys[i].pic ) ? EngFuncs::PIC_Load( s_keys[i].pic ) : 0;
	}
	m_iDragX = m_iDragY = 0;
	m_bShots = m_bHud = m_bPicture = false;

	// the sway and the usual bob (cl_bob) must not be added up
	const bool first = !EngFuncs::GetCvarString( "ui_quick_bob" )[0];
	if( SwayOn( ))
	{
		if( first || QM_Cvar( "cl_bob", 0 ) != 0 ) Sway( true );
	}
	else if( first && QM_Cvar( "cl_bob", 0 ) == 0 ) Sway( false ); // the first version of this menu left it at 0
	CPCWindow::Show();
}

void CMenuPCQuick::Hide( void )
{
	Light( false );
	EngFuncs::ClientCmd( false, "host_writeconfig\n" );
	CPCWindow::Hide();
}

// larger than the other windows: it is used with the thumbs in the middle of a match
void CMenuPCQuick::Layout( void )
{
	k = ScreenHeight / ( m_dh + 36.0f ) * PCWin_Scale();
	const float kw = ScreenWidth * 0.98f / m_dw, kh = ScreenHeight * 0.98f / m_dh;
	if( k > kw ) k = kw;
	if( k > kh ) k = kh;
	ww = U( m_dw );
	wh = U( m_dh );
	wx = ( (int)ScreenWidth - ww ) / 2 + m_iDragX;
	wy = ( (int)ScreenHeight - wh ) / 2 + m_iDragY;
	if( m_bPicture || ( m_bHud && m_iHud == QM_HUD_WIN )) wy += U( 70 ); // lower: the map or YOU WIN is above it
	if( wx > ScreenWidth - U( 60 )) wx = (int)ScreenWidth - U( 60 );
	if( wx + ww < U( 60 )) wx = U( 60 ) - ww;
	if( wy > ScreenHeight - U( 26 )) wy = (int)ScreenHeight - U( 26 );
	if( wy < 0 ) wy = 0;
}

// the dark shade over the game is taken away while the light is changed
void CMenuPCQuick::Light( bool hold )
{
	if( hold && m_iShade < 0 )
	{
		m_iShade = (int)QM_Cvar( "ui_ingame_shade", 70 );
		EngFuncs::CvarSetString( "ui_ingame_shade", "0" );
	}
	else if( !hold && m_iShade >= 0 )
	{
		QM_Set( "ui_ingame_shade", (float)m_iShade );
		m_iShade = -1;
	}
}

void CMenuPCQuick::Game( const char *cmd )
{
	Hide();
	UI_CloseMenu();
	EngFuncs::ClientCmd( false, cmd );
}

void CMenuPCQuick::Run( int key )
{
	switch( key )
	{
	case 0: Game( "chooseteam\n" ); break;
	case 1: Game( "exec touch/bots/bots.cfg\n" ); break; // opens the YaPB menu itself when YaPB runs
	case 2: Game( "exec touch/cmd/cmd.cfg\n" ); break;
	case 3: Game( "touch_enableedit\n" ); break; // editor of the engine, over the match
	case 4: UI_Crosshair_Menu(); break;
	case 5: Game( "ads_tune 1\n" ); break;
	case QM_KEY_SHOTS: m_bShots = !m_bShots; m_bHud = false; break;
	case QM_KEY_PIC: m_bPicture = !m_bPicture; m_bHud = false; break;
	case QM_KEY_HUD: HudOpen(); break;
	case QA_MAIN: Hide(); UI_Main_Menu(); break;
	case QA_BACK: Hide(); UI_CloseMenu(); break;
	case QA_CLOSE: OnClose(); break;
	case QA_QUIT:
		EngFuncs::ClientCmd( true, "host_writeconfig\n" );
		EngFuncs::ClientCmd( false, "quit \"quick menu\"\n" );
		break;
	}
}

bool CMenuPCQuick::OnKey( int key, bool down )
{
	if( key < '1' || key >= '1' + QM_NUM_KEYS || Modal( ))
		return false;
	if( down ) Run( key - '1' );
	return true;
}

// a button lights up under the finger
bool CMenuPCQuick::Button( int id, float fx, float fy, float fw, float fh, const char *label, bool isDefault, bool enabled )
{
	const int x = X( fx ), y = Y( fy ), w = U( fw ), h = U( fh );
	const bool held = enabled && !Modal() && in.down && InRect( x, y, w, h ) && ( m_iActive == id || PressedIn( x, y, w, h ));
	g_pcScheme.bg = held ? QM_HELD : QM_KEY;
	const bool hit = CPCWindow::Button( id, fx, fy, fw, fh, label, isDefault, enabled );
	g_pcScheme.bg = QM_KEY;
	return hit;
}

bool CMenuPCQuick::Key( int i, float x, float y, float w, float h )
{
	const bool hit = Button( 10 + i, x, y, w, h, "" );
	char t[96];
	snprintf( t, sizeof( t ), "%d. %s", i + 1, L( i == QM_KEY_SHOTS && m_bShots ? "Back" : s_keys[i].label ));
	const int p = U( h - 10 );
	if( m_hPics[i] )
	{
		EngFuncs::PIC_Set( m_hPics[i], 255, 255, 255, 255 );
		EngFuncs::PIC_DrawTrans( X( x + 6 ), Y( y + 5 ), p, p );
	}
	PC_Text( Font(), X( x + 12 ) + p, Y( y ), U( w - 16 ) - p, U( h ), t, g_pcScheme.textBright, QM_LEFT );
	return hit;
}

// label and value, below: - groove +
void CMenuPCQuick::DrawBar( int id, float fy, const char *label, const char *cvar, float def, float mn, float mx, float step, int decimals, bool percent )
{
	const pcScheme_t &s = g_pcScheme;
	const float fx = m_flBarX, fw = 292, bw = 30, bh = 26;
	const bool guns = id == QS_GUNS;
	float v = QM_Cvar( cvar, def );
	const float real = v;
	const bool forever = guns && v >= QM_GUN_FOREVER;

	PC_Text( Font(), X( fx ), Y( fy ), U( fw ), U( 16 ), label, s.text, QM_LEFT );

	// a value outside of the slider (console) stays as it is until the slider is used
	if( v > mx ) v = mx;
	if( v < mn ) v = mn;
	float nv = v;
	bool used = false;
	const float gy = fy + 18;
	if( Button( id * 10, fx, gy, bw, bh, "-" )) { nv = v - step; used = true; }
	if( Button( id * 10 + 1, fx + fw - bw, gy, bw, bh, "+" )) { nv = v + step; used = true; }

	// half a thumb free on both sides, so the value is under the finger
	const int tw = U( 14 ), x = X( fx + bw + 6 ) + tw / 2, w = U( fw - bw * 2 - 12 ) - tw, y = Y( gy ), h = U( bh );
	PC_Box( x - tw / 2, y + h / 2 - U( 3 ), w + tw, U( 6 ), s.bgDark, true );
	if( !Modal() && PressedIn( x - tw, y - U( 3 ), w + tw * 2, h + U( 6 )))
		m_iActive = id;
	const bool held = !Modal() && m_iActive == id;
	if( held && ( in.down || in.released ))
	{
		float f = (float)( uiStatic.cursorX - x ) / ( w > 0 ? w : 1 );
		if( f < 0 ) f = 0;
		if( f > 1 ) f = 1;
		nv = mn + floorf( f * ( mx - mn ) / step + 0.5f ) * step;
		used = true;
	}
	if( nv < mn ) nv = mn;
	if( nv > mx ) nv = mx;
	float f = ( nv - mn ) / ( mx - mn );
	UI_FillRect( x - tw / 2 + 1, y + h / 2 - U( 3 ) + 1, (int)( w * f ), U( 6 ) - 2, s.selBg );
	UI_FillRect( x - tw / 2 + (int)( w * f ), y, tw, h, QM_WHITE );
	const bool changed = used && fabsf( nv - real ) > step * 0.01f;
	if( changed )
		QM_Set( cvar, nv );

	// the real value is shown, also one outside of the slider
	const float now = changed ? nv : real;
	const bool stays = forever && !changed;
	char t[64];
	if( stays ) Q_strncpy( t, L( "Until the next round" ), sizeof( t ));
	else if( guns && now < 0 ) Q_strncpy( t, L( "Default" ), sizeof( t ));
	else if( guns && now == 0 ) Q_strncpy( t, L( "At once" ), sizeof( t ));
	else if( guns ) snprintf( t, sizeof( t ), L( "%d s" ), (int)now );
	else if( percent ) snprintf( t, sizeof( t ), "%d%%", (int)( now * 100.0f + 0.5f ));
	else snprintf( t, sizeof( t ), "%.*f", decimals, now );
	PC_Text( Font(), X( fx ), Y( fy ), U( fw ), U( 16 ), t, s.textBright, QM_RIGHT );
	if( held && in.released )
	{
		m_iActive = 0;
		in.released = false;
	}
}

void CMenuPCQuick::Bar( int id, int row, const char *label, const char *cvar, float def, float mn, float mx, float step, int decimals, bool percent )
{
	DrawBar( id, 36.0f + row * 51.0f, label, cvar, def, mn, mx, step, decimals, percent );
}

void CMenuPCQuick::Sliders( int only )
{
	if( !only || only == QS_SENS ) Bar( QS_SENS, 0, "Mouse sensitivity", "sensitivity", 3, 0.1f, 20, 0.1f, 1, false );
	if( !only || only == QS_LIGHT ) Bar( QS_LIGHT, 1, "Map light", "cl_map_brightness", 1, 0, 4, 0.05f, 0, true );
	if( !only || only == QS_GAMMA ) Bar( QS_GAMMA, 2, "Gamma", "gamma", 2.5f, 1.8f, 3, 0.05f, 2, false );
	if( !only || only == QS_SOUND ) Bar( QS_SOUND, 3, "Sound effect volume", "volume", 0.7f, 0, 1, 0.05f, 0, true );
	if( !only || only == QS_MUSIC ) Bar( QS_MUSIC, 4, "Music volume", "MP3Volume", 1, 0, 1, 0.05f, 0, true );
	if( !only || only == QS_GUNS ) Bar( QS_GUNS, 5, "Dropped guns disappear after", "mp_phys_lifetime", 300, 0, 300, 5, 0, false );
}

// the whole row can be tapped
bool CMenuPCQuick::SwitchAt( int id, float fx, float fy, float fw, const char *label, bool on, bool enabled )
{
	const pcScheme_t &s = g_pcScheme;
	const float fh = 35;
	const bool hit = Button( id, fx, fy, fw, fh, "", false, enabled );
	const int bw = U( 44 ), bh = U( 20 ), x = X( fx + fw ) - bw - U( 8 ), y = Y( fy ) + ( U( fh ) - bh ) / 2;
	PC_Text( Font(), X( fx + 10 ), Y( fy ), U( fw - 20 ) - bw, U( fh ), label, enabled ? s.text : s.textDisabled, QM_LEFT );
	PC_Box( x, y, bw, bh, on && enabled ? s.selBg : s.bgDark, true );
	const int b = U( 2 ); // the knob
	UI_FillRect(( on ? x + bw / 2 : x ) + b, y + b, bw - bw / 2 - b * 2, bh - b * 2, on ? QM_BLACK : QM_HINT );
	PC_Text( Font(), on ? x : x + bw / 2, y, bw / 2, bh, on ? "I" : "O", on ? s.selText : s.textDim, QM_CENTER );
	return hit;
}

bool CMenuPCQuick::Switch( int id, int row, const char *label, bool on, bool enabled )
{
	return SwitchAt( id, 536, 36.0f + row * 39.0f, 212, label, on, enabled );
}

// the window draws its own frame: the usual one has a solid outline and a shadow under it
bool CMenuPCQuick::DrawFrame( void )
{
	// while the light is changed only its slider stays, so the map can be seen
	// the small windows have no shade at all
	Light( m_bHud || m_bPicture || (( m_iActive == QS_LIGHT || m_iActive == QS_GAMMA ) && ( in.down || in.released )));
	return true;
}

void CMenuPCQuick::Frame( void )
{
	if( m_bPicture )
	{
		PC_Box( X( QH_X ), Y( QH_Y ), U( QH_W ), U( QP_H ), QM_BACK, false );
		PC_Text( TitleFont(), X( QH_X + 12 ), Y( QH_Y ), U( 300 ), U( 32 ), "Picture and textures", QM_WHITE, QM_LEFT );
		return;
	}
	if( m_bHud )
	{
		// YOU WIN is shown while it is changed; the client library takes the 1 away after every frame
		if( m_iHud == QM_HUD_WIN ) EngFuncs::CvarSetString( "_hud_zresult_test", "1" );

		// only the slider stays while it is moved
		if( m_iActive >= QS_HUD_SIZE && m_iActive <= QS_HUD_ALPHA )
			PC_Box( X( QH_X + 4 ), Y( 133.0f + ( m_iActive - QS_HUD_SIZE ) * 48.0f ), U( 308 ), U( 52 ), QM_BACK, false );
		else
		{
			PC_Box( X( QH_X ), Y( QH_Y ), U( QH_W ), U( QH_H ), QM_BACK, false );
			PC_Text( TitleFont(), X( QH_X + 12 ), Y( QH_Y ), U( 170 ), U( 32 ), "Adjust the HUD", QM_WHITE, QM_LEFT );
		}
		return;
	}
	if( m_iShade >= 0 )
	{
		PC_Box( X( 218 ), Y( m_iActive == QS_LIGHT ? 81 : 132 ), U( 312 ), U( 56 ), QM_BACK, false );
		return;
	}
	PC_Box( wx, wy, ww, wh, QM_BACK, false );
	PC_Text( TitleFont(), X( 12 ), wy, U( 400 ), U( 32 ), m_szTitle, QM_WHITE, QM_LEFT );
}

void CMenuPCQuick::DrawContents( void )
{
	// own colors only while this window is drawn
	const pcScheme_t old = g_pcScheme;
	pcScheme_t &s = g_pcScheme;
	s.bg = QM_KEY;
	s.bgDark = QM_GROOVE;
	s.borderLight = s.borderDark = QM_LINE;
	s.borderOuter = s.text = s.textBright = s.selBg = s.accent = QM_WHITE;
	s.textDim = QM_HINT;
	s.textDisabled = QM_OFF;
	s.selText = QM_BLACK;
	Frame();
	const int what = Contents();
	g_pcScheme = old;
	// not before: other windows opened here must see the usual colors
	if( what != QA_NONE ) Run( what );
}

// first page: sliders and switches
void CMenuPCQuick::Settings( void )
{
	Sliders( 0 );

	bool aim = QM_Cvar( "cl_aimassist", 0 ) != 0, gyro = QM_Cvar( "cl_gyro", 0 ) != 0, rag = QM_Cvar( "cl_ragdoll", 1 ) != 0;
	if( Switch( 20, 0, "Aim assist", aim )) QM_Set( "cl_aimassist", !aim );
	if( Switch( 21, 1, "Gyroscope", gyro )) QM_Set( "cl_gyro", !gyro );

	// the switch shows what the player really does: a server that refuses leaves it off
	const int fly = (int)QM_Cvar( "_cl_noclip", 0 );
	if( Switch( 22, 2, "Noclip", fly == 1, fly >= 0 ))
	{
		if( fly != 1 && QM_Cvar( "sv_cheats", 0 ) == 0 )
		{
			EngFuncs::ClientCmd( false, "sv_cheats 1\n" );
			m_bCheats = true;
		}
		EngFuncs::ClientCmd( false, "noclip\n" );
		m_iFlyTime = uiStatic.realTime;
	}
	// cheats were only allowed for the flight: off again when it is over (the server needs a moment)
	else if( m_bCheats && fly == 0 && abs( (int)uiStatic.realTime - m_iFlyTime ) > 1000 )
	{
		EngFuncs::ClientCmd( false, "sv_cheats 0\n" );
		m_bCheats = false;
	}

	const bool sway = SwayOn();
	if( Switch( 23, 3, "Gun sway", sway )) Sway( !sway );
	if( Switch( 24, 4, "Ragdoll", rag )) QM_Set( "cl_ragdoll", !rag );

	const float guns = QM_Cvar( "mp_phys_lifetime", 300 );
	const bool gone = guns < QM_GUN_FOREVER;
	if( Switch( 25, 5, "Dropped guns disappear", gone ))
	{
		if( gone ) QM_Set( "ui_quick_guntime", guns );
		QM_Set( "mp_phys_lifetime", gone ? QM_GUN_FOREVER : QM_Cvar( "ui_quick_guntime", 300 ));
	}

	// an older client library knows nothing of it: the switch would do nothing
	const bool ready = QM_Cvar( "_cl_sniper_ready", 0 ) != 0, hold = ready && QM_Cvar( "cl_sniper_hold", 0 ) != 0;
	if( Switch( 27, 6, "Hold to aim (sniper)", hold, ready )) QM_Set( "cl_sniper_hold", !hold );

	LabelWrap( 540, 308, 206, 36, ready ? "Noclip, guns: only on your own server" : "Old client library: hold to aim is missing" );
}

// one of several choices, the chosen one is white
bool CMenuPCQuick::Cell( int id, float fx, float fy, float fw, const char *label, bool on )
{
	const float fh = 38;
	const bool hit = Button( id, fx, fy, fw, fh, on ? "" : label );
	if( on )
	{
		UI_FillRect( X( fx ), Y( fy ), U( fw ), U( fh ), QM_WHITE );
		PC_Text( Font(), X( fx ), Y( fy ), U( fw ), U( fh ), label, QM_BLACK, QM_CENTER );
	}
	return hit;
}

// second page: bullet tracers (cl_dll/tracer.cpp) and smoke of the barrel (cl_dll/gun_smoke.cpp)
void CMenuPCQuick::Shots( void )
{
	Bar( QS_TR_ALPHA, 0, "Tracer brightness", "cl_tracer_alpha", 1, 0.1f, 1, 0.05f, 0, true );
	Bar( QS_TR_WIDTH, 1, "Tracer width", "cl_tracer_width", 1, 0.2f, 4, 0.1f, 0, true );
	Bar( QS_TR_LENGTH, 2, "Tracer length", "cl_tracer_length", 1, 0.2f, 4, 0.1f, 0, true );
	Bar( QS_SM_SIZE, 3, "Smoke size", "cl_muzzle_smoke_size", 1, 0.2f, 4, 0.1f, 0, true );
	Bar( QS_SM_ALPHA, 4, "Smoke density", "cl_muzzle_smoke_alpha", 1, 0.1f, 2, 0.1f, 0, true );
	Bar( QS_SM_TIME, 5, "Smoke duration", "cl_muzzle_smoke_time", 1, 0.2f, 4, 0.1f, 0, true );

	static const char *styles[] = { "Off", "Streak", "Flash", "Neon", "Smoky" };
	static const char *who[] = { "Off", "All", "Mine" };
	const pcScheme_t &s = g_pcScheme;
	const float x0 = 536, w = 68, step = 72;
	int now = (int)QM_Cvar( "cl_tracer", 1 );
	if( now > 4 ) now = 4;
	PC_Text( Font(), X( x0 ), Y( 36 ), U( 212 ), U( 16 ), "Bullet tracers", s.text, QM_LEFT );
	for( int i = 0; i < 5; i++ )
		if( Cell( 60 + i, x0 + i % 3 * step, 55.0f + i / 3 * 42, w, styles[i], now == i || ( !i && now < 0 )))
			QM_Set( "cl_tracer", (float)i );

	// own color of the tracers, "" = the color of the style
	static const struct { const char *value; unsigned char r, g, b; } colors[] =
	{
		{ "", 0, 0, 0 }, { "255 215 60", 255, 215, 60 }, { "255 60 40", 255, 60, 40 }, { "60 255 90", 60, 255, 90 },
		{ "40 170 255", 40, 170, 255 }, { "220 80 255", 220, 80, 255 }, { "255 255 255", 255, 255, 255 },
	};
	PC_Text( Font(), X( x0 ), Y( 142 ), U( 212 ), U( 16 ), "Tracer color", s.text, QM_LEFT );
	const char *color = EngFuncs::GetCvarString( "cl_tracer_color" );
	for( int i = 0; i < 7; i++ )
	{
		const float cw = i ? 24.0f : 44.0f, cx = i ? x0 + 48 + ( i - 1 ) * 27.5f : x0, cy = 161, ch = 30;
		const bool on = !strcmp( color, colors[i].value );
		if( Button( 70 + i, cx, cy, cw, ch, i ? "" : "Auto", on ))
			EngFuncs::CvarSetString( "cl_tracer_color", colors[i].value );
		if( i ) UI_FillRect( X( cx + 4 ), Y( cy + 4 ), U( cw - 8 ), U( ch - 8 ), PackRGBA( colors[i].r, colors[i].g, colors[i].b, 255 ));
	}

	PC_Text( Font(), X( x0 ), Y( 199 ), U( 212 ), U( 16 ), "Muzzle smoke", s.text, QM_LEFT );
	now = (int)QM_Cvar( "cl_muzzle_smoke", 1 );
	if( now > 2 ) now = 2;
	for( int i = 0; i < 3; i++ )
		if( Cell( 80 + i, x0 + i * step, 218, w, who[i], now == i || ( !i && now < 0 )))
			QM_Set( "cl_muzzle_smoke", (float)i );

	const bool self = QM_Cvar( "cl_tracer_self", 1 ) != 0;
	if( Switch( 26, 6, "My own tracers", self )) QM_Set( "cl_tracer_self", !self );
	LabelWrap( 540, 308, 206, 36, "Shoot to see the change" );
}

// opens or closes the small window for the HUD
void CMenuPCQuick::HudOpen( void )
{
	m_bHud = !m_bHud;
	m_bPicture = false;
	if( !m_bHud )
		return;

	// one size for both (console) becomes two, so the sliders show the real size
	const float both = QM_Cvar( "hud_zvital_scale", 1 );
	if( both != 1 && both > 0 )
	{
		for( int i = 1; i < QM_HUD_PARTS; i++ )
			QM_Set( s_hud[i].scale, QM_Cvar( s_hud[i].scale, 1 ) * both );
		QM_Set( "hud_zvital_scale", 1 );
	}
}

void CMenuPCQuick::HudSliders( int only )
{
	const float y = 138, step = 48;
	m_flBarX = QH_X + 12;
	if( !only || only == QS_HUD_SIZE ) DrawBar( QS_HUD_SIZE, y, "Size", s_hud[m_iHud].scale, s_hud[m_iHud].defSize, 0.3f, m_iHud == QM_HUD_WIN ? 1.5f : 3, 0.05f, 0, true );
	if( !only || only == QS_HUD_X ) DrawBar( QS_HUD_X, y + step, "Left - right", s_hud[m_iHud].x, s_hud[m_iHud].defX, 0, 1, 0.01f, 0, true );
	if( !only || only == QS_HUD_Y ) DrawBar( QS_HUD_Y, y + step * 2, "Up - down", s_hud[m_iHud].y, s_hud[m_iHud].defY, 0, 1, 0.01f, 0, true );
	if( !only || only == QS_HUD_ALPHA ) DrawBar( QS_HUD_ALPHA, y + step * 3, "Opacity", s_hud[m_iHud].alpha, 1, 0, 1, 0.05f, 0, true );
	m_flBarX = 228;
}

// small window: score board, health + armor, ammo. The HUD changes at once behind it
int CMenuPCQuick::Hud( void )
{
	if( m_iActive >= QS_HUD_SIZE && m_iActive <= QS_HUD_ALPHA )
	{
		HudSliders( m_iActive );
		return QA_NONE;
	}

	int what = QA_NONE;
	if( Button( QM_ID_CLOSE, QH_X + QH_W - 32, QH_Y + 4, 24, 24, "X" )) what = QM_KEY_HUD;
	for( int i = 0; i < QM_HUD_PARTS; i++ )
		if( Cell( 90 + i, QH_X + 12 + i * 125.0f, 90, 121, s_hud[i].label, m_iHud == i ))
			m_iHud = i;

	const pcScheme_t &s = g_pcScheme;
	const float x0 = QH_X + 316, w = 192;
	const bool board = m_iHud == 0, win = m_iHud == QM_HUD_WIN;
	const char *style = board ? "hud_zscore" : win ? "hud_zresult" : "hud_zvital";
	int now = (int)QM_Cvar( style, 1 );
	if( now < 0 ) now = 0;
	if( now > ( board ? 2 : 1 )) now = board ? 2 : 1;

	if( m_iHud == 1 && QM_Cvar( "_cl_noclip", 0 ) < 0 )
		PC_Text( Font(), X( QH_X + 180 ), Y( QH_Y ), U( 300 ), U( 32 ), "Shown while you are alive", QM_HINT, QM_RIGHT );
	else if( m_iHud == 2 )
		PC_Text( Font(), X( QH_X + 180 ), Y( QH_Y ), U( 300 ), U( 32 ), "Shown with a gun in your hand", QM_HINT, QM_RIGHT );

	// the old health and ammo have a fixed place
	const bool fixed = !board && !now;
	if( fixed ) LabelWrap( QH_X + 12, 138, 292, 60, "The old style cannot be moved. Choose the new style." );
	else HudSliders( 0 );

	// 1 = the new board in the zombie mode, TDM and DM, the old one in rounds
	static const char *boards[] = { "Old", "Automatic", "New" }, *vitals[] = { "Old", "New" };
	PC_Text( Font(), X( x0 ), Y( 134 ), U( w ), U( 16 ), "Style", s.text, QM_LEFT );
	const int n = board ? 3 : 2;
	const float cw = ( w - ( n - 1 ) * 4 ) / n;
	for( int i = 0; i < n; i++ )
		if( Cell( 94 + i, x0 + i * ( cw + 4 ), 152, cw, board ? boards[i] : vitals[i], now == i ))
			QM_Set( style, (float)i );

	const float alpha = QM_Cvar( s_hud[m_iHud].alpha, 1 );
	if( alpha > 0 ) m_flSeen[m_iHud] = alpha;
	if( SwitchAt( 98, x0, 198, w, "Show", alpha > 0 || fixed, !fixed ))
		QM_Set( s_hud[m_iHud].alpha, alpha > 0 ? 0 : m_flSeen[m_iHud] );
	const bool back = QM_Cvar( "hud_zscore_back", 1 ) > 0;
	if( !win && SwitchAt( 99, x0, 238, w, "Dark shade", back )) QM_Set( "hud_zscore_back", !back );

	if( Button( 100, x0, 284, 94, 38, "Default" ))
	{
		QM_Set( style, 1 );
		QM_Set( s_hud[m_iHud].scale, s_hud[m_iHud].defSize );
		QM_Set( s_hud[m_iHud].x, s_hud[m_iHud].defX );
		QM_Set( s_hud[m_iHud].y, s_hud[m_iHud].defY );
		QM_Set( s_hud[m_iHud].alpha, 1 );
	}
	if( Button( 101, x0 + 98, 284, 94, 38, "Back", true )) what = QM_KEY_HUD;

	if( what == QA_NONE ) DragTitle();
	return what;
}

// moving a small window by its title
void CMenuPCQuick::DragTitle( void )
{
	if( Modal() || InRect( X( QH_X + QH_W - 32 ), Y( QH_Y + 4 ), U( 24 ), U( 24 )) || !PressedIn( X( QH_X ), Y( QH_Y ), U( QH_W ), U( 30 )))
		return;
	m_iActive = QM_ID_DRAG;
	m_iDragStartX = m_iDragX;
	m_iDragStartY = m_iDragY;
}

// small window: grain on the walls and the shape of the picture. Both can be seen at once behind it
int CMenuPCQuick::Picture( void )
{
	int what = QA_NONE;
	if( Button( QM_ID_CLOSE, QH_X + QH_W - 32, QH_Y + 4, 24, 24, "X" )) what = QM_KEY_PIC;

	static const char *grain[] = { "Off", "Faint", "Medium", "Strong" }, *shapes[] = { "Like the screen", "4:3", "16:9" };
	const pcScheme_t &s = g_pcScheme;
	const float x0 = QH_X + 12, x1 = QH_X + 268, w = 240, y = QH_Y + 36;
	const int level = (int)QM_Cvar( "cl_map_detail", 2 ), shape = (int)QM_Cvar( "cl_aspect", 0 );
	PC_Text( Font(), X( x0 ), Y( y ), U( w ), U( 16 ), "Sharper map textures", s.text, QM_LEFT );
	for( int i = 0; i < 4; i++ )
		if( Cell( 110 + i, x0 + i * 61.0f, y + 18, 57, grain[i], level == i ))
			QM_Set( "cl_map_detail", (float)i );
	PC_Text( Font(), X( x1 ), Y( y ), U( w ), U( 16 ), "Picture shape", s.text, QM_LEFT );
	for( int i = 0; i < 3; i++ )
		if( Cell( 114 + i, x1 + i * 81.0f, y + 18, 78, shapes[i], shape == i ))
			QM_Set( "cl_aspect", (float)i );

	const bool stretch = QM_Cvar( "cl_aspect_stretch", 1 ) != 0, ready = QM_Cvar( "_cl_picture_ready", 0 ) != 0;
	if( SwitchAt( 118, x1, y + 62, w, "Stretch over the whole screen", stretch, shape == 1 || shape == 2 ))
		QM_Set( "cl_aspect_stretch", !stretch );
	LabelWrap( x0 + 4, y + 62, w - 8, 36, ready ? "Off: black bars at the sides" : "Old client library: this does nothing" );
	if( Button( 119, x1 + w - 120, y + 102, 120, 32, "Back", true )) what = QM_KEY_PIC;

	if( what == QA_NONE ) DragTitle();
	return what;
}

// returns what was tapped (QA_ or the number of the key)
int CMenuPCQuick::Contents( void )
{
	if( m_bPicture )
		return Picture();
	if( m_bHud )
		return Hud();
	if( m_iShade >= 0 )
	{
		Sliders( m_iActive );
		return QA_NONE;
	}

	// close, and moving the window by its title
	int what = QA_NONE;
	if( Button( QM_ID_CLOSE, m_dw - 34, 5, 24, 24, "X" )) what = QA_CLOSE;
	else if( !Modal() && !InRect( X( m_dw - 34 ), Y( 5 ), U( 24 ), U( 24 )) && PressedIn( wx, wy, ww, U( 30 )))
	{
		m_iActive = QM_ID_DRAG;
		m_iDragStartX = m_iDragX;
		m_iDragStartY = m_iDragY;
	}

	for( int i = 0; i < QM_NUM_KEYS; i++ )
		if( Key( i, 12, 36.0f + i * 34.6f, 198, 31 ))
			what = i;

	if( m_bShots ) Shots();
	else Settings();

	if( Button( 31, 12, 350, 198, 38, "Main menu" )) what = QA_MAIN;
	if( Button( 32, 228, 350, 140, 38, "Quit game now" )) what = QA_QUIT;
	if( Button( 33, 536, 350, 212, 38, "Back to the match", true )) what = QA_BACK;
	return what;
}

// ---------------------------------------------------------------------------
static CMenuPCQuick *s_pPCQuick = NULL;

// the build for the phone holds no pictures: a missing one is written from the library
// (small copies of cs16client-extras/touch/gfx/tracer.png and quickmenu.png)
static const unsigned char s_tracerPng[] =
{
	137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82,0,0,0,128,0,0,0,128,8,3,0,0,0,244,224,145,
	249,0,0,0,75,80,76,84,69,255,255,255,255,255,255,254,254,254,253,253,253,228,229,229,245,245,245,226,226,226,245,245,
	246,200,201,202,144,145,145,107,107,108,88,89,90,65,66,66,27,28,30,174,174,175,9,11,13,52,52,54,215,215,215,161,
	161,162,40,41,42,238,238,239,185,186,187,52,54,54,200,200,200,135,136,136,19,46,97,91,0,0,0,1,116,82,78,83,
	0,64,230,216,102,0,0,5,197,73,68,65,84,120,218,237,91,235,114,227,42,12,174,17,96,192,128,183,217,158,203,251,
	63,233,1,219,105,236,36,70,18,224,221,57,51,171,127,237,76,43,89,250,116,69,250,248,248,67,127,168,134,134,65,0,
	136,29,1,200,97,248,85,204,165,74,28,21,60,209,242,75,121,181,16,131,80,249,107,51,191,68,43,103,13,227,248,253,
	211,165,66,12,114,101,158,120,105,105,172,115,147,247,33,147,247,206,217,104,52,44,82,36,17,47,145,97,128,69,237,137,
	121,180,83,152,223,80,240,46,74,88,52,33,160,183,8,11,206,210,63,55,214,207,69,242,214,44,50,36,53,116,101,175,
	178,230,37,198,253,32,131,234,38,194,176,176,135,232,102,50,77,17,212,152,209,208,131,189,18,11,123,63,179,40,216,85,
	132,102,44,200,42,246,119,17,50,28,59,104,223,84,176,95,192,16,23,17,134,198,207,215,110,174,166,73,54,41,97,137,
	43,113,110,34,187,132,166,74,245,231,207,159,230,70,242,178,210,12,11,127,19,230,118,138,201,29,248,14,153,34,223,8,
	118,238,66,110,76,58,144,108,254,0,110,238,68,147,86,76,9,50,127,237,231,110,228,153,18,36,254,170,39,255,20,149,
	12,71,130,133,127,152,251,18,67,130,225,10,254,171,4,130,234,127,125,245,191,89,65,19,227,65,198,255,143,121,254,109,
	18,168,38,255,43,90,206,167,208,130,26,33,5,78,85,23,127,130,179,6,137,220,46,127,29,14,64,83,17,105,108,212,
	185,49,136,104,84,198,140,144,1,200,119,0,179,245,71,154,228,10,136,1,128,157,255,194,231,189,65,195,177,227,161,104,
	132,108,128,200,15,179,119,254,20,219,217,162,17,210,247,107,46,127,167,238,252,149,167,198,163,82,8,226,122,160,125,116,
	200,55,154,194,82,153,33,79,17,200,246,128,248,224,79,213,93,60,85,65,174,128,125,29,252,51,0,2,35,32,202,51,
	5,196,74,248,139,79,134,239,216,19,21,100,5,252,172,131,63,179,114,63,81,1,87,1,223,240,103,135,238,247,42,200,
	46,224,107,224,31,249,145,83,191,107,21,128,167,128,59,252,139,109,91,112,55,115,163,58,2,47,6,24,212,248,247,252,
	20,222,199,130,151,112,152,32,40,25,165,197,58,155,59,55,190,251,42,166,135,20,14,225,21,130,150,7,127,85,48,254,
	13,73,15,238,197,6,28,8,174,240,47,25,223,96,233,33,5,163,39,27,36,11,24,14,252,75,158,239,37,158,30,226,
	179,13,232,133,88,196,2,207,35,61,22,210,195,139,13,4,181,16,73,218,85,197,180,119,219,77,144,207,255,101,120,242,
	131,65,140,154,10,255,226,188,40,252,181,27,96,151,244,100,142,177,72,210,162,144,7,97,138,138,250,91,63,248,151,35,
	164,61,130,128,6,1,135,101,157,189,249,39,204,149,14,32,32,65,224,134,9,249,168,78,240,207,249,9,123,1,82,20,
	192,139,241,136,148,28,225,81,157,80,230,122,114,220,161,48,9,240,15,170,127,215,183,58,48,106,135,66,161,80,12,98,
	10,178,223,230,167,198,147,61,10,161,182,31,124,53,63,121,170,106,159,4,104,26,72,125,155,159,145,209,221,30,133,162,
	77,128,9,42,138,35,127,20,0,26,38,162,150,232,250,101,1,124,171,249,185,40,202,25,185,135,0,91,113,36,248,35,
	253,125,73,32,160,118,42,230,160,166,49,120,137,68,213,2,172,230,87,183,154,191,61,106,0,66,189,249,43,31,84,218,
	77,176,6,223,175,90,7,110,214,192,154,123,235,31,84,158,4,96,171,241,70,114,253,224,75,69,89,75,32,50,168,235,
	135,212,27,125,158,71,216,208,20,138,23,243,151,234,3,23,245,226,160,159,231,213,219,94,0,110,50,202,230,151,142,48,
	57,41,204,173,14,53,25,51,29,223,16,215,15,154,80,27,184,125,58,150,138,211,154,27,196,245,253,23,101,110,117,168,
	7,82,73,102,24,230,47,7,222,93,105,76,110,12,114,95,66,12,4,14,115,253,221,224,208,144,139,82,122,32,136,152,
	235,239,6,135,170,244,77,79,189,153,34,186,129,198,192,186,31,28,122,70,99,66,107,205,38,192,90,3,77,238,140,158,
	90,179,132,66,124,64,99,177,172,191,131,63,170,207,167,230,148,2,130,24,9,225,137,90,157,189,140,72,208,238,212,91,
	44,91,176,6,135,47,3,10,137,140,104,194,132,251,199,134,61,82,90,123,25,209,12,181,69,17,125,112,120,116,167,241,
	121,80,40,154,186,51,124,112,136,141,233,146,35,130,169,230,191,194,95,209,27,163,55,131,202,161,161,59,194,7,135,132,
	81,109,246,131,202,250,206,114,95,44,222,207,235,135,150,218,156,253,98,241,110,179,167,18,134,134,223,22,186,247,111,54,
	249,201,38,212,192,159,253,98,33,97,132,147,71,43,174,10,188,170,232,139,220,217,227,169,84,35,83,5,174,174,43,61,
	125,62,230,62,91,221,170,54,157,236,249,219,173,224,189,157,199,88,227,53,165,167,219,156,148,233,225,208,213,197,173,226,
	6,193,32,154,231,117,20,4,22,86,24,18,60,70,127,37,255,252,112,172,202,43,28,74,94,41,128,193,150,72,170,118,
	40,120,30,128,44,242,128,106,156,154,34,211,81,64,23,76,243,34,227,116,13,255,188,193,66,216,38,187,104,149,108,105,
	107,72,203,100,23,45,211,49,214,233,68,221,54,21,129,191,34,46,20,202,43,36,200,252,201,27,206,121,163,205,132,223,
	199,127,213,65,87,28,24,193,226,191,73,208,205,23,242,118,181,98,110,152,203,142,139,197,46,113,231,111,184,231,213,234,
	62,81,57,239,183,215,156,123,172,203,229,205,102,200,27,197,80,119,235,49,44,87,69,141,245,129,211,45,55,14,208,170,
	4,111,26,175,60,86,37,196,80,109,253,106,245,31,149,160,171,236,96,23,237,171,214,59,155,124,231,50,38,17,66,13,
	123,16,61,78,190,114,72,72,34,112,78,125,252,198,190,215,173,149,92,180,0,198,209,212,224,182,115,51,248,232,71,114,
	189,54,211,17,147,33,184,168,215,163,191,222,7,119,219,189,93,62,184,115,103,251,81,46,159,185,173,183,118,226,163,63,
	13,240,125,240,40,77,76,98,248,77,27,33,120,231,254,53,18,182,99,195,254,215,134,7,25,212,253,226,115,76,197,163,
	214,82,106,189,74,181,93,158,194,197,119,167,41,54,189,187,121,93,175,94,251,184,29,73,10,121,184,250,205,18,137,95,
	118,247,123,184,63,206,244,231,14,251,255,77,255,1,173,10,73,16,133,94,244,140,0,0,0,0,73,69,78,68,174,66,
	96,130,
};

static const unsigned char s_quickmenuPng[] =
{
	137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82,0,0,0,128,0,0,0,128,8,3,0,0,0,244,224,145,
	249,0,0,0,78,80,76,84,69,255,255,255,251,251,251,247,246,246,222,222,223,227,227,228,233,234,233,181,182,183,237,237,
	237,249,249,249,195,196,196,168,169,169,214,214,215,159,160,160,104,105,106,64,65,66,29,30,31,26,27,28,9,11,13,116,
	118,119,87,88,89,140,140,142,37,38,39,254,254,254,52,54,54,215,215,217,188,189,190,56,254,215,179,0,0,0,1,116,
	82,78,83,0,64,230,216,102,0,0,5,90,73,68,65,84,120,218,237,91,137,150,219,42,12,173,13,30,12,14,54,212,
	73,218,254,255,143,62,65,50,19,219,97,17,219,184,239,156,234,156,204,146,89,116,173,5,46,66,250,241,227,159,252,159,
	165,123,202,9,138,251,190,39,132,80,74,7,120,81,248,18,222,248,38,32,221,71,79,40,123,9,125,125,67,1,70,99,
	16,227,83,185,125,104,66,56,136,128,151,253,230,249,19,210,143,205,158,253,161,29,116,79,226,34,229,188,40,35,218,126,
	156,165,188,136,233,1,98,32,77,236,96,181,91,229,63,87,165,157,2,48,4,88,227,97,135,174,246,195,219,127,203,189,
	202,191,64,172,87,110,237,80,19,130,85,15,110,23,49,237,159,24,132,245,69,53,8,189,181,61,151,139,70,139,146,214,
	12,180,175,241,248,198,248,160,94,233,52,49,16,192,106,99,177,245,33,207,41,151,58,67,30,86,40,243,195,104,215,185,
	228,167,127,65,48,75,101,129,17,122,27,122,179,206,150,219,5,252,192,250,108,239,195,31,243,85,23,201,202,7,58,144,
	44,55,140,240,248,84,44,186,80,22,1,65,196,198,28,243,19,240,190,174,32,146,176,12,55,128,251,139,205,255,114,3,
	35,169,8,204,243,243,89,87,146,89,164,134,162,9,127,161,116,53,81,137,8,172,126,93,85,146,16,24,253,23,93,89,
	46,120,4,198,255,66,87,23,65,145,145,56,26,253,74,183,64,128,90,15,58,70,6,222,66,191,86,28,82,59,190,38,
	194,250,203,111,186,137,220,0,1,137,179,15,74,86,221,72,86,120,186,62,190,1,72,221,76,100,44,12,58,74,91,36,
	192,46,16,105,23,118,64,171,0,248,12,196,160,19,186,242,0,80,42,30,6,99,40,3,138,28,0,44,208,18,216,136,
	19,188,153,208,15,148,20,236,128,51,191,63,37,100,198,153,208,161,247,59,160,32,3,36,187,191,68,6,51,193,19,135,
	176,7,241,130,231,223,234,191,223,215,80,28,186,247,4,56,129,148,24,96,218,233,191,211,32,69,115,178,84,175,1,164,
	136,9,224,150,247,131,192,123,171,144,41,38,240,24,64,145,123,84,224,239,248,241,61,2,0,224,227,236,49,129,219,0,
	174,28,230,113,253,119,208,242,6,147,41,173,32,44,38,180,9,124,6,96,113,253,79,93,239,168,232,227,19,202,4,29,
	101,68,213,6,64,60,0,22,56,41,116,239,30,112,47,130,72,23,80,7,42,205,108,40,184,150,195,119,118,6,70,113,
	167,238,76,75,130,144,173,158,29,225,232,131,209,19,130,198,9,23,30,22,193,93,105,120,53,39,34,113,243,111,138,227,
	145,9,255,44,219,6,15,105,192,194,191,125,61,250,192,235,1,60,221,122,243,74,120,87,222,251,0,114,96,42,101,194,
	242,224,128,48,109,152,246,121,224,205,129,52,202,249,101,255,248,158,34,40,251,216,135,64,13,42,42,39,72,60,70,174,
	152,95,221,7,65,121,8,124,85,107,103,156,43,127,237,130,160,70,8,164,34,253,189,13,130,142,181,37,227,158,32,232,
	182,33,128,61,142,171,90,150,186,108,119,68,108,12,98,88,111,66,233,42,21,0,142,245,102,1,128,136,140,211,113,44,
	235,69,202,46,13,224,235,232,129,12,205,122,177,103,245,3,128,104,108,225,89,47,178,130,186,1,0,203,64,168,38,34,
	253,172,23,65,151,67,245,146,238,117,36,242,3,48,172,216,79,56,98,226,143,173,35,0,255,130,17,102,189,49,153,144,
	0,188,11,161,81,18,100,189,8,190,88,100,129,102,0,244,14,64,160,48,199,195,172,55,26,4,56,23,4,178,192,176,
	226,252,32,100,107,49,0,173,174,126,214,27,19,113,67,165,33,106,33,74,99,189,105,11,145,1,16,189,27,74,99,189,
	233,75,49,98,51,74,97,189,137,155,17,110,59,78,98,189,45,248,64,18,235,77,5,128,189,33,65,179,222,56,37,219,
	2,56,157,148,158,65,203,249,238,108,86,126,48,73,101,203,135,211,105,225,209,44,131,45,31,142,102,31,37,65,144,197,
	150,15,135,83,8,130,223,217,93,10,57,108,121,127,50,43,10,130,60,182,252,86,36,202,47,209,228,177,229,235,177,84,
	57,6,120,169,175,86,124,141,179,101,25,72,194,17,89,166,11,213,138,227,68,197,179,201,57,74,165,222,34,141,72,47,
	80,110,9,228,228,203,129,222,81,170,93,18,75,181,40,178,138,45,213,130,15,168,252,46,0,206,122,61,248,224,79,106,
	185,30,193,150,93,172,88,253,113,222,88,120,234,245,161,90,113,60,8,157,172,216,125,97,225,189,177,240,214,138,67,53,
	226,32,43,246,92,217,100,94,90,165,179,101,211,87,228,189,182,75,223,16,210,217,178,239,218,206,240,162,28,19,164,178,
	101,255,197,165,109,94,200,184,186,157,147,216,114,224,234,54,255,242,58,133,45,135,46,175,11,174,239,209,108,217,68,224,
	120,98,3,195,18,110,96,48,38,96,167,182,112,156,222,196,114,126,27,143,201,4,86,175,145,240,72,159,17,141,76,102,
	57,98,124,105,161,31,217,202,101,154,217,88,139,102,54,37,224,31,163,154,91,155,181,243,37,52,20,158,219,208,120,126,
	75,103,139,166,86,150,220,86,91,181,173,151,167,183,54,3,130,154,141,205,89,173,213,132,150,94,233,191,56,104,78,135,
	61,108,11,172,78,115,59,205,106,110,55,44,117,40,95,150,205,140,3,37,185,83,22,197,3,14,115,209,128,131,61,181,
	15,5,35,30,74,154,57,23,90,52,231,98,134,92,128,37,101,65,120,204,217,20,15,27,153,72,160,89,99,62,212,12,
	119,212,152,124,59,121,208,233,107,212,139,64,56,226,70,189,228,99,212,139,214,158,54,51,102,184,198,135,221,46,159,195,
	110,45,198,253,24,1,59,4,199,253,30,131,143,180,186,122,199,192,227,175,219,99,224,209,212,137,151,237,192,35,37,237,
	6,63,207,29,249,116,13,189,66,138,14,219,161,215,143,111,154,188,125,141,253,210,231,216,47,249,182,177,223,191,98,240,
	249,159,212,148,255,0,71,162,207,167,197,201,176,27,0,0,0,0,73,69,78,68,174,66,96,130,
};

static const unsigned char s_picturePng[] =
{
	137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82,0,0,0,64,0,0,0,64,8,6,0,0,0,170,105,113,
	222,0,0,4,235,73,68,65,84,120,218,237,155,75,136,28,85,20,134,191,123,171,102,84,52,9,201,160,81,23,162,198,
	133,193,100,84,112,196,173,24,37,138,110,226,99,33,110,140,137,179,8,4,93,169,49,11,55,146,133,226,194,17,153,49,
	26,16,141,136,123,21,221,168,27,23,190,64,34,42,146,141,43,65,97,8,100,124,204,116,119,149,139,254,47,185,150,93,
	53,245,234,71,205,212,221,116,85,247,237,219,247,252,231,156,255,60,110,181,137,227,152,205,60,44,155,124,180,0,180,0,
	180,0,180,0,180,0,108,230,17,230,152,99,26,46,99,92,5,128,0,232,53,28,128,0,136,210,128,8,215,209,124,79,
	11,108,213,2,166,97,90,95,3,254,242,228,137,243,0,96,188,69,142,3,143,2,59,27,232,10,49,176,2,124,10,60,
	3,44,139,243,162,255,8,59,160,22,112,196,184,8,28,222,32,92,247,53,112,159,64,136,125,75,176,41,254,242,172,132,
	95,75,34,214,176,17,73,134,57,224,180,238,77,154,5,184,15,46,6,126,0,174,21,82,129,252,104,53,205,143,38,108,
	184,61,90,96,155,222,115,68,62,11,252,232,187,66,56,192,111,46,1,102,52,41,6,206,3,119,0,191,53,4,0,7,
	130,5,62,6,110,147,176,83,192,213,2,192,100,145,96,236,33,102,128,14,240,43,240,103,3,93,224,92,226,190,155,55,
	12,154,196,245,69,114,131,113,90,64,40,101,248,247,105,241,221,153,120,184,94,82,23,230,252,113,159,57,227,49,153,116,
	71,130,109,21,31,253,157,17,223,227,36,219,55,181,22,48,158,128,199,129,51,192,89,224,39,224,36,176,195,35,188,161,
	213,2,227,6,0,96,41,145,147,204,0,135,128,155,189,248,94,202,61,39,217,2,210,114,18,103,218,153,241,125,35,0,
	16,41,39,57,232,17,154,245,220,98,90,209,234,46,96,183,230,216,141,2,128,51,231,75,129,203,61,193,7,205,11,128,
	107,202,150,238,118,68,194,148,45,164,86,149,127,68,25,209,41,18,7,76,100,71,200,120,62,91,4,4,151,130,175,0,
	31,105,159,157,196,156,142,230,156,5,190,247,202,247,137,1,32,144,32,7,128,23,117,29,22,228,0,11,60,167,106,110,
	218,211,184,75,109,151,129,199,68,136,19,69,130,110,51,91,128,151,128,99,192,157,74,69,131,130,201,215,31,192,126,229,
	245,61,237,217,42,39,184,87,224,216,178,85,235,176,242,0,171,205,158,0,174,215,245,73,133,173,115,5,98,182,75,114,
	150,21,239,111,4,174,82,129,246,157,103,37,209,36,113,128,235,35,222,10,204,235,58,6,118,9,132,184,128,21,224,197,
	120,3,252,12,124,6,124,83,135,240,195,0,192,153,254,20,240,150,44,204,232,181,11,60,8,28,209,117,152,115,127,214,
	115,7,43,240,2,173,27,213,97,170,195,208,254,243,178,128,174,247,27,129,231,22,179,137,207,200,168,232,252,4,39,210,
	26,189,186,138,50,91,179,223,119,37,248,49,46,116,148,7,17,227,219,158,22,77,10,55,69,192,211,192,41,93,7,195,
	34,171,58,147,157,80,166,63,149,146,153,5,2,233,22,224,229,1,32,57,247,113,238,242,10,240,56,240,164,230,134,147,
	10,128,99,253,121,89,64,47,67,99,161,62,127,10,184,59,17,26,93,211,99,78,132,217,211,253,18,176,175,0,119,140,
	20,0,231,171,187,228,223,189,28,235,186,48,248,14,253,51,135,200,211,252,28,240,9,176,221,179,170,8,120,31,216,91,
	48,151,24,9,0,78,152,37,249,119,158,162,196,129,182,19,120,215,75,109,103,61,225,35,175,8,138,213,3,56,173,215,
	184,46,235,173,186,136,99,246,35,42,75,139,104,199,241,193,62,125,127,11,240,158,132,79,90,145,155,187,87,150,16,101,
	84,136,35,3,192,105,241,6,153,126,25,166,118,245,194,9,224,75,224,166,140,117,66,15,176,197,186,92,193,214,96,250,
	175,75,123,101,14,79,93,244,184,12,216,147,163,169,17,122,100,59,95,7,41,218,138,166,255,136,152,188,87,81,27,113,
	129,142,142,203,55,22,129,135,170,130,96,75,126,39,6,174,0,22,168,231,216,220,20,216,139,241,220,239,13,250,39,63,
	165,221,193,150,220,108,4,188,38,16,34,70,223,90,115,191,183,29,248,128,10,237,113,91,193,244,31,174,59,38,151,76,
	190,174,3,62,244,106,3,51,76,0,34,161,190,80,103,44,174,24,134,187,244,15,111,151,188,8,146,27,132,176,4,0,
	47,200,244,215,152,140,103,136,12,253,230,233,97,117,137,22,148,85,246,234,4,192,153,249,1,224,168,174,167,153,156,225,
	246,247,42,253,46,242,169,170,22,16,15,32,189,41,224,126,224,139,49,17,95,158,80,10,240,0,253,78,242,239,235,200,
	149,10,192,160,144,180,170,92,253,32,205,26,54,197,82,50,1,232,0,255,120,237,166,109,192,231,244,27,145,85,14,57,
	70,105,9,238,40,237,246,68,238,114,254,127,218,78,60,37,230,72,237,77,224,9,17,221,52,205,30,29,185,239,47,42,
	166,58,190,43,36,1,112,26,158,81,108,157,211,228,110,67,133,15,184,208,86,223,207,128,51,132,65,207,9,186,34,103,
	135,106,245,123,198,152,236,212,49,206,208,127,150,224,43,114,62,40,73,98,226,110,224,202,134,10,191,2,124,75,198,25,
	130,201,248,215,152,73,11,29,13,28,169,7,40,97,142,184,90,75,231,101,140,35,34,227,0,37,204,185,192,134,29,237,
	95,102,90,0,90,0,90,0,90,0,90,0,54,241,248,23,85,122,93,112,197,116,3,103,0,0,0,0,73,69,78,68,
	174,66,96,130,
};

static void QM_WritePic( const char *path, const unsigned char *png, int size )
{
	if( !EngFuncs::FileExists( path ))
		EngFuncs::COM_SaveFile( path, png, size );
}

static void PCQuick_Precache( void )
{
	QM_WritePic( "touch/gfx/tracer.png", s_tracerPng, sizeof( s_tracerPng ));
	QM_WritePic( "touch/gfx/quickmenu.png", s_quickmenuPng, sizeof( s_quickmenuPng ));
	QM_WritePic( "touch/gfx/picture.png", s_picturePng, sizeof( s_picturePng ));
	// here, before config.cfg: registered later the saved values would be lost
	EngFuncs::CvarRegister( "ui_quickmenu_btn", "0", FCVAR_ARCHIVE );
	EngFuncs::CvarRegister( "ui_quick_bob", "", FCVAR_ARCHIVE );
	EngFuncs::CvarRegister( "ui_quick_guntime", "300", FCVAR_ARCHIVE );
	s_pPCQuick = new CMenuPCQuick();
}
static void PCQuick_Shutdown( void ) { delete s_pPCQuick; s_pPCQuick = NULL; }

ADD_MENU4( ui_quickmenu, PCQuick_Precache, UI_QuickMenu, PCQuick_Shutdown );

void UI_QuickMenu( void )
{
	if( !s_pPCQuick )
		return;
	if( !CL_IsActive( ))
	{
		Con_Printf( "ui_quickmenu: start a match first\n" );
		return;
	}
	if( s_pPCQuick->IsVisible( )) // the same key closes it
	{
		s_pPCQuick->Hide();
		return;
	}
	s_pPCQuick->Show();
}
