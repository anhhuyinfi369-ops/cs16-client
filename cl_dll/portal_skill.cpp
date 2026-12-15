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
// Screen effects (cl_portal_fx 1, 0 = off), drawn on the screen (tri.cpp calls Portal_DrawScreen),
// so they look the same in first and third person:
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
#include "triangleapi.h"
#include "r_efx.h"
#include "event_api.h"
#include "screenfade.h"
#include "shake.h"
#include "parsemsg.h"
#include "pm_defs.h"

#include <math.h>

extern engine_studio_api_t IEngineStudio;

#define PORTAL_FX_IN   "sprites/portal_fx_in.spr"
#define PORTAL_FX_OUT  "sprites/portal_fx_out.spr"
#define PORTAL_TUNNEL  "sprites/portal_tunnel.spr"
#define PORTAL_TUNNEL_FRAMES 29
#define PORTAL_TUNNEL_FPS    17.5f
#define PORTAL_FX_DIST 5.0f    // drawn this far in front of the camera (the near plane is 4)

static int s_portalState = 0;
static float s_portalSavedNopred = -1.0f; // < 0 = we did not touch cl_nopred
static float s_portalSavedSpeed[3] = { -1.0f, -1.0f, -1.0f }; // cl_forwardspeed, cl_backspeed, cl_sidespeed
static cvar_t *cl_portal_vm_alpha = nullptr;
static cvar_t *cl_portal_fx = nullptr;
static cvar_t *cl_portal_tunnel_alpha = nullptr;
static cvar_t *cl_portal_make_alpha = nullptr;

// ---- screen effects (drawn on the screen itself, in front of the camera) ---------------------
// Drawn from HUD_DrawTransparentTriangles (tri.cpp) with the triangle API, right in front of the
// camera the engine is drawing from (IEngineStudio.GetViewInfo), so they stay glued to the
// screen in first AND third person and never lag or shake.
struct portal_ring_t
{
	struct model_s *mdl;  // nullptr = off
	int rendermode;
	float frames, fps;
	bool full;            // true: covers the whole screen (tunnel), false: square ring
	float start, dur;     // dur <= 0: stays until removed
	float s0, s1;         // size from .. to (full: 1 = the screen; ring: part of the screen height)
	float a0, a1;         // brightness 0..255 from .. to
	bool hold;            // after dur: keep the end values (do not remove)
	cvar_t *alphaCvar;    // if set: the end brightness is read from it every frame (live)
};

enum { RING_LOOP = 0, RING_BURST = 1, RING_COUNT }; // drawn in this order (burst on top)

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
	s_ring[i].mdl = nullptr;
}

static void Ring_StartEx(int i, const char *sprite, int rendermode, float frames, float fps, bool full, bool hold,
	float dur, float s0, float s1, float a0, float a1)
{
	Ring_Kill(i);

	if (cl_portal_fx && cl_portal_fx->value == 0.0f)
		return;

	struct model_s *mdl = Portal_SpriteModel(sprite);

	if (!mdl)
	{
		gEngfuncs.Con_DPrintf("portal: %s not found\n", sprite);
		return;
	}

	portal_ring_t &r = s_ring[i];
	r.mdl = mdl;
	r.rendermode = rendermode;
	r.frames = frames;
	r.fps = fps;
	r.full = full;
	r.hold = hold;
	r.start = gEngfuncs.GetClientTime();
	r.dur = dur;
	r.s0 = s0; r.s1 = s1;
	r.a0 = a0; r.a1 = a1;
	r.alphaCvar = nullptr;
}

// a ring of the gate's colour; size = part of the screen height
static void Ring_Start(int i, bool in, float dur, float s0, float s1, float a0, float a1)
{
	Ring_StartEx(i, in ? PORTAL_FX_IN : PORTAL_FX_OUT, kRenderTransAdd, 12.0f, 18.0f, false, false, dur, s0, s1, a0, a1);
}

// the tunnel from the GIF over the whole screen; it fades in during dur and stays
static void Tunnel_Start(float dur, float amt, cvar_t *alphaCvar)
{
	// kRenderTransAlpha: the only mode where the engine's triangle API really uses the alpha
	// (the other modes only make the picture darker, it stays covering the screen)
	Ring_StartEx(RING_LOOP, PORTAL_TUNNEL, kRenderTransAlpha, (float)PORTAL_TUNNEL_FRAMES, PORTAL_TUNNEL_FPS, true, true,
		dur, 1.35f, 1.0f, 0.0f, amt);
	s_ring[RING_LOOP].alphaCvar = alphaCvar;
}

// called from HUD_DrawTransparentTriangles (tri.cpp)
void Portal_DrawScreen(void)
{
	bool any = false;

	for (int i = 0; i < RING_COUNT; i++)
		any = any || s_ring[i].mdl;

	if (!any)
		return;

	vec3_t org, up, right, fwd;
	IEngineStudio.GetViewInfo(org, up, right, fwd);

	// size of the screen at PORTAL_FX_DIST in front of the camera (the fov is horizontal for 4:3)
	float fov = (gHUD.m_iFOV > 0) ? (float)gHUD.m_iFOV : 90.0f;
	float halfH = PORTAL_FX_DIST * tanf(fov * 0.5f * (float)M_PI / 180.0f) * 0.75f;
	float aspect = (ScreenHeight > 0) ? (float)ScreenWidth / (float)ScreenHeight : (16.0f / 9.0f);
	float now = gEngfuncs.GetClientTime();

	vec3_t center;
	VectorMA(org, PORTAL_FX_DIST, fwd, center);

	gEngfuncs.pTriAPI->CullFace(TRI_NONE);

	for (int i = 0; i < RING_COUNT; i++)
	{
		portal_ring_t &r = s_ring[i];

		if (!r.mdl)
			continue;

		float u = (r.dur > 0.0f) ? (now - r.start) / r.dur : 1.0f;

		if (u < 0.0f) u = 0.0f;
		if (u > 1.0f) u = 1.0f;

		float a1 = r.a1;

		if (r.alphaCvar)
		{
			a1 = r.alphaCvar->value;

			if (a1 < 0.0f) a1 = 0.0f;
			if (a1 > 255.0f) a1 = 255.0f;
		}

		float size = r.s0 + (r.s1 - r.s0) * u;
		float amt = (r.a0 + (a1 - r.a0) * u) / 255.0f;

		if (amt <= 0.0f)
			continue;

		// half width / half height of the quad
		float hw, hh;

		if (r.full)
		{
			hh = halfH * 1.08f * size;        // a little bigger than the screen: no edges
			hw = halfH * aspect * 1.08f * size;
		}
		else
		{
			hh = hw = halfH * size;
		}

		int frame = (int)((now - r.start) * r.fps) % (int)r.frames;

		if (!gEngfuncs.pTriAPI->SpriteTexture(r.mdl, frame))
			continue;

		gEngfuncs.pTriAPI->RenderMode(r.rendermode);
		// additive: brightness = colour; kRenderTransAlpha: real see-through alpha
		if (r.rendermode == kRenderTransAdd)
			gEngfuncs.pTriAPI->Color4f(amt, amt, amt, 1.0f);
		else
			gEngfuncs.pTriAPI->Color4f(1.0f, 1.0f, 1.0f, amt);

		vec3_t p;
		gEngfuncs.pTriAPI->Begin(TRI_QUADS);

		gEngfuncs.pTriAPI->TexCoord2f(0.0f, 0.0f);
		for (int k = 0; k < 3; k++) p[k] = center[k] - right[k] * hw + up[k] * hh;
		gEngfuncs.pTriAPI->Vertex3fv(p);

		gEngfuncs.pTriAPI->TexCoord2f(1.0f, 0.0f);
		for (int k = 0; k < 3; k++) p[k] = center[k] + right[k] * hw + up[k] * hh;
		gEngfuncs.pTriAPI->Vertex3fv(p);

		gEngfuncs.pTriAPI->TexCoord2f(1.0f, 1.0f);
		for (int k = 0; k < 3; k++) p[k] = center[k] + right[k] * hw - up[k] * hh;
		gEngfuncs.pTriAPI->Vertex3fv(p);

		gEngfuncs.pTriAPI->TexCoord2f(0.0f, 1.0f);
		for (int k = 0; k < 3; k++) p[k] = center[k] - right[k] * hw - up[k] * hh;
		gEngfuncs.pTriAPI->Vertex3fv(p);

		gEngfuncs.pTriAPI->End();
	}

	gEngfuncs.pTriAPI->RenderMode(kRenderNormal);
	gEngfuncs.pTriAPI->CullFace(TRI_FRONT);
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
		Ring_Start(RING_BURST, true, 0.5f, 0.15f, 2.2f, 255.0f, 0.0f);
		float amt = cl_portal_make_alpha ? cl_portal_make_alpha->value : 70.0f;

		if (amt < 0.0f) amt = 0.0f;
		if (amt > 255.0f) amt = 255.0f;

		// faint tunnel: the way stays visible
		Tunnel_Start(0.35f, amt, cl_portal_make_alpha);
		Portal_Fade(30, 120, 255, 35, 0.25f, FFADE_OUT | FFADE_STAYOUT);
	}
	else if (travel)
	{
		const bool in = (state == 2);
		float amt = cl_portal_tunnel_alpha ? cl_portal_tunnel_alpha->value : 230.0f;

		if (amt < 0.0f) amt = 0.0f;
		if (amt > 255.0f) amt = 255.0f;

		Ring_Start(RING_BURST, in, 0.45f, 0.15f, 2.4f, 255.0f, 0.0f);

		// the tunnel fades in over 0.25 s and stays until coming out
		Tunnel_Start(0.25f, amt, cl_portal_tunnel_alpha);

		if (old == 1)
			Portal_Fade(0, 0, 0, 0, 0.0f, 0); // clear the blue of making the gates
	}
	else if (old == 1)
	{
		// released: gate 2 is made
		Ring_Kill(RING_LOOP);
		Ring_Start(RING_BURST, false, 0.5f, 0.15f, 2.2f, 255.0f, 0.0f);
		Portal_Fade(30, 120, 255, 35, 0.4f, 0);
	}
	else
	{
		// out of the other gate: flash
		Ring_Kill(RING_LOOP);
		Ring_Start(RING_BURST, old != 2, 0.55f, 2.4f, 0.15f, 255.0f, 0.0f);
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

// every frame: effects end; a dead / spectating player is never in the skill (lost message,
// map change)
void Portal_Frame(void)
{
	float now = gEngfuncs.GetClientTime();

	// map change / reconnect: the clock went back, the sprites may be gone
	if (now + 1.0f < s_portalLastTime)
	{
		for (int i = 0; i < RING_COUNT; i++)
			Ring_Kill(i);
	}

	s_portalLastTime = now;

	if (s_portalState != 0 && (gHUD.m_Health.m_iHealth <= 0 || g_iUser1))
		Portal_SetState(0, false);

	for (int i = 0; i < RING_COUNT; i++)
	{
		portal_ring_t &r = s_ring[i];

		if (r.mdl && r.dur > 0.0f && !r.hold && now >= r.start + r.dur)
			Ring_Kill(i);
	}
}

// player movement prediction (cdll_int.cpp HUD_PlayerMove): while in the skill this player walks
// through other players, the same as on the server (patch_portal.py)
void Portal_FilterPhysents(struct playermove_s *ppmove)
{
	if (!s_portalState || !ppmove)
		return;

	for (int i = ppmove->numphysent - 1; i >= 1; i--) // 0 = the world
	{
		if (!ppmove->physents[i].player)
			continue;

		ppmove->physents[i] = ppmove->physents[ppmove->numphysent - 1];
		ppmove->numphysent--;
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
