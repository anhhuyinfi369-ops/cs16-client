// [grab] Half-Life 2 style +use pick up (client part).
// The server (regamedll_patch/patch_physics.py) carries the object; it tells us with the user
// message "GrabState" (0 = nothing, 1 = holding, 2 = just thrown) so the client weapon
// prediction does not show shots while the hands are busy (the server does not shoot either).
#include "hud.h"
#include "cl_util.h"
#include "parsemsg.h"
#include "usercmd.h"
#include "in_buttons.h"

static int s_grabState = 0;		// 1 = holding an object
static bool s_grabBlockAttack = false;	// after a throw: no shots until +attack is released

static int MsgFunc_GrabState(const char *pszName, int iSize, void *pbuf)
{
	BufferReader reader(pszName, pbuf, iSize);
	int state = reader.ReadByte();

	s_grabState = (state == 1) ? 1 : 0;
	if (state == 2)
		s_grabBlockAttack = true;

	return 1;
}

void Grab_Init(void)
{
	s_grabState = 0;
	s_grabBlockAttack = false;
	gEngfuncs.pfnHookUserMsg("GrabState", MsgFunc_GrabState);
}

// HUD_WeaponsPostThink: returns true and fills *out with the buttons the weapons may see
bool Grab_ClientFilter(const usercmd_t *cmd, usercmd_t *out)
{
	if (s_grabBlockAttack && !(cmd->buttons & IN_ATTACK))
		s_grabBlockAttack = false;

	if (!s_grabState && !s_grabBlockAttack)
		return false;

	*out = *cmd;

	if (s_grabState)
		out->buttons &= ~(IN_ATTACK | IN_ATTACK2);
	else
		out->buttons &= ~IN_ATTACK;

	return true;
}
