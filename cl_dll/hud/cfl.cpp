/*
cfl.cpp -- CrossFire-style HUD
  * top: team scoreboard (round wins, current round, round timer,
    one small box per player: blue = CT, orange = T, grey = dead)
  * bottom left: soldier badge + AC (armor) / HP panels, up to 5 digits

Console:
  hud_cfl 1/0          enable / disable the new HUD (stock HUD comes back when 0)
  hud_cfl_toggle       switch hud_cfl on/off
  hud_cfl_scale 1      size multiplier for both parts
  hud_zscore_x, _y, _scale, _alpha   place, size and opacity of the board, as for zscore_hud.cpp
  hud_cfl_hp_x 0.09    left edge of the AC/HP panel, fraction of screen width
  hud_cfl_hp_y 0.005   gap under the AC/HP panel, fraction of screen height

Images: gfx/cfl/*.tga (32-bit with alpha), can be replaced by the user.

This program is free software; you can redistribute it and/or modify it
under the terms of the GNU General Public License as published by the
Free Software Foundation; either version 2 of the License, or (at
your option) any later version.
*/

#include <string.h>
#include <stdio.h>

#include "hud.h"
#include "cl_util.h"
#include "triangleapi.h"
#include "draw_util.h"
#include "health.h"

// ---------------------------------------------------------------------------
// number atlas gfx/cfl/num.tga : glyphs "0123456789:" in one row
// (x, width) in pixels, glyph rows are 2..84 of an 86 px tall image
// ---------------------------------------------------------------------------
#define NUM_TEX_W  832.0f
#define NUM_TEX_H  86.0f
#define NUM_ROW_Y0 2.0f
#define NUM_ROW_Y1 84.0f
#define NUM_OVERLAP 6.0f // outlines of neighbour glyphs overlap a bit

static const struct { float x, w; } s_NumGlyph[11] =
{
	{ 2, 81 }, { 87, 50 }, { 141, 80 }, { 225, 80 }, { 309, 77 },
	{ 390, 80 }, { 474, 80 }, { 558, 70 }, { 632, 80 }, { 716, 81 },
	{ 801, 27 } // ':'
};

static int GlyphIndex( char c )
{
	if( c >= '0' && c <= '9' ) return c - '0';
	if( c == ':' ) return 10;
	return -1;
}

// ---------------------------------------------------------------------------
// layout of the scoreboard, in pixels of gfx/cfl/score_bar.tga (1107 x 92)
// ---------------------------------------------------------------------------
#define SB_BAR_W      1107.0f
#define SB_BAR_H      92.0f
#define SB_TAB_X      372.5f   // score_tab.tga (358 x 50)
#define SB_TAB_Y      86.5f
#define SB_TAB_W      358.0f
#define SB_TAB_H      50.0f
#define SB_CENTER_X   557.0f   // horizontal centre of the board
#define SB_CT_X       370.0f   // CT round wins (centre)
#define SB_T_X        737.5f   // T round wins (centre)
#define SB_SCORE_Y    32.0f
#define SB_SCORE_H    44.0f
#define SB_ROUND_Y    27.0f
#define SB_ROUND_H    30.0f
#define SB_TIME_Y     108.0f
#define SB_TIME_H     30.0f
#define SB_PILL_W     56.0f    // pill_*.tga (56 x 20)
#define SB_PILL_H     20.0f
#define SB_PILL_PITCH 48.5f
#define SB_PILL_Y     99.0f
#define SB_PILL_CT_R  360.0f   // CT boxes grow to the left from here
#define SB_PILL_T_L   747.5f   // T boxes grow to the right from here
#define SB_PILL_AREA  390.0f   // room for the boxes on each side
#define SB_SCREEN_W   0.31f    // board width as a fraction of the screen width

// ---------------------------------------------------------------------------
// layout of the AC/HP panel, in its own units (badge = 297 x 255)
// ---------------------------------------------------------------------------
#define HP_W          588.0f
#define HP_H          255.0f
#define HP_BADGE_W    297.0f
#define HP_BADGE_H    255.0f
#define HP_AC_X       306.8f   // hp_plate_ac.tga (281 x 61)
#define HP_AC_Y       87.2f
#define HP_AC_W       281.0f
#define HP_AC_H       61.0f
#define HP_HP_X       305.2f   // hp_plate_hp.tga (282 x 65)
#define HP_HP_Y       152.4f
#define HP_HP_W       282.0f
#define HP_HP_H       65.0f
#define HP_NUM_L      127.0f   // digit area inside a plate, from its left edge
#define HP_NUM_R      250.0f
#define HP_NUM_H      34.0f
#define HP_SCREEN_W   0.20f    // panel width as a fraction of the screen width
#define HP_MAX_VALUE  99999    // 5 digits

bool ZScoreHud_Active( void ); // [zscore] zscore_hud.cpp, board of the zombie mode, TDM and DM
bool ZVital_Active( void );    // [zscore] its health + armor

static const char *s_szTex[] =
{
	"gfx/cfl/score_bar.tga", "gfx/cfl/score_tab.tga",
	"gfx/cfl/pill_ct.tga", "gfx/cfl/pill_t.tga", "gfx/cfl/pill_off.tga",
	"gfx/cfl/hp_badge.tga", "gfx/cfl/hp_plate_ac.tga", "gfx/cfl/hp_plate_hp.tga",
	"gfx/cfl/num.tga"
};

int CHudCFL::Init( void )
{
	hud_cfl       = CVAR_CREATE( "hud_cfl", "1", FCVAR_ARCHIVE );
	hud_cfl_scale = CVAR_CREATE( "hud_cfl_scale", "1", FCVAR_ARCHIVE );
	hud_cfl_hp_x  = CVAR_CREATE( "hud_cfl_hp_x", "0.09", FCVAR_ARCHIVE );
	hud_cfl_hp_y  = CVAR_CREATE( "hud_cfl_hp_y", "0.005", FCVAR_ARCHIVE );

	HOOK_COMMAND( gHUD.m_CFL, "hud_cfl_toggle", Toggle );

	m_hBar = m_hTab = m_hPillCT = m_hPillT = m_hPillOff = 0;
	m_hBadge = m_hPlateAC = m_hPlateHP = m_hNum = 0;
	m_bLoaded = m_bFailed = false;
	m_iWinsCT = m_iWinsT = 0;
	m_flNextPlayerUpdate = 0;

	m_iFlags |= HUD_DRAW;
	gHUD.AddHudElem( this );
	return 1;
}

int CHudCFL::VidInit( void )
{
	m_flNextPlayerUpdate = 0;
	m_iWinsCT = m_iWinsT = 0; // new map, the server sends TeamScore again
	return 1;
}

void CHudCFL::Reset( void )
{
	m_flNextPlayerUpdate = 0;
}

void CHudCFL::Shutdown( void )
{
	FreeTextures();
}

void CHudCFL::UserCmd_Toggle( void )
{
	gEngfuncs.Cvar_SetValue( "hud_cfl", hud_cfl->value ? 0.0f : 1.0f );
}

bool CHudCFL::LoadTextures( void )
{
	int *handles[] = { &m_hBar, &m_hTab, &m_hPillCT, &m_hPillT, &m_hPillOff,
		&m_hBadge, &m_hPlateAC, &m_hPlateHP, &m_hNum };

	for( size_t i = 0; i < sizeof( handles ) / sizeof( handles[0] ); i++ )
	{
		*handles[i] = gRenderAPI.GL_LoadTexture( s_szTex[i], NULL, 0, TF_NOMIPMAP | TF_CLAMP );
		if( !*handles[i] )
		{
			gEngfuncs.Con_Printf( "^3Warning^7: hud_cfl: cannot load %s, using the stock HUD\n", s_szTex[i] );
			FreeTextures();
			return false;
		}
	}
	return true;
}

void CHudCFL::FreeTextures( void )
{
	int *handles[] = { &m_hBar, &m_hTab, &m_hPillCT, &m_hPillT, &m_hPillOff,
		&m_hBadge, &m_hPlateAC, &m_hPlateHP, &m_hNum };

	for( size_t i = 0; i < sizeof( handles ) / sizeof( handles[0] ); i++ )
	{
		if( *handles[i] )
			gRenderAPI.GL_FreeTexture( *handles[i] );
		*handles[i] = 0;
	}
	m_bLoaded = false;
}

bool CHudCFL::IsActive( void )
{
	if( !hud_cfl || !hud_cfl->value || m_bFailed )
		return false;

	if( !m_bLoaded )
	{
		m_bLoaded = LoadTextures();
		m_bFailed = !m_bLoaded; // don't retry every frame
	}
	return m_bLoaded;
}

static float s_flAlpha = 1.0f; // of the part that is drawn now

static void CFL_Color( int r, int g, int b, int a )
{
	// Color4ub ignores the alpha in Xash, Color4f does not (kRenderTransAlpha)
	gEngfuncs.pTriAPI->Color4f( r / 255.0f, g / 255.0f, b / 255.0f, a / 255.0f * s_flAlpha );
}

// the board of the other modes and this one share the cvars of zscore_hud.cpp
static float CFL_Cvar( const char *name, float def )
{
	const cvar_t *c = gEngfuncs.pfnGetCvarPointer( name );
	return c ? c->value : def;
}

// draws a whole texture into a rectangle, coordinates in real screen pixels
void CHudCFL::DrawTex( int tex, float x, float y, float w, float h, int r, int g, int b, int a )
{
	gRenderAPI.GL_Bind( 0, tex );
	CFL_Color( r, g, b, a );
	gEngfuncs.pTriAPI->Begin( TRI_QUADS );
		gEngfuncs.pTriAPI->TexCoord2f( 0, 0 ); gEngfuncs.pTriAPI->Vertex3f( x, y, 0 );
		gEngfuncs.pTriAPI->TexCoord2f( 0, 1 ); gEngfuncs.pTriAPI->Vertex3f( x, y + h, 0 );
		gEngfuncs.pTriAPI->TexCoord2f( 1, 1 ); gEngfuncs.pTriAPI->Vertex3f( x + w, y + h, 0 );
		gEngfuncs.pTriAPI->TexCoord2f( 1, 0 ); gEngfuncs.pTriAPI->Vertex3f( x + w, y, 0 );
	gEngfuncs.pTriAPI->End();
}

float CHudCFL::NumWidth( const char *str, float h )
{
	const float k = h / ( NUM_ROW_Y1 - NUM_ROW_Y0 );
	float w = 0;
	int n = 0;

	for( ; *str; str++ )
	{
		int gi = GlyphIndex( *str );
		if( gi < 0 ) continue;
		w += s_NumGlyph[gi].w * k;
		n++;
	}
	if( n > 1 )
		w -= ( n - 1 ) * NUM_OVERLAP * k;
	return w;
}

// align: -1 = x is the left edge, 0 = x is the centre, 1 = x is the right edge
// y is the vertical centre, h the glyph height; maxw > 0 shrinks long numbers
void CHudCFL::DrawNum( const char *str, float x, float y, float h, int align, int r, int g, int b, int a, float maxw )
{
	float w = NumWidth( str, h );

	if( maxw > 0 && w > maxw )
	{
		h *= maxw / w;
		w = maxw;
	}

	const float k = h / ( NUM_ROW_Y1 - NUM_ROW_Y0 );

	if( align == 0 ) x -= w * 0.5f;
	else if( align > 0 ) x -= w;
	y -= h * 0.5f;

	const float t0 = NUM_ROW_Y0 / NUM_TEX_H, t1 = NUM_ROW_Y1 / NUM_TEX_H;

	gRenderAPI.GL_Bind( 0, m_hNum );
	CFL_Color( r, g, b, a );
	gEngfuncs.pTriAPI->Begin( TRI_QUADS );
	for( ; *str; str++ )
	{
		int gi = GlyphIndex( *str );
		if( gi < 0 ) continue;

		const float gw = s_NumGlyph[gi].w * k;
		const float s0 = s_NumGlyph[gi].x / NUM_TEX_W;
		const float s1 = ( s_NumGlyph[gi].x + s_NumGlyph[gi].w ) / NUM_TEX_W;

		gEngfuncs.pTriAPI->TexCoord2f( s0, t0 ); gEngfuncs.pTriAPI->Vertex3f( x, y, 0 );
		gEngfuncs.pTriAPI->TexCoord2f( s0, t1 ); gEngfuncs.pTriAPI->Vertex3f( x, y + h, 0 );
		gEngfuncs.pTriAPI->TexCoord2f( s1, t1 ); gEngfuncs.pTriAPI->Vertex3f( x + gw, y + h, 0 );
		gEngfuncs.pTriAPI->TexCoord2f( s1, t0 ); gEngfuncs.pTriAPI->Vertex3f( x + gw, y, 0 );

		x += gw - NUM_OVERLAP * k;
	}
	gEngfuncs.pTriAPI->End();
}

void CHudCFL::DrawScoreboard( void )
{
	const float scale = hud_cfl_scale->value > 0.1f ? hud_cfl_scale->value : 1.0f;
	const float k = TrueWidth * SB_SCREEN_W * scale * max( 0.3f, min( CFL_Cvar( "hud_zscore_scale", 1.0f ), 3.0f )) / SB_BAR_W;
	const float half = min( SB_BAR_W * 0.5f * k, TrueWidth * 0.5f );
	const float ox = max( half, min( TrueWidth * CFL_Cvar( "hud_zscore_x", 0.5f ), TrueWidth - half )) - SB_CENTER_X * k;
	const float oy = max( 0.0f, min( TrueHeight * CFL_Cvar( "hud_zscore_y", 0.0f ), TrueHeight - ( SB_TAB_Y + SB_TAB_H ) * k ));
	char buf[32];

	// count players of each team, alive first
	if( m_flNextPlayerUpdate <= gHUD.m_flTime )
	{
		gHUD.m_Scoreboard.GetAllPlayersInfo();
		m_flNextPlayerUpdate = gHUD.m_flTime + 0.5f;
	}

	int total[2] = { 0, 0 }, alive[2] = { 0, 0 }; // 0 = CT, 1 = T
	for( int i = 1; i <= MAX_PLAYERS; i++ )
	{
		if( !g_PlayerInfoList[i].name || !g_PlayerInfoList[i].name[0] )
			continue;

		int side;
		if( g_PlayerExtraInfo[i].teamnumber == TEAM_CT ) side = 0;
		else if( g_PlayerExtraInfo[i].teamnumber == TEAM_TERRORIST ) side = 1;
		else continue;

		total[side]++;
		if( !g_PlayerExtraInfo[i].dead )
			alive[side]++;
	}

	// background
	DrawTex( m_hBar, ox, oy, SB_BAR_W * k, SB_BAR_H * k );
	DrawTex( m_hTab, ox + SB_TAB_X * k, oy + SB_TAB_Y * k, SB_TAB_W * k, SB_TAB_H * k );

	// one box per player, alive (team colour) next to the centre, dead (grey) outside
	for( int side = 0; side < 2; side++ )
	{
		const int n = total[side];
		if( !n ) continue;

		float pitch = SB_PILL_PITCH;
		if( n * pitch > SB_PILL_AREA )
			pitch = SB_PILL_AREA / n;
		const float pw = SB_PILL_W * pitch / SB_PILL_PITCH;

		for( int i = 0; i < n; i++ )
		{
			const int tex = i < alive[side] ? ( side == 0 ? m_hPillCT : m_hPillT ) : m_hPillOff;
			float px;
			if( side == 0 ) px = SB_PILL_CT_R - i * pitch - pw;
			else px = SB_PILL_T_L + i * pitch;

			DrawTex( tex, ox + px * k, oy + SB_PILL_Y * k, pw * k, SB_PILL_H * k );
		}
	}

	// round wins
	snprintf( buf, sizeof( buf ), "%d", m_iWinsCT );
	DrawNum( buf, ox + SB_CT_X * k, oy + SB_SCORE_Y * k, SB_SCORE_H * k, 0, 255, 255, 255, 255, 120 * k );
	snprintf( buf, sizeof( buf ), "%d", m_iWinsT );
	DrawNum( buf, ox + SB_T_X * k, oy + SB_SCORE_Y * k, SB_SCORE_H * k, 0, 255, 255, 255, 255, 120 * k );

	// current round (CS sends no round number, so it is the sum of the wins + 1)
	snprintf( buf, sizeof( buf ), "%d", m_iWinsCT + m_iWinsT + 1 );
	DrawNum( buf, ox + SB_CENTER_X * k, oy + SB_ROUND_Y * k, SB_ROUND_H * k, 0, 200, 200, 200, 255, 110 * k );

	// round timer, red in the last 20 seconds
	CHudTimer &t = gHUD.m_Timer;
	int left = (int)( t.m_iTime + t.m_fStartTime - gHUD.m_flTime );
	if( left < 0 || t.m_iTime <= 0 ) left = 0;
	snprintf( buf, sizeof( buf ), "%02d:%02d", left / 60, left % 60 );

	if( left > 0 && left <= 20 )
		DrawNum( buf, ox + SB_CENTER_X * k, oy + SB_TIME_Y * k, SB_TIME_H * k, 0, 255, 80, 60, 255 );
	else
		DrawNum( buf, ox + SB_CENTER_X * k, oy + SB_TIME_Y * k, SB_TIME_H * k, 0, 255, 255, 255, 255 );
}

void CHudCFL::DrawHealthPanel( void )
{
	if( !( gHUD.m_iWeaponBits & ( 1 << WEAPON_SUIT ) ) )
		return;
	if( gEngfuncs.IsSpectateOnly() || g_iUser1 )
		return;

	const float scale = hud_cfl_scale->value > 0.1f ? hud_cfl_scale->value : 1.0f;
	const float k = TrueWidth * HP_SCREEN_W * scale / HP_W;
	const float ox = TrueWidth * hud_cfl_hp_x->value;
	const float oy = TrueHeight * ( 1.0f - hud_cfl_hp_y->value ) - HP_H * k;
	char buf[16];

	// health above 255 comes through the scoreboard
	int hp = gHUD.m_Health.m_iHealth;
	cl_entity_t *local = gEngfuncs.GetLocalPlayer();
	if( local && local->index >= 1 && local->index <= MAX_PLAYERS && g_PlayerExtraInfo[local->index].sb_health > 255 )
		hp = g_PlayerExtraInfo[local->index].sb_health;
	int ac = gHUD.m_Battery.m_iBat;

	hp = hp < 0 ? 0 : ( hp > HP_MAX_VALUE ? HP_MAX_VALUE : hp );
	ac = ac < 0 ? 0 : ( ac > HP_MAX_VALUE ? HP_MAX_VALUE : ac );

	DrawTex( m_hBadge, ox, oy, HP_BADGE_W * k, HP_BADGE_H * k );
	DrawTex( m_hPlateAC, ox + HP_AC_X * k, oy + HP_AC_Y * k, HP_AC_W * k, HP_AC_H * k );
	DrawTex( m_hPlateHP, ox + HP_HP_X * k, oy + HP_HP_Y * k, HP_HP_W * k, HP_HP_H * k );

	const float maxw = ( HP_NUM_R - HP_NUM_L ) * k;

	snprintf( buf, sizeof( buf ), "%d", ac );
	DrawNum( buf, ox + ( HP_AC_X + HP_NUM_R ) * k, oy + ( HP_AC_Y + HP_AC_H * 0.5f ) * k, HP_NUM_H * k, 1, 255, 255, 255, 255, maxw );

	snprintf( buf, sizeof( buf ), "%d", hp );
	if( hp <= 25 )
		DrawNum( buf, ox + ( HP_HP_X + HP_NUM_R ) * k, oy + ( HP_HP_Y + HP_HP_H * 0.5f ) * k, HP_NUM_H * k, 1, 255, 70, 60, 255, maxw );
	else
		DrawNum( buf, ox + ( HP_HP_X + HP_NUM_R ) * k, oy + ( HP_HP_Y + HP_HP_H * 0.5f ) * k, HP_NUM_H * k, 1, 255, 255, 255, 255, maxw );
}

int CHudCFL::Draw( float flTime )
{
	if( !IsActive() )
		return 1;

	if( gHUD.m_iHideHUDDisplay & HIDEHUD_ALL )
		return 1;

	gEngfuncs.pTriAPI->RenderMode( kRenderTransAlpha );
	gEngfuncs.pTriAPI->CullFace( TRI_NONE );
	gEngfuncs.pTriAPI->Brightness( 1 );
	gRenderAPI.GL_SelectTexture( 0 );

	s_flAlpha = max( 0.0f, min( CFL_Cvar( "hud_zscore_alpha", 1.0f ), 1.0f ));
	if( !ZScoreHud_Active( ) && s_flAlpha > 0.0f ) // [zscore] has its own board
		DrawScoreboard();
	s_flAlpha = 1.0f;

	if( !( gHUD.m_iHideHUDDisplay & HIDEHUD_HEALTH ) && !ZVital_Active( ))
		DrawHealthPanel();

	gEngfuncs.pTriAPI->RenderMode( kRenderNormal );
	gEngfuncs.pTriAPI->Color4ub( 255, 255, 255, 255 );
	return 1;
}
