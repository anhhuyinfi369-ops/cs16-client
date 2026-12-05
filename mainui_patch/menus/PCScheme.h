/*
PCScheme.h -- [cs16-pcmenu] CS 1.6 PC (Steam / VGUI2) look for mainui

Colors and fonts are read from cstrike/resource/TrackerScheme.res (the file of
the PC version), so replacing that file changes the whole look. Missing values
fall back to the classic olive green CS 1.6 colors.

Fonts: gfx/fonts/<name>.ttf (verdana.ttf, tahoma.ttf ...), Android has no
system fonts, so copy the .ttf files there.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#ifndef PCSCHEME_H
#define PCSCHEME_H

#include "BaseMenu.h"

struct pcScheme_t
{
	// window / controls
	unsigned int bg;            // window and button background
	unsigned int bgDark;        // text entry, lists, tabs that are not selected
	unsigned int borderLight;   // 3D border, top / left
	unsigned int borderDark;    // 3D border, bottom / right
	unsigned int borderOuter;   // thin outline around windows
	unsigned int borderSel;     // focused button border
	unsigned int text;          // labels, buttons
	unsigned int textDim;       // not selected tabs, hints
	unsigned int textBright;    // titles, armed buttons
	unsigned int textDisabled;
	unsigned int selBg;         // selected list row
	unsigned int selText;
	unsigned int accent;        // check marks, title icon

	// main menu (text list on the background)
	unsigned int menuText;
	unsigned int menuTextHot;
	unsigned int menuTextDim;

	// fonts (file name without extension, looked up in gfx/fonts/)
	char menuFont[64];
	int  menuTall;              // in 600 line screen units
	char font[64];
	int  tall;
	char titleFont[64];
	int  titleTall;

	bool loaded;                // true if TrackerScheme.res was found
};

extern pcScheme_t g_pcScheme;

// reads resource/TrackerScheme.res (once, or again with force)
void PCScheme_Load( bool force = false );

// any color of the scheme by its key (BaseSettings or Colors), def if missing
unsigned int PCScheme_GetColor( const char *key, unsigned int def );

// screen scale: 1.0 on a 600 line screen, multiplied by ui_pc_scale
float PCScheme_Scale( void );
float PCMain_Scale( void );   // main menu size (ui_pc_scale * ui_pc_menuscale)
float PCWin_Scale( void );    // window size factor (ui_pc_scale * ui_pc_winscale)

// font handle helper: creates the font the first time and again when
// the screen scale changes. face = name from the scheme (Verdana, Tahoma...)
struct pcFont_t
{
	HFont handle;
	float scale;
	int tall;
	char face[64];

	pcFont_t() : handle( 0 ), scale( 0.0f ), tall( 0 ) { face[0] = 0; }
	HFont Get( const char *face, int tall600, bool bold = false );
	HFont GetPx( const char *face, int px, bool bold = false ); // size in screen pixels
};

// drawing helpers (screen pixels)
void PC_Bevel( int x, int y, int w, int h, bool sunken );               // 3D border only
void PC_Box( int x, int y, int w, int h, unsigned int fill, bool sunken ); // fill + 3D border
void PC_Window( int x, int y, int w, int h, const char *title, HFont titleFont, int titleH );
int  PC_TextW( HFont f, const char *s );
int  PC_FontH( HFont f );
void PC_Text( HFont f, int x, int y, int w, int h, const char *s, unsigned int col, unsigned int justify, bool shadow = false );

// ---------------------------------------------------------------------------
// skin for the other mainui pages (used by the patched controls)
// ---------------------------------------------------------------------------
bool PC_Active( void );                       // ui_pcmenu != 0
HIMAGE PC_ClearPic( void );
void PC_DrawMainMenuBehind( void );            // main menu texts under a PC dialog                   // fully transparent picture (hides a control's own background)
void PC_ApplyGlobalColors( void );            // scheme -> mainui colors (uiPromptTextColor...)
unsigned int PC_SelColor( void );             // selected row in tables
void PC_SetNoFrame( const void *window );     // window draws itself, no VGUI frame behind it
void PC_BannerPicture( const void *banner, const char *pic ); // remember page title from banner art
void PC_FrameworkBackground( const void *window, const char *windowName, const char *bannerName, const void *banner, Point windowOffset );
// pages shown as a movable dialog (Servers...): rect in menu units, relative to the window
bool PC_DialogRect( const char *windowName, int *x, int *y, int *w, int *h );
bool PC_FrameworkDrag( const void *window, const char *windowName, Point *pos );   // true = items must be placed again
bool PC_TakeClose( const void *window );   // close button of a movable dialog was pressed
int  PC_WindowKey( const void *window, const char *windowName, int key, bool down, Point windowOffset );
bool PC_DrawPicButton( Point pos, Size sz, const char *name, int flags, bool focused, bool pressed );
bool PC_DrawCheckBox( Point pos, Size sz, Point textPos, Size textSize, const char *name, HFont font, int chSize, bool checked, int flags, bool focused, bool pressed );
bool PC_DrawSlider( Point pos, Size sz, int thumbX, int thumbW, const char *name, HFont font, int chSize, bool focused );
bool PC_DrawProgress( Point pos, Size sz, float progress, const char *cvar = NULL ); // VGUI progress bar with blocks
void PC_LoadingStart( void ); // loading window shown: the progress bar starts moving
void PC_LoadingStop( void );
void PC_DrawLoadingFrame( int x, int y, int w, int h, bool after ); // "Loading..." window: before = frame, after = border + title
void PC_DrawTab( Point pos, Size sz, const char *name, HFont font, int chSize, bool selected, bool hover, bool grayed );

#endif // PCSCHEME_H
