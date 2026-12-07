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

// [female-chars] class preview closer and turned a little:
//   ui_class_zoom   2.2  how much bigger than the old full body view (1 = old view)
//   ui_class_height 14   point of the model in the middle of the box (0 = hips, 25 = head)
//   ui_class_yaw    25   turn in degrees (positive = looks to the left, negative = to the right)
//   ui_class_weapon 1    CT holds m4a1, T ak47 (0 = no rifle)
static cvar_t *s_pClassZoom, *s_pClassHeight, *s_pClassYaw, *s_pClassWeapon;

static void ClassViewCvars( void )
{
	static bool registered = false;
	if( registered )
		return;
	registered = true;
	s_pClassZoom = EngFuncs::CvarRegister( "ui_class_zoom", "2.2", FCVAR_ARCHIVE );
	s_pClassHeight = EngFuncs::CvarRegister( "ui_class_height", "14", FCVAR_ARCHIVE );
	s_pClassYaw = EngFuncs::CvarRegister( "ui_class_yaw", "25", FCVAR_ARCHIVE );
	s_pClassWeapon = EngFuncs::CvarRegister( "ui_class_weapon", "1", FCVAR_ARCHIVE );
}

// [female-chars] the preview model holds a rifle: CT models/p_m4a1.mdl, T models/p_ak47.mdl,
// in the aiming pose of the model (ref_aim_rifle / ref_aim_ak47). ui_class_weapon 0 turns it off.
// The engine draws the menu models itself (not with the client), so the rifle is a second
// entity that follows the preview model like the weapon of a player (MOVETYPE_FOLLOW).
// Such an entity is only drawn when its aiment is an entity of the game with a studio
// model: the client gives one in the cvar _cl_menu_follow (female_chars.cpp).
// sequence number by name, read from the studio header of the model
// (studio.h is not in the menu include paths: offsets of studiohdr_t / mstudioseqdesc_t)
static int ClassModelSequence( model_t *mod, const char *label )
{
	if( !mod || mod->type != mod_studio || !mod->cache.data )
		return -1;

	const byte *hdr = (const byte *)mod->cache.data;
	if( memcmp( hdr, "IDST", 4 ))
		return -1;

	int numseq, seqindex;
	memcpy( &numseq, hdr + 168, sizeof( int ));
	memcpy( &seqindex, hdr + 172, sizeof( int ));
	if( numseq <= 0 || numseq > 2048 || seqindex <= 0 )
		return -1;

	for( int i = 0; i < numseq; i++ )
	{
		const char *name = (const char *)( hdr + seqindex + i * 176 ); // label[32] is first
		if( !strnicmp( name, label, 32 ))
			return i;
	}
	return -1;
}

class CClassModelView : public CMenuPlayerModelView
{
public:
	CClassModelView()
	{
		memset( &weapon, 0, sizeof( weapon ));
		weaponPath = NULL;
		weaponAnim = NULL;
		loadedWeapon[0] = 0;
		posed = false;
	}

	const char *weaponPath; // models/p_m4a1.mdl or models/p_ak47.mdl (NULL: no rifle)
	const char *weaponAnim; // ref_aim_rifle or ref_aim_ak47

	void Draw() override
	{
		if( !ent || eOverrideMode != PMV_SHOWMODEL )
		{
			CMenuPlayerModelView::Draw();
			return;
		}

		float zoom = s_pClassZoom ? s_pClassZoom->value : 1.0f;
		if( zoom < 0.5f ) zoom = 0.5f;
		if( zoom > 6.0f ) zoom = 6.0f;
		const float height = s_pClassHeight ? s_pClassHeight->value : 0.0f;
		const float yaw = s_pClassYaw ? s_pClassYaw->value : 0.0f;

		// the old view shows 45 units above and below the middle (whole body)
		ent->origin[0] = ent->curstate.origin[0] = ( 45.0f / zoom ) / tan( DEG2RAD( refdef.fov_y / 2.0f ));
		ent->origin[1] = ent->curstate.origin[1] = 0.0f;
		ent->origin[2] = ent->curstate.origin[2] = 2.0f - height;
		ent->angles[1] = ent->curstate.angles[1] = 180.0f - yaw;

		if( !SetupWeapon() )
		{
			if( posed ) // back to the normal preview
			{
				ent->curstate.sequence = 1;
				ent->curstate.blending[0] = 0;
				ent->index = 0;
				posed = false;
			}
			CMenuPlayerModelView::Draw();
			return;
		}

		// like CMenuPlayerModelView::Draw, with the rifle as a second entity
		UI_FillRect( m_scPos, m_scSize, backgroundColor );
		UI_DrawRectangleExt( m_scPos, m_scSize, colorStroke, iStrokeWidth );

		if( uiStatic.enableAlphaFactor )
		{
			ent->curstate.rendermode = kRenderTransTexture;
			ent->curstate.renderamt = uiStatic.alphaFactor * 255;
		}
		else
		{
			ent->curstate.rendermode = kRenderNormal;
			ent->curstate.renderamt = 255;
		}
		weapon.curstate.rendermode = ent->curstate.rendermode;
		weapon.curstate.renderamt = ent->curstate.renderamt;

		EngFuncs::ClearScene();
		EngFuncs::CL_CreateVisibleEntity( ET_NORMAL, ent );
		EngFuncs::CL_CreateVisibleEntity( ET_NORMAL, &weapon );
		EngFuncs::RenderScene( &refdef );
	}

private:
	cl_entity_t weapon;
	char loadedWeapon[64];
	bool posed;

	bool SetupWeapon( void )
	{
		if( !weaponPath || !ent->model || ( s_pClassWeapon && s_pClassWeapon->value == 0.0f ))
			return false;

		const int follow = (int)EngFuncs::GetCvarFloat( "_cl_menu_follow" );
		if( follow <= 0 )
			return false; // client without this feature, or no entity to follow

		int seq = ClassModelSequence( ent->model, weaponAnim );
		if( seq < 0 )
			seq = ClassModelSequence( ent->model, "ref_aim_rifle" );
		if( seq < 0 )
			return false; // the model has no aiming pose: no rifle (it would float)

		if( strcmp( loadedWeapon, weaponPath ))
		{
			memset( &weapon, 0, sizeof( weapon ));
			EngFuncs::SetModel( &weapon, weaponPath );
			Q_strncpy( loadedWeapon, weaponPath, sizeof( loadedWeapon ));
		}
		if( !weapon.model )
			return false;

		// the preview model gets the number of a game entity, the rifle follows it
		ent->index = follow;
		ent->curstate.sequence = seq;
		ent->curstate.blending[0] = 127; // aim straight ahead
		posed = true;

		weapon.index = 0;
		weapon.player = false;
		weapon.curstate.movetype = MOVETYPE_FOLLOW;
		weapon.curstate.aiment = follow;
		weapon.curstate.number = 0;
		weapon.curstate.body = 0;
		weapon.curstate.skin = 0;
		weapon.curstate.scale = 1.0f;
		weapon.curstate.framerate = 1.0f;
		weapon.curstate.animtime = ent->curstate.animtime;
		weapon.curstate.sequence = 0; // p_ models: their bones are taken from the hands
		weapon.curstate.effects = ent->curstate.effects;
		VectorCopy( ent->origin, weapon.origin );
		VectorCopy( ent->curstate.origin, weapon.curstate.origin );
		VectorCopy( ent->angles, weapon.angles );
		VectorCopy( ent->curstate.angles, weapon.curstate.angles );
		return true;
	}
};

class CClientJoinClass : public CClientWindow
{
public:
	typedef CClientWindow BaseClass;
	CClientJoinClass() : BaseClass( "CClientJoinClass" )
	{
		numClassBtns = 0;
		selectedClass = NULL;
	}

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
	CClassModelView player;
	CMenuAction text;

	// [female-chars] first press shows the class (button lit), second press on it picks it
	CMenuAction *classBtns[16];
	const char *classIds[16];
	int numClassBtns;
	const char *selectedClass;

	void MarkSelected( const char *id )
	{
		selectedClass = id;
		for( int i = 0; i < numClassBtns; i++ )
		{
			const bool on = id && classIds[i] == id;
			if( on )
				classBtns[i]->SetBackground( PackRGBA( 255, 140, 0, 150 ), PackRGBA( 255, 140, 0, 190 ));
			else
				classBtns[i]->SetBackground( 0U, PackRGBA( 255, 0, 0, 64 ));
			classBtns[i]->iStrokeWidth = on ? 3 : 1;
		}
	}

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

	// CT holds m4a1, T ak47 (player animation "rifle" for m4a1, as the weapon code says)
	void SetPreviewWeapon( bool ct )
	{
		player.weaponPath = ct ? "models/p_m4a1.mdl" : "models/p_ak47.mdl";
		player.weaponAnim = ct ? "ref_aim_rifle" : "ref_aim_ak47";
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

		player.weaponPath = NULL; // set below for a class (no rifle for auto select)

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
			SetPreviewWeapon( false );
		}
		else if( hasCzero && !female && !strcmp( sz, czeroClass.modelCT ) )
		{
			command.Format( "joinclass %d", czeroClass.joinClass );
			loctext = L( czeroClass.labelCT );
			SetPreviewWeapon( true );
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
				{
					label = entry.labelT;
					SetPreviewWeapon( false );
				}
				else if( !strcmp( base, entry.modelCT ) )
				{
					label = entry.labelCT;
					SetPreviewWeapon( true );
				}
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
		const char *id = (const char *)pExtra;

		if( selectedClass && selectedClass == id )
		{
			// second press on the lit button: pick this class
			PlayLocalSound( uiStatic.sounds[SND_LAUNCH] );
			MarkSelected( NULL );
			ConfirmSelection();
			return;
		}

		// first press: show it, light the button, wait for a second press
		classFocusCb( pExtra );
		MarkSelected( id );
		PlayLocalSound( uiStatic.sounds[SND_GLOW] );

		static char hint[1200];
		snprintf( hint, sizeof( hint ), "%s\n\n>> %s", text.szName ? text.szName : "", L( "Press again to select" ));
		text.SetText( hint );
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
	ClassViewCvars();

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
		player.ent->angles[1] = 180.0f; // [female-chars] the view sets the turn (ui_class_yaw)
	}

	if( m_szDefaultClass )
		classFocusCb( (void*)m_szDefaultClass );

	MarkSelected( NULL ); // nothing picked yet: the first press only shows a class
}


CMenuAction *CClientJoinClass::AddButton( int key, const char *name, const char *modelname, Point pos )
{
	// [female-chars] the localized names can start with their old number ("&1 Phoenix
	// Connexion"): drop it and show the key that really selects the button
	char text[256];
	const char *p = name;
	if( *p == '&' ) p++;
	while( *p >= '0' && *p <= '9' ) p++;
	if( p != name && ( *p == ' ' || *p == '.' || *p == ')' ))
	{
		while( *p == ' ' || *p == '.' || *p == ')' ) p++;
		snprintf( text, sizeof( text ), "%c %s", key, p );
		name = text;
	}
	else if( *name == '&' )
		name++;

	CMenuAction *act = CClientWindow::AddButton( key, name, pos, MakeCb( modelname ) );
	// [female-chars] no preview on focus (a swipe over the buttons changed it): only a press shows a class
	if( numClassBtns < (int)( sizeof( classBtns ) / sizeof( classBtns[0] )))
	{
		classBtns[numClassBtns] = act;
		classIds[numClassBtns] = modelname;
		numClassBtns++;
	}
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
