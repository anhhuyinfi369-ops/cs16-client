/*
PCOptions.cpp -- [cs16-pcmenu] "Options" window in the style of CS 1.6 PC

Tabs: Multiplayer, Keyboard, Mouse, Touch, Audio, Video, Voice
OK = keep and save config, Cancel = put the old values back, Apply = save.
Used instead of the old Options page while ui_pcmenu is 1.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "PCWindow.h"
#include "KbActListModel.h"
#include "BMPUtils.h"
#include "utlstring.h"
#include "keydefs.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void PC_DrawCrosshairPreview( int x, int y, int w, int h, int background ); // PCCrosshair.cpp
void UI_Gloves_Menu( void ); // PCGloves.cpp
void UI_TouchEditor_Menu( void ); // PCTouchEditor.cpp
void UI_TouchLayouts_Menu( void );
void UI_ClassicOptions_Menu( void ); // old page (renamed in Configuration.cpp by the patch)

enum
{
	TAB_MULTIPLAYER = 0,
	TAB_CUSTOMIZE,
	TAB_KEYBOARD,
	TAB_MOUSE,
	TAB_TOUCH,
	TAB_AUDIO,
	TAB_VIDEO,
	TAB_VOICE,
	TAB_COUNT
};

static const char *s_tabNames[TAB_COUNT] = { "Multiplayer", "Customize", "Keyboard", "Mouse", "Touch", "Audio", "Video", "Voice" };

static const char *s_fpsL[] = { "30", "60", "72", "90", "100", "120", "144", "200", "300", "500" };
static const char *s_fpsV[] = { "30", "60", "72", "90", "100", "120", "144", "200", "300", "500" };

#define MSG_DEFAULT_KEYS 1
#define MSG_RESET_TOUCH  2

#define PCO_MAX_RENDERERS 8
#define PCO_MAX_LOGOS 64
#define PCO_MAX_MODELS 32

// spray colors of the PC version
static const char *s_logoColorL[] = { "Orange", "Yellow", "Blue", "Light blue", "Green", "Red", "Brown", "Light gray", "Dark gray" };
static const int s_logoColorRGB[][3] = {
	{ 255, 120, 24 }, { 225, 180, 24 }, { 0, 60, 255 }, { 0, 167, 255 }, { 0, 167, 0 },
	{ 255, 43, 0 }, { 123, 73, 0 }, { 100, 100, 100 }, { 36, 36, 36 } };
#define PCO_NUM_LOGO_COLORS 9

class CKeysModel : public CMenuKbActListModel
{
public:
	CKeysModel() : CMenuKbActListModel( VIEW_BINDINGS ) {}
};

class CMenuPCOptions : public CPCWindow
{
public:
	CMenuPCOptions() : CPCWindow( "CMenuPCOptions", "Options", 700, 500 )
	{
		m_iTab = 0;
		m_iKeySel = -1;
		m_bCapture = false;
		m_bBindsChanged = false;
		m_iNumRenderers = 0;
		m_iNumLogos = m_iLogo = m_iLogoColor = 0;
		m_bLogoChanged = m_bLogoColorable = false;
		m_hLogo = 0;
		m_iNumModels = 0;
		m_hModelPic = 0;
		m_szModelPic[0] = 0;
	}

	void Show() override;
	void ShowTouch( void ) { Show(); m_iTab = TAB_TOUCH; }
	void DrawContents( void ) override;
	void DrawListRow( int listId, int row, int x, int y, int w, int h, bool selected ) override;
	void OnMessage( int id, int button ) override;
	void OnClose( void ) override { Cancel(); }
	bool OnKey( int key, bool down ) override;
	bool KeyUp( int key ) override
	{
		if( OnKey( key, false )) return true;
		return CPCWindow::KeyUp( key );
	}

private:
	void InitWindow( void ) override;
	void Ok( void );
	void Cancel( void );
	void Apply( void );

	void TabMultiplayer( void );
	void TabKeyboard( void );
	void TabMouse( void );
	void TabTouch( void );
	void ResetTouch( void );
	void TabAudio( void );
	void TabVideo( void );
	void TabVoice( void );

	void UnbindCommand( const char *command );
	void ResetKeys( void );

	int m_iTab;

	// keyboard
	CKeysModel m_keys;
	pcListState_t m_keysList;
	int m_iKeySel;
	bool m_bCapture;
	bool m_bBindsChanged;

	// customize: spray logo + model
	void TabCustomize( void );
	void LoadLogos( void );
	void UpdateLogoImage( void );
	void WriteLogo( void );
	char m_logoName[PCO_MAX_LOGOS][64];
	bool m_logoPng[PCO_MAX_LOGOS];
	const char *m_logoLabels[PCO_MAX_LOGOS];
	int m_iNumLogos, m_iLogo, m_iLogoColor;
	bool m_bLogoChanged, m_bLogoColorable;
	HIMAGE m_hLogo;
	char m_modelName[PCO_MAX_MODELS][64];
	const char *m_modelLabels[PCO_MAX_MODELS];
	int m_iNumModels;
	HIMAGE m_hModelPic;
	char m_szModelPic[128];

	// video
	char m_rendShort[PCO_MAX_RENDERERS][32];
	char m_rendName[PCO_MAX_RENDERERS][64];
	const char *m_rendLabels[PCO_MAX_RENDERERS];
	const char *m_rendValues[PCO_MAX_RENDERERS];
	int m_iNumRenderers;
};

void CMenuPCOptions::InitWindow( void )
{
	m_iNumFields = 1;
	fields[0].iMaxLength = 32;
	fields[0].LinkCvar( "name" );
}

void CMenuPCOptions::Show( void )
{
	ForgetSavedCvars();
	m_bBindsChanged = false;
	m_bCapture = false;
	m_keys.Update();

	m_iNumRenderers = 0;
	for( int i = 0; i < PCO_MAX_RENDERERS; i++ )
	{
		if( !EngFuncs::GetRenderers( i, m_rendShort[i], sizeof( m_rendShort[0] ), m_rendName[i], sizeof( m_rendName[0] )))
			break;
		m_rendLabels[i] = m_rendName[i];
		m_rendValues[i] = m_rendShort[i];
		m_iNumRenderers++;
	}

	LoadLogos();

	CPCWindow::Show();
	fields[0].UpdateCvar( true );
}

void CMenuPCOptions::LoadLogos( void )
{
	int num = 0;
	char **files = EngFuncs::GetFilesList( "logos/*.*", &num, false );
	m_iNumLogos = 0;
	for( int i = 0; files && i < num && m_iNumLogos < PCO_MAX_LOGOS; i++ )
	{
		CUtlString f = files[i];
		bool png = f.BEndsWithCaseless( ".png" );
		if( !png && !f.BEndsWithCaseless( ".bmp" ))
			continue;
		char base[64];
		COM_FileBase( files[i], base, sizeof( base ));
		if( !stricmp( base, "remapped" ))
			continue;
		Q_strncpy( m_logoName[m_iNumLogos], base, sizeof( m_logoName[0] ));
		m_logoPng[m_iNumLogos] = png;
		m_logoLabels[m_iNumLogos] = m_logoName[m_iNumLogos];
		m_iNumLogos++;
	}

	m_iLogo = 0;
	const char *cur = EngFuncs::GetCvarString( "cl_logofile" );
	for( int i = 0; i < m_iNumLogos; i++ )
		if( !stricmp( cur, m_logoName[i] )) m_iLogo = i;

	// nearest PC color to the first stripe of cl_logocolor
	int r = 255, g = 120, b = 24;
	sscanf( EngFuncs::GetCvarString( "cl_logocolor" ), "%d %d %d", &r, &g, &b );
	int best = 0, bestD = 1 << 30;
	for( int i = 0; i < PCO_NUM_LOGO_COLORS; i++ )
	{
		int dr = r - s_logoColorRGB[i][0], dg = g - s_logoColorRGB[i][1], db = b - s_logoColorRGB[i][2];
		int d = dr * dr + dg * dg + db * db;
		if( d < bestD ) { bestD = d; best = i; }
	}
	m_iLogoColor = best;
	m_bLogoChanged = false;
	UpdateLogoImage();

	// player models
	m_iNumModels = 0;
	char **mfiles = EngFuncs::GetFilesList( "models/player/*", &num, false );
	for( int i = 0; mfiles && i < num && m_iNumModels < PCO_MAX_MODELS; i++ )
	{
		char name[64], path[256];
		COM_FileBase( mfiles[i], name, sizeof( name ));
		snprintf( path, sizeof( path ), "models/player/%s/%s.mdl", name, name );
		if( !EngFuncs::FileExists( path ))
			continue;
		Q_strncpy( m_modelName[m_iNumModels], name, sizeof( m_modelName[0] ));
		m_modelLabels[m_iNumModels] = m_modelName[m_iNumModels];
		m_iNumModels++;
	}
}

void CMenuPCOptions::UpdateLogoImage( void )
{
	m_hLogo = 0;
	m_bLogoColorable = false;
	if( m_iLogo < 0 || m_iLogo >= m_iNumLogos )
		return;

	char path[256];
	snprintf( path, sizeof( path ), "logos/%s.%s", m_logoName[m_iLogo], m_logoPng[m_iLogo] ? "png" : "bmp" );
	m_hLogo = EngFuncs::PIC_Load( path, 0 );
	if( !m_logoPng[m_iLogo] )
	{
		CBMP *bmp = CBMP::LoadFile( path );
		if( bmp )
		{
			m_bLogoColorable = bmp->GetBitmapHdr()->bitsPerPixel == 8;
			delete bmp;
		}
	}
}

// same steps as the old Customize page (PlayerSetup.cpp)
void CMenuPCOptions::WriteLogo( void )
{
	if( !m_bLogoChanged || m_iLogo < 0 || m_iLogo >= m_iNumLogos )
		return;

	char path[256];
	snprintf( path, sizeof( path ), "logos/%s.%s", m_logoName[m_iLogo], m_logoPng[m_iLogo] ? "png" : "bmp" );

	EngFuncs::DeleteFile( "logos/remapped.png" );
	EngFuncs::DeleteFile( "logos/remapped.bmp" );

	if( m_logoPng[m_iLogo] )
	{
		int len;
		void *afile = EngFuncs::COM_LoadFile( path, &len );
		if( !afile ) return;
		EngFuncs::COM_SaveFile( "logos/remapped.png", afile, len );
		EngFuncs::COM_FreeFile( afile );
		EngFuncs::CvarSetString( "cl_logoext", "png" );
	}
	else
	{
		CBMP *bmp = CBMP::LoadFile( path );
		if( !bmp ) return;
		if( m_bLogoColorable )
		{
			byte rgb[3] = { (byte)s_logoColorRGB[m_iLogoColor][0], (byte)s_logoColorRGB[m_iLogoColor][1], (byte)s_logoColorRGB[m_iLogoColor][2] };
			bmp->RemapLogo( 1, rgb, false );
		}
		bmp->Save( "logos/remapped.bmp" );
		EngFuncs::CvarSetString( "cl_logoext", "bmp" );
		delete bmp;
	}

	if( m_bLogoColorable )
	{
		char c[32];
		snprintf( c, sizeof( c ), "%d %d %d", s_logoColorRGB[m_iLogoColor][0], s_logoColorRGB[m_iLogoColor][1], s_logoColorRGB[m_iLogoColor][2] );
		EngFuncs::CvarSetString( "cl_logocolor", c );
	}
	EngFuncs::CvarSetString( "cl_logofile", m_logoName[m_iLogo] );
	EngFuncs::CvarSetValue( "@cl_logoupdate", !EngFuncs::GetCvarFloat( "@cl_logoupdate" ));
	m_bLogoChanged = false;
}

void CMenuPCOptions::Apply( void )
{
	fields[0].WriteCvar();
	WriteLogo();
	EngFuncs::ClientCmd( false, "host_writeconfig\n" );
	ForgetSavedCvars();
	m_bBindsChanged = false;
}

void CMenuPCOptions::Ok( void )
{
	Apply();
	Hide();
}

void CMenuPCOptions::Cancel( void )
{
	RestoreCvars();
	if( m_bBindsChanged )
		EngFuncs::ClientCmd( true, "exec keyboard\n" );
	m_bBindsChanged = false;
	Hide();
}

// ---------------------------------------------------------------------------
void CMenuPCOptions::DrawContents( void )
{
	// page border + tabs
	PC_Bevel( X( 10 ), Y( 57 ), U( 680 ), U( 395 ), false );
	int t = Tabs( 12, 32, s_tabNames, TAB_COUNT, m_iTab );
	if( t != m_iTab )
	{
		m_iTab = t;
		m_iKeySel = -1;
	}

	switch( m_iTab )
	{
	case TAB_MULTIPLAYER: TabMultiplayer(); break;
	case TAB_CUSTOMIZE: TabCustomize(); break;
	case TAB_KEYBOARD: TabKeyboard(); break;
	case TAB_MOUSE: TabMouse(); break;
	case TAB_TOUCH: TabTouch(); break;
	case TAB_AUDIO: TabAudio(); break;
	case TAB_VIDEO: TabVideo(); break;
	case TAB_VOICE: TabVoice(); break;
	}

	if( Button( 900, 438, 464, 80, 24, "OK", true )) Ok();
	else if( Button( 901, 524, 464, 80, 24, "Cancel" )) Cancel();
	else if( Button( 902, 610, 464, 80, 24, "Apply" )) Apply();

	if( m_bCapture )
	{
		const pcScheme_t &s = g_pcScheme;
		UI_FillRect( 0, 0, (int)ScreenWidth, (int)ScreenHeight, PackRGBA( 0, 0, 0, 90 ));
		int w = U( 320 ), h = U( 90 );
		int x = wx + ( ww - w ) / 2, y = wy + ( wh - h ) / 2;
		PC_Window( x, y, w, h, "Keyboard", TitleFont(), U( 26 ));
		PC_Text( Font(), x, y + U( 30 ), w, U( 50 ), "Press a key or button (ESC = cancel)", s.text, QM_CENTER );
	}
}

// ---------------------------------------------------------------------------
void CMenuPCOptions::TabMultiplayer( void )
{
	Label( 28, 72, "Crosshair appearance" );
	PC_DrawCrosshairPreview( X( 28 ), Y( 90 ), U( 210 ), U( 150 ), 0 );
	if( Button( 14, 28, 252, 210, 28, "Customize crosshair..." )) UI_Crosshair_Menu();

	Label( 28, 300, "Gloves" );
	if( Button( 15, 28, 320, 210, 28, "Change gloves..." )) UI_Gloves_Menu();

	Label( 360, 72, "Game" );
	CheckCvar( 20, 360, 94, "Auto-switch to new weapon", "_cl_autowepswitch" );
	CheckCvar( 21, 360, 118, "Left-handed weapons", "cl_righthand", true );
	CheckCvar( 23, 360, 142, "Center player names", "hud_centerid" );
	CheckCvar( 24, 360, 166, "Allow downloads", "cl_allowdownload" );
	CheckCvar( 25, 360, 190, "Auto-help", "_ah" );

	if( Button( 26, 360, 230, 150, 24, "Advanced..." )) UI_GameOptions_Menu();
}

// ---------------------------------------------------------------------------
void CMenuPCOptions::TabCustomize( void )
{
	const pcScheme_t &s = g_pcScheme;

	Label( 28, 72, "Player name" );
	Field( 0, 28, 90, 260, 22 );

	// spray
	Label( 28, 130, "Spray paint image" );
	int px = X( 28 ), py = Y( 148 ), ps = U( 110 );
	PC_Box( px, py, ps, ps, s.bgDark, true );
	if( m_hLogo )
	{
		int r = 255, g = 255, b = 255;
		if( m_bLogoColorable )
		{
			r = s_logoColorRGB[m_iLogoColor][0];
			g = s_logoColorRGB[m_iLogoColor][1];
			b = s_logoColorRGB[m_iLogoColor][2];
		}
		EngFuncs::PIC_Set( m_hLogo, r, g, b );
		EngFuncs::PIC_DrawTrans( px + U( 7 ), py + U( 7 ), ps - U( 14 ), ps - U( 14 ));
	}
	else
		PC_Text( Font(), px, py, ps, ps, "No logo", s.textDim, QM_CENTER );

	if( m_iNumLogos > 0 )
	{
		if( Drop( 110, 150, 148, 170, NULL, m_logoLabels, m_iNumLogos, m_iLogo ))
		{
			m_bLogoChanged = true;
			UpdateLogoImage();
		}
		if( m_bLogoColorable )
		{
			if( Drop( 111, 150, 182, 170, NULL, s_logoColorL, PCO_NUM_LOGO_COLORS, m_iLogoColor ))
				m_bLogoChanged = true;
		}
		else
			LabelWrap( 150, 184, 170, 40, "Color: only for 8-bit BMP sprays" );
	}
	else
		LabelWrap( 150, 150, 170, 60, "No sprays found in logos/" );

	if( Button( 112, 28, 278, 150, 24, "More..." )) UI_PlayerSetup_Menu();

	// model
	Label( 360, 72, "Player model" );
	if( m_iNumModels > 0 )
	{
		const char *cur = EngFuncs::GetCvarString( "model" );
		int sel = -1;
		for( int i = 0; i < m_iNumModels; i++ )
			if( !stricmp( cur, m_modelName[i] )) sel = i;
		if( Drop( 113, 360, 90, 170, NULL, m_modelLabels, m_iNumModels, sel ) && sel >= 0 )
			SetCvarString( "model", m_modelName[sel] );

		// thumbnail models/player/<name>/<name>.bmp
		char pic[128];
		snprintf( pic, sizeof( pic ), "models/player/%s/%s.bmp", cur, cur );
		if( strcmp( pic, m_szModelPic ))
		{
			Q_strncpy( m_szModelPic, pic, sizeof( m_szModelPic ));
			m_hModelPic = EngFuncs::FileExists( pic ) ? EngFuncs::PIC_Load( pic, 0 ) : 0;
		}
		int mx = X( 360 ), my = Y( 124 ), mw = U( 170 ), mh = U( 160 );
		PC_Box( mx, my, mw, mh, s.bgDark, true );
		if( m_hModelPic )
		{
			EngFuncs::PIC_Set( m_hModelPic, 255, 255, 255 );
			EngFuncs::PIC_DrawTrans( mx + U( 5 ), my + U( 5 ), mw - U( 10 ), mh - U( 10 ));
		}
		else
			PC_Text( Font(), mx, my, mw, mh, cur, s.textDim, QM_CENTER );
	}
	else
		Label( 360, 92, "No player models found", true );

	CheckCvar( 114, 360, 300, "High quality models", "cl_himodels" );
	LabelWrap( 28, 330, 640, 40, "The spray is saved when you press OK or Apply. In Counter-Strike the server picks the player model from your team and class." );
}

// ---------------------------------------------------------------------------
void CMenuPCOptions::DrawListRow( int listId, int row, int x, int y, int w, int h, bool selected )
{
	const pcScheme_t &s = g_pcScheme;
	if( row < 0 || row >= m_keys.entries.Count() )
		return;
	const CMenuKbActListModel::entry_t &e = m_keys.entries[row];
	HFont f = Font();
	unsigned int col = selected ? s.selText : s.text;

	if( !e.bind[0] )
	{
		// group title
		PC_Text( f, x + U( 6 ), y, w, h, e.display, s.accent, QM_LEFT );
		return;
	}
	PC_Text( f, x + U( 14 ), y, w / 2 - U( 16 ), h, e.display, col, QM_LEFT );
	PC_Text( f, x + w / 2, y, w / 4, h, e.first, col, QM_LEFT );
	PC_Text( f, x + w * 3 / 4, y, w / 4, h, e.second, col, QM_LEFT );
}

void CMenuPCOptions::UnbindCommand( const char *command )
{
	const size_t len = strlen( command );
	for( int i = 0; ; i++ )
	{
		const char *str = EngFuncs::KeynumToString( i );
		if( !strcmp( str, "<OUT OF RANGE>" ))
			break;
		const char *b = EngFuncs::KEY_GetBinding( i );
		if( b && !strncmp( b, command, len ))
			EngFuncs::KEY_SetBinding( i, "" );
		if( i > 1024 ) break;
	}
}

void CMenuPCOptions::ResetKeys( void )
{
	char *afile = (char *)EngFuncs::COM_LoadFile( "gfx/shell/kb_def.lst", NULL );
	if( !afile )
	{
		Message( 0, "Keyboard", "gfx/shell/kb_def.lst not found.", "OK" );
		return;
	}
	EngFuncs::ClientCmd( true, "unbindall" );

	char *p = afile;
	char token[1024];
	while(( p = EngFuncs::COM_ParseFile( p, token, sizeof( token ))) != NULL )
	{
		char key[32];
		Q_strncpy( key, token, sizeof( key ));
		p = EngFuncs::COM_ParseFile( p, token, sizeof( token ));
		if( !p ) break;
		if( key[0] == '\\' && key[1] == '\\' ) { key[0] = '\\'; key[1] = 0; }
		char cmd[1100];
		snprintf( cmd, sizeof( cmd ), "bind \"%s\" \"%s\"\n", key, token );
		EngFuncs::ClientCmd( true, cmd );
	}
	EngFuncs::COM_FreeFile( afile );
	m_bBindsChanged = true;
	m_keys.Update();
}

void CMenuPCOptions::TabKeyboard( void )
{
	const pcScheme_t &s = g_pcScheme;
	// header
	int hx = X( 28 ), hw = U( 644 - 16 );
	PC_Box( X( 28 ), Y( 72 ), U( 644 ), U( 20 ), s.bg, false );
	PC_Text( Font(), hx + U( 8 ), Y( 72 ), hw / 2, U( 20 ), "Action", s.text, QM_LEFT );
	PC_Text( Font(), hx + hw / 2, Y( 72 ), hw / 4, U( 20 ), "Key", s.text, QM_LEFT );
	PC_Text( Font(), hx + hw * 3 / 4, Y( 72 ), hw / 4, U( 20 ), "Alternate", s.text, QM_LEFT );

	bool dbl = false;
	int rows = m_keys.entries.Count();
	int clicked = List( 1, 28, 92, 644, 306, rows, 20, m_iKeySel, m_keysList, dbl );
	if( clicked >= 0 )
	{
		m_iKeySel = clicked;
		if( dbl && m_keys.entries[clicked].bind[0] )
			m_bCapture = true;
	}

	bool usable = m_iKeySel >= 0 && m_iKeySel < rows && m_keys.entries[m_iKeySel].bind[0];
	if( Button( 30, 28, 408, 120, 24, "Use defaults" ))
		Message( MSG_DEFAULT_KEYS, "Keyboard", "Restore the default key bindings?", "OK", "Cancel" );
	if( Button( 31, 448, 408, 108, 24, "Edit key", false, usable ))
		m_bCapture = true;
	if( Button( 32, 564, 408, 108, 24, "Clear key", false, usable ))
	{
		UnbindCommand( m_keys.entries[m_iKeySel].bind );
		m_bBindsChanged = true;
		m_keys.Update();
		EngFuncs::PlayLocalSound( uiStatic.sounds[SND_REMOVEKEY] );
	}
}

bool CMenuPCOptions::OnKey( int key, bool down )
{
	if( !m_bCapture )
		return false;

	if( down )
		return true; // wait for the key to go up, like the old menu

	m_bCapture = false;
	if( key == K_ESCAPE || key == '`' || key == '~' || m_iKeySel < 0 || m_iKeySel >= m_keys.entries.Count() )
	{
		EngFuncs::PlayLocalSound( uiStatic.sounds[SND_BUZZ] );
		return true;
	}

	const char *bind = m_keys.entries[m_iKeySel].bind;
	int keys[2];
	CMenuKbActListModel::LookupBoundKeys( bind, keys );
	if( keys[1] != -1 )
		UnbindCommand( bind );

	char cmd[256];
	snprintf( cmd, sizeof( cmd ), "bind \"%s\" \"%s\"\n", EngFuncs::KeynumToString( key ), bind );
	EngFuncs::ClientCmd( true, cmd );
	m_bBindsChanged = true;
	m_keys.Update();
	EngFuncs::PlayLocalSound( uiStatic.sounds[SND_LAUNCH] );
	return true;
}

void CMenuPCOptions::OnMessage( int id, int button )
{
	if( id == MSG_DEFAULT_KEYS && button == 0 )
		ResetKeys();
	else if( id == MSG_RESET_TOUCH && button == 0 )
		ResetTouch();
}

// ---------------------------------------------------------------------------
void CMenuPCOptions::TabMouse( void )
{
	SliderCvar( 40, 28, 92, 300, "Mouse sensitivity", "sensitivity", 0.1f, 20.0f, 0.1f, 1 );

	bool reverse = EngFuncs::GetCvarFloat( "m_pitch" ) < 0.0f;
	if( Check( 41, 28, 136, "Reverse mouse", reverse ))
	{
		float p = EngFuncs::GetCvarFloat( "m_pitch" );
		if( p == 0.0f ) p = 0.022f;
		SetCvarValue( "m_pitch", reverse ? -fabs( p ) : fabs( p ));
	}
	if( CheckCvar( 42, 28, 160, "Mouse filter", "look_filter" ) && EngFuncs::GetCvarString( "m_filter" )[0] )
		SetCvarValue( "m_filter", EngFuncs::GetCvarFloat( "look_filter" ));
	CheckCvar( 43, 28, 184, "Raw input", "m_rawinput" );
	CheckCvar( 44, 28, 208, "Auto-aim", "sv_aim" );
	CheckCvar( 45, 28, 232, "Show crosshair", "crosshair" );
	CheckCvar( 46, 28, 256, "Look spring", "lookspring" );
	CheckCvar( 47, 28, 280, "Look strafe", "lookstrafe" );

	if( Button( 48, 360, 92, 150, 24, "Input devices..." )) UI_InputDevices_Menu();
	if( Button( 49, 360, 124, 150, 24, "Joystick..." )) UI_GamePad_Menu();
}

void CMenuPCOptions::TabTouch( void )
{
	CheckCvar( 50, 28, 76, "Enable touch", "touch_enable" );
	CheckCvar( 51, 28, 100, "Ignore mouse", "m_ignore" );
	CheckCvar( 52, 28, 124, "Avoid screen notch", "touch_safearea" );
	CheckCvar( 53, 28, 148, "Look acceleration", "touch_nonlinear_look" );
	CheckCvar( 54, 28, 172, "Show grid in editor", "touch_grid_enable" );

	SliderCvar( 55, 360, 92, 300, "Look X", "touch_yaw", 50, 500, 5, 0 );
	SliderCvar( 56, 360, 146, 300, "Look Y", "touch_pitch", 50, 500, 5, 0 );
	SliderCvar( 57, 360, 200, 300, "Side zone", "touch_sidezone", 0.02f, 1.0f, 0.02f, 2 );
	SliderCvar( 58, 360, 254, 300, "Forward zone", "touch_forwardzone", 0.02f, 1.0f, 0.02f, 2 );

	if( Button( 59, 28, 208, 230, 30, "Customize touch buttons..." )) UI_TouchEditor_Menu();
	if( Button( 62, 28, 246, 230, 30, "Choose a touch layout..." )) UI_TouchLayouts_Menu();
	if( Button( 61, 28, 284, 230, 30, "Gyroscope..." )) UI_MobileGyro_Menu();
	SliderCvar( 63, 28, 348, 230, "Grid lines", "touch_grid_count", 25, 100, 5, 0 );
	if( Button( 60, 28, 404, 230, 26, "Reset sensitivity" ))
		Message( MSG_RESET_TOUCH, "Options", "Reset sensitivity options?", "OK", "Cancel" );

	// look acceleration
	SliderCvar( 64, 360, 308, 300, "Power factor", "touch_pow_factor", 1.0f, 1.7f, 0.05f, 2 );
	SliderCvar( 65, 360, 362, 300, "Power multiplier", "touch_pow_mult", 100, 1000, 10, 0 );
	SliderCvar( 66, 360, 416, 300, "Exponent", "touch_exp_mult", 0, 100, 1, 0 );
}

void CMenuPCOptions::ResetTouch( void )
{
	SetCvarValue( "touch_pitch", 90 );
	SetCvarValue( "touch_yaw", 120 );
	SetCvarString( "touch_forwardzone", "0.06" );
	SetCvarString( "touch_sidezone", "0.06" );
	SetCvarValue( "touch_grid_enable", 1 );
	SetCvarValue( "touch_grid_count", 50 );
	SetCvarValue( "touch_nonlinear_look", 0 );
	SetCvarString( "touch_pow_factor", "1.3" );
	SetCvarValue( "touch_pow_mult", 400 );
	SetCvarValue( "touch_exp_mult", 0 );
}

void CMenuPCOptions::TabAudio( void )
{
	SliderCvar( 70, 28, 92, 300, "Sound effect volume", "volume", 0.0f, 1.0f, 0.05f, 2, true );
	SliderCvar( 71, 28, 148, 300, "Music volume", "MP3Volume", 0.0f, 1.0f, 0.05f, 2, true );
	SliderCvar( 72, 28, 204, 300, "HEV suit volume", "suitvolume", 0.0f, 1.0f, 0.05f, 2, true );

	CheckCvar( 73, 360, 76, "Disable DSP effects", "room_off" );
	CheckCvar( 74, 360, 100, "Use Alpha DSP effects", "dsp_coeff_table" );
	CheckCvar( 75, 360, 124, "Mute when inactive", "snd_mute_losefocus" );
	CheckCvar( 76, 360, 148, "Enable vibration", "vibration_enable" );
	SliderCvar( 77, 360, 204, 300, "Vibration", "vibration_length", 0.0f, 5.0f, 0.05f, 2 );
}

void CMenuPCOptions::TabVideo( void )
{
	if( m_iNumRenderers > 0 )
	{
		DropCvar( 80, 28, 92, 220, "Renderer (restart to apply)", m_rendLabels, m_rendValues, m_iNumRenderers, "r_refdll" );
	}
	SliderCvar( 81, 28, 148, 300, "Gamma", "gamma", 1.8f, 3.0f, 0.03f, 2, true );
	SliderCvar( 82, 28, 204, 300, "Brightness", "brightness", 0.0f, 3.0f, 0.075f, 2, true );
	SliderCvar( 83, 28, 260, 300, "Screen size", "viewsize", 30.0f, 120.0f, 10.0f, 0 );
	DropCvar( 84, 28, 318, 120, "FPS limit", s_fpsL, s_fpsV, 10, "fps_max" );

	// [cs16-quickmenu] cl_dll/mapdetail.cpp: it switches r_detailtextures itself, so this replaces that check box
	static const char *grainL[] = { "Off", "Faint", "Medium", "Strong" }, *shapeL[] = { "Like the screen", "4:3", "16:9" }, *values[] = { "0", "1", "2", "3" };
	DropCvar( 85, 170, 318, 158, "Sharper map textures", grainL, values, 4, "cl_map_detail" );
	DropCvar( 97, 28, 376, 130, "Picture shape", shapeL, values, 3, "cl_aspect" );
	CheckCvar( 98, 28, 410, "Stretch over the whole screen", "cl_aspect_stretch" );

	CheckCvar( 86, 360, 76, "Use VBO", "gl_vbo" );
	CheckCvar( 87, 360, 100, "Water ripples", "r_ripple" );
	CheckCvar( 88, 360, 124, "Overbrights", "gl_overbright" );
	CheckCvar( 89, 360, 148, "Texture filtering", "gl_texture_nearest", true );
	CheckCvar( 90, 360, 172, "Auto scale HUD", "hud_scale" );
	CheckCvar( 91, 360, 196, "Vertical sync", "gl_vsync" );
	CheckCvar( 92, 360, 220, "Show FPS", "cl_showfps" );

	// menu language (mainui strings are loaded when the game starts)
	// ui_vietnamese: 0 = English, 1 = Tieng Viet, 2 = Simplified Chinese ([cs16-zh], "Chinese" is translated by L())
	static const char *langs[3] = { "English", "Tiếng Việt", "Chinese" };
	int lang = (int)EngFuncs::GetCvarFloat( "ui_vietnamese" );
	if( lang < 0 || lang > 2 ) lang = 0;
	if( Drop( 93, 360, 300, 200, "Language (restart the game to apply)", langs, 3, lang ))
	{
		SetCvarValue( "ui_vietnamese", (float)lang );
		// Advanced Settings follows (ui_adv_lang 0 = Vietnamese, 1 = English, 2 = Chinese)
		SetCvarValue( "ui_adv_lang", lang == 1 ? 0.0f : lang == 2 ? 2.0f : 1.0f );
		Message( 94, "Language", "Restart the game to apply changes", "OK" );
	}

	// sizes of the menu (also: ui_pc_menuscale / ui_pc_winscale in the console)
	SliderCvar( 95, 360, 360, 300, "Main menu size", "ui_pc_menuscale", 0.6f, 2.0f, 0.05f, 2 );
	SliderCvar( 96, 360, 412, 300, "Window size", "ui_pc_winscale", 0.6f, 1.6f, 0.05f, 2 );
}

void CMenuPCOptions::TabVoice( void )
{
	CheckCvar( 100, 28, 76, "Enable voice in this mod", "voice_modenable" );
	SliderCvar( 101, 28, 128, 300, "Voice transmit volume", "voice_transmit_scale", 0.0f, 1.0f, 0.05f, 2, true );
	SliderCvar( 102, 28, 184, 300, "Voice receive volume", "voice_scale", 0.0f, 1.0f, 0.05f, 2, true );
	LabelWrap( 28, 228, 600, 40, "Uses the Opus codec: open, royalty-free, highly versatile audio codec." );
}

// ---------------------------------------------------------------------------
static CMenuPCOptions *s_pPCOptions = NULL;

static void PCOptions_Precache( void ) { s_pPCOptions = new CMenuPCOptions(); }
static void PCOptions_Shutdown( void ) { delete s_pPCOptions; s_pPCOptions = NULL; }
static void PCOptions_Show( void ) { if( s_pPCOptions ) s_pPCOptions->Show(); }

ADD_MENU4( menu_pcoptions, PCOptions_Precache, PCOptions_Show, PCOptions_Shutdown );

void UI_Options_Menu( void )
{
	if( s_pPCOptions && PC_Active( ))
		s_pPCOptions->Show();
	else
		UI_ClassicOptions_Menu();
}

// Touch tab, also from the old menu pages
void UI_PCOptions_Touch( void )
{
	if( s_pPCOptions )
		s_pPCOptions->ShowTouch();
}
