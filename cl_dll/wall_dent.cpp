// Walls dent and break through when shot (client side effect).
//
// Every bullet that hits a brush surface (world, func_wall, func_door, func_breakable...) adds
// damage to the nearest "damage region" on that surface. The region is drawn as a round mesh
// on the surface, textured with the SAME texture as the wall, the texture is pulled toward the
// center (stretched) and shaded like a bowl, so it looks like the wall was pushed in. More hits
// on the same spot make the dent wider and deeper. When the damage passes a limit (depends on
// how thick the wall is) the region opens a hole, and a crater appears on the other side.
// Players, bots and weapon models are never hit by this (only SOLID_BSP entities are).
//
// This is visual only: the server still blocks bullets and players like before.
//
//   cl_walldent          - 0 off, 1 on (default 1)
//   cl_walldent_max      - max damage regions on the map (default 64, oldest is reused)
//   cl_walldent_scale    - how fast dents grow (default 1)
//   cl_walldent_hole     - 0 never break through, 1 allow holes (default 1)
#include "hud.h"
#include "cl_util.h"
#include "const.h"
#include "com_model.h"
#include "entity_state.h"
#include "cl_entity.h"
#include "triangleapi.h"
#include "event_api.h"
#include "pm_defs.h"
#include "pmtrace.h"
#include "render_api.h"
#include "weapontype.h"
#include "wall_dent.h"

#include <string.h>
#include <math.h>

extern render_api_t gRenderAPI;
extern vec3_t v_origin;

#define WD_MAX_REGIONS	128
#define WD_MAX_MARKS	12
#define WD_RINGS		9
#define WD_SEGS		20
#define WD_MERGE_DIST	10.0f
#define WD_MAX_RADIUS	44.0f
#define WD_MAX_THICK	64.0f
#define WD_DRAW_DIST	2048.0f

struct wd_region_t
{
	bool	active;
	int	ent;		// entity index (0 = world)
	Vector	local;		// center, relative to entity origin
	Vector	angles;		// entity angles when created (dent hidden if they change)
	Vector	n, u, v;	// surface normal and two axes on the surface
	int	texnum;
	float	texW, texH;
	float	damage;
	float	maxRadius;	// limited by the size of the surface
	float	thickness;	// 0 = unknown / too thick to break
	float	holeAt;		// damage needed to break through
	bool	isBack;		// crater on the other side of a hole
	int	partner;	// back crater index, or -1
	int	numMarks;
	float	markU[WD_MAX_MARKS], markV[WD_MAX_MARKS];
	float	birth;
};

static wd_region_t g_Regions[WD_MAX_REGIONS];
static int g_iNextSlot = 0;

static cvar_t *g_pOn = NULL, *g_pMax, *g_pScale, *g_pHole;

// GL helpers (TriAPI forces alpha to 1 in most modes, so color is set directly)
typedef void (*PFN_GLENABLE)(unsigned int);
typedef void (*PFN_GLBLEND)(unsigned int, unsigned int);
typedef void (*PFN_GLDEPTHMASK)(unsigned char);
typedef void (*PFN_GLCOLOR4F)(float, float, float, float);
typedef void (*PFN_GLPOLYOFS)(float, float);
static PFN_GLENABLE glEnable_, glDisable_;
static PFN_GLBLEND glBlendFunc_;
static PFN_GLDEPTHMASK glDepthMask_;
static PFN_GLCOLOR4F glColor4f_;
static PFN_GLPOLYOFS glPolygonOffset_;

#define GL_BLEND_		0x0BE2
#define GL_POLY_OFS_FILL_	0x8037
#define GL_SRC_ALPHA_		0x0302
#define GL_ONE_MINUS_SRC_ALPHA_	0x0303

static void EnsureInit(void)
{
	if (g_pOn)
		return;

	g_pOn = CVAR_CREATE("cl_walldent", "1", FCVAR_ARCHIVE);
	g_pMax = CVAR_CREATE("cl_walldent_max", "64", FCVAR_ARCHIVE);
	g_pScale = CVAR_CREATE("cl_walldent_scale", "1", FCVAR_ARCHIVE);
	g_pHole = CVAR_CREATE("cl_walldent_hole", "1", FCVAR_ARCHIVE);

	if (gRenderAPI.GL_GetProcAddress)
	{
		glEnable_ = (PFN_GLENABLE)gRenderAPI.GL_GetProcAddress("glEnable");
		glDisable_ = (PFN_GLENABLE)gRenderAPI.GL_GetProcAddress("glDisable");
		glBlendFunc_ = (PFN_GLBLEND)gRenderAPI.GL_GetProcAddress("glBlendFunc");
		glDepthMask_ = (PFN_GLDEPTHMASK)gRenderAPI.GL_GetProcAddress("glDepthMask");
		glColor4f_ = (PFN_GLCOLOR4F)gRenderAPI.GL_GetProcAddress("glColor4f");
		glPolygonOffset_ = (PFN_GLPOLYOFS)gRenderAPI.GL_GetProcAddress("glPolygonOffset");
	}
}

void WallDent_Reset(void)
{
	memset(g_Regions, 0, sizeof(g_Regions));
	g_iNextSlot = 0;
}

// ---------------------------------------------------------------------------
// texture of the wall: name from the trace, GL texture found by name (cached)
// ---------------------------------------------------------------------------
#define WD_TEXCACHE 64
static struct { char name[32]; int texnum; } g_TexCache[WD_TEXCACHE];
static int g_iTexCache = 0;
static char g_szCacheMap[64];

static void BaseName(const char *in, char *out, int size)
{
	const char *p = in;
	for (const char *c = in; *c; c++)
		if (*c == '/' || *c == '\\')
			p = c + 1;
	if (*p == '#')
		p++;
	strncpy(out, p, size - 1);
	out[size - 1] = 0;
	char *dot = strrchr(out, '.');
	if (dot)
		*dot = 0;
}

static int FindWallTexture(const char *name)
{
	if (!name || !name[0] || !gRenderAPI.GL_FindTexture)
		return 0;

	// textures change on map change
	const char *map = gEngfuncs.pfnGetLevelName();
	if (map && strcmp(map, g_szCacheMap))
	{
		strncpy(g_szCacheMap, map, sizeof(g_szCacheMap) - 1);
		g_iTexCache = 0;
	}

	for (int i = 0; i < g_iTexCache; i++)
		if (!stricmp(g_TexCache[i].name, name))
			return g_TexCache[i].texnum;

	char buf[96];
	int tex = 0;
	static const char *fmts[] = { "#%s.mip", "%s.mip", "#%s", "%s" };
	for (int i = 0; i < 4 && tex <= 0; i++)
	{
		snprintf(buf, sizeof(buf), fmts[i], name);
		tex = gRenderAPI.GL_FindTexture(buf);
	}

	// wad textures can be stored with a path, look through the loaded textures once
	if (tex <= 0 && gRenderAPI.GL_TextureName)
	{
		char base[64];
		for (int i = 1; i < 4096; i++)
		{
			const char *tn = gRenderAPI.GL_TextureName(i);
			if (!tn || !tn[0])
				continue;
			BaseName(tn, base, sizeof(base));
			if (!stricmp(base, name))
			{
				tex = i;
				break;
			}
		}
	}

	if (tex < 0)
		tex = 0;

	int slot = g_iTexCache < WD_TEXCACHE ? g_iTexCache++ : (WD_TEXCACHE - 1);
	strncpy(g_TexCache[slot].name, name, sizeof(g_TexCache[slot].name) - 1);
	g_TexCache[slot].texnum = tex;
	return tex;
}

// ---------------------------------------------------------------------------
// geometry helpers
// ---------------------------------------------------------------------------
static float BulletDamage(int iBulletType)
{
	switch (iBulletType)
	{
	case BULLET_PLAYER_338MAG:	return 3.0f;	// awp
	case BULLET_PLAYER_762MM:	return 1.4f;	// ak, scout, g3sg1
	case BULLET_PLAYER_556MM:	return 1.1f;
	case BULLET_PLAYER_50AE:	return 1.6f;	// deagle
	case BULLET_PLAYER_BUCKSHOT:	return 0.45f;	// per pellet
	case BULLET_PLAYER_9MM:
	case BULLET_PLAYER_57MM:	return 0.7f;
	default:			return 0.8f;
	}
}

static void SurfaceAxes(const Vector &n, Vector &u, Vector &v)
{
	// same axes Hammer uses for world aligned textures
	float ax = fabs(n.x), ay = fabs(n.y), az = fabs(n.z);
	if (az >= ax && az >= ay)	{ u = Vector(1, 0, 0); v = Vector(0, -1, 0); }
	else if (ax >= ay)		{ u = Vector(0, 1, 0); v = Vector(0, 0, -1); }
	else				{ u = Vector(1, 0, 0); v = Vector(0, 0, -1); }
}

// is the point (on the plane of the hit) still on the same flat surface?
static bool OnSameSurface(const Vector &p, const Vector &n, int physent)
{
	pmtrace_t tr;
	Vector a = p + n * 2.0f, b = p - n * 2.0f;
	gEngfuncs.pEventAPI->EV_SetTraceHull(2);
	gEngfuncs.pEventAPI->EV_PlayerTrace(a, b, PM_STUDIO_IGNORE, -1, &tr);
	if (tr.startsolid || tr.fraction >= 1.0f || tr.ent != physent)
		return false;
	if (fabs(tr.fraction - 0.5f) > 0.15f)
		return false;
	return DotProduct(tr.plane.normal, n) > 0.95f;
}

static float MeasureMaxRadius(const Vector &pos, const Vector &n, const Vector &u, const Vector &v, int physent)
{
	float best = WD_MAX_RADIUS;
	for (int d = 0; d < 8; d++)
	{
		float a = d * (M_PI / 4.0f);
		Vector dir = u * cos(a) + v * sin(a);
		for (float r = 6.0f; r <= WD_MAX_RADIUS; r += 6.0f)
		{
			if (!OnSameSurface(pos + dir * r, n, physent))
			{
				best = min(best, r - 6.0f);
				break;
			}
		}
	}
	return max(best, 3.0f);
}

// distance to the other side of the wall, 0 if not found
static float MeasureThickness(const Vector &pos, const Vector &n, Vector &backPos, Vector &backNormal)
{
	pmtrace_t tr;
	for (float d = 4.0f; d <= WD_MAX_THICK; d += 4.0f)
	{
		Vector start = pos - n * d;
		if (gEngfuncs.PM_PointContents(start, NULL) == CONTENTS_SOLID)
			continue;
		gEngfuncs.pEventAPI->EV_SetTraceHull(2);
		gEngfuncs.pEventAPI->EV_PlayerTrace(start, pos + n * 1.0f, PM_STUDIO_IGNORE, -1, &tr);
		if (tr.startsolid || tr.allsolid || tr.fraction >= 1.0f || tr.fraction <= 0.0f)
			continue;
		backPos = tr.endpos;
		backNormal = tr.plane.normal;
		return (pos - backPos).Length();
	}
	return 0.0f;
}

static cl_entity_t *RegionEntity(const wd_region_t &r)
{
	return gEngfuncs.GetEntityByIndex(r.ent);
}

static int AllocRegion(int avoid)
{
	int limit = (int)g_pMax->value;
	if (limit < 4) limit = 4;
	if (limit > WD_MAX_REGIONS) limit = WD_MAX_REGIONS;

	for (int i = 0; i < limit; i++)
		if (!g_Regions[i].active)
			return i;

	// reuse the oldest one (and its back crater)
	int slot = g_iNextSlot % limit;
	g_iNextSlot++;
	if (slot == avoid)
	{
		slot = g_iNextSlot % limit;
		g_iNextSlot++;
	}
	if (g_Regions[slot].partner >= 0)
		g_Regions[g_Regions[slot].partner].active = false;
	for (int i = 0; i < WD_MAX_REGIONS; i++)
		if (g_Regions[i].active && g_Regions[i].partner == slot)
			g_Regions[i].partner = -1;
	return slot;
}

static int CreateRegion(int ent, int physent, const Vector &world, const Vector &n, int texnum, bool isBack, int avoid = -1)
{
	int slot = AllocRegion(avoid);
	wd_region_t &r = g_Regions[slot];
	memset(&r, 0, sizeof(r));

	cl_entity_t *e = gEngfuncs.GetEntityByIndex(ent);
	Vector org = e ? Vector(e->origin) : Vector(0, 0, 0);

	r.active = true;
	r.ent = ent;
	r.local = world - org;
	r.angles = e ? Vector(e->angles) : Vector(0, 0, 0);
	r.n = n;
	SurfaceAxes(n, r.u, r.v);
	r.texnum = texnum;
	r.texW = texnum ? (float)gRenderAPI.RenderGetParm(PARM_TEX_SRC_WIDTH, texnum) : 64.0f;
	r.texH = texnum ? (float)gRenderAPI.RenderGetParm(PARM_TEX_SRC_HEIGHT, texnum) : 64.0f;
	if (r.texW < 8) r.texW = 64;
	if (r.texH < 8) r.texH = 64;
	r.maxRadius = MeasureMaxRadius(world, n, r.u, r.v, physent);
	r.isBack = isBack;
	r.partner = -1;
	r.birth = gEngfuncs.GetClientTime();
	return slot;
}

// radius / depth / hole from damage
static void RegionShape(const wd_region_t &r, float &radius, float &depth, float &hole)
{
	float dmg = r.damage * g_pScale->value;
	radius = min(r.maxRadius, 2.5f + sqrtf(dmg) * 5.5f);
	depth = min(radius * 0.55f, 1.0f + dmg * 0.9f);
	if (r.thickness > 0.0f)
		depth = min(depth, r.thickness * (r.isBack ? 0.4f : 0.9f));
	hole = 0.0f;

	bool broken = r.holeAt > 0.0f && r.damage >= r.holeAt;
	if (broken && g_pHole->value)
		hole = min(radius * 0.6f, 3.0f + (r.damage - r.holeAt) * 0.6f);
}

void WallDent_AddHit(pmtrace_t *pTrace, int iBulletType)
{
	EnsureInit();
	if (!g_pOn->value || !pTrace || pTrace->fraction >= 1.0f || pTrace->allsolid)
		return;

	physent_t *pe = gEngfuncs.pEventAPI->EV_GetPhysent(pTrace->ent);
	if (!pe || pe->solid != SOLID_BSP)	// players, bots, weapons are never SOLID_BSP
		return;
	if (pe->rendermode != kRenderNormal)	// glass and other see-through brushes
		return;

	const int ent = pe->info;
	Vector n = pTrace->plane.normal;
	Vector pos = pTrace->endpos;
	if (n.Length() < 0.5f)
		return;

	cl_entity_t *e = gEngfuncs.GetEntityByIndex(ent);
	Vector org = e ? Vector(e->origin) : Vector(0, 0, 0);
	if (e && ent != 0 && (fabs(e->angles[0]) + fabs(e->angles[1]) + fabs(e->angles[2])) > 0.01f)
		return;	// rotated brush (door already turned): skip, local space would be wrong

	const float dmg = BulletDamage(iBulletType);

	// find a region on the same surface close enough
	int best = -1;
	float bestDist = 1e9f;
	for (int i = 0; i < WD_MAX_REGIONS; i++)
	{
		wd_region_t &r = g_Regions[i];
		if (!r.active || r.ent != ent || DotProduct(r.n, n) < 0.9f)
			continue;
		Vector c = r.local + org;
		if (fabs(DotProduct(pos - c, n)) > 2.0f)
			continue;
		float radius, depth, hole;
		RegionShape(r, radius, depth, hole);
		float d = (pos - c).Length();
		if (d < radius + WD_MERGE_DIST && d < bestDist)
		{
			best = i;
			bestDist = d;
		}
	}

	if (best < 0)
	{
		Vector a = pos + n * 4.0f, b = pos - n * 4.0f;
		const char *texname = gEngfuncs.pEventAPI->EV_TraceTexture(pTrace->ent, a, b);
		if (texname && (!strnicmp(texname, "sky", 3) || texname[0] == '!' || texname[0] == '*'))
			return;	// sky / water
		int texnum = FindWallTexture(texname);
		if (!texnum)
			return;	// unknown texture: just keep the normal decal
		best = CreateRegion(ent, pTrace->ent, pos, n, texnum, false);

		Vector backPos, backN;
		wd_region_t &r = g_Regions[best];
		r.thickness = MeasureThickness(pos, n, backPos, backN);
		r.holeAt = r.thickness > 0.0f ? max(10.0f, min(60.0f, 4.0f + r.thickness * 1.6f)) : 0.0f;
	}

	wd_region_t &r = g_Regions[best];
	Vector c = r.local + org;

	// center slowly moves toward where bullets land
	float w = dmg / (r.damage + dmg);
	Vector off = pos - c;
	off = off - n * DotProduct(off, n);
	r.local = r.local + off * (w * 0.5f);
	r.damage += dmg;

	// bullet mark (kept on top of the dent)
	Vector mc = r.local + org;
	float mu = DotProduct(pos - mc, r.u), mv = DotProduct(pos - mc, r.v);
	int mi = r.numMarks < WD_MAX_MARKS ? r.numMarks++ : (int)(r.damage * 7.0f) % WD_MAX_MARKS;
	r.markU[mi] = mu;
	r.markV[mi] = mv;

	// the other side: starts to crack near the limit, then opens
	if (!r.isBack && r.holeAt > 0.0f && r.damage >= r.holeAt * 0.7f && g_pHole->value)
	{
		Vector backPos, backN;
		if (r.partner < 0 && MeasureThickness(mc, n, backPos, backN) > 0.0f)
		{
			pmtrace_t bt;
			Vector bs = backPos + backN * 4.0f, be = backPos - backN * 4.0f;
			gEngfuncs.pEventAPI->EV_SetTraceHull(2);
			gEngfuncs.pEventAPI->EV_PlayerTrace(bs, be, PM_STUDIO_IGNORE, -1, &bt);
			physent_t *bpe = bt.fraction < 1.0f ? gEngfuncs.pEventAPI->EV_GetPhysent(bt.ent) : NULL;
			if (bpe && bpe->solid == SOLID_BSP)
			{
				const char *bname = gEngfuncs.pEventAPI->EV_TraceTexture(bt.ent, bs, be);
				int btex = FindWallTexture(bname);
				if (btex)
				{
					int b = CreateRegion(bpe->info, bt.ent, bt.endpos, bt.plane.normal, btex, true, best);
					g_Regions[b].thickness = r.thickness;
					g_Regions[b].holeAt = r.holeAt;
					r.partner = b;
				}
			}
		}
		if (r.partner >= 0 && g_Regions[r.partner].active)
		{
			// back crater is wider than the entry (spall)
			wd_region_t &b = g_Regions[r.partner];
			b.damage = r.damage;
			b.maxRadius = min(b.maxRadius, r.maxRadius * 1.3f + 4.0f);
		}
	}
}

// ---------------------------------------------------------------------------
// drawing
// ---------------------------------------------------------------------------
static inline float Profile(float t)		// depth of the bowl, 1 in the middle, 0 at the rim
{
	float k = 1.0f - t * t;
	return k > 0.0f ? k * sqrtf(k) : 0.0f;
}

static inline float ProfileSlope(float t)	// d(Profile)/dt
{
	float k = 1.0f - t * t;
	return k > 0.0f ? -3.0f * t * sqrtf(k) : 0.0f;
}

static void DrawRegion(const wd_region_t &r, const Vector &c)
{
	float radius, depth, hole;
	RegionShape(r, radius, depth, hole);
	if (radius < 1.0f)
		return;

	// skip if far away or behind the surface
	Vector toEye = Vector(v_origin) - c;
	if (DotProduct(toEye, r.n) <= 0.0f || toEye.Length() > WD_DRAW_DIST)
		return;

	float light[3] = { 255, 255, 255 };
	Vector lp = c + r.n * 2.0f;
	gEngfuncs.pTriAPI->LightAtPoint(lp, light);
	float lr = min(1.0f, light[0] / 200.0f), lg = min(1.0f, light[1] / 200.0f), lb = min(1.0f, light[2] / 200.0f);

	// stretch: deeper dent pulls the texture more toward the center
	float stretch = min(0.8f, 0.25f + depth / radius);
	float power = 1.0f / (1.0f - 0.6f * stretch);

	// fake light from above and in front of the wall
	Vector L = Vector(0, 0, 1) * 0.75f + r.n * 0.65f;
	L = L.Normalize();
	float flat = max(0.2f, DotProduct(r.n, L));

	float ru[WD_RINGS + 1];
	float tmin = hole > 0.0f ? hole / radius : 0.0f;
	for (int i = 0; i <= WD_RINGS; i++)
		ru[i] = tmin + (1.0f - tmin) * (float)i / WD_RINGS;

	gRenderAPI.GL_Bind(0, r.texnum);

	for (int i = 0; i < WD_RINGS; i++)
	{
		gEngfuncs.pTriAPI->Begin(TRI_TRIANGLE_STRIP);
		for (int s = 0; s <= WD_SEGS; s++)
		{
			float a = (float)s / WD_SEGS * 2.0f * M_PI;
			// slightly uneven edge so it does not look like a perfect circle
			float wob = 1.0f + 0.10f * sinf(a * 5.0f + r.birth) + 0.06f * sinf(a * 11.0f + r.birth * 2.0f);
			Vector dir = r.u * cosf(a) + r.v * sinf(a);

			for (int k = 1; k >= 0; k--)
			{
				float t = ru[i + k];
				float rr = t * radius * wob;
				Vector p = c + dir * rr + r.n * 0.1f;

				// texture: sample closer to the center = stretched
				float sr = powf(t, power) * radius * wob;
				Vector sp = c + dir * sr;
				float tu = DotProduct(sp, r.u) / r.texW;
				float tv = DotProduct(sp, r.v) / r.texH;

				// shading of the bowl
				float z = depth * Profile(t);
				float slope = depth * ProfileSlope(t) / radius;		// dz/dr
				Vector N = r.n - dir * slope;				// inward facing sides
				N = N.Normalize();
				float shade = DotProduct(N, L) / flat;
				shade = shade * (1.0f - 0.35f * z / max(1.0f, WD_MAX_THICK * 0.25f));
				if (shade < 0.15f) shade = 0.15f;
				if (shade > 1.5f) shade = 1.5f;

				// chipped rim: a bit brighter / dusty near the edge
				float rim = (t > 0.78f && t < 0.95f) ? 0.12f : 0.0f;

				float alpha = t < 0.72f ? 1.0f : max(0.0f, (1.0f - t) / 0.28f);
				float cr = min(1.0f, shade * lr + rim), cg = min(1.0f, shade * lg + rim), cb = min(1.0f, shade * lb + rim);

				if (glColor4f_)
					glColor4f_(cr, cg, cb, alpha);
				else
					gEngfuncs.pTriAPI->Color4f(cr, cg, cb, alpha);
				gEngfuncs.pTriAPI->TexCoord2f(tu, tv);
				gEngfuncs.pTriAPI->Vertex3fv(p);
			}
		}
		gEngfuncs.pTriAPI->End();
	}

	// hole: dark tunnel going into the wall
	if (hole > 0.0f)
	{
		gEngfuncs.pTriAPI->Begin(TRI_TRIANGLE_STRIP);
		for (int s = 0; s <= WD_SEGS; s++)
		{
			float a = (float)s / WD_SEGS * 2.0f * M_PI;
			float wob = 1.0f + 0.18f * sinf(a * 7.0f + r.birth) + 0.1f * sinf(a * 3.0f);
			Vector dir = r.u * cosf(a) + r.v * sinf(a);
			Vector outer = c + dir * (hole * wob) + r.n * 0.12f;
			Vector inner = c + dir * (hole * wob * 0.15f) + r.n * 0.12f;
			Vector sp = c + dir * (hole * 0.3f);
			float tu = DotProduct(sp, r.u) / r.texW, tv = DotProduct(sp, r.v) / r.texH;

			if (glColor4f_) glColor4f_(0.18f * lr, 0.15f * lg, 0.13f * lb, 1.0f);
			gEngfuncs.pTriAPI->TexCoord2f(tu, tv);
			gEngfuncs.pTriAPI->Vertex3fv(outer);
			if (glColor4f_) glColor4f_(0.0f, 0.0f, 0.0f, 1.0f);
			gEngfuncs.pTriAPI->TexCoord2f(tu, tv);
			gEngfuncs.pTriAPI->Vertex3fv(inner);
		}
		gEngfuncs.pTriAPI->End();

		gEngfuncs.pTriAPI->Begin(TRI_TRIANGLE_FAN);
		if (glColor4f_) glColor4f_(0.0f, 0.0f, 0.0f, 1.0f);
		gEngfuncs.pTriAPI->TexCoord2f(0, 0);
		Vector cc = c + r.n * 0.12f;
		gEngfuncs.pTriAPI->Vertex3fv(cc);
		for (int s = WD_SEGS; s >= 0; s--)
		{
			float a = (float)s / WD_SEGS * 2.0f * M_PI;
			float wob = 1.0f + 0.18f * sinf(a * 7.0f + r.birth) + 0.1f * sinf(a * 3.0f);
			Vector p = c + (r.u * cosf(a) + r.v * sinf(a)) * (hole * wob * 0.15f) + r.n * 0.12f;
			gEngfuncs.pTriAPI->TexCoord2f(0, 0);
			gEngfuncs.pTriAPI->Vertex3fv(p);
		}
		gEngfuncs.pTriAPI->End();
	}

	// bullet marks on top (the dent covers the engine decals)
	if (!r.isBack && gHUD.m_WhiteTex > 0)
	{
		gRenderAPI.GL_Bind(0, gHUD.m_WhiteTex);
		for (int m = 0; m < r.numMarks; m++)
		{
			float mu = r.markU[m], mv = r.markV[m];
			float d = sqrtf(mu * mu + mv * mv);
			if (hole > 0.0f && d < hole)
				continue;
			// mark sits on the stretched surface: pull it toward the center like the texture
			float t = min(1.0f, d / radius);
			float scale = t > 0.001f ? powf(t, 1.0f / power) / t : 1.0f;
			Vector mcen = c + (r.u * mu + r.v * mv) * min(scale, 1.0f) + r.n * 0.15f;
			const float ms = 0.9f;
			gEngfuncs.pTriAPI->Begin(TRI_TRIANGLE_FAN);
			if (glColor4f_) glColor4f_(0.05f, 0.04f, 0.035f, 0.9f);
			gEngfuncs.pTriAPI->Vertex3fv(mcen);
			for (int s = 8; s >= 0; s--)
			{
				float a = (float)s / 8 * 2.0f * M_PI;
				Vector p = mcen + (r.u * cosf(a) + r.v * sinf(a)) * ms;
				gEngfuncs.pTriAPI->Vertex3fv(p);
			}
			gEngfuncs.pTriAPI->End();
		}
	}
}

void WallDent_DrawTransparent(void)
{
	EnsureInit();
	if (!g_pOn->value)
		return;

	bool any = false;
	for (int i = 0; i < WD_MAX_REGIONS && !any; i++)
		any = g_Regions[i].active;
	if (!any)
		return;

	gEngfuncs.pTriAPI->RenderMode(kRenderTransTexture);
	gEngfuncs.pTriAPI->CullFace(TRI_NONE);
	if (glEnable_ && glBlendFunc_)
	{
		glEnable_(GL_BLEND_);
		glBlendFunc_(GL_SRC_ALPHA_, GL_ONE_MINUS_SRC_ALPHA_);
	}
	if (glDepthMask_)
		glDepthMask_(0);
	if (glEnable_ && glPolygonOffset_)
	{
		glEnable_(GL_POLY_OFS_FILL_);
		glPolygonOffset_(-1.0f, -2.0f);
	}

	for (int i = 0; i < WD_MAX_REGIONS; i++)
	{
		wd_region_t &r = g_Regions[i];
		if (!r.active)
			continue;

		Vector org(0, 0, 0);
		if (r.ent != 0)
		{
			cl_entity_t *e = RegionEntity(r);
			if (!e || !e->model)
			{
				r.active = false;	// broken / removed entity
				continue;
			}
			cl_entity_t *local = gEngfuncs.GetLocalPlayer();
			if (local && e->curstate.messagenum < local->curstate.messagenum)
				continue;	// not visible this frame
			if (e->curstate.effects & EF_NODRAW)
				continue;
			if ((Vector(e->angles) - r.angles).Length() > 0.5f)
				continue;	// turned (rotating door)
			org = e->origin;
		}

		DrawRegion(r, r.local + org);
	}

	if (glDisable_ && glPolygonOffset_)
	{
		glPolygonOffset_(0.0f, 0.0f);
		glDisable_(GL_POLY_OFS_FILL_);
	}
	if (glDepthMask_)
		glDepthMask_(1);
	if (glColor4f_)
		glColor4f_(1, 1, 1, 1);
	gEngfuncs.pTriAPI->RenderMode(kRenderNormal);
}
