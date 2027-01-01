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
#include <algorithm>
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

// layout, 1000 x 450
#define PG_TOP     36       // row with the pages and kinds
#define PG_END     447
#define SIDE_X     666      // panel on the right with the large picture of the gloves
#define SIDE_W     333
#define MID_X      337      // large picture of a gun or knife, between the guns and the skins
#define MID_W      405

#define SKIN_MAX   200
#define MSG_DELETE 1
#define PICS_FRAME 2        // so many pictures are read from the disk in one frame

#define ID_LEFT    40       // things that are moved with the finger
#define ID_GRID    41
#define ID_NEW1    43
#define ID_NEW2    44
#define ID_NEW3    45
#define ID_VIEW    46

enum { PG_EQUIP = 0, PG_STORE, PG_VIEW, PG_NEW };
enum { ACT_EQUIP = 0, ACT_VIEW, ACT_EDIT, ACT_NEW, ACT_DELETE, ACT_COUNT };
static const char *s_acts[ACT_COUNT] = { "Use it", "Show in 3D", "Edit the design", "+ New skin", "Delete" };

// a further kind: one more here, in s_clsNames, s_clsKind and s_invCvar, and its files in FindFiles / ReadList
enum { INV_MALE = 0, INV_FEMALE, INV_KNIFE, INV_COUNT, INV_GUN = INV_COUNT, INV_TABS };

static const char *s_invCvar[INV_COUNT] = { "cl_glove_male", "cl_glove_female", "cl_knife_skin" };

// the column on the left, the same on the pages with the equipment and the collection
enum { CLS_PISTOL = 0, CLS_SMG, CLS_SHOTGUN, CLS_RIFLE, CLS_KNIFE, CLS_MALE, CLS_FEMALE, CLS_COUNT, CLS_GUNS = CLS_KNIFE };
static const char *s_clsNames[CLS_COUNT] = { "Pistols", "Submachine guns", "Shotguns", "Rifles", "Knife skin", "Male hands", "Female hands" };
static const int s_clsKind[CLS_COUNT] = { INV_GUN, INV_GUN, INV_GUN, INV_GUN, INV_KNIFE, INV_MALE, INV_FEMALE };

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
// the guns of each line, by their place in s_guns
#define CLS_MAX 12
static const signed char s_clsGuns[CLS_GUNS][CLS_MAX] =
{
	{ 5, 4, 21, 3, 22, 23, -1, -1, -1, -1, -1, -1 },
	{ 14, 15, 16, 17, 18, -1, -1, -1, -1, -1, -1, -1 },
	{ 19, 20, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 },
	{ 0, 1, 9, 8, 6, 7, 2, 10, 11, 12, 13, -1 }
};
static int ClassOf( int gun )
{
	for( int c = 0; c < CLS_GUNS; c++ )
		for( int i = 0; i < CLS_MAX; i++ )
			if( s_clsGuns[c][i] == gun ) return c;
	return CLS_RIFLE;
}
#define KNIFE( number ) ( GUN_COUNT + ( number )) // the knives go on after the guns, 0 = the usual one
#define MODEL( n ) ( KNIFE( INV_MAX + 1 ) + ( n ))     // then the models from outside, n = line in m_model
#define ALL_COUNT MODEL( SKIN_MAX )

// some engines give NULL for a cvar that is not there
static bool HasCvar( const char *name )
{
	const char *s = EngFuncs::GetCvarString( name );
	return s && s[0];
}

class CMenuPCGloves : public CSkinWindow
{
public:
	CMenuPCGloves() : CSkinWindow( "CMenuPCGloves", "Inventory" ), m_stage( "#skin_look.tga" )
	{
		memset( m_iCount, 0, sizeof( m_iCount ));
		memset( m_usual, 0, sizeof( m_usual ));
		memset( m_iPick, 0, sizeof( m_iPick ));
		memset( m_iNow, 0, sizeof( m_iNow ));
		memset( m_skin, 0, sizeof( m_skin ));
		memset( m_gunPick, 0, sizeof( m_gunPick ));
		memset( m_model, 0, sizeof( m_model ));
		m_cls = CLS_RIFLE;
		m_page = m_back = PG_EQUIP;
		m_iSkins = m_iModels = m_iGunRow = 0;
		for( int i = 0; i < GUN_COUNT; i++ ) m_gunModel[i] = i;
		m_szMissing[0] = m_szLook[0] = m_szOuter[0] = m_szLarge[0] = m_szDelete[0] = 0;
		m_iOuter = m_iMake = m_iLoads = m_iActs = 0;
		m_iMakeWait = 0;
		m_bToRow = true;
		m_newGun = m_newModel = m_newFrom = 0;
		m_lookX = m_lookY = 0;
	}
	void InitWindow( void ) override { m_iNumFields = 1; }
	void Show() override;
	void Start( void );
	void DrawContents( void ) override;
	void OnClose( void ) override { if( m_iPopup ) m_iPopup = 0; else Leave(); } // the back key closes the small list first
	void OnMessage( int id, int button ) override;
	void Designed( const char *id, int page ); // back from the design window

private:
	struct item_t
	{
		int number;
		char file[64];         // the picture to show, empty = none
		char name[48];
	};
	struct skin_t
	{
		int gun;               // gun, KNIFE( number ) or MODEL( n ); of a model: its gun
		char file[SKIN_FILE];  // "@<name>" = made in the game; of a model: without .mdl
		char name[48];
		char icon[80];         // picture, empty = none
	};
	struct entry_t             // a card: a gun or knife with a skin, or gloves
	{
		int kind;              // INV_GUN, INV_KNIFE or the hands
		int gun;               // gun, KNIFE( number ) or MODEL( n ); hands: number
		const skin_t *skin;    // NULL = as the model is
		entry_t( int k = INV_GUN, int g = 0, const skin_t *s = NULL ) : kind( k ), gun( g ), skin( s ) {}
		bool operator==( const entry_t &o ) const { return kind == o.kind && gun == o.gun && skin == o.skin; }
	};
	typedef std::vector<entry_t> entries_t;

	// ---- files ----
	void FindFiles( void );
	void ReadList( bool knives );
	void AddItem( int kind, int number, const char *name );
	void FindIcons( bool big );
	void IconName( int kind, int number, char *out, int size, bool big = false ) const;
	const item_t *Hand( int kind, int number ) const;
	void ReadSkins( void );
	void ReadModels( void );
	void WriteList( void );
	void AddDesigns( void );
	int FindGun( const char *file ) const;
	int FindModel( int gun, const char *file ) const; // -1 = not in the list
	void ChosenGuns( void );
	void ChosenKnife( void );

	// ---- what there is ----
	bool IsModel( int gun ) const { return gun >= MODEL( 0 ) && gun < MODEL( m_iModels ); }
	int GunOf( int gun ) const { return gun < GUN_COUNT ? gun : ( IsModel( gun ) ? m_model[gun - MODEL( 0 )].gun : GUN_COUNT ); } // GUN_COUNT = knives
	const char *Key( int gun ) const { return GunOf( gun ) < GUN_COUNT ? s_guns[GunOf( gun )].key : SKIN_KNIFE; }
	const char *Name( int gun ) const;
	std::string Base( int gun ) const;          // the model without a skin
	const char *Look( const entry_t &e ) const; // name of the skin
	void Title( const entry_t &e, char *out, int size ) const;
	const skin_t *Skin( int gun, int n ) const; // n-th skin of a gun, from 1
	void Entries( int g, entries_t &out ) const; // everything for a gun with its models, or for KNIFE( n )
	entry_t Current( int g ) const;             // chosen for a gun, g = GUN_COUNT: the knife
	void Pick( const entry_t &e );
	std::string Value( int g ) const;           // for the cvar
	void Apply( int g );                        // a gun or GUN_COUNT = knives
	void ApplyHands( int kind );
	void Save( void ) { EngFuncs::ClientCmd( false, "host_writeconfig\n" ); ReadNow(); }
	void ReadNow( void );
	bool Used( const entry_t &e ) const;        // it is what the game uses now
	void Kind( int kind );                      // opens the line of the gun m_iGunRow, the knives or the hands
	int KindNow( void ) const { return s_clsKind[m_cls]; }
	void StoreList( int cls, entries_t &out ) const; // the collection of a line; the guns and knives one after the other

	// ---- pictures ----
	HIMAGE Get( const char *path, bool &later );
	void Large( const char *path );             // only one large picture is kept
	void GunPicture( const entry_t &e, bool card, int x, int y, int w, int h );
	void HandPicture( int kind, int number, bool big, int x, int y, int w, int h );
	void EntryCard( const entry_t &e, int x, int y, int w, int h, const char *name, const char *sub, bool on, bool used );
	void MakePictures( void );
	void Outer( const entry_t &e );

	// ---- pages ----
	void Top( void );
	void PageEquip( void );
	void Lines( bool counts );                  // the column on the left
	void PageModels( void );                    // guns or knives with their skins
	void PageHands( void );
	void Side( const entry_t &e, float h );
	void OkCancel( float x, float w, float okX, float okW, float y, float h );
	void PageStore( void );
	void OpenView( const entry_t &e );
	void PageView( void );
	void OpenNew( int gun );
	void PageNew( void );
	void Design( const entry_t &e );            // its own work: goes on with it, else a new one on this model
	void AskDelete( const entry_t &e );
	void Leave( void );

	skin_t m_skin[SKIN_MAX];
	int m_iSkins;
	skin_t m_model[SKIN_MAX];             // of skin.txt
	int m_iModels;
	int m_gunModel[GUN_COUNT];            // the model each gun has: the gun itself or MODEL( n )
	int m_iGunRow;                        // the gun whose skins are shown
	char m_gunPick[ALL_COUNT][SKIN_FILE]; // chosen here, goes to the cvars with OK
	std::string m_now[GUN_COUNT + 1];     // what the cvars say
	int m_iNow[INV_COUNT];
	char m_szMissing[SKIN_FILE + 8];      // first file of the list that is not there

	std::vector<std::string> m_noPics;    // models a picture cannot be made of
	std::string m_make;                   // the model whose picture is made next, empty = none
	int m_iMake, m_iMakeWait;             // its gun
	int m_iLoads;
	char m_szLarge[128];
	char m_szOuter[SKIN_FILE];            // the design whose p_ and w_ pictures were checked
	int m_iOuter;                         // > 0: they are made soon

	item_t m_list[INV_COUNT][INV_MAX];
	item_t m_usual[INV_COUNT];  // number 0
	int m_iPick[INV_COUNT];     // chosen here, goes to the cvars with OK
	int m_iCount[INV_COUNT];

	int m_page, m_back;
	int m_cls;                  // open line of the column on the left, CLS_
	bool m_bToRow;              // bring the chosen card into view
	skScroll_t m_scroll[CLS_COUNT], m_skins, m_store[CLS_COUNT], m_new[3];
	entry_t m_sel;              // of the store or the 3D page
	int m_acts[ACT_COUNT], m_iActs;
	char m_szDelete[SKIN_FILE];
	int m_newGun, m_newModel, m_newFrom;

	CSkinStage m_stage;         // the gun in 3D, read when it is asked for
	char m_szLook[80];
	int m_lookX, m_lookY;
	pcFont_t m_fName;

	// files that are there: bit n = the n-th kind of file name, see AddItem
	unsigned char m_have[INV_COUNT][INV_MAX + 1];
	unsigned char m_icon[INV_COUNT][INV_MAX + 1];
	unsigned char m_big[INV_COUNT][INV_MAX + 1];
};

void CMenuPCGloves::Show( void )
{
	ForgetSavedCvars();
	memset( m_iCount, 0, sizeof( m_iCount ));
	Skin_FindOld();
	FindFiles();
	ReadList( false );
	ReadList( true );
	ReadSkins();
	WriteList();

	for( int k = 0; k < INV_COUNT; k++ )
	{
		item_t &u = m_usual[k];
		memset( &u, 0, sizeof( u ));
		Q_strncpy( u.name, L( k == INV_KNIFE ? "Usual knife" : "Usual hands" ), sizeof( u.name ));
		if( m_icon[k][0] ) IconName( k, 0, u.file, sizeof( u.file ));
		m_iPick[k] = (int)EngFuncs::GetCvarFloat( s_invCvar[k] );
	}
	ChosenKnife();
	ReadNow();
	m_page = m_back = PG_EQUIP;
	m_iPopup = 0;
	m_bToRow = true;
	CPCWindow::Show();
}

void CMenuPCGloves::Leave( void )
{
	Leaving();
	m_stage.Close();
	m_szLook[0] = m_szLarge[0] = 0;
	m_make.clear();
	Skin_FreePics();
	Hide();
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
	m_iSkins = 0;
	m_make.clear();
	m_noPics.clear();
	m_bToRow = true;
	m_szOuter[0] = 0;
	m_iOuter = 0;
	ReadModels();
	AddDesigns();
	ChosenGuns();
}

// what bots can take, for the client library
void CMenuPCGloves::WriteList( void )
{
	std::string txt;
	char line[96];
	for( int i = 0; i < m_iModels; i++ )
	{
		snprintf( line, sizeof( line ), "%s %s\n", s_guns[m_model[i].gun].key, m_model[i].file );
		txt += line;
	}
	for( int i = 0; i < m_iCount[INV_KNIFE]; i++ )
	{
		snprintf( line, sizeof( line ), SKIN_KNIFE " v_knife_%d\n", m_list[INV_KNIFE][i].number );
		txt += line;
	}
	if( Skin_WriteList( txt.c_str( )) && HasCvar( "_cl_skin_rev" ))
		EngFuncs::CvarSetValue( "_cl_skin_rev", EngFuncs::GetCvarFloat( "_cl_skin_rev" ) + 1 );
}

// when the game starts: the lists may have been changed since the last time
void CMenuPCGloves::Start( void )
{
	FindFiles();
	ReadList( true );
	ReadModels();
	WriteList();
}

void CMenuPCGloves::ReadModels( void )
{
	static char mdl[SKIN_MAX][SKIN_FILE], pics[SKIN_MAX][SKIN_FILE + 4];
	int numMdl = 0, numPics = 0;

	m_szMissing[0] = 0;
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
	if( !file ) return;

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

const char *CMenuPCGloves::Name( int gun ) const
{
	if( gun < GUN_COUNT ) return s_guns[gun].name;
	if( IsModel( gun )) return m_model[gun - MODEL( 0 )].name;
	for( int i = 0; i < m_iCount[INV_KNIFE]; i++ )
		if( KNIFE( m_list[INV_KNIFE][i].number ) == gun ) return m_list[INV_KNIFE][i].name;
	return m_usual[INV_KNIFE].name;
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

// ---- what is chosen, and what the game uses -------------------------------
const char *CMenuPCGloves::Look( const entry_t &e ) const
{
	return e.skin ? e.skin->name : L( e.kind == INV_KNIFE ? "Usual look" : "Usual gun" );
}

void CMenuPCGloves::Title( const entry_t &e, char *out, int size ) const
{
	if( IsModel( e.gun ) && !e.skin ) snprintf( out, size, "%s: %s", s_guns[GunOf( e.gun )].name, Name( e.gun ));
	else snprintf( out, size, "%s: %s", Name( e.gun ), Look( e ));
}

void CMenuPCGloves::Entries( int g, entries_t &out ) const
{
	out.clear();
	const int kind = g < GUN_COUNT ? INV_GUN : INV_KNIFE;
	for( int i = -1; i < ( g < GUN_COUNT ? m_iModels : 0 ); i++ )
	{
		if( i >= 0 && m_model[i].gun != g ) continue;
		const int gun = i < 0 ? g : MODEL( i );
		out.push_back( entry_t( kind, gun ));
		for( int n = 0; n < m_iSkins; n++ )
			if( m_skin[n].gun == gun ) out.push_back( entry_t( kind, gun, &m_skin[n] ));
	}
}

CMenuPCGloves::entry_t CMenuPCGloves::Current( int g ) const
{
	int gun = g < GUN_COUNT ? m_gunModel[g] : KNIFE( 0 );
	if( g >= GUN_COUNT )
		for( int i = 0; i < m_iCount[INV_KNIFE]; i++ )
			if( m_list[INV_KNIFE][i].number == m_iPick[INV_KNIFE] ) gun = KNIFE( m_iPick[INV_KNIFE] );
	entry_t e( g < GUN_COUNT ? INV_GUN : INV_KNIFE, gun );
	for( int i = 0; i < m_iSkins; i++ )
		if( m_skin[i].gun == gun && !stricmp( m_skin[i].file, m_gunPick[gun] )) e.skin = &m_skin[i];
	return e;
}

void CMenuPCGloves::Pick( const entry_t &e )
{
	if( e.kind == INV_MALE || e.kind == INV_FEMALE )
	{
		m_iPick[e.kind] = e.gun;
		return;
	}
	if( e.kind == INV_KNIFE ) m_iPick[INV_KNIFE] = e.gun - KNIFE( 0 );
	else m_gunModel[GunOf( e.gun )] = e.gun;
	Q_strncpy( m_gunPick[e.gun], e.skin ? e.skin->file : "0", sizeof( m_gunPick[0] ));
}

std::string CMenuPCGloves::Value( int g ) const
{
	const int on = g < GUN_COUNT ? m_gunModel[g] : KNIFE( Q_max( 0, Q_min( INV_MAX, m_iPick[INV_KNIFE] )));
	if( strcmp( m_gunPick[on], "0" )) return m_gunPick[on];
	return g < GUN_COUNT ? Base( on ) : std::string( "0" ); // the number of a knife has its own cvar
}

void CMenuPCGloves::Apply( int g )
{
	char cvar[32];
	const std::string pick = Value( g );
	snprintf( cvar, sizeof( cvar ), "cl_skin_%s", g < GUN_COUNT ? s_guns[g].key : SKIN_KNIFE );
	if( HasCvar( cvar ) && strcmp( EngFuncs::GetCvarString( cvar ), pick.c_str( ))) EngFuncs::CvarSetString( cvar, pick.c_str( ));
	if( g == GUN_COUNT ) ApplyHands( INV_KNIFE );
}

void CMenuPCGloves::ApplyHands( int kind )
{
	if( HasCvar( s_invCvar[kind] ) && m_iPick[kind] != (int)EngFuncs::GetCvarFloat( s_invCvar[kind] ))
		EngFuncs::CvarSetValue( s_invCvar[kind], (float)m_iPick[kind] );
}

void CMenuPCGloves::ReadNow( void )
{
	for( int i = 0; i <= GUN_COUNT; i++ )
	{
		char cvar[32];
		snprintf( cvar, sizeof( cvar ), "cl_skin_%s", i < GUN_COUNT ? s_guns[i].key : SKIN_KNIFE );
		const char *s = EngFuncs::GetCvarString( cvar );
		m_now[i] = s ? s : "";
	}
	for( int k = 0; k < INV_COUNT; k++ ) m_iNow[k] = (int)EngFuncs::GetCvarFloat( s_invCvar[k] );
}

bool CMenuPCGloves::Used( const entry_t &e ) const
{
	if( e.kind == INV_MALE || e.kind == INV_FEMALE ) return m_iNow[e.kind] == e.gun;
	const std::string &now = m_now[GunOf( e.gun )];
	if( e.skin ) return !stricmp( now.c_str(), e.skin->file );
	if( e.kind == INV_KNIFE ) return now[0] != '@' && m_iNow[INV_KNIFE] == e.gun - KNIFE( 0 );
	return !stricmp( now.empty() ? "0" : now.c_str(), Base( e.gun ).c_str( ));
}

void CMenuPCGloves::Kind( int kind )
{
	m_cls = kind == INV_GUN ? ClassOf( m_iGunRow ) : ( kind == INV_KNIFE ? CLS_KNIFE : ( kind == INV_MALE ? CLS_MALE : CLS_FEMALE ));
	m_bToRow = true;
}

const CMenuPCGloves::item_t *CMenuPCGloves::Hand( int kind, int number ) const
{
	for( int i = 0; i < m_iCount[kind]; i++ )
		if( m_list[kind][i].number == number ) return &m_list[kind][i];
	return &m_usual[kind];
}

// ---- pictures -------------------------------------------------------------
// Only a few files are read in one frame: a page with many cards opens at once and fills up.
HIMAGE CMenuPCGloves::Get( const char *path, bool &later )
{
	later = false;
	if( !Skin_PicReady( path ))
	{
		if( m_iLoads >= PICS_FRAME ) { later = true; return 0; }
		m_iLoads++;
	}
	return Skin_Pic( path );
}

void CMenuPCGloves::Large( const char *path )
{
	if( !strcmp( path, m_szLarge )) return;
	if( m_szLarge[0] ) Skin_FreePic( m_szLarge );
	Q_strncpy( m_szLarge, path, sizeof( m_szLarge ));
}

static void DrawWhole( HIMAGE pic, int x, int y, int w, int h )
{
	const int iw = pic ? EngFuncs::PIC_Width( pic ) : 0, ih = pic ? EngFuncs::PIC_Height( pic ) : 0;
	if( iw <= 0 || ih <= 0 ) return;
	const float z = Q_min( (float)w / iw, (float)h / ih );
	const int pw = (int)( iw * z ), ph = (int)( ih * z );
	EngFuncs::PIC_Set( pic, 255, 255, 255, 255 );
	EngFuncs::PIC_DrawTrans( x + ( w - pw ) / 2, y + ( h - ph ) / 2, pw, ph );
}

// Pictures of models from outside and of the usual guns are made once from the .mdl, one at a
// time, see MakePictures.
void CMenuPCGloves::GunPicture( const entry_t &e, bool card, int x, int y, int w, int h )
{
	char path[128];
	bool later, usual = false;
	const std::string base = Base( e.gun );
	const char *icon = IsModel( e.gun ) ? m_model[e.gun - MODEL( 0 )].icon : "";
	if( e.skin ) Skin_PicName( Key( e.gun ), "0", e.skin->file + 1, card, path, sizeof( path ));
	else if( icon[0] ) Q_strncpy( path, icon, sizeof( path ));
	else
	{
		const std::string id = base != "0" ? base : std::string( "0" ) + Key( e.gun );
		usual = true;
		if( std::find( m_noPics.begin(), m_noPics.end(), id ) != m_noPics.end( ))
		{
			const int knife = e.kind == INV_KNIFE ? e.gun - KNIFE( 0 ) : -1;
			if( knife < 0 || !( m_big[INV_KNIFE][knife] || m_icon[INV_KNIFE][knife] ))
			{
				PC_Text( Font(), x, y, w, h, card ? "?" : "This model cannot be shown", g_pcScheme.textDim, QM_CENTER );
				return;
			}
			IconName( INV_KNIFE, knife, path, sizeof( path ), m_big[INV_KNIFE][knife] && ( !card || !m_icon[INV_KNIFE][knife] )); // a ready made one
			usual = false;
		}
		else Skin_PicName( Key( e.gun ), base.c_str(), NULL, card, path, sizeof( path ));
	}
	if( !card ) Large( path );
	const HIMAGE pic = card ? Get( path, later ) : ( later = false, Skin_Pic( path ));
	if( pic ) DrawWhole( pic, x, y, w, h );
	else if( !later && usual )
	{
		PC_Text( Font(), x, y, w, h, card ? "..." : "Making the picture...", g_pcScheme.textDim, QM_CENTER );
		if( !m_make.empty( )) return;
		m_make = base;
		m_iMake = e.gun;
		m_iMakeWait = 2;
	}
}

// that takes a moment, so not while the finger moves something
void CMenuPCGloves::MakePictures( void )
{
	if( m_make.empty() || in.down || m_iPopup || --m_iMakeWait > 0 ) return;
	if( !Skin_ModelPics( Key( m_iMake ), m_make.c_str(), true ))
		m_noPics.push_back( m_make != "0" ? m_make : std::string( "0" ) + Key( m_iMake ));
	m_make.clear();
}

// a design without pictures for the p_ and w_ models, from before there were any
void CMenuPCGloves::Outer( const entry_t &e )
{
	if( !e.skin ) return;
	if( strcmp( m_szOuter, e.skin->file ))
	{
		Q_strncpy( m_szOuter, e.skin->file, sizeof( m_szOuter ));
		m_iOuter = Skin_NeedsOuter( e.skin->file + 1 ) ? 3 : 0;
	}
	if( m_iOuter > 0 && --m_iOuter == 0 ) Skin_MakeOuter( e.skin->file + 1 );
}

// hands fill the place, a bit is cut off if the shape differs
void CMenuPCGloves::HandPicture( int kind, int number, bool big, int x, int y, int w, int h )
{
	char path[128] = "";
	bool later;
	if( big && m_big[kind][number] ) IconName( kind, number, path, sizeof( path ), true );
	else Q_strncpy( path, Hand( kind, number )->file, sizeof( path ));
	Box( x, y, w, h, PackRGBA( 46, 48, 52, 255 ));
	if( big && m_big[kind][number] ) Large( path );
	const HIMAGE pic = path[0] ? Get( path, later ) : 0;
	const int iw = pic ? EngFuncs::PIC_Width( pic ) : 0, ih = pic ? EngFuncs::PIC_Height( pic ) : 0;
	if( iw <= 0 || ih <= 0 )
	{
		if( !path[0] ) PC_Text( Font(), x, y, w, h, "No picture", g_pcScheme.textDim, QM_CENTER );
		return;
	}
	const float z = Q_max( (float)w / iw, (float)h / ih );
	wrect_t rc;
	rc.left = Q_max( 0, (int)(( iw - w / z ) / 2 ));
	rc.right = iw - rc.left;
	rc.top = Q_max( 0, (int)(( ih - h / z ) / 3 )); // the fingers matter more than the arms
	rc.bottom = Q_min( ih, rc.top + (int)( h / z ));
	EngFuncs::PIC_Set( pic, 255, 255, 255 );
	EngFuncs::PIC_Draw( x, y, w, h, &rc );
}

void CMenuPCGloves::EntryCard( const entry_t &e, int x, int y, int w, int h, const char *name, const char *sub, bool on, bool used )
{
	int p[4];
	if( !Seen( x, y, w, h )) return;
	Card( x, y, w, h, name, sub, on, p );
	if( e.kind == INV_MALE || e.kind == INV_FEMALE ) HandPicture( e.kind, e.gun, false, x, y, w, p[3] + U( 6 ));
	else GunPicture( e, true, p[0], p[1], p[2], p[3] );
	CardEnd( x, y, w, h, on, used );
}

// ---- pages ----------------------------------------------------------------
static CMenuPCGloves *s_pPCGloves = NULL;
static void GunDesigned( const char *id, int page ) { if( s_pPCGloves ) s_pPCGloves->Designed( id, page ); }

void CMenuPCGloves::Design( const entry_t &e )
{
	if( e.kind != INV_GUN && e.kind != INV_KNIFE ) return;
	if( !e.skin ) { OpenNew( e.gun ); return; }
	skinStart_t s;
	s.key = Key( e.gun );
	s.gunName = Name( e.gun );
	s.id = e.skin->file + 1;
	Skin_Design( s, GunDesigned );
}

void CMenuPCGloves::Designed( const char *id, int page )
{
	static char keep[ALL_COUNT][SKIN_FILE];
	int models[GUN_COUNT];
	memcpy( keep, m_gunPick, sizeof( keep ));
	memcpy( models, m_gunModel, sizeof( models ));
	const int count = m_iModels;
	const std::string sel = m_sel.skin ? m_sel.skin->file : "";
	ReadSkins();
	if( m_iModels == count ) // else skin.txt has been changed: what is saved counts
	{
		memcpy( m_gunPick, keep, sizeof( keep ));
		memcpy( m_gunModel, models, sizeof( models ));
	}
	m_szLook[0] = m_szLarge[0] = 0;
	m_sel.skin = NULL;
	for( int i = 0; i < m_iSkins; i++ )
	{
		skin_t &k = m_skin[i];
		if( !sel.empty() && sel == k.file ) m_sel.skin = &k;
		if( !id || stricmp( k.file + 1, id )) continue;
		if( m_page != PG_EQUIP && m_page != PG_NEW ) continue; // changed from the collection: nothing else is put on
		const bool knife = GunOf( k.gun ) == GUN_COUNT;
		Pick( entry_t( knife ? INV_KNIFE : INV_GUN, k.gun, &k ));
		if( !knife ) m_iGunRow = GunOf( k.gun );
		Kind( knife ? INV_KNIFE : INV_GUN );
	}
	if( page == SKIN_PAGE_EQUIP || ( page == SKIN_PAGE_BACK && id && m_page == PG_NEW )) m_page = PG_EQUIP;
	else if( page == SKIN_PAGE_STORE ) m_page = PG_STORE;
	if( !sel.empty() && !m_sel.skin && m_page == PG_VIEW ) m_page = m_back; // it was deleted
}

void CMenuPCGloves::AskDelete( const entry_t &e )
{
	if( !e.skin ) return;
	Q_strncpy( m_szDelete, e.skin->file, sizeof( m_szDelete ));
	Message( MSG_DELETE, "Delete", "Delete this skin? It cannot be brought back.", "Delete", "Cancel" );
}

void CMenuPCGloves::OnMessage( int id, int button )
{
	if( id != MSG_DELETE || button != 0 || m_szDelete[0] != '@' ) return;
	for( int i = 0; i < m_iSkins; i++ )
	{
		if( strcmp( m_skin[i].file, m_szDelete )) continue;
		const int gun = m_skin[i].gun, g = GunOf( gun );
		char cvar[32];
		snprintf( cvar, sizeof( cvar ), "cl_skin_%s", Key( gun ));
		if( !strcmp( m_gunPick[gun], m_szDelete )) Q_strncpy( m_gunPick[gun], "0", sizeof( m_gunPick[0] ));
		if( HasCvar( cvar ) && !strcmp( EngFuncs::GetCvarString( cvar ), m_szDelete ))
			EngFuncs::CvarSetString( cvar, g < GUN_COUNT ? Base( gun ).c_str() : "0" ); // its files are gone, also when Cancel is pressed after this
		Skin_Delete( m_szDelete + 1 );
		break;
	}
	m_szDelete[0] = 0;
	Designed( NULL, SKIN_PAGE_BACK );
	ReadNow();
}

// the three pages; the last one is the design window
void CMenuPCGloves::Top( void )
{
	if( Flat( 8, PG_TOP, 95, 29, "Equipment", m_page == PG_EQUIP )) { m_page = PG_EQUIP; m_bToRow = true; }
	if( Flat( 108, PG_TOP, 95, 29, "Collection", m_page == PG_STORE )) m_page = PG_STORE;
	if( !Flat( 208, PG_TOP, 95, 29, "Design", false )) return;
	const entry_t e = Current( m_cls == CLS_KNIFE ? GUN_COUNT : m_iGunRow );
	Design( e );
}

void CMenuPCGloves::Lines( bool counts )
{
	for( int c = 0; c < CLS_COUNT; c++ )
	{
		const float y = 73 + c * 53 + ( c >= CLS_GUNS ? 6 : 0 );
		const int x0 = X( 8 ), y0 = Y( y ), w = U( 112 ), h = U( 50 );
		const bool on = c == m_cls;
		// the name on the left, so that there is room for the number
		if( Flat( 8, y, 112, 50, "", on ) && !on )
		{
			m_cls = c;
			m_bToRow = true;
			m_skins.pos = 0;
			if( c < CLS_GUNS && ClassOf( m_iGunRow ) != c ) m_iGunRow = s_clsGuns[c][0];
		}
		const unsigned int color = on ? g_pcScheme.textBright : g_pcScheme.text;
		PC_Text( Font(), x0 + U( 8 ), y0, w - U( 10 ), h, s_clsNames[c], color, QM_LEFT );
		if( !counts ) continue;
		entries_t list;
		StoreList( c, list );
		char n[16];
		snprintf( n, sizeof( n ), "%d", (int)list.size( ));
		PC_Text( Font(), x0, y0, w - U( 7 ), h, n, on ? color : g_pcScheme.textDim, QM_RIGHT );
	}
	UI_FillRect( X( 8 ), Y( 285 ), U( 112 ), 1, g_pcScheme.bg );
}

void CMenuPCGloves::OkCancel( float x, float w, float okX, float okW, float y, float h )
{
	if( Button( 902, x, y, w, h, "Cancel" )) { OnClose(); return; }
	if( !Skin_MainButton( this, 901, okX, y, okW, h, "OK" )) return;
	for( int k = 0; k < INV_COUNT; k++ ) ApplyHands( k );
	for( int i = 0; i <= GUN_COUNT; i++ ) Apply( i );
	Save();
	Leave();
}

// large picture with the name under it, h high: gloves on the right, guns and knives in the middle
void CMenuPCGloves::Side( const entry_t &e, float h )
{
	const bool hands = e.kind == INV_MALE || e.kind == INV_FEMALE;
	const float left = hands ? SIDE_X : MID_X, wide = hands ? SIDE_W : MID_W;
	const int x = X( left ), y = Y( 31 ), w = X( left + wide ) - x, ph = U( h ), ch = U( 30 );
	char txt[128];
	UI_FillRect( x, y, w, Y( 449 ) - y, SKC_SIDE );
	if( hands )
	{
		HandPicture( e.kind, e.gun, true, x, y, w, ph );
		Q_strncpy( txt, Hand( e.kind, e.gun )->name, sizeof( txt ));
	}
	else
	{
		Skin_Background( x, y, w, ph );
		GunPicture( e, false, x + U( 12 ), y + U( 34 ), w - U( 24 ), ph - U( 48 ));
		Title( e, txt, sizeof( txt ));
	}
	UI_FillRect( x, y + ph, w, ch, PackRGBA( 36, 39, 44, 255 ));
	PC_Text( m_fName.GetPx( g_pcScheme.titleFont, U( 14 )), x + U( 10 ), y + ph, w - U( 16 ), ch, txt, g_pcScheme.textBright, QM_LEFT );
	if( !hands && Button( 905, left + wide - 95, 37, 89, 28, "Show in 3D" )) OpenView( e );
}

// the line on the left, its guns (or the knives), the large picture, the skins on the right
void CMenuPCGloves::PageModels( void )
{
	const bool knives = m_cls == CLS_KNIFE;
	int tx, ty;

	// ---- the guns of this line, each with the skin it has here ----
	entries_t guns, list;
	if( knives )
		for( int i = 0; i <= m_iCount[INV_KNIFE]; i++ )
		{
			entry_t e( INV_KNIFE, KNIFE( i ? m_list[INV_KNIFE][i - 1].number : 0 ));
			for( int n = 0; n < m_iSkins; n++ )
				if( m_skin[n].gun == e.gun && !stricmp( m_skin[n].file, m_gunPick[e.gun] )) e.skin = &m_skin[n];
			guns.push_back( e );
		}
	else
		for( int i = 0; i < CLS_MAX && s_clsGuns[m_cls][i] >= 0; i++ ) guns.push_back( Current( s_clsGuns[m_cls][i] ));
	{
		const int x = X( 128 ), y = Y( 73 ), w = U( 200 ), h = Y( PG_END ) - y, sx = U( 102 ), sy = U( 62 ), cw = U( 98 ), ch = U( 58 );
		const int count = (int)guns.size(), total = ( count + 1 ) / 2 * sy;
		skScroll_t &sc = m_scroll[m_cls];
		const int open = knives ? Current( GUN_COUNT ).gun : m_iGunRow; // place in the lists: a model counts as its gun
		if( m_bToRow )
			for( int i = 0; i < count; i++ )
				if(( knives ? guns[i].gun : GunOf( guns[i].gun )) == open )
				{
					const float top = i / 2 * 62.0f, seen = h / k;
					if( top < sc.pos || top + 58 > sc.pos + seen ) sc.pos = top - ( seen - 58 ) / 2;
				}
		if( Scroll( ID_GRID, x, y, w, h, total, sc, false, tx, ty ))
		{
			const int n = ty / sy * 2 + tx / sx;
			if( tx / sx < 2 && tx % sx < cw && ty % sy < ch && n < count )
			{
				if( knives ) m_iPick[INV_KNIFE] = guns[n].gun - KNIFE( 0 );
				else m_iGunRow = GunOf( guns[n].gun );
				m_skins.pos = 0;
				m_bToRow = true; // the skins begin with the one that is chosen
				EngFuncs::PlayLocalSound( uiStatic.sounds[SND_MOVE] );
			}
		}
		const int now = knives ? Current( GUN_COUNT ).gun : m_iGunRow;
		Clip( x, y, w, h );
		for( int i = 0; i < count; i++ )
		{
			const entry_t &e = guns[i];
			const int g = knives ? e.gun : GunOf( e.gun );
			const std::string &cv = m_now[GunOf( e.gun )];
			const bool used = !knives ? !cv.empty() && cv != "0" : ( cv[0] == '@' ? Used( e ) : m_iNow[INV_KNIFE] == g - KNIFE( 0 ));
			EntryCard( e, x + i % 2 * sx, y + i / 2 * sy - (int)( sc.pos * k ), cw, ch, Name( g ), NULL, g == now, used );
		}
		Unclip();
		Bar( X( 330 ), y, U( 4 ), h, h, total, sc, false );
	}

	// ---- the large picture ----
	const int g = knives ? GUN_COUNT : m_iGunRow;
	entry_t cur = Current( g );
	Side( cur, 322 );
	if( m_page != PG_EQUIP ) return; // 3D was opened

	// ---- its skins ----
	char txt[96];
	Entries( knives ? cur.gun : g, list );
	snprintf( txt, sizeof( txt ), "%s: %s", L( "Skins" ), Name( knives ? cur.gun : g ));
	Label( 751, 40, txt, false, 240 );
	{
		const int x = X( 751 ), y = Y( 73 ), w = U( 232 ), h = Y( 390 ) - y, sx = U( 118 ), sy = U( 80 ), cw = U( 114 ), ch = U( 76 );
		const int count = (int)list.size(), total = ( count + 1 ) / 2 * sy;
		if( m_bToRow )
			for( int i = 0; i < count; i++ )
				if( list[i] == cur ) m_skins.pos = ( i / 2 * sy - ( h - sy ) / 2 ) / k;
		if( Scroll( ID_LEFT, x, y, w, h, total, m_skins, false, tx, ty ))
		{
			const int n = ty / sy * 2 + tx / sx;
			if( tx / sx < 2 && tx % sx < cw && ty % sy < ch && n < count )
			{
				Pick( list[n] );
				cur = list[n];
				EngFuncs::PlayLocalSound( uiStatic.sounds[SND_MOVE] );
			}
		}
		Clip( x, y, w, h );
		for( int i = 0; i < count; i++ )
		{
			const entry_t &e = list[i];
			EntryCard( e, x + i % 2 * sx, y + i / 2 * sy - (int)( m_skins.pos * k ), cw, ch,
				!e.skin && IsModel( e.gun ) ? Name( e.gun ) : Look( e ), NULL, e == cur, Used( e ));
		}
		Unclip();
		Bar( X( 988 ), y, U( 5 ), h, h, total, m_skins, false );
	}
	m_bToRow = false;
	if( knives && guns.size() == 1 )
		LabelWrap( 130, 140, 196, 120, "Only knives written in knife.txt in the same folder are shown, for example: 1 Bayonet" );

	if( Button( 912, 751, 397, 114, 42, "+ Skin" )) { OpenNew( cur.gun ); return; }
	if( Button( 911, 869, 397, 124, 42, "Edit", false, cur.skin != NULL )) { Design( cur ); return; }
	OkCancel( 343, 125, 473, 263, 397, 42 );
	Outer( cur );
}

void CMenuPCGloves::PageHands( void )
{
	const int kind = KindNow();
	int tx, ty;
	const int x = X( 128 ), y = Y( 73 ), w = U( 522 ), h = Y( PG_END ) - y, sx = U( 131 ), sy = U( 125 ), cw = U( 127 ), ch = U( 121 );
	const int count = m_iCount[kind] + 1, total = ( count + 3 ) / 4 * sy;
	if( m_bToRow )
		for( int i = 1; i < count; i++ )
			if( m_list[kind][i - 1].number == m_iPick[kind] ) m_scroll[m_cls].pos = ( i / 4 * sy - ( h - sy ) / 2 ) / k;
	m_bToRow = false;
	if( Scroll( ID_GRID, x, y, w, h, total, m_scroll[m_cls], false, tx, ty ))
	{
		const int n = ty / sy * 4 + tx / sx;
		if( tx / sx < 4 && tx % sx < cw && ty % sy < ch && n < count )
		{
			m_iPick[kind] = n ? m_list[kind][n - 1].number : 0;
			EngFuncs::PlayLocalSound( uiStatic.sounds[SND_MOVE] );
		}
	}
	const int pick = Hand( kind, m_iPick[kind] )->number;
	Clip( x, y, w, h );
	for( int i = 0; i < count; i++ )
	{
		const item_t &g = i ? m_list[kind][i - 1] : m_usual[kind];
		const entry_t e( kind, g.number );
		EntryCard( e, x + i % 4 * sx, y + i / 4 * sy - (int)( m_scroll[m_cls].pos * k ), cw, ch, g.name, NULL, g.number == pick, Used( e ));
	}
	Unclip();
	Bar( X( 657 ), y, U( 4 ), h, h, total, m_scroll[m_cls], false );
	if( count == 1 )
	{
		LabelWrap( 270, 90, 380, 60, kind == INV_FEMALE ? "No gloves in the list. The pictures are models/texture/hands/#F_S_1.bmp, #F_S_2.bmp..."
			: "No gloves in the list. The pictures are models/texture/hands/#M_S_1.bmp, #M_S_2.bmp..." );
		LabelWrap( 270, 160, 380, 60, "Only gloves written in hands.txt in the same folder are shown, for example: 1 Red black" );
	}
	Side( entry_t( kind, pick ), 338 );
	OkCancel( 674, 125, 805, 188, 403, 38 );
}

void CMenuPCGloves::PageEquip( void )
{
	Top();
	if( m_page != PG_EQUIP ) return;
	Lines( false );
	const int kind = KindNow();
	if( !HasCvar( kind == INV_GUN ? "cl_skin_ak47" : ( kind == INV_KNIFE ? "cl_skin_knife" : s_invCvar[kind] )))
		LabelWrap( 140, 100, 500, 60, "This needs the new client library." );
	else if( kind == INV_GUN || kind == INV_KNIFE ) PageModels();
	else PageHands();
}

// ---- everything that was made here or put into the folders ----
void CMenuPCGloves::StoreList( int cls, entries_t &out ) const
{
	const int kind = s_clsKind[cls];
	out.clear();
	if( kind == INV_MALE || kind == INV_FEMALE )
	{
		for( int i = 0; i <= m_iCount[kind]; i++ ) out.push_back( entry_t( kind, i ? m_list[kind][i - 1].number : 0 ));
		std::stable_sort( out.begin(), out.end(), [this]( const entry_t &a, const entry_t &b ) { return Used( a ) && !Used( b ); } );
		return;
	}
	entries_t one;
	const int count = kind == INV_KNIFE ? m_iCount[INV_KNIFE] + 1 : CLS_MAX;
	for( int i = 0; i < count; i++ )
	{
		const int g = kind == INV_KNIFE ? KNIFE( i ? m_list[INV_KNIFE][i - 1].number : 0 ) : s_clsGuns[cls][i];
		if( g < 0 ) break;
		Entries( g, one );
		one.erase( one.begin( )); // as the game has it
		std::stable_sort( one.begin(), one.end(), [this]( const entry_t &a, const entry_t &b ) { return Used( a ) && !Used( b ); } );
		out.insert( out.end(), one.begin(), one.end( ));
	}
	// the knives as they are, last
	for( int i = 0; kind == INV_KNIFE && i < m_iCount[INV_KNIFE]; i++ ) out.push_back( entry_t( INV_KNIFE, KNIFE( m_list[INV_KNIFE][i].number )));
}

void CMenuPCGloves::PageStore( void )
{
	Top();
	if( m_page != PG_STORE ) return;
	Lines( true );
	const int kind = KindNow();
	const bool hands = kind == INV_MALE || kind == INV_FEMALE;
	if( Skin_MainButton( this, 910, 852, PG_TOP, 141, 29, "+ New skin" ))
	{
		OpenNew( Current( kind == INV_KNIFE ? GUN_COUNT : m_iGunRow ).gun );
		return;
	}
	entries_t list;
	StoreList( m_cls, list );
	char txt[160];
	const int count = (int)list.size();
	snprintf( txt, sizeof( txt ), "%s: %d", L( s_clsNames[m_cls] ), count );
	Label( 322, PG_TOP + 5, txt, false, 400 );

	// ---- where everything is: a line with the name before each gun or knife ----
	struct head_t { int y, first, count; };
	std::vector<head_t> heads;
	std::vector<int> cx( count ), cy( count );
	const int x = X( 128 ), y = Y( 73 ), w = U( 850 ), h = Y( PG_END ) - y, sx = U( 170 ), cw = U( 166 ), ch = U( hands ? 121 : 96 ), sy = ch + U( 4 ), hh = U( 23 );
	const int PLAIN = -1;
	int total = 0, group = -2, n = 0;
	for( int i = 0; i < count; i++ )
	{
		const int g = hands ? 0 : ( kind == INV_GUN ? GunOf( list[i].gun ) : ( list[i].skin ? list[i].gun : PLAIN ));
		if( g != group )
		{
			if( i ) total += sy + U( 4 );
			if( !hands )
			{
				head_t d = { total, i, 0 };
				heads.push_back( d );
				total += hh;
			}
			group = g;
			n = 0;
		}
		else if( n % 5 == 0 ) total += sy;
		cx[i] = n++ % 5 * sx;
		cy[i] = total;
		if( !hands ) heads.back().count++;
	}
	if( count ) total += sy;

	int tx, ty;
	skScroll_t &st = m_store[m_cls];
	if( Scroll( ID_GRID, x, y, w, h, total, st, false, tx, ty ))
		for( int i = 0; i < count; i++ )
		{
			if( tx < cx[i] || tx >= cx[i] + cw || ty < cy[i] || ty >= cy[i] + ch ) continue;
			const entry_t &e = m_sel = list[i];
			const char *names[ACT_COUNT];
			m_iActs = 0;
			m_acts[m_iActs++] = ACT_EQUIP;
			if( e.kind == INV_GUN || e.kind == INV_KNIFE )
			{
				m_acts[m_iActs++] = ACT_VIEW;
				m_acts[m_iActs++] = e.skin ? ACT_EDIT : ACT_NEW;
				if( e.skin ) m_acts[m_iActs++] = ACT_DELETE;
			}
			for( int a = 0; a < m_iActs; a++ ) names[a] = s_acts[m_acts[a]];
			OpenPopup( 1, in.rx, in.ry, names, m_iActs );
			EngFuncs::PlayLocalSound( uiStatic.sounds[SND_MOVE] );
			break;
		}
	const int up = (int)( st.pos * k );
	Clip( x, y, w, h );
	for( size_t i = 0; i < heads.size(); i++ )
	{
		const head_t &d = heads[i];
		const entry_t &e = list[d.first];
		if( !Seen( x, y + d.y - up, w, hh )) continue;
		snprintf( txt, sizeof( txt ), "%s (%d)", kind == INV_GUN ? s_guns[GunOf( e.gun )].name : ( e.skin ? Name( e.gun ) : L( "Knives without a skin" )), d.count );
		PC_Text( Font(), x, y + d.y - up, w, hh - U( 3 ), txt, g_pcScheme.textBright, QM_LEFT );
		const int tw = PC_TextW( Font(), txt ) + U( 10 );
		Box( x + tw, y + d.y - up + hh / 2, w - U( 4 ) - tw, 1, g_pcScheme.bg );
	}
	for( int i = 0; i < count; i++ )
	{
		const entry_t &e = list[i];
		// the gun is over the cards: only a model from outside is named again
		const char *name = hands ? Hand( e.kind, e.gun )->name : ( e.skin ? e.skin->name : Name( e.gun ));
		const char *sub = e.skin && IsModel( e.gun ) ? Name( e.gun ) : NULL;
		EntryCard( e, x + cx[i], y + cy[i] - up, cw, ch, name, sub, m_iPopup && e == m_sel, Used( e ));
	}
	Unclip();
	Bar( X( 987 ), y, U( 5 ), h, h, total, st, false );
	if( !count ) PC_Text( Font(), x, y, w, h, "No skins yet. Press \"+ New skin\" to make the first one.", g_pcScheme.textDim, QM_CENTER );
	if( m_szMissing[0] && m_cls < CLS_GUNS )
	{
		snprintf( txt, sizeof( txt ), "%s %s", L( "In the list but not found:" ), m_szMissing );
		UI_FillRect( x, Y( 427 ), w, U( 20 ), SKC_NAME );
		PC_Text( Font(), x + U( 6 ), Y( 427 ), w, U( 20 ), txt, g_pcScheme.text, QM_LEFT );
	}
}

void CMenuPCGloves::OpenView( const entry_t &e )
{
	if( m_page != PG_VIEW ) m_back = m_page;
	m_page = PG_VIEW;
	m_sel = e;
	m_iActive = 0;
}

void CMenuPCGloves::PageView( void )
{
	const pcScheme_t &s = g_pcScheme;
	const int x = X( 1 ), y = Y( 30 ), w = X( 999 ) - x, h = Y( 449 ) - y;
	const entry_t e = m_sel;
	char want[80], txt[128];
	const std::string base = Base( e.gun );
	Skin_Background( x, y, w, h );
	snprintf( want, sizeof( want ), "%s/%s", Key( e.gun ), e.skin ? e.skin->file : base.c_str( ));
	if( strcmp( want, m_szLook ))
	{
		// the first time only the message is drawn
		if( m_szLook[0] != '?' ) Q_strncpy( m_szLook, "?", sizeof( m_szLook ));
		else
		{
			Q_strncpy( m_szLook, want, sizeof( m_szLook ));
			m_stage.view.Reset();
			m_stage.view.yaw = 25;
			m_stage.view.pitch = 10;
			Skin_LoadGun( m_stage.gun, Key( e.gun ), base.c_str(), e.skin ? e.skin->file + 1 : NULL );
			m_stage.Dirty();
		}
	}
	const bool ready = m_szLook[0] != '?', hand = m_stage.view.hand;
	const int sw = hand ? w : X( 895 ) - x; // next to the buttons
	if( !ready ) PC_Text( Font(), x, y, w, h, "Reading the gun...", s.textBright, QM_CENTER );
	else if( !m_stage.gun.Loaded( )) PC_Text( Font(), x, y, w, h, m_stage.gun.szError, s.textDim, QM_CENTER );
	else
	{
		EngFuncs::PIC_EnableScissor( x, y, w, h );
		m_stage.Draw( x, y, sw, h );
		EngFuncs::PIC_DisableScissor();
	}

	Title( e, txt, sizeof( txt ));
	PC_Text( m_fName.GetPx( s.titleFont, U( 14 )), X( 114 ), Y( 37 ), U( 600 ), U( 32 ), txt, s.textBright, QM_LEFT );
	bool back = Button( 920, 8, 37, 96, 32, "Back" );
	if( ready && m_stage.gun.Loaded( ))
	{
		if( Button( 921, 900, 92, 92, 52, "+", false, !hand )) m_stage.Zoom( 1.4f );
		if( Button( 922, 900, 150, 92, 52, "-", false, !hand )) m_stage.Zoom( 1 / 1.4f );
		if( Button( 923, 900, 208, 92, 52, "Reset", false, !hand ))
		{
			m_stage.view.Reset();
			m_stage.Dirty();
		}
		if( Button( 924, 900, 266, 92, 52, hand ? "From the side" : "In the hand" ))
		{
			m_stage.view.Reset();
			m_stage.view.hand = !hand;
			m_stage.Dirty();
		}
		if( !hand ) PC_Text( Font(), x, Y( 384 ), w, U( 18 ), "Drag to turn the gun", s.textDim, QM_CENTER );
	}
	if( Button( 925, 8, 405, 112, 36, e.skin ? "Edit the design" : "+ New skin" )) { Design( e ); return; }
	if( Button( 926, 126, 405, 76, 36, "Delete", false, e.skin != NULL )) AskDelete( e );

	// the skins of this gun one after the other
	entries_t list;
	Entries( e.kind == INV_KNIFE ? e.gun : GunOf( e.gun ), list );
	const int count = (int)list.size(), at = (int)( std::find( list.begin(), list.end(), e ) - list.begin( ));
	if( Button( 927, 430, 405, 68, 36, "<", false, count > 1 )) m_sel = list[( at + count - 1 ) % count];
	if( Button( 928, 503, 405, 68, 36, ">", false, count > 1 )) m_sel = list[( at + 1 ) % count];
	if( Skin_MainButton( this, 929, 836, 405, 157, 36, "Use this skin", !Used( e )))
	{
		Pick( e );
		Apply( e.kind == INV_KNIFE ? GUN_COUNT : GunOf( e.gun ));
		if( e.kind == INV_GUN ) m_iGunRow = GunOf( e.gun );
		Kind( e.kind );
		Save();
		back = true;
	}
	Outer( e );

	if( !Modal() && m_iActive == 0 && PressedIn( x, y, w, h ))
	{
		m_iActive = ID_VIEW;
		m_lookX = in.px;
		m_lookY = in.py;
	}
	if( m_iActive == ID_VIEW )
	{
		if( ready && m_stage.gun.Loaded( )) m_stage.Turn( uiStatic.cursorX - m_lookX, uiStatic.cursorY - m_lookY );
		m_lookX = uiStatic.cursorX;
		m_lookY = uiStatic.cursorY;
		if( !in.down ) { m_iActive = 0; in.released = false; }
	}
	if( back ) m_page = m_back;
}

// ---- new skin -------------------------------------------------------------
void CMenuPCGloves::OpenNew( int gun )
{
	if( m_page != PG_NEW ) m_back = m_page;
	m_page = PG_NEW;
	m_newGun = GunOf( gun );
	m_newModel = m_newFrom = 0;
	int n = 0;
	if( m_newGun < GUN_COUNT )
	{
		for( int i = 0; i < m_iModels; i++ )
			if( m_model[i].gun == m_newGun && ( ++n, MODEL( i ) == gun )) m_newModel = n;
	}
	else
		for( int i = 0; i < m_iCount[INV_KNIFE]; i++ )
			if( KNIFE( m_list[INV_KNIFE][i].number ) == gun ) m_newModel = i + 1;
	m_new[0].pos = m_newGun / 4 * 96.0f - 150;
	m_new[1].pos = m_newModel * 198.0f - 100;
	m_new[2].pos = 0;
	fields[0].iMaxLength = 40;
	fields[0].SetBuffer( "" );
	m_iActive = 0;
}

void CMenuPCGloves::PageNew( void )
{
	int tx, ty;
	Label( 9, 40, "1. Choose a gun or a knife", false, 400 );
	{
		const int x = X( 8 ), y = Y( 62 ), w = U( 573 ), h = Y( PG_END ) - y, sx = U( 144 ), sy = U( 96 ), cw = U( 139 ), ch = U( 91 );
		const int count = GUN_COUNT + 1, total = ( count + 3 ) / 4 * sy;
		if( Scroll( ID_NEW1, x, y, w, h, total, m_new[0], false, tx, ty ))
		{
			const int n = ty / sy * 4 + tx / sx;
			if( tx / sx < 4 && tx % sx < cw && ty % sy < ch && n < count && n != m_newGun )
			{
				m_newGun = n;
				m_newModel = m_newFrom = 0;
				m_new[1].pos = m_new[2].pos = 0;
				EngFuncs::PlayLocalSound( uiStatic.sounds[SND_MOVE] );
			}
		}
		Clip( x, y, w, h );
		for( int i = 0; i < count; i++ )
			EntryCard( entry_t( i < GUN_COUNT ? INV_GUN : INV_KNIFE, i ), x + i % 4 * sx, y + i / 4 * sy - (int)( m_new[0].pos * k ), cw, ch,
				i < GUN_COUNT ? s_guns[i].name : L( "Knife skin" ), NULL, i == m_newGun, false );
		Unclip();
		Bar( X( 585 ), y, U( 4 ), h, h, total, m_new[0], false );
	}

	UI_FillRect( X( 594 ), Y( 31 ), X( 999 ) - X( 594 ), Y( 449 ) - Y( 31 ), SKC_SIDE );
	Label( 604, 40, "2. Choose the model", false, 380 );
	const bool knife = m_newGun == GUN_COUNT;
	entries_t models;
	models.push_back( entry_t( knife ? INV_KNIFE : INV_GUN, m_newGun ));
	for( int i = 0; !knife && i < m_iModels; i++ )
		if( m_model[i].gun == m_newGun ) models.push_back( entry_t( INV_GUN, MODEL( i )));
	for( int i = 0; knife && i < m_iCount[INV_KNIFE]; i++ ) models.push_back( entry_t( INV_KNIFE, KNIFE( m_list[INV_KNIFE][i].number )));
	m_newModel = Q_min( m_newModel, (int)models.size() - 1 );
	const int x = X( 604 ), w = U( 388 );
	{
		const int y = Y( 62 ), h = U( 94 ), step = U( 198 ), cw = U( 190 ), total = (int)models.size() * step - U( 8 );
		if( Scroll( ID_NEW2, x, y, w, h, total, m_new[1], true, tx, ty ) && tx % step < cw && tx / step < (int)models.size( ))
		{
			m_newModel = tx / step;
			m_newFrom = 0;
			m_new[2].pos = 0;
			EngFuncs::PlayLocalSound( uiStatic.sounds[SND_MOVE] );
		}
		Clip( x, y, w, h );
		for( size_t i = 0; i < models.size(); i++ )
			EntryCard( models[i], x + (int)i * step - (int)( m_new[1].pos * k ), y, cw, h, i || knife ? Name( models[i].gun ) : L( "Usual gun" ), NULL, (int)i == m_newModel, false );
		Unclip();
		Bar( x, Y( 160 ), w, U( 3 ), w, total, m_new[1], true );
		if( !knife && models.size() == 1 )
		{
			char txt[160];
			snprintf( txt, sizeof( txt ), "%s v_%s_1.mdl", L( "Another model: put it into models/skin and write it in skin.txt:" ), s_guns[m_newGun].key );
			LabelWrap( 806, 70, 186, 84, txt );
		}
	}
	Label( 604, 170, "3. Start with", false, 380 );
	const entry_t model = models[m_newModel];
	int copies = 0;
	while( Skin( model.gun, copies + 1 )) copies++;
	{
		const int y = Y( 192 ), h = U( 88 ), step = U( 131 ), cw = U( 126 ), total = ( copies + 2 ) * step - U( 5 );
		m_newFrom = Q_min( m_newFrom, copies + 1 );
		if( Scroll( ID_NEW3, x, y, w, h, total, m_new[2], true, tx, ty ) && tx % step < cw && tx / step < copies + 2 )
		{
			m_newFrom = tx / step;
			EngFuncs::PlayLocalSound( uiStatic.sounds[SND_MOVE] );
		}
		Clip( x, y, w, h );
		for( int i = 0; i < copies + 2; i++ )
		{
			const int cx = x + i * step - (int)( m_new[2].pos * k );
			int p[4];
			if( i != 1 )
			{
				const skin_t *from = i ? Skin( model.gun, i - 1 ) : NULL;
				EntryCard( entry_t( model.kind, model.gun, from ), cx, y, cw, h, from ? from->name : L( "Nothing on it" ), NULL, i == m_newFrom, false );
				continue;
			}
			if( !Seen( cx, y, cw, h )) continue;
			Card( cx, y, cw, h, L( "Random pattern" ), NULL, i == m_newFrom, p );
			PC_Text( m_fName.GetPx( g_pcScheme.titleFont, U( 14 )), p[0], p[1], p[2], p[3], "?", g_pcScheme.textBright, QM_CENTER );
			CardEnd( cx, y, cw, h, i == m_newFrom, false );
		}
		Unclip();
		Bar( x, Y( 284 ), w, U( 3 ), w, total, m_new[2], true );
	}
	Label( 604, 298, "Name of the skin:", false, 380 );
	Field( 0, 604, 319, 388, 36 );
	if( Button( 931, 604, 400, 190, 41, "Cancel" )) { m_page = m_back; return; }
	if( !Skin_MainButton( this, 930, 802, 400, 190, 41, "Start" )) return;
	const std::string base = Base( model.gun );
	char name[48];
	Q_strncpy( name, fields[0].GetBuffer(), sizeof( name ));
	const char *n = name;
	while( *n == ' ' ) n++;
	skinStart_t s;
	s.key = Key( model.gun );
	s.gunName = Name( model.gun );
	s.model = base.c_str();
	s.random = m_newFrom == 1;
	s.copy = m_newFrom > 1 ? Skin( model.gun, m_newFrom - 1 )->file + 1 : NULL;
	s.name = *n ? n : NULL;
	Skin_Design( s, GunDesigned );
}

void CMenuPCGloves::DrawContents( void )
{
	if( in.pressed && m_iActive > 0 ) m_iActive = 0; // a button that was left with the finger down
	m_iLoads = 0;
	UI_FillRect( X( 1 ), Y( 30 ), X( 999 ) - X( 1 ), Y( 449 ) - Y( 30 ), SKC_PAGE );

	const int act = Popup();
	if( act >= 0 && act < m_iActs )
	{
		const entry_t e = m_sel;
		switch( m_acts[act] )
		{
		case ACT_EQUIP:
			Pick( e );
			if( e.kind == INV_MALE || e.kind == INV_FEMALE ) ApplyHands( e.kind );
			else Apply( e.kind == INV_KNIFE ? GUN_COUNT : GunOf( e.gun ));
			Save();
			break;
		case ACT_VIEW: OpenView( e ); break;
		case ACT_EDIT: Design( e ); return;
		case ACT_NEW: OpenNew( e.gun ); break;
		case ACT_DELETE: AskDelete( e ); break;
		}
	}
	if( m_page != PG_VIEW && m_szLook[0] )
	{
		m_stage.Close();
		m_szLook[0] = 0;
	}
	switch( m_page )
	{
	case PG_STORE: PageStore(); break;
	case PG_VIEW: PageView(); break;
	case PG_NEW: PageNew(); break;
	default: PageEquip(); break;
	}
	DrawPopup();
	MakePictures();

	// skins of the first versions are packed while nothing is touched
	static int s_iOldLeft = 0;
	if( !in.down && m_make.empty( )) s_iOldLeft = Skin_PackOld();
	if( s_iOldLeft > 0 )
	{
		char txt[96];
		snprintf( txt, sizeof( txt ), "%s %d", L( "Making old skins smaller, files left:" ), s_iOldLeft );
		PC_Text( Font(), X( 600 ), Y( 2 ), U( 360 ), U( 26 ), txt, g_pcScheme.textBright, QM_RIGHT );
	}
}

// ---------------------------------------------------------------------------
static void PCGloves_Precache( void ) { s_pPCGloves = new CMenuPCGloves(); s_pPCGloves->Start(); }
static void PCGloves_Shutdown( void ) { delete s_pPCGloves; s_pPCGloves = NULL; }

ADD_MENU4( ui_inventory, PCGloves_Precache, UI_Gloves_Menu, PCGloves_Shutdown );

void UI_Gloves_Menu( void )
{
	if( s_pPCGloves )
		s_pPCGloves->Show();
}

ADD_COMMAND( ui_gloves, UI_Gloves_Menu ); // first name of the window
