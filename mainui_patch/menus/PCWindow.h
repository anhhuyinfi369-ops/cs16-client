/*
PCWindow.h -- [cs16-pcmenu] small toolkit for CS 1.6 PC style (VGUI) windows

A window is one CMenuFramework that draws everything itself:
title bar (drag it to move the window), close button, tabs, buttons,
check boxes, sliders, drop down lists, lists and text fields.
Widgets are "immediate mode": the page calls them while drawing and
they return true when the user changed something.

Coordinates given to widgets are design units inside the window
(the window is m_dw x m_dh units, scaled to the screen).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#ifndef PCWINDOW_H
#define PCWINDOW_H

#include "Framework.h"
#include "Field.h"
#include "PCScheme.h"

#define PCW_MAX_FIELDS 4
#define PCW_MAX_SAVED  96
#define PCW_MAX_DROP   128

class CPCWindow;

// field placed in screen pixels, background drawn by the window
class CPCWindowField : public CMenuField
{
public:
	CPCWindowField() : bNoBack( false ), px( -1 ), py( 0 ), pw( 0 ), ph( 0 ) {}
	void VidInit( void ) override;
	void Draw( void ) override;
	bool KeyUp( int key ) override; // a tap always opens the on-screen keyboard
	void ShowKeyboard( void );
	void Place( const Point &windowOffset, int x, int y, int w, int h, HFont f );
	bool bNoBack;       // [cs16-console] nothing is drawn behind the text (the clear picture is black on some renderers)
	int px, py, pw, ph; // last placement (screen)
};

class CPCWindowPanel : public CMenuBaseItem
{
public:
	CPCWindowPanel() : owner( NULL ) {}
	void VidInit() override;
	void Draw() override;
	bool KeyDown( int key ) override;
	bool KeyUp( int key ) override;
	CPCWindow *owner;
};

class CPCWindowOverlay : public CMenuBaseItem
{
public:
	CPCWindowOverlay() : owner( NULL ) {}
	void VidInit() override;
	void Draw() override;
	CPCWindow *owner;
};

struct pcListState_t
{
	float scroll;
	bool down, moved;
	int downY;
	float downScroll;
	pcListState_t() : scroll( 0 ), down( false ), moved( false ), downY( 0 ), downScroll( 0 ) {}
};

class CPCWindow : public CMenuFramework
{
public:
	typedef CMenuFramework BaseClass;
	CPCWindow( const char *name, const char *title, float designW, float designH );

	void Show() override;
	bool KeyDown( int key ) override;

	// --- layout -----------------------------------------------------------
	float k;
	int wx, wy, ww, wh;
	int U( float v ) const { return (int)( v * k + 0.5f ); }
	int X( float v ) const { return wx + U( v ); }
	int Y( float v ) const { return wy + U( v ); }
	HFont Font( void );
	HFont TitleFont( void );

	// --- widgets (call them from DrawContents) ----------------------------
	bool Button( int id, float x, float y, float w, float h, const char *label, bool isDefault = false, bool enabled = true );
	void Label( float x, float y, const char *s, bool dim = false, float w = 600.0f );
	void LabelWrap( float x, float y, float w, float h, const char *s, bool dim = true );
	bool Check( int id, float x, float y, const char *label, bool &value, bool enabled = true );
	bool CheckCvar( int id, float x, float y, const char *label, const char *cvar, bool invert = false );
	bool Slider( int id, float x, float y, float w, const char *label, float &value, float mn, float mx, float step, const char *valueText );
	bool SliderCvar( int id, float x, float y, float w, const char *label, const char *cvar, float mn, float mx, float step, int decimals = 2, bool percent = false );
	bool Drop( int id, float x, float y, float w, const char *label, const char *const *labels, int count, int &sel );
	bool DropCvar( int id, float x, float y, float w, const char *label, const char *const *labels, const char *const *values, int count, const char *cvar );
	int  Tabs( float x, float y, const char *const *names, int count, int current );
	void Group( float x, float y, float w, float h ); // sunken frame
	// list: returns the row that was clicked (or -1); rows are drawn by DrawListRow
	int  List( int id, float x, float y, float w, float h, int rows, float rowH, int selected, pcListState_t &st, bool &doubleClick );
	void Field( int index, float x, float y, float w, float h );

	// cvar helpers that remember the first value for Cancel
	void SetCvarString( const char *cvar, const char *value );
	void SetCvarValue( const char *cvar, float value );
	void RestoreCvars( void );
	void ForgetSavedCvars( void ) { m_iNumSaved = 0; }

	// small message box with up to two buttons (result in OnMessage)
	void Message( int id, const char *title, const char *text, const char *button1, const char *button2 = NULL );

	// --- for subclasses -----------------------------------------------------
	virtual void DrawContents( void ) = 0;
	virtual void DrawBehind( void ) {}               // [cs16-touchmenu] full screen, under the window
	virtual bool HideWindow( void ) { return false; } // true: only DrawBehind is drawn this frame
	virtual bool DrawFrame( void ) { return false; }  // [cs16-console] true: the window drew its own frame (no title bar, close button, drag)
	virtual void DrawListRow( int listId, int row, int x, int y, int w, int h, bool selected ) {}
	virtual void OnMessage( int id, int button ) {}  // button 0 / 1, -1 = closed
	virtual void OnClose( void ) { Hide(); }
	virtual bool OnKey( int key, bool down ) { return false; } // key capture etc.

	CPCWindowField fields[PCW_MAX_FIELDS];
	bool m_bFieldUsed[PCW_MAX_FIELDS];
	int m_iNumFields;

	// internals used by the panel / overlay items
	void DrawAll( void );
	void DrawOverlay( void );
	bool PanelKey( int key, bool down );

protected:
	void _Init( void ) override;
	void _VidInit( void ) override;
	virtual void InitWindow( void ) {} // add fields here (m_iNumFields, LinkCvar...)
	virtual void Layout( void ); // k and the window rectangle, called every frame

	const char *m_szTitle;
	float m_dw, m_dh;
	float m_fScaleRefH; // [cs16-console] > 0: the scale comes from this height, not m_dh (window that can be resized)

	// mouse state for the widgets
	struct input_t
	{
		bool down;      // button held
		bool pressed;   // went down since the last frame
		bool released;  // went up since the last frame
		int px, py;     // where it went down
		int rx, ry;     // where it went up
		int lastClickId;
		float lastClickTime;
	} in;
	int m_iActive;      // widget held by the finger
	bool InRect( int x, int y, int w, int h ) const;
	bool PressedIn( int x, int y, int w, int h ) const;
	bool ClickedIn( int x, int y, int w, int h ) const;
	bool Modal( void ) const { return m_iDropId >= 0 || m_iMsgId >= 0; }

	// drag
	int m_iDragX, m_iDragY;      // window offset from the center
	int m_iDragStartX, m_iDragStartY;

	// drop down popup
	int m_iDropId;
	const char *const *m_pDropLabels;
	const char *m_dropLabels[PCW_MAX_DROP];
	int m_iDropCount, m_iDropSel, m_iDropHot, m_iDropResultId, m_iDropResult;
	int m_dropBox[4];
	int m_iDropScroll;               // first row shown when the list is taller than the screen
	int m_iDropDragY, m_iDropDragScroll;
	bool m_bDropDragging, m_bDropDragged;
	int DropVisibleRows( void ) const;
	void DropListRect( int r[4] ) const;

	// message box
	int m_iMsgId;
	char m_szMsgTitle[64], m_szMsgText[256], m_szMsgBtn[2][32];
	int m_iMsgPressed;
	void MsgRects( int win[4], int b[2][4] ) const;

	// saved cvars for Cancel
	struct saved_t { char cvar[48]; char value[64]; };
	saved_t m_saved[PCW_MAX_SAVED];
	int m_iNumSaved;

	pcFont_t m_fText, m_fTitle;

	CPCWindowPanel m_panel;
	CPCWindowOverlay m_overlay;

	friend class CPCWindowPanel;
	friend class CPCWindowOverlay;
};

#endif // PCWINDOW_H
