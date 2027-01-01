/*
PCTouchEditor.cpp -- [cs16-touchmenu] touch button editor in the style of CS 1.6 PC

The touch buttons are shown full screen, where they are in the game:
tap = select, drag = move, drag the square at its corner = resize. A small window
(drag it by its title, or hide it) has the settings of the selected button:
position, look, action, and tools for the whole layout.

The engine does not tell the menu where the buttons are, so the layout is read
from a file written by "touch_exportconfig". Everything is done on a copy:
nothing changes in the game before Save (touch_removebutton / touch_addbutton,
then touch_writeconfig), so Cancel only has to close the window.

The second window (ui_touchlayouts) chooses a ready-made layout or a profile
of the player from small pictures of the whole screen.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "PCWindow.h"
#include "mobility_int.h"
#include "utlvector.h"
#include "KbActListModel.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#ifndef TOUCH_FL_COMMAND_LATCH
#define TOUCH_FL_COMMAND_LATCH ( 1U << 12 )
#endif
#ifndef TOUCH_FL_STICK
#define TOUCH_FL_STICK ( 1U << 11 )
#endif

// the editor of the engine; its button opens this editor now
#define PTE_ENGINE_EDITOR "touch_enableedit"
#define PTE_THIS_EDITOR   "ui_touchbuttons"
// [cs16-quickmenu] button of the quick menu (PCQuickMenu.cpp)
#define PTE_QUICKMENU     "ui_quickmenu"
#define PTE_QUICKPIC      "touch/gfx/quickmenu"

#define PTE_MAX_BUTTONS 120
#define PTE_MAX_UNDO    24
#define PTE_MAX_ICONS   512
#define PTE_MAX_LAYOUTS 48
#define PTE_TMPFILE     "touch_editor_tmp.cfg"
#define PTE_OLDFILE     "touch_editor_old.cfg"
#define PTE_MAX_ACTIONS PCW_MAX_DROP

struct tbutton_t
{
	char name[32];
	char tex[128];
	char cmd[256];
	float x1, y1, x2, y2; // 0..1, y in units of the touch profile
	int c[4];
	int flags;

	bool Zone( void ) const // big areas without a picture: walk / look
	{
		return !strcmp( cmd, "_look" ) || !strcmp( cmd, "_move" );
	}
	bool operator==( const tbutton_t &o ) const
	{
		return !strcmp( name, o.name ) && !strcmp( tex, o.tex ) && !strcmp( cmd, o.cmd )
			&& x1 == o.x1 && y1 == o.y1 && x2 == o.x2 && y2 == o.y2
			&& c[0] == o.c[0] && c[1] == o.c[1] && c[2] == o.c[2] && c[3] == o.c[3] && flags == o.flags;
	}
};

typedef CUtlVector<tbutton_t> tlayout_t;

struct taction_t { const char *label, *cmd, *tex; };
static const taction_t s_actions[] =
{
	{ "Fire", "+attack", "touch/gfx/attack" },
	{ "Second fire / zoom", "+attack2", "touch/gfx/attack2" },
	{ "Iron sight", "+ads", "touch/ads/ads" },
	{ "Reload", "+reload", "touch/gfx/reload" },
	{ "Jump", "+jump", "touch/gfx/jump" },
	{ "Duck (hold)", "+duck", "touch/gfx/duck" },
	{ "Duck (tap on / off)", "crouchtoggle", "touch/gfx/duck" },
	{ "Walk slowly", "+speed", "touch/gfx/walk" },
	{ "Use / open door", "+use", "touch/gfx/use" },
	{ "Inspect weapon", "inspect", "touch/gfx/inspect" },
	{ "Drop weapon", "drop", "touch/gfx/drop" },
	{ "Buy", "buy", "touch/gfx/buy" },
	{ "Primary weapon", "slot1", "touch/gfx/w_rifle" },
	{ "Pistol", "slot2", "touch/gfx/w_pistol" },
	{ "Knife", "slot3", "touch/gfx/w_knife" },
	{ "Grenades", "slot4", "touch/gfx/w_grenade" },
	{ "C4 bomb", "slot5", "touch/gfx/w_c4" },
	{ "Last weapon", "lastinv", "touch/gfx/lastinv" },
	{ "Next weapon", "invnext", "touch/gfx/right" },
	{ "Previous weapon", "invprev", "touch/gfx/left" },
	{ "Kick", "+kick", "touch/kick/kick" },
	{ "Gun shove", "+shove", "touch/shove/shove" },
	{ "Slide", "+slide", "touch/slide/slide" },
	{ "Teleport gate", "+portal", "touch/portal/portal" },
	{ "Wall portal", "portal2", "touch/portal2/portal2" },
	{ "Third person camera", "cam_toggle", "touch/emotes/camera" },
	{ "Gyroscope (hold)", "+gyro", "" },
	{ "Flashlight", "impulse 100", "touch/gfx/flaghtlight" },
	{ "Night vision", "nightvision", "touch/gfx/nightvision" },
	{ "Spray logo", "impulse 201", "touch/gfx/spraypaint" },
	{ "Voice chat", "+voicerecord", "touch/gfx/voicechat" },
	{ "Chat to everyone", "messagemode", "touch/gfx/chat_all" },
	{ "Chat to team", "messagemode2", "touch/gfx/chat_team" },
	{ "Radio", "showvguimenu 38", "touch/gfx/radio" },
	{ "Scoreboard", "scoreboard", "touch/gfx/score" },
	{ "Change team", "chooseteam", "touch/gfx/change_team" },
	{ "Bot menu", "exec touch/bots/bots", "touch/gfx/botmenu" },
	{ "Command menu", "exec touch/cmd/cmd", "touch/gfx/cmdmenu" },
	{ "Game menu", "cancelselect", "touch/gfx/exit" },
	{ "Quick menu", PTE_QUICKMENU, PTE_QUICKPIC }, // [cs16-quickmenu]
	{ "Edit touch buttons", "ui_touchbuttons", "touch/gfx/settings" },
	{ "Walk joystick", "_joy", "touch/gfx/joy" },
	{ "Direction pad", "_dpad", "touch/gfx/dpad" },
};
#define NUM_ACTIONS ( (int)( sizeof( s_actions ) / sizeof( s_actions[0] )))

static const int s_tcolors[][3] =
{
	{ 255, 255, 255 }, { 255, 170, 60 }, { 255, 230, 80 }, { 120, 255, 120 }, { 90, 230, 255 },
	{ 110, 160, 255 }, { 220, 130, 255 }, { 255, 90, 90 }, { 150, 150, 150 },
};
#define NUM_TCOLORS ( (int)( sizeof( s_tcolors ) / sizeof( s_tcolors[0] )))

enum { TTAB_POS = 0, TTAB_LOOK, TTAB_ACTION, TTAB_MORE, TTAB_LAYOUT, TTAB_COUNT };
static const char *s_ttabs[TTAB_COUNT] = { "Position", "Look", "Action", "More", "Layout" };

enum { TMSG_CLOSE = 1, TMSG_LOAD, TMSG_ERROR, TMSG_RESET };

// ---------------------------------------------------------------------------
// layout files
// ---------------------------------------------------------------------------
// one word of a config line ("..." with \" inside); false at the end of the line
static bool NextWord( const char *&p, char *out, int size )
{
	while( *p == ' ' || *p == '\t' || *p == '\r' ) p++;
	if( !*p || *p == '\n' || ( p[0] == '/' && p[1] == '/' ))
		return false;

	int n = 0;
	bool quoted = *p == '"';
	if( quoted ) p++;
	while( *p && *p != '\n' )
	{
		if( quoted && p[0] == '\\' && p[1] == '"' ) p++;
		else if( quoted ? *p == '"' : ( *p == ' ' || *p == '\t' || *p == '\r' )) break;
		if( n < size - 1 ) out[n++] = *p;
		p++;
	}
	if( quoted && *p == '"' ) p++;
	out[n] = 0;
	return true;
}

// "$$" is written for "$" while cmd_scripting is on
static void Unescape( char *s )
{
	if( EngFuncs::GetCvarFloat( "cmd_scripting" ) == 0.0f )
		return;
	char *d = s;
	while( *s )
	{
		if( s[0] == '$' && s[1] == '$' ) s++;
		*d++ = *s++;
	}
	*d = 0;
}

static float ScreenRatio( void )
{
	return (float)ScreenHeight / ScreenWidth;
}

// reads the touch_addbutton lines. ratio: of the file (touch_aspectratio), 0 = not in the file
static bool ReadLayout( const char *file, tlayout_t &list, float &ratio )
{
	int len = 0;
	byte *data = EngFuncs::COM_LoadFile( file, &len );
	list.RemoveAll();
	ratio = 0.0f;
	if( !data )
		return false;

	char *text = new char[len + 1]; // the file may end without a zero
	memcpy( text, data, len );
	text[len] = 0;
	EngFuncs::COM_FreeFile( data );

	for( const char *p = text; *p; )
	{
		char w[14][256];
		int n = 0;
		while( n < 14 && NextWord( p, w[n], sizeof( w[0] ))) n++;
		while( *p && *p != '\n' ) p++;
		if( *p ) p++;

		if( n >= 2 && !stricmp( w[0], "touch_aspectratio" ))
		{
			ratio = atof( w[1] );
			if( ratio < 0.25f ) ratio = 0.0f; // same limit as the engine
			continue;
		}
		if( n < 8 || stricmp( w[0], "touch_addbutton" ) || list.Count() >= PTE_MAX_BUTTONS )
			continue;

		tbutton_t b;
		memset( &b, 0, sizeof( b ));
		Unescape( w[3] );
		Q_strncpy( b.name, w[1], sizeof( b.name ));
		Q_strncpy( b.tex, w[2], sizeof( b.tex ));
		Q_strncpy( b.cmd, w[3], sizeof( b.cmd ));
		b.x1 = atof( w[4] ); b.y1 = atof( w[5] ); b.x2 = atof( w[6] ); b.y2 = atof( w[7] );
		for( int i = 0; i < 4; i++ ) b.c[i] = n >= 12 ? atoi( w[8 + i] ) : 255;
		if( n >= 13 ) b.flags = atoi( w[12] );
		if( n >= 14 && atof( w[13] ) > 0.0f && b.tex[0] != '#' ) // height from the width
			b.y2 = b.y1 + ( b.x2 - b.x1 ) / ( ratio > 0.0f ? ratio : ScreenRatio( )) * atof( w[13] );
		if( b.flags & TOUCH_FL_CLIENT )
			continue;
		if( !strcmp( b.cmd, PTE_ENGINE_EDITOR ))
			Q_strncpy( b.cmd, PTE_THIS_EDITOR, sizeof( b.cmd ));

		// a later line with the same name replaces the earlier one
		for( int i = 0; i < list.Count(); i++ )
			if( !strcmp( list[i].name, b.name )) { list.Remove( i ); break; }
		list.AddToTail( b );
	}
	delete[] text;
	return list.Count() > 0;
}

static bool PictureExists( const char *tex )
{
	char f[160];
	static const char *const ext[] = { "png", "tga", "bmp" };
	for( int i = 0; i < 3; i++ )
	{
		snprintf( f, sizeof( f ), "%s.%s", tex, ext[i] );
		if( EngFuncs::FileExists( f, false )) return true;
	}
	return false;
}

// pictures are kept here, so a missing file is not looked for on every frame
struct tpic_t { char tex[128]; HIMAGE img; };
static CUtlVector<tpic_t> s_pics;

static HIMAGE Picture( const char *tex )
{
	if( !tex[0] || tex[0] == '#' )
		return 0;
	for( int i = 0; i < s_pics.Count(); i++ )
		if( !strcmp( s_pics[i].tex, tex )) return s_pics[i].img;
	tpic_t p;
	Q_strncpy( p.tex, tex, sizeof( p.tex ));
	p.img = EngFuncs::PIC_Load( tex );
	s_pics.AddToTail( p );
	return p.img;
}

// one button; minAlpha: small previews are drawn stronger than in the game. font 0 = no text
static void DrawTouchButton( const tbutton_t &b, int x, int y, int w, int h, float alpha, int minAlpha, HFont f )
{
	HIMAGE img = Picture( b.tex );
	if( img )
	{
		int a = b.c[3] > minAlpha ? b.c[3] : minAlpha;
		EngFuncs::PIC_Set( img, b.c[0], b.c[1], b.c[2], (int)( a * alpha ));
		if( b.flags & TOUCH_FL_DRAW_ADDITIVE ) EngFuncs::PIC_DrawAdditive( x, y, w, h );
		else EngFuncs::PIC_DrawTrans( x, y, w, h );
		return;
	}
	// text button, or no picture: write its text / name
	int ch = f ? PC_FontH( f ) : 0;
	const char *t = b.tex[0] == '#' ? b.tex + 1 : b.name;
	if( ch > 0 )
		UI_DrawString( f, x, y, w, h, t, PackRGBA( 255, 255, 255, (int)( 230 * alpha )), ch, QM_CENTER, ETF_NO_WRAP | ETF_NOSIZELIMIT | ETF_FORCECOL );
}

// layout made for a screen of another shape (height / width = from): pictures keep their
// shape and what was at the bottom stays at the bottom. The result is for this screen.
static void FitLayout( tlayout_t &list, float from )
{
	float to = ScreenRatio();
	if( from <= 0.0f ) from = to;
	for( int i = 0; i < list.Count(); i++ )
	{
		tbutton_t &b = list[i];
		if( b.Zone( )) continue; // same part of the screen
		float h = b.y2 - b.y1, nh = h * from / to;
		if( nh > 1.0f ) nh = 1.0f;
		if( fabsf( from - to ) > 0.001f )
			b.y1 = h < 0.999f ? b.y1 / ( 1.0f - h ) * ( 1.0f - nh ) : 0.0f;
		if( b.y1 + nh > 1.0f ) b.y1 = 1.0f - nh; // round buttons can be too tall for a wide screen
		b.y2 = b.y1 + nh;
	}
}

static void SendButton( const tbutton_t &b )
{
	char cmd[520];
	Com_EscapeCommand( cmd, b.cmd, sizeof( cmd ) - 2 );
	EngFuncs::ClientCmdF( true, "touch_addbutton \"%s\" \"%s\" \"%s\" %f %f %f %f %d %d %d %d %d\n",
		b.name, b.tex, cmd, b.x1, b.y1, b.x2, b.y2, b.c[0], b.c[1], b.c[2], b.c[3], b.flags );
}

// the buttons that are in the game now
static bool ReadCurrent( tlayout_t &list, float &ratio )
{
	EngFuncs::ClientCmd( true, "touch_list\n" ); // loads the touch config when it was not needed yet
	EngFuncs::DeleteFile( PTE_TMPFILE );
	EngFuncs::ClientCmd( true, "touch_exportconfig \"" PTE_TMPFILE "\"\n" );
	bool ok = ReadLayout( PTE_TMPFILE, list, ratio );
	EngFuncs::DeleteFile( PTE_TMPFILE );
	if( ratio <= 0.0f ) ratio = ScreenRatio();
	return ok;
}

// Layouts made before this editor have a button that starts the editor of the engine.
// The engine tells the names with AddTouchButtonToList while "touch_list" runs.
static CUtlVector<CUtlString> s_editButtons;
static int s_iListed = -1; // -1: nobody asked for the list
static bool s_bQuickListed; // [cs16-quickmenu] the quick menu has a button

extern "C" EXPORT void AddTouchButtonToList( const char *name, const char *texture, const char *command, unsigned char *color, int flags )
{
	if( s_iListed < 0 )
		return;
	s_iListed++;
	if( command && !strcmp( command, PTE_ENGINE_EDITOR ))
		s_editButtons.AddToTail( CUtlString( name ));
	if( command && !strcmp( command, PTE_QUICKMENU ))
		s_bQuickListed = true;
}

// [cs16-quickmenu] puts the button of the quick menu into the layout of the player, once
// (ui_quickmenu_btn 1 = done), at a free place near the top. It can be moved or deleted
// in the editor like any other button.
static void PC_TouchAddQuickMenu( void )
{
	if( EngFuncs::GetCvarFloat( "ui_quickmenu_btn" ) != 0.0f )
		return;
	if( !s_bQuickListed )
	{
		tlayout_t list;
		float ratio;
		if( !ReadCurrent( list, ratio ) || list.Count() >= PTE_MAX_BUTTONS )
			return;

		tbutton_t b;
		memset( &b, 0, sizeof( b ));
		Q_strncpy( b.name, "quickmenu", sizeof( b.name ));
		Q_strncpy( b.tex, PTE_QUICKPIC, sizeof( b.tex ));
		Q_strncpy( b.cmd, PTE_QUICKMENU, sizeof( b.cmd ));
		b.c[0] = b.c[1] = b.c[2] = 255;
		b.c[3] = 150;
		const float w = 0.06f, h = w / ratio;
		int best = 1 << 30;
		for( int row = 0; row < 8 && best > 0; row++ )
			for( int col = 0; col < 24 && best > 0; col++ )
			{
				// from the middle of the screen to both sides
				const float x = 0.47f + ( col & 1 ? 0.02f : -0.02f ) * (( col + 1 ) / 2 );
				const float y = row * 0.04f;
				int hits = 0;
				for( int i = 0; i < list.Count(); i++ )
				{
					const tbutton_t &o = list[i];
					if( o.Zone() || o.x1 >= x + w || o.x2 <= x || o.y1 >= y + h || o.y2 <= y ) continue;
					hits += o.flags & TOUCH_FL_HIDE ? 1 : 100; // hidden ones come up now and then
				}
				if( hits < best )
				{
					best = hits;
					b.x1 = x; b.y1 = y; b.x2 = x + w; b.y2 = y + h;
				}
			}
		SendButton( b );

		// do not write over the ready-made layouts
		char file[96], base[64];
		Q_strncpy( file, EngFuncs::GetCvarString( "touch_config_file" ), sizeof( file ));
		if( !strncmp( file, "touch_presets/", 14 ))
		{
			COM_FileBase( file, base, sizeof( base ));
			snprintf( file, sizeof( file ), "touch_profiles/%s.cfg", base );
			EngFuncs::CvarSetString( "touch_config_file", file );
		}
		EngFuncs::ClientCmd( true, "touch_list\n" );        // marks the config as changed
		EngFuncs::ClientCmd( true, "touch_writeconfig\n" );
	}
	EngFuncs::CvarSetString( "ui_quickmenu_btn", "1" );
	EngFuncs::ClientCmd( false, "host_writeconfig\n" );
}

// returns false when there are no touch buttons (yet)
static bool PC_TouchFixEditButton( void )
{
	s_editButtons.RemoveAll();
	s_bQuickListed = false;
	s_iListed = 0;
	EngFuncs::ClientCmd( true, "touch_list\n" );
	bool any = s_iListed > 0;
	s_iListed = -1;
	for( int i = 0; i < s_editButtons.Count(); i++ )
		EngFuncs::ClientCmdF( true, "touch_setcommand \"%s\" \"%s\"\n", s_editButtons[i].Get(), PTE_THIS_EDITOR );
	if( any ) PC_TouchAddQuickMenu(); // [cs16-quickmenu]
	return any;
}

// called by UI_UpdateMenu every frame: does its work once, soon after the start
void UI_PCTouch_Frame( void )
{
	static int frames = 0, tries = 0;
	if( tries >= 5 || ++frames < 30 )
		return;
	frames = -120;
	tries++;
	if( EngFuncs::GetCvarFloat( "touch_enable" ) != 0.0f && PC_TouchFixEditButton( ))
		tries = 5;
}

// ---------------------------------------------------------------------------
class CMenuPCTouchEditor : public CPCWindow
{
public:
	CMenuPCTouchEditor() : CPCWindow( "CMenuPCTouchEditor", "Customize touch buttons", 400, 324 )
	{
		m_iTab = 0;
		m_iSel = -1;
		m_iEdit = 0;
		m_bHidden = m_bShowHidden = false;
		m_iGrab = GRAB_NONE;
		m_bGrabMoved = false;
		m_iIconPage = m_iNumIcons = 0;
		m_iNumLayouts = m_iLayout = 0;
		m_iNumActions = 0;
		m_fRatio = 0.5625f;
		m_bLoaded = false;
		m_iFieldSel = -2;
	}

	void Show() override;
	void DrawContents( void ) override;
	void DrawBehind( void ) override;
	bool HideWindow( void ) override { return m_bHidden || ( m_iGrab != GRAB_NONE && m_bGrabMoved ); }
	void OnMessage( int id, int button ) override;
	void OnClose( void ) override;

private:
	enum { GRAB_NONE = 0, GRAB_MOVE, GRAB_SIZE };

	void InitWindow( void ) override;
	bool Load( void );
	void Save( void );
	bool Changed( void ) const;
	void BeginEdit( int id );  // undo step; the same id again (slider drag) = the same step
	void Undo( void );
	void Select( int i );
	void AddButton( const tbutton_t *copy );
	void DeleteButton( void );
	void FindIcons( void );
	void FindLayouts( void );
	void LoadLayoutFile( void );
	void ResizeTo( tbutton_t &b, float w, bool keepCenter );
	void Clamp( tbutton_t &b );
	void Snap( tbutton_t &b );
	void ButtonRect( const tbutton_t &b, int r[4] ) const;
	bool StepValue( int id, float x, float y, float w, const char *label, float &v, float mn, float mx, float step, const char *fmt );
	bool Arrow( int id, float x, float y, int dir );
	void CanvasInput( void );

	void PagePosition( tbutton_t &b );
	void PageLook( tbutton_t &b );
	void PageAction( tbutton_t &b );
	void PageMore( tbutton_t &b );
	void PageLayout( void );
	void SyncFields( const tbutton_t &b );
	void FindActions( void );
	void ResetToDefaults( void );
	void SetLayout( tlayout_t &l, float ratio );

	float YFactor( void ) const { return m_fRatio / ScreenRatio(); } // profile units -> part of the screen height
	bool HasSel( void ) const { return m_iSel >= 0 && m_iSel < m_list.Count(); }

	tlayout_t m_list, m_orig;
	tlayout_t m_undo[PTE_MAX_UNDO];
	int m_iNumUndo;
	int m_iEdit;
	float m_fRatio;
	bool m_bLoaded;

	int m_iTab, m_iSel, m_iFieldSel;
	bool m_bHidden;      // window hidden with "Hide panel"
	bool m_bShowHidden;  // hidden buttons are drawn too
	int m_iGrab;
	bool m_bGrabMoved;
	tbutton_t m_grab;    // the button when the finger went down

	char m_icons[PTE_MAX_ICONS][64];
	int m_iNumIcons, m_iIconPage;

	// s_actions + the actions of the keyboard page (gfx/shell/kb_act.lst)
	char m_actLabel[PTE_MAX_ACTIONS][64];
	char m_actCmd[PTE_MAX_ACTIONS][64];
	const char *m_actLabels[PTE_MAX_ACTIONS];
	int m_iNumActions;

	char m_layoutFile[PTE_MAX_LAYOUTS][96];
	char m_layoutName[PTE_MAX_LAYOUTS][64];
	const char *m_layoutLabels[PTE_MAX_LAYOUTS];
	int m_iNumLayouts, m_iLayout;
};

void CMenuPCTouchEditor::InitWindow( void )
{
	m_iNumFields = 3;
	fields[0].iMaxLength = 200; // command
	fields[1].iMaxLength = 31;  // name
	fields[2].iMaxLength = 127; // picture
}

void CMenuPCTouchEditor::Show( void )
{
	s_pics.RemoveAll();
	FindIcons();
	FindActions();
	FindLayouts();
	m_bLoaded = Load();
	m_iSel = -1;
	m_iFieldSel = -2;
	m_iTab = TTAB_POS;
	m_iGrab = GRAB_NONE;
	m_bHidden = false;
	CPCWindow::Show();
	if( !m_bLoaded )
		Message( TMSG_ERROR, "Customize touch buttons", "The touch buttons could not be read.", "OK" );
}

bool CMenuPCTouchEditor::Load( void )
{
	m_iNumUndo = 0;
	m_iEdit = 0;
	m_orig.RemoveAll();
	m_list.RemoveAll();

	bool ok = ReadCurrent( m_list, m_fRatio );
	m_orig = m_list;
	return ok;
}

bool CMenuPCTouchEditor::Changed( void ) const
{
	if( m_list.Count() != m_orig.Count( )) return true;
	for( int i = 0; i < m_list.Count(); i++ )
		if( !( m_list[i] == m_orig[i] )) return true;
	return false;
}

void CMenuPCTouchEditor::Save( void )
{
	if( Changed( ))
	{
		for( int i = 0; i < m_orig.Count(); i++ )
		{
			bool found = false;
			for( int j = 0; j < m_list.Count() && !found; j++ )
				found = !strcmp( m_orig[i].name, m_list[j].name );
			if( !found )
				EngFuncs::ClientCmdF( true, "touch_removebutton \"%s\"\n", m_orig[i].name );
		}
		// all of them in the old order: a button that is added again goes to the end of the list
		for( int i = 0; i < m_list.Count(); i++ )
			SendButton( m_list[i] );

		// do not write over the ready-made layouts
		char file[96], base[64];
		Q_strncpy( file, EngFuncs::GetCvarString( "touch_config_file" ), sizeof( file ));
		if( !strncmp( file, "touch_presets/", 14 ))
		{
			COM_FileBase( file, base, sizeof( base ));
			snprintf( file, sizeof( file ), "touch_profiles/%s.cfg", base );
			EngFuncs::CvarSetString( "touch_config_file", file );
		}
		EngFuncs::ClientCmd( true, "touch_list\n" );        // marks the config as changed
		EngFuncs::ClientCmd( true, "touch_writeconfig\n" );
	}
	EngFuncs::ClientCmd( false, "host_writeconfig\n" );
	ForgetSavedCvars();
	Hide();
}

void CMenuPCTouchEditor::OnClose( void )
{
	if( Changed( ))
	{
		m_bHidden = false;
		Message( TMSG_CLOSE, "Customize touch buttons", "Save the changes?", "Save", "Don't save" );
	}
	else
	{
		RestoreCvars();
		Hide();
	}
}

void CMenuPCTouchEditor::OnMessage( int id, int button )
{
	if( id == TMSG_CLOSE )
	{
		if( button == 0 ) Save();
		else if( button == 1 ) { RestoreCvars(); Hide(); }
	}
	else if( id == TMSG_LOAD && button == 0 )
		LoadLayoutFile();
	else if( id == TMSG_RESET && button == 0 )
		ResetToDefaults();
	else if( id == TMSG_ERROR )
		Hide();
}

// ---------------------------------------------------------------------------
// editing
// ---------------------------------------------------------------------------
void CMenuPCTouchEditor::BeginEdit( int id )
{
	if( id && id == m_iEdit )
		return;
	m_iEdit = id;
	if( m_iNumUndo == PTE_MAX_UNDO )
	{
		for( int i = 1; i < PTE_MAX_UNDO; i++ ) m_undo[i - 1] = m_undo[i];
		m_iNumUndo--;
	}
	m_undo[m_iNumUndo++] = m_list;
}

void CMenuPCTouchEditor::Undo( void )
{
	if( m_iNumUndo <= 0 ) return;
	m_list = m_undo[--m_iNumUndo];
	m_iEdit = 0;
	if( m_iSel >= m_list.Count( )) m_iSel = -1;
	m_iFieldSel = -2;
}

void CMenuPCTouchEditor::Select( int i )
{
	m_iSel = i;
	m_iEdit = 0;
	m_iFieldSel = -2;
}

void CMenuPCTouchEditor::Clamp( tbutton_t &b )
{
	float ymax = 1.0f / YFactor();
	float w = b.x2 - b.x1, h = b.y2 - b.y1;
	if( w > 1.0f ) w = 1.0f;
	if( h > ymax ) h = ymax;
	if( b.x1 < 0.0f ) b.x1 = 0.0f;
	if( b.y1 < 0.0f ) b.y1 = 0.0f;
	if( b.x1 + w > 1.0f ) b.x1 = 1.0f - w;
	if( b.y1 + h > ymax ) b.y1 = ymax - h;
	b.x2 = b.x1 + w;
	b.y2 = b.y1 + h;
}

// the corner goes to the nearest point of the grid (half steps of the engine's grid), size stays
void CMenuPCTouchEditor::Snap( tbutton_t &b )
{
	if( EngFuncs::GetCvarFloat( "touch_grid_enable" ) == 0.0f )
		return;
	float count = EngFuncs::GetCvarFloat( "touch_grid_count" ) * 2.0f;
	if( count < 10.0f ) count = 100.0f;
	float county = floorf( count * m_fRatio );
	if( county < 1.0f ) county = 1.0f;
	float w = b.x2 - b.x1, h = b.y2 - b.y1;
	b.x1 = rintf( b.x1 * count ) / count;
	b.y1 = rintf( b.y1 * county ) / county;
	b.x2 = b.x1 + w;
	b.y2 = b.y1 + h;
}

void CMenuPCTouchEditor::ResizeTo( tbutton_t &b, float w, bool keepCenter )
{
	float ow = b.x2 - b.x1, oh = b.y2 - b.y1;
	if( ow < 0.001f ) ow = 0.001f;
	if( w < 0.03f ) w = 0.03f;
	if( w > 1.0f ) w = 1.0f;
	float h = oh * w / ow;
	if( keepCenter )
	{
		b.x1 += ( ow - w ) * 0.5f;
		b.y1 += ( oh - h ) * 0.5f;
	}
	b.x2 = b.x1 + w;
	b.y2 = b.y1 + h;
	Clamp( b );
}

void CMenuPCTouchEditor::AddButton( const tbutton_t *copy )
{
	if( m_list.Count() >= PTE_MAX_BUTTONS )
		return;
	tbutton_t b;
	memset( &b, 0, sizeof( b ));
	if( copy )
	{
		b = *copy;
		b.x1 += 0.04f; b.x2 += 0.04f;
		b.flags &= ~TOUCH_FL_NOEDIT;
		Clamp( b );
	}
	else
	{
		Q_strncpy( b.tex, s_actions[0].tex, sizeof( b.tex ));
		Q_strncpy( b.cmd, s_actions[0].cmd, sizeof( b.cmd ));
		b.c[0] = b.c[1] = b.c[2] = 255;
		b.c[3] = 180;
		b.x1 = 0.46f; b.x2 = 0.54f;
		b.y1 = 0.02f;
		b.y2 = b.y1 + 0.08f / m_fRatio;
	}
	for( int n = 1; n < 1000; n++ )
	{
		snprintf( b.name, sizeof( b.name ), "button%d", n );
		bool used = false;
		for( int i = 0; i < m_list.Count() && !used; i++ )
			used = !strcmp( m_list[i].name, b.name );
		if( !used ) break;
	}
	BeginEdit( 0 );
	m_list.AddToTail( b );
	Select( m_list.Count() - 1 );
	if( !copy ) m_iTab = TTAB_ACTION; // what should it do?
}

void CMenuPCTouchEditor::DeleteButton( void )
{
	if( !HasSel( )) return;
	BeginEdit( 0 );
	m_list.Remove( m_iSel );
	Select( -1 );
}

void CMenuPCTouchEditor::FindIcons( void )
{
	static const char *const dirs[] = { "touch/gfx", "touch/ads", "touch/kick", "touch/shove", "touch/slide",
		"touch/portal", "touch/portal2", "touch/emotes", "touch/giant", "touch", "touch_default",
		"gfx/touch", "gfx/vgui", "gfx/shell" };
	static const char *const exts[] = { "png", "tga" };
	m_iNumIcons = 0;
	for( size_t d = 0; d < sizeof( dirs ) / sizeof( dirs[0] ); d++ )
	for( int e = 0; e < 2; e++ )
	{
		char pat[64];
		int num = 0;
		snprintf( pat, sizeof( pat ), "%s/*.%s", dirs[d], exts[e] );
		char **files = EngFuncs::GetFilesList( pat, &num, false );
		for( int i = 0; files && i < num && m_iNumIcons < PTE_MAX_ICONS; i++ )
		{
			char base[48];
			COM_FileBase( files[i], base, sizeof( base ));
			snprintf( m_icons[m_iNumIcons], sizeof( m_icons[0] ), "%s/%s", dirs[d], base );
			bool dup = false;
			for( int j = 0; j < m_iNumIcons && !dup; j++ )
				dup = !stricmp( m_icons[j], m_icons[m_iNumIcons] );
			if( !dup ) m_iNumIcons++;
		}
	}
	m_iIconPage = 0;
}

void CMenuPCTouchEditor::FindLayouts( void )
{
	static const char *const dirs[] = { "touch_presets", "touch_profiles" };
	m_iNumLayouts = 0;
	for( int d = 0; d < 2; d++ )
	{
		char pat[64];
		int num = 0;
		snprintf( pat, sizeof( pat ), "%s/*.cfg", dirs[d] );
		char **files = EngFuncs::GetFilesList( pat, &num, false );
		for( int i = 0; files && i < num && m_iNumLayouts < PTE_MAX_LAYOUTS; i++ )
		{
			char base[56];
			COM_FileBase( files[i], base, sizeof( base ));
			snprintf( m_layoutFile[m_iNumLayouts], sizeof( m_layoutFile[0] ), "%s/%s.cfg", dirs[d], base );
			snprintf( m_layoutName[m_iNumLayouts], sizeof( m_layoutName[0] ), d == 0 ? "%s" : "* %s", base );
			m_layoutLabels[m_iNumLayouts] = m_layoutName[m_iNumLayouts];
			m_iNumLayouts++;
		}
	}
	m_iLayout = 0;
}

void CMenuPCTouchEditor::LoadLayoutFile( void )
{
	if( m_iLayout < 0 || m_iLayout >= m_iNumLayouts )
		return;
	tlayout_t l;
	float ratio;
	if( !ReadLayout( m_layoutFile[m_iLayout], l, ratio ))
	{
		Message( 0, "Customize touch buttons", "This layout has no buttons.", "OK" );
		return;
	}
	SetLayout( l, ratio );
}

// all buttons replaced by another layout (one undo step)
void CMenuPCTouchEditor::SetLayout( tlayout_t &l, float ratio )
{
	FitLayout( l, ratio );
	BeginEdit( 0 );
	m_list = l;
	for( int i = 0; i < m_list.Count(); i++ )
	{
		m_list[i].y1 /= YFactor(); // screen -> units of the current profile
		m_list[i].y2 /= YFactor();
		Clamp( m_list[i] );
	}
	Select( -1 );
}

// ---------------------------------------------------------------------------
// full screen part
// ---------------------------------------------------------------------------
void CMenuPCTouchEditor::ButtonRect( const tbutton_t &b, int r[4] ) const
{
	float yf = YFactor() * ScreenHeight;
	r[0] = (int)( b.x1 * ScreenWidth + 0.5f );
	r[1] = (int)( b.y1 * yf + 0.5f );
	r[2] = (int)(( b.x2 - b.x1 ) * ScreenWidth + 0.5f );
	r[3] = (int)(( b.y2 - b.y1 ) * yf + 0.5f );
}

void CMenuPCTouchEditor::DrawBehind( void )
{
	const int W = (int)ScreenWidth, H = (int)ScreenHeight;
	const pcScheme_t &s = g_pcScheme;

	if( !Modal() ) CanvasInput();

	// background + grid
	UI_FillRect( 0, 0, W, H, PackRGBA( 34, 38, 42, 255 ));
	if( EngFuncs::GetCvarFloat( "touch_grid_enable" ) != 0.0f )
	{
		int n = (int)EngFuncs::GetCvarFloat( "touch_grid_count" );
		if( n < 5 || n > 200 ) n = 50;
		int ny = (int)( n * ScreenRatio( ));
		for( int i = 1; i < n; i++ )
			UI_FillRect( W * i / n, 0, 1, H, PackRGBA( 255, 255, 255, i % 5 ? 10 : 24 ));
		for( int i = 1; i < ny; i++ )
			UI_FillRect( 0, H * i / ny, W, 1, PackRGBA( 255, 255, 255, i % 5 ? 10 : 24 ));
	}

	// walk / look areas first, they lie under the buttons
	for( int pass = 0; pass < 2; pass++ )
	for( int i = 0; i < m_list.Count(); i++ )
	{
		const tbutton_t &b = m_list[i];
		if( b.Zone() != ( pass == 0 )) continue;
		bool sel = i == m_iSel;
		bool hidden = ( b.flags & TOUCH_FL_HIDE ) != 0;
		if( hidden && !m_bShowHidden && !sel ) continue;

		int r[4];
		ButtonRect( b, r );
		if( pass == 0 )
		{
			bool look = !strcmp( b.cmd, "_look" );
			UI_FillRect( r[0], r[1], r[2], r[3], look ? PackRGBA( 80, 130, 220, sel ? 46 : 18 ) : PackRGBA( 90, 200, 110, sel ? 46 : 18 ));
			PC_Text( Font(), r[0], r[1] + r[3] - U( 22 ), r[2], U( 18 ), look ? "Look area" : "Walk area", PackRGBA( 255, 255, 255, 90 ), QM_CENTER );
		}
		else DrawTouchButton( b, r[0], r[1], r[2], r[3], hidden ? 0.35f : 1.0f, 0, Font( ));

		UI_DrawRectangleExt( r[0], r[1], r[2], r[3], sel ? s.accent : PackRGBA( 255, 255, 255, hidden ? 24 : 46 ), sel ? ( U( 1.5f ) < 2 ? 2 : U( 1.5f )) : 1 );
		if( sel && !( b.flags & TOUCH_FL_NOEDIT ))
		{
			int hs = U( 15 );
			PC_Box( r[0] + r[2] - hs / 2, r[1] + r[3] - hs / 2, hs, hs, s.accent, false );
		}
	}

	// position and size while dragging
	if( m_iGrab != GRAB_NONE && m_bGrabMoved && HasSel( ))
	{
		const tbutton_t &b = m_list[m_iSel];
		char t[96];
		snprintf( t, sizeof( t ), "%s   X %.1f%%   Y %.1f%%   %.1f%%", b.name, b.x1 * 100, b.y1 * YFactor() * 100, ( b.x2 - b.x1 ) * 100 );
		int tw = PC_TextW( Font(), t ) + U( 20 );
		int ty = b.y1 * YFactor() < 0.15f ? H - U( 34 ) : U( 8 );
		PC_Box(( W - tw ) / 2, ty, tw, U( 24 ), s.bg, false );
		PC_Text( Font(), ( W - tw ) / 2, ty, tw, U( 24 ), t, s.textBright, QM_CENTER );
	}

	// hidden window: a button to bring it back
	if( m_bHidden && m_iGrab == GRAB_NONE )
	{
		int w = U( 130 ), h = U( 30 ), x = ( W - w ) / 2, y = ( H - h ) / 2;
		PC_Box( x, y, w, h, s.bg, false );
		PC_Text( Font(), x, y, w, h, "Show panel", s.textBright, QM_CENTER );
	}
}

void CMenuPCTouchEditor::CanvasInput( void )
{
	if( m_bHidden && m_iGrab == GRAB_NONE )
	{
		int w = U( 130 ), h = U( 30 ), x = ( (int)ScreenWidth - w ) / 2, y = ( (int)ScreenHeight - h ) / 2;
		if( PressedIn( x, y, w, h )) return; // wait for the finger to go up
		if( ClickedIn( x, y, w, h ))
		{
			m_bHidden = false;
			in.released = in.pressed = false;
			EngFuncs::PlayLocalSound( uiStatic.sounds[SND_LAUNCH] );
			return;
		}
	}

	if( in.pressed && m_iGrab == GRAB_NONE )
	{
		bool onWindow = !m_bHidden && in.px >= wx && in.px < wx + ww && in.py >= wy && in.py < wy + wh;
		if( onWindow ) return;

		int r[4], hit = -1;
		// corner of the selected button
		if( HasSel() && !( m_list[m_iSel].flags & TOUCH_FL_NOEDIT ))
		{
			ButtonRect( m_list[m_iSel], r );
			int pad = U( 14 );
			if( abs( in.px - ( r[0] + r[2] )) <= pad && abs( in.py - ( r[1] + r[3] )) <= pad )
			{
				m_iGrab = GRAB_SIZE;
				hit = m_iSel;
			}
		}
		if( hit < 0 )
		{
			// the smallest button under the finger; walk / look areas only when chosen in the list
			float best = 1e30f;
			for( int i = 0; i < m_list.Count(); i++ )
			{
				const tbutton_t &b = m_list[i];
				if( i != m_iSel && ( b.Zone() || (( b.flags & TOUCH_FL_HIDE ) && !m_bShowHidden )))
					continue;
				ButtonRect( b, r );
				if( in.px < r[0] || in.px >= r[0] + r[2] || in.py < r[1] || in.py >= r[1] + r[3] )
					continue;
				float area = (float)r[2] * r[3];
				if( area < best ) { best = area; hit = i; }
			}
			if( hit != m_iSel ) Select( hit );
			if( hit >= 0 && !( m_list[hit].flags & TOUCH_FL_NOEDIT ))
				m_iGrab = GRAB_MOVE;
		}
		if( m_iGrab != GRAB_NONE )
		{
			m_grab = m_list[m_iSel];
			m_bGrabMoved = false;
		}
		return;
	}

	if( m_iGrab == GRAB_NONE || !HasSel( ))
	{
		m_iGrab = GRAB_NONE;
		return;
	}

	int dx = uiStatic.cursorX - in.px, dy = uiStatic.cursorY - in.py;
	if( !m_bGrabMoved && ( abs( dx ) > U( 4 ) || abs( dy ) > U( 4 )))
	{
		BeginEdit( 0 );
		m_bGrabMoved = true;
	}
	if( m_bGrabMoved )
	{
		tbutton_t b = m_grab;
		float fx = dx / (float)ScreenWidth, fy = dy / ( ScreenHeight * YFactor( ));
		if( m_iGrab == GRAB_MOVE )
		{
			b.x1 += fx; b.x2 += fx;
			b.y1 += fy; b.y2 += fy;
			Snap( b );
		}
		else if( b.Zone( ))
		{
			b.x2 += fx;
			b.y2 += fy;
			if( b.x2 > 1.0f ) b.x2 = 1.0f;
			if( b.y2 > 1.0f / YFactor( )) b.y2 = 1.0f / YFactor();
			if( b.x2 - b.x1 < 0.1f ) b.x2 = b.x1 + 0.1f;
			if( b.y2 - b.y1 < 0.1f ) b.y2 = b.y1 + 0.1f;
		}
		else
		{
			// keeps the shape: the longer of the two movements counts
			float ow = b.x2 - b.x1, oh = b.y2 - b.y1;
			float byH = oh > 0.0001f ? fy * ow / oh : fx;
			ResizeTo( b, ow + ( fabsf( fx ) > fabsf( byH ) ? fx : byH ), false );
		}
		Clamp( b );
		m_list[m_iSel] = b;
	}
	if( in.released || !in.down )
	{
		m_iGrab = GRAB_NONE;
		m_bGrabMoved = false;
		in.released = false;
	}
}

// ---------------------------------------------------------------------------
// window
// ---------------------------------------------------------------------------
bool CMenuPCTouchEditor::StepValue( int id, float x, float y, float w, const char *label, float &v, float mn, float mx, float step, const char *fmt )
{
	char txt[32];
	bool changed = false;
	snprintf( txt, sizeof( txt ), fmt, v );
	if( Button( id, x, y - 2, 28, 24, "-" )) { v -= step; changed = true; }
	if( Button( id + 1, x + w - 28, y - 2, 28, 24, "+" )) { v += step; changed = true; }
	if( Slider( id + 2, x + 40, y, w - 80, label, v, mn, mx, step, txt )) changed = true;
	if( v < mn ) v = mn;
	if( v > mx ) v = mx;
	return changed;
}

// button with a triangle, dir 0 left, 1 up, 2 right, 3 down
bool CMenuPCTouchEditor::Arrow( int id, float fx, float fy, int dir )
{
	bool clicked = Button( id, fx, fy, 34, 28, "" );
	int cx = X( fx + 17 ), cy = Y( fy + 14 ), a = U( 6 );
	for( int i = 0; i <= a; i++ )
	{
		if( dir == 0 ) UI_FillRect( cx - a / 2 + i, cy - i, 1, i * 2 + 1, g_pcScheme.text );
		else if( dir == 1 ) UI_FillRect( cx - i, cy - a / 2 + i, i * 2 + 1, 1, g_pcScheme.text );
		else if( dir == 2 ) UI_FillRect( cx + a / 2 - i, cy - i, 1, i * 2 + 1, g_pcScheme.text );
		else UI_FillRect( cx - i, cy + a / 2 - i, i * 2 + 1, 1, g_pcScheme.text );
	}
	return clicked;
}

void CMenuPCTouchEditor::PagePosition( tbutton_t &b )
{
	float size = ( b.x2 - b.x1 ) * 100.0f;
	if( StepValue( 20, 14, 118, 372, "Size", size, 3.0f, b.Zone() ? 100.0f : 40.0f, 0.5f, "%.1f%%" ))
	{
		BeginEdit( 20 );
		ResizeTo( b, size / 100.0f, true );
	}

	// one step = half a percent of the screen width, in both directions
	static const float st = 0.005f;
	float dx = 0, dy = 0;
	Label( 14, 148, "Move a little" );
	if( Arrow( 24, 14, 198, 0 )) dx = -st;
	if( Arrow( 25, 52, 168, 1 )) dy = -st / m_fRatio;
	if( Arrow( 26, 90, 198, 2 )) dx = st;
	if( Arrow( 27, 52, 228, 3 )) dy = st / m_fRatio;
	if( dx != 0 || dy != 0 )
	{
		BeginEdit( 24 );
		b.x1 += dx; b.x2 += dx;
		b.y1 += dy; b.y2 += dy;
		Clamp( b );
	}

	bool hide = ( b.flags & TOUCH_FL_HIDE ) != 0;
	if( Check( 28, 150, 150, "Hide this button", hide )) { BeginEdit( 0 ); b.flags ^= TOUCH_FL_HIDE; }
	bool lock = ( b.flags & TOUCH_FL_NOEDIT ) != 0;
	if( Check( 29, 150, 174, "Lock the position", lock )) { BeginEdit( 0 ); b.flags ^= TOUCH_FL_NOEDIT; }
	CheckCvar( 30, 150, 198, "Snap to the grid", "touch_grid_enable" );
	float grid = EngFuncs::GetCvarFloat( "touch_grid_count" );
	if( StepValue( 31, 150, 236, 236, "Grid lines", grid, 25, 100, 5, "%.0f" ))
		SetCvarValue( "touch_grid_count", grid );
}

void CMenuPCTouchEditor::PageLook( tbutton_t &b )
{
	float op = b.c[3] * 100.0f / 255.0f;
	if( StepValue( 40, 14, 118, 372, "Opacity", op, 0.0f, 100.0f, 5.0f, "%.0f%%" ))
	{
		BeginEdit( 40 );
		b.c[3] = (int)( op * 2.55f + 0.5f );
	}

	for( int i = 0; i < NUM_TCOLORS; i++ )
	{
		int x = X( 14 + i * 27.0f ), y = Y( 150 ), w = U( 23 ), h = U( 23 );
		PC_Box( x, y, w, h, PackRGBA( s_tcolors[i][0], s_tcolors[i][1], s_tcolors[i][2], 255 ), true );
		if( b.c[0] == s_tcolors[i][0] && b.c[1] == s_tcolors[i][1] && b.c[2] == s_tcolors[i][2] )
			UI_DrawRectangleExt( x - 2, y - 2, w + 4, h + 4, g_pcScheme.textBright, 2 );
		if( !Modal() && ClickedIn( x, y, w, h ))
		{
			in.released = false;
			BeginEdit( 0 );
			for( int j = 0; j < 3; j++ ) b.c[j] = s_tcolors[i][j];
			EngFuncs::PlayLocalSound( uiStatic.sounds[SND_LAUNCH] );
		}
	}
	if( Button( 43, 266, 149, 120, 25, "Use for all" ))
	{
		BeginEdit( 0 );
		for( int i = 0; i < m_list.Count(); i++ )
			if( !m_list[i].Zone( ))
				for( int j = 0; j < 4; j++ ) m_list[i].c[j] = b.c[j];
	}

	// pictures
	const int cols = 8, per = cols * 2;
	int pages = ( m_iNumIcons + per - 1 ) / per;
	if( pages < 1 ) pages = 1;
	if( m_iIconPage >= pages ) m_iIconPage = 0;
	for( int i = 0; i < per; i++ )
	{
		int n = m_iIconPage * per + i;
		int x = X( 52 + ( i % cols ) * 37.4f ), y = Y( 182 + ( i / cols ) * 37.0f ), w = U( 34.5f );
		PC_Box( x, y, w, w, g_pcScheme.bgDark, true );
		if( n >= m_iNumIcons ) continue;
		HIMAGE img = Picture( m_icons[n] );
		if( img )
		{
			EngFuncs::PIC_Set( img, 255, 255, 255, 255 );
			EngFuncs::PIC_DrawTrans( x + 2, y + 2, w - 4, w - 4 );
		}
		if( !stricmp( m_icons[n], b.tex ))
			UI_DrawRectangleExt( x, y, w, w, g_pcScheme.accent, 2 );
		if( !Modal() && ClickedIn( x, y, w, w ))
		{
			in.released = false;
			BeginEdit( 0 );
			Q_strncpy( b.tex, m_icons[n], sizeof( b.tex ));
			m_iFieldSel = -2;
			EngFuncs::PlayLocalSound( uiStatic.sounds[SND_LAUNCH] );
		}
	}
	if( Arrow( 44, 14, 203, 0 )) m_iIconPage = ( m_iIconPage + pages - 1 ) % pages;
	if( Arrow( 45, 352, 203, 2 )) m_iIconPage = ( m_iIconPage + 1 ) % pages;
}

void CMenuPCTouchEditor::SyncFields( const tbutton_t &b )
{
	if( m_iFieldSel == m_iSel )
		return;
	fields[0].SetBuffer( b.cmd );
	fields[1].SetBuffer( b.name );
	fields[2].SetBuffer( b.tex );
	m_iFieldSel = m_iSel;
}

void CMenuPCTouchEditor::FindActions( void )
{
	m_iNumActions = 0;
	for( int i = 0; i < NUM_ACTIONS; i++ )
	{
		Q_strncpy( m_actLabel[i], s_actions[i].label, sizeof( m_actLabel[0] ));
		Q_strncpy( m_actCmd[i], s_actions[i].cmd, sizeof( m_actCmd[0] ));
		m_iNumActions++;
	}

	CMenuKbActListModel model( CMenuKbActListModel::VIEW_PICKER );
	model.Update();
	for( int i = 0; i < model.entries.Count() && m_iNumActions < PTE_MAX_ACTIONS; i++ )
	{
		const char *cmd = model.entries[i].bind;
		if( !cmd[0] ) continue; // title
		bool have = false;
		for( int j = 0; j < m_iNumActions && !have; j++ )
			have = !stricmp( m_actCmd[j], cmd );
		if( have ) continue;

		// label without the color codes
		char *d = m_actLabel[m_iNumActions];
		int n = 0;
		for( const char *p = model.entries[i].display; *p && n < (int)sizeof( m_actLabel[0] ) - 1; p++ )
		{
			if( p[0] == '^' && p[1] >= '0' && p[1] <= '9' ) { p++; continue; }
			d[n++] = *p;
		}
		d[n] = 0;
		Q_strncpy( m_actCmd[m_iNumActions], cmd, sizeof( m_actCmd[0] ));
		m_iNumActions++;
	}
	for( int i = 0; i < m_iNumActions; i++ ) m_actLabels[i] = m_actLabel[i];
}

// the buttons of the game library, read without changing the ones in the game
void CMenuPCTouchEditor::ResetToDefaults( void )
{
	char file[96];
	Q_strncpy( file, EngFuncs::GetCvarString( "touch_config_file" ), sizeof( file ));
	EngFuncs::ClientCmd( true, "touch_exportconfig \"" PTE_OLDFILE "\"\n" );
	if( !EngFuncs::FileExists( PTE_OLDFILE, false ))
		return;

	tlayout_t l;
	float ratio;
	EngFuncs::ClientCmd( true, "touch_removeall\n" );
	EngFuncs::ClientCmd( true, "touch_loaddefaults\n" );
	bool ok = ReadCurrent( l, ratio );
	EngFuncs::ClientCmd( true, "exec \"" PTE_OLDFILE "\"\n" );
	EngFuncs::CvarSetString( "touch_config_file", file ); // the copy has its own name inside
	EngFuncs::DeleteFile( PTE_OLDFILE );
	if( !ok )
	{
		Message( 0, "Customize touch buttons", "This layout has no buttons.", "OK" );
		return;
	}
	SetLayout( l, ratio );
}

// name, picture file, exact color and the rare flags
void CMenuPCTouchEditor::PageMore( tbutton_t &b )
{
	SyncFields( b );
	Label( 14, 101, "Name" );
	Field( 1, 90, 97, 296, 22 );
	Label( 14, 132, "Picture" );
	Field( 2, 90, 128, 296, 22 );

	char name[32];
	Q_strncpy( name, fields[1].GetBuffer(), sizeof( name ));
	bool good = name[0] != 0 && !strpbrk( name, "\"\\$;*" );
	for( int i = 0; i < m_list.Count() && good; i++ )
		good = i == m_iSel || strcmp( m_list[i].name, name ) != 0;
	if( strcmp( name, b.name ) && good )
	{
		BeginEdit( 71 );
		Q_strncpy( b.name, name, sizeof( b.name ));
	}
	if( strcmp( fields[2].GetBuffer(), b.tex ) && !strpbrk( fields[2].GetBuffer(), "\"\\$;" ))
	{
		BeginEdit( 72 );
		Q_strncpy( b.tex, fields[2].GetBuffer(), sizeof( b.tex ));
	}

	static const char *const names[3] = { "Red", "Green", "Blue" };
	for( int i = 0; i < 3; i++ )
	{
		float v = (float)b.c[i];
		char t[16];
		snprintf( t, sizeof( t ), "%d", b.c[i] );
		if( Slider( 73 + i, 14 + i * 128.0f, 179, 116, names[i], v, 0, 255, 1, t ))
		{
			BeginEdit( 73 + i );
			b.c[i] = (int)( v + 0.5f );
		}
	}

	static const struct { const char *label; int flag, off; float x, y; } s_flags[4] =
	{
		{ "Only in multiplayer", TOUCH_FL_MP, TOUCH_FL_SP, 14, 208 },
		{ "Only in single player", TOUCH_FL_SP, TOUCH_FL_MP, 206, 208 },
		{ "Bright (additive)", TOUCH_FL_DRAW_ADDITIVE, 0, 14, 236 },
		{ "Analog stick (_joy)", TOUCH_FL_STICK, 0, 206, 236 },
	};
	for( int i = 0; i < 4; i++ )
	{
		bool on = ( b.flags & s_flags[i].flag ) != 0;
		if( Check( 76 + i, s_flags[i].x, s_flags[i].y, s_flags[i].label, on, i != 3 || !strcmp( b.cmd, "_joy" )))
		{
			BeginEdit( 0 );
			b.flags ^= s_flags[i].flag;
			b.flags &= ~s_flags[i].off;
		}
	}
}

void CMenuPCTouchEditor::PageAction( tbutton_t &b )
{
	int sel = -1;
	for( int i = 0; i < m_iNumActions && sel < 0; i++ )
		if( !strcmp( b.cmd, m_actCmd[i] )) sel = i;
	if( Drop( 60, 14, 118, 260, "What the button does", m_actLabels, m_iNumActions, sel ) && sel >= 0 )
	{
		BeginEdit( 0 );
		Q_strncpy( b.cmd, m_actCmd[sel], sizeof( b.cmd ));
		if( sel < NUM_ACTIONS && s_actions[sel].tex[0] && PictureExists( s_actions[sel].tex ))
			Q_strncpy( b.tex, s_actions[sel].tex, sizeof( b.tex ));
		if( b.cmd[0] != '+' ) b.flags &= ~TOUCH_FL_COMMAND_LATCH;
		m_iFieldSel = -2;
	}

	// picture of the button
	int ps = U( 46 );
	PC_Box( X( 300 ), Y( 100 ), ps, ps, g_pcScheme.bgDark, true );
	DrawTouchButton( b, X( 300 ) + 2, Y( 100 ) + 2, ps - 4, ps - 4, 1.0f, 0, Font( ));

	Label( 14, 150, "Or write a console command" );
	SyncFields( b );
	Field( 0, 14, 168, 372, 24 );
	if( strcmp( fields[0].GetBuffer(), b.cmd ) && strlen( b.cmd ) < 200 )
	{
		BeginEdit( 61 );
		Q_strncpy( b.cmd, fields[0].GetBuffer(), sizeof( b.cmd ));
	}

	bool latch = ( b.flags & TOUCH_FL_COMMAND_LATCH ) != 0;
	if( Check( 62, 14, 206, "Tap once to hold, tap again to release", latch, b.cmd[0] == '+' ))
	{
		BeginEdit( 0 );
		b.flags ^= TOUCH_FL_COMMAND_LATCH;
	}
	bool slow = ( b.flags & TOUCH_FL_PRECISION ) != 0;
	if( Check( 63, 14, 232, "Slower aiming while pressed", slow ))
	{
		BeginEdit( 0 );
		b.flags ^= TOUCH_FL_PRECISION;
	}
}

void CMenuPCTouchEditor::PageLayout( void )
{
	Drop( 80, 14, 118, 260, "Ready-made layouts and your profiles", m_layoutLabels, m_iNumLayouts, m_iLayout );
	if( Button( 81, 284, 117, 102, 24, "Load", false, m_iNumLayouts > 0 ))
		Message( TMSG_LOAD, "Customize touch buttons", "Replace all buttons with this layout? You can still undo it.", "OK", "Cancel" );

	float d = 0.0f;
	int alpha = 0;
	Label( 14, 156, "Size of all buttons" );
	if( Button( 82, 230, 152, 74, 24, "-" )) d = 1.0f / 1.05f;
	if( Button( 83, 312, 152, 74, 24, "+" )) d = 1.05f;
	Label( 14, 186, "Opacity of all buttons" );
	if( Button( 84, 230, 182, 74, 24, "-" )) alpha = -15;
	if( Button( 85, 312, 182, 74, 24, "+" )) alpha = 15;
	if( d > 0.0f || alpha )
	{
		BeginEdit( d > 0.0f ? 82 : 84 );
		for( int i = 0; i < m_list.Count(); i++ )
		{
			tbutton_t &b = m_list[i];
			if( b.Zone( )) continue;
			if( d > 0.0f ) ResizeTo( b, ( b.x2 - b.x1 ) * d, true );
			b.c[3] += alpha;
			if( b.c[3] < 15 ) b.c[3] = 15;
			if( b.c[3] > 255 ) b.c[3] = 255;
		}
	}

	if( Button( 86, 14, 210, 180, 24, "Swap left and right" ))
	{
		BeginEdit( 0 );
		for( int i = 0; i < m_list.Count(); i++ )
		{
			float x1 = m_list[i].x1;
			m_list[i].x1 = 1.0f - m_list[i].x2;
			m_list[i].x2 = 1.0f - x1;
		}
	}
	Check( 87, 212, 226, "Show hidden buttons", m_bShowHidden );
	if( Button( 88, 14, 237, 180, 24, "Default buttons" ))
		Message( TMSG_RESET, "Customize touch buttons", "Replace all buttons with the default ones? You can still undo it.", "OK", "Cancel" );
}

void CMenuPCTouchEditor::DrawContents( void )
{
	const pcScheme_t &s = g_pcScheme;

	// which button
	static char text[PTE_MAX_BUTTONS][96];
	const char *names[PTE_MAX_BUTTONS];
	for( int i = 0; i < m_list.Count(); i++ )
	{
		// "Fire (attack)", or only the name when the action is not in the list
		const tbutton_t &b = m_list[i];
		const char *action = !strcmp( b.cmd, "_look" ) ? "Look area" : ( !strcmp( b.cmd, "_move" ) ? "Walk area" : NULL );
		for( int j = 0; j < NUM_ACTIONS && !action; j++ )
			if( !strcmp( b.cmd, s_actions[j].cmd )) action = s_actions[j].label;
		if( action ) snprintf( text[i], sizeof( text[0] ), "%s (%s)", L( action ), b.name );
		else Q_strncpy( text[i], b.name, sizeof( text[0] ));
		names[i] = text[i];
	}
	int sel = m_iSel;
	if( Drop( 10, 14, 34, 260, NULL, names, m_list.Count(), sel ))
		Select( sel );
	if( !HasSel( ))
		PC_Text( Font(), X( 20 ), Y( 34 ), U( 170 ), U( 22 ), "Choose a button", s.textDim, QM_LEFT );
	if( Button( 11, 284, 33, 102, 24, "Hide panel" ))
	{
		m_bHidden = true;
		return;
	}

	int tab = Tabs( 14, 64, s_ttabs, TTAB_COUNT, m_iTab );
	if( tab != m_iTab ) { m_iTab = tab; m_iEdit = 0; m_iFieldSel = -2; }
	UI_FillRect( X( 14 ), Y( 89 ), U( 372 ), 1, s.borderLight );

	if( m_iTab == TTAB_LAYOUT )
		PageLayout();
	else if( HasSel( ))
	{
		tbutton_t &b = m_list[m_iSel];
		if( m_iTab == TTAB_POS ) PagePosition( b );
		else if( m_iTab == TTAB_LOOK ) PageLook( b );
		else if( m_iTab == TTAB_MORE ) PageMore( b );
		else PageAction( b );
	}
	else LabelWrap( 14, 104, 372, 140, "Tap a button on the screen to select it. Drag it to move it, drag the square at its corner to change its size." );

	UI_FillRect( X( 14 ), Y( 264 ), U( 372 ), 1, s.borderDark );
	if( Button( 100, 14, 285, 52, 26, "Add" )) AddButton( NULL );
	if( Button( 101, 70, 285, 52, 26, "Copy", false, HasSel( )) && HasSel( ))
	{
		tbutton_t c = m_list[m_iSel];
		AddButton( &c );
	}
	if( Button( 102, 126, 285, 52, 26, "Delete", false, HasSel( ))) DeleteButton();
	if( Button( 103, 182, 285, 52, 26, "Undo", false, m_iNumUndo > 0 )) Undo();

	char count[64];
	snprintf( count, sizeof( count ), "%d", m_list.Count( ));
	Label( 14, 268, "Buttons:", true, 80 );
	PC_Text( Font(), X( 14 ) + PC_TextW( Font(), "Buttons:" ) + U( 5 ), Y( 268 ), U( 60 ), U( 16 ), count, s.textDim, QM_LEFT );

	if( Button( 110, 254, 285, 64, 26, "Save", true )) Save();
	else if( Button( 111, 322, 285, 64, 26, "Cancel" )) OnClose();

	if( !in.down && m_iEdit && m_iEdit != 61 && m_iEdit != 71 && m_iEdit != 72 && m_iEdit != 24 && m_iEdit != 82 && m_iEdit != 84 )
		m_iEdit = 0; // the slider was released: the next change is a new undo step
}

// ---------------------------------------------------------------------------
static CMenuPCTouchEditor *s_pPCTouchEditor = NULL;

static void PCTouchEditor_Precache( void ) { s_pPCTouchEditor = new CMenuPCTouchEditor(); }
static void PCTouchEditor_Shutdown( void ) { delete s_pPCTouchEditor; s_pPCTouchEditor = NULL; }

ADD_MENU4( ui_touchbuttons, PCTouchEditor_Precache, UI_TouchEditor_Menu, PCTouchEditor_Shutdown );

void UI_TouchEditor_Menu( void )
{
	if( s_pPCTouchEditor )
		s_pPCTouchEditor->Show();
}

// ---------------------------------------------------------------------------
// choose a layout: ready-made ones and the profiles of the player
// ---------------------------------------------------------------------------
#define PTL_COLS 3
#define PTL_PAGE 6

enum { LTAB_READY = 0, LTAB_MINE, LTAB_COUNT };
static const char *s_ltabs[LTAB_COUNT] = { "Ready-made", "My profiles" };

enum { LMSG_USED = 1, LMSG_DELETE, LMSG_OVERWRITE };

struct tknown_t { const char *file, *label; };
static const tknown_t s_known[] =
{
	{ "phone_ahsim", "Phone (ahsim)" },
	{ "phone_poverony", "Phone (poverony)" },
	{ "tablet_poverony", "Tablet (poverony)" },
	{ "psvita", "PS Vita (hardware buttons)" },
	{ "touch_swank", "Phone (swank)" },
};

// buttons of this mod that the ready-made layouts do not have
static bool SkillButton( const tbutton_t &b )
{
	static const char *const dirs[] = { "touch/ads/", "touch/kick/", "touch/shove/", "touch/slide/",
		"touch/portal/", "touch/portal2/", "touch/emotes/", "touch/giant/" };
	static const char *const cmds[] = { "+ads", "+kick", "+shove", "+slide", "+portal", "portal2", "cam_toggle", "+gyro", PTE_QUICKMENU };
	for( size_t i = 0; i < sizeof( dirs ) / sizeof( dirs[0] ); i++ )
		if( !strnicmp( b.tex, dirs[i], strlen( dirs[i] ))) return true;
	for( size_t i = 0; i < sizeof( cmds ) / sizeof( cmds[0] ); i++ )
		if( !stricmp( b.cmd, cmds[i] )) return true;
	return false;
}

static bool SameLayout( const tlayout_t &a, const tlayout_t &b )
{
	if( a.Count() != b.Count( )) return false;
	for( int i = 0; i < a.Count(); i++ )
	{
		const tbutton_t &p = a[i], &q = b[i];
		if( strcmp( p.name, q.name ) || strcmp( p.tex, q.tex ) || strcmp( p.cmd, q.cmd ) || p.flags != q.flags
			|| memcmp( p.c, q.c, sizeof( p.c ))
			|| fabsf( p.x1 - q.x1 ) > 0.001f || fabsf( p.y1 - q.y1 ) > 0.001f
			|| fabsf( p.x2 - q.x2 ) > 0.001f || fabsf( p.y2 - q.y2 ) > 0.001f )
			return false;
	}
	return true;
}

// a ready-made layout is used through the profile with the same name
static bool InUse( const char *file )
{
	const char *used = EngFuncs::GetCvarString( "touch_config_file" );
	if( !strncmp( file, "touch_presets/", 14 ) && !strncmp( used, "touch_profiles/", 15 ))
		return !stricmp( file + 14, used + 15 );
	return !stricmp( file, used );
}

class CMenuPCTouchLayouts : public CPCWindow
{
public:
	CMenuPCTouchLayouts() : CPCWindow( "CMenuPCTouchLayouts", "Choose a touch layout", 700, 422 )
	{
		m_iTab = LTAB_READY;
		m_iCount = m_iSel = m_iPage = 0;
		m_bFull = false;
		m_bKeepSkills = m_bKeepLook = true;
	}

	void Show() override;
	void DrawContents( void ) override;
	void DrawBehind( void ) override;
	bool HideWindow( void ) override { return m_bFull; }
	void OnMessage( int id, int button ) override;
	void OnClose( void ) override;

private:
	void InitWindow( void ) override;
	void Find( const char *selectFile );
	void AddFile( const char *file, const char *label );
	void Use( void );
	void UseReady( void );
	void SaveAs( bool overwrite );
	void AddSkills( tlayout_t &list ) const;
	void DrawLayout( const tlayout_t &list, int x, int y, int w, int h, HFont f ) const;

	struct item_t
	{
		char file[96];
		char label[64];
		tlayout_t list; // for this screen
	};
	item_t m_items[PTE_MAX_LAYOUTS];
	int m_iCount, m_iSel, m_iPage, m_iTab;
	tlayout_t m_skills;    // skill buttons of the layout in use
	bool m_bFull;          // the selected layout on the whole screen
	bool m_bKeepSkills, m_bKeepLook;
	char m_saveName[48];
};

void CMenuPCTouchLayouts::InitWindow( void )
{
	m_iNumFields = 1;
	fields[0].iMaxLength = 32;
}

void CMenuPCTouchLayouts::Show( void )
{
	s_pics.RemoveAll();
	m_bFull = false;
	m_iTab = LTAB_READY;
	Find( NULL );
	CPCWindow::Show();
	fields[0].Clear();
}

void CMenuPCTouchLayouts::AddFile( const char *file, const char *label )
{
	if( m_iCount >= PTE_MAX_LAYOUTS )
		return;
	item_t &it = m_items[m_iCount];
	float ratio;
	if( !ReadLayout( file, it.list, ratio ))
		return;
	FitLayout( it.list, ratio );
	Q_strncpy( it.file, file, sizeof( it.file ));
	Q_strncpy( it.label, label, sizeof( it.label ));
	m_iCount++;
}

// reads the layouts of the open tab; selectFile: NULL = the layout in use
void CMenuPCTouchLayouts::Find( const char *selectFile )
{
	const char *dir = m_iTab == LTAB_READY ? "touch_presets" : "touch_profiles";
	char pat[64], names[PTE_MAX_LAYOUTS][56];
	int num = 0, count = 0;

	float ratio;
	tlayout_t cur;
	m_skills.RemoveAll();
	if( ReadCurrent( cur, ratio ))
	{
		FitLayout( cur, ratio );
		for( int i = 0; i < cur.Count(); i++ )
			if( SkillButton( cur[i] )) m_skills.AddToTail( cur[i] );
	}

	m_iCount = 0;
	if( m_iTab == LTAB_MINE )
		AddFile( "touch.cfg", "Default profile" );

	// names first: the list of the engine is only valid until the next call
	snprintf( pat, sizeof( pat ), "%s/*.cfg", dir );
	char **files = EngFuncs::GetFilesList( pat, &num, false );
	for( int i = 0; files && i < num && count < PTE_MAX_LAYOUTS; i++ )
	{
		COM_FileBase( files[i], names[count], sizeof( names[0] ));
		bool dup = false; // the same file in the game and in the mod folder
		for( int j = 0; j < count && !dup; j++ )
			dup = !stricmp( names[j], names[count] );
		if( !dup ) count++;
	}
	for( int i = 0; i < count; i++ )
	{
		char file[96];
		const char *label = names[i];
		if( m_iTab == LTAB_READY )
			for( size_t j = 0; j < sizeof( s_known ) / sizeof( s_known[0] ); j++ )
				if( !stricmp( names[i], s_known[j].file )) label = s_known[j].label;
		snprintf( file, sizeof( file ), "%s/%s.cfg", dir, names[i] );
		AddFile( file, label );
	}

	m_iSel = 0;
	for( int i = 0; i < m_iCount; i++ )
		if( selectFile ? !stricmp( m_items[i].file, selectFile ) : InUse( m_items[i].file )) m_iSel = i;
	m_iPage = m_iSel / PTL_PAGE;
}

void CMenuPCTouchLayouts::AddSkills( tlayout_t &list ) const
{
	for( int i = 0; i < m_skills.Count() && list.Count() < PTE_MAX_BUTTONS; i++ )
	{
		tbutton_t b = m_skills[i];
		bool have = false, name = false;
		for( int j = 0; j < list.Count(); j++ )
		{
			if( !strcmp( list[j].cmd, b.cmd )) have = true;
			if( !strcmp( list[j].name, b.name )) name = true;
		}
		if( have ) continue;
		if( name ) // another button has this name: it would be replaced
			snprintf( b.name, sizeof( b.name ), "my_%.27s", m_skills[i].name );
		list.AddToTail( b );
	}
}

void CMenuPCTouchLayouts::UseReady( void )
{
	const item_t &it = m_items[m_iSel];
	tlayout_t want;
	want = it.list;
	if( m_bKeepSkills ) AddSkills( want );

	// a profile of the player gets the buttons, the ready-made file is not changed.
	// A profile that was edited is not written over: the next free number is taken.
	char base[56], file[96];
	COM_FileBase( it.file, base, sizeof( base ));
	for( int n = 1; n < 100; n++ )
	{
		if( n == 1 ) snprintf( file, sizeof( file ), "touch_profiles/%s.cfg", base );
		else snprintf( file, sizeof( file ), "touch_profiles/%s %d.cfg", base, n );
		if( !EngFuncs::FileExists( file, false )) break;
		tlayout_t old;
		float ratio;
		if( !ReadLayout( file, old, ratio )) break;
		FitLayout( old, ratio );
		if( SameLayout( old, want )) break;
	}

	static const char *const look[] = { "touch_pitch", "touch_yaw", "touch_forwardzone", "touch_sidezone",
		"touch_nonlinear_look", "touch_pow_factor", "touch_pow_mult", "touch_exp_mult" };
	const int numLook = sizeof( look ) / sizeof( look[0] );
	char saved[numLook][32];
	for( int i = 0; i < numLook; i++ )
		Q_strncpy( saved[i], EngFuncs::GetCvarString( look[i] ), sizeof( saved[0] ));

	EngFuncs::ClientCmdF( true, "exec \"%s\"\n", it.file ); // colors, joystick size...
	if( m_bKeepLook )
		for( int i = 0; i < numLook; i++ )
			if( saved[i][0] ) EngFuncs::CvarSetString( look[i], saved[i] );

	EngFuncs::ClientCmd( true, "touch_removeall\n" );
	for( int i = 0; i < want.Count(); i++ )
		SendButton( want[i] );
	EngFuncs::CvarSetString( "touch_config_file", file );
	EngFuncs::ClientCmd( true, "touch_list\n" ); // marks the config as changed
	EngFuncs::ClientCmd( true, "touch_writeconfig\n" );
}

void CMenuPCTouchLayouts::Use( void )
{
	if( m_iSel < 0 || m_iSel >= m_iCount )
		return;

	// changes of the layout in use are saved first (Find has marked it as changed)
	if( strncmp( EngFuncs::GetCvarString( "touch_config_file" ), "touch_presets/", 14 ))
		EngFuncs::ClientCmd( true, "touch_writeconfig\n" );

	if( m_iTab == LTAB_READY )
		UseReady();
	else
	{
		EngFuncs::ClientCmdF( true, "exec \"%s\"\n", m_items[m_iSel].file );
		EngFuncs::CvarSetString( "touch_config_file", m_items[m_iSel].file ); // a copied file may name another one
		PC_TouchFixEditButton();
	}
	EngFuncs::ClientCmd( false, "host_writeconfig\n" );
	Message( LMSG_USED, "Choose a touch layout", "The new touch layout is in use.", "OK", "Edit..." );
}

void CMenuPCTouchLayouts::SaveAs( bool overwrite )
{
	if( !overwrite )
	{
		Q_strncpy( m_saveName, fields[0].GetBuffer(), sizeof( m_saveName ));
		bool empty = true;
		for( char *c = m_saveName; *c; c++ )
		{
			if( strchr( "/\\:*?\"<>|$;%.", *c ) || (unsigned char)*c < 32 ) *c = '_';
			if( *c != ' ' ) empty = false;
		}
		if( empty )
		{
			Message( 0, "Choose a touch layout", "Type a name for the profile first.", "OK" );
			return;
		}
	}
	char file[96];
	snprintf( file, sizeof( file ), "touch_profiles/%s.cfg", m_saveName );
	if( !overwrite && EngFuncs::FileExists( file, false ))
	{
		Message( LMSG_OVERWRITE, "Choose a touch layout", "This profile exists already. Replace it?", "OK", "Cancel" );
		return;
	}
	EngFuncs::ClientCmdF( true, "touch_exportconfig \"%s\"\n", file );
	EngFuncs::CvarSetString( "touch_config_file", file );
	EngFuncs::ClientCmd( false, "host_writeconfig\n" );
	fields[0].Clear();
	Find( file );
}

void CMenuPCTouchLayouts::OnMessage( int id, int button )
{
	if( id == LMSG_USED )
	{
		if( button == 1 )
		{
			Hide();
			UI_TouchEditor_Menu();
		}
		else Find( m_iTab == LTAB_READY && m_iSel < m_iCount ? CUtlString( m_items[m_iSel].file ).Get() : NULL );
	}
	else if( id == LMSG_DELETE && button == 0 && m_iSel < m_iCount )
	{
		char base[56];
		COM_FileBase( m_items[m_iSel].file, base, sizeof( base ));
		EngFuncs::ClientCmdF( true, "touch_deleteprofile \"%s\"\n", base );
		Find( NULL );
	}
	else if( id == LMSG_OVERWRITE && button == 0 )
		SaveAs( true );
}

void CMenuPCTouchLayouts::OnClose( void )
{
	if( m_bFull ) m_bFull = false; // back to the window
	else Hide();
}

// the whole layout in a box with the shape of the screen
void CMenuPCTouchLayouts::DrawLayout( const tlayout_t &list, int x, int y, int w, int h, HFont f ) const
{
	UI_FillRect( x, y, w, h, PackRGBA( 34, 38, 42, 255 ));
	EngFuncs::PIC_EnableScissor( x, y, w, h );
	for( int pass = 0; pass < 2; pass++ )
	for( int i = 0; i < list.Count(); i++ )
	{
		const tbutton_t &b = list[i];
		if( b.Zone() != ( pass == 0 ) || ( b.flags & TOUCH_FL_HIDE )) continue;
		int bx = x + (int)( b.x1 * w + 0.5f ), by = y + (int)( b.y1 * h + 0.5f );
		int bw = (int)(( b.x2 - b.x1 ) * w + 0.5f ), bh = (int)(( b.y2 - b.y1 ) * h + 0.5f );
		if( pass == 0 )
			UI_FillRect( bx, by, bw, bh, !strcmp( b.cmd, "_look" ) ? PackRGBA( 80, 130, 220, 28 ) : PackRGBA( 90, 200, 110, 28 ));
		else DrawTouchButton( b, bx, by, bw, bh, 1.0f, f ? 0 : 230, f );
	}
	EngFuncs::PIC_DisableScissor();
}

void CMenuPCTouchLayouts::DrawBehind( void )
{
	if( !m_bFull ) return;
	if( m_iSel >= m_iCount ) { m_bFull = false; return; }

	const int W = (int)ScreenWidth, H = (int)ScreenHeight;
	tlayout_t l;
	l = m_items[m_iSel].list;
	if( m_iTab == LTAB_READY && m_bKeepSkills ) AddSkills( l );
	DrawLayout( l, 0, 0, W, H, Font( ));

	const char *t = "Tap to go back";
	int tw = PC_TextW( Font(), t ) + U( 24 ), th = U( 26 );
	PC_Box(( W - tw ) / 2, ( H - th ) / 2, tw, th, g_pcScheme.bg, false );
	PC_Text( Font(), ( W - tw ) / 2, ( H - th ) / 2, tw, th, t, g_pcScheme.textBright, QM_CENTER );
	if( in.released )
	{
		in.released = false;
		m_bFull = false;
	}
}

void CMenuPCTouchLayouts::DrawContents( void )
{
	const pcScheme_t &s = g_pcScheme;

	int tab = Tabs( 14, 32, s_ltabs, LTAB_COUNT, m_iTab );
	if( tab != m_iTab )
	{
		m_iTab = tab;
		Find( NULL );
	}
	UI_FillRect( X( 14 ), Y( 57 ), U( 672 ), 1, s.borderLight );

	// cards
	int pages = ( m_iCount + PTL_PAGE - 1 ) / PTL_PAGE;
	if( m_iPage >= pages ) m_iPage = 0;
	for( int n = 0; n < PTL_PAGE; n++ )
	{
		int i = m_iPage * PTL_PAGE + n;
		if( i >= m_iCount ) break;
		const item_t &it = m_items[i];
		float fx = 14 + ( n % PTL_COLS ) * 227.0f, fy = 66 + ( n / PTL_COLS ) * 133.0f;
		int x = X( fx ), y = Y( fy ), w = U( 218 ), h = U( 126 );
		bool sel = i == m_iSel;

		PC_Box( x, y, w, h, s.bgDark, !sel );
		// picture with the shape of the screen
		int bw = w - U( 6 ), bh = h - U( 24 );
		int pw = bw, ph = (int)( bw * ScreenRatio( ));
		if( ph > bh ) { ph = bh; pw = (int)( bh / ScreenRatio( )); }
		DrawLayout( it.list, x + ( w - pw ) / 2, y + U( 3 ) + ( bh - ph ) / 2, pw, ph, 0 );
		PC_Text( Font(), x + U( 7 ), y + h - U( 20 ), U( 140 ), U( 18 ), it.label, sel ? s.textBright : s.text, QM_LEFT );
		if( InUse( it.file ))
			PC_Text( Font(), x + w - U( 77 ), y + h - U( 20 ), U( 70 ), U( 18 ), "In use", s.accent, QM_RIGHT );
		if( sel ) UI_DrawRectangleExt( x, y, w, h, s.accent, U( 1.5f ) < 2 ? 2 : U( 1.5f ));

		if( !Modal() && ClickedIn( x, y, w, h ))
		{
			in.released = false;
			m_iSel = i;
			EngFuncs::PlayLocalSound( uiStatic.sounds[SND_LAUNCH] );
		}
	}
	if( !m_iCount )
		Label( 20, 76, "No layouts were found." );

	// options of the tab
	if( m_iTab == LTAB_READY )
	{
		Check( 10, 14, 344, "Keep my skill buttons (kick, slide, iron sight...)", m_bKeepSkills );
		Check( 11, 370, 344, "Keep my look speed", m_bKeepLook );
	}
	else
	{
		Label( 14, 344, "Save the current buttons as:" );
		Field( 0, 210, 339, 220, 24 );
		if( Button( 12, 438, 339, 80, 24, "Save" )) SaveAs( false );
	}
	if( pages > 1 )
	{
		char t[32];
		snprintf( t, sizeof( t ), "%d / %d", m_iPage + 1, pages );
		if( Button( 13, 578, 339, 28, 24, "<" )) { m_iPage = ( m_iPage + pages - 1 ) % pages; m_iSel = m_iPage * PTL_PAGE; }
		PC_Text( Font(), X( 608 ), Y( 339 ), U( 48 ), U( 24 ), t, s.text, QM_CENTER );
		if( Button( 14, 658, 339, 28, 24, ">" )) { m_iPage = ( m_iPage + 1 ) % pages; m_iSel = m_iPage * PTL_PAGE; }
	}

	UI_FillRect( X( 14 ), Y( 372 ), U( 672 ), 1, s.borderDark );
	bool have = m_iSel < m_iCount;
	if( Button( 20, 14, 383, 150, 26, "View full screen", false, have )) m_bFull = true;
	if( m_iTab == LTAB_MINE )
	{
		bool own = have && !strncmp( m_items[m_iSel].file, "touch_profiles/", 15 ) && !InUse( m_items[m_iSel].file );
		if( Button( 21, 172, 383, 90, 26, "Delete", false, own ))
			Message( LMSG_DELETE, "Choose a touch layout", "Delete selected profile?", "OK", "Cancel" );
	}
	if( Button( 22, 482, 383, 100, 26, "Use", true, have )) Use();
	else if( Button( 23, 590, 383, 96, 26, "Close" )) OnClose();
}

static CMenuPCTouchLayouts *s_pPCTouchLayouts = NULL;

static void PCTouchLayouts_Precache( void ) { s_pPCTouchLayouts = new CMenuPCTouchLayouts(); }
static void PCTouchLayouts_Shutdown( void ) { delete s_pPCTouchLayouts; s_pPCTouchLayouts = NULL; }

ADD_MENU4( ui_touchlayouts, PCTouchLayouts_Precache, UI_TouchLayouts_Menu, PCTouchLayouts_Shutdown );

void UI_TouchLayouts_Menu( void )
{
	if( s_pPCTouchLayouts )
		s_pPCTouchLayouts->Show();
}

// ---------------------------------------------------------------------------
// the old pages (Touch, TouchOptions, TouchButtons, TouchEdit) are gone:
// what opened them opens the new windows
// ---------------------------------------------------------------------------
void UI_PCOptions_Touch( void ); // PCOptions.cpp

ADD_COMMAND( menu_touch, UI_Touch_Menu );
ADD_COMMAND( menu_touchoptions, UI_TouchOptions_Menu );
ADD_COMMAND( menu_touchbuttons, UI_TouchButtons_Menu );
ADD_COMMAND( menu_touchedit, UI_TouchEdit_Menu );

void UI_Touch_Menu( void ) { UI_PCOptions_Touch(); }
void UI_TouchOptions_Menu( void ) { UI_PCOptions_Touch(); }
void UI_TouchButtons_Menu( void ) { UI_TouchEditor_Menu(); }
void UI_TouchEdit_Menu( void ) { UI_TouchEditor_Menu(); }
void UI_TouchButtons_GetButtonList( void ) {}
