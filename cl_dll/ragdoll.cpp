// Rigid-body ragdoll for player corpses.
//
// The skeleton is split into about 15 rigid bodies (pelvis, torso, head, thighs, calves,
// upper arms, forearms with hands). Every bone belongs to one body and keeps its place inside
// it, so the model can never fold into itself: it can only move like a set of connected
// solid pieces. Bodies are joined by ball joints with angle limits (the knees are hinges that
// only bend backwards). The simulation is position based: gravity, joints, limits and contact
// with the map are solved a few times per step, velocities are derived from the result.
// Bullets and explosions give the bodies an impulse.

#include "hud.h"
#include "cl_util.h"
#include "const.h"
#include "com_model.h"
#include "studio.h"
#include "entity_state.h"
#include "cl_entity.h"
#include "event_api.h"
#include "pm_defs.h"

#include <stdio.h>
#include <string.h>
#include <math.h>

#include "ragdoll.h"

typedef struct pmtrace_s pmtrace_t;

#define RB_MAX		24
#define BONES_MAX	MAXSTUDIOBONES
#define POINTS_MAX	96
#define ENTRIES_MAX	24
#define EVENTS_MAX	16

// ---------------------------------------------------------------- quaternions
struct Quat { float x, y, z, w; };

static Quat QMake(float x, float y, float z, float w) { Quat q; q.x = x; q.y = y; q.z = z; q.w = w; return q; }

static Quat QMul(const Quat &a, const Quat &b)
{
	return QMake(a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
				 a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
				 a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w,
				 a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z);
}

static Quat QConj(const Quat &q) { return QMake(-q.x, -q.y, -q.z, q.w); }

static void QNorm(Quat &q)
{
	const float l = sqrtf(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);

	if (l < 1e-8f) { q = QMake(0, 0, 0, 1); return; }

	const float i = 1.0f / l;
	q.x *= i; q.y *= i; q.z *= i; q.w *= i;
}

static Vector QRot(const Quat &q, const Vector &v)
{
	const Vector u(q.x, q.y, q.z);
	const Vector t = CrossProduct(u, v) * 2.0f;
	return v + t * q.w + CrossProduct(u, t);
}

static Quat QFromRotVec(const Vector &r)
{
	const float a = r.Length();

	if (a < 1e-6f)
		return QMake(r.x * 0.5f, r.y * 0.5f, r.z * 0.5f, 1.0f);

	const float s = sinf(a * 0.5f) / a;
	return QMake(r.x * s, r.y * s, r.z * s, cosf(a * 0.5f));
}

static Vector QToRotVec(Quat q)
{
	if (q.w < 0.0f) { q.x = -q.x; q.y = -q.y; q.z = -q.z; q.w = -q.w; }

	const float s = sqrtf(q.x * q.x + q.y * q.y + q.z * q.z);

	if (s < 1e-6f)
		return Vector(0.0f, 0.0f, 0.0f);

	return Vector(q.x, q.y, q.z) * (2.0f * atan2f(s, q.w) / s);
}

static void QToMat(const Quat &q, float m[3][3])
{
	const float xx = q.x * q.x, yy = q.y * q.y, zz = q.z * q.z;
	const float xy = q.x * q.y, xz = q.x * q.z, yz = q.y * q.z;
	const float wx = q.w * q.x, wy = q.w * q.y, wz = q.w * q.z;

	m[0][0] = 1 - 2 * (yy + zz); m[0][1] = 2 * (xy - wz);     m[0][2] = 2 * (xz + wy);
	m[1][0] = 2 * (xy + wz);     m[1][1] = 1 - 2 * (xx + zz); m[1][2] = 2 * (yz - wx);
	m[2][0] = 2 * (xz - wy);     m[2][1] = 2 * (yz + wx);     m[2][2] = 1 - 2 * (xx + yy);
}

static void QAddRotation(Quat &q, const Vector &dw)
{
	// q += 0.5 * (dw, 0) * q
	const Quat d = QMul(QMake(dw.x, dw.y, dw.z, 0.0f), q);

	q.x += 0.5f * d.x; q.y += 0.5f * d.y; q.z += 0.5f * d.z; q.w += 0.5f * d.w;
	QNorm(q);
}

static bool NameHas(const char *name, const char *part)
{
	char low[40];
	int i = 0;

	for (; name[i] && i < 39; i++)
		low[i] = (name[i] >= 'A' && name[i] <= 'Z') ? name[i] + 32 : name[i];

	low[i] = 0;
	return strstr(low, part) != NULL;
}

// ---------------------------------------------------------------- body definition
enum { G_PELVIS = 0, G_SPINE, G_HEAD, G_THIGH, G_CALF, G_UPPERARM, G_FOREARM, G_COUNT };

// which body type a bone starts (-1: it is part of the body of its parent)
static int BoneGroup(const char *name)
{
	if (NameHas(name, "footsteps"))	return -1;
	if (NameHas(name, "twist"))		return -1;	// helper of a limb, see TwistLimb
	if (NameHas(name, "pelvis"))	return G_PELVIS;
	if (NameHas(name, "spine"))		return G_SPINE;
	if (NameHas(name, "neck"))		return G_HEAD;
	if (NameHas(name, "head"))		return G_HEAD;
	if (NameHas(name, "thigh"))		return G_THIGH;
	if (NameHas(name, "calf"))		return G_CALF;
	if (NameHas(name, "forearm"))	return G_FOREARM;
	if (NameHas(name, "upperarm"))	return G_UPPERARM;
	return -1;
}

// "Bip01 LThighTwist" and the like: some zombies hang these on the trunk or on the bone before,
// but the skin of the limb is on them, so they must move with the limb. Returns the bone of the
// limb, or -1
static int TwistLimb(const char *name, int numbones, char names[][32])
{
	if (!NameHas(name, "twist"))
		return -1;

	const char *limb = NameHas(name, "thigh") ? " thigh" : NameHas(name, "calf") ? " calf" :
		NameHas(name, "fore") ? " forearm" : (NameHas(name, "uparm") || NameHas(name, "upperarm")) ? " upperarm" : NULL;
	const char *side = NameHas(name, " l") ? " l" : NameHas(name, " r") ? " r" : NULL;

	if (!limb || !side)
		return -1;

	char want[24];
	snprintf(want, sizeof(want), "%s%s", side, limb);

	for (int i = 0; i < numbones; i++)
		if (NameHas(names[i], want) && !NameHas(names[i], "twist"))
			return i;

	return -1;
}

// a part of the human skeleton (not a tail, a spike, cloth ...)
static bool IsMainBone(const char *name)
{
	if (NameHas(name, "bug_") || NameHas(name, "tail"))
		return false;

	return BoneGroup(name) >= 0 || NameHas(name, "foot") || NameHas(name, "toe") || NameHas(name, "hand") || NameHas(name, "clavicle");
}

static const float g_Mass[G_COUNT]  = { 6.0f, 9.0f, 4.0f, 7.0f, 4.5f, 2.5f, 2.5f };
// swing limit and twist limit of every joint, radians
static const float g_Limit[G_COUNT] = { 0.0f, 0.55f, 0.9f, 1.3f, 2.1f, 1.8f, 2.0f };
static const float g_Twist[G_COUNT] = { 0.0f, 0.25f, 0.45f, 0.45f, 0.1f, 0.7f, 0.45f };
static const float g_Radius[G_COUNT] = { 6.0f, 7.0f, 6.0f, 4.5f, 4.0f, 3.5f, 3.0f };

struct RBody
{
	Vector x0, x, xp, v, w;
	Quat q, qp;
	float invM, invI;
	int parent;
	int group;
	Vector j0;		// joint position (in the starting pose)
	Vector axis0;	// direction of the bone, from the joint to the body center (starting pose)
	int nbones;
};

struct CPoint
{
	int body;
	Vector loc;	// offset from the body center in the starting pose
	float rad;
	Vector prev;
};

struct Contact
{
	int body;
	Vector loc;
	Vector hit, n;
	float rad;
};

class CRagdoll
{
public:
	void Init(int numbones, const int *parent, char names[][32], float (*bone)[3][4], const Vector &forward, float spin);
	void Step(float h, float gravity, float fric);
	void GetBone(int i, float m[3][4]) const;
	Vector BonePos(int i) const;
	void Impulse(const Vector &pt, const Vector &dir, float power);
	void Explode(const Vector &origin, float radius, float power);
	bool HitByRay(const Vector &start, const Vector &dir, float length, float power, Vector *hitPos = NULL);
	void PushAll(const Vector &dir, float speed, float limit);
	float pushed;	// total speed given by PushAll (a burst or a shotgun must not launch the body)

	bool topple;		// zombies: never stay sitting or kneeling, see Step
	bool asleep;
	int quiet;
	float timer;		// seconds since the last push; the body is frozen after a few seconds
	float lying;		// seconds the trunk has been on the ground
	int nbones, nbodies, npoints;
	int boneBody[BONES_MAX];
	Vector P0[BONES_MAX];
	float R0[BONES_MAX][3][3];
	RBody body[RB_MAX];
	CPoint pt[POINTS_MAX];
	Vector left;	// hinge axis of the knees
	unsigned char minD[POINTS_MAX][POINTS_MAX];	// smallest allowed distance between two points, x8 (0: no collision)
};

void CRagdoll::Init(int numbones, const int *parent, char names[][32], float (*bone)[3][4], const Vector &forward, float spin)
{
	asleep = false;
	quiet = 0;
	timer = 0.0f;
	lying = 0.0f;
	pushed = 0.0f;
	nbones = numbones;
	nbodies = 0;
	npoints = 0;
	left = Vector(-forward.y, forward.x, 0.0f);

	for (int i = 0; i < numbones; i++)
	{
		P0[i] = Vector(bone[i][0][3], bone[i][1][3], bone[i][2][3]);

		for (int a = 0; a < 3; a++)
			for (int b = 0; b < 3; b++)
				R0[i][a][b] = bone[i][a][b];
	}

	// split the skeleton into bodies
	for (int i = 0; i < numbones; i++)
	{
		const int p = parent[i];
		const int g = BoneGroup(names[i]);
		int b = -1;

		if (p < 0)
		{
			b = nbodies;
		}
		else if (g >= 0 && g != body[boneBody[p]].group)
		{
			b = nbodies;
		}
		else
		{
			boneBody[i] = boneBody[p];
			body[boneBody[i]].nbones++;
			continue;
		}

		if (b >= RB_MAX)
		{
			boneBody[i] = p >= 0 ? boneBody[p] : 0;
			continue;
		}

		nbodies++;
		boneBody[i] = b;
		memset(&body[b], 0, sizeof(RBody));
		body[b].group = g >= 0 ? g : G_PELVIS;
		body[b].parent = p >= 0 ? boneBody[p] : -1;
		body[b].j0 = P0[i];
		body[b].nbones = 1;
	}

	for (int i = 0; i < numbones; i++)
	{
		const int limb = TwistLimb(names[i], numbones, names);

		if (limb >= 0)
			boneBody[i] = boneBody[limb];
	}

	// center, mass and inertia of every body
	for (int b = 0; b < nbodies; b++)
	{
		Vector sum(0.0f, 0.0f, 0.0f);
		int n = 0;

		for (int i = 0; i < numbones; i++)
			if (boneBody[i] == b) { sum = sum + P0[i]; n++; }

		RBody &rb = body[b];
		rb.x0 = n ? sum * (1.0f / n) : Vector(0.0f, 0.0f, 0.0f);

		{
			const Vector ax = rb.x0 - rb.j0;
			rb.axis0 = ax.Length() > 1.0f ? ax.Normalize() : Vector(0.0f, 0.0f, 1.0f);
		}

		float R = 4.0f;

		for (int i = 0; i < numbones; i++)
			if (boneBody[i] == b)
				R = max(R, (P0[i] - rb.x0).Length() + 2.0f);

		const float m = g_Mass[rb.group];

		rb.invM = 1.0f / m;
		rb.invI = 1.0f / (0.6f * m * R * R);
		rb.x = rb.x0;
		rb.xp = rb.x0;
		rb.v = Vector(0.0f, 0.0f, 0.0f);
		rb.w = Vector(0.0f, 0.0f, 0.0f);
		rb.q = QMake(0, 0, 0, 1);
		rb.qp = rb.q;
	}

	// points that touch the map. The limbs, trunk and head come first: a zombie with a tail or
	// spikes has more bones than there are points, and its legs (last in the list) got none and
	// sank into the floor
	for (int n = 0; n < numbones * 2 && npoints < POINTS_MAX; n++)
	{
		const int i = n % numbones;

		if (IsMainBone(names[i]) != (n < numbones))
			continue;

		if (NameHas(names[i], "finger") || NameHas(names[i], "nub") || NameHas(names[i], "footsteps") ||
			boneBody[i] >= nbodies)
			continue;

		if (parent[i] < 0)
			continue;

		CPoint &c = pt[npoints++];

		c.body = boneBody[i];
		c.loc = P0[i] - body[c.body].x0;
		c.rad = g_Radius[body[c.body].group];
		c.prev = P0[i];

		// and the middle of the bone towards its parent, so limbs are not just a few spheres
		if (npoints < POINTS_MAX && parent[i] >= 0 && boneBody[parent[i]] < nbodies)
		{
			const Vector mid = (P0[i] + P0[parent[i]]) * 0.5f;
			CPoint &m = pt[npoints++];

			m.body = boneBody[i];
			m.loc = mid - body[m.body].x0;
			m.rad = c.rad;
			m.prev = mid;
		}
	}

	// limbs must not go through the trunk or each other: points of different bodies keep a
	// distance (never less than they had in the starting pose, where arms touch the trunk)
	memset(minD, 0, sizeof(minD));

	for (int a = 0; a < npoints; a++)
	{
		for (int b = a + 1; b < npoints; b++)
		{
			const int ba = pt[a].body, bb = pt[b].body;

			if (ba == bb || body[ba].parent == bb || body[bb].parent == ba)
				continue;

			const float d0 = (pt[a].prev - pt[b].prev).Length();
			const float m = min((pt[a].rad + pt[b].rad) * 0.85f, d0 * 0.9f);

			if (m < 1.5f)
				continue;

			minD[a][b] = (unsigned char)min(255.0f, m * 8.0f);
		}
	}

	// a little random spin so the body does not balance on its feet
	if (spin > 0.0f)
	{
		for (int b = 0; b < nbodies; b++)
		{
			body[b].w = Vector(gEngfuncs.pfnRandomFloat(-1.0f, 1.0f), gEngfuncs.pfnRandomFloat(-1.0f, 1.0f),
							   gEngfuncs.pfnRandomFloat(-1.0f, 1.0f)) * (spin * 0.6f);
			body[b].v = Vector(gEngfuncs.pfnRandomFloat(-1.0f, 1.0f), gEngfuncs.pfnRandomFloat(-1.0f, 1.0f), 0.0f) * (spin * 8.0f);
		}
	}
}

void CRagdoll::GetBone(int i, float m[3][4]) const
{
	const RBody &rb = body[boneBody[i]];
	float R[3][3];

	QToMat(rb.q, R);

	const Vector p = rb.x + QRot(rb.q, P0[i] - rb.x0);

	for (int a = 0; a < 3; a++)
	{
		for (int b = 0; b < 3; b++)
			m[a][b] = R[a][0] * R0[i][0][b] + R[a][1] * R0[i][1][b] + R[a][2] * R0[i][2][b];

		m[a][3] = p[a];
	}
}

Vector CRagdoll::BonePos(int i) const
{
	const RBody &rb = body[boneBody[i]];
	return rb.x + QRot(rb.q, P0[i] - rb.x0);
}

static void ClampSpeed(RBody &rb)
{
	const float sp = rb.v.Length();

	if (sp > 1000.0f)
		rb.v = rb.v * (1000.0f / sp);

	const float ws = rb.w.Length();

	if (ws > 14.0f)
		rb.w = rb.w * (14.0f / ws);
}

void CRagdoll::Impulse(const Vector &p, const Vector &dir, float power)
{
	int best = -1;
	float bestDist = 1e9f;

	for (int i = 0; i < npoints; i++)
	{
		const RBody &rb = body[pt[i].body];
		const float d = (rb.x + QRot(rb.q, pt[i].loc) - p).Length();

		if (d < bestDist)
		{
			bestDist = d;
			best = pt[i].body;
		}
	}

	if (best < 0)
		return;

	RBody &rb = body[best];
	const Vector r = p - rb.x;

	rb.v = rb.v + dir * (power * rb.invM);
	rb.w = rb.w + CrossProduct(r, dir) * (power * rb.invI);
	ClampSpeed(rb);
	asleep = false;
	quiet = 0;
	timer = 0.0f;
	lying = 0.0f;
}

void CRagdoll::Explode(const Vector &origin, float radius, float power)
{
	for (int b = 0; b < nbodies; b++)
	{
		RBody &rb = body[b];
		Vector d = rb.x - origin;
		const float dist = d.Length();

		if (dist >= radius)
			continue;

		const float f = 1.0f - dist / radius;
		Vector dir = (d + Vector(0.0f, 0.0f, dist * 0.35f + 25.0f)).Normalize();

		rb.v = rb.v + dir * (power * f * f * rb.invM);
		rb.w = rb.w + Vector(gEngfuncs.pfnRandomFloat(-1.0f, 1.0f), gEngfuncs.pfnRandomFloat(-1.0f, 1.0f),
							 gEngfuncs.pfnRandomFloat(-1.0f, 1.0f)) * (f * 10.0f);
		ClampSpeed(rb);
	}

	asleep = false;
	quiet = 0;
	timer = 0.0f;
	lying = 0.0f;
}

bool CRagdoll::HitByRay(const Vector &start, const Vector &dir, float length, float power, Vector *hitPos)
{
	int best = -1;
	float bestT = length;
	Vector bestPos;

	for (int i = 0; i < npoints; i++)
	{
		const RBody &rb = body[pt[i].body];
		const Vector p = rb.x + QRot(rb.q, pt[i].loc);
		const float t = DotProduct(p - start, dir);

		if (t < 0.0f || t > bestT)
			continue;

		const Vector closest = start + dir * t;

		if ((p - closest).Length() < pt[i].rad + 2.0f)
		{
			bestT = t;
			best = i;
			bestPos = p;
		}
	}

	if (best < 0)
		return false;

	if (hitPos)
		*hitPos = bestPos;

	Impulse(bestPos, dir, power);
	return true;
}

// the whole body is thrown back by a shot (speed in units/s)
void CRagdoll::PushAll(const Vector &dir, float speed, float limit)
{
	speed = min(speed, limit - pushed);

	if (speed <= 0.0f)
		return;

	pushed += speed;

	Vector d = dir;

	d.z = d.z * 0.5f + 0.18f;
	d = d.Normalize();

	for (int b = 0; b < nbodies; b++)
	{
		body[b].v = body[b].v + d * speed;
		ClampSpeed(body[b]);
	}

	asleep = false;
	quiet = 0;
	timer = 0.0f;
}

// ---------------------------------------------------------------- simulation
static float g_fCvarGravity = 800.0f;

void CRagdoll::Step(float h, float gravity, float fric)
{
	static Contact contacts[POINTS_MAX * 2];
	int ncontacts = 0;

	// The wide bodies of the zombies can stay in balance sitting or kneeling: pull the upper body
	// to one side until it lies down (not for ever: it may lean on a wall)
	bool upright = false;

	if (topple && timer < 6.0f)
	{
		int pelvis = -1, head = -1;

		for (int b = 0; b < nbodies; b++)
		{
			if (pelvis < 0 && body[b].group == G_PELVIS) pelvis = b;
			if (head < 0 && body[b].group == G_HEAD) head = b;
		}

		if (pelvis >= 0 && head >= 0)
		{
			const Vector d = body[head].x - body[pelvis].x;

			if (d.z > 0.4f * d.Length())
			{
				// sideways (seen from the pelvis): forwards and backwards the legs and arms hold it up
				Vector side = QRot(body[pelvis].q, left);

				side.z = 0.0f;
				side = side.Length() > 0.3f ? side.Normalize() : left;

				if (DotProduct(side, d) < 0.0f)
					side = side * -1.0f;

				upright = true;

				if (timer > 0.4f)
					for (int b = 0; b < nbodies; b++)
						if (body[b].group == G_HEAD || body[b].group == G_SPINE || body[b].group == G_UPPERARM)
							body[b].v = body[b].v + side * (1500.0f * h);
			}
		}
	}

	// predict
	for (int b = 0; b < nbodies; b++)
	{
		RBody &rb = body[b];

		rb.xp = rb.x;
		rb.qp = rb.q;
		rb.v.z -= gravity * h;
		rb.v = rb.v * 0.999f;
		rb.w = rb.w * 0.97f;
		rb.x = rb.x + rb.v * h;
		QAddRotation(rb.q, rb.w * h);
	}

	// find the points that are inside the map
	gEngfuncs.pEventAPI->EV_SetUpPlayerPrediction(false, true);
	gEngfuncs.pEventAPI->EV_PushPMStates();
	gEngfuncs.pEventAPI->EV_SetSolidPlayers(-1);
	gEngfuncs.pEventAPI->EV_SetTraceHull(2);

	for (int i = 0; i < npoints && ncontacts < POINTS_MAX * 2 - 1; i++)
	{
		const CPoint &c = pt[i];
		const RBody &rb = body[c.body];

		// long heavy arms must not hold the trunk up like the legs of a table
		if (upright && timer > 1.0f && (rb.group == G_FOREARM || rb.group == G_UPPERARM))
			continue;

		const Vector cur = rb.x + QRot(rb.q, c.loc);
		const Vector move = cur - c.prev;
		const float ml = move.Length();
		const Vector dir = ml > 0.05f ? move * (1.0f / ml) : Vector(0.0f, 0.0f, -1.0f);
		pmtrace_t tr;

		// along the movement, a bit further than the radius
		Vector tstart = c.prev, tend = cur + dir * c.rad;
		gEngfuncs.pEventAPI->EV_PlayerTrace(tstart, tend, PM_STUDIO_IGNORE | PM_GLASS_IGNORE, -1, &tr);

		bool hit = tr.fraction < 1.0f || tr.startsolid;

		if (!hit)
		{
			// resting on the floor: look straight down
			Vector dstart = cur, dend = cur + Vector(0.0f, 0.0f, -c.rad);
			gEngfuncs.pEventAPI->EV_PlayerTrace(dstart, dend, PM_STUDIO_IGNORE | PM_GLASS_IGNORE, -1, &tr);
			hit = tr.fraction < 1.0f || tr.startsolid;
		}

		if (!hit)
			continue;

		Contact &k = contacts[ncontacts++];

		k.body = c.body;
		k.loc = c.loc;
		k.rad = c.rad;

		if (tr.startsolid || tr.allsolid)
		{
			// inside the map: look for the surface just above the point and move out through it
			pmtrace_t up;
			Vector ustart = cur + Vector(0.0f, 0.0f, 40.0f), uend = cur;

			gEngfuncs.pEventAPI->EV_PlayerTrace(ustart, uend, PM_STUDIO_IGNORE | PM_GLASS_IGNORE, -1, &up);

			if (!up.startsolid && !up.allsolid && up.fraction < 1.0f)
			{
				k.n = up.plane.normal;
				k.hit = up.endpos;
			}
			else
			{
				k.n = Vector(0.0f, 0.0f, 1.0f);
				k.hit = cur - Vector(0.0f, 0.0f, c.rad - 2.0f);
			}
		}
		else
		{
			k.n = tr.plane.normal;
			k.hit = tr.endpos;
		}
	}

	gEngfuncs.pEventAPI->EV_PopPMStates();

	// solve
	for (int it = 0; it < 6; it++)
	{
		// joints: both anchors must be at the same place
		for (int b = 0; b < nbodies; b++)
		{
			RBody &c = body[b];

			if (c.parent < 0)
				continue;

			RBody &p = body[c.parent];
			const Vector rp = QRot(p.q, c.j0 - p.x0);
			const Vector rc = QRot(c.q, c.j0 - c.x0);
			const Vector d = (c.x + rc) - (p.x + rp); // from the parent anchor to the child anchor
			const float len = d.Length();

			if (len < 0.0001f)
				continue;

			const Vector n = d * (1.0f / len);
			const Vector cp = CrossProduct(rp, n);
			const Vector cc = CrossProduct(rc, n);
			const float wp = p.invM + p.invI * DotProduct(cp, cp);
			const float wc = c.invM + c.invI * DotProduct(cc, cc);
			const Vector imp = n * (len / (wp + wc));

			p.x = p.x + imp * p.invM;
			QAddRotation(p.q, CrossProduct(rp, imp) * p.invI);
			c.x = c.x - imp * c.invM;
			QAddRotation(c.q, CrossProduct(rc, imp) * (-c.invI));
		}

		// angle limits
		for (int b = 0; b < nbodies; b++)
		{
			RBody &c = body[b];

			if (c.parent < 0)
				continue;

			const RBody &p = body[c.parent];
			Vector rv = QToRotVec(QMul(QConj(p.q), c.q));
			const Vector rv0 = rv;
			bool changed = false;

			if (c.group == G_CALF)
			{
				// knee: a hinge that bends the foot backwards
				float hinge = DotProduct(rv, left);
				Vector off = rv - left * hinge;
				const float ol = off.Length();

				if (hinge < -0.1f) { hinge = -0.1f; changed = true; }
				if (hinge > g_Limit[G_CALF]) { hinge = g_Limit[G_CALF]; changed = true; }
				if (ol > 0.12f) { off = off * (0.12f / ol); changed = true; }

				rv = left * hinge + off;
			}
			else
			{
				// twist (around the bone) and swing (bending) are limited separately, so the
				// body can not be wrung like a towel
				float twist = DotProduct(rv, c.axis0);
				Vector swing = rv - c.axis0 * twist;
				const float sl = swing.Length();
				const float tl = g_Twist[c.group];

				if (twist > tl) { twist = tl; changed = true; }
				if (twist < -tl) { twist = -tl; changed = true; }
				if (sl > g_Limit[c.group]) { swing = swing * (g_Limit[c.group] / sl); changed = true; }

				rv = swing + c.axis0 * twist;
			}

			if (changed)
			{
				// move only part of the way: a hard snap would be turned into spin by the velocity update
				rv = rv0 + (rv - rv0) * 0.6f;
				c.q = QMul(p.q, QFromRotVec(rv));
				QNorm(c.q);
			}
		}

		// body against body
		{
			static Vector wp[POINTS_MAX];

			for (int i = 0; i < npoints; i++)
			{
				const RBody &rb = body[pt[i].body];
				wp[i] = rb.x + QRot(rb.q, pt[i].loc);
			}

			for (int a = 0; a < npoints; a++)
			{
				for (int b = a + 1; b < npoints; b++)
				{
					if (!minD[a][b])
						continue;

					const float m = minD[a][b] * 0.125f;
					const Vector d = wp[b] - wp[a];
					const float dist = d.Length();

					if (dist >= m || dist < 0.0001f)
						continue;

					RBody &A = body[pt[a].body];
					RBody &B = body[pt[b].body];
					const Vector n = d * (1.0f / dist);
					const Vector ra = wp[a] - A.x, rb = wp[b] - B.x;
					const Vector ca = CrossProduct(ra, n), cb = CrossProduct(rb, n);
					const float wa = A.invM + A.invI * DotProduct(ca, ca);
					const float wb = B.invM + B.invI * DotProduct(cb, cb);
					const Vector imp = n * (min(m - dist, 4.0f) * 0.5f / (wa + wb));

					A.x = A.x - imp * A.invM;
					QAddRotation(A.q, CrossProduct(ra, imp) * (-A.invI));
					B.x = B.x + imp * B.invM;
					QAddRotation(B.q, CrossProduct(rb, imp) * B.invI);
				}
			}
		}

		// contact with the map
		for (int i = 0; i < ncontacts; i++)
		{
			const Contact &k = contacts[i];
			RBody &rb = body[k.body];
			const Vector r = QRot(rb.q, k.loc);
			const Vector pw = rb.x + r;
			float depth = k.rad - DotProduct(pw - k.hit, k.n);

			if (depth <= 0.0f)
				continue;

			if (depth > 6.0f)
				depth = 6.0f;

			const Vector cr = CrossProduct(r, k.n);
			const float w = rb.invM + rb.invI * DotProduct(cr, cr);
			const Vector imp = k.n * (depth / w);

			rb.x = rb.x + imp * rb.invM;
			QAddRotation(rb.q, CrossProduct(r, imp) * rb.invI);
		}
	}

	// velocities from the new pose
	float energy = 0.0f;

	for (int b = 0; b < nbodies; b++)
	{
		RBody &rb = body[b];

		rb.v = (rb.x - rb.xp) * (1.0f / h);

		Quat dq = QMul(rb.q, QConj(rb.qp));

		if (dq.w < 0.0f) { dq.x = -dq.x; dq.y = -dq.y; dq.z = -dq.z; }

		rb.w = Vector(dq.x, dq.y, dq.z) * (2.0f / h);
		ClampSpeed(rb);
	}

	// friction for the bodies touching the map
	bool touching[RB_MAX] = { false };

	for (int i = 0; i < ncontacts; i++)
	{
		const Contact &k = contacts[i];
		RBody &rb = body[k.body];

		touching[k.body] = true;

		// pushing a body out of the map must not throw it into the air
		const Vector r = QRot(rb.q, k.loc);
		const float vn = DotProduct(rb.v + CrossProduct(rb.w, r), k.n);

		if (vn > 0.0f)
			rb.v = rb.v - k.n * (vn * 0.8f);

		// friction: slow down the sliding of this contact point (also stops spinning on the ground)
		const Vector vp = rb.v + CrossProduct(rb.w, r);
		const Vector vt = vp - k.n * DotProduct(vp, k.n);
		const float vtl = vt.Length();

		if (vtl > 0.01f)
		{
			const Vector t = vt * (1.0f / vtl);
			const Vector rt = CrossProduct(r, t);
			const float we = rb.invM + rb.invI * DotProduct(rt, rt);
			const float j = vtl * min(0.3f, fric * 0.9f) / we;

			rb.v = rb.v - t * (j * rb.invM);
			rb.w = rb.w - rt * (j * rb.invI);
		}
	}

	bool trunkDown = false;

	for (int b = 0; b < nbodies; b++)
	{
		RBody &rb = body[b];

		if (touching[b])
		{
			rb.v = rb.v * (1.0f - fric * 0.35f);
			rb.w = rb.w * (1.0f - fric * 0.3f);

			if (rb.group == G_PELVIS || rb.group == G_SPINE)
				trunkDown = true;

			// settle: tiny speeds die out
			if (rb.v.Length() < 6.0f) rb.v = rb.v * 0.6f;
			if (rb.w.Length() < 0.6f) rb.w = rb.w * 0.6f;
		}

		energy += rb.v.Length() + rb.w.Length() * 10.0f;
	}

	float moved = 0.0f;

	for (int i = 0; i < npoints; i++)
	{
		const RBody &rb = body[pt[i].body];
		const Vector now = rb.x + QRot(rb.q, pt[i].loc);

		moved += (now - pt[i].prev).Length();
		pt[i].prev = now;
	}

	// at rest: the points hardly move any more
	if (npoints && moved / npoints < 0.1f && !upright)
	{
		if (++quiet > 25)
			asleep = true;
	}
	else
	{
		quiet = 0;
	}

	// no pose lock: the body moves until it really comes to rest; the time limit is only a safety net
	timer += h;

	if (timer > 10.0f)
		asleep = true;
}

// ---------------------------------------------------------------- bullets and explosions
struct RagEvent
{
	int type;		// 0 shot, 1 explosion
	Vector a, b;	// shot: start, direction   explosion: origin
	float v1, v2;	// shot: length, power      explosion: radius, power
	double time;
};

struct RagEntry
{
	bool used;
	CRagdoll rd;
	cl_entity_t *ent;
	float key;
	bool isPlayer;
	double lastSeen, lastTime, acc, startTime;
	Vector startOrigin;
	int lastFrame;
	Vector origin;
	const studiohdr_t *hdr;	// model whose skeleton the ragdoll was built from
	int numbones;
};

static RagEvent g_Events[EVENTS_MAX];
static int g_nEvents = 0;
static RagEntry g_Entries[ENTRIES_MAX];
static cvar_t *g_pOn = NULL, *g_pSpin, *g_pFric, *g_pPower, *g_pPush;

static double NowTime(void) { return (double)gEngfuncs.GetClientTime(); }

static void AddEvent(const RagEvent &e)
{
	g_Events[g_nEvents % EVENTS_MAX] = e;
	g_nEvents++;
}

// blood when a dead body is shot: a blood sprite at the hit point and a blood decal on the
// surface behind it (the server only makes blood for living players)
// model index of a sprite, 0 when it is not loaded. Looked up every time: model indices
// change from one map to the next (a remembered index pointed to other models later, so
// shooting a body spawned black squares or copies of weapon models and lagged the game).
static int BloodSpriteIndex(const char *name)
{
	const int idx = gEngfuncs.pEventAPI->EV_FindModelIndex(name);

	if (idx <= 0)
		return 0;

	model_t *mod = gEngfuncs.hudGetModelByIndex(idx);

	if (!mod || mod->type != mod_sprite || !strstr(mod->name, name + 8))	// name + 8: skip "sprites/"
		return 0;

	return idx;
}

static void RagdollBlood(const Vector &pos, const Vector &dir)
{
	// shotguns and fast weapons hit many times per second: one blood effect is enough
	static double lastBlood = -1.0;
	const double now = (double)gEngfuncs.GetClientTime();

	if (now >= lastBlood && now - lastBlood < 0.08)
		return;

	lastBlood = now;

	const int sprSpray = BloodSpriteIndex("sprites/bloodspray.spr");
	const int sprDrop = BloodSpriteIndex("sprites/blood.spr");

	Vector org = pos;

	if (sprSpray > 0 && sprDrop > 0)
		gEngfuncs.pEfxAPI->R_BloodSprite(org, 247, sprSpray, sprDrop, 3.0f);	// 247: red blood

	if (CVAR_GET_FLOAT("r_decals") <= 0.0f)
		return;

	// the floor or the wall behind the body
	pmtrace_t tr;
	Vector end = pos + dir * 80.0f;

	end.z -= 24.0f;

	gEngfuncs.pEventAPI->EV_SetUpPlayerPrediction(false, true);
	gEngfuncs.pEventAPI->EV_PushPMStates();
	gEngfuncs.pEventAPI->EV_SetSolidPlayers(-1);
	gEngfuncs.pEventAPI->EV_SetTraceHull(2);
	gEngfuncs.pEventAPI->EV_PlayerTrace(org, end, PM_STUDIO_IGNORE, -1, &tr);
	gEngfuncs.pEventAPI->EV_PopPMStates();

	if (tr.fraction >= 1.0f || tr.allsolid)
		return;

	physent_t *pe = gEngfuncs.pEventAPI->EV_GetPhysent(tr.ent);

	if (!pe || (pe->solid != SOLID_BSP && pe->movetype != MOVETYPE_PUSHSTEP))
		return;

	char name[16];
	snprintf(name, sizeof(name), "{blood%d", gEngfuncs.pfnRandomLong(1, 6));

	const int decal = gEngfuncs.pEfxAPI->Draw_DecalIndexFromName(name);

	if (decal)
		gEngfuncs.pEfxAPI->R_DecalShoot(gEngfuncs.pEfxAPI->Draw_DecalIndex(decal),
			gEngfuncs.pEventAPI->EV_IndexFromTrace(&tr), 0, tr.endpos, 0);
}

// fx: make blood (not for the shots replayed when the ragdoll starts: the server already
// made blood for them, the player was still alive)
static void ApplyEvent(CRagdoll &rd, const RagEvent &e, bool fx = false)
{
	if (e.type == 0)
	{
		// the shot that kills throws the body back
		const bool justDied = rd.timer < 0.4f && !rd.asleep;
		Vector hit;

		if (rd.HitByRay(e.a, e.b, e.v1, e.v2, &hit))
		{
			if (justDied)
			{
				// cl_ragdoll_push scales both the push of each shot and the limit of all of them
				const float push = g_pPush ? max(0.0f, g_pPush->value) : 0.5f;

				if (push > 0.0f)
					rd.PushAll(e.b, e.v2 * 0.35f * push, 320.0f * push);
			}

			if (fx)
				RagdollBlood(hit, e.b);
		}
	}
	else
		rd.Explode(e.a, e.v1, e.v2);
}

static void EnsureCvars(void)
{
	if (g_pOn)
		return;

	g_pOn = CVAR_CREATE("cl_ragdoll", "1", FCVAR_ARCHIVE);
	g_pSpin = CVAR_CREATE("cl_ragdoll_spin", "1", FCVAR_ARCHIVE);
	g_pFric = CVAR_CREATE("cl_ragdoll_fric", "0.35", FCVAR_ARCHIVE);
	g_pPower = CVAR_CREATE("cl_ragdoll_power", "1", FCVAR_ARCHIVE);
	g_pPush = CVAR_CREATE("cl_ragdoll_push", "0.5", FCVAR_ARCHIVE);	// how far the killing shot throws the body
}

void Ragdoll_Shot(const float *start, const float *dir, float length, float power)
{
	EnsureCvars();

	if (g_pPower->value <= 0.0f)
		return;

	RagEvent e;

	e.type = 0;
	e.a = Vector(start[0], start[1], start[2]);
	e.b = Vector(dir[0], dir[1], dir[2]);
	e.v1 = length;
	e.v2 = power * g_pPower->value;
	e.time = NowTime();

	AddEvent(e);

	for (int i = 0; i < ENTRIES_MAX; i++)
		if (g_Entries[i].used)
			ApplyEvent(g_Entries[i].rd, e, true);
}

void Ragdoll_Explosion(const float *origin, float radius, float power)
{
	EnsureCvars();

	if (g_pPower->value <= 0.0f)
		return;

	RagEvent e;

	e.type = 1;
	e.a = Vector(origin[0], origin[1], origin[2]);
	e.b = Vector(0.0f, 0.0f, 0.0f);
	e.v1 = radius;
	e.v2 = power * g_pPower->value;
	e.time = NowTime();

	AddEvent(e);

	for (int i = 0; i < ENTRIES_MAX; i++)
		if (g_Entries[i].used)
			ApplyEvent(g_Entries[i].rd, e);
}

// ---- HE grenades: the place where one disappears is the place where it exploded
struct GrenadeTrack { int index; Vector origin; double time; bool active; };
static GrenadeTrack g_Grenades[16];

void Ragdoll_NoteEntity(cl_entity_t *ent, const char *modelname)
{
	if (!ent || !modelname || ent->index <= 0 || !strstr(modelname, "hegrenade"))
		return;

	GrenadeTrack *slot = NULL;

	for (int i = 0; i < 16; i++)
	{
		if (g_Grenades[i].active && g_Grenades[i].index == ent->index) { slot = &g_Grenades[i]; break; }
		if (!slot && !g_Grenades[i].active) slot = &g_Grenades[i];
	}

	if (!slot)
		return;

	slot->active = true;
	slot->index = ent->index;
	slot->origin = ent->origin;
	slot->time = NowTime();
}

void Ragdoll_FrameEnd(void)
{
	const double now = NowTime();

	for (int i = 0; i < 16; i++)
	{
		if (!g_Grenades[i].active || now - g_Grenades[i].time < 0.08)
			continue;

		g_Grenades[i].active = false;

		// grenades that just vanished from the list exploded where they were last seen
		Ragdoll_Explosion(g_Grenades[i].origin, 380.0f, 2600.0f);
	}
}

// ---------------------------------------------------------------- per entity
// true while a player entity still has a ragdoll: the body stays a ragdoll even when the
// server changes its sequence for a moment; it ends when the player has been moved
// (respawn) or after a long time
bool Ragdoll_HasPlayer(cl_entity_t *ent, double now)
{
	for (int i = 0; i < ENTRIES_MAX; i++)
	{
		RagEntry &e = g_Entries[i];

		if (!e.used || e.ent != ent || !e.isPlayer)
			continue;

		if (now - e.lastSeen > 1.0 || now - e.startTime > 12.0 ||
			(e.startOrigin - Vector(ent->origin)).Length() > 80.0f)
		{
			e.used = false;
			return false;
		}

		return true;
	}

	return false;
}

void Ragdoll_Release(cl_entity_t *ent)
{
	for (int i = 0; i < ENTRIES_MAX; i++)
		if (g_Entries[i].used && g_Entries[i].ent == ent && g_Entries[i].isPlayer)
			g_Entries[i].used = false;
}

// true when "death1" of the model is only a short pose
static bool NoDeathAnimation(const studiohdr_t *hdr)
{
	const mstudioseqdesc_t *seq = (const mstudioseqdesc_t *)((const byte *)hdr + hdr->seqindex);

	for (int i = 0; i < hdr->numseq; i++)
		if (!strcmp(seq[i].label, "death1"))
			return seq[i].numframes <= 15; // boomer 13, all other models 29 or more

	return false;
}

bool Ragdoll_Process(cl_entity_t *ent, bool isPlayer, studiohdr_t *hdr,
					 float (*bones)[MAXSTUDIOBONES][3][4], float (*light)[MAXSTUDIOBONES][3][4],
					 double now, int frame)
{
	EnsureCvars();

	if (!ent || !hdr)
		return false;

	// The boomer has no death animation (a short pose upside down in the air), so its body always falls with the physics
	if (g_pOn->value <= 0.0f && !NoDeathAnimation(hdr))
		return false;

	const int numbones = hdr->numbones;

	if (numbones <= 1 || numbones > BONES_MAX)
		return false;

	const float key = isPlayer ? 0.0f : ent->curstate.fuser2;
	RagEntry *r = NULL, *slot = NULL;

	for (int i = 0; i < ENTRIES_MAX; i++)
	{
		RagEntry &e = g_Entries[i];

		// the entity got another model (a new round, another character): drop the old ragdoll
		if (e.used && e.ent == ent && e.key == key && (e.hdr != hdr || e.numbones != numbones))
			e.used = false;

		if (e.used && e.ent == ent && e.key == key && e.hdr == hdr && e.numbones == numbones &&
			(!isPlayer || now - e.lastSeen < 1.0))
		{
			r = &e;
			break;
		}

		if (!slot || !e.used || (slot->used && e.lastSeen < slot->lastSeen))
			slot = &e;
	}

	// the corpse appears where a player has just been ragdolling: continue that one
	if (!r && !isPlayer)
	{
		float bestDist = 90.0f;

		for (int i = 0; i < ENTRIES_MAX; i++)
		{
			RagEntry &e = g_Entries[i];

			if (!e.used || !e.isPlayer || now - e.lastSeen > 3.0)
				continue;

			// only a ragdoll of the same model: bone i of another skeleton is a different bone
			// (taking over the ragdoll of another player who died nearby, e.g. a female model
			// with hair bones, tore the head off and scattered its pieces around the body)
			if (e.hdr != hdr || e.numbones != numbones)
				continue;

			const float d = (e.origin - Vector(ent->origin)).Length();

			if (d < bestDist)
			{
				bestDist = d;
				r = &e;
			}
		}

		if (r)
		{
			r->ent = ent;
			r->key = key;
			r->isPlayer = false;
		}
	}

	if (!r)
	{
		r = slot;

		mstudiobone_t *pb = (mstudiobone_t *)((byte *)hdr + hdr->boneindex);
		int parent[BONES_MAX];
		static char names[BONES_MAX][32];

		for (int i = 0; i < numbones; i++)
		{
			parent[i] = pb[i].parent;
			strncpy(names[i], pb[i].name, 31);
			names[i][31] = 0;
		}

		const float yaw = ent->angles[1] * (3.14159265f / 180.0f);

		r->used = true;
		r->ent = ent;
		r->key = key;
		r->isPlayer = isPlayer;
		r->lastTime = now;
		r->startTime = now;
		r->startOrigin = ent->origin;
		r->lastFrame = -1;
		r->acc = 0.0;
		r->hdr = hdr;
		r->numbones = numbones;
		r->rd.topple = hdr->numseq > 111; // the CS models have 111 sequences, the zombies more
		r->rd.Init(numbones, parent, names, *bones, Vector(cosf(yaw), sinf(yaw), 0.0f), g_pSpin->value);

		// bullets and explosions that happened a moment ago (the one that killed him)
		const double t = NowTime();

		for (int i = 0; i < EVENTS_MAX && i < g_nEvents; i++)
			if (t - g_Events[i].time < 0.5 && t >= g_Events[i].time)
				ApplyEvent(r->rd, g_Events[i]);
	}

	r->lastSeen = now;
	r->origin = ent->origin;

	// ---- simulate once per frame
	if (r->lastFrame != frame)
	{
		r->lastFrame = frame;

		double dt = now - r->lastTime;
		r->lastTime = now;

		if (dt < 0.0 || dt > 0.1)
			dt = 0.0;

		r->acc += dt;

		cvar_t *grav = gEngfuncs.pfnGetCvarPointer("sv_gravity");
		const float g = grav && grav->value > 0.0f ? grav->value : g_fCvarGravity;
		const float fric = max(0.0f, min(1.0f, g_pFric->value));
		const float h = 1.0f / 60.0f;
		int steps = 0;

		while (!r->rd.asleep && r->acc >= h && steps < 3)
		{
			r->acc -= h;
			steps++;
			r->rd.Step(h, g, fric);
		}

		if (r->rd.asleep)
			r->acc = 0.0;
	}

	if (r->rd.nbones != numbones)
		return false;

	for (int i = 0; i < numbones; i++)
	{
		r->rd.GetBone(i, (*bones)[i]);
		memcpy((*light)[i], (*bones)[i], sizeof(float) * 12);
	}

	// the entity follows its pelvis, so it is not culled or lit at the old place
	if (!isPlayer)
	{
		const Vector root = r->rd.BonePos(0);

		ent->origin[0] = root.x;
		ent->origin[1] = root.y;
		ent->origin[2] = root.z;
	}

	return true;
}
