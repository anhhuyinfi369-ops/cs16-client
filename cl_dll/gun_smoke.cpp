/*
gun_smoke.cpp - khoi dau nong sung

Moi phat ban nong phut ra vai cum khoi. Ban lien tuc thi nong nong len, ngung ban van con
lan khoi mong bay len mot luc.

  cl_muzzle_smoke        0 tat, 1 moi nguoi, 2 chi sung cua minh
  cl_muzzle_smoke_size   nhan do lon, mac dinh 1
  cl_muzzle_smoke_alpha  do dam 0..2, mac dinh 1
  cl_muzzle_smoke_time   nhan thoi gian khoi ton tai, mac dinh 1

Duoc goi tu tracer.cpp (GunSmoke_Init, _Reset, _Shot, _Draw). Khac voi cl_gunsmoke co san:
lenh do can file sprite, chi co sung cua minh va rat mo.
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
#include "com_weapons.h"

#include <string.h>
#include <math.h>

extern render_api_t gRenderAPI;
extern vec3_t v_origin, v_angles;
int DLLEXPORT CL_IsThirdPerson( void );
Vector Gun_FindMuzzle( int shooter, bool firstPerson, const Vector &src, const Vector &end ); // tracer.cpp

#define PUFF_MAX	192

struct puff_t
{
	bool   used, nearView;
	Vector pos, vel;
	float  born, life;
	float  size0, size1; // luc moi ra, luc tan
	float  alpha, angle, spin;
	float  shade;        // do sang cua noi dang dung
	float  rise;         // toc do khoi nong bay len
};

struct gun_t // sung cua mot nguoi
{
	Vector src, end;
	float  lastShot, nextWisp;
	float  heat;         // 0..1
	bool   newShot, big;
	model_t *model;      // doi sung thi het khoi
};

static puff_t g_Puffs[PUFF_MAX];
static int g_iNextPuff = 0;
static gun_t g_Guns[MAX_PLAYERS + 1];
static float g_flLastDraw = 0.0f;

static cvar_t *cl_muzzle_smoke, *cl_muzzle_smoke_size, *cl_muzzle_smoke_alpha, *cl_muzzle_smoke_time;

static float Clamp( float v, float lo, float hi )
{
	return v < lo ? lo : ( v > hi ? hi : v );
}

static float Rnd( float lo, float hi )
{
	return gEngfuncs.pfnRandomFloat( lo, hi );
}

void GunSmoke_Init( void )
{
	cl_muzzle_smoke = CVAR_CREATE( "cl_muzzle_smoke", "1", FCVAR_ARCHIVE );
	cl_muzzle_smoke_size = CVAR_CREATE( "cl_muzzle_smoke_size", "1", FCVAR_ARCHIVE );
	cl_muzzle_smoke_alpha = CVAR_CREATE( "cl_muzzle_smoke_alpha", "1", FCVAR_ARCHIVE );
	cl_muzzle_smoke_time = CVAR_CREATE( "cl_muzzle_smoke_time", "1", FCVAR_ARCHIVE );
}

void GunSmoke_Reset( void )
{
	for( int i = 0; i < PUFF_MAX; i++ )
		g_Puffs[i].used = false;
	for( int i = 0; i <= MAX_PLAYERS; i++ )
	{
		g_Guns[i].newShot = false;
		g_Guns[i].heat = 0.0f;
		g_Guns[i].lastShot = -100.0f;
	}
	g_flLastDraw = 0.0f;
}

static model_t *GunModel( int shooter, bool local )
{
	if( local )
	{
		cl_entity_t *view = gEngfuncs.GetViewModel();
		return view ? view->model : NULL;
	}
	cl_entity_t *ent = gEngfuncs.GetEntityByIndex( shooter );
	return ent ? gEngfuncs.hudGetModelByIndex( ent->curstate.weaponmodel ) : NULL;
}

void GunSmoke_Shot( int shooter, const Vector &src, const Vector &end, bool pellet )
{
	if( !cl_muzzle_smoke || cl_muzzle_smoke->value < 1.0f || shooter < 1 || shooter > MAX_PLAYERS )
		return;

	const bool local = EV_IsLocal( shooter );
	if( !local && ( cl_muzzle_smoke->value >= 2.0f || ( src - v_origin ).Length() > 1800.0f ))
		return;

	gun_t *g = &g_Guns[shooter];
	const float now = gEngfuncs.GetClientTime();

	g->src = src;
	g->end = end;
	g->big = pellet;
	if( g->newShot )
		return; // cac vien cua cung mot phat shotgun

	g->newShot = true;
	g->lastShot = now;
	g->heat = min( 1.0f, g->heat + ( pellet ? 0.35f : 0.12f ));
	g->nextWisp = now + 0.05f;
	g->model = GunModel( shooter, local );
}

static puff_t *AddPuff( const Vector &pos, const Vector &vel, float now, float life, float size0, float size1, float alpha, float shade, bool nearView )
{
	puff_t *p = &g_Puffs[g_iNextPuff];
	g_iNextPuff = ( g_iNextPuff + 1 ) % PUFF_MAX;

	const float k = Clamp( cl_muzzle_smoke_size->value, 0.2f, 4.0f );
	p->used = true;
	p->nearView = nearView;
	p->pos = pos;
	p->vel = vel;
	p->born = now;
	p->life = life * Clamp( cl_muzzle_smoke_time->value, 0.2f, 4.0f );
	p->size0 = size0 * k;
	p->size1 = size1 * k;
	p->alpha = alpha;
	p->shade = shade;
	p->rise = 11.0f;
	p->angle = Rnd( 0.0f, 6.28f );
	p->spin = Rnd( -0.9f, 0.9f );
	return p;
}

static void Emit( int shooter, gun_t *g, float now )
{
	if( now < g->lastShot - 0.1f )
	{
		g->heat = 0.0f; // dong ho nhay
		g->newShot = false;
		return;
	}

	// nong nong toi da: khoi bay them khoang 1.6 giay
	const bool wisp = g->heat > 0.0f && now - g->lastShot < 0.15f + 1.6f * g->heat;
	if( !g->newShot && !wisp )
	{
		g->heat = 0.0f;
		return;
	}
	if( !g->newShot && now < g->nextWisp )
		return;

	const bool local = EV_IsLocal( shooter );
	const bool first = local && !CL_IsThirdPerson();
	cl_entity_t *ent = gEngfuncs.GetEntityByIndex( shooter );
	cl_entity_t *me = gEngfuncs.GetLocalPlayer();
	Vector dir = ( g->end - g->src ).Normalize();
	Vector move( 0.0f, 0.0f, 0.0f );

	if( !g->newShot )
	{
		// khoi sau khi ngung ban: chi khi nguoi do con song, con thay va con cam sung do
		const bool gone = !ent || !me || ( local ? ( !g_iUser1 && gHUD.m_Health.m_iHealth <= 0 )
			: ent->curstate.messagenum != me->curstate.messagenum );
		if( gone || GunModel( shooter, local ) != g->model )
		{
			g->heat = 0.0f;
			return;
		}
		Vector forward, right, up;
		if( first )
		{
			AngleVectors( v_angles, forward, right, up );
			g->src = v_origin;
		}
		else
		{
			Vector angles = ent->angles;
			angles.x = 0.0f;
			AngleVectors( angles, forward, right, up );
			g->src = ent->origin + Vector( 0.0f, 0.0f, ent->curstate.usehull == 1 ? 12.0f : 17.0f );
		}
		dir = forward;
		g->end = g->src + dir * 1000.0f;
	}

	const Vector muzzle = Gun_FindMuzzle( shooter, first, g->src, g->end );

	// khoi cua minh di theo mot phan de khong bay vao mat khi chay
	if( first && !g_iUser1 )
		move = Vector( g_vPlayerVelocity ) * 0.75f;

	// dau nong moi model cach mat mot khac (25..50 don vi): phong theo de tren man hinh to nhu nhau
	const float zoom = first ? Clamp(( muzzle - v_origin ).Length() / 26.0f, 0.7f, 2.2f ) : 1.0f;

	Vector pos = muzzle, light( 255.0f, 255.0f, 255.0f );
	gEngfuncs.pTriAPI->LightAtPoint( pos, light );
	const float shade = Clamp( 0.35f + 0.65f * ( light.x + light.y + light.z ) / ( 3.0f * 160.0f ), 0.35f, 1.0f );

	if( g->newShot )
	{
		g->newShot = false;
		const int count = ( first ? 3 : 2 ) + ( g->big ? 2 : 0 );
		const float size = ( first ? 1.15f * zoom : 2.0f ) * ( g->big ? 1.4f : 1.0f );
		for( int i = 0; i < count; i++ )
		{
			const Vector side( Rnd( -9.0f, 9.0f ), Rnd( -9.0f, 9.0f ), Rnd( 0.0f, 14.0f ));
			AddPuff( muzzle + dir * Rnd( 0.0f, 3.0f ), move + ( dir * Rnd( 6.0f, 60.0f ) + side ) * zoom, now, Rnd( 0.45f, 0.85f ),
				0.9f * size, Rnd( 3.6f, 5.6f ) * size, 0.7f, shade, first )->rise *= zoom;
		}
		return;
	}

	g->nextWisp = now + 0.03f;
	const float left = 1.0f - ( now - g->lastShot ) / ( 0.15f + 1.6f * g->heat );
	const float size = first ? 0.85f * zoom : 1.5f;
	const float sway = 5.0f * sinf( now * 5.0f + shooter );
	AddPuff( muzzle, move + Vector( sway + Rnd( -1.5f, 1.5f ), Rnd( -3.0f, 3.0f ), Rnd( 13.0f, 18.0f )) * zoom, now, Rnd( 0.6f, 0.95f ),
		0.5f * size, Rnd( 2.0f, 3.0f ) * size, 0.6f * Clamp( left * 1.5f, 0.0f, 1.0f ), shade, first )->rise *= zoom;
}

// cum khoi tron, mep mem, hoi loang lo
static int PuffTexture( void )
{
	enum { N = 64 };
	const char *name = "*cl_muzzle_smoke";
	const int tex = gRenderAPI.GL_FindTexture( name );
	if( tex > 0 )
		return tex;

	static byte pixels[N * N * 4];
	for( int y = 0; y < N; y++ )
	{
		for( int x = 0; x < N; x++ )
		{
			const float dx = ( x + 0.5f ) * 2.0f / N - 1.0f, dy = ( y + 0.5f ) * 2.0f / N - 1.0f;
			float f = Clamp( 1.0f - sqrtf( dx * dx + dy * dy ), 0.0f, 1.0f );
			f = f * f * ( 3.0f - 2.0f * f );
			const float n = sinf( dx * 5.1f + 2.0f * sinf( dy * 3.7f + 0.8f )) * sinf( dy * 5.9f + 2.0f * sinf( dx * 4.3f + 2.1f ));
			f = Clamp( f * ( 0.82f + 0.38f * n ), 0.0f, 1.0f );
			byte *p = &pixels[( y * N + x ) * 4];
			p[0] = p[1] = p[2] = 255;
			p[3] = (byte)( 255.0f * f );
		}
	}
	return gRenderAPI.GL_CreateTexture( name, N, N, pixels, (texFlags_t)( TF_NOMIPMAP | TF_CLAMP | TF_HAS_ALPHA ));
}

void GunSmoke_Draw( void )
{
	if( !cl_muzzle_smoke || !gRenderAPI.GL_Bind || !gRenderAPI.GL_FindTexture || !gRenderAPI.GL_CreateTexture )
		return;

	const float now = gEngfuncs.GetClientTime();
	const float dt = Clamp( now - g_flLastDraw, 0.0f, 0.1f );
	g_flLastDraw = now;

	if( cl_muzzle_smoke->value >= 1.0f )
	{
		for( int i = 1; i <= MAX_PLAYERS; i++ )
		{
			if( g_Guns[i].newShot || g_Guns[i].heat > 0.0f )
				Emit( i, &g_Guns[i], now );
		}
	}

	const float strength = Clamp( cl_muzzle_smoke_alpha->value, 0.0f, 2.0f );
	const float drag = expf( -3.2f * dt );
	Vector forward, right, up;
	bool begun = false;

	for( int i = 0; i < PUFF_MAX; i++ )
	{
		puff_t *p = &g_Puffs[i];
		if( !p->used )
			continue;

		const float t = ( now - p->born ) / p->life;
		if( t < 0.0f || t >= 1.0f )
		{
			p->used = false;
			continue;
		}

		p->pos = p->pos + p->vel * dt;
		p->vel.x *= drag;
		p->vel.y *= drag;
		p->vel.z = p->rise + ( p->vel.z - p->rise ) * drag; // khoi nong luon bay len

		// hien nhanh, tan cham, khong che mat khi o sat
		const float dist = ( p->pos - v_origin ).Length();
		float a = p->alpha * strength * min( 1.0f, t * 12.0f ) * ( 1.0f - t ) * ( 1.0f - 0.4f * t );
		a *= p->nearView ? Clamp(( dist - 10.0f ) / 12.0f, 0.0f, 1.0f ) : Clamp(( dist - 24.0f ) / 40.0f, 0.0f, 1.0f );
		if( a < 0.01f )
			continue;

		if( !begun )
		{
			const int tex = PuffTexture();
			if( tex <= 0 )
				return;
			begun = true;
			AngleVectors( v_angles, forward, right, up );
			gEngfuncs.pTriAPI->RenderMode( kRenderTransAlpha );
			gEngfuncs.pTriAPI->CullFace( TRI_NONE );
			gRenderAPI.GL_Bind( 0, tex );
			gEngfuncs.pTriAPI->Begin( TRI_QUADS );
		}

		const float size = p->size0 + ( p->size1 - p->size0 ) * sqrtf( t );
		const float angle = p->angle + p->spin * t;
		const Vector x = ( right * cosf( angle ) + up * sinf( angle )) * size;
		const Vector y = ( up * cosf( angle ) - right * sinf( angle )) * size;
		const float c = 0.86f * p->shade;

		Vector v;
		// mot mau cho ca hinh: engine dung GL_FLAT (xem tracer.cpp)
		gEngfuncs.pTriAPI->Color4f( c, c, min( 1.0f, c * 1.03f ), min( 1.0f, a ));
		gEngfuncs.pTriAPI->TexCoord2f( 0.0f, 0.0f ); v = p->pos - x - y; gEngfuncs.pTriAPI->Vertex3fv( v );
		gEngfuncs.pTriAPI->TexCoord2f( 1.0f, 0.0f ); v = p->pos + x - y; gEngfuncs.pTriAPI->Vertex3fv( v );
		gEngfuncs.pTriAPI->TexCoord2f( 1.0f, 1.0f ); v = p->pos + x + y; gEngfuncs.pTriAPI->Vertex3fv( v );
		gEngfuncs.pTriAPI->TexCoord2f( 0.0f, 1.0f ); v = p->pos - x + y; gEngfuncs.pTriAPI->Vertex3fv( v );
	}

	if( begun )
	{
		gEngfuncs.pTriAPI->End();
		gEngfuncs.pTriAPI->Color4f( 1.0f, 1.0f, 1.0f, 1.0f );
		gEngfuncs.pTriAPI->CullFace( TRI_FRONT );
		gEngfuncs.pTriAPI->RenderMode( kRenderNormal );
	}
}
