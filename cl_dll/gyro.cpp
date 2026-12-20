/*
gyro.cpp -- [gyro] ngam bang con quay hoi chuyen (nghieng / xoay dien thoai)

Cvar (chinh trong Cai dat nang cao -> Con quay):
  cl_gyro            1 = bat
  cl_gyro_mode       0 = luon bat, 1 = chi khi ngam (ong ngam / tam ruoi), 2 = khi giu nut +gyro
  cl_gyro_sens_x     do nhay ngang
  cl_gyro_sens_y     do nhay doc
  cl_gyro_ads        he so nhan do nhay khi dang ngam
  cl_gyro_yaw_axis   xoay ngang bang: 0 = xoay may (yaw), 1 = nghieng nhu vo lang (roll), 2 = ca hai
  cl_gyro_invert_x   dao truc ngang
  cl_gyro_invert_y   dao truc doc
  cl_gyro_deadzone   vung chet (do / giay), loc rung tay
  cl_gyro_smooth     lam muot 0 - 1
  cl_gyro_bias       do troi cua cam bien "x y z" (rad/s), ghi boi nut Hieu chinh / lenh gyro_calibrate

Lenh: +gyro / -gyro (nut giu), gyro_calibrate (dat may nam yen 2 giay)

Cam bien doc truc tiep qua SDL (gyro_sensor.h). Neu khong doc duoc nhung engine
co con quay rieng (gyro_available 1) thi client dieu khien cac cvar gyro_* cua engine.
Khi client tu doc cam bien thi tat con quay cua engine (gyro_enable 0) de khong bi cong hai lan.
*/

#include "hud.h"
#include "cl_util.h"
#include "gyro.h"
#include "iron_sight.h"
#include "gyro_sensor.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static cvar_t *cl_gyro, *cl_gyro_mode, *cl_gyro_sens_x, *cl_gyro_sens_y, *cl_gyro_ads;
static cvar_t *cl_gyro_yaw_axis, *cl_gyro_invert_x, *cl_gyro_invert_y, *cl_gyro_deadzone;
static cvar_t *cl_gyro_smooth, *cl_gyro_bias;

static gyroSensor_t g_gyro;
static bool  g_bHold = false;
static float g_flSmooth[3];
static bool  g_bWasActive = false;
static bool  g_bDrivingEngine = false;

// hieu chinh
static bool  g_bCalib = false;
static float g_flCalibEnd = 0.0f;
static double g_dCalibSum[3];
static int   g_iCalibCount = 0;

static void Gyro_HoldDown( void ) { g_bHold = true; }
static void Gyro_HoldUp( void ) { g_bHold = false; }

static void Gyro_Calibrate( void )
{
	g_bCalib = true;
	g_flCalibEnd = -1.0f; // dat khi co mau dau tien
	g_dCalibSum[0] = g_dCalibSum[1] = g_dCalibSum[2] = 0.0;
	g_iCalibCount = 0;
	gEngfuncs.Con_Printf( "gyro: dat may nam yen 2 giay...\n" );
}

void Gyro_Init( void )
{
	cl_gyro          = CVAR_CREATE( "cl_gyro", "0", FCVAR_ARCHIVE );
	cl_gyro_mode     = CVAR_CREATE( "cl_gyro_mode", "0", FCVAR_ARCHIVE );
	cl_gyro_sens_x   = CVAR_CREATE( "cl_gyro_sens_x", "1.5", FCVAR_ARCHIVE );
	cl_gyro_sens_y   = CVAR_CREATE( "cl_gyro_sens_y", "1.2", FCVAR_ARCHIVE );
	cl_gyro_ads      = CVAR_CREATE( "cl_gyro_ads", "0.6", FCVAR_ARCHIVE );
	cl_gyro_yaw_axis = CVAR_CREATE( "cl_gyro_yaw_axis", "0", FCVAR_ARCHIVE );
	cl_gyro_invert_x = CVAR_CREATE( "cl_gyro_invert_x", "0", FCVAR_ARCHIVE );
	cl_gyro_invert_y = CVAR_CREATE( "cl_gyro_invert_y", "0", FCVAR_ARCHIVE );
	cl_gyro_deadzone = CVAR_CREATE( "cl_gyro_deadzone", "0.5", FCVAR_ARCHIVE );
	cl_gyro_smooth   = CVAR_CREATE( "cl_gyro_smooth", "0.3", FCVAR_ARCHIVE );
	cl_gyro_bias     = CVAR_CREATE( "cl_gyro_bias", "0 0 0", FCVAR_ARCHIVE );

	gEngfuncs.pfnAddCommand( "+gyro", Gyro_HoldDown );
	gEngfuncs.pfnAddCommand( "-gyro", Gyro_HoldUp );
	gEngfuncs.pfnAddCommand( "gyro_calibrate", Gyro_Calibrate );
}

static float Gyro_Value( cvar_t *cv, float def )
{
	return cv ? cv->value : def;
}

// dang ngam: ong ngam that (fov nho) hoac tam ruoi
static bool Gyro_Zoomed( void )
{
	return ( gHUD.m_iFOV > 0 && gHUD.m_iFOV < 90 ) || IronSight_GetFrac() > 0.5f;
}

static bool Gyro_WantActive( void )
{
	if( !cl_gyro || cl_gyro->value == 0.0f )
		return false;
	if( gHUD.m_iIntermission )
		return false;

	switch( (int)Gyro_Value( cl_gyro_mode, 0 ))
	{
	case 1: return Gyro_Zoomed();
	case 2: return g_bHold;
	default: return true;
	}
}

static float Gyro_Mul( void )
{
	return Gyro_Zoomed() ? Gyro_Value( cl_gyro_ads, 0.6f ) : 1.0f;
}

static void Gyro_SetEngineCvar( const char *name, float v )
{
	// gEngfuncs.pfnGetCvarPointer tra NULL khi engine cu khong co cvar nay
	cvar_t *cv = gEngfuncs.pfnGetCvarPointer( name );
	if( cv && fabsf( cv->value - v ) > 0.0001f )
	{
		char buf[32];
		snprintf( buf, sizeof( buf ), "%g", v );
		gEngfuncs.Cvar_Set( name, buf );
	}
}

// khong doc duoc cam bien: dung con quay cua engine (khong co lam muot / hieu chinh)
static void Gyro_DriveEngine( bool active )
{
	cvar_t *avail = gEngfuncs.pfnGetCvarPointer( "gyro_available" );
	if( !avail || avail->value == 0.0f )
		return;

	if( !active )
	{
		if( g_bDrivingEngine )
		{
			Gyro_SetEngineCvar( "gyro_enable", 0 );
			g_bDrivingEngine = false;
		}
		return;
	}

	g_bDrivingEngine = true;
	float mul = Gyro_Mul();
	float sx = Gyro_Value( cl_gyro_sens_x, 1.5f ) * mul * ( Gyro_Value( cl_gyro_invert_x, 0 ) != 0 ? -1.0f : 1.0f );
	float sy = Gyro_Value( cl_gyro_sens_y, 1.2f ) * mul * ( Gyro_Value( cl_gyro_invert_y, 0 ) != 0 ? -1.0f : 1.0f );
	int axis = (int)Gyro_Value( cl_gyro_yaw_axis, 0 );
	float dz = Gyro_Value( cl_gyro_deadzone, 0.5f );

	// engine nhan them do nhay chuot (sensitivity) cho goc tu con quay: chia lai
	float sens = gHUD.GetSensitivity() != 0 ? gHUD.GetSensitivity() : ( sensitivity ? sensitivity->value : 1.0f );
	if( sens > 0.01f )
	{
		sx /= sens;
		sy /= sens;
	}

	Gyro_SetEngineCvar( "gyro_yaw", axis == 1 ? 0.0f : sx );
	Gyro_SetEngineCvar( "gyro_roll", axis == 0 ? 0.0f : sx );
	Gyro_SetEngineCvar( "gyro_pitch", sy );
	Gyro_SetEngineCvar( "gyro_pitch_deadzone", dz );
	Gyro_SetEngineCvar( "gyro_yaw_deadzone", dz );
	Gyro_SetEngineCvar( "gyro_roll_deadzone", dz );
	Gyro_SetEngineCvar( "gyro_enable", 1 );
}

// goi trong CL_CreateMove (input.cpp) sau CL_AdjustAngles
void Gyro_AdjustAngles( float frametime, float *viewangles )
{
	if( !cl_gyro )
		return;

	const bool on = cl_gyro->value != 0.0f;
	const bool active = Gyro_WantActive();
	const float now = gEngfuncs.GetClientTime();

	if( on || g_bCalib )
		GyroSensor_TryOpen( g_gyro, now );

	if( !g_gyro.sensor )
	{
		Gyro_DriveEngine( active );
		g_bCalib = false;
		return;
	}

	// client tu doc cam bien: tat con quay cua engine de khong bi cong hai lan
	if( on )
		Gyro_SetEngineCvar( "gyro_enable", 0 );

	float bias[3] = { 0, 0, 0 };
	if( cl_gyro_bias && cl_gyro_bias->string )
		sscanf( cl_gyro_bias->string, "%f %f %f", &bias[0], &bias[1], &bias[2] );

	float rate[3], raw[3];
	if( !GyroSensor_Read( g_gyro, rate, bias, raw ))
		return;

	if( g_bCalib )
	{
		if( g_flCalibEnd < 0.0f || now < g_flCalibEnd - 10.0f )
			g_flCalibEnd = now + 2.0f;
		g_dCalibSum[0] += raw[0];
		g_dCalibSum[1] += raw[1];
		g_dCalibSum[2] += raw[2];
		g_iCalibCount++;
		if( now >= g_flCalibEnd && g_iCalibCount > 10 )
		{
			char buf[96];
			snprintf( buf, sizeof( buf ), "%.5f %.5f %.5f", g_dCalibSum[0] / g_iCalibCount,
				g_dCalibSum[1] / g_iCalibCount, g_dCalibSum[2] / g_iCalibCount );
			gEngfuncs.Cvar_Set( "cl_gyro_bias", buf );
			gEngfuncs.Con_Printf( "gyro: da hieu chinh (%s)\n", buf );
			g_bCalib = false;
		}
		return; // khong xoay goc nhin khi dang hieu chinh
	}

	if( !active || frametime <= 0.0f || frametime > 0.25f )
	{
		g_flSmooth[0] = g_flSmooth[1] = g_flSmooth[2] = 0.0f;
		g_bWasActive = false;
		return;
	}

	// vung chet
	float dz = Gyro_Value( cl_gyro_deadzone, 0.5f );
	for( int i = 0; i < 3; i++ )
	{
		if( fabsf( rate[i] ) < dz )
			rate[i] = 0.0f;
	}

	// lam muot (loc mu, khong phu thuoc FPS): 1 = tre khoang 0.1 giay
	float sm = Gyro_Value( cl_gyro_smooth, 0.3f );
	if( sm < 0.0f ) sm = 0.0f;
	if( sm > 1.0f ) sm = 1.0f;
	if( sm > 0.001f && g_bWasActive )
	{
		float a = expf( -frametime / ( sm * 0.1f ));
		for( int i = 0; i < 3; i++ )
		{
			g_flSmooth[i] = rate[i] + ( g_flSmooth[i] - rate[i] ) * a;
			rate[i] = g_flSmooth[i];
		}
	}
	else
	{
		g_flSmooth[0] = rate[0];
		g_flSmooth[1] = rate[1];
		g_flSmooth[2] = rate[2];
	}
	g_bWasActive = true;

	int axis = (int)Gyro_Value( cl_gyro_yaw_axis, 0 );
	float yawRate = 0.0f;
	if( axis != 1 ) yawRate += rate[1];
	if( axis != 0 ) yawRate += rate[2];

	float mul = Gyro_Mul();
	float sx = Gyro_Value( cl_gyro_sens_x, 1.5f ) * mul * ( Gyro_Value( cl_gyro_invert_x, 0 ) != 0 ? -1.0f : 1.0f );
	float sy = Gyro_Value( cl_gyro_sens_y, 1.2f ) * mul * ( Gyro_Value( cl_gyro_invert_y, 0 ) != 0 ? -1.0f : 1.0f );

	viewangles[0] -= sy * rate[0] * frametime;
	viewangles[1]   += sx * yawRate * frametime;

	// gioi han ngang dau / cui dau nhu IN_Move
	if( viewangles[0] > 89.0f ) viewangles[0] = 89.0f;
	if( viewangles[0] < -89.0f ) viewangles[0] = -89.0f;
}
