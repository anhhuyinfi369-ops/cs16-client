// Walls dent and break through when shot (client side effect).
//
// Every bullet that hits a brush surface (world, func_wall, func_door, func_breakable...) adds
// damage to the nearest "damage region" on that surface. Each region is a real 3D cavity
// (a bowl going INTO the wall, then a tunnel when it breaks through). Its surface uses the
// texture of the wall with the same texture mapping as the wall face (read from the engine
// surface), so at the edge it continues the wall exactly, and on the steep sides of the bowl
// the texture is stretched. More hits on the same spot make the cavity wider and deeper,
// until it goes through the wall and a crater appears on the other side.
// Players, bots and weapon models are never affected (only SOLID_BSP entities are).
//
// How it is drawn: the wall is already in the depth buffer, so geometry behind the wall
// can not be seen. Each vertex of the cavity is moved along the line to the eye until it is
// just in front of the wall plane: on screen it lands exactly where the real 3D point would
// be, so the cavity looks really sunk into the wall, and anything in front of the wall
// (players, boxes) still hides it correctly.
//
// This is visual only: the server still blocks bullets and players like before.
//
//   cl_walldent          - 0 off, 1 on (default 1)
//   cl_walldent_max      - max damage regions on the map (default 64, oldest is reused)
//   cl_walldent_scale    - how fast dents grow (default 1)
//   cl_walldent_hole     - 0 never break through, 1 allow holes (default 1)
//   cl_walldent_light    - brightness of the cavity, to match the wall (default 1)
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
#define WD_MAX_MARKS	16
#define WD_RINGS		10
#define WD_SEGS		24
#define WD_MERGE_DIST	14.0f
#define WD_MAX_RADIUS	40.0f
#define WD_MAX_THICK	64.0f
#define WD_DRAW_DIST	2048.0f
#define WD_EPS		0.05f	// how far in front of the wall plane the cavity is drawn (close up)

// ---------------------------------------------------------------------------
// Xash3D FWGS structures (engine layout, the com_model.h of this sdk is the GoldSrc one)
// They are only used after a check that the data looks right.
// ---------------------------------------------------------------------------
struct wd_plane_t	{ vec3_t normal; float dist; byte type, signbits, pad[2]; };
struct wd_texture_t	{ char name[16]; unsigned int width, height; int gl_texturenum; };
struct wd_texinfo_t	{ float vecs[2][4]; void *faceinfo; wd_texture_t *texture; int flags; };
struct wd_surface_t
{
	int visframe;
	wd_plane_t *plane;
	int flags;
	int firstedge, numedges;
	short texturemins[2], extents[2];
	int light_s, light_t;
	void *polys;
	void *texturechain;
	wd_texinfo_t *texinfo;
};

// event api with the Xash3D extension (EV_TraceSurface)
struct wd_event_api_t
{
	event_api_t base;
	void (*EV_PlayerTraceExt)(float *start, float *end, int traceFlags, int (*pfnIgnore)(struct physent_s *pe), struct pmtrace_s *tr);
	const char *(*EV_SoundForIndex)(int index);
	struct msurface_s *(*EV_TraceSurface)(int ground, float *vstart, float *vend);
};

struct wd_region_t
{
	bool	active;
	int	ent;		// entity index (0 = world)
	Vector	local;		// center, relative to entity origin
	Vector	angles;		// entity angles when created (hidden if they change)
	Vector	n, u, v;	// surface normal and two axes on the surface
	float	vecs[2][4];	// texture mapping of the wall face (entity space)
	int	texnum;
	float	texW, texH;
	float	damage;
	float	maxRadius;	// limited by the size of the face
	float	thickness;	// 0 = unknown / too thick to break
	float	holeAt;		// damage needed to break through
	bool	isBack;		// crater on the other side of a hole
	int	partner;	// back crater index, or -1
	float	seed;
	int	numMarks;
	float	markU[WD_MAX_MARKS], markV[WD_MAX_MARKS];
	Vector	backLight;	// light on the other side (seen through the hole)
};

static wd_region_t g_Regions[WD_MAX_REGIONS];
static int g_iNextSlot = 0;

static cvar_t *g_pOn = NULL, *g_pMax, *g_pScale, *g_pHole, *g_pLight;

typedef void (*PFN_GLENABLE)(unsigned int);
typedef void (*PFN_GLPOLYOFS)(float, float);
static PFN_GLENABLE glEnable_, glDisable_;
static PFN_GLPOLYOFS glPolygonOffset_;
#define GL_POLY_OFS_FILL_	0x8037

static void EnsureInit(void)
{
	if (g_pOn)
		return;

	g_pOn = CVAR_CREATE("cl_walldent", "1", FCVAR_ARCHIVE);
	g_pMax = CVAR_CREATE("cl_walldent_max", "64", FCVAR_ARCHIVE);
	g_pScale = CVAR_CREATE("cl_walldent_scale", "1", FCVAR_ARCHIVE);
	g_pHole = CVAR_CREATE("cl_walldent_hole", "1", FCVAR_ARCHIVE);
	g_pLight = CVAR_CREATE("cl_walldent_light", "1", FCVAR_ARCHIVE);

	if (gRenderAPI.GL_GetProcAddress)
	{
		glEnable_ = (PFN_GLENABLE)gRenderAPI.GL_GetProcAddress("glEnable");
		glDisable_ = (PFN_GLENABLE)gRenderAPI.GL_GetProcAddress("glDisable");
		glPolygonOffset_ = (PFN_GLPOLYOFS)gRenderAPI.GL_GetProcAddress("glPolygonOffset");
	}
}

void WallDent_Reset(void)
{
	memset(g_Regions, 0, sizeof(g_Regions));
	g_iNextSlot = 0;
}

// ---------------------------------------------------------------------------
// texture lookup by name (fallback when the surface can not be read)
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
// texture info of the face that was hit
// ---------------------------------------------------------------------------
struct wd_texmap_t
{
	int texnum;
	float texW, texH;
	float vecs[2][4];
	bool exact;
};

static bool GetFaceTexture(int physent, const Vector &pos, const Vector &n, wd_texmap_t &out)
{
	Vector a = pos + n * 4.0f, b = pos - n * 4.0f;
	const char *texname = gEngfuncs.pEventAPI->EV_TraceTexture(physent, a, b);
	if (!texname || !texname[0])
		return false;
	if (!strnicmp(texname, "sky", 3) || texname[0] == '!' || texname[0] == '*')
		return false;	// sky / water

	memset(&out, 0, sizeof(out));

	// exact mapping from the engine surface (Xash3D extension)
	wd_event_api_t *ev = (wd_event_api_t *)gEngfuncs.pEventAPI;
	wd_surface_t *surf = ev->EV_TraceSurface ? (wd_surface_t *)ev->EV_TraceSurface(physent, a, b) : NULL;
	if (surf && surf->plane && surf->texinfo && surf->texinfo->texture)
	{
		wd_texinfo_t *ti = surf->texinfo;
		wd_texture_t *tx = ti->texture;
		char tname[17];
		memcpy(tname, tx->name, 16);
		tname[16] = 0;

		bool planeOk = fabs(DotProduct(surf->plane->normal, n)) > 0.98f;
		bool nameOk = !stricmp(tname, texname);
		bool sizeOk = tx->width >= 4 && tx->width <= 4096 && tx->height >= 4 && tx->height <= 4096;
		float l0 = Vector(ti->vecs[0][0], ti->vecs[0][1], ti->vecs[0][2]).Length();
		float l1 = Vector(ti->vecs[1][0], ti->vecs[1][1], ti->vecs[1][2]).Length();
		bool vecOk = l0 > 0.01f && l0 < 100.0f && l1 > 0.01f && l1 < 100.0f;

		if (planeOk && nameOk && sizeOk && vecOk)
		{
			memcpy(out.vecs, ti->vecs, sizeof(out.vecs));
			out.texW = (float)tx->width;
			out.texH = (float)tx->height;
			out.exact = true;

			int gl = tx->gl_texturenum;
			const char *gn = (gl > 0 && gRenderAPI.GL_TextureName) ? gRenderAPI.GL_TextureName(gl) : NULL;
			char base[64];
			if (gn)
				BaseName(gn, base, sizeof(base));
			out.texnum = (gn && !stricmp(base, tname)) ? gl : FindWallTexture(tname);
			return out.texnum > 0;
		}
	}

	// fallback: world aligned mapping (like Hammer default), scale 1
	out.texnum = FindWallTexture(texname);
	if (!out.texnum)
		return false;
	out.texW = (float)gRenderAPI.RenderGetParm(PARM_TEX_SRC_WIDTH, out.texnum);
	out.texH = (float)gRenderAPI.RenderGetParm(PARM_TEX_SRC_HEIGHT, out.texnum);
	if (out.texW < 8) out.texW = 64;
	if (out.texH < 8) out.texH = 64;
	float ax = fabs(n.x), ay = fabs(n.y), az = fabs(n.z);
	Vector u, v;
	if (az >= ax && az >= ay)	{ u = Vector(1, 0, 0); v = Vector(0, -1, 0); }
	else if (ax >= ay)		{ u = Vector(0, 1, 0); v = Vector(0, 0, -1); }
	else				{ u = Vector(1, 0, 0); v = Vector(0, 0, -1); }
	for (int i = 0; i < 3; i++)
	{
		out.vecs[0][i] = u[i];
		out.vecs[1][i] = v[i];
	}
	return true;
}

// ---------------------------------------------------------------------------
// helpers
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

static void PlaneAxes(const Vector &n, Vector &u, Vector &v)
{
	u = CrossProduct(fabs(n.z) < 0.9f ? Vector(0, 0, 1) : Vector(1, 0, 0), n).Normalize();
	v = CrossProduct(n, u);
}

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
		Vector dir = u * cosf(a) + v * sinf(a);
		for (float r = 5.0f; r <= WD_MAX_RADIUS; r += 5.0f)
		{
			if (!OnSameSurface(pos + dir * r, n, physent))
			{
				best = min(best, r - 5.0f);
				break;
			}
		}
	}
	return max(best, 3.0f);
}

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

static int AllocRegion(int avoid)
{
	int limit = (int)g_pMax->value;
	if (limit < 4) limit = 4;
	if (limit > WD_MAX_REGIONS) limit = WD_MAX_REGIONS;

	for (int i = 0; i < limit; i++)
		if (!g_Regions[i].active)
			return i;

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

static Vector EntityOrigin(int ent)
{
	cl_entity_t *e = ent ? gEngfuncs.GetEntityByIndex(ent) : NULL;
	return e ? Vector(e->origin) : Vector(0, 0, 0);
}

static int CreateRegion(int ent, int physent, const Vector &world, const Vector &n, const wd_texmap_t &tm, bool isBack, int avoid = -1)
{
	int slot = AllocRegion(avoid);
	wd_region_t &r = g_Regions[slot];
	memset(&r, 0, sizeof(r));

	cl_entity_t *e = ent ? gEngfuncs.GetEntityByIndex(ent) : NULL;
	Vector org = e ? Vector(e->origin) : Vector(0, 0, 0);

	r.active = true;
	r.ent = ent;
	r.local = world - org;
	r.angles = e ? Vector(e->angles) : Vector(0, 0, 0);
	r.n = n;
	PlaneAxes(n, r.u, r.v);
	r.texnum = tm.texnum;
	r.texW = tm.texW;
	r.texH = tm.texH;
	memcpy(r.vecs, tm.vecs, sizeof(r.vecs));
	r.maxRadius = MeasureMaxRadius(world, n, r.u, r.v, physent);
	r.isBack = isBack;
	r.partner = -1;
	r.seed = gEngfuncs.pfnRandomFloat(0.0f, 100.0f);
	r.backLight = Vector(0, 0, 0);
	return slot;
}

// radius / depth / hole radius from damage
static void RegionShape(const wd_region_t &r, float &radius, float &depth, float &hole)
{
	float dmg = r.damage * g_pScale->value;
	radius = min(r.maxRadius, 3.0f + sqrtf(dmg) * 5.0f);
	depth = min(radius * 0.6f, 0.8f + dmg * 0.8f);
	if (r.thickness > 0.0f)
		depth = min(depth, r.thickness * (r.isBack ? 0.35f : 0.85f));
	else
		depth = min(depth, 16.0f);
	hole = 0.0f;

	if (r.holeAt > 0.0f && r.damage >= r.holeAt && g_pHole->value)
		hole = min(radius * 0.6f, 3.0f + (r.damage - r.holeAt) * 0.5f);
}

// two regions on the same face that touch become one
static void MergeOverlaps(int keep)
{
	wd_region_t &k = g_Regions[keep];
	for (int i = 0; i < WD_MAX_REGIONS; i++)
	{
		wd_region_t &o = g_Regions[i];
		if (i == keep || !o.active || o.ent != k.ent || o.isBack != k.isBack || DotProduct(o.n, k.n) < 0.98f)
			continue;
		if (fabs(DotProduct(o.local - k.local, k.n)) > 2.0f)
			continue;
		float r1, d1, h1, r2, d2, h2;
		RegionShape(k, r1, d1, h1);
		RegionShape(o, r2, d2, h2);
		if ((o.local - k.local).Length() > (r1 + r2) * 0.75f)
			continue;

		float w = o.damage / (k.damage + o.damage);
		k.local = k.local + (o.local - k.local) * w;
		k.damage += o.damage;
		k.maxRadius = max(k.maxRadius, o.maxRadius);
		if (k.partner < 0 && o.partner >= 0)
		{
			k.partner = o.partner;
			o.partner = -1;
		}
		if (o.partner >= 0)
			g_Regions[o.partner].active = false;
		o.active = false;
	}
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

	cl_entity_t *e = ent ? gEngfuncs.GetEntityByIndex(ent) : NULL;
	Vector org = e ? Vector(e->origin) : Vector(0, 0, 0);
	if (e && (fabs(e->angles[0]) + fabs(e->angles[1]) + fabs(e->angles[2])) > 0.01f)
		return;	// rotated brush (door already turned): skip

	const float dmg = BulletDamage(iBulletType);

	// nearest region on the same face
	int best = -1;
	float bestDist = 1e9f;
	for (int i = 0; i < WD_MAX_REGIONS; i++)
	{
		wd_region_t &r = g_Regions[i];
		if (!r.active || r.ent != ent || DotProduct(r.n, n) < 0.98f)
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
		wd_texmap_t tm;
		if (!GetFaceTexture(pTrace->ent, pos, n, tm))
			return;	// unknown texture: keep only the normal decal
		best = CreateRegion(ent, pTrace->ent, pos, n, tm, false);

		Vector backPos, backN;
		wd_region_t &r = g_Regions[best];
		r.thickness = MeasureThickness(pos, n, backPos, backN);
		r.holeAt = r.thickness > 0.0f ? max(10.0f, min(60.0f, 4.0f + r.thickness * 1.6f)) : 0.0f;
		if (r.thickness > 0.0f)
		{
			float l[3] = { 0, 0, 0 };
			Vector lp = backPos + backN * 4.0f;
			gEngfuncs.pTriAPI->LightAtPoint(lp, l);
			r.backLight = Vector(l[0], l[1], l[2]);
		}
	}

	wd_region_t &r = g_Regions[best];
	Vector c = r.local + org;

	// center slowly moves toward where bullets land
	float w = dmg / (r.damage + dmg);
	Vector off = pos - c;
	off = off - n * DotProduct(off, n);
	r.local = r.local + off * (w * 0.5f);
	r.damage += dmg;

	Vector mc = r.local + org;
	int mi = r.numMarks < WD_MAX_MARKS ? r.numMarks++ : (int)(r.damage * 7.0f) % WD_MAX_MARKS;
	r.markU[mi] = DotProduct(pos - mc, r.u);
	r.markV[mi] = DotProduct(pos - mc, r.v);

	MergeOverlaps(best);

	// the other side: cracks near the limit, then opens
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
			wd_texmap_t btm;
			if (bpe && bpe->solid == SOLID_BSP && GetFaceTexture(bt.ent, bt.endpos, bt.plane.normal, btm))
			{
				int b = CreateRegion(bpe->info, bt.ent, bt.endpos, bt.plane.normal, btm, true, best);
				g_Regions[b].thickness = r.thickness;
				g_Regions[b].holeAt = r.holeAt;
				float l[3] = { 0, 0, 0 };
				Vector lp = mc + n * 4.0f;
				gEngfuncs.pTriAPI->LightAtPoint(lp, l);
				g_Regions[b].backLight = Vector(l[0], l[1], l[2]);
				r.partner = b;
			}
		}
		if (r.partner >= 0 && g_Regions[r.partner].active)
		{
			wd_region_t &b = g_Regions[r.partner];
			b.damage = r.damage;
			b.maxRadius = min(b.maxRadius, r.maxRadius * 1.3f + 4.0f);
		}
	}
}

// ---------------------------------------------------------------------------
// drawing
// ---------------------------------------------------------------------------
struct wd_vert_t
{
	Vector p;	// real 3D point (may be inside the wall)
	Vector n;	// surface normal of the cavity (pointing out of the material)
	float shade;	// extra darkening (deep parts, tunnel)
};

struct wd_draw_t
{
	const wd_region_t *r;
	Vector c, org, eye;
	float h;		// eye height above the wall plane
	float eps;		// how far in front of the plane it is drawn (grows with distance)
	float lr, lg, lb;	// light of the wall
	Vector L;		// fake light direction
	float flat;
};

// move a point along the eye ray to just in front of the wall plane
static inline Vector ProjectToPlane(const wd_draw_t &d, const Vector &p)
{
	float z = DotProduct(p - d.c, d.r->n);	// <= 0 inside the wall
	float k = (d.h - d.eps) / (d.h - z);
	return d.eye + (p - d.eye) * k;
}

static inline void EmitVertex(const wd_draw_t &d, const wd_vert_t &v)
{
	const wd_region_t &r = *d.r;
	Vector lp = v.p - d.org;	// texture mapping is in entity space
	float tu = (DotProduct(lp, Vector(r.vecs[0][0], r.vecs[0][1], r.vecs[0][2])) + r.vecs[0][3]) / r.texW;
	float tv = (DotProduct(lp, Vector(r.vecs[1][0], r.vecs[1][1], r.vecs[1][2])) + r.vecs[1][3]) / r.texH;

	float s = DotProduct(v.n, d.L) / d.flat;
	if (s < 0.3f) s = 0.3f;
	if (s > 1.35f) s = 1.35f;
	s *= v.shade;

	int cr = (int)(min(1.0f, s * d.lr) * 255.0f);
	int cg = (int)(min(1.0f, s * d.lg) * 255.0f);
	int cb = (int)(min(1.0f, s * d.lb) * 255.0f);
	gEngfuncs.pTriAPI->Color4ub(cr, cg, cb, 255);
	gEngfuncs.pTriAPI->TexCoord2f(tu, tv);
	Vector pp = ProjectToPlane(d, v.p);
	gEngfuncs.pTriAPI->Vertex3fv(pp);
}

// one triangle, only if its visible side faces the eye. The cavity is convex, so the parts
// that face the eye never overlap each other on screen and no sorting is needed.
static inline void EmitTri(const wd_draw_t &d, const wd_vert_t &a, const wd_vert_t &b, const wd_vert_t &c)
{
	Vector mid = (a.p + b.p + c.p) * (1.0f / 3.0f);
	if (DotProduct(a.n + b.n + c.n, d.eye - mid) <= 0.0f)
		return;
	EmitVertex(d, a);
	EmitVertex(d, b);
	EmitVertex(d, c);
}

static void DrawRegion(const wd_region_t &r, const Vector &org)
{
	float radius, depth, hole;
	RegionShape(r, radius, depth, hole);
	if (radius < 1.0f || depth < 0.1f)
		return;

	wd_draw_t d;
	d.r = &r;
	d.org = org;
	d.c = r.local + org;
	d.eye = v_origin;
	d.h = DotProduct(d.eye - d.c, r.n);
	float dist = (d.eye - d.c).Length();
	if (d.h < 1.0f || dist > WD_DRAW_DIST)
		return;
	d.eps = min(d.h * 0.5f, WD_EPS + dist * 0.0012f);

	float light[3] = { 255, 255, 255 };
	Vector lp = d.c + r.n * 2.0f;
	gEngfuncs.pTriAPI->LightAtPoint(lp, light);
	float lscale = g_pLight->value / 192.0f;
	d.lr = min(1.0f, light[0] * lscale);
	d.lg = min(1.0f, light[1] * lscale);
	d.lb = min(1.0f, light[2] * lscale);

	d.L = (Vector(0, 0, 1) * 0.7f + r.n * 0.7f).Normalize();
	d.flat = max(0.25f, DotProduct(r.n, d.L));

	// cavity: z(t) = depth * (1 - t^2) (convex, no part hides another)
	// the outline is a bit uneven; hole tunnel goes to the back of the wall
	static wd_vert_t grid[WD_RINGS + 1][WD_SEGS + 1];
	const float t0 = hole > 0.0f ? hole / radius : 0.0f;
	for (int s = 0; s <= WD_SEGS; s++)
	{
		float a = (float)(s % WD_SEGS) / WD_SEGS * 2.0f * M_PI;
		float wob = 1.0f + 0.09f * sinf(a * 5.0f + r.seed) + 0.05f * sinf(a * 9.0f + r.seed * 1.7f);
		Vector dir = r.u * cosf(a) + r.v * sinf(a);
		for (int i = 0; i <= WD_RINGS; i++)
		{
			float t = t0 + (1.0f - t0) * (float)i / WD_RINGS;	// i = WD_RINGS is the rim
			float rr = t * radius * wob;
			float z = depth * (1.0f - t * t);
			float slope = 2.0f * depth * t / (radius * wob);	// -dz/dr
			wd_vert_t &v = grid[i][s];
			v.p = d.c + dir * rr - r.n * z;
			v.n = (r.n + dir * -slope).Normalize();
			v.shade = 1.0f - 0.35f * (z / max(depth, 1.0f)) * min(1.0f, depth / 10.0f);
		}
	}

	gRenderAPI.GL_Bind(0, r.texnum);
	gEngfuncs.pTriAPI->Begin(TRI_TRIANGLES);
	for (int i = 0; i < WD_RINGS; i++)
	{
		for (int s = 0; s < WD_SEGS; s++)
		{
			EmitTri(d, grid[i][s], grid[i + 1][s], grid[i + 1][s + 1]);
			EmitTri(d, grid[i][s], grid[i + 1][s + 1], grid[i][s + 1]);
		}
	}

	if (hole > 0.0f && r.thickness > 0.0f)
	{
		// tunnel through the wall
		const float zEnd = r.thickness + 0.5f;
		const int TR = 3;
		wd_vert_t tun[TR + 1][WD_SEGS + 1];
		for (int s = 0; s <= WD_SEGS; s++)
		{
			wd_vert_t &top = grid[0][s];
			Vector dir = r.u * cosf((float)(s % WD_SEGS) / WD_SEGS * 2.0f * M_PI) + r.v * sinf((float)(s % WD_SEGS) / WD_SEGS * 2.0f * M_PI);
			float zTop = -DotProduct(top.p - d.c, r.n);
			for (int k = 0; k <= TR; k++)
			{
				float f = (float)k / TR;
				float z = zTop + (zEnd - zTop) * f;
				wd_vert_t &v = tun[k][s];
				v.p = top.p - r.n * (z - zTop) - dir * (f * 0.6f);	// slightly narrower inside
				v.n = -dir;
				v.shade = 0.55f - 0.35f * f;
			}
		}
		for (int k = 0; k < TR; k++)
			for (int s = 0; s < WD_SEGS; s++)
			{
				EmitTri(d, tun[k][s], tun[k + 1][s], tun[k + 1][s + 1]);
				EmitTri(d, tun[k][s], tun[k + 1][s + 1], tun[k][s + 1]);
			}
	}
	gEngfuncs.pTriAPI->End();

	// end of the tunnel: light coming from the other side (the room behind is not drawn
	// by the engine through the wall, so it is shown as a soft glow of its light color)
	if (hole > 0.0f && r.thickness > 0.0f)
	{
		gRenderAPI.GL_Bind(0, gHUD.m_WhiteTex);
		float bl = g_pLight->value / 255.0f;
		int br = (int)min(255.0f, r.backLight.x * bl * 200.0f / 255.0f + 10.0f);
		int bg = (int)min(255.0f, r.backLight.y * bl * 200.0f / 255.0f + 10.0f);
		int bb = (int)min(255.0f, r.backLight.z * bl * 200.0f / 255.0f + 12.0f);
		gEngfuncs.pTriAPI->Begin(TRI_TRIANGLES);
		Vector endC = d.c - r.n * (r.thickness + 0.5f);
		for (int s = 0; s < WD_SEGS; s++)
		{
			float a0 = (float)s / WD_SEGS * 2.0f * M_PI, a1 = (float)(s + 1) / WD_SEGS * 2.0f * M_PI;
			Vector p0 = grid[0][s].p - r.n * (r.thickness + 0.5f + DotProduct(grid[0][s].p - d.c, r.n)) - (r.u * cosf(a0) + r.v * sinf(a0)) * 0.6f;
			Vector p1 = grid[0][s + 1].p - r.n * (r.thickness + 0.5f + DotProduct(grid[0][s + 1].p - d.c, r.n)) - (r.u * cosf(a1) + r.v * sinf(a1)) * 0.6f;
			Vector pc = ProjectToPlane(d, endC), q0 = ProjectToPlane(d, p0), q1 = ProjectToPlane(d, p1);
			gEngfuncs.pTriAPI->Color4ub(br, bg, bb, 255);
			gEngfuncs.pTriAPI->TexCoord2f(0.5f, 0.5f); gEngfuncs.pTriAPI->Vertex3fv(pc);
			gEngfuncs.pTriAPI->Color4ub(br / 3, bg / 3, bb / 3, 255);
			gEngfuncs.pTriAPI->TexCoord2f(0.5f, 0.5f); gEngfuncs.pTriAPI->Vertex3fv(q0);
			gEngfuncs.pTriAPI->TexCoord2f(0.5f, 0.5f); gEngfuncs.pTriAPI->Vertex3fv(q1);
		}
		gEngfuncs.pTriAPI->End();
	}

	// bullet marks on the cavity surface (the cavity covers the engine decals)
	if (!r.isBack && r.numMarks > 0)
	{
		gRenderAPI.GL_Bind(0, r.texnum);
		gEngfuncs.pTriAPI->Begin(TRI_TRIANGLES);
		for (int m = 0; m < r.numMarks; m++)
		{
			float mu = r.markU[m], mv = r.markV[m];
			float dist = sqrtf(mu * mu + mv * mv);
			if (dist >= radius * 0.95f || (hole > 0.0f && dist < hole + 1.0f))
				continue;
			float t = dist / radius;
			Vector mp = d.c + r.u * mu + r.v * mv - r.n * (depth * (1.0f - t * t) - 0.05f);
			Vector q[6];
			for (int s = 0; s < 6; s++)
			{
				float a = (float)s / 6 * 2.0f * M_PI + m;
				q[s] = ProjectToPlane(d, mp + (r.u * cosf(a) + r.v * sinf(a)) * 0.8f);
			}
			Vector qc = ProjectToPlane(d, mp);
			for (int s = 0; s < 6; s++)
			{
				gEngfuncs.pTriAPI->Color4ub(18, 15, 13, 255);
				gEngfuncs.pTriAPI->TexCoord2f(0, 0); gEngfuncs.pTriAPI->Vertex3fv(qc);
				gEngfuncs.pTriAPI->TexCoord2f(0, 0); gEngfuncs.pTriAPI->Vertex3fv(q[s]);
				gEngfuncs.pTriAPI->TexCoord2f(0, 0); gEngfuncs.pTriAPI->Vertex3fv(q[(s + 1) % 6]);
			}
		}
		gEngfuncs.pTriAPI->End();
	}
}

void WallDent_DrawNormal(void)
{
	EnsureInit();
	if (!g_pOn->value)
		return;

	bool any = false;
	for (int i = 0; i < WD_MAX_REGIONS && !any; i++)
		any = g_Regions[i].active;
	if (!any)
		return;

	gEngfuncs.pTriAPI->RenderMode(kRenderNormal);
	gEngfuncs.pTriAPI->CullFace(TRI_NONE);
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
			cl_entity_t *e = gEngfuncs.GetEntityByIndex(r.ent);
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

		DrawRegion(r, org);
	}

	if (glDisable_ && glPolygonOffset_)
	{
		glPolygonOffset_(0.0f, 0.0f);
		glDisable_(GL_POLY_OFS_FILL_);
	}
	gEngfuncs.pTriAPI->Color4ub(255, 255, 255, 255);
	gEngfuncs.pTriAPI->RenderMode(kRenderNormal);
}
