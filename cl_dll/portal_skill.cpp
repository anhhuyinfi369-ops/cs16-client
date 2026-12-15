// PORTAL: teleport gate skill (client side). The server part is regamedll_patch/patch_portal.py.
//
//   +portal / -portal (also +congdc / -congdc)   hold = make the gates, release = gate 2
//   touch button: exec touch/portal/portal.cfg   (the button is "+portal": hold it)
//
// The server sends the user message "PortalState" (byte) to this player only:
//   0 = normal, 1 = making the gates (invisible, fast, no attacks),
//   2 = pulled in through gate 1 (blue), 3 = pulled in through gate 2 (orange)
// While it is not 0 the weapon in the hands is drawn see-through (cl_portal_vm_alpha, 0..255,
// default 128 = 50%). While being pulled movement prediction is turned off (cl_nopred 1),
// so the camera follows the path smoothly; the old value is put back afterwards.
// While making the gates the run keys are not limited to 400 (cl_forwardspeed / cl_backspeed /
// cl_sidespeed are raised, then put back), so mp_portal_speed above 400 works.
//
// Screen effects (cl_portal_fx 1, 0 = off):
//   making the gates : blue ring bursts out of the screen, then the same tunnel as when
//                      pulled through, but faint so the way stays visible
//                      (cl_portal_make_alpha, default 70), the screen a little blue
//   release          : orange ring bursts, the blue goes away
//   pulled through   : the gate's ring bursts, then the animated tunnel (sprites/portal_tunnel.spr,
//                      made from the user's GIF, 29 frames) covers the whole screen
//                      (cl_portal_tunnel_alpha, default 230); coming out: bright flash and
//                      the other gate's ring bursts
// The sprites are client only: sprites/portal_fx_in.spr, portal_fx_out.spr, portal_tunnel.spr.
// Without them only the screen colour is used.

#include "hud.h"
#include "cl_util.h"
#include "const.h"
#include "com_model.h"
#include "studio.h"
#include "entity_state.h"
#include "cl_entity.h"
#include "r_studioint.h"
#include "r_efx.h"
#include "event_api.h"
#include "screenfade.h"
#include "shake.h"
#include "parsemsg.h"

#include <math.h>

extern engine_studio_api_t IEngineStudio;

#define PORTAL_FX_IN   "sprites/portal_fx_in.spr"
#define PORTAL_FX_OUT  "sprites/portal_fx_out.spr"
#define PORTAL_TUNNEL  "sprites/portal_tunnel.spr"
#define PORTAL_TUNNEL_FRAMES 29
#define PORTAL_TUNNEL_FPS    17.5f
#define PORTAL_TUNNEL_SCALE  0.13f // 320x180 sprite 12 units away: covers 16:9 .. 20:9 screens
#define PORTAL_FX_DIST 12.0f   // the rings are drawn this far in front of the eyes

static int s_portalState = 0;
static float s_portalSavedNopred = -1.0f; // < 0 = we did not touch cl_nopred
static float s_portalSavedSpeed[3] = { -1.0f, -1.0f, -1.0f }; // cl_forwardspeed, cl_backspeed, cl_sidespeed
static cvar_t *cl_portal_vm_alpha = nullptr;
static cvar_t *cl_portal_fx = nullptr;
static cvar_t *cl_portal_tunnel_alpha = nullptr;
static cvar_t *cl_portal_make_alpha = nullptr;

// ---- screen rings (temp entity sprites that follow the eyes) ---------------------------------
struct portal_ring_t
{
	TEMPENTITY *te;
	float start, dur;     // dur <= 0: stays until removed
	float s0, s1;         // scale from .. to
	float a0, a1;         // brightness from .. to
	float pulse;          // scale pulse
	bool hold;            // after dur: keep the end values (do not remove)
};

enum { RING_BURST = 0, RING_LOOP = 1, RING_COUNT };

static portal_ring_t s_ring[RING_COUNT];
static float s_portalLastTime = 0.0f;

static const char *s_speedCvars[3] = { "cl_forwardspeed", "cl_backspeed", "cl_sidespeed" };

// the sprite model: the engine only finds models the server precached (CL_LoadModel), so
// load it on the client like a HUD sprite (the same way environment.cpp loads the weather)
static struct model_s *Portal_SpriteModel(const char *name)
{
	int idx = 0;
	struct model_s *mdl = gEngfuncs.CL_LoadModel(name, &idx);

	if (mdl)
		return mdl;

	HSPRITE h = gEngfuncs.pfnSPR_Load(name);

	if (!h)
		return nullptr;

	return const_cast<struct model_s *>(gEngfuncs.GetSpritePointer(h));
}

static void Ring_Kill(int i)
{
	if (s_ring[i].te)
		s_ring[i].te->die = gEngfuncs.GetClientTime(); // the engine frees it

	s_ring[i].te = nullptr;
}

static void Ring_Place(portal_ring_t &r, float now)
{
	vec3_t ang, fwd, right, up, vh;

	gEngfuncs.GetViewAngles(ang);
	gEngfuncs.pfnAngleVectors(ang, fwd, right, up);
	gEngfuncs.pEventAPI->EV_LocalPlayerViewheight(vh);

	for (int k = 0; k < 3; k++)
		r.te->tentOffset[k] = vh[k] + fwd[k] * PORTAL_FX_DIST;

	cl_entity_t *local = gEngfuncs.GetLocalPlayer();

	if (local)
		VectorAdd(local->origin, r.te->tentOffset, r.te->entity.origin);

	float u = (r.dur > 0.0f) ? (now - r.start) / r.dur : 1.0f;

	if (u < 0.0f) u = 0.0f;
	if (u > 1.0f) u = 1.0f;

	float scale = r.s0 + (r.s1 - r.s0) * u;

	if (r.pulse > 0.0f)
		scale *= 1.0f + r.pulse * sinf((now - r.start) * 9.0f);

	r.te->entity.curstate.scale = scale;
	r.te->entity.curstate.renderamt = (int)(r.a0 + (r.a1 - r.a0) * u);
}

static void Ring_StartEx(int i, const char *sprite, int rendermode, float frames, float fps, bool hold,
	float dur, float s0, float s1, float a0, float a1, float pulse)
{
	Ring_Kill(i);

	if (cl_portal_fx && cl_portal_fx->value == 0.0f)
		return;

	cl_entity_t *local = gEngfuncs.GetLocalPlayer();

	if (!local)
		return;

	struct model_s *mdl = Portal_SpriteModel(sprite);

	if (!mdl)
	{
		gEngfuncs.Con_DPrintf("portal: %s not found\n", sprite);
		return;
	}

	TEMPENTITY *te = gEngfuncs.pEfxAPI->CL_TempEntAllocHigh(local->origin, mdl);

	if (!te)
		return;

	float now = gEngfuncs.GetClientTime();

	te->entity.curstate.rendermode = rendermode;
	te->entity.curstate.renderfx = kRenderFxNone;
	te->entity.curstate.rendercolor.r = 255;
	te->entity.curstate.rendercolor.g = 255;
	te->entity.curstate.rendercolor.b = 255;
	te->entity.curstate.framerate = fps;
	te->entity.curstate.frame = 0.0f;
	te->frameMax = frames;
	te->flags = FTENT_PLYRATTACHMENT | FTENT_SPRANIMATE | FTENT_SPRANIMATELOOP;
	te->clientIndex = local->index;
	te->die = now + ((dur > 0.0f && !hold) ? dur + 0.05f : 3600.0f);

	portal_ring_t &r = s_ring[i];
	r.te = te;
	r.start = now;
	r.dur = dur;
	r.s0 = s0; r.s1 = s1;
	r.a0 = a0; r.a1 = a1;
	r.pulse = pulse;
	r.hold = hold;

	Ring_Place(r, now);
}

static void Ring_Start(int i, bool in, float dur, float s0, float s1, float a0, float a1, float pulse)
{
	Ring_StartEx(i, in ? PORTAL_FX_IN : PORTAL_FX_OUT, kRenderTransAdd, 12.0f, 18.0f, false, dur, s0, s1, a0, a1, pulse);
}

// ---- screen colour ------------------------------------------------------------------------------
static void Portal_Fade(int r, int g, int b, int alpha, float dur, int flags)
{
	if (cl_portal_fx && cl_portal_fx->value == 0.0f)
		return;

	screenfade_t sf;
	float now = gEngfuncs.GetClientTime();

	gEngfuncs.pfnGetScreenFade(&sf);

	sf.fader = r;
	sf.fadeg = g;
	sf.fadeb = b;
	sf.fadealpha = alpha;
	sf.fadeFlags = flags;
	sf.fadeEnd = dur;
	sf.fadeReset = 0.0f;
	sf.fadeSpeed = (dur > 0.0f) ? (float)alpha / dur : 0.0f;

	if (flags & FFADE_OUT)
	{
		if (dur > 0.0f)
			sf.fadeSpeed = -sf.fadeSpeed;

		sf.fadeEnd += now;
		sf.fadeTotalEnd = sf.fadeEnd;
		sf.fadeReset = sf.fadeTotalEnd;
	}
	else
	{
		sf.fadeEnd += now;
		sf.fadeTotalEnd = sf.fadeEnd;
		sf.fadeReset = sf.fadeEnd;
	}

	gEngfuncs.pfnSetScreenFade(&sf);
}

// ---- state ----------------------------------------------------------------------------------------
static void Portal_SetState(int state, bool effects)
{
	const int old = s_portalState;
	const bool travel = (state == 2 || state == 3);

	// no prediction while being pulled
	if (travel && s_portalSavedNopred < 0.0f)
	{
		s_portalSavedNopred = gEngfuncs.pfnGetCvarFloat("cl_nopred");
		gEngfuncs.Cvar_SetValue("cl_nopred", 1.0f);
	}
	else if (!travel && s_portalSavedNopred >= 0.0f)
	{
		gEngfuncs.Cvar_SetValue("cl_nopred", s_portalSavedNopred);
		s_portalSavedNopred = -1.0f;
	}

	// run keys not limited to 400 while making the gates (the server limits the speed)
	if (state == 1 && s_portalSavedSpeed[0] < 0.0f)
	{
		for (int i = 0; i < 3; i++)
		{
			s_portalSavedSpeed[i] = gEngfuncs.pfnGetCvarFloat(s_speedCvars[i]);
			gEngfuncs.Cvar_SetValue(s_speedCvars[i], 2000.0f);
		}
	}
	else if (state != 1 && s_portalSavedSpeed[0] >= 0.0f)
	{
		for (int i = 0; i < 3; i++)
			gEngfuncs.Cvar_SetValue(s_speedCvars[i], s_portalSavedSpeed[i]);

		s_portalSavedSpeed[0] = -1.0f;
	}

	s_portalState = state;

	if (state == old)
		return;

	if (!effects)
	{
		Ring_Kill(RING_BURST);
		Ring_Kill(RING_LOOP);

		if (old != 0)
			Portal_Fade(0, 0, 0, 0, 0.0f, 0); // clear
		return;
	}

	if (state == 1)
	{
		// stepping into the blue gate
		Ring_Start(RING_BURST, true, 0.5f, 0.04f, 0.55f, 255.0f, 0.0f, 0.0f);
		float amt = cl_portal_make_alpha ? cl_portal_make_alpha->value : 70.0f;

		if (amt < 0.0f) amt = 0.0f;
		if (amt > 255.0f) amt = 255.0f;

		// faint tunnel: the way stays visible
		Ring_StartEx(RING_LOOP, PORTAL_TUNNEL, kRenderTransTexture, (float)PORTAL_TUNNEL_FRAMES, PORTAL_TUNNEL_FPS, true,
			0.35f, PORTAL_TUNNEL_SCALE * 0.6f, PORTAL_TUNNEL_SCALE, 0.0f, amt, 0.0f);
		Portal_Fade(30, 120, 255, 35, 0.25f, FFADE_OUT | FFADE_STAYOUT);
	}
	else if (travel)
	{
		const bool in = (state == 2);
		float amt = cl_portal_tunnel_alpha ? cl_portal_tunnel_alpha->value : 230.0f;

		if (amt < 0.0f) amt = 0.0f;
		if (amt > 255.0f) amt = 255.0f;

		Ring_Start(RING_BURST, in, 0.45f, 0.04f, 0.6f, 255.0f, 0.0f, 0.0f);

		// the tunnel fades in over 0.25 s and stays until coming out
		Ring_StartEx(RING_LOOP, PORTAL_TUNNEL, kRenderTransTexture, (float)PORTAL_TUNNEL_FRAMES, PORTAL_TUNNEL_FPS, true,
			0.25f, PORTAL_TUNNEL_SCALE * 0.6f, PORTAL_TUNNEL_SCALE, 0.0f, amt, 0.0f);

		if (old == 1)
			Portal_Fade(0, 0, 0, 0, 0.0f, 0); // clear the blue of making the gates
	}
	else if (old == 1)
	{
		// released: gate 2 is made
		Ring_Kill(RING_LOOP);
		Ring_Start(RING_BURST, false, 0.5f, 0.04f, 0.55f, 255.0f, 0.0f, 0.0f);
		Portal_Fade(30, 120, 255, 35, 0.4f, 0);
	}
	else
	{
		// out of the other gate: flash
		Ring_Kill(RING_LOOP);
		Ring_Start(RING_BURST, old != 2, 0.55f, 0.6f, 0.04f, 255.0f, 0.0f, 0.0f);
		Portal_Fade(255, 235, 210, 200, 0.6f, 0);
	}
}

static int MsgFunc_PortalState(const char *pszName, int iSize, void *pbuf)
{
	BufferReader reader(pszName, pbuf, iSize);
	Portal_SetState(reader.ReadByte(), true);
	return 1;
}

static void Cmd_PortalDown(void)
{
	gEngfuncs.pfnServerCmd("portal_sv 1");
}

static void Cmd_PortalUp(void)
{
	gEngfuncs.pfnServerCmd("portal_sv 0");
}

void Portal_Init(void)
{
	static bool done = false;

	if (done)
		return;

	done = true;

	cl_portal_vm_alpha = gEngfuncs.pfnRegisterVariable("cl_portal_vm_alpha", "128", FCVAR_ARCHIVE);
	cl_portal_fx = gEngfuncs.pfnRegisterVariable("cl_portal_fx", "1", FCVAR_ARCHIVE);
	cl_portal_tunnel_alpha = gEngfuncs.pfnRegisterVariable("cl_portal_tunnel_alpha", "230", FCVAR_ARCHIVE);
	cl_portal_make_alpha = gEngfuncs.pfnRegisterVariable("cl_portal_make_alpha", "70", FCVAR_ARCHIVE);

	gEngfuncs.pfnAddCommand("+portal", Cmd_PortalDown);
	gEngfuncs.pfnAddCommand("-portal", Cmd_PortalUp);
	gEngfuncs.pfnAddCommand("+congdc", Cmd_PortalDown);
	gEngfuncs.pfnAddCommand("-congdc", Cmd_PortalUp);
	gEngfuncs.pfnHookUserMsg("PortalState", MsgFunc_PortalState);
}

// every frame (before drawing): rings follow the eyes; a dead / spectating player is never in
// the skill (lost message, map change)
void Portal_Frame(void)
{
	float now = gEngfuncs.GetClientTime();

	// map change / reconnect: the clock went back, the temp entities are gone
	if (now + 1.0f < s_portalLastTime)
	{
		for (int i = 0; i < RING_COUNT; i++)
			s_ring[i].te = nullptr;
	}

	s_portalLastTime = now;

	if (s_portalState != 0 && (gHUD.m_Health.m_iHealth <= 0 || g_iUser1))
		Portal_SetState(0, false);

	for (int i = 0; i < RING_COUNT; i++)
	{
		portal_ring_t &r = s_ring[i];

		if (!r.te)
			continue;

		if (r.dur > 0.0f && !r.hold && now >= r.start + r.dur)
		{
			Ring_Kill(i);
			continue;
		}

		Ring_Place(r, now);
	}
}

// called before the view model is drawn: make it see-through while the skill is active
void Portal_ViewModelAlpha(cl_entity_t *e)
{
	if (!s_portalState || !e || e != gEngfuncs.GetViewModel())
		return;

	int amt = cl_portal_vm_alpha ? (int)cl_portal_vm_alpha->value : 128;

	if (amt >= 255)
		return;

	if (amt < 0)
		amt = 0;

	// the engine sets kRenderNormal every frame (V_SetupViewModel), so set it here, right
	// before the drawing; StudioSetRenderamt also updates the blend the engine uses
	e->curstate.rendermode = kRenderTransTexture;
	IEngineStudio.StudioSetRenderamt(amt);
}
