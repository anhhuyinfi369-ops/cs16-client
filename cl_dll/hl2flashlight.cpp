// Flashlight like Half-Life 2.
//
// The flashlight of the engine is one small light at the point where the view hits a wall, so
// nothing is lit until the beam reaches a wall. This one lights the whole cone in front of the
// player: several dynamic lights along the beam (they also light models: players, weapons,
// corpses) and a soft round spot drawn on the surface it hits. It follows the view with a
// small delay, like in HL2. It has no real shadows (the engine renderer has none).
//   cl_flashlight_hl2       - 0 engine flashlight, 1 HL2 flashlight (default 1)
//   cl_flashlight_range     - how far it reaches (default 1200)
//   cl_flashlight_angle     - half angle of the cone, degrees (default 22)
//   cl_flashlight_intensity - brightness (default 1)
//   cl_flashlight_color     - "r g b" (default "255 240 220")
//   cl_flashlight_lag       - how fast it follows the view, 0 = no delay (default 12)
//   cl_flashlight_spot      - 0/1 draw the round spot on the surface (default 1)
//   cl_flashlight_hands     - light on the hands / weapon in view and right in front (default 0.6)
#include "hud.h"
#include "cl_util.h"
#include "const.h"
#include "com_model.h"
#include "entity_state.h"
#include "cl_entity.h"
#include "dlight.h"
#include "r_efx.h"
#include "triangleapi.h"
#include "event_api.h"
#include "pm_defs.h"
#include "render_api.h"
#include "hl2flashlight.h"

#include <stdio.h>
#include <string.h>
#include <math.h>

extern render_api_t gRenderAPI;
extern vec3_t v_origin, v_angles;
extern int g_iUser1;

#define FL_LIGHTS	4
#define FL_KEY_HANDS	(FL_KEY + 16)
#define FL_KEY		0x7F00

static cvar_t *g_pOn = NULL, *g_pRange, *g_pAngle, *g_pIntensity, *g_pColor, *g_pLag, *g_pSpot, *g_pHands;

// result of this frame, used to draw the spot
static bool g_bActive = false;
static bool g_bSpot = false;
static Vector g_vecSpotPos, g_vecSpotNormal;
static float g_flSpotSize, g_flSpotBright;
static byte g_Color[3] = { 255, 240, 220 };

static void EnsureCvars(void)
{
	if (g_pOn)
		return;

	g_pOn = CVAR_CREATE("cl_flashlight_hl2", "1", FCVAR_ARCHIVE);
	g_pRange = CVAR_CREATE("cl_flashlight_range", "1200", FCVAR_ARCHIVE);
	g_pAngle = CVAR_CREATE("cl_flashlight_angle", "22", FCVAR_ARCHIVE);
	g_pIntensity = CVAR_CREATE("cl_flashlight_intensity", "1", FCVAR_ARCHIVE);
	g_pColor = CVAR_CREATE("cl_flashlight_color", "255 240 220", FCVAR_ARCHIVE);
	g_pLag = CVAR_CREATE("cl_flashlight_lag", "12", FCVAR_ARCHIVE);
	g_pSpot = CVAR_CREATE("cl_flashlight_spot", "1", FCVAR_ARCHIVE);
	g_pHands = CVAR_CREATE("cl_flashlight_hands", "0.6", FCVAR_ARCHIVE);
}

static bool FlashlightWanted(void)
{
	EnsureCvars();

	if (g_pOn->value <= 0.0f || !gHUD.m_Flash.IsOn() || g_iUser1 || gHUD.m_Health.m_iHealth <= 0)
		return false;

	cl_entity_t *lp = gEngfuncs.GetLocalPlayer();
	return lp && lp->model;
}

// the engine must not add its own flashlight light as well
void HL2Flashlight_StripEngineLight(cl_entity_t *ent)
{
	if (!ent || !FlashlightWanted())
		return;

	cl_entity_t *lp = gEngfuncs.GetLocalPlayer();

	if (ent == lp)
		ent->curstate.effects &= ~EF_DIMLIGHT;
}

static void SetLight(int i, const Vector &pos, float radius, float bright, float time)
{
	dlight_t *dl = gEngfuncs.pEfxAPI->CL_AllocDlight(FL_KEY + i);

	if (!dl)
		return;

	bright = max(0.0f, min(1.0f, bright));

	dl->origin[0] = pos.x;
	dl->origin[1] = pos.y;
	dl->origin[2] = pos.z;
	dl->radius = radius;
	dl->color.r = (byte)(g_Color[0] * bright);
	dl->color.g = (byte)(g_Color[1] * bright);
	dl->color.b = (byte)(g_Color[2] * bright);
	dl->die = time + 0.05f;	// made again every frame
	dl->decay = 0.0f;
	dl->minlight = 0.0f;
	dl->dark = false;
}

void HL2Flashlight_CreateEntities(void)
{
	static Vector smoothDir(0.0f, 0.0f, 0.0f);
	static float lastTime = 0.0f;

	g_bActive = false;
	g_bSpot = false;

	if (!FlashlightWanted())
	{
		smoothDir = Vector(0.0f, 0.0f, 0.0f);
		return;
	}

	cl_entity_t *lp = gEngfuncs.GetLocalPlayer();
	lp->curstate.effects &= ~EF_DIMLIGHT;

	// color
	int r = 255, g = 240, b = 220;

	if (sscanf(g_pColor->string, "%d %d %d", &r, &g, &b) == 3)
	{
		g_Color[0] = (byte)max(0, min(255, r));
		g_Color[1] = (byte)max(0, min(255, g));
		g_Color[2] = (byte)max(0, min(255, b));
	}

	const float time = gEngfuncs.GetClientTime();
	float dt = time - lastTime;
	lastTime = time;

	if (dt < 0.0f || dt > 0.2f)
		dt = 0.0f;

	// direction of the view, followed with a small delay
	Vector forward, right, up;
	AngleVectors(v_angles, forward, right, up);

	if (smoothDir.Length() < 0.5f || g_pLag->value <= 0.0f)
	{
		smoothDir = forward;
	}
	else
	{
		const float f = min(1.0f, dt * g_pLag->value);
		smoothDir = (smoothDir + (forward - smoothDir) * f).Normalize();
	}

	const Vector dir = smoothDir;
	const float range = max(64.0f, g_pRange->value);
	const float tanA = tanf(max(5.0f, min(60.0f, g_pAngle->value)) * (M_PI / 180.0f));
	const float intensity = max(0.0f, g_pIntensity->value);

	// where the beam ends
	Vector start = v_origin;
	Vector end = start + dir * range;
	pmtrace_t tr;

	gEngfuncs.pEventAPI->EV_SetUpPlayerPrediction(false, true);
	gEngfuncs.pEventAPI->EV_PushPMStates();
	gEngfuncs.pEventAPI->EV_SetSolidPlayers(-1);
	gEngfuncs.pEventAPI->EV_SetTraceHull(2);
	gEngfuncs.pEventAPI->EV_PlayerTrace(start, end, PM_STUDIO_IGNORE | PM_GLASS_IGNORE, -1, &tr);
	gEngfuncs.pEventAPI->EV_PopPMStates();

	const float hitDist = range * (tr.startsolid ? 0.0f : tr.fraction);

	// a light right in front of the player: the hands and the weapon in view are lit too
	// (in a big room the other lights are all far away)
	if (g_pHands->value > 0.0f)
	{
		const float d = min(28.0f, hitDist * 0.5f);
		SetLight(FL_KEY_HANDS - FL_KEY, start + dir * d - up * 6.0f, 120.0f, intensity * g_pHands->value, time);
	}

	// lights along the beam, wider and brighter towards the end (a cone); the first ones stay
	// close to the player even when the beam is long
	static const float steps[FL_LIGHTS] = { 0.12f, 0.3f, 0.55f, 1.0f };
	static const float maxDist[FL_LIGHTS] = { 120.0f, 320.0f, 99999.0f, 99999.0f };
	static const float weights[FL_LIGHTS] = { 0.45f, 0.6f, 0.75f, 1.0f };

	for (int i = 0; i < FL_LIGHTS; i++)
	{
		float d = min(hitDist * steps[i], maxDist[i]);

		if (i == FL_LIGHTS - 1)
			d = max(0.0f, hitDist - 12.0f); // a bit in front of the surface

		const Vector pos = start + dir * d;
		const float radius = 48.0f + d * tanA * 1.6f;
		const float fade = 1.0f - 0.55f * (d / range);	// weaker far away

		SetLight(i, pos, radius, intensity * weights[i] * fade, time);
	}

	g_bActive = true;

	// the round spot on the surface
	if (g_pSpot->value > 0.0f && tr.fraction < 1.0f && !tr.startsolid && !tr.allsolid)
	{
		g_bSpot = true;
		g_vecSpotNormal = tr.plane.normal;
		g_vecSpotPos = Vector(tr.endpos) + g_vecSpotNormal * 1.0f;
		g_flSpotSize = 10.0f + hitDist * tanA * 1.15f;
		g_flSpotBright = max(0.0f, min(1.0f, intensity * 0.45f * (1.0f - 0.7f * hitDist / range)));
	}
}

typedef void (*PFN_GLENABLE)(unsigned int);
typedef void (*PFN_GLBLEND)(unsigned int, unsigned int);
typedef void (*PFN_GLDEPTHMASK)(unsigned char);
typedef void (*PFN_GLCOLOR4F)(float, float, float, float);

// a 64x64 round soft spot: bright center, soft edge (made once, again after a map change)
static int SpotTexture(void)
{
	static int tex = 0;
	const char *name = "*hl2flashlight";

	if (tex > 0 && gRenderAPI.GL_FindTexture && gRenderAPI.GL_FindTexture(name) <= 0)
		tex = 0;

	if (tex > 0)
		return tex;

	const int existing = gRenderAPI.GL_FindTexture ? gRenderAPI.GL_FindTexture(name) : 0;

	if (existing > 0)
		return (tex = existing);

	static byte pixels[64 * 64 * 4];

	for (int y = 0; y < 64; y++)
	{
		for (int x = 0; x < 64; x++)
		{
			const float dx = (x + 0.5f) / 32.0f - 1.0f, dy = (y + 0.5f) / 32.0f - 1.0f;
			const float dist = sqrtf(dx * dx + dy * dy);
			float f = 1.0f - dist;

			if (f < 0.0f)
				f = 0.0f;

			// soft edge and a brighter middle
			f = f * f * (3.0f - 2.0f * f);
			f = 0.75f * f + 0.25f * powf(f, 4.0f) * 2.0f;
			f = min(1.0f, f);

			byte *p = &pixels[(y * 64 + x) * 4];
			p[0] = p[1] = p[2] = 255;
			p[3] = (byte)(f * 255.0f);
		}
	}

	tex = gRenderAPI.GL_CreateTexture(name, 64, 64, pixels, (texFlags_t)(TF_NOMIPMAP | TF_CLAMP | TF_HAS_ALPHA));
	return tex;
}

void HL2Flashlight_DrawTransparent(void)
{
	if (!g_bActive || !g_bSpot || g_flSpotBright <= 0.01f)
		return;

	const int tex = SpotTexture();

	if (tex <= 0)
		return;

	static bool tried = false;
	static PFN_GLENABLE glEnable_ = NULL;
	static PFN_GLBLEND glBlendFunc_ = NULL;
	static PFN_GLDEPTHMASK glDepthMask_ = NULL;
	static PFN_GLCOLOR4F glColor4f_ = NULL;

	if (!tried && gRenderAPI.GL_GetProcAddress)
	{
		tried = true;
		glEnable_ = (PFN_GLENABLE)gRenderAPI.GL_GetProcAddress("glEnable");
		glBlendFunc_ = (PFN_GLBLEND)gRenderAPI.GL_GetProcAddress("glBlendFunc");
		glDepthMask_ = (PFN_GLDEPTHMASK)gRenderAPI.GL_GetProcAddress("glDepthMask");
		glColor4f_ = (PFN_GLCOLOR4F)gRenderAPI.GL_GetProcAddress("glColor4f");
	}

	// two axes on the surface
	const Vector n = g_vecSpotNormal;
	Vector u = CrossProduct(fabs(n.z) < 0.9f ? Vector(0.0f, 0.0f, 1.0f) : Vector(1.0f, 0.0f, 0.0f), n).Normalize();
	Vector v = CrossProduct(n, u);
	const float s = g_flSpotSize;

	Vector q0 = g_vecSpotPos - u * s - v * s;
	Vector q1 = g_vecSpotPos + u * s - v * s;
	Vector q2 = g_vecSpotPos + u * s + v * s;
	Vector q3 = g_vecSpotPos - u * s + v * s;

	const float br = g_flSpotBright;
	const float cr = g_Color[0] / 255.0f * br, cg = g_Color[1] / 255.0f * br, cb = g_Color[2] / 255.0f * br;

	gEngfuncs.pTriAPI->RenderMode(kRenderTransAdd);
	gEngfuncs.pTriAPI->CullFace(TRI_NONE);
	gRenderAPI.GL_Bind(0, tex);
	gEngfuncs.pTriAPI->Color4f(cr, cg, cb, 1.0f);

	if (glEnable_ && glBlendFunc_)
	{
		glEnable_(0x0BE2);				// GL_BLEND
		glBlendFunc_(0x0302, 0x0001);	// SRC_ALPHA, ONE: adds light
	}

	if (glColor4f_)
		glColor4f_(cr, cg, cb, 1.0f);

	if (glDepthMask_)
		glDepthMask_(0);

	gEngfuncs.pTriAPI->Begin(TRI_TRIANGLES);
		gEngfuncs.pTriAPI->TexCoord2f(0.0f, 0.0f); gEngfuncs.pTriAPI->Vertex3fv(q0);
		gEngfuncs.pTriAPI->TexCoord2f(1.0f, 0.0f); gEngfuncs.pTriAPI->Vertex3fv(q1);
		gEngfuncs.pTriAPI->TexCoord2f(1.0f, 1.0f); gEngfuncs.pTriAPI->Vertex3fv(q2);

		gEngfuncs.pTriAPI->TexCoord2f(0.0f, 0.0f); gEngfuncs.pTriAPI->Vertex3fv(q0);
		gEngfuncs.pTriAPI->TexCoord2f(1.0f, 1.0f); gEngfuncs.pTriAPI->Vertex3fv(q2);
		gEngfuncs.pTriAPI->TexCoord2f(0.0f, 1.0f); gEngfuncs.pTriAPI->Vertex3fv(q3);
	gEngfuncs.pTriAPI->End();

	if (glDepthMask_)
		glDepthMask_(1);

	gEngfuncs.pTriAPI->RenderMode(kRenderNormal);
}
