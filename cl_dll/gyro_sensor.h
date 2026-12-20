/*
gyro_sensor.h -- [gyro] doc cam bien con quay (gyroscope) cua dien thoai qua SDL

Engine Xash3D tren Android chay bang SDL2 (ban moi co the la SDL3). Thu vien SDL
da nam san trong tien trinh, nen client chi can tim ham cua no (dlsym) roi mo
cam bien con quay. Khong can link them thu vien nao.

Toc do xoay tra ve theo do / giay, da doi sang truc cua man hinh ngang:
  out[0] = ngang len / cui xuong (pitch)
  out[1] = xoay trai / phai     (yaw)
  out[2] = nghieng nhu vo lang  (roll)
Cach doi truc giong engine (engine/client/input/in_gyro.c).
*/
#pragma once

#include <string.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#endif

#define GYRO_SDL_INIT_SENSOR 0x00008000u
#define GYRO_SDL_SENSOR_GYRO 2
#define GYRO_SDL_LANDSCAPE_FLIPPED 2

struct gyroSensor_t
{
	int sdl; // 0 = chua tim thay, 2 = SDL2, 3 = SDL3
	void *sensor;
	bool tried;
	int tries;
	float nextTry;

	// SDL2
	int ( *InitSubSystem2 )( unsigned int );
	int ( *NumSensors )( void );
	int ( *SensorGetDeviceType )( int );
	void *( *SensorOpen )( int );
	int ( *SensorGetData )( void *, float *, int );
	int ( *GetDisplayOrientation )( int );

	// SDL3
	bool ( *InitSubSystem3 )( unsigned int );
	unsigned int *( *GetSensors )( int * );
	int ( *GetSensorTypeForID )( unsigned int );
	void *( *OpenSensor )( unsigned int );
	bool ( *GetSensorData )( void *, float *, int );
	unsigned int ( *GetPrimaryDisplay )( void );
	int ( *GetCurrentDisplayOrientation )( unsigned int );
	void ( *SDLFree )( void * );
};

static void *GyroSDL_Sym( void *lib, const char *name )
{
#ifdef _WIN32
	return lib ? (void *)GetProcAddress( (HMODULE)lib, name ) : NULL;
#else
	return dlsym( lib ? lib : RTLD_DEFAULT, name );
#endif
}

static void *GyroSDL_FindLib( const char *probe )
{
#ifdef _WIN32
	static const char *names[] = { "SDL2.dll", "SDL3.dll" };
	for( size_t i = 0; i < sizeof( names ) / sizeof( names[0] ); i++ )
	{
		HMODULE h = GetModuleHandleA( names[i] );
		if( h && GetProcAddress( h, probe ))
			return (void *)h;
	}
	return NULL;
#else
	// thu vien da nap san trong tien trinh
	if( dlsym( RTLD_DEFAULT, probe ))
		return NULL; // NULL = RTLD_DEFAULT
	static const char *names[] = { "libSDL2.so", "libSDL2-2.0.so.0", "libSDL3.so", "libSDL3.so.0" };
	for( size_t i = 0; i < sizeof( names ) / sizeof( names[0] ); i++ )
	{
		void *h = dlopen( names[i], RTLD_NOW | RTLD_NOLOAD );
		if( !h ) h = dlopen( names[i], RTLD_NOW );
		if( h && dlsym( h, probe ))
			return h;
	}
	return (void *)-1;
#endif
}

#define GYRO_SYM( lib, field, name ) *(void **)&s.field = GyroSDL_Sym( lib, name )

// mo cam bien; tra ve true neu da co cam bien con quay
static bool GyroSensor_Open( gyroSensor_t &s )
{
	if( s.sensor )
		return true;

	if( !s.sdl )
	{
		void *lib = GyroSDL_FindLib( "SDL_SensorOpen" );
#ifndef _WIN32
		if( lib != (void *)-1 )
#else
		if( lib )
#endif
		{
			GYRO_SYM( lib, InitSubSystem2, "SDL_InitSubSystem" );
			GYRO_SYM( lib, NumSensors, "SDL_NumSensors" );
			GYRO_SYM( lib, SensorGetDeviceType, "SDL_SensorGetDeviceType" );
			GYRO_SYM( lib, SensorOpen, "SDL_SensorOpen" );
			GYRO_SYM( lib, SensorGetData, "SDL_SensorGetData" );
			GYRO_SYM( lib, GetDisplayOrientation, "SDL_GetDisplayOrientation" );
			if( s.InitSubSystem2 && s.NumSensors && s.SensorGetDeviceType && s.SensorOpen && s.SensorGetData )
				s.sdl = 2;
		}

		if( !s.sdl )
		{
			lib = GyroSDL_FindLib( "SDL_OpenSensor" );
#ifndef _WIN32
			if( lib != (void *)-1 )
#else
			if( lib )
#endif
			{
				GYRO_SYM( lib, InitSubSystem3, "SDL_InitSubSystem" );
				GYRO_SYM( lib, GetSensors, "SDL_GetSensors" );
				GYRO_SYM( lib, GetSensorTypeForID, "SDL_GetSensorTypeForID" );
				GYRO_SYM( lib, OpenSensor, "SDL_OpenSensor" );
				GYRO_SYM( lib, GetSensorData, "SDL_GetSensorData" );
				GYRO_SYM( lib, GetPrimaryDisplay, "SDL_GetPrimaryDisplay" );
				GYRO_SYM( lib, GetCurrentDisplayOrientation, "SDL_GetCurrentDisplayOrientation" );
				GYRO_SYM( lib, SDLFree, "SDL_free" );
				if( s.InitSubSystem3 && s.GetSensors && s.GetSensorTypeForID && s.OpenSensor && s.GetSensorData )
					s.sdl = 3;
			}
		}

		if( !s.sdl )
			return false;
	}

	if( s.sdl == 2 )
	{
		// engine moi da bat san he thong cam bien; goi them chi tang bo dem
		if( s.InitSubSystem2( GYRO_SDL_INIT_SENSOR ) != 0 )
			return false;
		int n = s.NumSensors();
		for( int i = 0; i < n && !s.sensor; i++ )
		{
			if( s.SensorGetDeviceType( i ) == GYRO_SDL_SENSOR_GYRO )
				s.sensor = s.SensorOpen( i );
		}
	}
	else
	{
		if( !s.InitSubSystem3( GYRO_SDL_INIT_SENSOR ))
			return false;
		int n = 0;
		unsigned int *ids = s.GetSensors( &n );
		for( int i = 0; ids && i < n && !s.sensor; i++ )
		{
			if( s.GetSensorTypeForID( ids[i] ) == GYRO_SDL_SENSOR_GYRO )
				s.sensor = s.OpenSensor( ids[i] );
		}
		if( ids && s.SDLFree )
			s.SDLFree( ids );
	}
	return s.sensor != NULL;
}

// thu mo lai moi 3 giay, toi da 5 lan (now = thoi gian hien tai, giay)
static bool GyroSensor_TryOpen( gyroSensor_t &s, float now )
{
	if( s.sensor )
		return true;
	if( s.tries >= 5 )
		return false;
	if( s.tried && now < s.nextTry && now >= s.nextTry - 10.0f )
		return false;
	s.tried = true;
	s.tries++;
	s.nextTry = now + 3.0f;
	return GyroSensor_Open( s );
}

// toc do xoay (do / giay) theo truc man hinh ngang; bias = do troi da do (rad/s, truc cua may)
static bool GyroSensor_Read( gyroSensor_t &s, float out[3], const float *bias, float *raw )
{
	float d[3] = { 0, 0, 0 };
	if( !s.sensor )
		return false;

	bool ok = ( s.sdl == 2 ) ? s.SensorGetData( s.sensor, d, 3 ) == 0 : s.GetSensorData( s.sensor, d, 3 );
	if( !ok )
		return false;

	if( raw )
	{
		raw[0] = d[0];
		raw[1] = d[1];
		raw[2] = d[2];
	}
	if( bias )
	{
		d[0] -= bias[0];
		d[1] -= bias[1];
		d[2] -= bias[2];
	}

	const float r2d = 57.29577951f;
	float o = 1.0f;
	int orient = 0;
	if( s.sdl == 2 && s.GetDisplayOrientation )
		orient = s.GetDisplayOrientation( 0 );
	else if( s.sdl == 3 && s.GetCurrentDisplayOrientation && s.GetPrimaryDisplay )
		orient = s.GetCurrentDisplayOrientation( s.GetPrimaryDisplay( ));
	if( orient == GYRO_SDL_LANDSCAPE_FLIPPED )
		o = -1.0f;

#if defined( __ANDROID__ ) || defined( __APPLE__ )
	// man hinh ngang: truc Y cua may thanh pitch, truc X thanh yaw
	out[0] = -o * d[1] * r2d;
	out[1] = o * d[0] * r2d;
	out[2] = o * d[2] * r2d;
#else
	out[0] = o * d[0] * r2d;
	out[1] = o * d[1] * r2d;
	out[2] = o * d[2] * r2d;
#endif
	return true;
}
