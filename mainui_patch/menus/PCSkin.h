/*
PCSkin.h -- [cs16-gunskin] gun and knife skins made in the game: files, live picture and the design window

models/skin/design/<gun>_<n>.txt        name, gun, model, pattern, stickers
models/skin/design/<gun>_<n>_t<k>.png   finished picture for texture k of the model, used by the client library
models/skin/design/<gun>_<n>_p<k>.png, _w<k>.png   the same for its p_ and w_ model
models/skin/design/<gun>_<n>_paint.png  strokes, to go on with the work later
models/skin/design/<gun>_<n>_pic.png, _card.png   pictures for the menu
models/skin/pic/<model>_pic.png, _card.png        the same for guns without a design, made once
(the first versions wrote .tga, three times as large: the Inventory packs them again, see Skin_PackOld)
models/skin/sticker/*.png, .tga, .bmp   own pictures for stickers

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#ifndef PCSKIN_H
#define PCSKIN_H

#include "PCWindow.h"
#include "PCSkinCore.h"

#define SKIN_DIR     "models/skin/"
#define SKIN_FILE    48         // the client library takes no longer names
#define DESIGN_DIR   SKIN_DIR "design/"
#define DESIGN_LIST  SKIN_DIR "design.txt" // all designs, models and knives, written for the client library (bots take them)
#define SKINPIC_DIR  SKIN_DIR "pic/"
#define STICKER_DIR  SKIN_DIR "sticker/"

struct skinInfo_t
{
	char id[32];            // file name of the design
	char gun[16];
	char model[SKIN_FILE];  // of models/skin/ (knife: models/knife/) without .mdl, "0" = the usual gun
	char name[48];
};

void Skin_List( std::vector<skinInfo_t> &out );
void Skin_Delete( const char *id );
bool Skin_WriteList( const char *models = NULL ); // models: "<gun> <file>" lines, NULL = as the last time; true: it was changed
#define SKIN_KNIFE "knife"  // the key of all knives; model "0" = the usual one, else v_knife_<n>
// a gun with its design (id NULL = none); false: error text in gun.szError
bool Skin_LoadGun( CSkinGun &gun, const char *key, const char *model, const char *id, bool onlyLook = false );
bool Skin_Info( const char *id, skinInfo_t &info );
// designs of the first version have no pictures for the p_ and w_ models: made once
bool Skin_NeedsOuter( const char *id );
bool Skin_MakeOuter( const char *id );
bool Skin_Save( CSkinGun &gun, skinInfo_t &info );        // no id yet: it gets one
int Skin_StickerPic( CSkinGun &gun, const char *src );    // loads it when needed, -1 = missing
bool Skin_TextPic( const char *what, skPic_t &out );
// pictures for the menu; make = false: only says if they are there
bool Skin_ModelPics( const char *key, const char *model, bool make );
void Skin_PicName( const char *key, const char *model, const char *id, bool card, char *out, int size );
// a picture file, kept until Skin_FreePics
HIMAGE Skin_Pic( const char *path );
void Skin_FreePics( void );
void Skin_FreePic( const char *path );
bool Skin_PicReady( const char *path );                   // it is in memory (or known to be missing)
// .tga files of the first versions become .png without a change of the picture
void Skin_FindOld( void );
int Skin_PackOld( void );                                 // a few milliseconds of that work; how many are left

HIMAGE Skin_Upload( const char *name, const skByte *rgba, int w, int h );
void Skin_Background( int x, int y, int w, int h );

// button in the colour of the chosen things: the main step of a page
template<class T> bool Skin_MainButton( T *w, int id, float x, float y, float bw, float bh, const char *label, bool enabled = true )
{
	const unsigned int bg = g_pcScheme.bg;
	if( enabled ) g_pcScheme.bg = g_pcScheme.selBg;
	const bool hit = w->Button( id, x, y, bw, bh, label, false, enabled );
	g_pcScheme.bg = bg;
	return hit;
}

// Colours of the skin pages that are not in the scheme.
#define SKC_PAGE  PackRGBA( 30, 34, 28, 255 )   // behind everything
#define SKC_FLAT  PackRGBA( 52, 59, 46, 255 )   // tabs and cards that are not chosen
#define SKC_NAME  PackRGBA( 35, 40, 36, 255 )   // strip with the name of a card
#define SKC_SIDE  PackRGBA( 62, 68, 82, 255 )   // panel on the right
#define SKC_STAGE PackRGBA( 76, 81, 93, 255 )

// a page or a row of cards that is moved with the finger, in design units
struct skScroll_t
{
	float pos, from;
	bool moved;
	skScroll_t() : pos( 0 ), from( 0 ), moved( false ) {}
};

// What the Inventory and the design window have in common, 1000 x 450 units, as large as the screen allows.
class CSkinWindow : public CPCWindow
{
public:
	CSkinWindow( const char *name, const char *title );

protected:
	// pictures, texts and boxes stay inside this part of the screen
	void Clip( int x, int y, int w, int h );
	void Unclip( void );
	void Box( int x, int y, int w, int h, unsigned int color ) const;
	void Edge( int x, int y, int w, int h ) const;             // around a chosen card
	void Back( int x, int y, int w, int h ) const;             // behind a gun
	bool Seen( int x, int y, int w, int h ) const { return x < m_clip[2] && x + w > m_clip[0] && y < m_clip[3] && y + h > m_clip[1]; }

	bool Flat( float x, float y, float w, float h, const char *label, bool on, bool enabled = true );  // tab
	bool Word( float x, float y, float w, float h, const char *label, bool on );                       // tab without a box
	// true: a tap, tx and ty = its place in the whole page of the size total
	bool Scroll( int id, int x, int y, int w, int h, int total, skScroll_t &s, bool sideways, int &tx, int &ty );
	void Bar( int x, int y, int w, int h, int seen, int total, const skScroll_t &s, bool sideways );
	// card: picture above, name below (sub = small line over the name); what is left for the picture is in pic
	void Card( int x, int y, int w, int h, const char *name, const char *sub, bool on, int pic[4] );
	void CardEnd( int x, int y, int w, int h, bool on, bool used );  // after the picture

	// small list of commands next to the finger, nothing else works while it is open
	void OpenPopup( int id, int x, int y, const char *const *names, int count );
	int Popup( void );              // first thing in a frame: chosen line or -1; m_iPopup = 0 when it was closed
	void DrawPopup( void );         // last thing in a frame
	int m_iPopup;                   // id, 0 = closed
	void Leaving( void ) { m_iPopup = 0; }

	int m_clip[4];

private:
	const char *m_popNames[8];
	int m_iPopCount, m_popX, m_popY, m_iPopHeld;
	int PopupRow( int x, int y ) const;
};

// The gun, drawn by the menu itself: coarse while something moves, then fine in small pieces.
class CSkinStage
{
public:
	CSkinStage( const char *picName );
	void Close( void );
	void Dirty( void ) { m_bDirty = true; }
	void Draw( int x, int y, int w, int h );    // screen pixels
	int Pick( int sx, int sy ) const;           // texel under this point of the screen, -1 = none
	bool Place( int sx, int sy, float &gx, float &gz ) const; // on the middle plane of the gun
	bool ToScreen( const float p[3], float &sx, float &sy ) const;
	void Turn( int dx, int dy );
	void Pan( int dx, int dy );
	void Zoom( float k );

	CSkinGun gun;
	skView_t view;

private:
	const char *m_szPic;
	HIMAGE m_hPic;
	skFrame_t m_fast, m_fine;
	std::vector<skByte> m_px, m_finePx;
	int m_x, m_y, m_w, m_h;
	int m_iRow;             // of the fine picture, -1 = not started, -2 = done
	bool m_bDirty;
	double m_flChanged;
};

enum { SKIN_PAGE_BACK = 0, SKIN_PAGE_EQUIP, SKIN_PAGE_STORE }; // where to go after the design window

struct skinStart_t
{
	const char *key, *gunName;
	const char *model;      // when there is no id
	const char *id;         // design to go on with, NULL = a new one
	const char *copy;       // new one: starts like this design, NULL = the usual look
	const char *name;       // new one: its name, NULL = asked when it is saved
	bool random;            // new one: starts with some pattern
	skinStart_t() : key( SKIN_KNIFE ), gunName( "" ), model( "0" ), id( NULL ), copy( NULL ), name( NULL ), random( false ) {}
};
// done is called with the id of the saved design, or with NULL; page: SKIN_PAGE_
void Skin_Design( const skinStart_t &start, void ( *done )( const char *id, int page ));

#endif // PCSKIN_H
