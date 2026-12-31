/*
PCSkin.h -- [cs16-gunskin] gun and knife skins made in the game: files, live picture and the design window

models/skin/design/<gun>_<n>.txt        name, gun, model, pattern, stickers
models/skin/design/<gun>_<n>_t<k>.tga   finished picture for texture k of the model, used by the client library
models/skin/design/<gun>_<n>_p<k>.tga, _w<k>.tga   the same for its p_ and w_ model
models/skin/design/<gun>_<n>_paint.tga  strokes, to go on with the work later
models/skin/design/<gun>_<n>_pic.tga, _card.tga   pictures for the menu
models/skin/pic/<model>_pic.tga, _card.tga        the same for guns without a design, made once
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
#define DESIGN_LIST  SKIN_DIR "design.txt" // names of all designs, written for the client library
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
void Skin_WriteList( void );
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

// done is called with the id of the saved design, or with NULL
void Skin_Design( const char *key, const char *gunName, const char *model, const char *id, void ( *done )( const char *id ));

#endif // PCSKIN_H
