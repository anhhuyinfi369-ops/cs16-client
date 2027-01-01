/*
PCQuickMenu.cpp -- [cs16-quickmenu] quick menu for the match (console: ui_quickmenu)

One window over the running game:
  left    1 change team, 2 bot menu, 3 command menu, 4 edit touch buttons, 5 crosshair, 6 iron sight,
          7 second page: bullet tracers (cl_tracer...) and smoke of the barrel (cl_muzzle_smoke...),
          8 small window for the HUD: score board, health + armor, ammo (cl_dll/zscore_hud.cpp)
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
#define QM_NUM_KEYS 8
#define QM_KEY_SHOTS 6 // the key of the second page
#define QM_KEY_HUD 7   // the key of the HUD window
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
};

enum { QS_SENS = 40, QS_LIGHT, QS_GAMMA, QS_SOUND, QS_MUSIC, QS_GUNS, QS_TR_ALPHA, QS_TR_WIDTH, QS_TR_LENGTH, QS_SM_SIZE, QS_SM_ALPHA, QS_SM_TIME, QS_HUD_SIZE, QS_HUD_X, QS_HUD_Y, QS_HUD_ALPHA };
enum { QA_NONE = -1, QA_MAIN = QM_NUM_KEYS, QA_QUIT, QA_BACK, QA_CLOSE }; // after the keys 0..5, see Run

// the parts of the HUD that can be changed, and their usual places
static const struct { const char *label, *scale, *x, *y, *alpha; float defX, defY; } s_hud[] =
{
	{ "Score board", "hud_zscore_scale", "hud_zscore_x", "hud_zscore_y", "hud_zscore_alpha", 0.5f, 0.0f },
	{ "Health and armor", "hud_zvital_hp_scale", "hud_zvital_hp_x", "hud_zvital_hp_y", "hud_zvital_hp_alpha", 0.01f, 0.985f },
	{ "Ammo count", "hud_zvital_ammo_scale", "hud_zvital_ammo_x", "hud_zvital_ammo_y", "hud_zvital_ammo_alpha", 0.99f, 0.985f },
};
#define QM_HUD_PARTS 3

// its window: small, so the parts of the HUD around it can be seen
#define QH_X 120.0f
#define QH_Y 56.0f
#define QH_W 520.0f
#define QH_H 278.0f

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
		m_bShots = m_bHud = false;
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
	void Settings( void );
	void Shots( void );
	bool Cell( int id, float x, float y, float w, const char *label, bool on );
	void Sway( bool on );
	void Light( bool hold );

	int m_iShade;         // ui_ingame_shade while the light is changed, -1 = not touched
	bool m_bCheats;       // sv_cheats was switched on by the noclip switch
	bool m_bShots;        // second page: tracers and smoke
	bool m_bHud;          // small window for the HUD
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
	m_bShots = m_bHud = false;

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
	// the HUD window has no shade at all
	Light( m_bHud || (( m_iActive == QS_LIGHT || m_iActive == QS_GAMMA ) && ( in.down || in.released )));
	return true;
}

void CMenuPCQuick::Frame( void )
{
	if( m_bHud )
	{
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

	const bool hold = QM_Cvar( "cl_sniper_hold", 0 ) != 0;
	if( Switch( 27, 6, "Hold to aim (sniper)", hold )) QM_Set( "cl_sniper_hold", !hold );

	LabelWrap( 540, 308, 206, 36, "Noclip, guns: only on your own server" );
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
	if( !only || only == QS_HUD_SIZE ) DrawBar( QS_HUD_SIZE, y, "Size", s_hud[m_iHud].scale, 1, 0.3f, 3, 0.05f, 0, true );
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
		if( Cell( 90 + i, QH_X + 12 + i * 167.0f, 90, 162, s_hud[i].label, m_iHud == i ))
			m_iHud = i;

	const pcScheme_t &s = g_pcScheme;
	const float x0 = QH_X + 316, w = 192;
	const bool board = m_iHud == 0;
	const char *style = board ? "hud_zscore" : "hud_zvital";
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
	if( SwitchAt( 99, x0, 238, w, "Dark shade", back )) QM_Set( "hud_zscore_back", !back );

	if( Button( 100, x0, 284, 94, 38, "Default" ))
	{
		QM_Set( style, 1 );
		QM_Set( s_hud[m_iHud].scale, 1 );
		QM_Set( s_hud[m_iHud].x, s_hud[m_iHud].defX );
		QM_Set( s_hud[m_iHud].y, s_hud[m_iHud].defY );
		QM_Set( s_hud[m_iHud].alpha, 1 );
	}
	if( Button( 101, x0 + 98, 284, 94, 38, "Back", true )) what = QM_KEY_HUD;

	// moving the window by its title
	if( what == QA_NONE && !Modal() && !InRect( X( QH_X + QH_W - 32 ), Y( QH_Y + 4 ), U( 24 ), U( 24 )) && PressedIn( X( QH_X ), Y( QH_Y ), U( QH_W ), U( 30 )))
	{
		m_iActive = QM_ID_DRAG;
		m_iDragStartX = m_iDragX;
		m_iDragStartY = m_iDragY;
	}
	return what;
}

// returns what was tapped (QA_ or the number of the key)
int CMenuPCQuick::Contents( void )
{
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
		if( Key( i, 12, 36.0f + i * 39.0f, 198, 35 ))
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

static void PCQuick_Precache( void )
{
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
