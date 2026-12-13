/*
BuyMenu.cpp - Counter-Strike buy menu UI implementation
[nametags] cs16client patch: classic buy menu in ONE window
Copyright (C) 2018 a1batross
Copyright (C) 2026 $_Vladislav

Left:   categories 1 Pistols .. 5 Machine guns, 6 Primary ammo, 7 Secondary ammo,
        8 Equipment, 0 Cancel (keys and touch, as before)
Middle: the weapons of the category with their price (1..8 keys), dark = not enough
        money; Auto-buy (A), Re-buy (R), auto buy ammo
Right:  name, price, picture gfx/vgui/<weapon>.tga, bars (damage, fire rate,
        accuracy, mobility) and the BUY button
A weapon: first press shows it, second press (or BUY) buys it.
Money: cvar cscl_currentmoney (set by the client).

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
#include "utlstring.h"
#include "CheckBox.h"
#include <stdio.h>
#include <string.h>
#include <stdint.h>

enum
{
	BM_PISTOLS = 0,
	BM_SHOTGUNS,
	BM_SMG,
	BM_RIFLES,
	BM_MG,
	BM_EQUIPMENT,
	BM_NUM_CATS
};

enum { BM_BOTH = 0, BM_T, BM_CT };

struct bmWeapon_t
{
	int cat;
	int team;            // BM_BOTH, BM_T, BM_CT
	const char *loc;     // "Cstrike_<loc>" = name in the menu
	const char *image;   // gfx/vgui/<image>.tga
	const char *command; // buy command
	const char *name2;   // localization keys of the details (CStrike_<name2>ClipCapacity ...)
	const char *fallback;// name when the localization is missing
	int price;
	float dmg, rof, acc, mob; // 0..1 bars (no bars for equipment)
};

static const bmWeapon_t s_bmWeapons[] =
{
	{ BM_PISTOLS, BM_BOTH, "Glock18", "glock18", "glock", "Glock", "Glock 18", 400, .25f, .60f, .60f, 1.0f },
	{ BM_PISTOLS, BM_BOTH, "USP45", "usp45", "usp", "USP45", "USP .45", 500, .35f, .50f, .70f, 1.0f },
	{ BM_PISTOLS, BM_BOTH, "P228", "p228", "p228", "P228", "P228", 600, .35f, .50f, .60f, 1.0f },
	{ BM_PISTOLS, BM_BOTH, "DesertEagle", "deserteagle", "deagle", "DesertEagle", "Desert Eagle", 650, .70f, .30f, .55f, .95f },
	{ BM_PISTOLS, BM_T, "Elites", "elites", "elites", "Elites", "Dual Elites", 800, .35f, .70f, .45f, .95f },
	{ BM_PISTOLS, BM_CT, "FiveSeven", "fiveseven", "fiveseven", "FiveSeven", "Five-SeveN", 750, .30f, .60f, .60f, 1.0f },

	{ BM_SHOTGUNS, BM_BOTH, "m3", "m3", "m3", "M3", "M3 Super 90", 1700, .90f, .20f, .30f, .85f },
	{ BM_SHOTGUNS, BM_BOTH, "xm1014", "xm1014", "xm1014", "XM1014", "XM1014", 3000, .80f, .45f, .30f, .90f },

	{ BM_SMG, BM_T, "MAC10", "mac10", "mac10", "Mac10", "MAC-10", 1400, .30f, .90f, .35f, .95f },
	{ BM_SMG, BM_CT, "Tmp", "tmp", "tmp", "TMP", "TMP", 1250, .25f, .90f, .50f, .95f },
	{ BM_SMG, BM_BOTH, "MP5", "mp5", "mp5", "MP5", "MP5 Navy", 1500, .30f, .85f, .60f, .95f },
	{ BM_SMG, BM_BOTH, "UMP45", "ump45", "ump45", "UMP45", "UMP .45", 1700, .40f, .70f, .55f, .95f },
	{ BM_SMG, BM_BOTH, "P90", "p90", "p90", "P90", "P90", 2350, .30f, .90f, .50f, .90f },

	{ BM_RIFLES, BM_T, "Galil", "galil", "galil", "Galil", "Galil", 2000, .45f, .80f, .55f, .85f },
	{ BM_RIFLES, BM_CT, "Famas", "famas", "famas", "Famas", "FAMAS", 2250, .45f, .80f, .60f, .85f },
	{ BM_RIFLES, BM_T, "AK47", "ak47", "ak47", "AK47", "AK-47", 2500, .60f, .75f, .55f, .80f },
	{ BM_RIFLES, BM_T, "Scout_TER", "scout", "scout", "Scout", "Schmidt Scout", 2750, .80f, .15f, .90f, .95f },
	{ BM_RIFLES, BM_CT, "Scout_CT", "scout", "scout", "Scout", "Schmidt Scout", 2750, .80f, .15f, .90f, .95f },
	{ BM_RIFLES, BM_CT, "M4A1", "m4a1", "m4a1", "M4A1", "M4A1", 3100, .50f, .80f, .70f, .85f },
	{ BM_RIFLES, BM_T, "SG552", "sg552", "sg552", "SG552", "SG 552", 3500, .50f, .80f, .70f, .80f },
	{ BM_RIFLES, BM_CT, "Aug", "aug", "aug", "Aug", "AUG", 3500, .50f, .80f, .75f, .80f },
	{ BM_RIFLES, BM_CT, "SG550", "sg550", "sg550", "SG550", "SG 550", 4200, .70f, .40f, .85f, .70f },
	{ BM_RIFLES, BM_T, "AWP_TER", "awp", "awp", "AWP", "AWP", 4750, 1.0f, .10f, .95f, .65f },
	{ BM_RIFLES, BM_CT, "AWP_CT", "awp", "awp", "AWP", "AWP", 4750, 1.0f, .10f, .95f, .65f },
	{ BM_RIFLES, BM_T, "G3SG1", "g3sg1", "g3sg1", "G3SG1", "G3/SG-1", 5000, .80f, .40f, .85f, .70f },

	{ BM_MG, BM_BOTH, "M249", "m249", "m249", "M249", "M249", 5750, .50f, .85f, .40f, .70f },

	{ BM_EQUIPMENT, BM_BOTH, "Kevlar", "kevlar", "vest", "Kevlar", "Kevlar", 650, 0, 0, 0, 0 },
	{ BM_EQUIPMENT, BM_BOTH, "Kevlar_Helmet", "kevlar_helmet", "vesthelm", "KevlarHelmet", "Kevlar + Helmet", 1000, 0, 0, 0, 0 },
	{ BM_EQUIPMENT, BM_BOTH, "Flashbang", "flashbang", "flash", "Flashbang", "Flashbang", 200, 0, 0, 0, 0 },
	{ BM_EQUIPMENT, BM_BOTH, "HE_Grenade", "hegrenade", "hegren", "HEGrenade", "HE Grenade", 300, 0, 0, 0, 0 },
	{ BM_EQUIPMENT, BM_BOTH, "Smoke_Grenade", "smokegrenade", "sgren", "SmokeGrenade", "Smoke Grenade", 300, 0, 0, 0, 0 },
	{ BM_EQUIPMENT, BM_CT, "Defuser", "defuser", "defuser", "Defuser", "Defuse Kit", 200, 0, 0, 0, 0 },
	{ BM_EQUIPMENT, BM_T, "NightVision_Button_TER", "nightvision", "nvgs", "Nightvision", "Night Vision", 1250, 0, 0, 0, 0 },
	{ BM_EQUIPMENT, BM_CT, "NightVision_Button_CT", "nightvision", "nvgs", "Nightvision", "Night Vision", 1250, 0, 0, 0, 0 },
	{ BM_EQUIPMENT, BM_CT, "Shield", "shield", "shield", "Shield", "Tactical Shield", 2200, 0, 0, 0, 0 },
};

#define BM_NUM_WEAPONS ( (int)( sizeof( s_bmWeapons ) / sizeof( s_bmWeapons[0] )))
#define BM_MAX_SHOWN 8

static const char *BM_TranslateIfFound( const char *key )
{
	const char *translated = L( key );
	return translated == key ? NULL : translated;
}

// localized name without the old number ("&4 AK-47" -> "AK-47")
static void BM_CleanName( const char *in, char *out, size_t size )
{
	const char *p = in;
	if( *p == '&' ) p++;
	const char *q = p;
	while( *q >= '0' && *q <= '9' ) q++;
	if( q != p && ( *q == ' ' || *q == '.' || *q == ')' ))
	{
		while( *q == ' ' || *q == '.' || *q == ')' ) q++;
		p = q;
	}
	Q_strncpy( out, p, size );
}

static void BM_NoNewLines( const char *in, char *out, size_t size )
{
	size_t n = 0;
	for( const char *t = in; *t && n + 1 < size; t++ )
	{
		if( t[0] == '\\' && t[1] == 'n' ) { out[n++] = '\n'; t++; continue; }
		out[n++] = *t;
	}
	out[n] = 0;
}

class CClientBuyMenu : public CClientWindow
{
public:
	typedef CClientWindow BaseClass;
	CClientBuyMenu() : BaseClass( "CClientBuyMenu" )
	{
		m_iTeam = 1;
		m_iStartCat = -1;
		m_iCat = -1;
		m_iNumShown = 0;
		m_iFocus = -1;
		m_iLit = -1;
		for( int i = 0; i < BM_MAX_SHOWN; i++ ) weaponBtns[i] = NULL;
		for( int i = 0; i < BM_NUM_CATS; i++ ) catBtns[i] = NULL;
	}

	void _Init() override;
	void Reload() override;
	void Draw() override;
	bool KeyDown( int key ) override;

	void Open( int team, int cat )
	{
		m_iTeam = team;
		m_iStartCat = cat;
		EngFuncs::KEY_SetDest( KEY_MENU );
		Show();
	}

private:
	int m_iTeam;       // 1 T, 2 CT
	int m_iStartCat;   // category opened with the window (-1 = none)
	int m_iCat;        // open category, -1 = none
	int m_iShown[BM_MAX_SHOWN]; // index in s_bmWeapons of every weapon button
	int m_iNumShown;
	int m_iFocus;      // weapon shown on the right (index in s_bmWeapons), -1 none
	int m_iLit;        // lit weapon button (first press), -1 none

	CMenuAction *catBtns[BM_NUM_CATS];
	CMenuAction *weaponBtns[BM_MAX_SHOWN];
	char weaponText[BM_MAX_SHOWN][96];
	CMenuAction buyBtn;
	CMenuCheckBox autoFill;
	char m_szTitle[128];
	char m_szBuy[128];

	int Money( void ) const { return (int)EngFuncs::GetCvarFloat( "cscl_currentmoney" ); }

	const char *WeaponName( int w, char *buf, size_t size ) const
	{
		CUtlString key;
		key.Format( "Cstrike_%s", s_bmWeapons[w].loc );
		const char *tr = BM_TranslateIfFound( key.String() );
		BM_CleanName( tr ? tr : s_bmWeapons[w].fallback, buf, size );
		return buf;
	}

	void OpenCategory( int cat )
	{
		m_iCat = cat;
		m_iNumShown = 0;
		m_iLit = -1;
		for( int w = 0; w < BM_NUM_WEAPONS && m_iNumShown < BM_MAX_SHOWN; w++ )
		{
			const bmWeapon_t &wp = s_bmWeapons[w];
			if( wp.cat != cat )
				continue;
			if( wp.team == BM_T && m_iTeam != 1 ) continue;
			if( wp.team == BM_CT && m_iTeam != 2 ) continue;
			m_iShown[m_iNumShown++] = w;
		}

		for( int i = 0; i < BM_MAX_SHOWN; i++ )
		{
			if( i < m_iNumShown )
			{
				char name[64];
				WeaponName( m_iShown[i], name, sizeof( name ));
				snprintf( weaponText[i], sizeof( weaponText[i] ), "%d  %s", i + 1, name );
				weaponBtns[i]->SetText( weaponText[i] );
				weaponBtns[i]->Show();
			}
			else weaponBtns[i]->Hide();
			weaponBtns[i]->SetBackground( 0U, PackRGBA( 255, 0, 0, 64 ));
			weaponBtns[i]->iStrokeWidth = 1;
		}

		for( int i = 0; i < BM_NUM_CATS; i++ )
		{
			if( !catBtns[i] ) continue;
			const bool on = i == cat;
			if( on )
				catBtns[i]->SetBackground( PackRGBA( 255, 140, 0, 150 ), PackRGBA( 255, 140, 0, 190 ));
			else
				catBtns[i]->SetBackground( 0U, PackRGBA( 255, 0, 0, 64 ));
			catBtns[i]->iStrokeWidth = on ? 3 : 1;
		}

		m_iFocus = m_iNumShown > 0 ? m_iShown[0] : -1;
	}

	void CloseCategory( void )
	{
		m_iCat = -1;
		m_iNumShown = 0;
		m_iFocus = -1;
		m_iLit = -1;
		for( int i = 0; i < BM_MAX_SHOWN; i++ )
			if( weaponBtns[i] ) weaponBtns[i]->Hide();
		for( int i = 0; i < BM_NUM_CATS; i++ )
		{
			if( !catBtns[i] ) continue;
			catBtns[i]->SetBackground( 0U, PackRGBA( 255, 0, 0, 64 ));
			catBtns[i]->iStrokeWidth = 1;
		}
	}

	void categoryPressedCb( void *pExtra )
	{
		PlayLocalSound( uiStatic.sounds[SND_GLOW] );
		OpenCategory( (int)(intptr_t)pExtra );
	}

	void weaponPressedCb( void *pExtra )
	{
		const int i = (int)(intptr_t)pExtra;
		if( i < 0 || i >= m_iNumShown )
			return;

		if( m_iLit == i )
		{
			Buy( m_iShown[i] ); // second press
			return;
		}

		m_iLit = i;
		m_iFocus = m_iShown[i];
		for( int b = 0; b < BM_MAX_SHOWN; b++ )
		{
			const bool on = b == i;
			if( on )
				weaponBtns[b]->SetBackground( PackRGBA( 255, 140, 0, 150 ), PackRGBA( 255, 140, 0, 190 ));
			else
				weaponBtns[b]->SetBackground( 0U, PackRGBA( 255, 0, 0, 64 ));
			weaponBtns[b]->iStrokeWidth = on ? 3 : 1;
		}
		PlayLocalSound( uiStatic.sounds[SND_GLOW] );
	}

	void buyPressedCb( void * )
	{
		if( m_iFocus >= 0 )
			Buy( m_iFocus );
	}

	void Buy( int w )
	{
		PlayLocalSound( uiStatic.sounds[SND_LAUNCH] );
		EngFuncs::ClientCmd( true, s_bmWeapons[w].command );

		if( EngFuncs::GetCvarFloat( "ui_cs_autofill" ))
		{
			const int cat = s_bmWeapons[w].cat;
			if( cat == BM_PISTOLS )
				EngFuncs::ClientCmd( false, "secammo" );
			else if( cat != BM_EQUIPMENT )
				EngFuncs::ClientCmd( false, "primammo" );
		}
		UI_CloseClientMenu();
	}

	void DrawDetails( void );
};

void CClientBuyMenu::_Init()
{
	szName = L( "Cstrike_Buy_Menu" );

	static const char *catKeys[BM_NUM_CATS] = { "Cstrike_Pistols", "Cstrike_Shotguns", "Cstrike_SubMachineGuns",
		"Cstrike_Rifles", "Cstrike_MachineGuns", "Cstrike_Equipment" };

	// left column: categories (6 and 7 buy ammo at once, as before)
	const int x = 40, step = 44;
	int y = 120;
	catBtns[BM_PISTOLS] = AddButton( '1', L( catKeys[BM_PISTOLS] ), Point( x, y ), CEventCallback( MenuCb( &CClientBuyMenu::categoryPressedCb ), (void *)(intptr_t)BM_PISTOLS )); y += step;
	catBtns[BM_SHOTGUNS] = AddButton( '2', L( catKeys[BM_SHOTGUNS] ), Point( x, y ), CEventCallback( MenuCb( &CClientBuyMenu::categoryPressedCb ), (void *)(intptr_t)BM_SHOTGUNS )); y += step;
	catBtns[BM_SMG] = AddButton( '3', L( catKeys[BM_SMG] ), Point( x, y ), CEventCallback( MenuCb( &CClientBuyMenu::categoryPressedCb ), (void *)(intptr_t)BM_SMG )); y += step;
	catBtns[BM_RIFLES] = AddButton( '4', L( catKeys[BM_RIFLES] ), Point( x, y ), CEventCallback( MenuCb( &CClientBuyMenu::categoryPressedCb ), (void *)(intptr_t)BM_RIFLES )); y += step;
	catBtns[BM_MG] = AddButton( '5', L( catKeys[BM_MG] ), Point( x, y ), CEventCallback( MenuCb( &CClientBuyMenu::categoryPressedCb ), (void *)(intptr_t)BM_MG )); y += step;
	AddButton( '6', L( "Cstrike_Prim_Ammo" ), Point( x, y ), ExecAndHide( "primammo" )); y += step;
	AddButton( '7', L( "Cstrike_Sec_Ammo" ), Point( x, y ), ExecAndHide( "secammo" )); y += step;
	catBtns[BM_EQUIPMENT] = AddButton( '8', L( catKeys[BM_EQUIPMENT] ), Point( x, y ), CEventCallback( MenuCb( &CClientBuyMenu::categoryPressedCb ), (void *)(intptr_t)BM_EQUIPMENT ));
	AddButton( '0', L( "Cstrike_Cancel" ), Point( x, 580 ), CEventCallback( []( CMenuBaseItem *, void * ) { UI_CloseClientMenu(); } ));

	for( int i = 0; i < BM_NUM_CATS; i++ )
		if( catBtns[i] ) catBtns[i]->size = Size( 230, 34 );

	// middle column: weapons of the category (no own key: the window gives 1..8 to them)
	for( int i = 0; i < BM_MAX_SHOWN; i++ )
	{
		weaponText[i][0] = 0;
		weaponBtns[i] = AddButton( 0, "", Point( 290, 150 + i * 42 ),
			CEventCallback( MenuCb( &CClientBuyMenu::weaponPressedCb ), (void *)(intptr_t)i ));
		weaponBtns[i]->size = Size( 280, 34 );
		weaponBtns[i]->Hide();
	}

	CMenuAction *ab = AddButton( 'A', L( "Cstrike_BuyMenuAutobuy" ), Point( 290, 500 ), ExecAndHide( "autobuy" ));
	ab->size = Size( 136, 34 );
	CMenuAction *rb = AddButton( 'R', L( "Cstrike_BuyMenuRebuy" ), Point( 434, 500 ), ExecAndHide( "rebuy" ));
	rb->size = Size( 136, 34 );

	autoFill.szName = L( "Auto buy ammo" );
	autoFill.pos = Point( 290, 545 );
	autoFill.SetCharSize( QM_SMALLERFONT );
	autoFill.colorBase = uiPromptTextColor;
	autoFill.LinkCvar( "ui_cs_autofill" );
	autoFill.onChanged = CMenuEditable::WriteCvarCb;
	AddItem( autoFill );

	// right column: BUY button (name, picture and bars are drawn in DrawDetails)
	buyBtn.SetRect( 590, 580, 310, 40 );
	buyBtn.SetCharSize( QM_SMALLERFONT );
	buyBtn.SetBackground( PackRGBA( 255, 140, 0, 150 ), PackRGBA( 255, 140, 0, 200 ));
	buyBtn.bDrawStroke = true;
	buyBtn.colorStroke = uiInputTextColor;
	buyBtn.iStrokeWidth = 2;
	buyBtn.eTextAlignment = QM_CENTER;
	buyBtn.eFocusAnimation = QM_HIGHLIGHTIFFOCUS;
	buyBtn.onPressed = MenuCb( &CClientBuyMenu::buyPressedCb );
	buyBtn.SetText( L( "Buy" ));
	AddItem( buyBtn );
}

void CClientBuyMenu::Reload()
{
	if( m_iStartCat >= 0 )
		OpenCategory( m_iStartCat );
	else
		CloseCategory();
}

bool CClientBuyMenu::KeyDown( int key )
{
	// a category is open: 1..8 pick its weapons, 0 / Esc go back to the categories
	if( m_iCat >= 0 && eTransitionType != ANIM_CLOSING )
	{
		if( key >= '1' && key <= '8' )
		{
			int i = key - '1';
			if( i < m_iNumShown )
				weaponPressedCb( (void *)(intptr_t)i );
			return true;
		}
		if( key == '0' || key == K_ESCAPE || key == K_BACKSPACE )
		{
			PlayLocalSound( uiStatic.sounds[SND_OUT] );
			CloseCategory();
			return true;
		}
	}
	return BaseClass::KeyDown( key );
}

void CClientBuyMenu::Draw()
{
	const int money = Money();
	snprintf( m_szTitle, sizeof( m_szTitle ), "%s    $ %d", L( "Cstrike_Buy_Menu" ), money );
	szName = m_szTitle;

	// weapons that cost more than the money: dark text
	for( int i = 0; i < m_iNumShown; i++ )
	{
		const bool poor = s_bmWeapons[m_iShown[i]].price > money;
		weaponBtns[i]->colorBase = poor ? PackRGBA( 120, 90, 40, 255 ) : uiPromptTextColor;
	}

	if( m_iFocus >= 0 )
	{
		char name[64];
		WeaponName( m_iFocus, name, sizeof( name ));
		snprintf( m_szBuy, sizeof( m_szBuy ), "%s %s   $%d", L( "Buy" ), name, s_bmWeapons[m_iFocus].price );
		buyBtn.SetText( m_szBuy );
		buyBtn.Show();
	}
	else buyBtn.Hide();

	BaseClass::Draw();
	DrawDetails();
}

void CClientBuyMenu::DrawDetails( void )
{
	const unsigned int orange = PackAlpha( uiPromptTextColor, 255 );
	const unsigned int dim = PackRGBA( 200, 150, 70, 255 );
	const unsigned int green = PackRGBA( 120, 255, 120, 255 );
	const unsigned int red = PackRGBA( 255, 90, 70, 255 );
	const unsigned int stroke = PackAlpha( uiInputTextColor, 160 );

	Point base = m_scPos;
	#define BM_P( x, y ) ( base + Point( x, y ).Scale())
	#define BM_S( w, h ) ( Size( w, h ).Scale())

	HFont fSmall = QM_SMALLERFONT + 1, fTiny = QM_TINYFONT + 1;
	int hSmall = UI_SMALLER_CHAR_HEIGHT * uiStatic.scaleY;
	int hTiny = UI_TINY_CHAR_HEIGHT * uiStatic.scaleY;
	const int money = Money();

	// headers
	UI_DrawString( fTiny, BM_P( 40, 98 ), BM_S( 230, 20 ), L( "Cstrike_Select_Category" ), dim, hTiny, QM_LEFT, ETF_NOSIZELIMIT );
	if( m_iCat >= 0 )
	{
		static const char *catKeys[BM_NUM_CATS] = { "Cstrike_Pistols", "Cstrike_Shotguns", "Cstrike_SubMachineGuns",
			"Cstrike_Rifles", "Cstrike_MachineGuns", "Cstrike_Equipment" };
		char cat[64];
		BM_CleanName( L( catKeys[m_iCat] ), cat, sizeof( cat ));
		UI_DrawString( fSmall, BM_P( 290, 112 ), BM_S( 280, 30 ), cat, orange, hSmall, QM_LEFT, ETF_NOSIZELIMIT );

		// prices on the right of the weapon buttons
		for( int i = 0; i < m_iNumShown; i++ )
		{
			char p[16];
			const int price = s_bmWeapons[m_iShown[i]].price;
			snprintf( p, sizeof( p ), "$%d", price );
			UI_DrawString( fTiny, BM_P( 290, 150 + i * 42 ), BM_S( 272, 34 ), p, price > money ? red : green, hTiny, QM_RIGHT, ETF_NOSIZELIMIT );
		}
	}
	else
	{
		UI_DrawString( fTiny, BM_P( 290, 150 ), BM_S( 280, 120 ), L( "Choose a category" ), dim, hTiny, QM_LEFT, 0 );
	}

	if( m_iFocus < 0 )
		return;

	const bmWeapon_t &wp = s_bmWeapons[m_iFocus];

	// name and price
	char name[64];
	WeaponName( m_iFocus, name, sizeof( name ));
	UI_DrawString( fSmall, BM_P( 590, 112 ), BM_S( 220, 30 ), name, orange, hSmall, QM_LEFT, ETF_NOSIZELIMIT );
	char price[16];
	snprintf( price, sizeof( price ), "$%d", wp.price );
	UI_DrawString( fSmall, BM_P( 590, 112 ), BM_S( 310, 30 ), price, wp.price > money ? red : green, hSmall, QM_RIGHT, ETF_NOSIZELIMIT );

	// picture
	UI_FillRect( BM_P( 590, 150 ), BM_S( 310, 150 ), PackRGBA( 0, 0, 0, 160 ));
	char pic[64];
	snprintf( pic, sizeof( pic ), "gfx/vgui/%s.tga", wp.image );
	HIMAGE img = EngFuncs::PIC_Load( pic );
	if( img )
	{
		int iw = EngFuncs::PIC_Width( img ), ih = EngFuncs::PIC_Height( img );
		Size box = BM_S( 306, 146 );
		Point p = BM_P( 592, 152 );
		if( iw > 0 && ih > 0 )
		{
			float k = (float)box.w / iw;
			if( ih * k > box.h ) k = (float)box.h / ih;
			int dw = (int)( iw * k ), dh = (int)( ih * k );
			EngFuncs::PIC_Set( img, 255, 255, 255, 255 );
			EngFuncs::PIC_DrawTrans( p.x + ( box.w - dw ) / 2, p.y + ( box.h - dh ) / 2, dw, dh );
		}
	}
	{
		Point rp = BM_P( 590, 150 );
		Size rs = BM_S( 310, 150 );
		UI_DrawRectangle( rp.x, rp.y, rs.w, rs.h, stroke );
	}

	int y = 312;
	if( wp.cat == BM_EQUIPMENT )
	{
		// description
		CUtlString key;
		key.Format( "Cstrike_%sDescription", wp.name2 );
		const char *tr = BM_TranslateIfFound( key.String() );
		if( tr )
		{
			char desc[1024];
			BM_NoNewLines( tr, desc, sizeof( desc ));
			UI_DrawString( fTiny, BM_P( 590, y ), BM_S( 310, 250 ), desc, dim, hTiny, QM_TOPLEFT, 0 );
		}
		return;
	}

	// clip and rate of fire from the game's texts (when they exist)
	static const char *labels[2][2] = { { "CStrike_ClipCapacityLabel", "ClipCapacity" }, { "CStrike_RateOfFireLabel", "RateOfFire" } };
	for( int l = 0; l < 2; l++ )
	{
		CUtlString key;
		key.Format( "CStrike_%s%s", wp.name2, labels[l][1] );
		const char *val = BM_TranslateIfFound( key.String() );
		const char *lab = BM_TranslateIfFound( labels[l][0] );
		if( !val || !lab )
			continue;
		UI_DrawString( fTiny, BM_P( 590, y ), BM_S( 150, 22 ), lab, dim, hTiny, QM_LEFT, ETF_NOSIZELIMIT );
		UI_DrawString( fTiny, BM_P( 740, y ), BM_S( 160, 22 ), val, PackRGBA( 255, 220, 160, 255 ), hTiny, QM_LEFT, ETF_NOSIZELIMIT );
		y += 24;
	}

	// bars
	y += 8;
	const char *barNames[4] = { L( "Damage" ), L( "Fire rate" ), L( "Accuracy" ), L( "Mobility" ) };
	const float barValues[4] = { wp.dmg, wp.rof, wp.acc, wp.mob };
	for( int b = 0; b < 4; b++ )
	{
		UI_DrawString( fTiny, BM_P( 590, y ), BM_S( 120, 22 ), barNames[b], dim, hTiny, QM_LEFT, ETF_NOSIZELIMIT );
		Point bp = BM_P( 712, y + 5 );
		Size bs = BM_S( 188, 12 );
		UI_FillRect( bp, bs, PackRGBA( 60, 45, 20, 200 ));
		UI_FillRect( bp, Size( (int)( bs.w * barValues[b] ), bs.h ), orange );
		UI_DrawRectangle( bp.x, bp.y, bs.w, bs.h, stroke );
		y += 28;
	}

	#undef BM_P
	#undef BM_S
}

// made the first time it is opened (like the old menus), not when the library is loaded
static CClientBuyMenu &BM_Menu( void )
{
	static CClientBuyMenu menu;
	return menu;
}

static int BM_Team( int param2 )
{
	return param2 == 2 ? 2 : 1; // TEAM_CT = 2, everything else: T
}

void UI_BuyMenu_Show( int param1, int param2 ) { BM_Menu().Open( BM_Team( param2 ), -1 ); }
void UI_BuyMenu_Pistol_Show( int param1, int param2 ) { BM_Menu().Open( BM_Team( param2 ), BM_PISTOLS ); }
void UI_BuyMenu_Shotgun_Show( int param1, int param2 ) { BM_Menu().Open( BM_Team( param2 ), BM_SHOTGUNS ); }
void UI_BuyMenu_Submachine_Show( int param1, int param2 ) { BM_Menu().Open( BM_Team( param2 ), BM_SMG ); }
void UI_BuyMenu_Rifle_Show( int param1, int param2 ) { BM_Menu().Open( BM_Team( param2 ), BM_RIFLES ); }
void UI_BuyMenu_Machinegun_Show( int param1, int param2 ) { BM_Menu().Open( BM_Team( param2 ), BM_MG ); }
void UI_BuyMenu_Item_Show( int param1, int param2 ) { BM_Menu().Open( BM_Team( param2 ), BM_EQUIPMENT ); }
