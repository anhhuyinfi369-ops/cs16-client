/*
tracer.cpp - tia dan: vet sang bay tu nong sung toi cho trung

  cl_tracer         0 tat, 1 vet vang bay, 2 duong thang chop, 3 neon theo phe, 4 dan keo khoi
  cl_tracer_self    1 = ve ca dan cua minh, 0 = chi ve dan cua nguoi khac
  cl_tracer_freq    1 = moi vien deu co tia, 3 = cu 3 vien co 1 tia (shotgun luon co)
  cl_tracer_speed   toc do bay (don vi/giay), mac dinh 7000
  cl_tracer_length  nhan do dai vet, mac dinh 1
  cl_tracer_width   nhan do day, mac dinh 1
  cl_tracer_alpha   do sang 0..1, mac dinh 1
  cl_tracer_color   "r g b" = mau rieng cho moi kieu, "" = mau co san

Sung plugin AMXX thuong chan su kien ban cua game nen client khong biet co phat ban. Plugin phu
sung_tia_dan.amxx bao phat ban qua tin nhan "GunFx", xem GunFx_Msg o duoi.

Chi la hinh o may minh, khong doi sat thuong hay duong dan. Ve bang phep cong mau
(additive) voi mot anh nho tu tao trong bo nho, khong can file nao.

LUU Y: engine de san glShadeModel( GL_FLAT ), moi tam giac chi co mau cua dinh cuoi. Vi vay
do sang khong duoc dua vao mau tung dinh ma phai lay tu anh (TracerTexture).
*/
#include "hud.h"
#include "cl_util.h"
#include "const.h"
#include "entity_state.h"
#include "cl_entity.h"
#include "com_model.h"
#include "pm_defs.h"
#include "event_api.h"
#include "triangleapi.h"
#include "render_api.h"
#include "eventscripts.h"
#include "studio.h"
#include "r_studioint.h"
#include "parsemsg.h"
#include "tracer.h"

#include <stdio.h>
#include <string.h>
#include <math.h>

extern render_api_t gRenderAPI;
extern vec3_t v_origin, v_angles;
extern engine_studio_api_t IEngineStudio;
studiohdr_t *StudioViewModelHeader( void ); // StudioModelRenderer.cpp
int DLLEXPORT CL_IsThirdPerson( void );

// gun_smoke.cpp: khoi dau nong
void GunSmoke_Init( void );
void GunSmoke_Reset( void );
void GunSmoke_Shot( int shooter, const Vector &src, const Vector &end, bool pellet );
void GunSmoke_Draw( void );

#define TRACER_MAX	96

enum { TRACER_STREAK = 1, TRACER_LINE, TRACER_NEON, TRACER_SMOKE };

struct tracer_t
{
	bool   used;
	bool   started;     // nong sung da duoc tim o lan ve dau tien
	bool   firstPerson;
	bool   pellet;      // shotgun
	bool   enemy;
	int    shooter;
	int    style;
	float  time;        // luc bat dau
	float  length;      // quang duong tu nong toi cho trung
	Vector src;         // mat nguoi ban, sau do la nong sung
	Vector end;
	Vector dir;
};

static tracer_t g_Tracers[TRACER_MAX];
static int g_iNextTracer = 0;
static int g_iShotCount[MAX_PLAYERS + 1];

static cvar_t *cl_tracer, *cl_tracer_self, *cl_tracer_freq, *cl_tracer_speed;
static cvar_t *cl_tracer_length, *cl_tracer_width, *cl_tracer_alpha, *cl_tracer_color;

// [gunfx] phat ban do sung_tia_dan.amxx bao. Giu lai mot chut xem su kien ban that co toi khong:
// co roi thi bo, de khong ve 2 lan.
#define SHOT_MAX	32
#define SHOT_WAIT	0.02f
#define SHOT_SAME	0.09f

struct shot_t
{
	bool   used;
	int    shooter;
	int    count;       // 0 = dan bay (plasma, ten lua): chi co khoi
	float  time;
	Vector src;
	Vector end[8];
};

static shot_t g_Shots[SHOT_MAX];
static int g_iNextShot = 0;
static float g_flEventShot[MAX_PLAYERS + 1];

static void AddShot( int shooter, const Vector &src, const Vector &end, bool pellet );

static int GunFx_Msg( const char *pszName, int iSize, void *pbuf )
{
	BufferReader reader( pszName, pbuf, iSize );
	shot_t s;

	s.used = true;
	s.time = gEngfuncs.GetClientTime();
	s.shooter = reader.ReadByte();
	s.count = reader.ReadByte();
	for( int i = 0; i < 3; i++ )
		s.src[i] = reader.ReadCoord();
	if( s.shooter < 1 || s.shooter > MAX_PLAYERS || s.count > 8 )
		return 1;
	for( int k = 0; k < max( s.count, 1 ); k++ )
		for( int i = 0; i < 3; i++ )
			s.end[k][i] = reader.ReadCoord();
	if( reader.Bad() )
		return 1;

	g_Shots[g_iNextShot] = s;
	g_iNextShot = ( g_iNextShot + 1 ) % SHOT_MAX;
	return 1;
}

static void RunShots( void )
{
	const float now = gEngfuncs.GetClientTime();
	for( int i = 0; i < SHOT_MAX; i++ )
	{
		shot_t *s = &g_Shots[i];
		if( !s->used )
			continue;
		const float age = now - s->time;
		if( age >= 0.0f && age < SHOT_WAIT )
			continue;
		s->used = false;
		if( age < 0.0f || age > 0.5f || fabsf( g_flEventShot[s->shooter] - s->time ) < SHOT_SAME )
			continue;
		if( s->count == 0 )
			GunSmoke_Shot( s->shooter, s->src, s->end[0], false );
		for( int k = 0; k < s->count; k++ )
			AddShot( s->shooter, s->src, s->end[k], s->count > 1 );
	}
}

void Tracer_Init( void )
{
	gEngfuncs.pfnHookUserMsg( "GunFx", GunFx_Msg );
	GunSmoke_Init();
	cl_tracer = CVAR_CREATE( "cl_tracer", "1", FCVAR_ARCHIVE );
	cl_tracer_self = CVAR_CREATE( "cl_tracer_self", "1", FCVAR_ARCHIVE );
	cl_tracer_freq = CVAR_CREATE( "cl_tracer_freq", "1", FCVAR_ARCHIVE );
	cl_tracer_speed = CVAR_CREATE( "cl_tracer_speed", "7000", FCVAR_ARCHIVE );
	cl_tracer_length = CVAR_CREATE( "cl_tracer_length", "1", FCVAR_ARCHIVE );
	cl_tracer_width = CVAR_CREATE( "cl_tracer_width", "1", FCVAR_ARCHIVE );
	cl_tracer_alpha = CVAR_CREATE( "cl_tracer_alpha", "1", FCVAR_ARCHIVE );
	cl_tracer_color = CVAR_CREATE( "cl_tracer_color", "", FCVAR_ARCHIVE );
}

void Tracer_Reset( void )
{
	GunSmoke_Reset();
	memset( g_flEventShot, 0, sizeof( g_flEventShot ));
	for( int i = 0; i < SHOT_MAX; i++ )
		g_Shots[i].used = false;
	memset( g_iShotCount, 0, sizeof( g_iShotCount ));
	for( int i = 0; i < TRACER_MAX; i++ )
		g_Tracers[i].used = false;
}

static float Clamp( float v, float lo, float hi )
{
	return v < lo ? lo : ( v > hi ? hi : v );
}

// su kien ban that cua game (ev_cs16.cpp)
void Tracer_Add( int shooter, const Vector &src, const Vector &end, bool pellet )
{
	if( shooter >= 1 && shooter <= MAX_PLAYERS )
		g_flEventShot[shooter] = gEngfuncs.GetClientTime();
	AddShot( shooter, src, end, pellet );
}

static void AddShot( int shooter, const Vector &src, const Vector &end, bool pellet )
{
	GunSmoke_Shot( shooter, src, end, pellet );

	if( !cl_tracer || cl_tracer->value < 1.0f )
		return;

	const bool local = EV_IsLocal( shooter );
	if( local && cl_tracer_self->value <= 0.0f )
		return;

	const bool player = shooter >= 1 && shooter <= MAX_PLAYERS;
	const int freq = (int)cl_tracer_freq->value;
	if( !pellet && player && freq > 1 && ( g_iShotCount[shooter]++ % freq ) != 0 )
		return;

	Vector delta = end - src;
	if( delta.Length() < 48.0f )
		return; // sat tuong: khong co cho de bay

	tracer_t *t = &g_Tracers[g_iNextTracer];
	g_iNextTracer = ( g_iNextTracer + 1 ) % TRACER_MAX;

	t->used = true;
	t->started = false;
	t->firstPerson = local && !CL_IsThirdPerson();
	t->pellet = pellet;
	t->shooter = shooter;
	t->style = (int)Clamp( cl_tracer->value, TRACER_STREAK, TRACER_SMOKE );
	t->src = src;
	t->end = end;
	t->time = gEngfuncs.GetClientTime();

	t->enemy = false;
	cl_entity_t *me = gEngfuncs.GetLocalPlayer();
	if( !local && player && me && me->index >= 1 && me->index <= MAX_PLAYERS )
		t->enemy = g_PlayerExtraInfo[me->index].teamnumber != g_PlayerExtraInfo[shooter].teamnumber;
}

// Dau nong sung: attachment cua model. Model khong co attachment, hoac nguoi ban khong duoc
// ve trong khung hinh nay (so cu) thi uoc luong tu mat nguoi ban.
// Diem gan nao cua sung dang cam la dau nong. Nhieu model (vi du v_m4a1 co lap giam thanh) dat
// diem 0 o rat xa de giau chop lua, dau nong that nam o diem khac: xem dong tac dang chay goi
// chop lua o diem nao (su kien 5001, 5011, 5021, 5031), khong co thi lay diem hop le xa nhat.
static bool ValidMuzzle( const Vector &p, const Vector &eye, const Vector &forward )
{
	const Vector d = p - eye;
	return DotProduct( d, forward ) >= 6.0f && d.Length() <= 80.0f;
}

static int ViewMuzzleAttachment( cl_entity_t *view, const Vector &eye, const Vector &forward )
{
	studiohdr_t *hdr = StudioViewModelHeader(); // [gunskin] model that is really drawn (gun skin)
	if( !hdr )
		return 0;

	const int count = min( hdr->numattachments, 4 );
	const int seq = view->curstate.sequence;
	if( seq >= 0 && seq < hdr->numseq )
	{
		const mstudioseqdesc_t *desc = (const mstudioseqdesc_t *)((const byte *)hdr + hdr->seqindex ) + seq;
		const mstudioevent_t *ev = (const mstudioevent_t *)((const byte *)hdr + desc->eventindex );
		for( int i = 0; i < desc->numevents; i++ )
		{
			const int e = ev[i].event;
			if( e != 5001 && e != 5011 && e != 5021 && e != 5031 )
				continue;
			const int a = ( e - 5001 ) / 10;
			if( a < count && ValidMuzzle( view->attachment[a], eye, forward ))
				return a;
		}
	}

	if( count < 1 || ValidMuzzle( view->attachment[0], eye, forward ))
		return 0;

	int best = 0;
	float bestAhead = 0.0f;
	for( int i = 1; i < count; i++ )
	{
		const Vector p = view->attachment[i];
		const float ahead = DotProduct( p - eye, forward );
		if( ahead > bestAhead && ValidMuzzle( p, eye, forward ))
		{
			best = i;
			bestAhead = ahead;
		}
	}
	return best;
}

Vector Gun_FindMuzzle( int shooter, bool firstPerson, const Vector &src, const Vector &end )
{
	Vector forward, right, up;
	const Vector dir = ( end - src ).Normalize();

	if( firstPerson )
	{
		AngleVectors( v_angles, forward, right, up );
		const Vector eye = v_origin;
		cl_entity_t *view = gEngfuncs.GetViewModel();
		const bool scoped = gHUD.m_iFOV > 0 && gHUD.m_iFOV <= 40;
		const float hand = gHUD.cl_righthand->value != 0.0f ? 1.0f : -1.0f;

		if( view && view->model && !scoped )
		{
			// sung doi: sung nao ban thi duong dan lech ve phia do (event_elite.cpp)
			const bool dual = strstr( view->model->name, "elite" ) != NULL;
			const float side = DotProduct( src - eye, right );
			bool found = false;
			float bestSide = 0.0f;
			Vector best;

			const int first = dual ? 0 : ViewMuzzleAttachment( view, eye, forward );
			for( int i = first; i < ( dual ? 2 : first + 1 ); i++ )
			{
				const Vector p = view->attachment[i];
				if( !ValidMuzzle( p, eye, forward ))
					continue;
				const Vector d = p - eye;
				const float s = DotProduct( d, right ) * ( side < 0.0f ? -1.0f : 1.0f );
				if( !found || s > bestSide )
				{
					found = true;
					bestSide = s;
					best = p;
				}
			}
			if( found )
				return best;
		}
		return eye + forward * 28.0f + right * ( scoped ? 0.0f : 6.0f * hand ) - up * 6.0f;
	}

	cl_entity_t *ent = gEngfuncs.GetEntityByIndex( shooter );
	if( ent )
	{
		const Vector p = ent->attachment[0];
		const Vector d = p - src;
		const float ahead = DotProduct( d, dir );
		if( ahead > 8.0f && ahead < 80.0f && ( d - dir * ahead ).Length() < 40.0f )
			return p;
	}

	right = CrossProduct( dir, Vector( 0.0f, 0.0f, 1.0f ));
	const float len = right.Length();
	right = len > 0.01f ? right / len : Vector( 1.0f, 0.0f, 0.0f ); // ban thang dung
	return src + dir * 28.0f + right * 4.0f - Vector( 0.0f, 0.0f, 5.0f );
}

// Anh 64x16: ngang = do sang 0..1, doc = giua sang, hai mep tat han
static int TracerTexture( void )
{
	enum { W = 64, H = 16 };
	const char *name = "*cl_tracer";
	int tex = gRenderAPI.GL_FindTexture( name );
	if( tex > 0 )
		return tex;

	static byte pixels[W * H * 4];
	for( int y = 0; y < H; y++ )
	{
		const float v = fabsf( y * 2.0f / ( H - 1 ) - 1.0f ); // 0 o giua, 1 o mep
		const float soft = 1.0f - v;
		for( int x = 0; x < W; x++ )
		{
			byte *p = &pixels[( y * W + x ) * 4];
			p[0] = p[1] = p[2] = (byte)( 255.0f * soft * x / ( W - 1 ));
			p[3] = 255;
		}
	}
	return gRenderAPI.GL_CreateTexture( name, W, H, pixels, (texFlags_t)( TF_NOMIPMAP | TF_CLAMP ));
}

static void SetColor( const Vector &color )
{
	gEngfuncs.pTriAPI->Color4ub( (byte)color.x, (byte)color.y, (byte)color.z, 255 );
}

// edge: 0 = giua dai sang, -1 va 1 = hai mep
static void Vert( const Vector &p, float bright, float edge )
{
	Vector v = p;
	gEngfuncs.pTriAPI->TexCoord2f( ( 0.5f + 63.0f * Clamp( bright, 0.0f, 1.0f )) / 64.0f, ( 8.0f + 7.5f * edge ) / 16.0f );
	gEngfuncs.pTriAPI->Vertex3fv( v );
}

// Do day o diem p. Gioi han theo khoang cach: o xa khong mong hon 1 diem anh, o gan khong to.
static Vector SideAt( const Vector &p, const Vector &dir, float width )
{
	const Vector toEye = v_origin - p;
	const float dist = toEye.Length();
	Vector side = CrossProduct( dir, toEye );
	const float len = side.Length();
	if( len < 0.001f )
		return Vector( 0.0f, 0.0f, 0.0f );
	const float k = max( 0.1f, cl_tracer_width->value );
	return side * ( Clamp( width, dist * 0.0022f, dist * 0.0085f ) * k / len );
}

// dai sang mem: giua sang, hai mep tat han
static void Strip( const Vector &a, const Vector &b, const Vector &dir, float width,
	const Vector &color, float brightA, float brightB )
{
	if( brightA <= 0.004f && brightB <= 0.004f )
		return;

	const Vector sa = SideAt( a, dir, width ), sb = SideAt( b, dir, width );

	SetColor( color );
	Vert( a - sa, brightA, -1.0f );
	Vert( b - sb, brightB, -1.0f );
	Vert( b + sb, brightB, 1.0f );
	Vert( a - sa, brightA, -1.0f );
	Vert( b + sb, brightB, 1.0f );
	Vert( a + sa, brightA, 1.0f );
}

// dom sang tron o dau dan
static void Glow( const Vector &p, float radius, const Vector &color, float bright )
{
	Vector forward, right, up;
	AngleVectors( v_angles, forward, right, up );
	const float dist = ( v_origin - p ).Length();
	radius = Clamp( radius, dist * 0.006f, dist * 0.02f ) * max( 0.1f, cl_tracer_width->value );

	SetColor( color );
	Vector prev = p + right * radius;
	for( int i = 1; i <= 8; i++ )
	{
		const float a = i * ( 2.0f * (float)M_PI / 8.0f );
		const Vector next = p + right * ( radius * cosf( a )) + up * ( radius * sinf( a ));
		Vert( p, bright, 0.0f );
		Vert( prev, bright, 1.0f );
		Vert( next, bright, 1.0f );
		prev = next;
	}
}

// vet bay tu tail toi head (tinh tu nong sung), loi trang + quang mau
static void Streak( const tracer_t *t, float tail, float head, float width, const Vector &color, float alpha )
{
	tail = max( tail, 0.0f );
	head = min( head, t->length );
	if( head - tail < 1.0f )
		return;

	const Vector a = t->src + t->dir * tail, b = t->src + t->dir * head;
	const Vector m = a + ( b - a ) * 0.6f;
	const Vector white( 255.0f, 250.0f, 235.0f );
	// dan cua minh nhin tu phia sau: phan duoi o gan mat nhat nen khong duoc toi han
	const float back = t->firstPerson && tail <= 0.0f ? 0.5f : 0.0f;
	Strip( a, m, t->dir, width * 3.0f, color, back * alpha, 0.55f * alpha );
	Strip( m, b, t->dir, width * 3.0f, color, 0.55f * alpha, 0.8f * alpha );
	Strip( a, m, t->dir, width, color, back * alpha, 0.8f * alpha );
	Strip( m, b, t->dir, width, white, 0.75f * alpha, alpha );
}

static void DrawOne( tracer_t *t, float now, float speed )
{
	if( !t->started )
	{
		t->src = Gun_FindMuzzle( t->shooter, t->firstPerson, t->src, t->end );
		t->dir = t->end - t->src;
		t->length = t->dir.Length();
		if( t->length < 24.0f )
		{
			t->used = false;
			return;
		}
		t->dir = t->dir / t->length;
		t->started = true;
		t->time = now;
	}

	const float age = now - t->time;
	const float thin = t->pellet ? 0.6f : 1.0f;
	const float alpha = Clamp( cl_tracer_alpha->value, 0.0f, 1.0f ) * ( t->pellet ? 0.7f : 1.0f );
	const float lenMul = Clamp( cl_tracer_length->value, 0.1f, 10.0f );

	Vector color( 255.0f, 170.0f, 60.0f ); // vang cam
	if( t->style == TRACER_LINE )
		color = Vector( 255.0f, 215.0f, 130.0f );
	else if( t->style == TRACER_NEON )
		color = t->enemy ? Vector( 255.0f, 60.0f, 40.0f ) : Vector( 40.0f, 170.0f, 255.0f );

	int r, g, b;
	if( cl_tracer_color->string && sscanf( cl_tracer_color->string, "%d %d %d", &r, &g, &b ) == 3 )
		color = Vector( Clamp( r, 0, 255 ), Clamp( g, 0, 255 ), Clamp( b, 0, 255 ));

	if( t->style == TRACER_LINE )
	{
		const float life = 0.16f;
		if( age >= life )
		{
			t->used = false;
			return;
		}
		const float f = 1.0f - age / life;
		Strip( t->src, t->end, t->dir, 3.0f * thin, color, 0.6f * f * alpha, 0.8f * f * alpha );
		Strip( t->src, t->end, t->dir, 1.0f * thin, Vector( 255.0f, 250.0f, 235.0f ), 0.5f * f * alpha, f * alpha );
		return;
	}

	const float streak = ( t->style == TRACER_NEON ? 700.0f : 420.0f ) * lenMul;
	// dan da di san nua vet o khung hinh dau, nen ban gan van thay it nhat 1 khung hinh
	const float head = streak * 0.5f + age * speed;
	const float tail = head - streak;
	const bool flying = tail < t->length;

	if( t->style == TRACER_SMOKE )
	{
		const float life = 0.7f;
		const float f = 1.0f - age / life;
		if( f <= 0.0f && !flying )
		{
			t->used = false;
			return;
		}
		if( f > 0.0f )
		{
			const float smokeHead = min( head, t->length );
			const float wide = ( 2.0f + 4.0f * ( 1.0f - f )) * thin;
			Vector rise( 0.0f, 0.0f, 6.0f * ( 1.0f - f )); // khoi bay len cham
			Strip( t->src + rise, t->src + t->dir * smokeHead + rise, t->dir, wide,
				Vector( 150.0f, 155.0f, 165.0f ), 0.35f * f * alpha, 0.75f * f * alpha );
		}
	}
	else if( !flying )
	{
		t->used = false;
		return;
	}

	if( flying )
	{
		Streak( t, tail, head, ( t->style == TRACER_NEON ? 1.8f : 1.4f ) * thin, color, alpha );
		if( head < t->length )
			Glow( t->src + t->dir * head, 3.0f * thin, color, 0.9f * alpha );
	}
}

static void DrawTracers( void )
{
	if( !cl_tracer || cl_tracer->value < 1.0f || !gRenderAPI.GL_Bind || !gRenderAPI.GL_FindTexture || !gRenderAPI.GL_CreateTexture )
		return;

	const float now = gEngfuncs.GetClientTime();
	const float speed = Clamp( cl_tracer_speed->value, 500.0f, 60000.0f );
	bool begun = false;

	for( int i = 0; i < TRACER_MAX; i++ )
	{
		tracer_t *t = &g_Tracers[i];
		if( !t->used )
			continue;
		if( t->time > now + 0.1f || now - t->time > 20.0f ) // dong ho nhay (doi map, demo)
		{
			t->used = false;
			continue;
		}
		if( !begun )
		{
			const int tex = TracerTexture();
			if( tex <= 0 )
				return;
			begun = true;
			gEngfuncs.pTriAPI->RenderMode( kRenderTransAdd );
			gEngfuncs.pTriAPI->CullFace( TRI_NONE );
			gRenderAPI.GL_Bind( 0, tex );
			gEngfuncs.pTriAPI->Begin( TRI_TRIANGLES );
		}
		DrawOne( t, now, speed );
	}

	if( begun )
	{
		gEngfuncs.pTriAPI->End();
		gEngfuncs.pTriAPI->Color4ub( 255, 255, 255, 255 );
		gEngfuncs.pTriAPI->CullFace( TRI_FRONT );
		gEngfuncs.pTriAPI->RenderMode( kRenderNormal );
	}
}

void Tracer_Draw( void )
{
	RunShots();
	DrawTracers();
	GunSmoke_Draw();
}
