/*
JoinClass.cpp - Character class selection menu
[female-chars] cs16client patch: female versions (*_w) of every class
Copyright (C) 2018 a1batross
Copyright (C) 2026 $_Vladislav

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
#include "PlayerModelView.h"

class CClientJoinClass : public CClientWindow
{
public:
	typedef CClientWindow BaseClass;
	CClientJoinClass() : BaseClass( "CClientJoinClass" ) {}

	CEventCallback MakeCb( const char *cmd )
	{
		return CEventCallback( MenuCb( &CClientJoinClass::classPressedCb ), (void*)cmd );
	}

	CEventCallback MakeFocusCb( const char *cmd )
	{
		return CEventCallback( MenuCb( &CClientJoinClass::classFocusCb ), (void*)cmd );
	}

	void _Init();
	void Reload();

	CMenuAction *AddButton( int key, const char *name, const char *modelname, Point pos );

	bool hasCzero;
	CMenuPlayerModelView player;
	CMenuAction text;

	void ConfirmSelection()
	{
		UI_CloseClientMenu();
		EngFuncs::ClientCmd( false, command );
	}

protected:
	const char *m_szDefaultClass;

private:
	CUtlString command;

	// [female-chars] every class also has a female version: model name + "_w" (sas_w).
	// They are sent as "joinclass 11".."joinclass 14" (female version of class 1..4);
	// the server must know them (regamedll_patch), an unpatched server gives a random class.
	enum { JOINCLASS_FEMALE_OFFSET = 10 };

protected:
	// name of the class menu button / label for a female version: "<name> (Female)"
	static const char *FemaleText( const char *male )
	{
		static char buf[16][128];
		static int idx = 0;
		char *out = buf[idx];
		idx = ( idx + 1 ) % 16;
		snprintf( out, sizeof( buf[0] ), "%s (%s)", male, L( "Female" ));
		return out;
	}

	// class description for a female version: "[Female] <description>"
	static const char *FemaleLabel( const char *male )
	{
		static char buf[1024];
		snprintf( buf, sizeof( buf ), "[%s] %s", L( "Female" ), male );
		return buf;
	}

private:
	void classFocusCb( void *pExtra )
	{
		player.Show();
		text.Show();
		const char *sz = (const char *)pExtra;
		const char *loctext = NULL;
		CUtlString model;

		struct ClassEntry {
			const char *modelT;
			const char *modelCT;
			const char *labelT;
			const char *labelCT;
			int joinClass;
		};

		static constexpr int JOINCLASS_AUTO_CS = 5;
		static constexpr int JOINCLASS_AUTO_CZ = 6;

		static const ClassEntry classTable[] =
		{
			{ "terror",   "urban",    "Cstrike_Terror_Label", "Cstrike_Urban_Label", 1 },
			{ "leet",     "gsg9",     "Cstrike_Leet_Label", "Cstrike_GSG9_Label", 2 },
			{ "arctic",   "sas",      "Cstrike_Arctic_Label", "Cstrike_SAS_Label", 3 },
			{ "guerilla", "gign",     "Cstrike_Guerilla_Label", "Cstrike_GIGN_Label", 4 },
		};

		static const ClassEntry czeroClass = { "militia",  "spetsnaz", "Cstrike_Militia_Label", "Cstrike_Spetsnaz_Label", 5 };

		static constexpr int TOTAL_CLASSES = (int)(sizeof(classTable) / sizeof(classTable[0]));

		bool showModel = true;

		// "sas_w" -> female version of "sas"
		char base[64];
		Q_strncpy( base, sz, sizeof( base ));
		size_t baselen = strlen( base );
		const bool female = baselen > 2 && !strcmp( base + baselen - 2, "_w" );
		if( female )
			base[baselen - 2] = 0;

		if( !strcmp( sz, "t_random" ) || !strcmp( sz, "ct_random" ) )
		{
			int joinClass = hasCzero ? JOINCLASS_AUTO_CZ : JOINCLASS_AUTO_CS;
			command.Format( "joinclass %d", joinClass );
			loctext = L( "Cstrike_AutoSelect_Label" );
			showModel = false;
		}
		else if( hasCzero && !female && !strcmp( sz, czeroClass.modelT ) )
		{
			command.Format( "joinclass %d", czeroClass.joinClass );
			loctext = L( czeroClass.labelT );
		}
		else if( hasCzero && !female && !strcmp( sz, czeroClass.modelCT ) )
		{
			command.Format( "joinclass %d", czeroClass.joinClass );
			loctext = L( czeroClass.labelCT );
		}
		else
		{
			const int offset = female ? JOINCLASS_FEMALE_OFFSET : 0;
			int idx;
			for( idx = 0; idx < TOTAL_CLASSES; idx++ )
			{
				const ClassEntry &entry = classTable[idx];
				const char *label = NULL;

				if( !strcmp( base, entry.modelT ) )
					label = entry.labelT;
				else if( !strcmp( base, entry.modelCT ) )
					label = entry.labelCT;
				else
					continue;

				command.Format( "joinclass %d", entry.joinClass + offset );
				loctext = female ? FemaleLabel( L( label )) : L( label );
				break;
			}

			if( idx >= TOTAL_CLASSES )
				showModel = false;
		}

		if( !loctext )
			loctext = "";
		text.SetText( loctext );

		if( showModel && ui_showclassmodels && ui_showclassmodels->value ) // try to load model
		{
			player.ent = EngFuncs::GetPlayerModel();
			if( player.ent )
			{
				model.Format( "models/player/%s/%s.mdl", sz, sz );
				player.hPlayerImage = 0;
				player.eOverrideMode = CMenuPlayerModelView::PMV_SHOWMODEL;
				EngFuncs::SetModel( player.ent, model );
				if( !player.ent->model )
				{
					showModel = false;
				}
			}
			else
			{
				showModel = false;
			}
		}
		else
		{
			showModel = false;
		}

		if( !showModel )
		{
			model.Format( "gfx/vgui/%s.tga", sz );

			player.hPlayerImage = EngFuncs::PIC_Load( model );
			if( !player.hPlayerImage && female ) // no picture for the female version: the male one
			{
				model.Format( "gfx/vgui/%s.tga", base );
				player.hPlayerImage = EngFuncs::PIC_Load( model );
			}
			player.eOverrideMode = CMenuPlayerModelView::PMV_SHOWIMAGE;
		}
	}

	void classPressedCb( void *pExtra )
	{
		classFocusCb( pExtra );
		ConfirmSelection();
	}
};

static class CClientJoinClassT: public CClientJoinClass
{
	typedef CClientJoinClass BaseClass;
public:
	void _Init();
} uiJoinClassT;

static class CClientJoinClassCT: public CClientJoinClass
{
	typedef CClientJoinClass BaseClass;
public:
	void _Init();
} uiJoinClassCT;

void CClientJoinClass::_Init()
{

	player.SetRect( 400, 180, 400, 284 );
	player.backgroundColor = uiColorBlack;
	player.colorStroke = uiPromptTextColor;
	player.iStrokeWidth = 1;
	player.eFocusAnimation = QM_NOFOCUSANIMATION;
	player.bDrawAsPlayer = false;
	player.iFlags |= QMF_MOUSEONLY;
	player.m_bCanCaptureFocus = false;

	text.SetRect( 400, 500, 500, 200 );
	text.SetBackground( 0U );
	text.iFlags |= QMF_INACTIVE;
	text.SetCharSize( QM_TINYFONT );

	szName = L( "Cstrike_Join_Class" );
	AddItem( player );
	AddItem( text );
}

void CClientJoinClass::Reload()
{
	keys[0].Reset();

	text.SetText( "" );
	player.eOverrideMode = CMenuPlayerModelView::PMV_SHOWIMAGE;
	player.hPlayerImage = 0;
	player.ent = EngFuncs::GetPlayerModel();
	if( player.ent )
	{
		player.ent->angles[1] += 15;
	}

	if( m_szDefaultClass )
		classFocusCb( (void*)m_szDefaultClass );
}


CMenuAction *CClientJoinClass::AddButton( int key, const char *name, const char *modelname, Point pos )
{
	CMenuAction *act = CClientWindow::AddButton( key, name, pos, MakeCb( modelname ) );
	act->onGotFocus = MakeFocusCb( modelname );
	return act;
}

// [female-chars] 4 male classes, their 4 female versions (*_w), then auto select
#define CLASS_BTN_Y( n ) Point( 100, 120 + ( n ) * 38 )

void CClientJoinClassT::_Init()
{
	m_szDefaultClass = "terror";
	AddButton( '1', L( "Cstrike_Terror" ), "terror", CLASS_BTN_Y( 0 ));
	AddButton( '2', L( "Cstrike_L337_Krew" ), "leet", CLASS_BTN_Y( 1 ));
	AddButton( '3', L( "Cstrike_Arctic" ), "arctic", CLASS_BTN_Y( 2 ));
	AddButton( '4', L( "Cstrike_Guerilla" ), "guerilla", CLASS_BTN_Y( 3 ));
	AddButton( '5', FemaleText( L( "Cstrike_Terror" )), "terror_w", CLASS_BTN_Y( 4 ));
	AddButton( '6', FemaleText( L( "Cstrike_L337_Krew" )), "leet_w", CLASS_BTN_Y( 5 ));
	AddButton( '7', FemaleText( L( "Cstrike_Arctic" )), "arctic_w", CLASS_BTN_Y( 6 ));
	AddButton( '8', FemaleText( L( "Cstrike_Guerilla" )), "guerilla_w", CLASS_BTN_Y( 7 ));
	if( hasCzero )
	{
		AddButton( '9', L( "Cstrike_Militia" ), "militia", CLASS_BTN_Y( 8 ));
		AddButton( '0', L( "Cstrike_Auto_Select" ), "t_random", CLASS_BTN_Y( 9 ));
	}
	else
	{
		AddButton( '9', L( "Cstrike_Auto_Select" ), "t_random", CLASS_BTN_Y( 9 ));
	}

	BaseClass::_Init();
}

void CClientJoinClassCT::_Init()
{
	m_szDefaultClass = "urban";
	AddButton( '1', L( "Cstrike_Urban" ), "urban", CLASS_BTN_Y( 0 ));
	AddButton( '2', L( "Cstrike_GSG9" ), "gsg9", CLASS_BTN_Y( 1 ));
	AddButton( '3', L( "Cstrike_SAS" ), "sas", CLASS_BTN_Y( 2 ));
	AddButton( '4', L( "Cstrike_GIGN" ), "gign", CLASS_BTN_Y( 3 ));
	AddButton( '5', FemaleText( L( "Cstrike_Urban" )), "urban_w", CLASS_BTN_Y( 4 ));
	AddButton( '6', FemaleText( L( "Cstrike_GSG9" )), "gsg9_w", CLASS_BTN_Y( 5 ));
	AddButton( '7', FemaleText( L( "Cstrike_SAS" )), "sas_w", CLASS_BTN_Y( 6 ));
	AddButton( '8', FemaleText( L( "Cstrike_GIGN" )), "gign_w", CLASS_BTN_Y( 7 ));
	if( hasCzero )
	{
		AddButton( '9', L( "Cstrike_Spetsnaz" ), "spetsnaz", CLASS_BTN_Y( 8 ));
		AddButton( '0', L( "Cstrike_Auto_Select" ), "ct_random", CLASS_BTN_Y( 9 ));
	}
	else
	{
		AddButton( '9', L( "Cstrike_Auto_Select" ), "ct_random", CLASS_BTN_Y( 9 ));
	}

	BaseClass::_Init();
}

void UI_JoinClassT_Show( int param1, int param2 )
{
	uiJoinClassT.hasCzero = param1;
	EngFuncs::KEY_SetDest( KEY_MENU );
	uiJoinClassT.Show();
}

void UI_JoinClassCT_Show( int param1, int param2 )
{
	uiJoinClassCT.hasCzero = param1;
	EngFuncs::KEY_SetDest( KEY_MENU );
	uiJoinClassCT.Show();
}
