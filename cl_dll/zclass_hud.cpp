/*
zclass_hud.cpp -- zombie class panel for Zombie Plague / Zombie Hero

It takes the place of the number menu of the plugin (zombie_plague40.sma). Nothing opens by
itself: a small button in the HUD shows the chosen class, a tap on it opens the panel.

From the plugin:
  physinfo key "zcl" = "<class for the next infection> <class now> <weapon button> <chosen>"
                       (chosen = 1: already chose in this life, the CLASS button goes away.
                       A living zombie with 0 turns into the class he picks right away,
                       later picks wait for the next respawn. Old plugins send 3 numbers.)
                       (-1 = none; the key is empty when classes are off)
  message "ZClass"     byte 0: one class: byte number, byte count, long health, short speed,
                               short gravity, short knockback %, string name, info, model
                       byte 1: open the panel (zpmenu, option 3)
The skills (plugin zp_sub_zombie_skills, zskill_hud.cpp): two boxes on every class, a tap on a box
shows all the skills. The last line of the list is the Zombie Lord, who has his own two skills.

To the plugin:
  zp_class_list        send all the classes
  zp_class_pick <n>    choose a class, from 0
  zp_weapon_menu       weapon menu of the plugin (second small button)

Console:
  zp_class_panel       open / close the panel (can be put on a touch button)
  cl_zclass 1/0        enable / disable (0: the plugin shows its number menus again). It is a
                       userinfo cvar, so the plugin knows that we have the panel.
  hud_zclass_x 0.5     middle of the small buttons, fraction of the screen width
  hud_zclass_y 0.725   top of the small buttons, fraction of the screen height
  hud_zclass_scale 1   size of the small buttons
  hud_zclass_time 5    the CLASS button goes away after these seconds without a tap, 0 = it stays
  hud_zclass_button 1  0: no small buttons, only the command

This program is free software; you can redistribute it and/or modify it
under the terms of the GNU General Public License as published by the
Free Software Foundation; either version 2 of the License, or (at
your option) any later version.
*/

#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <math.h>

#include "hud.h"
#include "cl_util.h"
#include "draw_util.h"
#include "parsemsg.h"
#include "ref_params.h"
#include "com_model.h"
#include "entity_types.h"
#include "triangleapi.h"
#include "keydefs.h"
#include "studio.h"
#include "r_studioint.h"
#include "zskill_hud.h"

extern engine_studio_api_t IEngineStudio;

#define ZC_MAX       32
#define ZC_PAGE      9    // classes on one page, keys 1-9
#define ZC_DIST      11.0f // units from the eye to the preview, nearer than a wall can be
#define ZC_BACK      2.6f  // the dark board behind it
#define ZC_FINGERS   10
#define ZC_PI        3.14159265f

struct zclass_t
{
	bool have;
	int  health, speed, gravity, knockback;
	char name[32], info[48], model[32];
};

struct zrect_t { int x, y, w, h; };

enum { HIT_NONE = 0, HIT_CHIP, HIT_WEAPONS, HIT_CLOSE, HIT_SELECT, HIT_PAGE, HIT_PREVIEW, HIT_PANEL, HIT_CARD, HIT_SKILL = 100, HIT_CHOICE = 110 };

static cvar_t *s_pOn, *s_pX, *s_pY, *s_pScale, *s_pButton, *s_pTime;

static zclass_t s_class[ZC_MAX];
static int   s_iCount;             // 0 = the list did not come yet
static float s_flAsked;            // time of the last zp_class_list

static bool  s_bState;             // the plugin sends the key "zcl"
static int   s_iNext, s_iNow, s_iWeapons, s_iChosen;
static float s_flBecame = -100.0f; // became a zombie (or respawned as one): the button blinks and its time starts
static bool  s_bDead;

static bool  s_bOpen, s_bClientOnly;
static int   s_iShown, s_iPage;    // class in the preview, page of the list
static float s_flOpened, s_flPicked;

// layout of the last frame, for the fingers
static zrect_t s_rChip, s_rWeapons, s_rPanel, s_rClose, s_rSelect, s_rPage, s_rPreview, s_rCard[ZC_PAGE], s_rSkill[2], s_rChoice[ZSKILL_COUNT + 1];
static int   s_iSkillSlot = -1;        // the list of the skills is open for this box
static bool  s_bSkillOnly;             // opened from a box next to the health: OK closes the panel
static bool  s_bChips, s_bPickedInstant;
static double s_flDrawn = -100.0;

struct zfinger_t { bool down, ours; int hit; float y; };
static zfinger_t s_finger[ZC_FINGERS];
static bool  s_bTouchRatio;          // it is known, no need to guess it from the movement of a finger
static float s_flTouchScale = 1.0f;  // the engine gives y / aspect ratio of the touch profile

// 3D preview
static cl_entity_t s_ent;
static int   s_iEntClass = -1;
static bool  s_bEnt;
static float s_flTurn, s_flScale;
static float s_flTop, s_flBottom;   // highest and lowest bone of the model, from its middle
static vec3_t s_vFwd, s_vRight, s_vUp;
static vec3_t s_vBoard[4];
static bool  s_bBoard;
static int   s_iBlackTex;

static void ZClass_ClientOnly( bool on )
{
	if( on == s_bClientOnly )
		return;
	s_bClientOnly = on;
	// the touch buttons are drawn over the HUD, hide them while the panel is open
	if( g_iMobileAPIVersion && gMobileAPI.pfnTouchSetClientOnly )
		gMobileAPI.pfnTouchSetClientOnly( on );
}

static bool ZClass_Ready( void )
{
	return s_pOn && s_pOn->value != 0.0f && s_bState;
}

static void ZClass_ReadTouchScale( void )
{
	const char *file = CVAR_GET_STRING( "touch_config_file" );
	if( !file || !file[0] || !ScreenHeight )
		return;

	int len = 0;
	char *text = (char *)gEngfuncs.COM_LoadFile( (char *)file, 5, &len );
	if( !text )
		return;
	const char *p = strstr( text, "touch_aspectratio " );
	const float ratio = p ? (float)atof( p + 18 ) : 0.0f;
	if( ratio > 0.25f && ratio < 2.0f )
		s_flTouchScale = ratio * ScreenWidth / ScreenHeight;
	gEngfuncs.COM_FreeFile( text );
}

static void ZClass_AskList( void )
{
	const float now = gEngfuncs.GetClientTime();
	if( s_iCount || ( now < s_flAsked + 2.0f && now >= s_flAsked ))
		return;
	s_flAsked = now;
	ServerCmd( "zp_class_list" );
}

static bool ZClass_ListComplete( void )
{
	if( s_iCount < 1 )
		return false;
	for( int i = 0; i < s_iCount; i++ )
		if( !s_class[i].have )
			return false;
	return true;
}

// lines of the list: the classes, then the Zombie Lord (only for his skills)
static int ZClass_Lines( void )
{
	return s_iCount + ( s_iCount && ZSkill_Ready() ? 1 : 0 );
}

static bool ZClass_IsLord( int i )
{
	return s_iCount > 0 && i == s_iCount;
}

// class in the picture
static int ZClass_ModelOf( int i )
{
	return !ZClass_IsLord( i ) ? i : s_iNow >= 0 && s_iNow < s_iCount ? s_iNow : 0;
}

static void ZClass_Show( int i )
{
	s_iShown = max( 0, min( i, ZClass_Lines() - 1 ));
	s_iSkillSlot = -1;
	s_bSkillOnly = false;
	s_iPage = s_iShown / ZC_PAGE;
	s_iEntClass = -1; // new preview
}

static void ZClass_Close( void )
{
	s_bOpen = false;
	s_iSkillSlot = -1;
	s_bEnt = s_bBoard = false;
	ZClass_ClientOnly( false );
}

static void ZClass_Open( void )
{
	if( !ZClass_Ready( ))
		return;
	ZClass_AskList();
	s_bOpen = true;
	s_flOpened = gEngfuncs.GetClientTime();
	s_flPicked = -100.0f;
	s_flTurn = 0.0f;
	ZClass_Show( s_iNext >= 0 ? s_iNext : s_iNow >= 0 ? s_iNow : 0 );
	ZClass_ClientOnly( true );
}

static bool ZClass_Instant( void );

static void ZClass_Pick( void )
{
	if( !ZClass_ListComplete() || s_flPicked > 0.0f || ZClass_IsLord( s_iShown ))
		return;
	char cmd[32];
	snprintf( cmd, sizeof( cmd ), "zp_class_pick %d", s_iShown );
	ServerCmd( cmd );
	s_flPicked = gEngfuncs.GetClientTime();
	s_bPickedInstant = ZClass_Instant();
	gEngfuncs.pfnPlaySoundByName( "common/wpn_select.wav", 1.0f );
}

static void ZClass_Panel_f( void )
{
	if( s_bOpen )
		ZClass_Close();
	else
		ZClass_Open();
}

static int ZClass_Msg( const char *pszName, int iSize, void *pbuf )
{
	BufferReader reader( pszName, pbuf, iSize );
	const int op = reader.ReadByte();

	if( op == 1 )
	{
		ZClass_Open();
		return 1;
	}
	if( op != 0 )
		return 1;

	const int i = reader.ReadByte();
	const int count = reader.ReadByte();
	if( count < 1 || count > ZC_MAX || i >= count )
		return 1;
	if( count != s_iCount )
		memset( s_class, 0, sizeof( s_class ));

	zclass_t *c = &s_class[i];
	c->health = reader.ReadLong();
	c->speed = reader.ReadShort();
	c->gravity = reader.ReadShort();
	c->knockback = reader.ReadShort();
	snprintf( c->name, sizeof( c->name ), "%s", reader.ReadString( ));
	snprintf( c->info, sizeof( c->info ), "%s", reader.ReadString( ));
	snprintf( c->model, sizeof( c->model ), "%s", reader.ReadString( ));
	c->have = c->name[0] != 0;
	s_iCount = count;
	return 1;
}

// from hud.cpp (CHud::Init): the server must know cl_zclass from the connect on
void ZClassHud_Init( void )
{
	s_pOn     = CVAR_CREATE( "cl_zclass", "1", FCVAR_ARCHIVE | FCVAR_USERINFO );
	s_pX      = CVAR_CREATE( "hud_zclass_x", "0.5", FCVAR_ARCHIVE );
	s_pY      = CVAR_CREATE( "hud_zclass_y", "0.725", FCVAR_ARCHIVE );
	s_pScale  = CVAR_CREATE( "hud_zclass_scale", "1", FCVAR_ARCHIVE );
	s_pButton = CVAR_CREATE( "hud_zclass_button", "1", FCVAR_ARCHIVE );
	s_pTime   = CVAR_CREATE( "hud_zclass_time", "5", FCVAR_ARCHIVE );
	gEngfuncs.pfnAddCommand( "zp_class_panel", ZClass_Panel_f );
	gEngfuncs.pfnHookUserMsg( "ZClass", ZClass_Msg );
}

// from hud.cpp (CHud::VidInit): new map or server
void ZClassHud_VidInit( void )
{
	s_bClientOnly = true; // also when the last game ended with the panel open
	ZClass_Close();
	memset( s_class, 0, sizeof( s_class ));
	memset( s_finger, 0, sizeof( s_finger ));
	s_iCount = 0;
	s_flAsked = s_flBecame = s_flDrawn = s_flPicked = -100.0f;
	s_bState = s_bChips = false;
	s_iNext = s_iNow = -1;
	s_iEntClass = -1;
	s_iBlackTex = 0;
	ZClass_ReadTouchScale();
}

// from zskill_hud.cpp: the layout as the engine has it now
void ZClassHud_TouchRatio( float ratio )
{
	s_flTouchScale = ratio * ScreenWidth / ScreenHeight;
	s_bTouchRatio = true;
}

/* ---------------------------------------------------------------- drawing */

// text with the scaled font of the touch buttons (same way as zhero_hud.cpp)
static int ZC_TextWidth( const char *s, float scale )
{
	if( !g_iMobileAPIVersion )
		return DrawUtils::HudStringLen( s );

	int w = 0;
	for( ; *s; s++ )
		w += gMobileAPI.pfnDrawScaledCharacter( -8192, 0, (unsigned char)*s, 0, 0, 0, scale ) + 1;
	return w;
}

// h = height of the letters; made smaller when it is wider than maxW. align: 0 left, 1 middle, 2 right
static void ZC_Text( int x, int y, const char *s, int r, int g, int b, float h, int maxW = 0, int align = 0 )
{
	const int charH = max( 1, gHUD.GetCharHeight( ));
	float scale = h / charH;
	int w = ZC_TextWidth( s, scale );

	if( maxW > 0 && w > maxW )
	{
		const float smaller = scale * maxW / w;
		y += (int)(( scale - smaller ) * charH * 0.5f );
		scale = smaller;
		w = ZC_TextWidth( s, scale );
	}
	x -= align == 1 ? w / 2 : align == 2 ? w : 0;

	if( !g_iMobileAPIVersion )
	{
		DrawUtils::DrawHudString( x, y, ScreenWidth * 2, s, r, g, b, 0.0f );
		return;
	}

	int sx = x + 1;
	for( const char *c = s; *c; c++ ) // dark copy under it
		sx += gMobileAPI.pfnDrawScaledCharacter( sx, y + 1, (unsigned char)*c, 0, 0, 0, scale ) + 1;
	for( ; *s; s++ )
		x += gMobileAPI.pfnDrawScaledCharacter( x, y, (unsigned char)*s, r, g, b, scale ) + 1;
}

static void ZC_Fill( const zrect_t &q, int r, int g, int b, int a )
{
	FillRGBABlend( q.x, q.y, q.w, q.h, r, g, b, a );
}

static void ZC_Frame( const zrect_t &q, int t, int r, int g, int b, int a )
{
	FillRGBABlend( q.x, q.y, q.w, t, r, g, b, a );
	FillRGBABlend( q.x, q.y + q.h - t, q.w, t, r, g, b, a );
	FillRGBABlend( q.x, q.y + t, t, q.h - 2 * t, r, g, b, a );
	FillRGBABlend( q.x + q.w - t, q.y + t, t, q.h - 2 * t, r, g, b, a );
}

// label and value, the bar under them
static void ZC_Stat( int x, int y, int w, float u, const char *label, const char *value, float part )
{
	const float h = u * 2.7f;
	const zrect_t bar = { x, y + (int)( u * 3.9f ), w, max( 3, (int)( u * 1.7f )) };

	part = max( 0.03f, min( part, 1.0f ));
	ZC_Text( x, y, label, 235, 180, 90, h, w * 2 / 3 );
	ZC_Text( x + w, y, value, 255, 235, 195, h, w / 3, 2 );
	FillRGBABlend( bar.x, bar.y, (int)( bar.w * part ), bar.h, 255, 176, 0, 255 );
	ZC_Frame( bar, 1, 122, 84, 24, 255 );
}

// the class in 3D: the entity is made here, its place comes in ZClassHud_View
static void ZClass_UpdateEntity( void )
{
	const int shown = ZClass_ModelOf( s_iShown );
	if( s_iEntClass == shown )
		return;

	s_iEntClass = shown;
	s_bEnt = false;
	if( !s_class[shown].model[0] || !g_iXash )
		return;

	char path[128];
	snprintf( path, sizeof( path ), "models/player/%s/%s.mdl", s_class[shown].model, s_class[shown].model );
	model_t *mod = gEngfuncs.CL_LoadModel( path, NULL );
	if( !mod || mod->type != mod_studio )
		return;
	studiohdr_t *hdr = (studiohdr_t *)IEngineStudio.Mod_Extradata( mod );
	if( !hdr || hdr->numseq < 1 )
		return;

	memset( &s_ent, 0, sizeof( s_ent ));
	s_ent.index = -1; // not an entity of the server
	s_ent.model = mod;
	s_ent.curstate.framerate = 1.0f;
	s_ent.curstate.scale = 1.0f;
	s_ent.curstate.animtime = gEngfuncs.GetClientTime();
	for( int i = 0; i < 4; i++ )
		s_ent.curstate.controller[i] = 127;
	s_ent.curstate.blending[0] = s_ent.curstate.blending[1] = 127;

	// standing with the claws up; the models of the plugin have the sequences of a player
	static const char *poses[] = { "ref_aim_knife", "idle1", "idle" };
	const mstudioseqdesc_t *seq = (const mstudioseqdesc_t *)((byte *)hdr + hdr->seqindex );
	for( size_t p = 0; p < sizeof( poses ) / sizeof( poses[0] ); p++ )
	{
		int i;
		for( i = 0; i < hdr->numseq && stricmp( seq[i].label, poses[p] ); i++ );
		if( i < hdr->numseq )
		{
			s_ent.curstate.sequence = i;
			break;
		}
	}
	s_ent.prevstate = s_ent.curstate;
	s_flTop = 34.0f;
	s_flBottom = -36.0f;
	s_bEnt = true;
}

static bool ZClass_ReadState( float flTime )
{
	const char *data = gEngfuncs.PhysInfo_ValueForKey( "zcl" );
	int next, now, weapons, chosen = -1; // -1: old plugin, the button always stays

	if( !data || !data[0] || sscanf( data, "%d %d %d %d", &next, &now, &weapons, &chosen ) < 3 )
		return s_bState = false;

	// a new life as a zombie; the class number stays the same when a zombie dies and respawns
	const bool dead = g_iUser1 || gHUD.m_Health.m_iHealth <= 0;
	if( now >= 0 && !dead && ( !s_bState || s_iNow < 0 || s_bDead || ( chosen == 0 && s_iChosen == 1 )))
		s_flBecame = flTime;
	s_bDead = dead;
	s_bState = true;
	s_iNext = next;
	s_iNow = now;
	s_iWeapons = weapons;
	s_iChosen = chosen;
	return true;
}

// a pick changes the living zombie on the spot
static bool ZClass_Instant( void )
{
	return s_iNow >= 0 && s_iChosen == 0;
}

static void ZClass_DrawChip( const zrect_t &q, float u, const char *label, const char *text, const int *col, float flash )
{
	const zrect_t mark = { q.x, q.y, max( 2, (int)( u * 0.7f )), q.h };
	const float th = u * 2.9f;
	const int ty = q.y + (int)(( q.h - th ) * 0.5f );
	const int left = q.x + (int)( u * 1.8f );

	ZC_Fill( q, 14 + (int)( 130 * flash ), 12 + (int)( 78 * flash ), 7, 175 );
	ZC_Fill( mark, col[0], col[1], col[2], 235 );
	ZC_Frame( q, 1, col[0], col[1], col[2], 110 );
	const int labelW = label[0] ? ZC_TextWidth( label, th / max( 1, gHUD.GetCharHeight( ))) + (int)( u * 1.2f ) : 0;
	if( label[0] )
		ZC_Text( left, ty, label, 255, 176, 48, th );
	ZC_Text( left + labelW, ty, text, 245, 245, 245, th, q.x + q.w - left - labelW - (int)u );
}

// The weapon menu belongs to the countdown before the first zombie. zp_sub_hud_lord sends the
// physinfo key "zwp" ("1" = countdown). Without it: the level bars start with the round.
static bool ZClass_Countdown( void )
{
	const char *data = gEngfuncs.PhysInfo_ValueForKey( "zwp" );
	if( data && data[0] )
		return data[0] == '1';
	data = gEngfuncs.PhysInfo_ValueForKey( "zhl" );
	return !data || !data[0];
}

static void ZClass_DrawChips( float flTime )
{
	static const int amber[3] = { 255, 176, 48 };

	const int team = g_PlayerExtraInfo[gHUD.m_Scoreboard.m_iPlayerNum].teamnumber;
	s_bChips = s_pButton->value != 0.0f && ( team == 1 || team == 2 ) && !gHUD.m_Menu.m_fMenuDisplayed;
	// only for zombies who did not choose yet, and only for some seconds
	const float since = flTime - s_flBecame, time = s_pTime->value;
	const bool showClass = s_iNow >= 0 && s_iChosen <= 0 && ( time <= 0.0f || ( since >= 0.0f && since < time ));
	const bool showWeapons = s_iWeapons && ZClass_Countdown();
	if( !showClass && !showWeapons )
		s_bChips = false;
	if( !s_bChips )
		return;

	const float size = max( 0.4f, min( s_pScale->value, 3.0f ));
	const float u = ScreenHeight * 0.01f * size;
	const int gap = (int)( u * 1.5f ), h = (int)( u * 6.2f );
	const int w1 = showClass ? (int)( u * 34.0f ) : 0, w2 = showWeapons ? (int)( u * 19.0f ) : 0;
	const int w = w1 + ( w1 && w2 ? gap : 0 ) + w2;

	int x = (int)( ScreenWidth * s_pX->value ) - w / 2;
	int y = (int)( ScreenHeight * s_pY->value );
	x = max( 0, min( x, ScreenWidth - w ));
	y = max( 0, min( y, ScreenHeight - h ));

	const zrect_t chip = { x, y, w1, h }, weapons = { x + w - w2, y, w2, h };
	s_rChip = chip;
	s_rWeapons = weapons;

	// blinks after the infection: the class can be changed on the spot
	const float flash = ( s_iNext < 0 || ZClass_Instant( )) && since >= 0.0f && since < 6.0f ? 0.5f + 0.5f * sin( since * 6.0f ) : 0.0f;
	const bool named = s_iNext >= 0 && s_iNext < s_iCount && s_class[s_iNext].have;

	if( w1 )
		ZClass_DrawChip( s_rChip, u, "CLASS", named ? s_class[s_iNext].name : "TAP TO CHOOSE", amber, flash );
	if( w1 && time > 0.0f ) // the time that is left
		FillRGBABlend( x, y + h - max( 2, (int)( u * 0.6f )), (int)( w1 * ( 1.0f - since / time )), max( 2, (int)( u * 0.6f )), 255, 176, 48, 255 );
	if( w2 )
		ZClass_DrawChip( s_rWeapons, u, "", "WEAPONS", amber, 0.0f );
}

// a button of the classic menus: number, text, amber when it is the chosen one
static void ZC_Button( const zrect_t &q, float u, const char *num, const char *text, const char *note, bool lit )
{
	const float th = u * 3.1f;
	const int ty = q.y + (int)(( q.h - th ) * 0.5f );
	const int tx = q.x + (int)( u * ( num[0] ? 5.6f : 1.8f ));

	if( lit )
		ZC_Fill( q, 122, 80, 4, 245 );
	else
		ZC_Fill( q, 18, 14, 6, 235 );
	if( lit )
		ZC_Frame( q, max( 2, (int)( u * 0.25f )), 255, 176, 48, 255 );
	else
		ZC_Frame( q, max( 1, (int)( u * 0.18f )), 122, 84, 24, 255 );

	const int noteW = note[0] ? ZC_TextWidth( note, u * 2.3f / max( 1, gHUD.GetCharHeight( ))) + (int)( u * 2.0f ) : 0;
	const int r = 255, g = lit ? 226 : 176, b = lit ? 160 : 48;
	if( num[0] )
		ZC_Text( q.x + (int)( u * 1.8f ), ty, num, r, g, b, th );
	ZC_Text( tx, ty, text, r, g, b, th, q.x + q.w - tx - noteW - (int)u );
	if( note[0] )
		ZC_Text( q.x + q.w - (int)( u * 1.4f ), q.y + (int)(( q.h - u * 2.3f ) * 0.5f ), note, 120, 235, 120, u * 2.3f, 0, 2 );
}

// dark window with cut corners, and a hole for the model that stands in the world behind the HUD
static void ZC_Window( const zrect_t &p, const zrect_t &hole, float u )
{
	const int R = 14, G = 12, B = 7, A = 232;
	const int c = max( 2, (int)( u * 1.6f ));

	for( int k = 0; k < c; k++ ) // round corners
	{
		const float d = c - k - 0.5f;
		const int in = c - (int)sqrt( max( 0.0f, (float)c * c - d * d ));
		FillRGBABlend( p.x + in, p.y + k, p.w - 2 * in, 1, R, G, B, A );
		FillRGBABlend( p.x + in, p.y + p.h - 1 - k, p.w - 2 * in, 1, R, G, B, A );
	}
	const int top = p.y + c, bottom = p.y + p.h - c;
	FillRGBABlend( p.x, top, p.w, hole.y - top, R, G, B, A );
	FillRGBABlend( p.x, hole.y, hole.x - p.x, hole.h, R, G, B, A );
	FillRGBABlend( hole.x + hole.w, hole.y, p.x + p.w - hole.x - hole.w, hole.h, R, G, B, A );
	FillRGBABlend( p.x, hole.y + hole.h, p.w, bottom - hole.y - hole.h, R, G, B, A );
}

static bool ZClass_AmLord( void )
{
	const char *role = gEngfuncs.PhysInfo_ValueForKey( "zhl" );
	return role && role[0] == '4';
}

// class of the skills that are shown, -1 = Zombie Lord
static int ZClass_SkillClass( void )
{
	return ZClass_IsLord( s_iShown ) ? -1 : s_iShown;
}

static void ZC_SkillButton( const zrect_t &q, float u, int skill, const char *name, bool lit, bool dim )
{
	const int size = (int)( q.h * 0.86f );
	ZC_Fill( q, lit ? 122 : 18, lit ? 80 : 14, lit ? 4 : 6, lit ? 245 : 235 );
	ZC_Frame( q, max( 1, (int)( u * ( lit ? 0.25f : 0.18f ))), lit ? 255 : 122, lit ? 176 : 84, lit ? 48 : 24, 255 );
	int x = q.x + (int)( u * 1.6f );
	if( skill >= 0 )
	{
		ZSkill_Icon( skill, q.x + u * 0.6f + size * 0.5f, q.y + q.h * 0.5f, size, 255, lit ? 232 : 200, lit ? 180 : 110, dim ? 0.45f : 1.0f );
		x = q.x + (int)( u * 1.5f ) + size;
	}
	const float th = u * 2.9f;
	ZC_Text( x, q.y + (int)(( q.h - th ) * 0.5f ), name, dim ? 150 : 255, dim ? 110 : lit ? 226 : 176, dim ? 50 : lit ? 160 : 48, th, q.x + q.w - x - (int)( u * 0.8f ));
}

// the two boxes of the class
static void ZClass_DrawSkills( int x, int y, int w, float u )
{
	const int gap = (int)( u * 1.4f ), bw = ( w - gap ) / 2, by = y + (int)( u * 4.0f );
	ZC_Text( x, y, "SKILLS", 235, 180, 90, u * 2.7f );
	ZC_Text( x + w, y, "tap a box to change", 190, 160, 110, u * 2.4f, w * 2 / 3, 2 );
	for( int i = 0; i < 2; i++ )
	{
		const zrect_t q = { x + i * ( bw + gap ), by, bw, (int)( u * 10.0f ) };
		const int skill = ZSkill_Get( ZClass_SkillClass(), i );
		s_rSkill[i] = q;
		ZC_SkillButton( q, u, skill, skill ? ZSkill_Name( skill ) : "ADD SKILL", false, false );
	}
}

// all the skills, for the box s_iSkillSlot
static void ZClass_DrawSkillList( int x, int y, int w, int h, float u )
{
	const int gap = (int)( u * 1.2f ), bw = ( w - gap ) / 2, top = y + (int)( u * 5.4f );
	const int step = ( h - (int)( u * 12.6f )) / 6, bh = step - gap;
	const int now = ZSkill_Get( ZClass_SkillClass(), s_iSkillSlot ), other = ZSkill_Get( ZClass_SkillClass(), 1 - s_iSkillSlot );
	char text[48];

	snprintf( text, sizeof( text ), "SKILL %d", s_iSkillSlot + 1 );
	ZC_Text( x, y, text, 255, 176, 48, u * 3.4f, w );
	for( int i = 0; i <= ZSKILL_COUNT; i++ ) // 9 skills, NONE, OK over both columns
	{
		const int skill = ( i + 1 ) % ZSKILL_COUNT;
		const zrect_t q = { x + ( i & 1 ) * ( bw + gap ), top + i / 2 * step, i == ZSKILL_COUNT ? w : bw, bh };
		s_rChoice[i] = q;
		if( i == ZSKILL_COUNT )
			ZC_SkillButton( q, u, -1, "OK", false, false );
		else
			ZC_SkillButton( q, u, skill ? skill : -1, skill ? ZSkill_Name( skill ) : "NONE", skill == now, skill && skill == other );
	}
	const int ty = top + 6 * step + (int)( u * 0.6f );
	ZC_Text( x, ty, ZSkill_Text( now ), 235, 215, 175, u * 2.7f, w );
	if( ZSkill_ChangeUsed( ))
		ZC_Text( x, ty + (int)( u * 3.6f ), "No change left in this life: counts after you respawn", 255, 150, 60, u * 2.3f, w );
	else if( other )
	{
		snprintf( text, sizeof( text ), "Dark one: already in box %d", 2 - s_iSkillSlot );
		ZC_Text( x, ty + (int)( u * 3.6f ), text, 190, 160, 110, u * 2.3f, w );
	}
}

// the same look as the classic team, character and buy menus: black window, amber text,
// numbered buttons on the left, the picture and the numbers of the class on the right
static void ZClass_DrawPanel( float flTime )
{
	const int H = ScreenHeight, W = ScreenWidth;
	const float u = min( H * 0.01f, W * 0.0060f );
	const int pw = (int)( u * 164.0f ), ph = (int)( u * 92.0f );
	const zrect_t panel = { ( W - pw ) / 2, ( H - ph ) / 2, pw, ph };
	const int pad = (int)( u * 3.4f ), head = (int)( u * 11.0f ), line = max( 1, (int)( u * 0.18f ));
	const int listW = (int)( u * 46.0f );
	s_rPanel = panel;

	const zrect_t frame = { panel.x + pad + listW + (int)( u * 2.4f ), panel.y + head, pw - pad * 2 - listW - (int)( u * 2.4f ), ph - head - pad };
	const zrect_t preview = { frame.x + (int)( u * 2.0f ), frame.y + (int)( u * 6.6f ), (int)( u * 50.0f ), frame.h - (int)( u * 8.6f ) };
	s_rPreview = preview;

	ZC_Window( panel, preview, u );
	ZC_Text( panel.x + pad, panel.y + (int)( u * 2.8f ), "ZOMBIE CLASS", 255, 176, 48, u * 4.4f );
	FillRGBABlend( panel.x + pad, panel.y + head - (int)( u * 1.8f ), pw - 2 * pad, line, 122, 84, 24, 255 );
	ZC_Frame( frame, line, 122, 84, 24, 255 );
	ZC_Frame( preview, line, 122, 84, 24, 255 );

	memset( &s_rPage, 0, sizeof( s_rPage ));
	memset( s_rCard, 0, sizeof( s_rCard ));
	memset( s_rSkill, 0, sizeof( s_rSkill ));
	memset( s_rChoice, 0, sizeof( s_rChoice ));

	const int listY = panel.y + head;
	if( !ZClass_ListComplete( ))
	{
		ZClass_AskList();
		memset( &s_rSelect, 0, sizeof( s_rSelect ));
		const zrect_t close = { panel.x + pad, listY, listW, (int)( u * 7.6f ) };
		s_rClose = close;
		ZC_Button( close, u, "0", "CANCEL", "", false );
		ZC_Text( frame.x + frame.w / 2, frame.y + (int)( u * 1.8f ), "LOADING...", 255, 176, 48, u * 3.2f, 0, 1 );
		return;
	}
	const int lines = ZClass_Lines();
	if( s_iShown >= lines )
		s_iShown = 0;

	if( s_iNext >= 0 && s_iNext < s_iCount )
	{
		char text[64];
		snprintf( text, sizeof( text ), "NEXT: %s", s_class[s_iNext].name );
		ZC_Text( panel.x + pw - pad, panel.y + (int)( u * 3.4f ), text, 255, 176, 48, u * 3.4f, pw / 2, 2 );
	}

	// numbered list, CANCEL always at the bottom
	const int pages = ( lines + ZC_PAGE - 1 ) / ZC_PAGE;
	s_iPage = max( 0, min( s_iPage, pages - 1 ));
	const int rows = pages > 1 ? ZC_PAGE + 2 : max( lines + 1, 8 );
	const int step = frame.h / rows, bh = min( step - (int)( u * 1.2f ), (int)( u * 7.6f ));

	for( int k = 0; k < ZC_PAGE; k++ )
	{
		const int i = s_iPage * ZC_PAGE + k;
		if( i >= lines )
			break;
		const zrect_t c = { panel.x + pad, listY + k * step, listW, bh };
		s_rCard[k] = c;

		char num[8];
		snprintf( num, sizeof( num ), "%d", k + 1 );
		if( ZClass_IsLord( i ))
			ZC_Button( c, u, num, "ZOMBIE LORD", ZClass_AmLord() ? "NOW" : "", i == s_iShown );
		else
			ZC_Button( c, u, num, s_class[i].name, i == s_iNow ? "NOW" : i == s_iNext ? "NEXT" : "", i == s_iShown );
	}
	if( pages > 1 )
	{
		const zrect_t page = { panel.x + pad, listY + ZC_PAGE * step, listW, bh };
		char text[32];
		snprintf( text, sizeof( text ), "MORE  %d/%d", s_iPage + 1, pages );
		s_rPage = page;
		ZC_Button( page, u, ">", text, "", false );
	}
	const zrect_t close = { panel.x + pad, frame.y + frame.h - bh, listW, bh };
	s_rClose = close;
	ZC_Button( close, u, "0", "CANCEL", "", false );

	// name, picture, numbers of the class
	const bool lord = ZClass_IsLord( s_iShown ), skills = ZSkill_Ready();
	const zclass_t &c = s_class[ZClass_ModelOf( s_iShown )];
	const int sx = preview.x + preview.w + (int)( u * 3.0f ), sw = frame.x + frame.w - (int)( u * 2.4f ) - sx;
	ZC_Text( preview.x, frame.y + (int)( u * 1.6f ), lord ? "ZOMBIE LORD" : c.name, 255, 176, 48, u * 3.6f, preview.w );

	ZClass_UpdateEntity();
	if( !s_bEnt )
		ZC_Text( preview.x + preview.w / 2, preview.y + preview.h / 2, "NO PREVIEW", 190, 160, 110, u * 3.0f, 0, 1 );

	int y = preview.y;
	if( skills && s_iSkillSlot >= 0 )
	{
		ZClass_DrawSkillList( sx, y, sw, preview.h, u );
		memset( &s_rSelect, 0, sizeof( s_rSelect ));
		return;
	}
	if( skills )
		ZClass_DrawSkills( sx, y + (int)( u * ( lord ? 14.0f : 33.6f )), sw, u );
	if( lord )
	{
		ZC_Text( sx, y, "The strongest zombie of the round", 235, 215, 175, u * 3.0f, sw );
		ZC_Text( sx, y + (int)( u * 5.0f ), "The game chooses who it is", 190, 160, 110, u * 2.6f, sw );
		memset( &s_rSelect, 0, sizeof( s_rSelect ));
		return;
	}
	if( !skills ) // the words of the plugin tell the old skill
	{
		ZC_Text( sx, y, c.info, 235, 215, 175, u * 3.0f, sw );
		y += (int)( u * 7.0f );
	}

	int maxHealth = 1, maxSpeed = 1, maxKnock = 1, minGravity = 10000;
	for( int i = 0; i < s_iCount; i++ )
	{
		maxHealth = max( maxHealth, s_class[i].health );
		maxSpeed = max( maxSpeed, s_class[i].speed );
		maxKnock = max( maxKnock, s_class[i].knockback );
		if( s_class[i].gravity > 0 )
			minGravity = min( minGravity, s_class[i].gravity );
	}

	char num[16];
	const int dy = (int)( u * 8.4f );
	snprintf( num, sizeof( num ), "%d", c.health );
	ZC_Stat( sx, y, sw, u, "HEALTH", num, (float)c.health / maxHealth );
	snprintf( num, sizeof( num ), "%d", c.speed );
	ZC_Stat( sx, y + dy, sw, u, "SPEED", num, (float)c.speed / maxSpeed );
	// height of a jump against the best one: less gravity = higher
	const float jump = c.gravity > 0 ? (float)minGravity / c.gravity : 1.0f;
	snprintf( num, sizeof( num ), "%d%%", c.gravity > 0 ? (int)( 80000.0f / c.gravity + 0.5f ) : 100 );
	ZC_Stat( sx, y + dy * 2, sw, u, "JUMP", num, jump );
	snprintf( num, sizeof( num ), "%d%%", c.knockback );
	ZC_Stat( sx, y + dy * 3, sw, u, "PUSHED BACK", num, (float)c.knockback / maxKnock );

	const int selH = (int)( u * 11.0f );
	const zrect_t select = { sx, preview.y + preview.h - selH, sw, selH };
	const bool instant = s_flPicked > 0.0f ? s_bPickedInstant : ZClass_Instant();
	const bool chosen = s_flPicked > 0.0f || ( s_iShown == s_iNext && !instant );
	const char *when = s_iNow >= 0 ? "for your next respawn" : "for your next infection";
	s_rSelect = select;
	ZC_Text( sx, select.y - (int)( u * 4.4f ), instant ? "You change right now" : s_iNow >= 0 ? "Used from your next respawn" : "Used from your next infection", 190, 160, 110, u * 2.4f, sw );
	ZC_Fill( select, 122, 80, 4, 245 );
	ZC_Frame( select, max( 2, (int)( u * 0.25f )), 255, 176, 48, 255 );
	ZC_Text( select.x + (int)( u * 1.8f ), select.y + (int)( u * 1.6f ), chosen ? "SELECTED" : instant ? "TRANSFORM NOW" : "SELECT THIS CLASS", 255, 232, 180, u * 3.5f, sw - (int)( u * 3.6f ));
	char hint[48];
	if( chosen )
		snprintf( hint, sizeof( hint ), "%s", instant ? "you change right now" : when );
	else
		snprintf( hint, sizeof( hint ), "or tap number %d again", s_iShown % ZC_PAGE + 1 );
	ZC_Text( select.x + (int)( u * 1.8f ), select.y + (int)( u * 6.4f ), hint, 225, 180, 95, u * 2.5f, sw - (int)( u * 3.6f ));
}

// hud_redraw.cpp, after the HUD
void ZClassHud_Draw( float flTime )
{
	s_bChips = false;
	if( !ZClass_ReadState( flTime ) || !ZClass_Ready( ))
	{
		if( s_bOpen )
			ZClass_Close();
		return;
	}
	s_flDrawn = gEngfuncs.GetAbsoluteTime();

	// the choice was sent: show it for a moment, then close
	if( s_bOpen && s_flPicked > 0.0f && ( flTime > s_flPicked + 0.35f || flTime < s_flPicked ))
		ZClass_Close();

	if( s_bOpen )
		ZClass_DrawPanel( flTime );
	else
	{
		if( !s_iCount )
			ZClass_AskList(); // for the name on the button
		ZClass_DrawChips( flTime );
	}
}

/* ---------------------------------------------------------------- fingers and keys */

static bool ZC_In( const zrect_t &q, float x, float y, float more = 0.0f )
{
	return q.w > 0 && x >= q.x && x < q.x + q.w && y >= q.y - more && y < q.y + q.h + more;
}

static int ZClass_Hit( float x, float y )
{
	if( !s_bOpen )
	{
		const float more = s_rChip.h * 0.2f;
		if( !s_bChips )
			return HIT_NONE;
		if( ZC_In( s_rChip, x, y, more ))
			return HIT_CHIP;
		if( ZC_In( s_rWeapons, x, y, more ))
			return HIT_WEAPONS;
		return HIT_NONE;
	}

	if( ZC_In( s_rClose, x, y ))
		return HIT_CLOSE;
	if( ZC_In( s_rSelect, x, y ))
		return HIT_SELECT;
	if( ZC_In( s_rPage, x, y ))
		return HIT_PAGE;
	for( int i = 0; i < 2; i++ )
		if( ZC_In( s_rSkill[i], x, y ))
			return HIT_SKILL + i;
	for( int i = 0; i <= ZSKILL_COUNT; i++ )
		if( ZC_In( s_rChoice[i], x, y ))
			return HIT_CHOICE + i;
	for( int i = 0; i < ZC_PAGE; i++ )
		if( ZC_In( s_rCard[i], x, y ))
			return HIT_CARD + i;
	if( ZC_In( s_rPreview, x, y ))
		return HIT_PREVIEW;
	return HIT_PANEL;
}

static void ZClass_NextPage( void )
{
	const int pages = ( ZClass_Lines() + ZC_PAGE - 1 ) / ZC_PAGE;
	if( pages > 1 )
		s_iPage = ( s_iPage + 1 ) % pages;
}

static void ZClass_Card( int k )
{
	const int i = s_iPage * ZC_PAGE + k;
	if( !ZClass_ListComplete() || i >= ZClass_Lines() || s_flPicked > 0.0f )
		return;
	if( i == s_iShown && s_iSkillSlot >= 0 )
		s_iSkillSlot = -1; // back to the class
	else if( i == s_iShown )
		ZClass_Pick(); // a second tap on the same card
	else
		ZClass_Show( i );
}

static void ZClass_SkillDone( void )
{
	s_iSkillSlot = -1;
	if( s_bSkillOnly )
		ZClass_Close();
}

// a line of the list of the skills
static void ZClass_Choice( int i )
{
	if( i == ZSKILL_COUNT )
		ZClass_SkillDone();
	else if( s_iSkillSlot >= 0 )
	{
		// one tap is enough: he has it, and the panel is out of the way again
		ZSkill_Picked( s_iSkillSlot );
		ZSkill_Set( ZClass_SkillClass(), s_iSkillSlot, ( i + 1 ) % ZSKILL_COUNT );
		ZClass_SkillDone();
	}
	gEngfuncs.pfnPlaySoundByName( "common/wpn_moveselect.wav", 0.7f );
}

// from zskill_hud.cpp: change the skill of a box
void ZClassHud_OpenSkills( int slot )
{
	const bool was = s_bOpen;
	if( !was )
		ZClass_Open();
	if( !s_bOpen )
		return;
	if( ZClass_AmLord() && ZClass_Lines() > s_iCount )
		ZClass_Show( s_iCount );
	else if( s_iNow >= 0 )
		ZClass_Show( s_iNow );
	s_iSkillSlot = slot & 1;
	s_bSkillOnly = !was;
}

static void ZClass_Tap( int hit )
{
	if( hit >= HIT_CHOICE )
	{
		ZClass_Choice( hit - HIT_CHOICE );
		return;
	}
	if( hit >= HIT_SKILL )
	{
		s_iSkillSlot = hit - HIT_SKILL;
		return;
	}
	switch( hit )
	{
	case HIT_CHIP:    ZClass_Open(); break;
	case HIT_WEAPONS: ServerCmd( "zp_weapon_menu" ); break;
	case HIT_CLOSE:   ZClass_Close(); break;
	case HIT_SELECT:  ZClass_Pick(); break;
	case HIT_PAGE:    ZClass_NextPage(); break;
	default:
		if( hit >= HIT_CARD )
			ZClass_Card( hit - HIT_CARD );
		break;
	}
}

// from IN_ClientTouchEvent (studio_build.cpp); type 0 down, 1 up, 2 motion. true = the engine must not use it
bool ZClassHud_Touch( int type, int id, float x, float y, float dx, float dy )
{
	if( id < 0 || id >= ZC_FINGERS )
		return s_bOpen;

	zfinger_t &f = s_finger[id];

	// dy is a part of the screen, y is divided by the aspect ratio of the touch profile
	if( type == 2 && f.down && !s_bTouchRatio )
	{
		const float moved = y - f.y;
		if( fabs( dy ) > 0.004f && fabs( moved ) > 0.004f )
		{
			const float s = dy / moved;
			if( s > 0.3f && s < 3.0f && fabs( s - s_flTouchScale ) > 0.03f * s_flTouchScale )
				s_flTouchScale += ( s - s_flTouchScale ) * 0.25f;
		}
	}
	f.y = y;

	const float px = x * ScreenWidth, py = y * s_flTouchScale * ScreenHeight;

	if(( type != 0 || !s_bOpen ) && ZSkill_Touch( type, id, px, py )) // boxes and button of the skills
	{
		f.down = type != 1;
		f.ours = false;
		return true;
	}

	if( type == 0 )
	{
		f.down = true;
		f.ours = false;
		f.hit = HIT_NONE;
		// nothing on the screen (loading, scoreboard at the end of the map...)
		const double age = gEngfuncs.GetAbsoluteTime() - s_flDrawn;
		if( age < -1.0 || age > 0.5 )
			return false;
		f.hit = ZClass_Hit( px, py );
		f.ours = f.hit != HIT_NONE;
		return f.ours;
	}

	const bool ours = f.down && f.ours;
	if( type == 2 )
	{
		if( ours && f.hit == HIT_PREVIEW )
			s_flTurn += dx * 6.0f;
		return ours;
	}

	f.down = f.ours = false;
	if( ours && f.hit == ZClass_Hit( px, py ))
		ZClass_Tap( f.hit );
	return ours;
}

// from HUD_Key_Event (input.cpp); true = used
bool ZClassHud_Key( int key, int down )
{
	if( !s_bOpen || !down )
		return false;

	if( s_iSkillSlot >= 0 && ( key == K_ESCAPE || key == '0' || key == K_ENTER ))
		ZClass_SkillDone();
	else if( s_iSkillSlot >= 0 && key >= '1' && key <= '9' )
		ZClass_Choice( key - '1' );
	else if( key == K_ESCAPE || key == '0' )
		ZClass_Close();
	else if( key >= '1' && key <= '9' )
		ZClass_Card( key - '1' );
	else if( key == K_ENTER )
		ZClass_Pick();
	else if(( key == K_LEFTARROW || key == K_UPARROW ) && s_iCount )
		ZClass_Show(( s_iShown + ZClass_Lines() - 1 ) % ZClass_Lines( ));
	else if(( key == K_RIGHTARROW || key == K_DOWNARROW ) && s_iCount )
		ZClass_Show(( s_iShown + 1 ) % ZClass_Lines( ));
	else
		return false;
	return true;
}

/* ---------------------------------------------------------------- 3D preview */

// from HUD_CreateEntities (entity.cpp)
float Aspect_Wide( void ); // mapdetail.cpp

void ZClassHud_AddEntity( void )
{
	if( s_bOpen && s_bEnt )
		gEngfuncs.CL_CreateVisibleEntity( ET_NORMAL, &s_ent );
}

// from V_CalcRefdef (portal2.cpp), after the view of this frame is known
void ZClassHud_View( struct ref_params_s *pp )
{
	s_bBoard = false;
	if( !s_bOpen || !s_rPreview.w || pp->viewport[2] < 1 || pp->viewport[3] < 1 )
		return;

	gEngfuncs.pfnAngleVectors( pp->viewangles, s_vFwd, s_vRight, s_vUp );

	// half of the picture at distance 1, the same way as the engine (V_GetRefParams)
	const float aspect = (float)pp->viewport[2] / pp->viewport[3];
	const float fov = gHUD.m_iFOV > 0 ? max( 10.0f, min( (float)gHUD.m_iFOV, 150.0f )) : 90.0f;
	float tx = tan( fov * ZC_PI / 360.0f );
	const cvar_t *adjust = gEngfuncs.pfnGetCvarPointer( "r_adjust_fov" );
	if(( !adjust || adjust->value != 0.0f ) && aspect > 4.0f / 3.0f )
		tx *= aspect * 0.75f; // wide screens see more at the sides
	const float ty = tx / aspect;
	tx /= Aspect_Wide(); // [mapdetail] 4:3 pulled over the screen: the sides are not seen

	const zrect_t &q = s_rPreview;

	// middle of the window, and its height at that distance
	const float nx = ( 2.0f * q.x + q.w ) / ScreenWidth - 1.0f, ny = 1.0f - ( 2.0f * q.y + q.h ) / ScreenHeight;
	const float high = 2.0f * ZC_DIST * ty * q.h / ScreenHeight;
	// big models are made smaller, so that all of it is seen
	s_flScale = high / ( s_flTop - s_flBottom + 17.0f );
	const float middle = ( s_flTop + s_flBottom + 3.0f ) * 0.5f * s_flScale;

	for( int i = 0; i < 3; i++ )
		s_ent.origin[i] = pp->vieworg[i] + s_vFwd[i] * ZC_DIST + s_vRight[i] * nx * ZC_DIST * tx + s_vUp[i] * ( ny * ZC_DIST * ty - middle );
	VectorCopy( s_ent.origin, s_ent.curstate.origin );
	VectorCopy( s_ent.origin, s_ent.prevstate.origin );

	const float D = ZC_DIST + ZC_BACK;
	for( int k = 0; k < 4; k++ )
	{
		const float bx = 2.0f * ( q.x + ( k == 1 || k == 2 ? q.w : 0 )) / ScreenWidth - 1.0f;
		const float by = 1.0f - 2.0f * ( q.y + ( k >= 2 ? q.h : 0 )) / ScreenHeight;
		for( int i = 0; i < 3; i++ )
			s_vBoard[k][i] = pp->vieworg[i] + s_vFwd[i] * D + s_vRight[i] * bx * D * tx + s_vUp[i] * by * D * ty;
	}
	s_bBoard = true;
}

// from HUD_DrawTransparentTriangles (tri.cpp): dark board behind the model, so it is seen well everywhere
void ZClassHud_DrawBoard( void )
{
	ZSkillHud_World(); // smoke, rays and shields of the zombie skills
	if( !s_bOpen || !s_bBoard || !g_iXash )
		return;

	if( !s_iBlackTex )
	{
		static byte white[4 * 4 * 4];
		memset( white, 255, sizeof( white ));
		s_iBlackTex = gRenderAPI.GL_CreateTexture( "*zclass_board", 4, 4, white, (texFlags_t)( TF_NOMIPMAP | TF_CLAMP ));
		if( !s_iBlackTex )
			return;
	}

	triangleapi_t *tri = gEngfuncs.pTriAPI;
	tri->RenderMode( kRenderTransAlpha );
	tri->CullFace( TRI_NONE );
	gRenderAPI.GL_Bind( 0, s_iBlackTex );
	tri->Color4f( 0.09f, 0.068f, 0.032f, 0.95f );
	tri->Begin( TRI_QUADS );
	for( int k = 0; k < 4; k++ )
	{
		tri->TexCoord2f( k == 1 || k == 2, k >= 2 );
		tri->Vertex3f( s_vBoard[k][0], s_vBoard[k][1], s_vBoard[k][2] );
	}
	tri->End();
	tri->CullFace( TRI_FRONT );
	tri->RenderMode( kRenderNormal );
}

// from hud_redraw.cpp: the HUD is hidden (end of the map...)
void ZClassHud_Close( void )
{
	ZClass_Close();
}

// the panel is open: no weapon (StudioModelRenderer.cpp) and no other HUD (hud_redraw.cpp) over it
bool ZClassHud_IsOpen( void )
{
	return s_bOpen;
}

// from StudioSetUpTransform: the preview is small and stands upright in the picture. false = another entity
bool ZClassHud_Transform( const cl_entity_t *ent, float matrix[3][4] )
{
	if( ent != &s_ent )
		return false;

	const float turn = s_flTurn + 0.35f; // a little from the side
	const float c = cos( turn ), s = sin( turn );
	vec3_t x, y;
	for( int i = 0; i < 3; i++ )
	{
		x[i] = -s_vFwd[i] * c + s_vRight[i] * s;  // front of the model
		y[i] = s_vRight[i] * c + s_vFwd[i] * s;   // its left side
		matrix[i][0] = x[i] * s_flScale;
		matrix[i][1] = y[i] * s_flScale;
		matrix[i][2] = s_vUp[i] * s_flScale;
		matrix[i][3] = ent->origin[i];
	}
	return true;
}

// from StudioDrawModel, before the light is used: the same light in every map
void ZClassHud_Light( const cl_entity_t *ent, alight_t *light, const float ( *bones )[3][4], int numbones )
{
	if( ent != &s_ent || s_flScale <= 0.0f )
		return;

	// the size of the model, for the next frame
	for( int i = 0; i < numbones; i++ )
	{
		float z = 0.0f;
		for( int k = 0; k < 3; k++ )
			z += ( bones[i][k][3] - ent->origin[k] ) * s_vUp[k];
		z /= s_flScale;
		s_flTop = max( s_flTop, min( z, 80.0f ));
		s_flBottom = min( s_flBottom, max( z, -50.0f ));
	}

	light->ambientlight = 70;
	light->shadelight = 150;
	light->color[0] = light->color[1] = light->color[2] = 1.0f;
	// way of the light: from above, behind the eye. The bones are scaled, so this must be longer
	for( int i = 0; i < 3; i++ )
		light->plightvec[i] = ( s_vFwd[i] * 0.70f - s_vUp[i] * 0.55f + s_vRight[i] * 0.45f ) / s_flScale;
}
