/*
BuyMenu.h - [buyteams] shared by the two buy menus:
BuyMenu.cpp (like Counter-Strike Online) and BuyMenuWheel.cpp (like Counter-Strike: Global Offensive)

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.
*/

#pragma once

#include "BaseMenu.h"
#include "PCScheme.h"

enum
{
	BM_PISTOLS = 0,
	BM_SHOTGUNS,
	BM_SMG,
	BM_RIFLES,
	BM_SNIPERS,
	BM_MG,
	BM_EQUIPMENT,
	BM_NUM_CATS
};

enum { BM_BOTH = 0, BM_T, BM_CT };

struct bmWeapon_t
{
	int cat;
	int team;            // BM_BOTH, BM_T, BM_CT
	const char *name;    // text of the tile (translated by PCLang)
	const char *image;   // gfx/vgui/<image>.tga
	const char *command; // buy command
	int price;
	int id;              // WEAPON_* of the server (bit of the carried weapons), 0 = none
	bool teamOnly;       // the other team can never buy it (defuse kit, shield)
	bool plugin;         // gun of an AMXX plugin, comes with its own ammo
};

#define BM_NUM_BASE 32       // guns and equipment of the game
#define BM_MAX_PLUGINS 48    // [sungmua] guns of AMXX plugins, addons/amxmodx/configs/plugins-sungmua.ini
extern bmWeapon_t s_bmWeapons[BM_NUM_BASE + BM_MAX_PLUGINS]; // BuyMenu.cpp
extern int g_bmNumWeapons;   // how many of them are used now

struct bmRect_t { int x, y, w, h; };

#pragma pack( push, 1 )
struct bmTga_t
{
	unsigned char id_length, colormap_type, image_type;
	unsigned short colormap_index, colormap_length;
	unsigned char colormap_size;
	unsigned short x_origin, y_origin, width, height;
	unsigned char pixel_size, attributes;
};
#pragma pack( pop )

static_assert( sizeof( bmTga_t ) == 18, "TGA header" );

// a 32 bit picture (BGRA, first row on top): buffer of BM_PicSize bytes, the pixels start behind the header
static inline int BM_PicSize( int w, int h ) { return (int)sizeof( bmTga_t ) + w * h * 4; }
static inline unsigned char *BM_PicPixels( unsigned char *buf, int w, int h )
{
	memset( buf, 0, sizeof( bmTga_t ));
	bmTga_t *hdr = (bmTga_t *)buf;
	hdr->image_type = 2;
	hdr->width = w;
	hdr->height = h;
	hdr->pixel_size = 32;
	hdr->attributes = 0x28; // 8 bit alpha, origin upper left
	return buf + sizeof( bmTga_t );
}

static inline bool BM_In( const bmRect_t &r ) { return UI_CursorInRect( r.x, r.y, r.w, r.h ); }

const char *BM_Localized( const char *key, const char *fallback, char *out, size_t size );
int BM_Money( void );
void BM_LoadPlugins( void );                  // reads plugins-sungmua.ini again, before a menu is opened
void BM_SendBuy( int w );                     // buy command (and the ammo when "Auto buy ammo" is on)
HIMAGE BM_Picture( int w );                   // gfx/vgui/<image>.tga, NULL when missing
void BM_DrawPicture( int w, const bmRect_t &r, unsigned int color, bool right ); // keeps the shape
void BM_ForgetPictures( void );               // look for missing pictures again

// cvar ui_buy_style: 0 = CSO, 1 = wheel. cat: BM_* or -1 (as it was)
void BM_OpenCSO( int team, int cat );
void BM_OpenWheel( int team, int cat );
void BM_SwitchStyle( int team );              // the other one, now
