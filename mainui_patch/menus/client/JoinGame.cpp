/*
JoinGame.cpp - Team selection menu
[nametags] cs16client patch: classic team menu with a picture of the team and its members
Copyright (C) 2018 a1batross
Copyright (C) 2026 $_Vladislav

Left:  1 Terrorist Forces (players), 2 CT Forces (players), 3 VIP, 5 Auto-select,
       6 Spectate, 0 Cancel (keys and touch, as before).
Right: name of the team, its picture and its members ([BOT] / [PLAYER], kills / deaths).
       Pictures: gfx/vgui/team_t.tga and gfx/vgui/team_ct.tga (any size, the aspect is kept).
1 and 2: the first press shows the team, the second press (on the lit button or on
"Join this team") joins it.
The members and the score come from the client (cvars _cl_team_t, _cl_team_ct, _cl_score).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.
*/

#include "BaseMenu.h"
#include "ClientWindow.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#define JG_MAX_MEMBERS 32

struct jgMember_t
{
	bool bot;
	char name[40];
	int frags, deaths;
};

// "b|name|frags|deaths;p|name|frags|deaths;" -> members
static int JG_ParseMembers( const char *s, jgMember_t *out, int max )
{
	int n = 0;
	if( !s )
		return 0;

	while( *s && n < max )
	{
		const char *end = strchr( s, ';' );
		if( !end )
			end = s + strlen( s );

		char entry[96];
		int len = (int)( end - s );
		if( len > (int)sizeof( entry ) - 1 ) len = sizeof( entry ) - 1;
		memcpy( entry, s, len );
		entry[len] = 0;

		char *f[4] = { entry, NULL, NULL, NULL };
		int k = 1;
		for( char *c = entry; *c && k < 4; c++ )
		{
			if( *c == '|' )
			{
				*c = 0;
				f[k++] = c + 1;
			}
		}

		if( k == 4 )
		{
			out[n].bot = f[0][0] == 'b';
			Q_strncpy( out[n].name, f[1], sizeof( out[n].name ));
			out[n].frags = atoi( f[2] );
			out[n].deaths = atoi( f[3] );
			n++;
		}

		s = *end ? end + 1 : end;
	}
	return n;
}

static class CClientJoinGame : public CClientWindow
{
public:
	typedef CClientWindow BaseClass;
	CClientJoinGame() : BaseClass( "CClientJoinGame" )
	{
		m_iShown = 1;
		m_iSelected = 0;
		tBtn = ctBtn = NULL;
	}

	void _Init() override;
	void Reload() override;
	void Draw() override;

	bool hasSpectator;
	bool hasVIP;
	bool hasCancel;
	CMenuAction *tBtn;
	CMenuAction *ctBtn;
	CMenuAction *spectate;
	CMenuAction *vipbutton;
	CMenuAction *cancel;
	CMenuAction joinBtn; // "Join this team"

	CEventCallback MakeCb( const char *cmd )
	{
		return CEventCallback( MenuCb( &CClientJoinGame::teamPressedCb ), (void *)cmd );
	}

private:
	const char *command;
	int m_iShown;    // team shown on the right: 1 T, 2 CT
	int m_iSelected; // lit button (first press): 0 none, 1 T, 2 CT
	char m_szTitle[128];
	char m_szT[128], m_szCT[128];

	void ConfirmSelection()
	{
		Hide();
		EngFuncs::ClientCmd( false, command );
	}

	void MarkSelected( int team )
	{
		m_iSelected = team;
		CMenuAction *b[2] = { tBtn, ctBtn };
		for( int i = 0; i < 2; i++ )
		{
			if( !b[i] ) continue;
			const bool on = team == i + 1;
			if( on )
				b[i]->SetBackground( PackRGBA( 255, 140, 0, 150 ), PackRGBA( 255, 140, 0, 190 ));
			else
				b[i]->SetBackground( 0U, PackRGBA( 255, 0, 0, 64 ));
			b[i]->iStrokeWidth = on ? 3 : 1;
		}
	}

	void teamPressedCb( void *pExtra )
	{
		command = (const char *)pExtra;

		// 1 and 2: show the team first, join on the second press
		int team = 0;
		if( !strcmp( command, "jointeam 1" )) team = 1;
		else if( !strcmp( command, "jointeam 2" )) team = 2;

		if( team && m_iSelected != team )
		{
			m_iShown = team;
			MarkSelected( team );
			PlayLocalSound( uiStatic.sounds[SND_GLOW] );
			return;
		}

		PlayLocalSound( uiStatic.sounds[SND_LAUNCH] );
		MarkSelected( 0 );
		ConfirmSelection();
	}

	void joinPressedCb( void * )
	{
		command = m_iShown == 2 ? "jointeam 2" : "jointeam 1";
		PlayLocalSound( uiStatic.sounds[SND_LAUNCH] );
		MarkSelected( 0 );
		ConfirmSelection();
	}

	void DrawTeamPanel( void );
} uiJoinGame;

void CClientJoinGame::_Init()
{
	tBtn = AddButton( '1', L( "Cstrike_Terrorist_Forces" ),
	                  Point( 100, 120 ), MakeCb( "jointeam 1" ) );

	ctBtn = AddButton( '2', L( "Cstrike_CT_Forces" ),
	                   Point( 100, 165 ), MakeCb( "jointeam 2" ) );

	vipbutton = AddButton( '3', L( "Cstrike_VIP_Team" ),
	                       Point( 100, 210 ), MakeCb( "jointeam 3" ) );

	AddButton( '5', L( "Cstrike_Team_AutoAssign" ),
	           Point( 100, 300 ), MakeCb( "jointeam 5" ) );

	spectate = AddButton( '6', L( "Cstrike_Menu_Spectate" ),
	                      Point( 100, 345 ), MakeCb( "jointeam 6" ) );

	cancel = AddButton( '0', L( "Cstrike_Cancel" ),
	                    Point( 100, 580 ), CEventCallback( VoidCb( &CMenuBaseWindow::Hide ) ) );

	Q_strncpy( m_szT, tBtn->szName ? tBtn->szName : "", sizeof( m_szT ));
	Q_strncpy( m_szCT, ctBtn->szName ? ctBtn->szName : "", sizeof( m_szCT ));

	joinBtn.SetRect( 400, 580, 480, 40 );
	joinBtn.SetText( L( "Join this team" ));
	joinBtn.SetCharSize( QM_SMALLERFONT );
	joinBtn.SetBackground( PackRGBA( 255, 140, 0, 150 ), PackRGBA( 255, 140, 0, 200 ));
	joinBtn.bDrawStroke = true;
	joinBtn.colorStroke = uiInputTextColor;
	joinBtn.iStrokeWidth = 2;
	joinBtn.eTextAlignment = QM_CENTER;
	joinBtn.eFocusAnimation = QM_HIGHLIGHTIFFOCUS;
	joinBtn.onPressed = MenuCb( &CClientJoinGame::joinPressedCb );
	AddItem( joinBtn );

	szName = L("Cstrike_Join_Team");
}

void CClientJoinGame::Reload()
{
	if( hasSpectator )
	{
		spectate->Show();
		keys[6] = spectate->onPressed;
	}
	else
	{
		keys[6].Reset();
		spectate->Hide();
	}

	if( hasVIP )
	{
		keys[3] = vipbutton->onPressed;
		vipbutton->Show();
	}
	else
	{
		keys[3].Reset();
		vipbutton->Hide();
	}

	if( hasCancel )
	{
		keys[0] = cancel->onPressed;
		cancel->Show();
	}
	else
	{
		keys[0].Reset();
		cancel->Hide();
	}

	// show the team with fewer players first
	jgMember_t m[JG_MAX_MEMBERS];
	int nt = JG_ParseMembers( EngFuncs::GetCvarString( "_cl_team_t" ), m, JG_MAX_MEMBERS );
	int nct = JG_ParseMembers( EngFuncs::GetCvarString( "_cl_team_ct" ), m, JG_MAX_MEMBERS );
	m_iShown = nct < nt ? 2 : 1;
	MarkSelected( 0 );
}

void CClientJoinGame::Draw()
{
	// title: "Join Team   de_dust2   T 3 : 5 CT"
	const char *mapname = g_pClient->GetLevelName();
	int winsT = 0, winsCT = 0;
	const char *score = EngFuncs::GetCvarString( "_cl_score" ); // NULL when the client has not made it
	if( score )
		sscanf( score, "%d %d", &winsT, &winsCT );
	snprintf( m_szTitle, sizeof( m_szTitle ), "%s    %s    T %d : %d CT", L( "Cstrike_Join_Team" ),
		mapname && mapname[0] ? mapname : "", winsT, winsCT );
	szName = m_szTitle;

	// players of each team on the buttons
	jgMember_t m[JG_MAX_MEMBERS];
	int nt = JG_ParseMembers( EngFuncs::GetCvarString( "_cl_team_t" ), m, JG_MAX_MEMBERS );
	int nct = JG_ParseMembers( EngFuncs::GetCvarString( "_cl_team_ct" ), m, JG_MAX_MEMBERS );
	static char bt[160], bct[160];
	snprintf( bt, sizeof( bt ), "%s  (%d)", m_szT, nt );
	snprintf( bct, sizeof( bct ), "%s  (%d)", m_szCT, nct );
	if( tBtn && ( !tBtn->szName || strcmp( tBtn->szName, bt ))) tBtn->SetText( bt );
	if( ctBtn && ( !ctBtn->szName || strcmp( ctBtn->szName, bct ))) ctBtn->SetText( bct );

	BaseClass::Draw();
	DrawTeamPanel();
}

void CClientJoinGame::DrawTeamPanel( void )
{
	const unsigned int orange = PackAlpha( uiPromptTextColor, 255 );
	const unsigned int dim = PackRGBA( 200, 150, 70, 255 );
	const unsigned int stroke = PackAlpha( uiInputTextColor, 160 );

	Point base = m_scPos;
	#define JG_P( x, y ) ( base + Point( x, y ).Scale())
	#define JG_S( w, h ) ( Size( w, h ).Scale())

	const bool ct = m_iShown == 2;
	HFont fTitle = QM_SMALLERFONT + 1, fTiny = QM_TINYFONT + 1;
	int hTitle = UI_SMALLER_CHAR_HEIGHT * uiStatic.scaleY;
	int hTiny = UI_TINY_CHAR_HEIGHT * uiStatic.scaleY;

	// team name
	UI_DrawString( fTitle, JG_P( 400, 112 ), JG_S( 480, 32 ), ct ? m_szCT : m_szT, orange, hTitle, QM_LEFT, ETF_NOSIZELIMIT );

	// picture
	UI_FillRect( JG_P( 400, 150 ), JG_S( 480, 230 ), PackRGBA( 0, 0, 0, 200 ));
	const char *pic = ct ? "gfx/vgui/team_ct.tga" : "gfx/vgui/team_t.tga";
	HIMAGE img = EngFuncs::PIC_Load( pic );
	if( img )
	{
		int iw = EngFuncs::PIC_Width( img ), ih = EngFuncs::PIC_Height( img );
		Size box = JG_S( 478, 228 );
		Point p = JG_P( 401, 151 );
		if( iw > 0 && ih > 0 )
		{
			float k = (float)box.w / iw;
			if( ih * k > box.h ) k = (float)box.h / ih;
			Size d( iw * k, ih * k );
			p.x += ( box.w - d.w ) / 2;
			p.y += ( box.h - d.h ) / 2;
			EngFuncs::PIC_Set( img, 255, 255, 255, 255 );
			EngFuncs::PIC_DrawTrans( p.x, p.y, d.w, d.h );
		}
	}
	else
	{
		UI_DrawString( fTiny, JG_P( 400, 150 ), JG_S( 480, 230 ), pic, dim, hTiny, QM_CENTER, ETF_NOSIZELIMIT );
	}
	{
		Point rp = JG_P( 400, 150 ); Size rs = JG_S( 480, 230 );
		UI_DrawRectangle( rp.x, rp.y, rs.w, rs.h, stroke );
	}

	// members, two columns
	jgMember_t m[JG_MAX_MEMBERS];
	int n = JG_ParseMembers( EngFuncs::GetCvarString( ct ? "_cl_team_ct" : "_cl_team_t" ), m, JG_MAX_MEMBERS );

	char head[128];
	snprintf( head, sizeof( head ), "%s (%d)", L( "Members" ), n );
	UI_DrawString( fTiny, JG_P( 400, 388 ), JG_S( 480, 24 ), head, orange, hTiny, QM_LEFT, ETF_NOSIZELIMIT );

	const int rows = 6;
	for( int i = 0; i < n && i < rows * 2; i++ )
	{
		int x = 400 + ( i / rows ) * 245;
		int y = 414 + ( i % rows ) * 26;
		UI_FillRect( JG_P( x, y ), JG_S( 235, 24 ), PackRGBA( 40, 28, 10, 160 ));

		const char *tag = m[i].bot ? "[BOT]" : "[PLAYER]";
		unsigned int tagColor = m[i].bot ? PackRGBA( 255, 210, 60, 255 ) : PackRGBA( 110, 255, 140, 255 );
		int tw = g_FontMgr->GetTextWideScaled( fTiny, tag, hTiny ) + 6 * uiStatic.scaleX;
		UI_DrawString( fTiny, JG_P( x + 4, y ), JG_S( 100, 24 ), tag, tagColor, hTiny, QM_LEFT, ETF_NOSIZELIMIT );

		char kd[32];
		snprintf( kd, sizeof( kd ), "%d / %d", m[i].frags, m[i].deaths );
		Point np = JG_P( x + 4, y );
		np.x += tw;
		UI_DrawString( fTiny, np, Size( JG_S( 170, 24 ).w - tw, JG_S( 170, 24 ).h ), m[i].name, PackRGBA( 255, 230, 180, 255 ), hTiny, QM_LEFT, 0 );
		UI_DrawString( fTiny, JG_P( x + 170, y ), JG_S( 60, 24 ), kd, dim, hTiny, QM_RIGHT, ETF_NOSIZELIMIT );
	}
	if( n > rows * 2 )
	{
		char more[32];
		snprintf( more, sizeof( more ), "+%d", n - rows * 2 );
		UI_DrawString( fTiny, JG_P( 400, 414 + rows * 26 ), JG_S( 480, 24 ), more, dim, hTiny, QM_RIGHT, ETF_NOSIZELIMIT );
	}

	#undef JG_P
	#undef JG_S
}

void UI_JoinGame_Show( int param1, int param2 )
{
	uiJoinGame.hasSpectator = param1 & 1;
	uiJoinGame.hasVIP		= param1 & 2;
	uiJoinGame.hasCancel    = param1 & 4;

	uiJoinGame.Show();
}
