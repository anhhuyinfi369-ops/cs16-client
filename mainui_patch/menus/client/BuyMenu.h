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

#include <math.h>
#include <stdlib.h>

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
#define BM_MAX_PLUGINS 64    // [sungmua] guns of AMXX plugins, addons/amxmodx/configs/plugins-sungmua.ini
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

// a list that is higher than its window: drag it with the finger, mouse wheel, arrow keys
struct bmScroll_t
{
	bmRect_t view;    // the window
	int total;        // height of the whole list in pixels
	float pos;        // pixels that are scrolled out at the top
	float speed;      // pixels per second, the list runs on after a quick drag
	bool held, moved; // the finger is down in the list / it is a drag, not a tap
	int lastY;
	float lastTime;

	bmScroll_t() : total( 0 ) { view.x = view.y = view.w = view.h = 0; Reset(); }
	void Reset( void ) { pos = speed = 0.0f; held = moved = false; lastY = 0; lastTime = 0.0f; }
	int Most( void ) const { return Q_max( 0, total - view.h ); }
	int Pos( void ) const { return (int)( pos + 0.5f ); }
	void Clamp( void )
	{
		if( pos <= 0.0f || pos >= Most( ))
			speed = 0.0f;
		pos = bound( 0.0f, pos, (float)Most( ));
	}
	void Step( int pixels ) { speed = 0.0f; pos += pixels; Clamp(); }

	void Down( float now )
	{
		held = Most() > 0 && BM_In( view );
		moved = held && fabsf( speed ) > view.h * 0.2f; // this touch only stops the running list
		speed = 0.0f;
		lastY = uiStatic.cursorY;
		lastTime = now;
	}
	void Up( void ) { held = moved = false; }

	// in every frame, true = the finger drags the list: nothing may be bought by this touch
	bool Frame( float now, int slack )
	{
		const float dt = bound( 0.0f, now - lastTime, 0.1f );
		if( held )
		{
			const int d = uiStatic.cursorY - lastY;
			if( !moved && abs( d ) > slack )
			{
				moved = true;
				lastY = uiStatic.cursorY;
				lastTime = now;
			}
			else if( moved && dt > 0.0f )
			{
				pos -= d;
				speed = speed * 0.6f - d / dt * 0.4f;
				lastY = uiStatic.cursorY;
				lastTime = now;
			}
		}
		else
		{
			lastTime = now;
			if( speed != 0.0f )
			{
				pos += speed * dt;
				speed *= 1.0f - Q_min( 1.0f, dt * 4.0f );
				if( fabsf( speed ) < 20.0f ) speed = 0.0f;
			}
		}
		const float keep = speed;
		Clamp();
		if( held ) speed = keep;
		return held && moved;
	}

	void DrawBar( const bmRect_t &r, unsigned int back, unsigned int front ) const
	{
		if( Most() <= 0 )
			return;
		const int len = Q_max( r.w * 3, r.h * view.h / total );
		UI_FillRect( r.x, r.y, r.w, r.h, back );
		UI_FillRect( r.x, r.y + (int)(( r.h - len ) * pos / Most( )), r.w, len, front );
	}
};

// the scissor of the engine holds for pictures and text, not for filled boxes
static inline void BM_FillClipped( const bmRect_t &r, unsigned int color, const bmRect_t &view )
{
	const int top = Q_max( r.y, view.y ), bottom = Q_min( r.y + r.h, view.y + view.h );
	if( r.w > 0 && bottom > top )
		UI_FillRect( r.x, top, r.w, bottom - top, color );
}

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
