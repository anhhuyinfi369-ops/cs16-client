/*
PCGloves.cpp -- [cs16-gloves] window "Inventory" (console: ui_inventory, ui_gloves):
gloves of the view model hands, the knife skin and gun skins

Gloves, pictures .bmp, .tga or .png, numbers 1 to 99:
  models/texture/hands/#M_S_<number>.bmp   male hands
  models/texture/hands/#F_S_<number>.bmp   female hands
Knives, numbers 1 to 99:
  models/knife/v_knife_<number>.mdl
Skins made here for a knife are in models/skin/design/ like those of the guns; the choice is kept
in cl_skin_knife (@<name>, 0 = none) next to cl_knife_skin.

Small pictures for this window (bmp, tga or png), number 0 = the usual ones:
  models/texture/hands/icon/M_S_<number>.bmp, F_S_<number>.bmp   256x256
  models/knife/icon/v_knife_<number>.bmp                         512x192
The large picture on the right has the same name in the folder icon/big/ (688x512), without
one the small picture is shown there.
A glove without one shows its own picture. No model is loaded into the game here, that is slow on a phone.

Only what is written in the lists (UTF-8) is shown, in the order of the list:
models/texture/hands/hands.txt
  1 Red black            glove 1, male and female
  M 2 Snake              male glove 2 only
  F 2 Flowers            female glove 2 only
  #M_S_3.bmp Brown       the same with the name of the picture
  // comment
models/knife/knife.txt
  1 Bayonet
  v_knife_2.mdl Butterfly

Guns: any .mdl from outside in models/skin/, written in models/skin/skin.txt
  v_ak47_beast.mdl AK-47 Beast        the gun is found in the name of the file
  m4a1 dragon.mdl M4A1 Dragon         gun first, when the name of the file does not tell it
  v_ak47_1 AK-47 Beast                without .mdl, like in knife.txt
  // comment
They take the place of the usual v_<gun>.mdl and are shown in the list under their gun, each one
with its own skins. p_ak47_1.mdl and w_ak47_1.mdl next to v_ak47_1.mdl are used as well.
Pictures (optional): models/skin/icon/<name of the file>.bmp, .tga or .png. Without one a picture
is made from the .mdl once and kept in models/skin/pic/.
Skins made in the game (button "New skin") are in models/skin/design/, see PCSkin.h.
The choice is kept in cl_skin_<gun>: name of the file without .mdl, @<name> = made in the game,
0 = the usual gun.

The choice is kept in cl_glove_male, cl_glove_female and cl_knife_skin (0 = the usual ones),
written when OK is pressed. The client library does the rest.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "PCWindow.h"
#include "PCSkin.h"

void UI_Gloves_Menu( void );

#define GLOVE_DIR  "models/texture/hands/"
#define KNIFE_DIR  "models/knife/"
#define INV_MAX    99
#define ICON_DIR   "icon/"
#define BIG_DIR    "icon/big/"

// layout: kinds, names, large picture from left to right
#define INV_TOP    30
#define INV_H      456
#define INV_KIND_W 139
#define INV_KIND_H 55       // 8 kinds fit, with more the column scrolls
#define INV_LIST_X 140
#define INV_LIST_W 206
#define INV_ROW_H  38
#define INV_BOX_X  346
#define INV_BOX_W  613
#define INV_CAP_H  52       // strip with the name over the picture

// guns: large picture, strip with the name, row of cards, buttons
#define SKIN_MAX   200
#define GUN_PIC_H  268
#define GUN_CAP_H  28
#define CARD_Y     ( INV_TOP + GUN_PIC_H + GUN_CAP_H + 8 )
#define CARD_W     114
#define CARD_H     94
#define CARD_GAP   7
#define CARD_X     ( INV_BOX_X + 8 )
#define CARDS_W    ( INV_BOX_W - 16 )
#define INV_ID_CARDS 40
#define INV_ID_VIEW  41
#define MSG_DELETE   1

#define INV_ID_KINDS 20
#define INV_ID_LIST  21     // + kind

// a further kind: one more here, in s_invTabs and s_invCvar, and its files in FindFiles / ReadList
enum { INV_MALE = 0, INV_FEMALE, INV_KNIFE, INV_COUNT, INV_GUN = INV_COUNT, INV_TABS };

static const char *s_invTabs[INV_TABS] = { "Male hands", "Female hands", "Knife skin", "Guns" };
static const char *s_invCvar[INV_COUNT] = { "cl_glove_male", "cl_glove_female", "cl_knife_skin" };

// the same names as in the client library (cl_skin_<key>); alt = other name in file names
static const struct { const char *key, *name, *alt; } s_guns[] =
{
	{ "ak47", "AK-47", "ak-47" }, { "m4a1", "M4A1", "m4" }, { "awp", "AWP", NULL },
	{ "deagle", "Desert Eagle", "desert" }, { "usp", "USP", NULL }, { "glock18", "Glock 18", "glock" },
	{ "aug", "AUG", NULL }, { "sg552", "SG 552", "552" }, { "famas", "Famas", NULL },
	{ "galil", "Galil", NULL }, { "scout", "Scout", NULL }, { "g3sg1", "G3SG1", NULL },
	{ "sg550", "SG 550", "550" }, { "m249", "M249", NULL }, { "mp5", "MP5", NULL },
	{ "p90", "P90", NULL }, { "ump45", "UMP45", "ump" }, { "mac10", "MAC-10", "mac-10" },
	{ "tmp", "TMP", NULL }, { "m3", "M3", NULL }, { "xm1014", "XM1014", NULL },
	{ "p228", "P228", NULL }, { "fiveseven", "Five-Seven", "57" }, { "elite", "Dual Elites", NULL }
};
#define GUN_COUNT (int)( sizeof( s_guns ) / sizeof( s_guns[0] ))
#define KNIFE( number ) ( GUN_COUNT + ( number )) // the knives go on after the guns, 0 = the usual one
#define MODEL( n ) ( KNIFE( INV_MAX + 1 ) + ( n ))     // then the models from outside, n = line in m_model
#define ALL_COUNT MODEL( SKIN_MAX )

// some engines give NULL for a cvar that is not there
static bool HasCvar( const char *name )
{
	const char *s = EngFuncs::GetCvarString( name );
	return s && s[0];
}

class CMenuPCGloves : public CPCWindow
{
public:
	CMenuPCGloves() : CPCWindow( "CMenuPCGloves", "Inventory", 960, 500 ), m_stage( "#skin_look.tga" ), m_iTab( 0 ), m_iLargeTab( -1 ), m_iRow( 0 )
	{
		memset( m_iCount, 0, sizeof( m_iCount ));
		memset( m_usual, 0, sizeof( m_usual ));
		memset( m_iPick, 0, sizeof( m_iPick ));
		memset( &m_large, 0, sizeof( m_large ));
		memset( m_skin, 0, sizeof( m_skin ));
		memset( m_gunPick, 0, sizeof( m_gunPick ));
		m_fScaleRefH = 370; // a large window, there are pictures to look at
		m_iSkins = m_iModels = m_iGunRow = 0;
		memset( m_model, 0, sizeof( m_model ));
		for( int i = 0; i < GUN_COUNT; i++ ) m_gunModel[i] = i;
		m_szMissing[0] = m_szPics[0] = m_szLook[0] = m_szOuter[0] = 0;
		m_iOuter = 0;
		m_cardScroll = m_cardFrom = 0;
		m_bCardMoved = m_b3D = m_bToCard = false;
		m_lookX = m_lookY = m_iWait = 0;
	}
	void Show() override;
	void DrawContents( void ) override;
	void DrawListRow( int listId, int row, int x, int y, int w, int h, bool selected ) override;
	void OnClose( void ) override { Leave(); }
	void OnMessage( int id, int button ) override;
	void Designed( const char *id ); // back from the design window

private:
	struct item_t
	{
		int number;
		char file[64];         // the picture to show, empty = none
		char name[48];
		HIMAGE pic;
		bool loaded;
	};

	void FindFiles( void );
	void ReadList( bool knives );
	void AddItem( int kind, int number, const char *name );
	int DarkList( int id, float x, float w, int rows, float rowH, pcListState_t &st );
	void Page( void );
	void DrawLarge( int row );
	void ListFill( int x, int y, int w, int h, unsigned int color );
	void FindIcons( bool big );
	void IconName( int kind, int number, char *out, int size, bool big = false ) const;
	item_t &Item( int row ) { return row > 0 ? m_list[m_iTab][row - 1] : m_usual[m_iTab]; }
	static void FreeItem( item_t &g );
	void FreePictures( void );
	void Leave( void ) { FreePictures(); m_stage.Close(); m_b3D = false; Skin_FreePics(); Hide(); }

	// guns
	struct skin_t
	{
		int gun;               // gun, KNIFE( number ) or MODEL( n ); of a model: its gun
		char file[SKIN_FILE];  // "@<name>" = made in the game; of a model: without .mdl
		char name[48];
		char icon[80];         // picture, empty = none
	};
	void ReadSkins( void );
	void AddDesigns( void );
	int FindGun( const char *file ) const;
	bool IsModel( int gun ) const { return gun >= MODEL( 0 ) && gun < MODEL( m_iModels ); }
	const char *Key( int gun ) const { return gun < GUN_COUNT ? s_guns[gun].key : ( IsModel( gun ) ? s_guns[m_model[gun - MODEL( 0 )].gun].key : SKIN_KNIFE ); }
	int FindModel( int gun, const char *file ) const; // -1 = not in the list
	void ChosenGuns( void );
	void GunRows( void );
	const char *Name( int gun );
	std::string Base( int gun ) const; // the model without a skin
	int Current( void );                // chosen gun or knife of this page
	void ChosenKnife( void );
	void PageGuns( void );
	void Cards( int gun, int count, int sel );
	void GunPicture( int gun, const skin_t *skin, bool card, int x, int y, int w, int h );
	void Look( int gun, const skin_t *skin, int x, int y, int w, int h );
	void CardFill( int x, int y, int w, int h, unsigned int color ) const;
	const skin_t *Skin( int gun, int n ) const; // n-th skin of a gun, from 1

	skin_t m_skin[SKIN_MAX];
	int m_iSkins;
	skin_t m_model[SKIN_MAX];             // of skin.txt
	int m_iModels;
	int m_gunModel[GUN_COUNT];            // the model each gun has: the gun itself or MODEL( n )
	std::vector<std::pair<int, int> > m_rows; // the list: gun, its model or -1 = the line of the gun
	int m_iGunRow;
	char m_gunPick[ALL_COUNT][SKIN_FILE]; // chosen here, goes to the cvars with OK
	char m_szMissing[SKIN_FILE + 8];      // first file of the list that is not there
	pcListState_t m_gunScroll;
	float m_cardScroll, m_cardFrom;
	bool m_bCardMoved, m_bToCard;         // m_bToCard: bring the chosen card into view
	std::vector<std::string> m_noPics;    // models a picture cannot be made of
	char m_szPics[SKIN_FILE + 20];        // the model whose picture is made next
	int m_iWait;
	char m_szOuter[SKIN_FILE];            // the design whose p_ and w_ pictures were checked
	int m_iOuter;                         // > 0: they are made soon

	CSkinStage m_stage;         // the gun in 3D, read when it is asked for
	bool m_b3D;
	char m_szLook[80];
	int m_lookX, m_lookY;

	item_t m_list[INV_COUNT][INV_MAX];
	item_t m_usual[INV_COUNT];  // number 0
	int m_iPick[INV_COUNT];     // chosen here, goes to the cvars with OK
	int m_iCount[INV_COUNT];
	pcListState_t m_scroll[INV_COUNT];
	pcListState_t m_kindScroll;
	item_t m_large;             // the large picture, only one is loaded
	int m_iLargeTab;
	int m_iRow;                 // line of the chosen one
	pcFont_t m_fName;
	int m_iTab;

	// files that are there: bit n = the n-th kind of file name, see AddItem
	unsigned char m_have[INV_COUNT][INV_MAX + 1];
	unsigned char m_icon[INV_COUNT][INV_MAX + 1];
	unsigned char m_big[INV_COUNT][INV_MAX + 1];
};

void CMenuPCGloves::Show( void )
{
	ForgetSavedCvars();
	FreePictures();
	memset( m_iCount, 0, sizeof( m_iCount ));
	FindFiles();
	ReadList( false );
	ReadList( true );
	ReadSkins();

	for( int k = 0; k < INV_COUNT; k++ )
	{
		item_t &u = m_usual[k];
		memset( &u, 0, sizeof( u ));
		Q_strncpy( u.name, L( k == INV_KNIFE ? "Usual knife" : "Usual hands" ), sizeof( u.name ));
		if( m_icon[k][0] ) IconName( k, 0, u.file, sizeof( u.file ));

		// the chosen one is in the middle of the list
		m_iPick[k] = (int)EngFuncs::GetCvarFloat( s_invCvar[k] );
		if( k == INV_KNIFE ) ChosenKnife();
		m_scroll[k] = pcListState_t();
		for( int i = 0; i < m_iCount[k]; i++ )
			if( m_list[k][i].number == m_iPick[k] )
				m_scroll[k].scroll = (float)( U( INV_ROW_H ) * ( i - 3 ));
	}
	m_iLargeTab = -1;
	CPCWindow::Show();
}

void CMenuPCGloves::FreeItem( item_t &g )
{
	if( g.pic )
		EngFuncs::PIC_Free( g.file );
	g.pic = 0;
	g.loaded = false;
}

void CMenuPCGloves::FreePictures( void )
{
	FreeItem( m_large );
	m_iLargeTab = -1;
	for( int k = 0; k < INV_COUNT; k++ )
	{
		FreeItem( m_usual[k] );
		for( int i = 0; i < m_iCount[k]; i++ )
			FreeItem( m_list[k][i] );
	}
}

static const char *s_exts[] = { "bmp", "tga", "png" };

// "<number>.<extension>" -> number, rest = the extension; -1 = something else
static int FileNumber( const char *s, const char **rest )
{
	if( !isdigit( (unsigned char)*s ) || ( *s == '0' && s[1] != '.' ))
		return -1;
	char *end;
	const long n = strtol( s, &end, 10 );
	if( n < 0 || n > INV_MAX || *end != '.' )
		return -1;
	*rest = end + 1;
	return (int)n;
}

// One look at each folder. Asking the engine for every possible name is very slow: each
// name that does not exist makes it read the folders of the game again.
void CMenuPCGloves::FindFiles( void )
{
	memset( m_have, 0, sizeof( m_have ));

	const char *ext = "";
	int numFiles = 0;
	char **files = EngFuncs::GetFilesList( GLOVE_DIR "*", &numFiles, false );
	for( int i = 0; files && i < numFiles; i++ )
	{
		const char *s = strrchr( files[i], '/' );
		s = s ? s + 1 : files[i];
		const bool hash = *s == '#';
		if( hash ) s++;
		const int hand = !strnicmp( s, "M_S_", 4 ) ? INV_MALE : ( !strnicmp( s, "F_S_", 4 ) ? INV_FEMALE : -1 );
		if( hand < 0 ) continue;
		const int n = FileNumber( s + 4, &ext );
		for( int e = 0; n > 0 && e < 3; e++ )
			if( !stricmp( ext, s_exts[e] ))
				m_have[hand][n] |= 1 << ( e + ( hash ? 0 : 3 ));
	}

	// the list above is gone after this call
	numFiles = 0;
	files = EngFuncs::GetFilesList( KNIFE_DIR "*", &numFiles, false );
	for( int i = 0; files && i < numFiles; i++ )
	{
		const char *s = strrchr( files[i], '/' );
		s = s ? s + 1 : files[i];
		if( strnicmp( s, "v_knife_", 8 )) continue;
		const int n = FileNumber( s + 8, &ext );
		if( n > 0 && !stricmp( ext, "mdl" ))
			m_have[INV_KNIFE][n] = 1;
	}

	FindIcons( false );
	FindIcons( true );
}

void CMenuPCGloves::FindIcons( bool big )
{
	unsigned char ( *have )[INV_MAX + 1] = big ? m_big : m_icon;
	const char *ext = "";
	memset( have, 0, sizeof( m_icon ));
	for( int d = 0; d < 2; d++ )
	{
		char mask[64];
		int numFiles = 0;
		snprintf( mask, sizeof( mask ), "%s%s*", d ? KNIFE_DIR : GLOVE_DIR, big ? BIG_DIR : ICON_DIR );
		char **files = EngFuncs::GetFilesList( mask, &numFiles, false );
		for( int i = 0; files && i < numFiles; i++ )
		{
			const char *s = strrchr( files[i], '/' );
			s = s ? s + 1 : files[i];
			const int kind = d ? ( !strnicmp( s, "v_knife_", 8 ) ? INV_KNIFE : -1 )
				: ( !strnicmp( s, "M_S_", 4 ) ? INV_MALE : ( !strnicmp( s, "F_S_", 4 ) ? INV_FEMALE : -1 ));
			if( kind < 0 ) continue;
			const int n = FileNumber( s + ( d ? 8 : 4 ), &ext );
			for( int e = 0; n >= 0 && e < 3; e++ )
				if( !stricmp( ext, s_exts[e] ))
					have[kind][n] |= 1 << e;
		}
	}
}

void CMenuPCGloves::IconName( int kind, int number, char *out, int size, bool big ) const
{
	static const char *names[INV_COUNT] = { "M_S_", "F_S_", "v_knife_" };
	const unsigned char have = big ? m_big[kind][number] : m_icon[kind][number];
	int e = 0;
	while( e < 2 && !( have & ( 1 << e ))) e++;
	snprintf( out, size, "%s%s%s%d.%s", kind == INV_KNIFE ? KNIFE_DIR : GLOVE_DIR, big ? BIG_DIR : ICON_DIR, names[kind], number, s_exts[e] );
}

static void CopyName( char *out, const char *name, int size )
{
	Q_strncpy( out, name, size );
	// do not leave half of a UTF-8 letter at the end
	int len = (int)strlen( out );
	if( len == size - 1 )
	{
		while( len > 0 && ( (unsigned char)out[len - 1] & 0xC0 ) == 0x80 ) len--;
		if( len > 0 && ( (unsigned char)out[len - 1] & 0x80 )) len--;
		out[len] = 0;
	}
}

// a line of the list; nothing happens when the file is missing or the number is there already
void CMenuPCGloves::AddItem( int kind, int number, const char *name )
{
	if( number < 1 || number > INV_MAX || !m_have[kind][number] )
		return;
	for( int i = 0; i < m_iCount[kind]; i++ )
		if( m_list[kind][i].number == number )
			return;
	if( m_iCount[kind] >= INV_MAX )
		return;

	item_t &g = m_list[kind][m_iCount[kind]++];
	g.number = number;
	g.pic = 0;
	g.loaded = false;

	if( m_icon[kind][number] )
		IconName( kind, number, g.file, sizeof( g.file ));
	else if( kind == INV_KNIFE )
		g.file[0] = 0;
	else
	{
		// the same order as the client library: with '#' first
		int t = 0;
		while( t < 5 && !( m_have[kind][number] & ( 1 << t ))) t++;
		snprintf( g.file, sizeof( g.file ), GLOVE_DIR "%s%s_%d.%s", t < 3 ? "#" : "", kind == INV_FEMALE ? "F_S" : "M_S", number, s_exts[t % 3] );
	}

	if( !name[0] )
	{
		snprintf( g.name, sizeof( g.name ), "%s %d", kind == INV_KNIFE ? L( "Knife skin" ) : L( "Glove" ), number );
		return;
	}
	CopyName( g.name, name, sizeof( g.name ));
}

void CMenuPCGloves::ReadList( bool knives )
{
	int size = 0;
	byte *file = EngFuncs::COM_LoadFile( knives ? KNIFE_DIR "knife.txt" : GLOVE_DIR "hands.txt", &size );
	if( !file )
		return;

	const char *p = (const char *)file, *end = p + size;
	if( size >= 3 && !memcmp( p, "\xEF\xBB\xBF", 3 )) p += 3;

	while( p < end && *p )
	{
		char line[256];
		int n = 0;
		for( ; p < end && *p && *p != '\n'; p++ )
			if( n < (int)sizeof( line ) - 1 )
				line[n++] = ( *p == '\t' || *p == '\r' || *p == '"' || *p == '=' ) ? ' ' : *p;
		if( p < end && *p == '\n' ) p++;
		while( n > 0 && line[n - 1] == ' ' ) n--;
		line[n] = 0;

		char *s = line;
		while( *s == ' ' ) s++;
		if( !*s || ( s[0] == '/' && s[1] == '/' )) continue;

		// gloves: "M 2 name", "#M_S_2.bmp name", "M_S_2 name" or "2 name"
		// knives: "v_knife_2.mdl name" or "2 name"
		int hand = -1;
		if( knives )
		{
			if( !strnicmp( s, "v_knife_", 8 )) s += 8;
		}
		else
		{
			if( *s == '#' ) s++;
			const char c = (char)toupper( (unsigned char)*s );
			if( c == 'M' || c == 'F' )
			{
				hand = c == 'F' ? INV_FEMALE : INV_MALE;
				s++;
				if( !strnicmp( s, "_S_", 3 )) s += 3;
				while( *s == ' ' ) s++;
			}
		}
		if( !isdigit( (unsigned char)*s )) continue;
		const int number = (int)strtol( s, &s, 10 );
		if( !strnicmp( s, ".bmp", 4 ) || !strnicmp( s, ".tga", 4 ) || !strnicmp( s, ".png", 4 ) || !strnicmp( s, ".mdl", 4 )) s += 4;
		while( *s == ' ' || *s == '.' || *s == ':' || *s == '-' || *s == '|' ) s++;

		if( knives ) AddItem( INV_KNIFE, number, s );
		else
		{
			if( hand != INV_FEMALE ) AddItem( INV_MALE, number, s );
			if( hand != INV_MALE ) AddItem( INV_FEMALE, number, s );
		}
	}
	EngFuncs::COM_FreeFile( file );
}

// ---- guns -----------------------------------------------------------------
static bool EndsWith( const char *s, const char *end )
{
	const size_t a = strlen( s ), b = strlen( end );
	return a >= b && !stricmp( s + a - b, end );
}

static const char *FindNoCase( const char *s, const char *what )
{
	const size_t n = strlen( what );
	for( ; *s; s++ )
		if( !strnicmp( s, what, n ))
			return s;
	return NULL;
}

// The gun a file belongs to: v_<gun>... first, then the gun anywhere in the name.
// The longest name wins (m3 and m249, usp and ump45).
int CMenuPCGloves::FindGun( const char *file ) const
{
	const char *s = !strnicmp( file, "v_", 2 ) ? file + 2 : file;
	for( int pass = 0; pass < 2; pass++ )
	{
		int best = -1;
		size_t bestLen = 0;
		for( int i = 0; i < GUN_COUNT; i++ )
			for( int a = 0; a < 2; a++ )
			{
				const char *name = a ? s_guns[i].alt : s_guns[i].key;
				const size_t len = name ? strlen( name ) : 0;
				if( len <= bestLen ) continue;
				if( pass ? FindNoCase( s, name ) != NULL : !strnicmp( s, name, len ))
				{
					best = i;
					bestLen = len;
				}
			}
		if( best >= 0 ) return best;
	}
	return -1;
}

void CMenuPCGloves::ReadSkins( void )
{
	static char mdl[SKIN_MAX][SKIN_FILE], pics[SKIN_MAX][SKIN_FILE + 4];
	int numMdl = 0, numPics = 0;

	m_iSkins = 0;
	m_szMissing[0] = m_szPics[0] = 0;
	m_noPics.clear();
	m_b3D = false;
	m_bToCard = true;
	m_szOuter[0] = 0;
	m_iOuter = 0;

	m_iModels = 0;

	// one look at the folder, see FindFiles
	int numFiles = 0;
	char **files = EngFuncs::GetFilesList( SKIN_DIR "*", &numFiles, false );
	for( int i = 0; files && i < numFiles && numMdl < SKIN_MAX; i++ )
	{
		const char *s = strrchr( files[i], '/' );
		s = s ? s + 1 : files[i];
		if( !EndsWith( s, ".mdl" ) || strlen( s ) - 4 >= SKIN_FILE ) continue;
		Q_strncpy( mdl[numMdl], s, strlen( s ) - 3 );
		numMdl++;
	}
	numFiles = 0;
	files = EngFuncs::GetFilesList( SKIN_DIR ICON_DIR "*", &numFiles, false );
	for( int i = 0; files && i < numFiles && numPics < SKIN_MAX; i++ )
	{
		const char *s = strrchr( files[i], '/' );
		s = s ? s + 1 : files[i];
		if(( EndsWith( s, ".bmp" ) || EndsWith( s, ".tga" ) || EndsWith( s, ".png" )) && strlen( s ) < sizeof( pics[0] ))
			Q_strncpy( pics[numPics++], s, sizeof( pics[0] ));
	}

	int size = 0;
	byte *file = EngFuncs::COM_LoadFile( SKIN_DIR "skin.txt", &size );
	if( !file )
	{
		AddDesigns();
		ChosenGuns();
		return;
	}

	const char *p = (const char *)file, *end = p + size;
	if( size >= 3 && !memcmp( p, "\xEF\xBB\xBF", 3 )) p += 3;
	while( p < end && *p )
	{
		char line[256];
		int n = 0;
		for( ; p < end && *p && *p != '\n'; p++ )
			if( n < (int)sizeof( line ) - 1 )
				line[n++] = ( *p == '\t' || *p == '\r' || *p == '"' || *p == '=' ) ? ' ' : *p;
		if( p < end && *p == '\n' ) p++;
		while( n > 0 && line[n - 1] == ' ' ) n--;
		line[n] = 0;

		char *s = line;
		while( *s == ' ' ) s++;
		if( !*s || ( s[0] == '/' && s[1] == '/' )) continue;
		if( !strnicmp( s, SKIN_DIR, strlen( SKIN_DIR ))) s += strlen( SKIN_DIR );

		// the file goes up to ".mdl" (it may have spaces), without ".mdl" up to the first space
		char *name = (char *)FindNoCase( s, ".mdl" );
		if( name )
		{
			*name = 0;
			name += 4;
		}
		else if(( name = strchr( s, ' ' )) != NULL )
			*name++ = 0;
		else
			name = line + n;
		while( *name == ' ' || *name == ':' || *name == '-' || *name == '|' ) name++;

		// "m4a1 dragon.mdl": the first word is the gun, unless there is a file with this whole name
		int gun = -1, found = -1;
		for( int i = 0; i < numMdl && found < 0; i++ )
			if( !stricmp( mdl[i], s )) found = i;
		char *space = strchr( s, ' ' );
		if( found < 0 && space )
		{
			char word[32];
			Q_strncpy( word, s, Q_min( (int)sizeof( word ), (int)( space - s ) + 1 ));
			const char *key = !strnicmp( word, "v_", 2 ) ? word + 2 : word;
			for( int i = 0; i < GUN_COUNT; i++ )
				if( !stricmp( key, s_guns[i].key ) || ( s_guns[i].alt && !stricmp( key, s_guns[i].alt ))) gun = i;
			if( gun >= 0 )
			{
				s = space;
				while( *s == ' ' ) s++;
				for( int i = 0; i < numMdl && found < 0; i++ )
					if( !stricmp( mdl[i], s )) found = i;
			}
		}
		if( gun < 0 ) gun = FindGun( s );
		if( found < 0 || gun < 0 )
		{
			if( !m_szMissing[0] ) snprintf( m_szMissing, sizeof( m_szMissing ), "%.*s.mdl", SKIN_FILE - 1, s );
			continue;
		}

		bool twice = false;
		for( int i = 0; i < m_iModels; i++ )
			if( m_model[i].gun == gun && !stricmp( m_model[i].file, mdl[found] )) twice = true;
		if( twice || m_iModels >= SKIN_MAX ) continue;

		skin_t &k = m_model[m_iModels++];
		k.gun = gun;
		k.icon[0] = 0;
		Q_strncpy( k.file, mdl[found], sizeof( k.file ));
		CopyName( k.name, name[0] ? name : k.file, sizeof( k.name ));
		const size_t len = strlen( k.file );
		for( int i = 0; i < numPics; i++ )
			if( !strnicmp( pics[i], k.file, len ) && pics[i][len] == '.' && !strchr( pics[i] + len + 1, '.' ))
				snprintf( k.icon, sizeof( k.icon ), SKIN_DIR ICON_DIR "%s", pics[i] );
	}
	EngFuncs::COM_FreeFile( file );
	AddDesigns();
	ChosenGuns();
}

int CMenuPCGloves::FindModel( int gun, const char *file ) const
{
	for( int i = 0; i < m_iModels; i++ )
		if( m_model[i].gun == gun && !stricmp( m_model[i].file, file )) return MODEL( i );
	return -1;
}

// what the cvars say: the model of each gun and the skin on it
void CMenuPCGloves::ChosenGuns( void )
{
	for( int i = 0; i < ALL_COUNT; i++ ) Q_strncpy( m_gunPick[i], "0", sizeof( m_gunPick[i] ));
	for( int i = 0; i < GUN_COUNT; i++ )
	{
		char cvar[32];
		snprintf( cvar, sizeof( cvar ), "cl_skin_%s", s_guns[i].key );
		const char *now = EngFuncs::GetCvarString( cvar );
		m_gunModel[i] = i;
		if( !now || !now[0] ) continue;
		const int model = now[0] == '@' ? -1 : FindModel( i, now );
		if( model >= 0 )
		{
			m_gunModel[i] = model;
			continue;
		}
		for( int n = 0; now[0] == '@' && n < m_iSkins; n++ )
			if( !stricmp( m_skin[n].file, now )) m_gunModel[i] = m_skin[n].gun;
		Q_strncpy( m_gunPick[m_gunModel[i]], now, sizeof( m_gunPick[0] )); // also one that is not in the list: OK leaves it alone
	}
}

// The guns, and under the open one its models when there are some.
void CMenuPCGloves::GunRows( void )
{
	m_rows.clear();
	for( int g = 0; g < GUN_COUNT; g++ )
	{
		m_rows.push_back( std::make_pair( g, -1 ));
		if( g != m_iGunRow ) continue;
		for( int i = 0; i < m_iModels; i++ )
		{
			if( m_model[i].gun != g ) continue;
			if( m_rows.back().second < 0 ) m_rows.push_back( std::make_pair( g, g ));
			m_rows.push_back( std::make_pair( g, MODEL( i )));
		}
	}
}

// "v_knife_5" -> 5
static int KnifeNumber( const char *model )
{
	const int n = !strnicmp( model, "v_knife_", 8 ) ? atoi( model + 8 ) : 0;
	return n > 0 && n <= INV_MAX ? n : 0;
}

// the knife in cl_skin_knife goes before the number in cl_knife_skin, like in the client library
void CMenuPCGloves::ChosenKnife( void )
{
	const char *now = EngFuncs::GetCvarString( "cl_skin_knife" );
	skinInfo_t info;
	if( !now || now[0] != '@' || !Skin_Info( now + 1, info )) return;
	m_iPick[INV_KNIFE] = KnifeNumber( info.model );
	Q_strncpy( m_gunPick[KNIFE( m_iPick[INV_KNIFE] )], now, sizeof( m_gunPick[0] ));
}

std::string CMenuPCGloves::Base( int gun ) const
{
	char name[32] = "0";
	if( IsModel( gun )) return m_model[gun - MODEL( 0 )].file;
	if( gun > KNIFE( 0 )) snprintf( name, sizeof( name ), "v_knife_%d", gun - KNIFE( 0 ));
	return name;
}

const char *CMenuPCGloves::Name( int gun )
{
	if( gun < GUN_COUNT ) return s_guns[gun].name;
	if( IsModel( gun )) return m_model[gun - MODEL( 0 )].name;
	for( int i = 0; i < m_iCount[INV_KNIFE]; i++ )
		if( KNIFE( m_list[INV_KNIFE][i].number ) == gun ) return m_list[INV_KNIFE][i].name;
	return m_usual[INV_KNIFE].name;
}

int CMenuPCGloves::Current( void )
{
	if( m_iTab == INV_GUN ) return m_gunModel[m_iGunRow];
	for( int i = 0; i < m_iCount[INV_KNIFE]; i++ )
		if( m_list[INV_KNIFE][i].number == m_iPick[INV_KNIFE] ) return KNIFE( m_iPick[INV_KNIFE] );
	return KNIFE( 0 );
}

void CMenuPCGloves::AddDesigns( void )
{
	std::vector<skinInfo_t> list;
	Skin_List( list );
	for( size_t i = 0; i < list.size() && m_iSkins < SKIN_MAX; i++ )
		for( int g = 0; g <= GUN_COUNT; g++ )
		{
			if( stricmp( list[i].gun, Key( g ))) continue;
			skin_t &k = m_skin[m_iSkins++];
			const int model = g < GUN_COUNT ? FindModel( g, list[i].model ) : -1;
			k.gun = g == GUN_COUNT ? KNIFE( KnifeNumber( list[i].model )) : ( model >= 0 ? model : g );
			snprintf( k.file, sizeof( k.file ), "@%s", list[i].id );
			CopyName( k.name, list[i].name, sizeof( k.name ));
			Skin_PicName( list[i].gun, list[i].model, list[i].id, false, k.icon, sizeof( k.icon ));
			break;
		}
}

const CMenuPCGloves::skin_t *CMenuPCGloves::Skin( int gun, int n ) const
{
	for( int i = 0; i < m_iSkins; i++ )
		if( m_skin[i].gun == gun && --n == 0 )
			return &m_skin[i];
	return NULL;
}

// ---- pictures of the guns ----
// Pictures of models from outside and of the usual guns are made once from the .mdl. That takes
// a moment, so there is one frame with a message before it, and only one is made at a time.
void CMenuPCGloves::GunPicture( int gun, const skin_t *k, bool card, int x, int y, int w, int h )
{
	char path[128];
	const std::string base = Base( gun );
	const char *model = k ? k->file : base.c_str(), *icon = k ? k->icon : ( IsModel( gun ) ? m_model[gun - MODEL( 0 )].icon : "" );
	bool usual = false;
	if( k && k->file[0] == '@' ) Skin_PicName( Key( gun ), "0", k->file + 1, card, path, sizeof( path ));
	else if( icon[0] ) Q_strncpy( path, icon, sizeof( path ));
	else
	{
		const std::string id = strcmp( model, "0" ) ? model : std::string( "0" ) + Key( gun );
		const int knife = IsModel( gun ) ? -1 : gun - KNIFE( 0 );
		bool none = false;
		for( size_t i = 0; i < m_noPics.size(); i++ )
			if( m_noPics[i] == id )
			{
				if( knife >= 0 && ( m_big[INV_KNIFE][knife] || m_icon[INV_KNIFE][knife] ))
				{
					none = true;
					break;
				}
				if( !card ) PC_Text( Font(), x, y, w, h, L( "This model cannot be shown" ), g_pcScheme.textDim, QM_CENTER );
				return;
			}
		if( none ) IconName( INV_KNIFE, knife, path, sizeof( path ), m_big[INV_KNIFE][knife] != 0 ); // a ready made one
		else Skin_PicName( Key( gun ), model, NULL, card, path, sizeof( path ));
		usual = !none;
	}
	const HIMAGE pic = Skin_Pic( path );
	if( !pic && usual )
	{
		if( !card ) PC_Text( Font(), x, y, w, h, L( "Making the picture..." ), g_pcScheme.textDim, QM_CENTER );
		if( m_szPics[0] ) return;
		Q_strncpy( m_szPics, model, sizeof( m_szPics ));
		m_iWait = 2;
		return;
	}
	const int iw = pic ? EngFuncs::PIC_Width( pic ) : 0, ih = pic ? EngFuncs::PIC_Height( pic ) : 0;
	if( iw <= 0 || ih <= 0 ) return;
	const float z = Q_min( (float)w / iw, (float)h / ih );
	const int pw = (int)( iw * z ), ph = (int)( ih * z );
	EngFuncs::PIC_Set( pic, 255, 255, 255, 255 );
	EngFuncs::PIC_DrawTrans( x + ( w - pw ) / 2, y + ( h - ph ) / 2, pw, ph );
}

// the gun in 3D without hands, turned with the finger
void CMenuPCGloves::Look( int gun, const skin_t *k, int x, int y, int w, int h )
{
	char want[80];
	const std::string base = Base( gun );
	snprintf( want, sizeof( want ), "%s/%s", Key( gun ), k ? k->file : base.c_str( ));
	if( strcmp( want, m_szLook ))
	{
		// the first time only the message is drawn
		if( m_szLook[0] != '?' )
		{
			Q_strncpy( m_szLook, "?", sizeof( m_szLook ));
			PC_Text( Font(), x, y, w, h, L( "Reading the gun..." ), g_pcScheme.textBright, QM_CENTER );
			return;
		}
		Q_strncpy( m_szLook, want, sizeof( m_szLook ));
		m_stage.view.Reset();
		m_stage.view.yaw = 25;
		m_stage.view.pitch = 10;
		if( k && k->file[0] == '@' ) Skin_LoadGun( m_stage.gun, Key( gun ), "0", k->file + 1 );
		else Skin_LoadGun( m_stage.gun, Key( gun ), k ? k->file : base.c_str(), NULL );
		m_stage.Dirty();
	}
	if( !m_stage.gun.Loaded( ))
	{
		PC_Text( Font(), x, y, w, h, L( m_stage.gun.szError ), g_pcScheme.textDim, QM_CENTER );
		return;
	}
	m_stage.Draw( x, y, w, h );
}

void CMenuPCGloves::CardFill( int x, int y, int w, int h, unsigned int color ) const
{
	const int a = Q_max( x, X( CARD_X )), b = Q_min( x + w, X( CARD_X ) + U( CARDS_W ));
	if( b > a ) UI_FillRect( a, y, b - a, h, color );
}

// the usual gun, then its skins; the row is moved with the finger
void CMenuPCGloves::Cards( int gun, int count, int sel )
{
	const pcScheme_t &s = g_pcScheme;
	const int x = X( CARD_X ), y = Y( CARD_Y ), w = U( CARDS_W ), h = U( CARD_H ), step = U( CARD_W + CARD_GAP ), cw = U( CARD_W ), nh = U( 24 );
	const int most = Q_max( 0, ( count + 1 ) * step - U( CARD_GAP ) - w );
	if( m_bToCard ) m_cardScroll = ( sel * step - ( w - cw ) / 2 ) / k;
	m_bToCard = false;
	if( !Modal() && m_iActive == 0 && PressedIn( x, y, w, h ))
	{
		m_iActive = INV_ID_CARDS;
		m_cardFrom = m_cardScroll;
		m_bCardMoved = false;
	}
	if( m_iActive == INV_ID_CARDS )
	{
		const int dx = uiStatic.cursorX - in.px;
		if( abs( dx ) > U( 6 )) m_bCardMoved = true;
		if( m_bCardMoved ) m_cardScroll = m_cardFrom - dx / k;
		if( !in.down )
		{
			const int at = in.rx - x + (int)( m_cardScroll * k );
			if( !m_bCardMoved && at >= 0 && at % step < cw && at / step <= count )
			{
				const int n = at / step;
				Q_strncpy( m_gunPick[gun], n ? Skin( gun, n )->file : "0", sizeof( m_gunPick[gun] ));
				EngFuncs::PlayLocalSound( uiStatic.sounds[SND_MOVE] );
			}
			m_iActive = 0;
			in.released = false;
		}
	}
	m_cardScroll = Q_max( 0.0f, Q_min( most / k, m_cardScroll ));

	EngFuncs::PIC_EnableScissor( x, y, w, h );
	for( int i = 0; i <= count; i++ )
	{
		const int cx = x + i * step - (int)( m_cardScroll * k );
		if( cx + cw <= x || cx >= x + w ) continue;
		const skin_t *skin = i ? Skin( gun, i ) : NULL;
		if( cx >= x && cx + cw <= x + w ) Skin_Background( cx, y, cw, h - nh );
		else CardFill( cx, y, cw, h - nh, PackRGBA( 76, 81, 93, 255 ));
		GunPicture( gun, skin, true, cx + U( 3 ), y, cw - U( 6 ), h - nh );
		CardFill( cx, y + h - nh, cw, nh, PackRGBA( 34, 40, 36, 255 ));
		PC_Text( Font(), cx + U( 3 ), y + h - nh, cw - U( 6 ), nh, skin ? skin->name : L( gun < GUN_COUNT ? "Usual gun" : "Usual look" ), i == sel ? s.textBright : s.text, QM_CENTER );
		if( i != sel ) continue;
		const int t = Q_max( 2, U( 2 ));
		CardFill( cx, y, cw, t, s.accent );
		CardFill( cx, y + h - t, cw, t, s.accent );
		CardFill( cx, y, t, h, s.accent );
		CardFill( cx + cw - t, y, t, h, s.accent );
	}
	EngFuncs::PIC_DisableScissor();
	if( most > 0 )
	{
		const int by = y + h + U( 4 ), bw = (int)( (float)w * w / ( w + most ));
		UI_FillRect( x, by, w, U( 3 ), PackRGBA( 52, 59, 46, 255 ));
		UI_FillRect( x + (int)(( w - bw ) * ( m_cardScroll * k / most )), by, bw, U( 3 ), s.borderLight );
	}
}

static CMenuPCGloves *s_pPCGloves = NULL;
static void GunDesigned( const char *id ) { if( s_pPCGloves ) s_pPCGloves->Designed( id ); }

void CMenuPCGloves::Designed( const char *id )
{
	static char keep[ALL_COUNT][SKIN_FILE];
	int models[GUN_COUNT];
	memcpy( keep, m_gunPick, sizeof( keep ));
	memcpy( models, m_gunModel, sizeof( models ));
	const int count = m_iModels;
	ReadSkins();
	if( m_iModels == count ) // else skin.txt has been changed: what is saved counts
	{
		memcpy( m_gunPick, keep, sizeof( keep ));
		memcpy( m_gunModel, models, sizeof( models ));
	}
	m_szLook[0] = 0;
	if( id ) snprintf( m_gunPick[Current()], sizeof( m_gunPick[0] ), "@%s", id );
}

void CMenuPCGloves::OnMessage( int id, int button )
{
	char *pick = m_gunPick[Current()];
	if( id != MSG_DELETE || button != 0 || pick[0] != '@' ) return;
	char cvar[32];
	snprintf( cvar, sizeof( cvar ), "cl_skin_%s", Key( Current( )));
	if( HasCvar( cvar ) && !strcmp( EngFuncs::GetCvarString( cvar ), pick ))
		EngFuncs::CvarSetString( cvar, m_iTab == INV_GUN ? Base( Current( )).c_str() : "0" ); // its files are gone, also when Cancel is pressed after this
	Skin_Delete( pick + 1 );
	Q_strncpy( pick, "0", sizeof( m_gunPick[0] ));
	Designed( NULL );
}

void CMenuPCGloves::PageGuns( void )
{
	const pcScheme_t &s = g_pcScheme;
	const int x = X( INV_BOX_X ), y = Y( INV_TOP ), w = X( INV_BOX_X + INV_BOX_W ) - x, h = U( INV_H );

	const bool knives = m_iTab == INV_KNIFE;
	m_iRow = 0; // DrawListRow marks it
	if( knives )
	{
		for( int i = 0; i < m_iCount[INV_KNIFE]; i++ )
			if( m_list[INV_KNIFE][i].number == m_iPick[INV_KNIFE] ) m_iRow = i + 1;
	}
	else
	{
		GunRows();
		for( size_t i = 0; i < m_rows.size(); i++ )
			if( m_rows[i].first == m_iGunRow && ( m_rows[i].second < 0 || m_rows[i].second == m_gunModel[m_iGunRow] )) m_iRow = (int)i;
	}
	const int row = DarkList( INV_ID_LIST + m_iTab, INV_LIST_X, INV_LIST_W, knives ? m_iCount[INV_KNIFE] + 1 : (int)m_rows.size(), INV_ROW_H, knives ? m_scroll[INV_KNIFE] : m_gunScroll );
	if( row >= 0 && row != m_iRow )
	{
		if( knives ) m_iPick[INV_KNIFE] = Item( row ).number;
		else if( m_rows[row].second >= 0 ) m_gunModel[m_iGunRow] = m_rows[row].second;
		else if( m_rows[row].first != m_iGunRow )
		{
			// the models of the last one go away: the line that was touched stays where it is
			const int lines = (int)m_rows.size() - GUN_COUNT;
			if( m_rows[row].first > m_iGunRow ) m_gunScroll.scroll = Q_max( 0.0f, m_gunScroll.scroll - lines * U( INV_ROW_H ));
			m_iGunRow = m_rows[row].first;
			GunRows();
		}
		m_bToCard = true;
		m_b3D = false;
	}

	const int gun = Current();
	int count = 0, sel = 0;
	for( const skin_t *n; ( n = Skin( gun, count + 1 )) != NULL; )
		if( !stricmp( n->file, m_gunPick[gun] )) sel = ++count;
		else count++;
	const skin_t *skin = sel ? Skin( gun, sel ) : NULL;

	// ---- large picture, or the gun in 3D when it is asked for ----
	const int ph = U( GUN_PIC_H ), ty = y + ph, th = U( GUN_CAP_H );
	Skin_Background( x, y, w, ph );
	UI_FillRect( x, ty + th, w, y + h - ty - th, PackRGBA( 62, 66, 76, 255 ));
	if( m_b3D ) Look( gun, skin, x, y, w, ph );
	else
	{
		if( m_szLook[0] ) { m_stage.Close(); m_szLook[0] = 0; }
		GunPicture( gun, skin, false, x + U( 8 ), y + U( 30 ), w - U( 16 ), ph - U( 34 ));
	}
	if( Button( 905, INV_BOX_X + INV_BOX_W - 118, INV_TOP + 7, 110, 32, m_b3D ? "Hide 3D" : "Show in 3D" )) m_b3D = !m_b3D;
	if( m_b3D )
	{
		PC_Text( Font(), x + U( 12 ), y + U( 8 ), w - U( 150 ), U( 22 ), L( "Drag to turn the gun" ), s.textDim, QM_LEFT );
		if( !Modal() && m_iActive == 0 && PressedIn( x, y, w, ph ))
		{
			m_iActive = INV_ID_VIEW;
			m_lookX = in.px;
			m_lookY = in.py;
		}
		if( m_iActive == INV_ID_VIEW )
		{
			if( m_stage.gun.Loaded( )) m_stage.Turn( uiStatic.cursorX - m_lookX, uiStatic.cursorY - m_lookY );
			m_lookX = uiStatic.cursorX;
			m_lookY = uiStatic.cursorY;
			if( !in.down ) { m_iActive = 0; in.released = false; }
		}
	}
	else if( knives && !m_iCount[INV_KNIFE] )
		LabelWrap( INV_BOX_X + 12, INV_TOP + 6, INV_BOX_W - 150, 44, "Only knives written in knife.txt in the same folder are shown, for example: 1 Bayonet" );
	else if( !knives && m_szMissing[0] )
	{
		char txt[160];
		snprintf( txt, sizeof( txt ), "%s %s", L( "In the list but not found:" ), m_szMissing );
		PC_Text( Font(), x + U( 12 ), y + U( 8 ), w - U( 150 ), U( 22 ), txt, s.textDim, QM_LEFT );
	}
	else if( !knives && (int)m_rows.size() == GUN_COUNT ) // no models for this gun
	{
		char txt[160];
		snprintf( txt, sizeof( txt ), "%s v_%s_1.mdl", L( "Another model: put it into models/skin and write it in skin.txt:" ), Key( gun ));
		PC_Text( Font(), x + U( 12 ), y + U( 8 ), w - U( 136 ), U( 22 ), txt, s.textDim, QM_LEFT );
	}

	// ---- strip ----
	char txt[128];
	UI_FillRect( x, ty, w, th, PackRGBA( 38, 42, 46, 255 ));
	const bool own = skin && skin->file[0] == '@';
	snprintf( txt, sizeof( txt ), own ? "%s: %s (%s)" : "%s: %s", Name( gun ), skin ? skin->name : L( gun < GUN_COUNT ? "Usual gun" : "Usual look" ), L( "own work" ));
	PC_Text( m_fName.GetPx( s.titleFont, U( 16 )), x + U( 14 ), ty, w - U( 90 ), th, txt, s.textBright, QM_LEFT );
	snprintf( txt, sizeof( txt ), "%d / %d", sel + 1, count + 1 );
	PC_Text( Font(), x + w - U( 80 ), ty, U( 68 ), th, txt, s.textDim, QM_RIGHT );

	Cards( gun, count, sel );

	// ---- buttons; OK and Cancel are drawn by DrawContents ----
	const char *id = own ? skin->file + 1 : NULL;
	if( Skin_MainButton( this, 910, INV_BOX_X + 8, 443, 140, 36, "+ New skin" ))
	{
		// starts from the gun that is chosen, a design from the model it was made on
		char model[SKIN_FILE];
		skinInfo_t info;
		Q_strncpy( model, Base( gun ).c_str(), sizeof( model ));
		if( own && Skin_Info( id, info )) Q_strncpy( model, info.model, sizeof( model ));
		m_b3D = false;
		Skin_Design( Key( gun ), Name( gun ), model, NULL, GunDesigned );
		return;
	}
	if( Button( 911, INV_BOX_X + 156, 443, 80, 36, "Edit", false, own ))
	{
		m_b3D = false;
		Skin_Design( Key( gun ), Name( gun ), "0", id, GunDesigned );
		return;
	}
	if( Button( 912, INV_BOX_X + 244, 443, 80, 36, "Delete", false, own ))
		Message( MSG_DELETE, s_invTabs[m_iTab], "Delete this skin? It cannot be brought back.", "Delete", "Cancel" );

	// ---- one missing picture ----
	if( m_szPics[0] && --m_iWait < 0 )
	{
		if( !Skin_ModelPics( Key( gun ), m_szPics, true ))
			m_noPics.push_back( strcmp( m_szPics, "0" ) ? std::string( m_szPics ) : std::string( "0" ) + Key( gun ));
		m_szPics[0] = 0;
	}

	// ---- a design without pictures for the p_ and w_ models, from before there were any ----
	if( own && strcmp( m_szOuter, skin->file ))
	{
		Q_strncpy( m_szOuter, skin->file, sizeof( m_szOuter ));
		m_iOuter = Skin_NeedsOuter( id ) ? 3 : 0;
	}
	if( own && m_iOuter > 0 )
	{
		PC_Text( Font(), x, y + U( 30 ), w, U( 24 ), L( "Making the picture..." ), s.textBright, QM_CENTER );
		if( --m_iOuter == 0 ) Skin_MakeOuter( id );
	}
}

// the scissor does not hold for filled boxes: keep them inside the list
void CMenuPCGloves::ListFill( int x, int y, int w, int h, unsigned int color )
{
	const int top = Q_max( y, Y( INV_TOP ));
	const int bottom = Q_min( y + h, Y( INV_TOP ) + U( INV_H ));
	if( bottom > top ) UI_FillRect( x, top, w, bottom - top, color );
}

// rows of both columns
void CMenuPCGloves::DrawListRow( int listId, int row, int x, int y, int w, int h, bool selected )
{
	const pcScheme_t &s = g_pcScheme;
	if( listId == INV_ID_KINDS )
	{
		const int gap = U( 7 ), bx = x + U( 5 ), by = y + gap, bw = w - U( 5 ), bh = h - gap;
		selected = row == m_iTab;
		ListFill( bx, by, bw, bh, selected ? s.selBg : PackRGBA( 52, 59, 46, 255 ));
		PC_Text( Font(), bx, by, bw, bh, L( s_invTabs[row] ), selected ? s.textBright : s.text, QM_CENTER );
		return;
	}
	selected = row == m_iRow;
	if( selected ) ListFill( x, y, w, h, s.selBg );
	if( m_iTab == INV_GUN )
	{
		if( row >= (int)m_rows.size( )) return;
		const int gun = m_rows[row].first, model = m_rows[row].second;
		if( model >= 0 )
		{
			if( !selected ) ListFill( x, y, w - U( 16 ), h, PackRGBA( 44, 50, 40, 255 ));
			PC_Text( Font(), x + U( 26 ), y, w - U( 43 ), h, model < GUN_COUNT ? L( "Usual gun" ) : Name( model ), selected ? s.textBright : s.textDim, QM_LEFT );
		}
		else PC_Text( Font(), x + U( 12 ), y, w - U( 13 ), h, s_guns[gun].name, gun == m_iGunRow ? s.textBright : s.text, QM_LEFT );
		return;
	}
	PC_Text( Font(), x + U( 12 ), y, w - U( 13 ), h, Item( row ).name, selected ? s.textBright : s.text, QM_LEFT );
}

// List() on a dark column, with a thin bar in place of its wide one
int CMenuPCGloves::DarkList( int id, float fx, float fw, int rows, float rowH, pcListState_t &st )
{
	const pcScheme_t saved = g_pcScheme;
	const unsigned int dark = PackRGBA( 30, 34, 28, 255 );
	const int x = X( fx ), y = Y( INV_TOP ), w = U( fw ), h = U( INV_H ), strip = U( 16 ) + 1;
	bool twice;

	g_pcScheme.bg = g_pcScheme.bgDark = g_pcScheme.borderLight = g_pcScheme.borderDark = dark;
	const int row = List( id, fx, INV_TOP, fw, INV_H, rows, rowH, -1, st, twice );
	g_pcScheme = saved;

	const int total = rows * U( rowH );
	UI_FillRect( x + w - strip, y, strip, h, dark );
	if( total > h )
	{
		const int barH = Q_max( h * h / total, U( 20 )), maxScroll = total - h + 2;
		UI_FillRect( x + w - U( 9 ), y + (int)(( h - barH ) * ( st.scroll / maxScroll )), U( 5 ), barH, saved.borderLight );
	}
	return row;
}

// the chosen one: large picture, name and number
void CMenuPCGloves::DrawLarge( int row )
{
	const pcScheme_t &s = g_pcScheme;
	const int x = X( INV_BOX_X ), y = Y( INV_TOP ), w = X( INV_BOX_X + INV_BOX_W ) - x, h = U( INV_H );
	item_t &g = Item( row );

	UI_FillRect( x, y, w, h, PackRGBA( 46, 48, 52, 255 ));

	if( m_iLargeTab != m_iTab || m_large.number != g.number )
	{
		FreeItem( m_large );
		m_iLargeTab = m_iTab;
		m_large.number = g.number;
		m_large.file[0] = 0;
		if( m_big[m_iTab][g.number] )
			IconName( m_iTab, g.number, m_large.file, sizeof( m_large.file ), true );
	}
	if( m_large.file[0] && !m_large.loaded )
	{
		m_large.loaded = true;
		m_large.pic = EngFuncs::PIC_Load( m_large.file );
	}
	if( !m_large.pic && !g.loaded )
	{
		g.loaded = true;
		if( g.file[0] ) g.pic = EngFuncs::PIC_Load( g.file );
	}

	const HIMAGE pic = m_large.pic ? m_large.pic : g.pic;
	if( pic )
	{
		// not stretched: hands fill the panel (a bit is cut off if the shape differs), knives stay whole
		const int iw = EngFuncs::PIC_Width( pic ), ih = EngFuncs::PIC_Height( pic );
		if( iw > 0 && ih > 0 )
		{
			const float kw = (float)w / iw, kh = (float)h / ih;
			const float k = m_large.pic && ( m_iTab != INV_KNIFE || fabs( kw / kh - 1.0f ) < 0.02f ) ? Q_max( kw, kh ) : Q_min( kw, kh );
			const int pw = Q_min( w, (int)( iw * k + 0.5f )), ph = Q_min( h, (int)( ih * k + 0.5f ));
			wrect_t rc;
			rc.left = Q_max( 0, (int)(( iw - pw / k ) / 2 ));
			rc.right = iw - rc.left;
			rc.top = Q_max( 0, (int)(( ih - ph / k ) / 2 ));
			rc.bottom = ih - rc.top;
			EngFuncs::PIC_Set( pic, 255, 255, 255 );
			EngFuncs::PIC_Draw( x + ( w - pw ) / 2, y + ( h - ph ) / 2, pw, ph, &rc );
		}
	}
	else
		PC_Text( Font(), x, y, w, h - U( INV_CAP_H ), "No picture", s.textDim, QM_CENTER );

	// the buttons are on the right of the strip
	const int capH = U( INV_CAP_H ), ty = y + h - capH, tw = U( 340 );
	UI_FillRect( x, ty, w, capH, PackRGBA( 20, 24, 18, 160 ));
	if( row > 0 )
	{
		char txt[32];
		snprintf( txt, sizeof( txt ), "%d / %d", row, m_iCount[m_iTab] );
		PC_Text( Font(), x + U( 14 ), ty + U( 29 ), tw, U( 18 ), txt, s.textDim, QM_LEFT );
	}
	PC_Text( m_fName.GetPx( s.titleFont, U( 18 )), x + U( 14 ), ty + ( row > 0 ? U( 3 ) : 0 ), tw, row > 0 ? U( 28 ) : capH, g.name, s.textBright, QM_LEFT );
}

void CMenuPCGloves::Page( void )
{
	const int kind = m_iTab;
	int sel = 0;
	for( int i = 0; i < m_iCount[kind]; i++ )
		if( m_list[kind][i].number == m_iPick[kind] ) sel = i + 1;

	m_iRow = sel; // DrawListRow marks it, not List()
	const int row = DarkList( INV_ID_LIST + kind, INV_LIST_X, INV_LIST_W, m_iCount[kind] + 1, INV_ROW_H, m_scroll[kind] );
	if( row >= 0 )
	{
		sel = row;
		m_iPick[kind] = Item( row ).number;
	}
	DrawLarge( sel );

	if( m_iCount[kind] > 0 )
		return;

	// how to add some, on top of the empty picture
	const float x = INV_BOX_X + 20, w = INV_BOX_W - 40;
	UI_FillRect( X( INV_BOX_X ), Y( INV_TOP ), U( INV_BOX_W ), U( INV_H - INV_CAP_H ), g_pcScheme.bgDark );
	LabelWrap( x, 100, w, 60, kind == INV_FEMALE ? "No gloves in the list. The pictures are models/texture/hands/#F_S_1.bmp, #F_S_2.bmp..."
		: "No gloves in the list. The pictures are models/texture/hands/#M_S_1.bmp, #M_S_2.bmp..." );
	LabelWrap( x, 160, w, 60, "Only gloves written in hands.txt in the same folder are shown, for example: 1 Red black" );
}

void CMenuPCGloves::DrawContents( void )
{
	const int kind = DarkList( INV_ID_KINDS, 1, INV_KIND_W, INV_TABS, INV_KIND_H, m_kindScroll );
	if( kind >= 0 ) m_iTab = kind;
	if( in.pressed && m_iActive > 0 ) m_iActive = 0; // a button that was left with the finger down

	if( !HasCvar( m_iTab == INV_GUN ? "cl_skin_ak47" : ( m_iTab == INV_KNIFE ? "cl_skin_knife" : s_invCvar[m_iTab] )))
		LabelWrap( INV_LIST_X + 20, 100, 640, 60, "This needs the new client library." );
	else if( m_iTab == INV_GUN || m_iTab == INV_KNIFE ) PageGuns();
	else Page();

	if( Skin_MainButton( this, 901, 712, 443, 114, 36, "OK" ))
	{
		for( int k = 0; k < INV_COUNT; k++ )
			if( HasCvar( s_invCvar[k] ) && m_iPick[k] != (int)EngFuncs::GetCvarFloat( s_invCvar[k] ))
				SetCvarValue( s_invCvar[k], (float)m_iPick[k] );
		for( int i = 0; i <= GUN_COUNT; i++ )
		{
			char cvar[32];
			const int on = i < GUN_COUNT ? m_gunModel[i] : KNIFE( Q_max( 0, Q_min( INV_MAX, m_iPick[INV_KNIFE] )));
			const std::string base = i < GUN_COUNT ? Base( on ) : std::string( "0" );
			const char *pick = strcmp( m_gunPick[on], "0" ) ? m_gunPick[on] : base.c_str();
			snprintf( cvar, sizeof( cvar ), "cl_skin_%s", Key( i )); // KNIFE( 0 ) comes after the guns
			if( HasCvar( cvar ) && strcmp( EngFuncs::GetCvarString( cvar ), pick ))
				EngFuncs::CvarSetString( cvar, pick );
		}
		EngFuncs::ClientCmd( false, "host_writeconfig\n" );
		ForgetSavedCvars();
		Leave();
	}
	else if( Button( 902, 834, 443, 114, 36, "Cancel" )) OnClose();
}

// ---------------------------------------------------------------------------
static void PCGloves_Precache( void ) { s_pPCGloves = new CMenuPCGloves(); Skin_WriteList(); }
static void PCGloves_Shutdown( void ) { delete s_pPCGloves; s_pPCGloves = NULL; }

ADD_MENU4( ui_inventory, PCGloves_Precache, UI_Gloves_Menu, PCGloves_Shutdown );

void UI_Gloves_Menu( void )
{
	if( s_pPCGloves )
		s_pPCGloves->Show();
}

ADD_COMMAND( ui_gloves, UI_Gloves_Menu ); // first name of the window
