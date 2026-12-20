/*
aim_assist.cpp -- [aimassist] ho tro ngam ban: lia tam lai gan ke dich, tam tu keo nhe ve than dich.
Khong tu ban, chi keo mot chut moi khung hinh.

Cvar (chinh trong Cai dat nang cao -> Ngam ban -> Ho tro ngam):
  cl_aimassist           1 = bat
  cl_aimassist_mode      0 = khi dang lia tam, 1 = luon bat, 2 = chi khi ngam (ong ngam / tam ruoi)
  cl_aimassist_strength  luc keo 0 - 1
  cl_aimassist_radius    ban kinh vong hut (do), tinh o goc nhin 90 do
  cl_aimassist_slow      giam do nhay vuot khi tam nam tren dich 0 - 1
  cl_aimassist_target    keo ve: 0 = nguc, 1 = giua than, 2 = dau
  cl_aimassist_botonly   1 = chi khi choi tren server cua minh (Create Server) hoac voi bot
  cl_aimassist_wall      1 = bo qua dich sau tuong
  cl_aimassist_show      1 = ve vong hut tren man hinh
  cl_aimassist_range     tam xa toi da (met, 1 met = 40 don vi)

Goi tu IN_Move (input/input_xash3d.cpp): sau khi tinh goc vuot man hinh / chuot,
truoc khi cong vao goc nhin. Ve vong hut tu CHud::Redraw (hud_redraw.cpp).
*/

#include "hud.h"
#include "cl_util.h"
#include "pm_defs.h"
#include "event_api.h"
#include "net_api.h"
#include "cdll_dll.h"
#include "aim_assist.h"
#include "iron_sight.h"
#include <math.h>
#include <string.h>

#ifndef PITCH
#define PITCH 0
#define YAW   1
#endif

extern vec3_t v_origin;                              // view.cpp, diem nhin cua khung hinh truoc
float Giant_PlayerScale( int entindex, bool local ); // view.cpp
bool CL_PlayerIsBot( int idx );                      // nametags.cpp
bool CL_IsFreeForAll( void );                        // nametags.cpp
bool CL_IsDead( void );                              // health.cpp

static cvar_t *cl_aimassist, *cl_aimassist_mode, *cl_aimassist_strength, *cl_aimassist_radius;
static cvar_t *cl_aimassist_slow, *cl_aimassist_target, *cl_aimassist_botonly, *cl_aimassist_wall;
static cvar_t *cl_aimassist_show, *cl_aimassist_range;

static float g_flLastSwipe = -100.0f; // lan cuoi nguoi choi lia tam
static float g_flLastAngles[2];       // goc nhin sau lan goi truoc (de biet con quay / phim co xoay khong)
static bool  g_bHaveLast = false;

#define AA_UNITS_PER_METER 40.0f
#define AA_SWIPE_HOLD      0.15f // van coi la dang lia trong 0.15 giay sau lan vuot cuoi

void AimAssist_Init( void )
{
	cl_aimassist          = CVAR_CREATE( "cl_aimassist", "0", FCVAR_ARCHIVE );
	cl_aimassist_mode     = CVAR_CREATE( "cl_aimassist_mode", "0", FCVAR_ARCHIVE );
	cl_aimassist_strength = CVAR_CREATE( "cl_aimassist_strength", "0.35", FCVAR_ARCHIVE );
	cl_aimassist_radius   = CVAR_CREATE( "cl_aimassist_radius", "4", FCVAR_ARCHIVE );
	cl_aimassist_slow     = CVAR_CREATE( "cl_aimassist_slow", "0.5", FCVAR_ARCHIVE );
	cl_aimassist_target   = CVAR_CREATE( "cl_aimassist_target", "0", FCVAR_ARCHIVE );
	cl_aimassist_botonly  = CVAR_CREATE( "cl_aimassist_botonly", "1", FCVAR_ARCHIVE );
	cl_aimassist_wall     = CVAR_CREATE( "cl_aimassist_wall", "1", FCVAR_ARCHIVE );
	cl_aimassist_show     = CVAR_CREATE( "cl_aimassist_show", "0", FCVAR_ARCHIVE );
	cl_aimassist_range    = CVAR_CREATE( "cl_aimassist_range", "40", FCVAR_ARCHIVE );
}

static float AA_Clamp( float v, float lo, float hi )
{
	return v < lo ? lo : ( v > hi ? hi : v );
}

static float AA_AngleDiff( float a, float b ) // a - b trong khoang -180..180
{
	float d = fmodf( a - b, 360.0f );
	if( d > 180.0f ) d -= 360.0f;
	if( d < -180.0f ) d += 360.0f;
	return d;
}

static bool AA_Zoomed( void )
{
	return ( gHUD.m_iFOV > 0 && gHUD.m_iFOV < 90 ) || IronSight_GetFrac() > 0.5f;
}

static float AA_Fov( void )
{
	return ( gHUD.m_iFOV > 0 && gHUD.m_iFOV < 180 ) ? (float)gHUD.m_iFOV : 90.0f;
}

// dang choi tren server cua minh (Create Server): dia chi server la loopback
static bool AA_LocalServer( void )
{
	if( !gEngfuncs.pNetAPI )
		return false;
	net_status_t st;
	memset( &st, 0, sizeof( st ));
	gEngfuncs.pNetAPI->Status( &st );
	return st.remote_address.type == NA_LOOPBACK;
}

// ban kinh vong hut (do) o goc nhin hien tai: ong ngam phong to thi vong tren man hinh van giu nguyen co
static float AA_Radius( void )
{
	float r = AA_Clamp( cl_aimassist_radius->value, 0.5f, 20.0f );
	float fov = AA_Fov();
	if( fov < 90.0f )
	{
		// cung kich thuoc tren man hinh: tan(r') / tan(fov/2) = tan(r) / tan(45)
		float t = tanf( r * (float)M_PI / 180.0f ) * tanf( fov * 0.5f * (float)M_PI / 180.0f );
		r = atanf( t ) * 180.0f / (float)M_PI;
	}
	return r;
}

static bool AA_Allowed( void )
{
	if( !cl_aimassist || cl_aimassist->value == 0.0f )
		return false;
	if( gHUD.m_iIntermission || g_iUser1 || CL_IsDead( ))
		return false;
	return true;
}

// diem keo ve tren nguoi dich (goc nhin la tu tam diem than, dung = cao 72, ngoi = cao 36)
static Vector AA_AimPoint( cl_entity_t *ent )
{
	const bool ducked = ent->curstate.usehull == 1 || ( ent->curstate.maxs[2] > 0.0f && ent->curstate.maxs[2] < 30.0f );
	float z;
	switch( (int)cl_aimassist_target->value )
	{
	case 1:  z = ducked ? -4.0f : 0.0f; break;   // giua than
	case 2:  z = ducked ? 12.0f : 24.0f; break;  // dau
	default: z = ducked ? 3.0f : 12.0f; break;   // nguc
	}
	float gs = Giant_PlayerScale( ent->index, false );
	if( gs > 0.0f )
		z *= gs;
	return Vector( ent->origin ) + Vector( 0.0f, 0.0f, z );
}

static bool AA_Visible( const Vector &eye, const Vector &point )
{
	pmtrace_t tr;
	gEngfuncs.pEventAPI->EV_SetUpPlayerPrediction( false, true );
	gEngfuncs.pEventAPI->EV_PushPMStates();
	gEngfuncs.pEventAPI->EV_SetSolidPlayers( -1 );
	gEngfuncs.pEventAPI->EV_SetTraceHull( 2 );
	gEngfuncs.pEventAPI->EV_PlayerTrace( (float *)&eye, (float *)&point, PM_WORLD_ONLY, -1, &tr );
	gEngfuncs.pEventAPI->EV_PopPMStates();
	return tr.fraction >= 0.97f;
}

// tim dich gan tam nhat trong vong hut. Tra ve false neu khong co.
// errYaw / errPitch: goc can xoay de tam nam dung diem keo ve, bodyAng: nua be ngang cua nguoi dich (do)
static bool AA_FindTarget( const float *viewangles, float radius, float &errYaw, float &errPitch, float &bodyAng )
{
	cl_entity_t *local = gEngfuncs.GetLocalPlayer();
	if( !local )
		return false;

	const int localIdx = local->index;
	const int myTeam = g_PlayerExtraInfo[localIdx].teamnumber;
	if( myTeam != TEAM_TERRORIST && myTeam != TEAM_CT )
		return false;

	const bool ffa = CL_IsFreeForAll();
	const bool botOnly = cl_aimassist_botonly->value != 0.0f;
	const bool localServer = botOnly ? AA_LocalServer() : true;
	const float range = AA_Clamp( cl_aimassist_range->value, 1.0f, 500.0f ) * AA_UNITS_PER_METER;
	const Vector eye( v_origin );

	float best = radius;
	bool found = false;

	for( int i = 1; i <= gEngfuncs.GetMaxClients() && i <= MAX_PLAYERS; i++ )
	{
		if( i == localIdx )
			continue;

		cl_entity_t *ent = gEngfuncs.GetEntityByIndex( i );
		if( !ent || !ent->model || !ent->player )
			continue;
		if( ent->curstate.messagenum < local->curstate.messagenum )
			continue; // server khong gui nguoi nay trong khung hinh nay
		if( ent->curstate.effects & EF_NODRAW )
			continue;

		extra_player_info_t &info = g_PlayerExtraInfo[i];
		if( info.dead )
			continue;
		if( info.teamnumber != TEAM_TERRORIST && info.teamnumber != TEAM_CT )
			continue;
		if( !ffa && info.teamnumber == myTeam )
			continue; // dong doi
		if( !localServer && !CL_PlayerIsBot( i ))
			continue; // server nguoi khac: chi keo ve bot

		Vector point = AA_AimPoint( ent );
		Vector dir = point - eye;
		float dist = dir.Length();
		if( dist < 1.0f || dist > range )
			continue;

		float yaw = atan2f( dir.y, dir.x ) * 180.0f / (float)M_PI;
		float pitch = -atan2f( dir.z, sqrtf( dir.x * dir.x + dir.y * dir.y )) * 180.0f / (float)M_PI;
		float ey = AA_AngleDiff( yaw, viewangles[YAW] );
		float ep = pitch - viewangles[PITCH];
		float d = sqrtf( ey * ey + ep * ep );
		if( d >= best )
			continue;

		if( cl_aimassist_wall->value != 0.0f && !AA_Visible( eye, point ))
			continue;

		best = d;
		found = true;
		errYaw = ey;
		errPitch = ep;
		bodyAng = atanf( 16.0f / dist ) * 180.0f / (float)M_PI;
	}
	return found;
}

// goi trong IN_Move. relYaw / relPitch: goc vuot man hinh / chuot cua khung hinh nay (da nhan do nhay)
void AimAssist_Apply( float frametime, float *viewangles, float &relYaw, float &relPitch )
{
	const float now = gEngfuncs.GetClientTime();

	// dang lia tam: vuot man hinh / chuot, hoac goc nhin bi xoay boi con quay / phim mui ten
	bool moved = fabsf( relYaw ) + fabsf( relPitch ) > 0.0001f;
	if( g_bHaveLast )
	{
		if( fabsf( AA_AngleDiff( viewangles[YAW], g_flLastAngles[1] )) > 0.01f ||
			fabsf( viewangles[PITCH] - g_flLastAngles[0] ) > 0.01f )
			moved = true;
	}
	if( moved )
		g_flLastSwipe = now;

	if( AA_Allowed() && frametime > 0.0f && frametime < 0.25f )
	{
		bool active;
		switch( (int)cl_aimassist_mode->value )
		{
		case 1:  active = true; break;
		case 2:  active = AA_Zoomed(); break;
		default: active = now - g_flLastSwipe < AA_SWIPE_HOLD; break;
		}

		float ey = 0, ep = 0, body = 0;
		const float radius = AA_Radius();
		if( active && AA_FindTarget( viewangles, radius, ey, ep, body ))
		{
			const float d = sqrtf( ey * ey + ep * ep );

			// tam nam tren than: giam do nhay vuot de de bam theo
			if( d < body )
			{
				float slow = AA_Clamp( cl_aimassist_slow->value, 0.0f, 0.9f );
				relYaw *= 1.0f - slow;
				relPitch *= 1.0f - slow;
			}

			// keo nhe ve diem keo, cang gan cang keo manh (khong phu thuoc FPS)
			float strength = AA_Clamp( cl_aimassist_strength->value, 0.0f, 1.0f );
			if( strength > 0.0f )
			{
				float closeness = 1.0f - d / radius;      // 0 o mep vong, 1 o giua
				float k = strength * 8.0f * ( 0.4f + 0.6f * closeness );
				float frac = 1.0f - expf( -k * frametime );
				float stepYaw = ey * frac, stepPitch = ep * frac;

				// toc do keo toi da: 90 do / giay khi luc keo = 1
				float maxStep = strength * 90.0f * frametime;
				float step = sqrtf( stepYaw * stepYaw + stepPitch * stepPitch );
				if( step > maxStep && step > 0.0f )
				{
					stepYaw *= maxStep / step;
					stepPitch *= maxStep / step;
				}
				viewangles[YAW] += stepYaw;
				viewangles[PITCH] += stepPitch;
			}
		}
	}

	// goc sau lan nay (cong ca vuot man hinh), de lan sau biet goc co bi xoay boi thu khac khong
	g_flLastAngles[0] = viewangles[PITCH] + relPitch;
	g_flLastAngles[1] = viewangles[YAW] + relYaw;
	g_bHaveLast = true;
}

// ve vong hut (de chinh ban kinh)
void AimAssist_Draw( void )
{
	if( !AA_Allowed() || !cl_aimassist_show || cl_aimassist_show->value == 0.0f )
		return;

	// ban kinh tren man hinh: tan(r) / tan(fov / 2) * nua chieu rong
	float fov = AA_Fov();
	float r = AA_Radius() * (float)M_PI / 180.0f;
	float px = tanf( r ) / tanf( fov * 0.5f * (float)M_PI / 180.0f ) * ScreenWidth * 0.5f;
	if( px < 4.0f )
		return;

	const int cx = ScreenWidth / 2, cy = ScreenHeight / 2;
	const int seg = 64;
	for( int i = 0; i < seg; i++ )
	{
		float a = i * 2.0f * (float)M_PI / seg;
		int x = cx + (int)( cosf( a ) * px );
		int y = cy + (int)( sinf( a ) * px );
		FillRGBABlend( x - 1, y - 1, 3, 3, 255, 230, 120, 170 );
	}
}
