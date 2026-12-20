/*
iron_sight.cpp - ngam tam ruoi (iron sight / ADS) cho moi sung

  +ads / -ads        giu de ngam (nut NGAM tren touch, hoac bind phim)
  ads_toggle         bam 1 lan = ngam, bam lan nua = thoi
  ads_tune           bat / tat che do chinh tay (hien cham do giua man hinh
                     va cac nut chinh tren touch). Tat che do chinh = tu luu.
  ads_axis [ten]     chon truc dang chinh: x y z pitch yaw roll fov
  ads_plus/ads_minus tang / giam truc dang chon 1 buoc
  ads_step           doi buoc chinh 0.05 / 0.1 / 0.25 / 0.5 / 1
  ads_auto           tu can lai sung dang cam theo dau nong
  ads_reset          dua sung dang cam ve 0
  ads_set x y z pitch yaw roll fov   dat thang so cho sung dang cam
  ads_save           ghi file <gamedir>/ads_sights.txt
  ads_reload         doc lai file
  ads_list           in thong so moi sung ra console

  File ads_sights.txt: moi dong 1 sung
    v_ak47  x y z pitch yaw roll fov
  x = tien/lui, y = phai/trai, z = len/xuong (don vi game),
  pitch/yaw/roll = goc xoay (do), fov = do phong to khi ngam (0 = dung cl_ads_fov).
  Sung cam tay trai (cl_righthand 0) duoc luu rieng voi duoi _L.
*/

#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include "hud.h"
#include "cl_util.h"
#include "cvardef.h"
#include "const.h"
#include "entity_state.h"
#include "cl_entity.h"
#include "ref_params.h"
#include "com_model.h"
#include "iron_sight.h"

#define ADS_MAX_ENTRIES 96
#define ADS_NUM_VALUES  7

enum { ADS_X = 0, ADS_Y, ADS_Z, ADS_PITCH, ADS_YAW, ADS_ROLL, ADS_FOV };

static const char *g_szAxisName[ADS_NUM_VALUES] = { "x", "y", "z", "pitch", "yaw", "roll", "fov" };
static const char *g_szAxisDesc[ADS_NUM_VALUES] =
{
	"X  tien / lui",
	"Y  phai / trai",
	"Z  len / xuong",
	"PITCH  ngoc len / chuc xuong",
	"YAW  quay trai / phai",
	"ROLL  nghieng",
	"FOV  do phong to"
};
static const float g_flSteps[] = { 0.05f, 0.1f, 0.25f, 0.5f, 1.0f };
#define ADS_NUM_STEPS ( sizeof( g_flSteps ) / sizeof( g_flSteps[0] ))

struct ads_entry_t
{
	char  name[64];
	float v[ADS_NUM_VALUES];
	bool  saved;     // co trong file
	bool  dirty;     // da chinh tay / tu can, chua luu
	int   autoFrames;// dem frame tu can (-1 = khong tu can)
};

static ads_entry_t g_entries[ADS_MAX_ENTRIES];
static int   g_iNumEntries = 0;

static cvar_t *cl_ads_time;
static cvar_t *cl_ads_fov;
static cvar_t *cl_ads_sens;
static cvar_t *cl_ads_sway;
static cvar_t *cl_ads_toggle;
static cvar_t *cl_ads_auto;
static cvar_t *cl_ads_auto_h;
static cvar_t *cl_ads_hidecross;
static cvar_t *cl_ads_scope;
static cvar_t *cl_ads_none;

static bool  g_bWantAds = false;   // nguoi choi dang giu / bat ngam
static bool  g_bForwardAttack2 = false;
static bool  g_bTune = false;
static int   g_iAxis = 0;
static int   g_iStep = 1;
static float g_flFrac = 0.0f;      // 0 = ban hong, 1 = ngam het
static float g_flLastViewTime = -1.0f;
static bool  g_bWeHidCrosshair = false;
static char  g_szCurKey[72] = "";  // khoa cua sung dang cam (v_ak47 / v_ak47_L)
static char  g_szCurModel[64] = "";// ten model (v_ak47)

//=============================================================
// helpers
//=============================================================
static void ADS_ModelBaseName( const char *path, char *out, size_t outsize )
{
	const char *p = strrchr( path, '/' );
	p = p ? p + 1 : path;
	strncpy( out, p, outsize - 1 );
	out[outsize - 1] = 0;
	char *dot = strrchr( out, '.' );
	if( dot ) *dot = 0;
}

static bool ADS_InList( const char *name, cvar_t *list )
{
	if( !list || !list->string || !name[0] )
		return false;

	char buf[512];
	strncpy( buf, list->string, sizeof( buf ) - 1 );
	buf[sizeof( buf ) - 1] = 0;

	for( char *tok = strtok( buf, " ,;" ); tok; tok = strtok( NULL, " ,;" ))
	{
		if( !stricmp( tok, name ))
			return true;
	}
	return false;
}

static ads_entry_t *ADS_Find( const char *key, bool create )
{
	if( !key[0] )
		return NULL;

	for( int i = 0; i < g_iNumEntries; i++ )
	{
		if( !stricmp( g_entries[i].name, key ))
			return &g_entries[i];
	}

	if( !create || g_iNumEntries >= ADS_MAX_ENTRIES )
		return NULL;

	ads_entry_t *e = &g_entries[g_iNumEntries++];
	memset( e, 0, sizeof( *e ));
	strncpy( e->name, key, sizeof( e->name ) - 1 );
	e->autoFrames = 0; // chua co trong file -> tu can lan dau
	return e;
}

static ads_entry_t *ADS_Current( bool create )
{
	return ADS_Find( g_szCurKey, create );
}

static float ADS_Smooth( float t )
{
	return t * t * ( 3.0f - 2.0f * t );
}

static const char *ADS_FilePath( void )
{
	static char path[256];
	const char *gamedir = gEngfuncs.pfnGetGameDirectory();
	snprintf( path, sizeof( path ), "%s/ads_sights.txt", ( gamedir && gamedir[0] ) ? gamedir : "cstrike" );
	return path;
}

//=============================================================
// file
//=============================================================
static void ADS_Load( void )
{
	g_iNumEntries = 0;

	// engine dat thu muc hien hanh = thu muc goc cua game, nen duong dan tuong doi dung duoc
	FILE *f = fopen( ADS_FilePath(), "r" );
	if( !f )
	{
		gEngfuncs.Con_Printf( "ads: chua co %s (se tao khi ads_save)\n", ADS_FilePath());
		return;
	}

	char line[256];
	int count = 0;
	while( fgets( line, sizeof( line ), f ))
	{
		char *s = line;
		while( *s == ' ' || *s == '\t' ) s++;
		if( !*s || *s == '\n' || *s == '\r' || *s == '/' || *s == '#' )
			continue;

		char name[64];
		float v[ADS_NUM_VALUES] = { 0 };
		int n = sscanf( s, "%63s %f %f %f %f %f %f %f", name, &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6] );
		if( n < 4 )
			continue;

		ads_entry_t *e = ADS_Find( name, true );
		if( !e )
			break;

		memcpy( e->v, v, sizeof( v ));
		e->saved = true;
		e->dirty = false;
		e->autoFrames = -1;
		count++;
	}
	fclose( f );

	gEngfuncs.Con_Printf( "ads: doc %d sung tu %s\n", count, ADS_FilePath());
}

static bool ADS_Save( void )
{
	FILE *f = fopen( ADS_FilePath(), "w" );
	if( !f )
	{
		gEngfuncs.Con_Printf( "ads: KHONG ghi duoc %s\n", ADS_FilePath());
		return false;
	}

	fprintf( f, "// Ngam tam ruoi - moi dong 1 sung (tao boi ads_save)\n" );
	fprintf( f, "// model  x(tien/lui)  y(phai/trai)  z(len/xuong)  pitch  yaw  roll  fov(0 = cl_ads_fov)\n" );

	int count = 0;
	for( int i = 0; i < g_iNumEntries; i++ )
	{
		ads_entry_t *e = &g_entries[i];
		if( !e->saved && !e->dirty )
			continue;

		fprintf( f, "%-16s %7.2f %7.2f %7.2f %7.2f %7.2f %7.2f %5.1f\n", e->name,
			e->v[0], e->v[1], e->v[2], e->v[3], e->v[4], e->v[5], e->v[6] );
		e->saved = true;
		e->dirty = false;
		count++;
	}
	fclose( f );

	gEngfuncs.Con_Printf( "ads: da luu %d sung vao %s\n", count, ADS_FilePath());
	return true;
}

//=============================================================
// commands
//=============================================================
static void ADS_Down( void )
{
	if( ADS_InList( g_szCurModel, cl_ads_scope ))
	{
		// sung ban tia: giu ong ngam cu
		gEngfuncs.pfnClientCmd( "+attack2\n" );
		g_bForwardAttack2 = true;
		return;
	}

	if( cl_ads_toggle && cl_ads_toggle->value )
		g_bWantAds = !g_bWantAds;
	else
		g_bWantAds = true;
}

static void ADS_Up( void )
{
	if( g_bForwardAttack2 )
	{
		gEngfuncs.pfnClientCmd( "-attack2\n" );
		g_bForwardAttack2 = false;
		return;
	}

	if( !cl_ads_toggle || !cl_ads_toggle->value )
		g_bWantAds = false;
}

static void ADS_Toggle( void )
{
	if( ADS_InList( g_szCurModel, cl_ads_scope ))
	{
		gEngfuncs.pfnClientCmd( "+attack2;wait;-attack2\n" );
		return;
	}
	g_bWantAds = !g_bWantAds;
}

static void ADS_PrintCurrent( void )
{
	ads_entry_t *e = ADS_Current( false );
	if( !e )
	{
		gEngfuncs.Con_Printf( "ads: chua cam sung nao\n" );
		return;
	}
	gEngfuncs.Con_Printf( "ads: %s  x %.2f  y %.2f  z %.2f  pitch %.2f  yaw %.2f  roll %.2f  fov %.1f%s\n",
		e->name, e->v[0], e->v[1], e->v[2], e->v[3], e->v[4], e->v[5], e->v[6],
		e->dirty ? "  (chua luu)" : "" );
}

static void ADS_Tune( void )
{
	bool on = !g_bTune;
	if( gEngfuncs.Cmd_Argc() > 1 )
		on = atoi( gEngfuncs.Cmd_Argv( 1 )) != 0;

	if( on == g_bTune )
		return;

	g_bTune = on;

	if( on )
	{
		gEngfuncs.pfnClientCmd( "exec touch/ads/ads_tune_on.cfg\n" );
		gEngfuncs.Con_Printf( "ads: CHE DO CHINH. Chinh cho dau ruoi cham dung cham do roi bam LUU.\n" );
		ADS_PrintCurrent();
	}
	else
	{
		gEngfuncs.pfnClientCmd( "exec touch/ads/ads_tune_off.cfg\n" );
		ADS_Save();
	}
}

static void ADS_Axis( void )
{
	if( gEngfuncs.Cmd_Argc() > 1 )
	{
		const char *a = gEngfuncs.Cmd_Argv( 1 );
		for( int i = 0; i < ADS_NUM_VALUES; i++ )
		{
			if( !stricmp( a, g_szAxisName[i] ))
			{
				g_iAxis = i;
				return;
			}
		}
		g_iAxis = atoi( a ) % ADS_NUM_VALUES;
		return;
	}
	g_iAxis = ( g_iAxis + 1 ) % ADS_NUM_VALUES;
}

static void ADS_Adjust( float dir )
{
	ads_entry_t *e = ADS_Current( true );
	if( !e )
	{
		gEngfuncs.Con_Printf( "ads: chua cam sung nao\n" );
		return;
	}

	float step = g_flSteps[g_iStep];
	if( g_iAxis == ADS_FOV )
	{
		step *= 10.0f;
		if( e->v[ADS_FOV] <= 0.0f )
			e->v[ADS_FOV] = cl_ads_fov ? cl_ads_fov->value : 70.0f;
	}

	e->v[g_iAxis] += step * dir;
	if( g_iAxis == ADS_FOV )
		e->v[ADS_FOV] = fmaxf( 10.0f, fminf( 120.0f, e->v[ADS_FOV] ));

	e->dirty = true;
	e->autoFrames = -1; // da chinh tay thi khong tu can nua
}

static void ADS_Plus( void )  { ADS_Adjust( 1.0f ); }
static void ADS_Minus( void ) { ADS_Adjust( -1.0f ); }

static void ADS_Step( void )
{
	g_iStep = ( g_iStep + 1 ) % ADS_NUM_STEPS;
	gEngfuncs.Con_Printf( "ads: buoc chinh %.2f\n", g_flSteps[g_iStep] );
}

static void ADS_Auto( void )
{
	ads_entry_t *e = ADS_Current( true );
	if( !e )
		return;
	e->autoFrames = 0;
	e->dirty = true;
	gEngfuncs.Con_Printf( "ads: dang tu can %s theo dau nong...\n", e->name );
}

static void ADS_Reset( void )
{
	ads_entry_t *e = ADS_Current( true );
	if( !e )
		return;
	memset( e->v, 0, sizeof( e->v ));
	e->dirty = true;
	e->autoFrames = -1;
	ADS_PrintCurrent();
}

static void ADS_Set( void )
{
	ads_entry_t *e = ADS_Current( true );
	if( !e )
	{
		gEngfuncs.Con_Printf( "ads: chua cam sung nao\n" );
		return;
	}
	if( gEngfuncs.Cmd_Argc() < 2 )
	{
		gEngfuncs.Con_Printf( "usage: ads_set x y z [pitch yaw roll fov]\n" );
		return;
	}
	for( int i = 0; i < ADS_NUM_VALUES && i + 1 < gEngfuncs.Cmd_Argc(); i++ )
		e->v[i] = atof( gEngfuncs.Cmd_Argv( i + 1 ));
	e->dirty = true;
	e->autoFrames = -1;
	ADS_PrintCurrent();
}

static void ADS_SaveCmd( void )   { ADS_Save(); }
static void ADS_ReloadCmd( void ) { ADS_Load(); }

static void ADS_List( void )
{
	for( int i = 0; i < g_iNumEntries; i++ )
	{
		ads_entry_t *e = &g_entries[i];
		gEngfuncs.Con_Printf( "%-16s %7.2f %7.2f %7.2f %7.2f %7.2f %7.2f %5.1f %s\n", e->name,
			e->v[0], e->v[1], e->v[2], e->v[3], e->v[4], e->v[5], e->v[6],
			e->dirty ? "(chua luu)" : ( e->saved ? "" : "(tu can)" ));
	}
	gEngfuncs.Con_Printf( "file: %s\n", ADS_FilePath());
}

//=============================================================
// public
//=============================================================
void IronSight_Init( void )
{
	cl_ads_time      = gEngfuncs.pfnRegisterVariable( "cl_ads_time", "0.15", FCVAR_ARCHIVE );
	cl_ads_fov       = gEngfuncs.pfnRegisterVariable( "cl_ads_fov", "70", FCVAR_ARCHIVE );
	cl_ads_sens      = gEngfuncs.pfnRegisterVariable( "cl_ads_sens", "0.75", FCVAR_ARCHIVE );
	cl_ads_sway      = gEngfuncs.pfnRegisterVariable( "cl_ads_sway", "0.25", FCVAR_ARCHIVE );
	cl_ads_toggle    = gEngfuncs.pfnRegisterVariable( "cl_ads_toggle", "0", FCVAR_ARCHIVE );
	cl_ads_auto      = gEngfuncs.pfnRegisterVariable( "cl_ads_auto", "1", FCVAR_ARCHIVE );
	cl_ads_auto_h    = gEngfuncs.pfnRegisterVariable( "cl_ads_auto_h", "1.6", FCVAR_ARCHIVE );
	cl_ads_hidecross = gEngfuncs.pfnRegisterVariable( "cl_ads_hidecross", "1", FCVAR_ARCHIVE );
	cl_ads_scope     = gEngfuncs.pfnRegisterVariable( "cl_ads_scope", "v_awp v_scout v_g3sg1 v_sg550", FCVAR_ARCHIVE );
	cl_ads_none      = gEngfuncs.pfnRegisterVariable( "cl_ads_none", "v_knife v_hegrenade v_flashbang v_smokegrenade v_c4", FCVAR_ARCHIVE );

	gEngfuncs.pfnAddCommand( "+ads", ADS_Down );
	gEngfuncs.pfnAddCommand( "-ads", ADS_Up );
	gEngfuncs.pfnAddCommand( "ads_toggle", ADS_Toggle );
	gEngfuncs.pfnAddCommand( "ads_tune", ADS_Tune );
	gEngfuncs.pfnAddCommand( "ads_axis", ADS_Axis );
	gEngfuncs.pfnAddCommand( "ads_plus", ADS_Plus );
	gEngfuncs.pfnAddCommand( "ads_minus", ADS_Minus );
	gEngfuncs.pfnAddCommand( "ads_step", ADS_Step );
	gEngfuncs.pfnAddCommand( "ads_auto", ADS_Auto );
	gEngfuncs.pfnAddCommand( "ads_reset", ADS_Reset );
	gEngfuncs.pfnAddCommand( "ads_set", ADS_Set );
	gEngfuncs.pfnAddCommand( "ads_save", ADS_SaveCmd );
	gEngfuncs.pfnAddCommand( "ads_reload", ADS_ReloadCmd );
	gEngfuncs.pfnAddCommand( "ads_list", ADS_List );
	gEngfuncs.pfnAddCommand( "ads_print", ADS_PrintCurrent );

	ADS_Load();
}

// goi trong V_CalcNormalRefdef ngay sau V_CalcViewModelMotion
// ofs = forward, right, up ; ang = pitch, yaw, roll (cong vao model tay sung)
void IronSight_ViewModel( struct ref_params_s *pparams, struct cl_entity_s *view, float *ofs, float *ang )
{
	const float dt = pparams->frametime;

	g_flLastViewTime = pparams->time;

	// sung dang cam
	if( view && view->model && view->model->name[0] )
	{
		ADS_ModelBaseName( view->model->name, g_szCurModel, sizeof( g_szCurModel ));
		bool right = !gHUD.cl_righthand || gHUD.cl_righthand->value != 0.0f;
		snprintf( g_szCurKey, sizeof( g_szCurKey ), right ? "%s" : "%s_L", g_szCurModel );
	}
	else
	{
		g_szCurModel[0] = g_szCurKey[0] = 0;
	}

	if( dt <= 0.0f ) // pause: V_CalcViewModelMotion giu gia tri cu (da co phan ngam)
		return;

	bool allowed = g_szCurModel[0] && pparams->health > 0
		&& !ADS_InList( g_szCurModel, cl_ads_scope ) && !ADS_InList( g_szCurModel, cl_ads_none );

	if( !allowed && !g_bTune )
		g_bWantAds = false;

	bool want = allowed && ( g_bWantAds || g_bTune );

	float speed = ( cl_ads_time && cl_ads_time->value > 0.001f ) ? dt / cl_ads_time->value : 1.0f;
	g_flFrac += want ? speed : -speed;
	g_flFrac = fmaxf( 0.0f, fminf( 1.0f, g_flFrac ));

	if( g_flFrac <= 0.0f )
		return;

	ads_entry_t *e = ADS_Current( true );
	if( !e )
		return;

	// ---- tu can lan dau: dua dau nong (attachment 0) vao giua man hinh ----
	if( e->autoFrames >= 0 && cl_ads_auto && cl_ads_auto->value && g_flFrac >= 1.0f )
	{
		e->autoFrames++;

		if( e->autoFrames > 6 ) // doi vai frame cho attachment cap nhat
		{
			vec3_t d;
			VectorSubtract( view->attachment[0], pparams->vieworg, d );

			float f = DotProduct( d, pparams->forward );
			float r = DotProduct( d, pparams->right );
			float u = DotProduct( d, pparams->up );
			float h = cl_ads_auto_h ? cl_ads_auto_h->value : 1.6f;

			if( f > 2.0f && f < 100.0f ) // attachment hop le
			{
				e->v[ADS_Y] -= r * 0.5f;
				e->v[ADS_Z] -= ( u + h ) * 0.5f;

				if(( fabsf( r ) < 0.03f && fabsf( u + h ) < 0.03f ) || e->autoFrames > 60 )
				{
					e->autoFrames = -1;
					gEngfuncs.Con_Printf( "ads: tu can %s xong (y %.2f z %.2f). Chinh them bang ads_tune neu can.\n",
						e->name, e->v[ADS_Y], e->v[ADS_Z] );
				}
			}
			else if( e->autoFrames > 30 )
			{
				e->autoFrames = -1; // model khong co diem dau nong
			}
		}
	}

	const float t = ADS_Smooth( g_flFrac );

	// giam rung / lac khi ngam
	const float sway = 1.0f - t * ( 1.0f - ( cl_ads_sway ? cl_ads_sway->value : 0.25f ));
	for( int i = 0; i < 3; i++ )
	{
		ofs[i] *= sway;
		ang[i] *= sway;
	}

	ofs[0] += e->v[ADS_X] * t;
	ofs[1] += e->v[ADS_Y] * t;
	ofs[2] += e->v[ADS_Z] * t;
	ang[0] += e->v[ADS_PITCH] * t;
	ang[1] += e->v[ADS_YAW] * t;
	ang[2] += e->v[ADS_ROLL] * t;
}

static float ADS_ActiveFrac( void )
{
	// ngoai goc nhin thu nhat (nguoi thu 3, xem nguoi khac, chet) thi khong ngam
	if( g_flLastViewTime < 0.0f || fabsf( gEngfuncs.GetClientTime() - g_flLastViewTime ) > 0.25f )
		return 0.0f;
	return ADS_Smooth( g_flFrac );
}

// [gyro] muc do dang ngam tam ruoi, dung cho gyro.cpp
float IronSight_GetFrac( void )
{
	return ADS_ActiveFrac();
}

// goi trong CHud::UpdateClientData sau "cdata->fov = m_iFOV"
// tra ve he so nhan do nhay chuot / vuot (1 = khong doi)
float IronSight_UpdateClientData( struct client_data_s *cdata )
{
	const float t = ADS_ActiveFrac();
	const bool scoped = gHUD.m_iFOV <= 40; // dang dung ong ngam that

	// an tam
	bool hide = !scoped && t > 0.3f && ( g_bTune || ( cl_ads_hidecross && cl_ads_hidecross->value ));
	if( hide )
	{
		if( !( gHUD.m_iHideHUDDisplay & HIDEHUD_CROSSHAIR ))
		{
			gHUD.m_iHideHUDDisplay |= HIDEHUD_CROSSHAIR;
			g_bWeHidCrosshair = true;
		}
	}
	else if( g_bWeHidCrosshair )
	{
		gHUD.m_iHideHUDDisplay &= ~HIDEHUD_CROSSHAIR;
		g_bWeHidCrosshair = false;
	}

	if( t <= 0.0f || scoped )
		return 1.0f;

	ads_entry_t *e = ADS_Current( false );
	float target = ( e && e->v[ADS_FOV] > 0.0f ) ? e->v[ADS_FOV] : ( cl_ads_fov ? cl_ads_fov->value : 70.0f );
	float base = (float)gHUD.m_iFOV;

	cdata->fov = base + ( target - base ) * t;

	// cham nhay chuot / vuot man hinh
	float mul = cl_ads_sens ? cl_ads_sens->value : 0.75f;
	return 1.0f + ( mul - 1.0f ) * t;
}

// goi cuoi CHud::Redraw: ve cham do + bang thong so khi ads_tune
void IronSight_Draw( void )
{
	if( !g_bTune )
		return;

	const int cx = ScreenWidth / 2;
	const int cy = ScreenHeight / 2;

	// duong chu thap mo + cham do o dung tam man hinh
	gEngfuncs.pfnFillRGBA( 0, cy, ScreenWidth, 1, 255, 255, 255, 60 );
	gEngfuncs.pfnFillRGBA( cx, 0, 1, ScreenHeight, 255, 255, 255, 60 );
	gEngfuncs.pfnFillRGBABlend( cx - 2, cy - 2, 5, 5, 255, 30, 30, 255 );

	ads_entry_t *e = ADS_Current( false );

	char buf[160];
	int x = ScreenWidth / 40, y = ScreenHeight / 12;
	int lh = gHUD.m_scrinfo.iCharHeight + 4;

	gEngfuncs.pfnFillRGBABlend( x - 6, y - 6, ScreenWidth / 3, lh * 11 + 8, 0, 0, 0, 150 );

	gEngfuncs.pfnDrawSetTextColor( 1.0f, 0.8f, 0.2f );
	snprintf( buf, sizeof( buf ), "CHINH NGAM: %s%s", e ? e->name : "(khong co sung)", ( e && e->dirty ) ? "  *chua luu*" : "" );
	gEngfuncs.pfnDrawConsoleString( x, y, buf );
	y += lh;

	for( int i = 0; i < ADS_NUM_VALUES; i++ )
	{
		float v = e ? e->v[i] : 0.0f;
		if( i == ADS_FOV && v <= 0.0f )
			v = cl_ads_fov ? cl_ads_fov->value : 70.0f;

		if( i == g_iAxis )
			gEngfuncs.pfnDrawSetTextColor( 0.3f, 1.0f, 0.4f );
		else
			gEngfuncs.pfnDrawSetTextColor( 0.9f, 0.9f, 0.9f );

		snprintf( buf, sizeof( buf ), "%s %-30s %7.2f", i == g_iAxis ? ">" : " ", g_szAxisDesc[i], v );
		gEngfuncs.pfnDrawConsoleString( x, y, buf );
		y += lh;
	}

	gEngfuncs.pfnDrawSetTextColor( 0.8f, 0.8f, 1.0f );
	snprintf( buf, sizeof( buf ), "Buoc: %.2f%s", g_flSteps[g_iStep], g_iAxis == ADS_FOV ? " (x10 voi FOV)" : "" );
	gEngfuncs.pfnDrawConsoleString( x, y, buf ); y += lh;
	gEngfuncs.pfnDrawSetTextColor( 0.8f, 0.8f, 0.8f );
	gEngfuncs.pfnDrawConsoleString( x, y, (char *)"Dau ruoi phai cham dung CHAM DO." ); y += lh;
	gEngfuncs.pfnDrawConsoleString( x, y, (char *)"TRUC = doi truc, - / + = chinh, LUU = ghi file" );
}
