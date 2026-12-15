// PORTAL: teleport gate skill (client side). The server part is regamedll_patch/patch_portal.py.
//
//   +portal / -portal (also +congdc / -congdc)   hold = make the gates, release = gate 2
//   touch button: exec touch/portal/portal.cfg   (the button is "+portal": hold it)
//
// The server sends the user message "PortalState" (byte) to this player only:
//   0 = normal, 1 = making the gates (invisible, fast, no attacks), 2 = pulled through a gate
// While it is not 0 the weapon in the hands is drawn see-through (cl_portal_vm_alpha, 0..255,
// default 128 = 50%). While being pulled (2) movement prediction is turned off (cl_nopred 1),
// so the camera follows the path smoothly; the old value is put back afterwards.

#include "hud.h"
#include "cl_util.h"
#include "const.h"
#include "com_model.h"
#include "studio.h"
#include "entity_state.h"
#include "cl_entity.h"
#include "r_studioint.h"
#include "parsemsg.h"

extern engine_studio_api_t IEngineStudio;

static int s_portalState = 0;
static float s_portalSavedNopred = -1.0f; // < 0 = we did not touch cl_nopred
static cvar_t *cl_portal_vm_alpha = nullptr;

static void Portal_SetState(int state)
{
	if (state == 2 && s_portalSavedNopred < 0.0f)
	{
		s_portalSavedNopred = gEngfuncs.pfnGetCvarFloat("cl_nopred");
		gEngfuncs.Cvar_SetValue("cl_nopred", 1.0f);
	}
	else if (state != 2 && s_portalSavedNopred >= 0.0f)
	{
		gEngfuncs.Cvar_SetValue("cl_nopred", s_portalSavedNopred);
		s_portalSavedNopred = -1.0f;
	}

	s_portalState = state;
}

static int MsgFunc_PortalState(const char *pszName, int iSize, void *pbuf)
{
	BufferReader reader(pszName, pbuf, iSize);
	Portal_SetState(reader.ReadByte());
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

	gEngfuncs.pfnAddCommand("+portal", Cmd_PortalDown);
	gEngfuncs.pfnAddCommand("-portal", Cmd_PortalUp);
	gEngfuncs.pfnAddCommand("+congdc", Cmd_PortalDown);
	gEngfuncs.pfnAddCommand("-congdc", Cmd_PortalUp);
	gEngfuncs.pfnHookUserMsg("PortalState", MsgFunc_PortalState);
}

// every frame: a dead / spectating player is never in the skill (lost message, map change)
void Portal_Frame(void)
{
	if (s_portalState != 0 && (gHUD.m_Health.m_iHealth <= 0 || g_iUser1))
		Portal_SetState(0);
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
