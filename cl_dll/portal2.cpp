// PORTAL2: skill 2, Portal-style gates shot onto walls (client side).
// The server part (shooting, teleporting) is regamedll_patch/patch_portal2.py.
//
//   portal2 / bancong     shoot a gate: 1st = blue, 2nd = orange (touch button touch/portal2)
//
// Every gate shows the view out of the other gate, like the game Portal:
//   - before the normal view is drawn, the engine draws extra views (ref_params nextView) from a
//     camera put behind the other gate (your camera taken through the gates), at reduced size
//     (cl_portal2_res), with a clip plane at the other gate's wall so the wall does not hide it
//   - each extra view is copied into a texture (glCopyTexSubImage2D)
//   - in the normal view the gate on the wall is drawn with that texture, each point taking the
//     pixel at the same place on the screen -> it looks like a hole into the other place
// The last view drawn is always the normal one, so sounds are heard from the right place.
//
// Cvars: cl_portal2_view 1 (0 = gates only show colour, faster), cl_portal2_res 0.5 (size of
//        the extra views, 0.25 .. 1), cl_portal2_maxviews 2, cl_portal2_novis 1 (draw the whole
//        map in the extra views, else parts can be missing)

#include "hud.h"
#include "cl_util.h"
#include "const.h"
#include "com_model.h"
#include "entity_state.h"
#include "cl_entity.h"
#include "ref_params.h"
#include "triangleapi.h"
#include "render_api.h"
#include "parsemsg.h"
#include "entity_types.h"
#include "studio.h"
#include "r_studioint.h"

extern engine_studio_api_t IEngineStudio;

#include <math.h>
#include <string.h>
#include <stdlib.h>
#include "mapdetail.h"

extern render_api_t gRenderAPI;
bool Studio_View(struct ref_params_s *pp); // [cs16-studio] studio_build.cpp
void V_CalcRefdef_Base(struct ref_params_s *pparams); // view.cpp: the original V_CalcRefdef, renamed

// ---- GL ---------------------------------------------------------------------------------------
#define P2_GL_MODELVIEW         0x1700
#define P2_GL_MODELVIEW_MATRIX  0x0BA6
#define P2_GL_PROJECTION_MATRIX 0x0BA7
#define P2_GL_VIEWPORT          0x0BA2
#define P2_GL_CLIP_PLANE0       0x3000
#define P2_GL_TEXTURE_2D        0x0DE1

typedef void (*p2_glEnable_t)(unsigned int);
typedef void (*p2_glGetFloatv_t)(unsigned int, float *);
typedef void (*p2_glGetIntegerv_t)(unsigned int, int *);
typedef void (*p2_glMatrixMode_t)(unsigned int);
typedef void (*p2_glVoid_t)(void);
typedef void (*p2_glClipPlane_t)(unsigned int, const double *);
typedef void (*p2_glClipPlanef_t)(unsigned int, const float *);
typedef void (*p2_glCopyTexSubImage2D_t)(unsigned int, int, int, int, int, int, int, int);

static struct
{
	bool tried, ok, clip;
	p2_glEnable_t Enable, Disable;
	p2_glGetFloatv_t GetFloatv;
	p2_glGetIntegerv_t GetIntegerv;
	p2_glMatrixMode_t MatrixMode;
	p2_glVoid_t PushMatrix, PopMatrix, LoadIdentity;
	p2_glClipPlane_t ClipPlane;
	p2_glClipPlanef_t ClipPlanef;
	p2_glCopyTexSubImage2D_t CopyTexSubImage2D;
} gl2;

static bool P2_GL(void)
{
	if (gl2.tried)
		return gl2.ok;

	gl2.tried = true;

	if (!gRenderAPI.GL_GetProcAddress)
		return false;

	gl2.Enable = (p2_glEnable_t)gRenderAPI.GL_GetProcAddress("glEnable");
	gl2.Disable = (p2_glEnable_t)gRenderAPI.GL_GetProcAddress("glDisable");
	gl2.GetFloatv = (p2_glGetFloatv_t)gRenderAPI.GL_GetProcAddress("glGetFloatv");
	gl2.GetIntegerv = (p2_glGetIntegerv_t)gRenderAPI.GL_GetProcAddress("glGetIntegerv");
	gl2.MatrixMode = (p2_glMatrixMode_t)gRenderAPI.GL_GetProcAddress("glMatrixMode");
	gl2.PushMatrix = (p2_glVoid_t)gRenderAPI.GL_GetProcAddress("glPushMatrix");
	gl2.PopMatrix = (p2_glVoid_t)gRenderAPI.GL_GetProcAddress("glPopMatrix");
	gl2.LoadIdentity = (p2_glVoid_t)gRenderAPI.GL_GetProcAddress("glLoadIdentity");
	gl2.ClipPlane = (p2_glClipPlane_t)gRenderAPI.GL_GetProcAddress("glClipPlane");
	gl2.ClipPlanef = (p2_glClipPlanef_t)gRenderAPI.GL_GetProcAddress("glClipPlanef");
	gl2.CopyTexSubImage2D = (p2_glCopyTexSubImage2D_t)gRenderAPI.GL_GetProcAddress("glCopyTexSubImage2D");

	gl2.ok = gl2.Enable && gl2.Disable && gl2.GetFloatv && gl2.GetIntegerv && gl2.CopyTexSubImage2D;
	gl2.clip = gl2.ok && gl2.MatrixMode && gl2.PushMatrix && gl2.PopMatrix && gl2.LoadIdentity && (gl2.ClipPlane || gl2.ClipPlanef);

	gEngfuncs.Con_DPrintf("portal2: GL %s, clip plane %s\n", gl2.ok ? "ok" : "MISSING", gl2.clip ? "ok" : "missing (camera moved instead)");
	return gl2.ok;
}

// ---- gates ------------------------------------------------------------------------------------
struct p2_gate_t
{
	bool on;
	vec3_t o, f, r, u;
	float hw, hh;
};

static p2_gate_t s_gate[MAX_PLAYERS + 1][2];

static int MsgFunc_Portal2(const char *pszName, int iSize, void *pbuf)
{
	BufferReader reader(pszName, pbuf, iSize);
	int owner = reader.ReadByte();
	int which = reader.ReadByte();
	int on = reader.ReadByte();

	if (owner < 1 || owner > MAX_PLAYERS || which < 0 || which > 1)
		return 1;

	p2_gate_t &g = s_gate[owner][which];
	g.on = (on != 0);

	if (g.on)
	{
		g.o[0] = reader.ReadCoord();
		g.o[1] = reader.ReadCoord();
		g.o[2] = reader.ReadCoord();
		// out of the surface and the gate's up: walls, floors and ceilings
		for (int k = 0; k < 3; k++)
			g.f[k] = reader.ReadShort() / 10000.0f;

		for (int k = 0; k < 3; k++)
			g.u[k] = reader.ReadShort() / 10000.0f;

		g.hw = reader.ReadShort();
		g.hh = reader.ReadShort();

		float len = sqrtf(g.f[0] * g.f[0] + g.f[1] * g.f[1] + g.f[2] * g.f[2]);

		if (len < 0.01f) { g.f[0] = 1.0f; g.f[1] = 0.0f; g.f[2] = 0.0f; len = 1.0f; }

		for (int k = 0; k < 3; k++)
			g.f[k] /= len;

		len = sqrtf(g.u[0] * g.u[0] + g.u[1] * g.u[1] + g.u[2] * g.u[2]);

		if (len < 0.01f) { g.u[0] = 0.0f; g.u[1] = 0.0f; g.u[2] = 1.0f; len = 1.0f; }

		for (int k = 0; k < 3; k++)
			g.u[k] /= len;

		g.r[0] = g.u[1] * g.f[2] - g.u[2] * g.f[1];
		g.r[1] = g.u[2] * g.f[0] - g.u[0] * g.f[2];
		g.r[2] = g.u[0] * g.f[1] - g.u[1] * g.f[0];
	}

	return 1;
}

// ---- the portal gun in the hands (models/v_portal.mdl) ----------------------------------------
// Not a weapon: the server says when it is out (user message "Portal2Gun"), the view model is
// swapped for it at draw time (Portal2_ViewModel, GameStudioModelRenderer.cpp).
static cvar_t *cl_portal2_gun;
static model_t *s_gunModel = nullptr;
static bool s_gunTried = false;
static bool s_gunOn = false;
static int s_gunSeq = 0;
static float s_gunStart = 0.0f;
static float s_gunIdleAt = -1.0f;
static int s_gunSeqIdle = 0, s_gunSeqFire1 = 1, s_gunSeqFire2 = 2, s_gunSeqDraw = 4;
static float s_gunLenFire1 = 0.55f, s_gunLenFire2 = 0.55f, s_gunLenDraw = 1.0f;
static int s_gunRestoreFrames = 0;

static int Gun_FindSeq(studiohdr_t *hdr, const char *name, int def, float *len)
{
	mstudioseqdesc_t *seq = (mstudioseqdesc_t *)((byte *)hdr + hdr->seqindex);

	for (int i = 0; i < hdr->numseq; i++)
	{
		if (!strcmp(seq[i].label, name))
		{
			if (len && seq[i].fps > 0.0f)
				*len = (seq[i].numframes - 1) / seq[i].fps;
			return i;
		}
	}

	return (def < hdr->numseq) ? def : 0;
}

static model_t *Gun_Model(void)
{
	if (s_gunTried)
		return s_gunModel;

	s_gunTried = true;

	// precached by the server (patch_portal2.py) when the file is there; else load it here
	int idx = 0;
	s_gunModel = gEngfuncs.CL_LoadModel("models/v_portal.mdl", &idx);

	if (!s_gunModel)
		s_gunModel = IEngineStudio.Mod_ForName("models/v_portal.mdl", 0);

	studiohdr_t *hdr = (s_gunModel && s_gunModel->type == mod_studio) ? (studiohdr_t *)IEngineStudio.Mod_Extradata(s_gunModel) : nullptr;

	if (!hdr || hdr->numseq <= 0)
	{
		s_gunModel = nullptr;
		gEngfuncs.Con_DPrintf("portal2: models/v_portal.mdl not found, the weapon stays in the hands\n");
		return nullptr;
	}

	s_gunSeqIdle = Gun_FindSeq(hdr, "idle", 0, NULL);
	s_gunSeqFire1 = Gun_FindSeq(hdr, "fire1", 1, &s_gunLenFire1);
	s_gunSeqFire2 = Gun_FindSeq(hdr, "fire2", 2, &s_gunLenFire2);
	s_gunSeqDraw = Gun_FindSeq(hdr, "draw", 0, &s_gunLenDraw);
	return s_gunModel;
}

static void Gun_Play(int seq, float len)
{
	s_gunSeq = seq;
	s_gunStart = gEngfuncs.GetClientTime();
	s_gunIdleAt = (len > 0.0f) ? s_gunStart + len : -1.0f;
}

static void Gun_Hide(void)
{
	if (s_gunOn)
		s_gunRestoreFrames = 3;

	s_gunOn = false;
	s_gunIdleAt = -1.0f;
}

static int MsgFunc_Portal2Gun(const char *pszName, int iSize, void *pbuf)
{
	BufferReader reader(pszName, pbuf, iSize);
	const int what = reader.ReadByte();

	if (what == 0 || !cl_portal2_gun || cl_portal2_gun->value <= 0.0f || !Gun_Model())
	{
		Gun_Hide();
		return 1;
	}

	if (what == 1)
	{
		s_gunOn = true;
		Gun_Play(s_gunSeqDraw, s_gunLenDraw);
	}
	else if (s_gunOn)
		Gun_Play(what == 3 ? s_gunSeqFire2 : s_gunSeqFire1, what == 3 ? s_gunLenFire2 : s_gunLenFire1);

	return 1;
}

// GameStudioModelRenderer.cpp R_StudioDrawModel: the gun instead of the weapon
void Portal2_ViewModel(cl_entity_t *e)
{
	if (!e || e != gEngfuncs.GetViewModel())
		return;

	const float now = gEngfuncs.GetClientTime();

	if (s_gunOn && (gHUD.m_Health.m_iHealth <= 0 || g_iUser1 || now + 1.0f < s_gunStart))
		Gun_Hide(); // dead, spectating, map change

	if (s_gunOn && s_gunModel && e->model)
	{
		if (s_gunIdleAt >= 0.0f && now >= s_gunIdleAt)
			Gun_Play(s_gunSeqIdle, -1.0f);

		e->model = s_gunModel;
		e->curstate.sequence = s_gunSeq;
		e->curstate.animtime = s_gunStart;
		e->curstate.frame = 0.0f;
		e->curstate.framerate = 1.0f;
		e->curstate.body = 0;
		e->curstate.skin = 0;
		e->latched.prevsequence = s_gunSeq; // no blending with the weapon's bones
		e->latched.sequencetime = 0.0f;
	}
	else if (s_gunRestoreFrames > 0)
	{
		s_gunRestoreFrames--;
		e->latched.prevsequence = e->curstate.sequence;
		e->latched.sequencetime = 0.0f;
	}
}

static void Cmd_Portal2(void)
{
	gEngfuncs.pfnServerCmd("portal2_sv");
}

static cvar_t *cl_portal2_view, *cl_portal2_res, *cl_portal2_maxviews, *cl_portal2_novis, *cl_portal2_self;

// a copy of the local player: in first person the engine leaves the local player out of the
// frame, this copy puts it back (GameStudioModelRenderer.cpp draws it only in the views through
// a gate, like the engine draws it in third person)
static cl_entity_t s_self;
static bool s_selfOn = false;

cl_entity_t *Portal2_SelfEntity(void)
{
	return s_selfOn ? &s_self : NULL;
}

static void AddSelf(void)
{
	if (!cl_portal2_self || cl_portal2_self->value <= 0.0f || CL_IsThirdPerson() || g_iUser1)
		return;

	cl_entity_t *lp = gEngfuncs.GetLocalPlayer();

	if (!lp || !lp->model || lp->index <= 0)
		return;

	if (gHUD.m_Health.m_iHealth <= 0 || (lp->curstate.effects & EF_NODRAW))
		return;

	s_self = *lp;
	s_self.player = 0;                     // else the engine skips it (local player, first person)
	s_self.curstate.effects &= EF_NODRAW;  // no second muzzle flash / lights

	s_selfOn = true;
	gEngfuncs.CL_CreateVisibleEntity(ET_NORMAL, &s_self);
}

void Portal2_Init(void)
{
	static bool done = false;

	if (done)
		return;

	done = true;

	cl_portal2_view = gEngfuncs.pfnRegisterVariable("cl_portal2_view", "1", FCVAR_ARCHIVE);
	cl_portal2_res = gEngfuncs.pfnRegisterVariable("cl_portal2_res", "0.5", FCVAR_ARCHIVE);
	cl_portal2_maxviews = gEngfuncs.pfnRegisterVariable("cl_portal2_maxviews", "2", FCVAR_ARCHIVE);
	cl_portal2_novis = gEngfuncs.pfnRegisterVariable("cl_portal2_novis", "1", FCVAR_ARCHIVE);
	cl_portal2_self = gEngfuncs.pfnRegisterVariable("cl_portal2_self", "1", FCVAR_ARCHIVE);
	cl_portal2_gun = gEngfuncs.pfnRegisterVariable("cl_portal2_gun", "1", FCVAR_ARCHIVE);

	gEngfuncs.pfnAddCommand("portal2", Cmd_Portal2);
	gEngfuncs.pfnAddCommand("bancong", Cmd_Portal2);
	gEngfuncs.pfnHookUserMsg("Portal2", MsgFunc_Portal2);
	gEngfuncs.pfnHookUserMsg("Portal2Gun", MsgFunc_Portal2Gun);
}

// ---- the extra views --------------------------------------------------------------------------
#define P2_MAXJOBS 2

struct p2_job_t
{
	int owner, gate;          // the gate this view is drawn on (seen through)
	vec3_t org, ang;          // camera
	vec3_t fwd, right, up;
	float plane[4];           // world plane of the other gate (keep the side in front)
};

static p2_job_t s_job[P2_MAXJOBS];
static int s_jobCount = 0, s_jobIdx = -1;       // s_jobIdx >= 0: drawing that extra view
static vec3_t s_mainOrg, s_mainAng;
static int s_mainViewport[4];
static int s_frame = 0;
static float s_savedNovis = -1.0f;

struct p2_rt_t
{
	int tex, texW, texH;      // the texture and its real size
	int w, h;                 // the picture copied into it
	int frame;                // frame it was made in
	int owner, gate;          // for which gate
};

static p2_rt_t s_rt[P2_MAXJOBS];

bool Portal2_InPass(void)
{
	return s_jobIdx >= 0;
}

static float Dot(const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

// a point / direction through gate X, out of gate Y (turned around)
static void MapPoint(const p2_gate_t &X, const p2_gate_t &Y, const float *p, float *out)
{
	vec3_t d = { p[0] - X.o[0], p[1] - X.o[1], p[2] - X.o[2] };
	float a = Dot(d, X.f), b = Dot(d, X.r), c = Dot(d, X.u);

	for (int k = 0; k < 3; k++)
		out[k] = Y.o[k] - Y.f[k] * a - Y.r[k] * b + Y.u[k] * c;
}

static void MapDir(const p2_gate_t &X, const p2_gate_t &Y, const float *v, float *out)
{
	float a = Dot(v, X.f), b = Dot(v, X.r), c = Dot(v, X.u);

	for (int k = 0; k < 3; k++)
		out[k] = -Y.f[k] * a - Y.r[k] * b + Y.u[k] * c;
}

static void DirToAngles(const float *f, const float *up, float *ang)
{
	float len = sqrtf(f[0] * f[0] + f[1] * f[1]);

	ang[0] = -atan2f(f[2], len) * 180.0f / (float)M_PI; // positive = looking down
	ang[1] = atan2f(f[1], f[0]) * 180.0f / (float)M_PI;
	ang[2] = 0.0f;

	// roll: compare the wanted up with the up of pitch/yaw only
	vec3_t fw, rt, upNoRoll;
	gEngfuncs.pfnAngleVectors(ang, fw, rt, upNoRoll);
	ang[2] = atan2f(-Dot(up, rt), Dot(up, upNoRoll)) * 180.0f / (float)M_PI;
}

// is gate X worth an extra view from this camera?
static bool GateVisible(const p2_gate_t &X, const float *org, const float *fwd, float *distOut)
{
	vec3_t d = { org[0] - X.o[0], org[1] - X.o[1], org[2] - X.o[2] };

	if (Dot(d, X.f) < 1.0f)
		return false; // behind the wall

	float dist = sqrtf(Dot(d, d));

	if (dist > 3000.0f)
		return false;

	// any corner roughly in front of the camera
	bool any = false;

	for (int i = 0; i < 4 && !any; i++)
	{
		float sx = (i & 1) ? 1.0f : -1.0f, sy = (i & 2) ? 1.0f : -1.0f;
		vec3_t c, v;

		for (int k = 0; k < 3; k++)
			c[k] = X.o[k] + X.r[k] * X.hw * sx + X.u[k] * X.hh * sy;

		for (int k = 0; k < 3; k++)
			v[k] = c[k] - org[k];

		float l = sqrtf(Dot(v, v));

		if (l < 1.0f || Dot(v, fwd) / l > 0.3f)
			any = true;
	}

	*distOut = dist;
	return any;
}

static void SetupJob(struct ref_params_s *pp, int i)
{
	p2_job_t &j = s_job[i];
	const p2_gate_t &X = s_gate[j.owner][j.gate];
	const p2_gate_t &Y = s_gate[j.owner][1 - j.gate];

	vec3_t f, r, u;
	gEngfuncs.pfnAngleVectors(s_mainAng, f, r, u);

	MapPoint(X, Y, s_mainOrg, j.org);
	MapDir(X, Y, f, j.fwd);
	MapDir(X, Y, r, j.right);
	MapDir(X, Y, u, j.up);
	DirToAngles(j.fwd, j.up, j.ang);

	// keep only what is in front of gate Y's wall
	j.plane[0] = Y.f[0];
	j.plane[1] = Y.f[1];
	j.plane[2] = Y.f[2];
	j.plane[3] = -(Dot(Y.f, Y.o) + 0.5f);

	vec3_t camOrg = { j.org[0], j.org[1], j.org[2] };

	if (gl2.clip)
	{
		// the plane in eye space: x = right, y = up, z = -forward
		float eq[4];
		eq[0] = Dot(j.plane, j.right);
		eq[1] = Dot(j.plane, j.up);
		eq[2] = -Dot(j.plane, j.fwd);
		eq[3] = Dot(j.plane, j.org) + j.plane[3];

		gl2.MatrixMode(P2_GL_MODELVIEW);
		gl2.PushMatrix();
		gl2.LoadIdentity();

		if (gl2.ClipPlane)
		{
			double deq[4] = { eq[0], eq[1], eq[2], eq[3] };
			gl2.ClipPlane(P2_GL_CLIP_PLANE0, deq);
		}
		else
			gl2.ClipPlanef(P2_GL_CLIP_PLANE0, eq);

		gl2.PopMatrix();
		gl2.Enable(P2_GL_CLIP_PLANE0);
	}
	else
	{
		// no clip plane: move the camera forward out of the wall (not exact, but visible)
		float s = Dot(j.plane, camOrg) + j.plane[3];
		float fd = Dot(j.plane, j.fwd);

		if (s < 2.0f && fd > 0.05f)
		{
			float t = (2.0f - s) / fd;

			for (int k = 0; k < 3; k++)
				camOrg[k] += j.fwd[k] * t;
		}
	}

	VectorCopy(camOrg, pp->vieworg);
	VectorCopy(j.ang, pp->viewangles);

	float res = cl_portal2_res ? cl_portal2_res->value : 0.5f;

	if (res < 0.25f) res = 0.25f;
	if (res > 1.0f) res = 1.0f;

	pp->viewport[0] = s_mainViewport[0];
	pp->viewport[1] = s_mainViewport[1];
	pp->viewport[2] = (int)(s_mainViewport[2] * res);
	pp->viewport[3] = (int)(s_mainViewport[3] * res);
	pp->nextView = 1;

	s_jobIdx = i;
}

static void RestoreMain(struct ref_params_s *pp)
{
	VectorCopy(s_mainOrg, pp->vieworg);
	VectorCopy(s_mainAng, pp->viewangles);

	for (int k = 0; k < 4; k++)
		pp->viewport[k] = s_mainViewport[k];

	pp->nextView = 0;
	s_jobIdx = -1;

	if (s_savedNovis >= 0.0f)
	{
		gEngfuncs.Cvar_SetValue("r_novis", s_savedNovis);
		s_savedNovis = -1.0f;
	}
}

void ZClassHud_View(struct ref_params_s *pp); // [zclass] zclass_hud.cpp

// the exported V_CalcRefdef now lives here (engine finds it by the table in cdll_int.cpp or by name)
static void CalcRefdef(struct ref_params_s *pp)
{
	if (pp->nextView == 0)
	{
		// first call of the frame: the normal view
		s_jobIdx = -1;
		s_jobCount = 0;
		s_frame++;
		s_selfOn = false;

		V_CalcRefdef_Base(pp);

		if (Studio_View(pp))
			return; // [cs16-studio] map builder: its own camera

		ZClassHud_View(pp); // [zclass] place of the class preview

		if (pp->nextView || pp->onlyClientDraw || g_iUser1 || pp->intermission)
			return; // spectator picture-in-picture, overview...

		if (!cl_portal2_view || cl_portal2_view->value == 0.0f || !P2_GL())
			return;

		VectorCopy(pp->vieworg, s_mainOrg);
		VectorCopy(pp->viewangles, s_mainAng);

		for (int k = 0; k < 4; k++)
			s_mainViewport[k] = pp->viewport[k];

		int maxJobs = cl_portal2_maxviews ? (int)cl_portal2_maxviews->value : 2;

		if (maxJobs > P2_MAXJOBS) maxJobs = P2_MAXJOBS;
		if (maxJobs < 0) maxJobs = 0;

		float bestDist[P2_MAXJOBS];
		vec3_t fwd, r, u;
		gEngfuncs.pfnAngleVectors(s_mainAng, fwd, r, u);

		for (int o = 1; o <= MAX_PLAYERS; o++)
		{
			if (!s_gate[o][0].on || !s_gate[o][1].on)
				continue;

			for (int g = 0; g < 2; g++)
			{
				float dist;

				if (!GateVisible(s_gate[o][g], s_mainOrg, fwd, &dist))
					continue;

				// keep the nearest ones
				int slot = -1;

				if (s_jobCount < maxJobs)
					slot = s_jobCount++;
				else
				{
					for (int k = 0; k < s_jobCount; k++)
						if (dist < bestDist[k] && (slot < 0 || bestDist[k] > bestDist[slot]))
							slot = k;
				}

				if (slot < 0)
					continue;

				s_job[slot].owner = o;
				s_job[slot].gate = g;
				bestDist[slot] = dist;
			}
		}

		if (!s_jobCount)
			return;

		AddSelf();

		if (cl_portal2_novis && cl_portal2_novis->value != 0.0f)
		{
			s_savedNovis = gEngfuncs.pfnGetCvarFloat("r_novis");
			gEngfuncs.Cvar_SetValue("r_novis", 1.0f);
		}

		SetupJob(pp, 0);
		return;
	}

	// the engine comes back after an extra view
	if (s_jobIdx < 0)
	{
		V_CalcRefdef_Base(pp); // not ours (spectator inset)
		return;
	}

	if (s_jobIdx + 1 < s_jobCount)
		SetupJob(pp, s_jobIdx + 1);
	else
		RestoreMain(pp);
}

void DLLEXPORT V_CalcRefdef(struct ref_params_s *pp)
{
	if (pp->nextView == 0)
		Aspect_Begin(); // [mapdetail] 4:3, 16:9

	CalcRefdef(pp);

	if (pp->nextView == 0)
		Aspect_View(pp);
}

// end of an extra view (HUD_DrawTransparentTriangles): copy the picture into a texture
void Portal2_EndPass(void)
{
	if (s_jobIdx < 0 || !gl2.ok)
		return;

	if (gl2.clip)
		gl2.Disable(P2_GL_CLIP_PLANE0);

	int vp[4];
	gl2.GetIntegerv(P2_GL_VIEWPORT, vp);

	p2_rt_t &rt = s_rt[s_jobIdx];

	if (vp[2] <= 0 || vp[3] <= 0)
		return;

	if (!rt.tex || rt.w != vp[2] || rt.h != vp[3])
	{
		if (rt.tex)
			gRenderAPI.GL_FreeTexture(rt.tex);

		char name[32];
		_snprintf(name, sizeof(name), "*portal2_rt%d", s_jobIdx);

		void *zero = calloc((size_t)vp[2] * vp[3], 4);
		rt.tex = gRenderAPI.GL_CreateTexture(name, vp[2], vp[3], zero, (texFlags_t)(TF_NOMIPMAP | TF_CLAMP));
		free(zero);

		rt.w = vp[2];
		rt.h = vp[3];
		rt.texW = rt.tex ? (int)gRenderAPI.RenderGetParm(PARM_TEX_WIDTH, rt.tex) : 0;
		rt.texH = rt.tex ? (int)gRenderAPI.RenderGetParm(PARM_TEX_HEIGHT, rt.tex) : 0;

		if (rt.texW <= 0) rt.texW = rt.w;
		if (rt.texH <= 0) rt.texH = rt.h;
	}

	if (!rt.tex)
		return;

	int cw = rt.w < rt.texW ? rt.w : rt.texW;
	int ch = rt.h < rt.texH ? rt.h : rt.texH;

	gRenderAPI.GL_Bind(0, rt.tex);
	gl2.CopyTexSubImage2D(P2_GL_TEXTURE_2D, 0, 0, 0, vp[0], vp[1], cw, ch);

	rt.frame = s_frame;
	rt.owner = s_job[s_jobIdx].owner;
	rt.gate = s_job[s_jobIdx].gate;
}

// ---- drawing the gates (HUD_DrawNormalTriangles, every view) -----------------------------------
static void Vtx(const float *p)
{
	gEngfuncs.pTriAPI->Vertex3f(p[0], p[1], p[2]);
}

static void GatePoint(const p2_gate_t &g, float sx, float sy, float out_, float *p)
{
	for (int k = 0; k < 3; k++)
		p[k] = g.o[k] + g.r[k] * (g.hw * sx) + g.u[k] * (g.hh * sy) + g.f[k] * out_;
}

static void DrawFrame(const p2_gate_t &g, int which, float pulse)
{
	const float cr = which ? 1.0f : 0.25f, cg = which ? 0.55f : 0.6f, cb = which ? 0.1f : 1.0f;

	gRenderAPI.GL_Bind(0, gHUD.m_WhiteTex);
	gEngfuncs.pTriAPI->RenderMode(kRenderTransAdd);

	// bands: (inside, outside, brightness)
	const float bands[3][3] = { { 0.0f, 3.0f, 0.95f }, { 3.0f, 7.0f, 0.45f }, { 7.0f, 13.0f, 0.18f } };

	for (int b = 0; b < 3; b++)
	{
		float a = bands[b][2] * pulse;
		gEngfuncs.pTriAPI->Color4f(cr * a, cg * a, cb * a, 1.0f);

		float i0x = 1.0f + bands[b][0] / g.hw, i0y = 1.0f + bands[b][0] / g.hh;
		float i1x = 1.0f + bands[b][1] / g.hw, i1y = 1.0f + bands[b][1] / g.hh;

		// four sides as quads (inner corners .. outer corners)
		const float cx[4] = { -1, 1, 1, -1 }, cy[4] = { -1, -1, 1, 1 };

		gEngfuncs.pTriAPI->Begin(TRI_QUADS);

		for (int s = 0; s < 4; s++)
		{
			int n = (s + 1) & 3;
			float p0[3], p1[3], p2[3], p3[3];

			GatePoint(g, cx[s] * i0x, cy[s] * i0y, 0.7f, p0);
			GatePoint(g, cx[n] * i0x, cy[n] * i0y, 0.7f, p1);
			GatePoint(g, cx[n] * i1x, cy[n] * i1y, 0.7f, p2);
			GatePoint(g, cx[s] * i1x, cy[s] * i1y, 0.7f, p3);

			gEngfuncs.pTriAPI->TexCoord2f(0, 0); Vtx(p0);
			gEngfuncs.pTriAPI->TexCoord2f(1, 0); Vtx(p1);
			gEngfuncs.pTriAPI->TexCoord2f(1, 1); Vtx(p2);
			gEngfuncs.pTriAPI->TexCoord2f(0, 1); Vtx(p3);
		}

		gEngfuncs.pTriAPI->End();
	}
}

static void DrawFill(const p2_gate_t &g, int which, bool paired)
{
	// no picture: a coloured, see-through fill
	const float cr = which ? 1.0f : 0.2f, cg = which ? 0.5f : 0.55f, cb = which ? 0.1f : 1.0f;
	const float a = paired ? 0.55f : 0.3f;

	gRenderAPI.GL_Bind(0, gHUD.m_WhiteTex);
	gEngfuncs.pTriAPI->RenderMode(kRenderTransAdd);
	gEngfuncs.pTriAPI->Color4f(cr * a, cg * a, cb * a, 1.0f);

	float p[3];
	gEngfuncs.pTriAPI->Begin(TRI_QUADS);
	gEngfuncs.pTriAPI->TexCoord2f(0, 0); GatePoint(g, -1, -1, 0.6f, p); Vtx(p);
	gEngfuncs.pTriAPI->TexCoord2f(1, 0); GatePoint(g, 1, -1, 0.6f, p); Vtx(p);
	gEngfuncs.pTriAPI->TexCoord2f(1, 1); GatePoint(g, 1, 1, 0.6f, p); Vtx(p);
	gEngfuncs.pTriAPI->TexCoord2f(0, 1); GatePoint(g, -1, 1, 0.6f, p); Vtx(p);
	gEngfuncs.pTriAPI->End();
}

// the picture of the other side, each point taking the pixel at its own place on the screen
static bool DrawView(const p2_gate_t &g, const p2_rt_t &rt)
{
	float mv[16], pr[16], m[16];

	gl2.GetFloatv(P2_GL_MODELVIEW_MATRIX, mv);
	gl2.GetFloatv(P2_GL_PROJECTION_MATRIX, pr);

	// m = pr * mv (column major)
	for (int c = 0; c < 4; c++)
		for (int r = 0; r < 4; r++)
			m[c * 4 + r] = pr[0 * 4 + r] * mv[c * 4 + 0] + pr[1 * 4 + r] * mv[c * 4 + 1] + pr[2 * 4 + r] * mv[c * 4 + 2] + pr[3 * 4 + r] * mv[c * 4 + 3];

	const float sx = (float)rt.w / (float)rt.texW;
	const float sy = (float)rt.h / (float)rt.texH;

	enum { NX = 6, NY = 10 };
	float pts[NY + 1][NX + 1][3], uv[NY + 1][NX + 1][2];

	for (int y = 0; y <= NY; y++)
	{
		for (int x = 0; x <= NX; x++)
		{
			float *p = pts[y][x];
			GatePoint(g, -1.0f + 2.0f * x / NX, -1.0f + 2.0f * y / NY, 0.6f, p);

			float cx = m[0] * p[0] + m[4] * p[1] + m[8] * p[2] + m[12];
			float cy = m[1] * p[0] + m[5] * p[1] + m[9] * p[2] + m[13];
			float cw = m[3] * p[0] + m[7] * p[1] + m[11] * p[2] + m[15];

			if (cw < 0.01f)
				cw = 0.01f; // a point behind the camera (very close gate): clamp

			uv[y][x][0] = (cx / cw * 0.5f + 0.5f) * sx;
			uv[y][x][1] = (cy / cw * 0.5f + 0.5f) * sy;
		}
	}

	gRenderAPI.GL_Bind(0, rt.tex);
	gEngfuncs.pTriAPI->RenderMode(kRenderNormal);
	gEngfuncs.pTriAPI->Color4f(1.0f, 1.0f, 1.0f, 1.0f);
	gEngfuncs.pTriAPI->Begin(TRI_QUADS);

	for (int y = 0; y < NY; y++)
	{
		for (int x = 0; x < NX; x++)
		{
			gEngfuncs.pTriAPI->TexCoord2f(uv[y][x][0], uv[y][x][1]); Vtx(pts[y][x]);
			gEngfuncs.pTriAPI->TexCoord2f(uv[y][x + 1][0], uv[y][x + 1][1]); Vtx(pts[y][x + 1]);
			gEngfuncs.pTriAPI->TexCoord2f(uv[y + 1][x + 1][0], uv[y + 1][x + 1][1]); Vtx(pts[y + 1][x + 1]);
			gEngfuncs.pTriAPI->TexCoord2f(uv[y + 1][x][0], uv[y + 1][x][1]); Vtx(pts[y + 1][x]);
		}
	}

	gEngfuncs.pTriAPI->End();
	return true;
}

void Portal2_DrawGates(void)
{
	static float lastTime = 0.0f;
	float now = gEngfuncs.GetClientTime();

	// map change / reconnect: forget the gates (the server sends them again)
	if (now + 1.0f < lastTime)
	{
		memset(s_gate, 0, sizeof(s_gate));

		// the gun model may be freed with the old map: load it again
		Gun_Hide();
		s_gunTried = false;
		s_gunModel = nullptr;
	}

	lastTime = now;

	if (!gHUD.m_WhiteTex)
		return;

	const bool mainView = (s_jobIdx < 0);
	const float pulse = 0.85f + 0.15f * sinf(now * 4.0f);

	gEngfuncs.pTriAPI->CullFace(TRI_NONE);

	for (int o = 1; o <= MAX_PLAYERS; o++)
	{
		const bool paired = s_gate[o][0].on && s_gate[o][1].on;

		for (int w = 0; w < 2; w++)
		{
			const p2_gate_t &g = s_gate[o][w];

			if (!g.on)
				continue;

			// the gate this extra view looks out of: the camera is right behind it, its fill
			// and frame would cover the whole picture (blue / orange tint)
			if (!mainView && o == s_job[s_jobIdx].owner && w == 1 - s_job[s_jobIdx].gate)
				continue;

			bool drawn = false;

			if (mainView && paired && gl2.ok)
			{
				for (int k = 0; k < P2_MAXJOBS; k++)
				{
					const p2_rt_t &rt = s_rt[k];

					if (rt.tex && rt.frame == s_frame && rt.owner == o && rt.gate == w)
					{
						drawn = DrawView(g, rt);
						break;
					}
				}
			}

			if (!drawn)
				DrawFill(g, w, paired);

			DrawFrame(g, w, pulse);
		}
	}

	gEngfuncs.pTriAPI->RenderMode(kRenderNormal);
	gEngfuncs.pTriAPI->CullFace(TRI_FRONT);
}
