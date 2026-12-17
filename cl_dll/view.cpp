//========= Copyright ? 1996-2002, Valve LLC, All rights reserved. ============
//
// Purpose:
//
// $NoKeywords: $
//=============================================================================

// view/refresh setup functions

#include <string.h>

#include "hud.h"
#include "pm_math.h"
#include "cl_util.h"
#include "cvardef.h"
#include "usercmd.h"
#include "const.h"

#include "entity_state.h"
#include "cl_entity.h"
#include "ref_params.h"
#include "in_defs.h" // PITCH YAW ROLL
#include "pm_movevars.h"
#include "pm_shared.h"
#include "pm_defs.h"
#include "pm_debug.h"
#include "event_api.h"
#include "pmtrace.h"
#include "screenfade.h"
#include "shake.h"
#include "hltv.h"
#include "r_studioint.h"
#include "com_model.h"
#include "kbutton.h"
#include "input.h"
#include "com_weapons.h"
#include "iron_sight.h" // [ironsight]
#include "parsemsg.h"

#ifndef M_PI
#define M_PI		3.14159265358979323846	// matches value in gcc v2 math.h
#endif

extern float	vJumpOrigin[3];
extern float	vJumpAngles[3];


extern engine_studio_api_t IEngineStudio;

/*
The view is allowed to move slightly from it's true position for bobbing,
but if it exceeds 8 pixels linear distance (spherical, not box), the list of
entities sent from the server may not include everything in the pvs, especially
when crossing a water boudnary.
*/

extern cvar_t	*cl_forwardspeed;
extern cvar_t	*chase_active;
extern cvar_t	*scr_ofsx, *scr_ofsy, *scr_ofsz;
extern cvar_t	*cl_vsmoothing;

#define	CAM_MODE_RELAX		1
#define CAM_MODE_FOCUS		2

vec3_t v_origin, v_angles, v_cl_angles, v_sim_org, v_lastAngles, ev_punchangle;
Vector dead_viewangles( 0, 0, 0 ); // fake viewangles, for fixing
float  v_frametime, v_lastDistance;
float  v_cameraRelaxAngle	= 5.0f;
float  v_cameraFocusAngle	= 35.0f;
int	   v_cameraMode = CAM_MODE_FOCUS;
bool   v_resetCamera = 1;

cvar_t	*scr_ofsx;
cvar_t	*scr_ofsy;
cvar_t	*scr_ofsz;

cvar_t	*v_centermove;
cvar_t	*v_centerspeed;

cvar_t	*cl_bobcycle;
cvar_t	*cl_bob;
cvar_t	*cl_bobup;
cvar_t	*cl_waterdist;
cvar_t	*cl_chasedist;
cvar_t	*cl_weaponlag;
cvar_t	*cl_quakeguns;
cvar_t	*cl_vm_x;
cvar_t	*cl_vm_y;
cvar_t	*cl_vm_z;
// CS:GO style view model motion, filled by V_CalcViewModelMotion and applied in
// CStudioModelRenderer::StudioSetUpTransform (in the model's own axes)
float g_vmMotionOfs[3];   // forward, right, up (world units)
float g_vmMotionAng[3];   // pitch, yaw, roll (degrees)
cvar_t	*cl_vm_bob;        // 1 = figure-8 walking bob
cvar_t	*cl_vm_bob_scale;
cvar_t	*cl_vm_sway;       // 1 = sway when turning the view (swipe)
cvar_t	*cl_vm_sway_scale;
cvar_t	*cl_vm_alpha;   // view model opacity 0..255 (used by StudioModelRenderer.cpp)

// These cvars are not registered (so users can't cheat), so set the ->value field directly
// Register these cvars in V_Init() if needed for easy tweaking
cvar_t	v_iyaw_cycle		= {"v_iyaw_cycle", "2", 0, 2, NULL};
cvar_t	v_iroll_cycle		= {"v_iroll_cycle", "0.5", 0, 0.5, NULL};
cvar_t	v_ipitch_cycle		= {"v_ipitch_cycle", "1", 0, 1, NULL};
cvar_t	v_iyaw_level		= {"v_iyaw_level", "0.3", 0, 0.3, NULL};
cvar_t	v_iroll_level		= {"v_iroll_level", "0.1", 0, 0.1, NULL};
cvar_t	v_ipitch_level		= {"v_ipitch_level", "0.3", 0, 0.3, NULL};

float	v_idlescale;  // used by TFC for concussion grenade effect

//=============================================================================
/*
void V_NormalizeAngles( float *angles )
{
	int i;
	// Normalize angles
	for ( i = 0; i < 3; i++ )
	{
		if ( angles[i] > 180.0 )
		{
			angles[i] -= 360.0;
		}
		else if ( angles[i] < -180.0 )
		{
			angles[i] += 360.0;
		}
	}
}
*/
/*
===================
V_InterpolateAngles

Interpolate Euler angles.
FIXME:  Use Quaternions to avoid discontinuities
Frac is 0.0 to 1.0 ( i.e., should probably be clamped, but doesn't have to be )
===================
*/
/*
void V_InterpolateAngles( float *start, float *end, float *output, float frac )
{
	int i;
	float ang1, ang2;
	float d;

	V_NormalizeAngles( start );
	V_NormalizeAngles( end );

	for ( i = 0 ; i < 3 ; i++ )
	{
		ang1 = start[i];
		ang2 = end[i];

		d = ang2 - ang1;
		if ( d > 180 )
		{
			d -= 360;
		}
		else if ( d < -180 )
		{
			d += 360;
		}

		output[i] = ang1 + d * frac;
	}

	V_NormalizeAngles( output );
} */

// Quakeworld bob code, this fixes jitters in the mutliplayer since the clock (pparams->time) isn't quite linear
float V_CalcBob ( struct ref_params_s *pparams )
{
	static	double	bobtime;
	static float	bob;
	float	cycle;
	static float	lasttime;
	vec3_t	vel;


	if ( pparams->onground == -1 ||
		 pparams->time == lasttime )
	{
		// just use old value
		return bob;
	}

	lasttime = pparams->time;

	bobtime += pparams->frametime;
	cycle = bobtime - (int)( bobtime / cl_bobcycle->value ) * cl_bobcycle->value;
	cycle /= cl_bobcycle->value;

	if ( cycle < cl_bobup->value )
	{
		cycle = M_PI * cycle / cl_bobup->value;
	}
	else
	{
		cycle = M_PI + M_PI * ( cycle - cl_bobup->value )/( 1.0 - cl_bobup->value );
	}

	// bob is proportional to simulated velocity in the xy plane
	// (don't count Z, or jumping messes it up)
	VectorCopy( pparams->simvel, vel );
	vel[2] = 0;

	bob = sqrt( vel[0] * vel[0] + vel[1] * vel[1] ) * cl_bob->value;
	bob = bob * 0.3 + bob * 0.7 * sin(cycle);
	bob = min( bob, 4.0f );
	bob = max( bob, -7.0f );
	return bob;

}

/*
===============
V_CalcRoll
Used by view and sv_user
===============
*/
float V_CalcRoll (vec3_t angles, vec3_t velocity, float rollangle, float rollspeed )
{
	float   sign;
	float   side;
	float   value;
	vec3_t  forward, right, up;

	AngleVectors ( angles, forward, right, up );

	side = DotProduct (velocity, right);
	sign = side < 0 ? -1 : 1;
	side = fabs( side );

	value = rollangle;
	if (side < rollspeed)
	{
		side = side * value / rollspeed;
	}
	else
	{
		side = value;
	}
	return side * sign;
}
#if 0
typedef struct pitchdrift_s
{
	float		pitchvel;
	int			nodrift;
	float		driftmove;
	double		laststop;
} pitchdrift_t;

static pitchdrift_t pd;

void V_StartPitchDrift( void )
{
	if ( pd.laststop == gEngfuncs.GetClientTime() )
	{
		return;		// something else is keeping it from drifting
	}

	if ( pd.nodrift || !pd.pitchvel )
	{
		pd.pitchvel = v_centerspeed->value;
		pd.nodrift = 0;
		pd.driftmove = 0;
	}
}

void V_StopPitchDrift ( void )
{
	pd.laststop = gEngfuncs.GetClientTime();
	pd.nodrift = 1;
	pd.pitchvel = 0;
}

/*
===============
V_DriftPitch

Moves the client pitch angle towards idealpitch sent by the server.

If the user is adjusting pitch manually, either with lookup/lookdown,
mlook and mouse, or klook and keyboard, pitch drifting is constantly stopped.
===============
*/
void V_DriftPitch ( struct ref_params_s *pparams )
{
	float		delta, move;

	if ( gEngfuncs.IsNoClipping() || !pparams->onground || pparams->demoplayback || pparams->spectator )
	{
		pd.driftmove = 0;
		pd.pitchvel = 0;
		return;
	}

	// don't count small mouse motion
	if (pd.nodrift)
	{
		if ( fabs( pparams->cmd->forwardmove ) < cl_forwardspeed->value )
			pd.driftmove = 0;
		else
			pd.driftmove += pparams->frametime;

		if ( pd.driftmove > v_centermove->value)
		{
			V_StartPitchDrift ();
		}
		return;
	}

	delta = pparams->idealpitch - pparams->cl_viewangles[PITCH];

	if (!delta)
	{
		pd.pitchvel = 0;
		return;
	}

	move = pparams->frametime * pd.pitchvel;
	pd.pitchvel += pparams->frametime * v_centerspeed->value;

	if (delta > 0)
	{
		if (move > delta)
		{
			pd.pitchvel = 0;
			move = delta;
		}
		pparams->cl_viewangles[PITCH] += move;
	}
	else if (delta < 0)
	{
		if (move > -delta)
		{
			pd.pitchvel = 0;
			move = -delta;
		}
		pparams->cl_viewangles[PITCH] -= move;
	}
}
#endif
/*
==============================================================================
						VIEW RENDERING
==============================================================================
*/

/*
=============
V_DropPunchAngle

=============
*/
void V_DropPunchAngle ( float frametime, float *ev_punchangle )
{
	float	len;

	len = VectorNormalize ( ev_punchangle );
	len -= (10.0 + len * 0.5) * frametime;
	len = max( len, 0.0 );
	VectorScale ( ev_punchangle, len, ev_punchangle );
}


/*
==================
V_CalcGunAngle
==================
*/
void V_CalcGunAngle ( struct ref_params_s *pparams )
{
	cl_entity_t *viewent;

	viewent = gEngfuncs.GetViewModel();
	if ( !viewent )
		return;

	viewent->angles[YAW]   =  pparams->viewangles[YAW]   + pparams->crosshairangle[YAW];
	viewent->angles[PITCH] = -pparams->viewangles[PITCH] + pparams->crosshairangle[PITCH] * 0.25;
	viewent->angles[ROLL]  -= v_idlescale * sin(pparams->time*v_iroll_cycle.value) * v_iroll_level.value;

	// don't apply all of the v_ipitch to prevent normally unseen parts of viewmodel from coming into view.
	viewent->angles[PITCH] -= v_idlescale * sin(pparams->time*v_ipitch_cycle.value) * (v_ipitch_level.value * 0.5);
	viewent->angles[YAW]   -= v_idlescale * sin(pparams->time*v_iyaw_cycle.value) * v_iyaw_level.value;

	if ( !( gHUD.cl_viewbob && gHUD.cl_viewbob->value ) )
	{
		VectorCopy( viewent->angles, viewent->curstate.angles );
		VectorCopy( viewent->angles, viewent->latched.prevangles );
	}
}

/*
==============
V_AddIdle

Idle swaying
==============
*/
void V_AddIdle ( struct ref_params_s *pparams )
{
	pparams->viewangles[ROLL]  += v_idlescale * sin(pparams->time * v_iroll_cycle.value) * v_iroll_level.value;
	pparams->viewangles[PITCH] += v_idlescale * sin(pparams->time * v_ipitch_cycle.value) * v_ipitch_level.value;
	pparams->viewangles[YAW]   += v_idlescale * sin(pparams->time * v_iyaw_cycle.value) * v_iyaw_level.value;
}


/*
==============
V_CalcViewRoll

Roll is induced by movement and damage
==============
*/
void V_CalcViewRoll ( struct ref_params_s *pparams )
{
	float		side;
	cl_entity_t *viewentity;

	viewentity = gEngfuncs.GetEntityByIndex( pparams->viewentity );
	if ( !viewentity )
		return;

	side = V_CalcRoll ( viewentity->angles, pparams->simvel, pparams->movevars->rollangle, pparams->movevars->rollspeed );

	pparams->viewangles[ROLL] += side;

	if ( pparams->health <= 0 && ( pparams->viewheight[2] != 0 ) )
	{
		// only roll the view if the player is dead and the viewheight[2] is nonzero
		// this is so deadcam in multiplayer will work.
		pparams->viewangles[ROLL] = 80;	// dead view angle
		return;
	}
}

void V_SmoothInterpolateAngles( float * startAngle, float * endAngle, float * finalAngle, float degreesPerSec )
{
	float absd,frac,d,threshold;

	NormalizeAngles( startAngle );
	NormalizeAngles( endAngle );

	for ( int i = 0 ; i < 3 ; i++ )
	{
		d = endAngle[i] - startAngle[i];

		if ( d > 180.0f )
		{
			d -= 360.0f;
		}
		else if ( d < -180.0f )
		{
			d += 360.0f;
		}

		absd = fabs(d);

		if ( absd > 0.01f )
		{
			frac = degreesPerSec * v_frametime;

			threshold= degreesPerSec / 4;

			if ( absd < threshold )
			{
				float h = absd / threshold;
				h *= h;
				frac*= h;  // slow down last degrees
			}

			if ( frac >  absd )
			{
				finalAngle[i] = endAngle[i];
			}
			else
			{
				if ( d>0)
					finalAngle[i] = startAngle[i] + frac;
				else
					finalAngle[i] = startAngle[i] - frac;
			}
		}
		else
		{
			finalAngle[i] = endAngle[i];
		}

	}

	NormalizeAngles( finalAngle );
}


/*
==================
V_CalcIntermissionRefdef

==================
*/
void V_CalcIntermissionRefdef ( struct ref_params_s *pparams )
{
	cl_entity_t	*view;
	float		old;

	// view is the weapon model (only visible from inside body)
	view = gEngfuncs.GetViewModel();

	VectorCopy ( pparams->simorg, pparams->vieworg );
	VectorCopy ( pparams->cl_viewangles, pparams->viewangles );

	view->model = NULL;

	// allways idle in intermission
	old = v_idlescale;
	v_idlescale = 1;

	V_AddIdle ( pparams );

	if ( gEngfuncs.IsSpectateOnly() )
	{
		// in HLTV we must go to 'intermission' position by ourself
		VectorCopy( gHUD.m_Spectator.m_cameraOrigin, pparams->vieworg );
		VectorCopy( gHUD.m_Spectator.m_cameraAngles, pparams->viewangles );
	}

	v_idlescale = old;

	v_cl_angles = pparams->cl_viewangles;
	v_origin = pparams->vieworg;
	v_angles = pparams->viewangles;
}

#define ORIGIN_BACKUP 64
#define ORIGIN_MASK ( ORIGIN_BACKUP - 1 )

struct viewinterp_t
{
	Vector Origins[ ORIGIN_BACKUP ];
	float OriginTime[ ORIGIN_BACKUP ];

	Vector Angles[ ORIGIN_BACKUP ];
	float AngleTime[ ORIGIN_BACKUP ];

	int CurrentOrigin;
	int CurrentAngle;
};

float GetGunOffset( cl_entity_t *e )
{
	int id = HUD_GetWeapon();

	switch( id )
	{
	case WEAPON_GLOCK18:
		return -4.55f;
	case WEAPON_USP:
		return -4.64f;
	case WEAPON_P228:
		return -4.65f;
	case WEAPON_DEAGLE:
		return -4.71f;
	case WEAPON_FIVESEVEN:
		return -4.84f;
	case WEAPON_M3:
		return -5.03f;
	case WEAPON_XM1014:
		return -5.82f;
	case WEAPON_MAC10:
		return -5.05f;
	case WEAPON_TMP:
		return -6.47f;
	case WEAPON_MP5N:
		return -5.53f;
	case WEAPON_UMP45:
		return -5.53f;
	case WEAPON_P90:
		return -4.32f;
	case WEAPON_SCOUT:
		return -5.14f;
	case WEAPON_AWP:
		return -6.02f;
	case WEAPON_FAMAS:
		return -4.84f;
	case WEAPON_AUG:
		return -6.02f;
	case WEAPON_M4A1:
		return -7.0f; //-6.47f;
	case WEAPON_SG550:
		return -7.11f;
	case WEAPON_AK47:
		return -6.79f;
	case WEAPON_G3SG1:
		return -6.19f;
	case WEAPON_SG552:
		return -5.27f;
	case WEAPON_GALIL:
		return -4.78f;
	case WEAPON_M249:
		return -5.13f;
	}
	return 0;
}

void V_CalcQuakeGuns()
{
#if 1
	cl_entity_s * vm = gEngfuncs.GetViewModel();

	if(!cl_quakeguns->value)
		return;
	
	if(!vm)
		return;

	float gunoffsetr = GetGunOffset(vm);
	if(gunoffsetr == 0)
		return;

	float* org = vm->origin;

	vec3_t forward, right, up;

	gEngfuncs.pfnAngleVectors(v_angles, forward, right, up);

	org[0] += forward[0] + up[0] + right[0]*gunoffsetr;
	org[1] += forward[1] + up[1] + right[1]*gunoffsetr;
	org[2] += forward[2] + up[2] + right[2]*gunoffsetr;
#endif
}


//==========================
// V_CalcViewModelMotion
// Figure-8 bob while moving (side-to-side at half the frequency of the
// up-down motion) and a smooth sway that lags behind view rotation.
//==========================
static inline float V_AngleDelta( float a, float b )
{
	float d = a - b;

	while( d > 180.0f ) d -= 360.0f;
	while( d < -180.0f ) d += 360.0f;

	return d;
}

static void V_CalcViewModelMotion( ref_params_t *pparams )
{
	static float phase = 0.0f, intensity = 0.0f;
	static float swayRight = 0.0f, swayUp = 0.0f, swayRoll = 0.0f, swayPitch = 0.0f;
	static float lastYaw = 0.0f, lastPitch = 0.0f;
	static bool haveLast = false;

	const float dt = pparams->frametime;

	if( dt <= 0.0f ) // paused: keep what we had
		return;

	const float yaw = pparams->cl_viewangles[YAW];
	const float pitch = pparams->cl_viewangles[PITCH];

	if( !haveLast || dt > 0.25f || pparams->health <= 0 )
	{
		haveLast = true;
		lastYaw = yaw;
		lastPitch = pitch;
		intensity = swayRight = swayUp = swayRoll = swayPitch = 0.0f;

		for( int i = 0; i < 3; i++ )
			g_vmMotionOfs[i] = g_vmMotionAng[i] = 0.0f;

		return;
	}

	float ofsRight = 0.0f, ofsUp = 0.0f, ofsFwd = 0.0f, angRoll = 0.0f, angPitch = 0.0f;
	const float blend = fminf( 1.0f, dt * 10.0f );

	// ---- figure-8 bob ----
	if( cl_vm_bob && cl_vm_bob->value != 0.0f )
	{
		const float speed = sqrtf( pparams->simvel[0] * pparams->simvel[0] + pparams->simvel[1] * pparams->simvel[1] );
		const float ratio = fminf( speed / 250.0f, 1.2f );
		const float target = ( pparams->onground != -1 ) ? ratio : 0.0f;
		const float scale = cl_vm_bob_scale ? cl_vm_bob_scale->value : 1.0f;

		intensity += ( target - intensity ) * fminf( 1.0f, dt * 6.0f );

		if( speed > 5.0f )
			phase += 2.0f * (float)M_PI * ( speed / 160.0f ) * dt; // one full figure-8 per two steps

		if( phase > 2.0f * (float)M_PI * 100.0f )
			phase -= 2.0f * (float)M_PI * 100.0f;

		const float s1 = sinf( phase );
		const float s2 = sinf( 2.0f * phase );

		ofsRight += s1 * 0.60f * intensity * scale;
		ofsUp += s2 * 0.35f * intensity * scale;
		ofsFwd += cosf( 2.0f * phase ) * 0.10f * intensity * scale;
		angRoll += s1 * 0.9f * intensity * scale;
		angPitch += s2 * 0.5f * intensity * scale;
	}
	else
	{
		intensity = 0.0f;
	}

	// ---- sway when the view turns ----
	if( cl_vm_sway && cl_vm_sway->value != 0.0f )
	{
		const float scale = cl_vm_sway_scale ? cl_vm_sway_scale->value : 1.0f;
		float yawRate = V_AngleDelta( yaw, lastYaw ) / dt;
		float pitchRate = V_AngleDelta( pitch, lastPitch ) / dt;

		yawRate = fmaxf( -600.0f, fminf( 600.0f, yawRate ) );
		pitchRate = fmaxf( -600.0f, fminf( 600.0f, pitchRate ) );

		// the gun lags behind: it moves against the turn, then eases back to rest
		swayRight += ( yawRate * 0.0040f - swayRight ) * blend;
		swayUp += ( pitchRate * 0.0030f - swayUp ) * blend;
		swayRoll += ( yawRate * 0.0100f - swayRoll ) * blend;
		swayPitch += ( pitchRate * 0.0080f - swayPitch ) * blend;

		ofsRight += swayRight * scale;
		ofsUp += swayUp * scale;
		angRoll += swayRoll * scale;
		angPitch += swayPitch * scale;
	}
	else
	{
		swayRight = swayUp = swayRoll = swayPitch = 0.0f;
	}

	lastYaw = yaw;
	lastPitch = pitch;

	g_vmMotionOfs[0] = ofsFwd;
	g_vmMotionOfs[1] = ofsRight;
	g_vmMotionOfs[2] = ofsUp;
	g_vmMotionAng[0] = angPitch;
	g_vmMotionAng[1] = 0.0f;
	g_vmMotionAng[2] = angRoll;
}

//==========================
// V_CalcViewModelLag
//==========================
void V_CalcViewModelLag( ref_params_t *pparams, Vector &origin, Vector &angles )
{
	static Vector m_vecLastFacing;

	if( cl_weaponlag->value <= 0.0f )
		return;

	// Calculate our drift
	Vector forward, right, up;

	AngleVectors( angles, forward, right, up );

	if( pparams->frametime != 0.0f )	// not in paused
	{
		Vector vDifference = forward - m_vecLastFacing;

		float flSpeed = 5.0f;

		// If we start to lag too far behind, we'll increase the "catch up" speed.
		// Solves the problem with fast cl_yawspeed, m_yaw or joysticks rotating quickly.
		// The old code would slam lastfacing with origin causing the viewmodel to pop to a new position
		float flDiff = vDifference.Length();
		if( flDiff > cl_weaponlag->value )
			flSpeed *= flDiff / cl_weaponlag->value;

		// FIXME:  Needs to be predictable?
		m_vecLastFacing = m_vecLastFacing + vDifference * ( flSpeed * pparams->frametime );
		// Make sure it doesn't grow out of control!!!
		m_vecLastFacing = m_vecLastFacing.Normalize();
		origin = origin + flSpeed * -vDifference;
	}

	// this just breaks centered weapons on pitch changing
	if( !cl_quakeguns->value )
	{
		AngleVectors( v_angles, forward, right, up );

		float pitch = v_angles[PITCH];

		if( pitch > 180.0f )
			pitch -= 360.0f;
		else if( pitch < -180.0f )
			pitch += 360.0f;

		pitch = -pitch;

		// FIXME: These are the old settings that caused too many exposed polys on some models
		origin = origin + forward * ( pitch * 0.035f )
						+ right   * ( pitch * 0.03f  )
						+ up      * ( pitch * 0.02f  );

	}
}

/*
==================
V_CalcRefdef

==================
*/

// ============================================================================================
// GIANT MODE: client side, makes player models bigger and lifts the first person eye
// cl_giant 1, cl_giant_scale 2.5 ; commands: giant (toggle), giant_up, giant_down, khonglo
// with the patched server (regamedll_patch/patch_giant.py): bigger hitboxes, faster, everybody sees it
// ============================================================================================
cvar_t *cl_giant, *cl_giant_scale, *cl_giant_others, *cl_giant_view, *cl_giant_time;
static float g_flGiantCur = 1.0f;	// smoothed scale of the local player
static float g_flGiantEyeOfs = 0.0f;	// extra eye height this frame

// scale of every player sent by the server ("GiantScale", ReGameDLL patch_giant.py), 0 = unknown
static float g_flGiantSrv[MAX_PLAYERS + 1];
static float g_flGiantCurP[MAX_PLAYERS + 1];	// smoothed scale of the other players
static float g_flGiantSent = 1.0f;		// last scale sent to the server ("giant_sv")
static float g_flGiantLastTime = 0.0f;

static float Giant_TargetScale( void )
{
	if( !cl_giant || !cl_giant_scale || cl_giant->value == 0.0f )
		return 1.0f;

	float s = cl_giant_scale->value;
	if( s < 0.1f ) s = 0.1f;
	if( s > 8.0f ) s = 8.0f;
	return s;
}

static int Giant_LocalIndex( void )
{
	cl_entity_t *pl = gEngfuncs.GetLocalPlayer();
	return pl ? pl->index : 0;
}

static bool g_bGiantServer = false;	// the server has the giant patch (sent a "GiantScale")

// size of another player on screen
static float Giant_OtherTarget( int i )
{
	if( i < 1 || i > MAX_PLAYERS )
		return 1.0f;

	// patched server: show EXACTLY the size the server uses for the hitboxes,
	// cl_giant_others is ignored (else the model would not match the hitboxes)
	if( g_bGiantServer )
		return g_flGiantSrv[i] > 0.0f ? g_flGiantSrv[i] : 1.0f;

	// server without the patch: only a visual effect
	if( cl_giant_others && cl_giant_others->value != 0.0f )
		return Giant_TargetScale();

	return 1.0f;
}

// scale used by the renderer for player 'entindex' (1..maxclients)
float Giant_PlayerScale( int entindex, bool local )
{
	if( local )
		return g_flGiantCur;

	if( entindex < 1 || entindex > MAX_PLAYERS )
		return 1.0f;

	return g_flGiantCurP[entindex] > 0.0f ? g_flGiantCurP[entindex] : 1.0f;
}

// hull half height below the origin: 36 standing, 18 ducked
float Giant_FeetOffset( int ducked )
{
	return ducked ? 18.0f : 36.0f;
}

// movement keys are multiplied by this (only when the server really made us a giant,
// the server then also raises our max speed)
float Giant_InputScale( void )
{
	int i = Giant_LocalIndex();

	if( i >= 1 && i <= MAX_PLAYERS && g_flGiantSrv[i] > 1.0f )
		return g_flGiantSrv[i];

	return 1.0f;
}

// extra height of the gun for the shooting effects (ev_common.cpp EV_GetGunPosition),
// same as the server's GetGunPosition
float Giant_GunOffset( int entindex, float viewheight, int ducking )
{
	if( entindex == Giant_LocalIndex() )
		return g_flGiantEyeOfs;

	float s = Giant_PlayerScale( entindex, false );

	if( fabs( s - 1.0f ) < 0.001f )
		return 0.0f;

	return ( viewheight + Giant_FeetOffset( ducking )) * ( s - 1.0f );
}

static int __MsgFunc_GiantScale( const char *pszName, int iSize, void *pbuf )
{
	BufferReader reader( pszName, pbuf, iSize );
	int idx = reader.ReadByte();
	float s = reader.ReadShort() / 100.0f;

	if( idx >= 1 && idx <= MAX_PLAYERS )
		g_flGiantSrv[idx] = s;

	g_bGiantServer = true;

	return 1;
}

static float Giant_Smooth( float cur, float target, float dt )
{
	float t = cl_giant_time ? cl_giant_time->value : 0.6f;

	if( t <= 0.01f )
		return target;

	// grow / shrink smoothly, ~95% of the way in cl_giant_time seconds
	cur += ( target - cur ) * ( 1.0f - expf( -3.0f * dt / t ));
	if( fabs( target - cur ) < 0.002f )
		cur = target;

	return cur;
}

static void Giant_Update( struct ref_params_s *pparams )
{
	float target = Giant_TargetScale();
	float dt = pparams->frametime;

	if( dt < 0.0f ) dt = 0.0f;
	if( dt > 0.1f ) dt = 0.1f;

	// new map / reconnect: the server forgot our scale, send it again
	if( pparams->time < g_flGiantLastTime )
		g_flGiantSent = 1.0f;
	g_flGiantLastTime = pparams->time;

	if( target != g_flGiantSent && !pparams->intermission )
	{
		char cmd[64];
		snprintf( cmd, sizeof( cmd ), "giant_sv %.2f\n", target );
		gEngfuncs.pfnServerCmd( cmd );
		g_flGiantSent = target;
	}

	g_flGiantCur = Giant_Smooth( g_flGiantCur, target, dt );

	int local = Giant_LocalIndex();

	for( int i = 1; i <= MAX_PLAYERS; i++ )
	{
		if( i == local )
		{
			g_flGiantCurP[i] = g_flGiantCur;
			continue;
		}

		if( g_flGiantCurP[i] <= 0.0f )
			g_flGiantCurP[i] = 1.0f;

		g_flGiantCurP[i] = Giant_Smooth( g_flGiantCurP[i], Giant_OtherTarget( i ), dt );
	}

	g_flGiantEyeOfs = 0.0f;

	if( fabs( g_flGiantCur - 1.0f ) < 0.001f || pparams->intermission || g_iUser1 || pparams->health <= 0 )
		return;

	if( cl_giant_view && cl_giant_view->value == 0.0f )
		return;

	// eye height above the feet, scaled like the model
	float eye = pparams->viewheight[2] + Giant_FeetOffset( g_iPlayerFlags & FL_DUCKING );
	float ofs = eye * ( g_flGiantCur - 1.0f );

	if( ofs > 0.0f )
	{
		// don't put the eye through the ceiling
		vec3_t start, end;

		VectorCopy( pparams->simorg, start );
		VectorAdd( start, pparams->viewheight, start );
		VectorCopy( start, end );
		end[2] += ofs + 4.0f;

		pmtrace_t *tr = gEngfuncs.PM_TraceLine( start, end, PM_TRACELINE_PHYSENTSONLY, 2, -1 );

		if( tr && tr->fraction < 1.0f )
		{
			ofs = ( ofs + 4.0f ) * tr->fraction - 4.0f;
			if( ofs < 0.0f )
				ofs = 0.0f;
		}
	}

	g_flGiantEyeOfs = ofs;
}

static void Cmd_GiantToggle( void )
{
	// from tiny mode straight to giant
	if( cl_giant->value != 0.0f && cl_giant_scale->value < 0.999f )
	{
		gEngfuncs.Cvar_SetValue( "cl_giant_scale", 2.5f );
		gEngfuncs.pfnClientCmd( "touch_show _giant_*\n" );
		gEngfuncs.Con_Printf( "Giant mode: ON (scale 2.50)\n" );
		return;
	}

	if( cl_giant->value == 0.0f && cl_giant_scale->value < 0.999f )
		gEngfuncs.Cvar_SetValue( "cl_giant_scale", 2.5f );

	gEngfuncs.Cvar_SetValue( "cl_giant", cl_giant->value != 0.0f ? 0.0f : 1.0f );
	// touch row +/- (touch/giant/giant.cfg), visible only while giant mode is on
	gEngfuncs.pfnClientCmd( cl_giant->value != 0.0f ? "touch_show _giant_*\n" : "touch_hide _giant_*\n" );
	gEngfuncs.Con_Printf( "Giant mode: %s (scale %.2f)\n", cl_giant->value != 0.0f ? "ON" : "OFF", cl_giant_scale->value );
}

// bigger / smaller: steps of 0.5 above 1, steps of 0.1 below 1 (tiny mode)
static void Giant_Step( int dir )
{
	float s = cl_giant->value != 0.0f ? cl_giant_scale->value : 1.0f;

	if( dir > 0 )
		s += ( s < 0.999f ) ? 0.1f : 0.5f;
	else
		s -= ( s <= 1.001f ) ? 0.1f : 0.5f;

	s = floorf( s * 10.0f + 0.5f ) / 10.0f;
	if( s < 0.1f ) s = 0.1f;
	if( s > 8.0f ) s = 8.0f;

	gEngfuncs.Cvar_SetValue( "cl_giant_scale", s );
	gEngfuncs.Cvar_SetValue( "cl_giant", 1.0f );
	gEngfuncs.pfnClientCmd( "touch_show _giant_*\n" );
	gEngfuncs.Con_Printf( "Giant scale: %.1f\n", s );
}

static void Cmd_GiantUp( void ) { Giant_Step( 1 ); }
static void Cmd_GiantDown( void ) { Giant_Step( -1 ); }

// tiny mode: tiny / thunho [scale], default cl_tiny_scale 0.3; again = back to normal size
static cvar_t *cl_tiny_scale;

static void Cmd_Tiny( void )
{
	float s = cl_tiny_scale ? cl_tiny_scale->value : 0.3f;

	if( gEngfuncs.Cmd_Argc() > 1 )
		s = atof( gEngfuncs.Cmd_Argv( 1 ));
	else if( cl_giant->value != 0.0f && cl_giant_scale->value < 0.999f )
	{
		// already tiny: back to normal
		gEngfuncs.Cvar_SetValue( "cl_giant", 0.0f );
		gEngfuncs.pfnClientCmd( "touch_hide _giant_*\n" );
		gEngfuncs.Con_Printf( "Tiny mode: OFF\n" );
		return;
	}

	if( s < 0.1f ) s = 0.1f;
	if( s > 8.0f ) s = 8.0f;

	gEngfuncs.Cvar_SetValue( "cl_giant_scale", s );
	gEngfuncs.Cvar_SetValue( "cl_giant", 1.0f );
	gEngfuncs.pfnClientCmd( "touch_show _giant_*\n" );
	gEngfuncs.Con_Printf( "Tiny mode: ON (scale %.2f)\n", s );
}

// giant_status: sizes known for every player (to check the server)
static void Cmd_GiantStatus( void )
{
	gEngfuncs.Con_Printf( "Giant: server patch %s, my size %.2f (wanted %.2f)\n",
		g_bGiantServer ? "YES" : "NO (only visual)", g_flGiantCur, Giant_TargetScale());

	for( int i = 1; i <= MAX_PLAYERS; i++ )
	{
		hud_player_info_t info;
		memset( &info, 0, sizeof( info ));
		gEngfuncs.pfnGetPlayerInfo( i, &info );

		if( !info.name || !info.name[0] )
			continue;

		gEngfuncs.Con_Printf( "  %2d %-24s server %.2f  drawn %.2f\n", i, info.name,
			g_flGiantSrv[i] > 0.0f ? g_flGiantSrv[i] : 1.0f, g_flGiantCurP[i] > 0.0f ? g_flGiantCurP[i] : 1.0f );
	}
}

static void Giant_Init( void )
{
	cl_giant		= gEngfuncs.pfnRegisterVariable( "cl_giant", "0", FCVAR_ARCHIVE );
	cl_giant_scale	= gEngfuncs.pfnRegisterVariable( "cl_giant_scale", "2.5", FCVAR_ARCHIVE );
	cl_giant_others	= gEngfuncs.pfnRegisterVariable( "cl_giant_others", "0", FCVAR_ARCHIVE );
	cl_giant_view	= gEngfuncs.pfnRegisterVariable( "cl_giant_view", "1", FCVAR_ARCHIVE );
	cl_giant_time	= gEngfuncs.pfnRegisterVariable( "cl_giant_time", "0.6", FCVAR_ARCHIVE );

	gEngfuncs.pfnAddCommand( "giant", Cmd_GiantToggle );
	gEngfuncs.pfnAddCommand( "khonglo", Cmd_GiantToggle );
	gEngfuncs.pfnAddCommand( "giant_up", Cmd_GiantUp );
	gEngfuncs.pfnAddCommand( "giant_down", Cmd_GiantDown );

	cl_tiny_scale	= gEngfuncs.pfnRegisterVariable( "cl_tiny_scale", "0.3", FCVAR_ARCHIVE );
	gEngfuncs.pfnAddCommand( "tiny", Cmd_Tiny );
	gEngfuncs.pfnAddCommand( "thunho", Cmd_Tiny );

	gEngfuncs.pfnHookUserMsg( "GiantScale", __MsgFunc_GiantScale );
	gEngfuncs.pfnAddCommand( "giant_status", Cmd_GiantStatus );
}

void V_CalcNormalRefdef ( struct ref_params_s *pparams )
{
	cl_entity_t		*ent, *view;
	int				i;
	vec3_t			angles;
	float			bob, waterOffset;
	static viewinterp_t		ViewInterp;

	static float oldz = 0;
	static float lasttime;

	vec3_t camAngles, camForward, camRight, camUp;
	cl_entity_t *pwater;

	if ( gEngfuncs.IsSpectateOnly() )
	{
		ent = gEngfuncs.GetEntityByIndex( g_iUser2 );
	}
	else
	{
		// ent is the player model ( visible when out of body )
		ent = gEngfuncs.GetLocalPlayer();
	}

	// view is the weapon model (only visible from inside body)
	view = gEngfuncs.GetViewModel();

	// transform the view offset by the model's matrix to get the offset from
	// model origin for the view
	bob = V_CalcBob ( pparams );

	// refresh position
	VectorCopy ( pparams->simorg, pparams->vieworg );
	pparams->vieworg[2] += ( bob );
	VectorAdd( pparams->vieworg, pparams->viewheight, pparams->vieworg );
	pparams->vieworg[2] += g_flGiantEyeOfs; // GIANT

	if( pparams->health <= 0 )
	{
		VectorCopy( dead_viewangles, pparams->viewangles );
	}
	else
	{
		VectorCopy ( pparams->cl_viewangles, pparams->viewangles );
	}

	gEngfuncs.V_CalcShake();
	gEngfuncs.V_ApplyShake( pparams->vieworg, pparams->viewangles, 1.0 );

	// never let view origin sit exactly on a node line, because a water plane can
	// disappear when viewed with the eye exactly on it.
	// FIXME, we send origin at 1/128 now, change this?
	// the server protocol only specifies to 1/16 pixel, so add 1/32 in each axis

	pparams->vieworg[0] += 1.0/32;
	pparams->vieworg[1] += 1.0/32;
	pparams->vieworg[2] += 1.0/32;

	// Check for problems around water, move the viewer artificially if necessary
	// -- this prevents drawing errors in GL due to waves

	waterOffset = 0;
	if ( pparams->waterlevel >= 2 )
	{
		int		i, contents, waterDist, waterEntity;
		vec3_t	point;
		waterDist = cl_waterdist->value;

		if ( pparams->hardware )
		{
			waterEntity = gEngfuncs.PM_WaterEntity( pparams->simorg );
			if ( waterEntity >= 0 && waterEntity < pparams->max_entities )
			{
				pwater = gEngfuncs.GetEntityByIndex( waterEntity );
				if ( pwater && ( pwater->model != NULL ) )
				{
					waterDist += ( pwater->curstate.scale * 16 );	// Add in wave height
				}
			}
		}
		else
		{
			waterEntity = 0;	// Don't need this in software
		}

		VectorCopy( pparams->vieworg, point );

		// Eyes are above water, make sure we're above the waves
		if ( pparams->waterlevel == 2 )
		{
			point[2] -= waterDist;
			for ( i = 0; i < waterDist; i++ )
			{
				contents = gEngfuncs.PM_PointContents( point, NULL );
				if ( contents > CONTENTS_WATER )
					break;
				point[2] += 1;
			}
			waterOffset = (point[2] + waterDist) - pparams->vieworg[2];
		}
		else
		{
			// eyes are under water.  Make sure we're far enough under
			point[2] += waterDist;

			for ( i = 0; i < waterDist; i++ )
			{
				contents = gEngfuncs.PM_PointContents( point, NULL );
				if ( contents <= CONTENTS_WATER )
					break;
				point[2] -= 1;
			}
			waterOffset = (point[2] - waterDist) - pparams->vieworg[2];
		}
	}

	pparams->vieworg[2] += waterOffset;

	V_CalcViewRoll ( pparams );

	V_AddIdle ( pparams );

	// offsets
	if( pparams->health <= 0 )
	{
		VectorCopy( dead_viewangles, angles );
	}
	else
	{
		VectorCopy( pparams->cl_viewangles, angles );
	}

	AngleVectors ( angles, pparams->forward, pparams->right, pparams->up );

	// don't allow cheats in multiplayer
	if ( pparams->maxclients <= 1 )
	{
		for ( i=0 ; i<3 ; i++ )
		{
			pparams->vieworg[i] += scr_ofsx->value*pparams->forward[i] + scr_ofsy->value*pparams->right[i] + scr_ofsz->value*pparams->up[i];
		}
	}

	// Treating cam_ofs[2] as the distance
	/*if( CL_IsThirdPerson() )
	{
		vec3_t ofs;

		ofs[0] = ofs[1] = ofs[2] = 0.0;

		CL_CameraOffset( (float *)&ofs );

		VectorCopy( ofs, camAngles );
		camAngles[ ROLL ]	= 0;

		AngleVectors( camAngles, camForward, camRight, camUp );

		for ( i = 0; i < 3; i++ )
		{
			pparams->vieworg[ i ] += -ofs[2] * camForward[ i ];
		}
	}*/

	// Give gun our viewangles
	if( pparams->health <= 0 )
	{
		VectorCopy( dead_viewangles, view->angles );
	}
	else
	{
		VectorCopy ( pparams->cl_viewangles, view->angles );
	}

	// set up gun position
	V_CalcGunAngle ( pparams );

	// Use predicted origin as view origin.
	VectorCopy ( pparams->simorg, view->origin );
	view->origin[2] += ( waterOffset );
	VectorAdd( view->origin, pparams->viewheight, view->origin );
	view->origin[2] += g_flGiantEyeOfs; // GIANT

	// Let the viewmodel shake at about 10% of the amplitude
	gEngfuncs.V_ApplyShake( view->origin, view->angles, 0.9 );

	for ( i = 0; i < 3; i++ )
	{
		view->origin[ i ] += bob * 0.4 * pparams->forward[ i ];
	}
	view->origin[2] += bob;

	// throw in a little tilt.
	view->angles[YAW]   -= bob * 0.5;
	view->angles[ROLL]  -= bob * 1;
	view->angles[PITCH] -= bob * 0.3;

	// pushing the view origin down off of the same X/Z plane as the ent's origin will give the
	// gun a very nice 'shifting' effect when the player looks up/down. If there is a problem
	// with view model distortion, this may be a cause. (SJB).
	view->origin[2] -= 1;

	// fudge position around to keep amount of weapon visible
	// roughly equal with different FOV
	if (pparams->viewsize == 110)
	{
		view->origin[2] += 1;
	}
	else if (pparams->viewsize == 100)
	{
		view->origin[2] += 2;
	}
	else if (pparams->viewsize == 90)
	{
		view->origin[2] += 1;
	}
	else if (pparams->viewsize == 80)
	{
		view->origin[2] += 0.5;
	}

	// Don't allow viewmodel, if we are in sniper scope
	if( gHUD.m_iFOV <= 40 )
		view->model = NULL;

	// Add in the punchangle, if any
	pparams->viewangles = pparams->viewangles + pparams->punchangle;

#if 0
	// Include client side punch, too
	VectorAdd ( pparams->viewangles, (float *)&ev_punchangle, pparams->viewangles);

	V_DropPunchAngle ( pparams->frametime, (float *)&ev_punchangle );
#endif
	// smooth out stair step ups
#if 1
	if ( !pparams->smoothing && pparams->onground && pparams->simorg[2] - oldz > 0)
	{
		float steptime;

		steptime = pparams->time - lasttime;
		if (steptime < 0)
			//FIXME		I_Error ("steptime < 0");
			steptime = 0;

		oldz += steptime * 150;
		if (oldz > pparams->simorg[2])
			oldz = pparams->simorg[2];
		if (pparams->simorg[2] - oldz > 18)
			oldz = pparams->simorg[2]- 18;
		pparams->vieworg[2] += oldz - pparams->simorg[2];
		view->origin[2] += oldz - pparams->simorg[2];
	}
	else
	{
		oldz = pparams->simorg[2];
	}
#endif

	static Vector lastorg;
	Vector delta;

	delta = pparams->simorg - lastorg;

	if( delta.x || delta.y || delta.z )
	{
		ViewInterp.Origins[ ViewInterp.CurrentOrigin & ORIGIN_MASK ] = pparams->simorg;
		ViewInterp.OriginTime[ ViewInterp.CurrentOrigin & ORIGIN_MASK ] = pparams->time;
		ViewInterp.CurrentOrigin++;

		lastorg = pparams->simorg;
	}

	V_CalcQuakeGuns();
	V_CalcViewModelLag( pparams, view->origin, view->angles );
	V_CalcViewModelMotion( pparams );
	IronSight_ViewModel( pparams, view, g_vmMotionOfs, g_vmMotionAng ); // [ironsight] ngam tam ruoi

	// Smooth out whole view in multiplayer when on trains, lifts
	if ( cl_vsmoothing && cl_vsmoothing->value && ( pparams->smoothing && ( pparams->maxclients > 1 ) ) )
	{
		int foundidx;
		int i;
		float t;

		if ( cl_vsmoothing->value < 0.0 )
			gEngfuncs.Cvar_SetValue( "cl_vsmoothing", 0.0 );

		t = pparams->time - cl_vsmoothing->value;

		for ( i = 1; i < ORIGIN_MASK; i++ )
		{
			foundidx = ViewInterp.CurrentOrigin - 1 - i;
			if ( ViewInterp.OriginTime[ foundidx & ORIGIN_MASK ] <= t )
				break;
		}

		if ( i < ORIGIN_MASK && ViewInterp.OriginTime[ foundidx & ORIGIN_MASK ] != 0.0 )
		{
			// Interpolate
			vec3_t delta;
			double frac;
			double dt;
			vec3_t neworg;

			dt = ViewInterp.OriginTime[ (foundidx + 1) & ORIGIN_MASK ] - ViewInterp.OriginTime[ foundidx & ORIGIN_MASK ];
			if ( dt > 0.0 )
			{
				frac = ( t - ViewInterp.OriginTime[ foundidx & ORIGIN_MASK] ) / dt;
				frac = min( 1.0, frac );
				VectorSubtract( ViewInterp.Origins[ ( foundidx + 1 ) & ORIGIN_MASK ], ViewInterp.Origins[ foundidx & ORIGIN_MASK ], delta );
				VectorMA( ViewInterp.Origins[ foundidx & ORIGIN_MASK ], frac, delta, neworg );

				// Don't interpolate large changes
				if ( Length( delta ) < 64 )
				{
					VectorSubtract( neworg, pparams->simorg, delta );

					VectorAdd( pparams->simorg, delta, pparams->simorg );
					VectorAdd( pparams->vieworg, delta, pparams->vieworg );
					VectorAdd( view->origin, delta, view->origin );

				}
			}
		}
	}


	// Store off v_angles before munging for third person
	v_angles = pparams->viewangles;
	v_lastAngles = pparams->viewangles;
	//	v_cl_angles = pparams->cl_viewangles;	// keep old user mouse angles !
	if ( CL_IsThirdPerson() )
	{
		VectorCopy( camAngles, pparams->viewangles);
		float pitch = camAngles[ 0 ];

		// Normalize angles
		if ( pitch > 180 )
			pitch -= 360.0;
		else if ( pitch < -180 )
			pitch += 360;

		// Player pitch is inverted
		pitch /= -3.0;

		// Slam local player's pitch value
		ent->angles[ 0 ] = pitch;
		ent->curstate.angles[ 0 ] = pitch;
		ent->prevstate.angles[ 0 ] = pitch;
		ent->latched.prevangles[ 0 ] = pitch;
	}

	// override all previous settings if the viewent isn't the client
	if ( pparams->viewentity > pparams->maxclients )
	{
		cl_entity_t *viewentity;
		viewentity = gEngfuncs.GetEntityByIndex( pparams->viewentity );
		if ( viewentity )
		{
			VectorCopy( viewentity->origin, pparams->vieworg );
			VectorCopy( viewentity->angles, pparams->viewangles );

			// Store off overridden viewangles
			v_angles = pparams->viewangles;
		}
	}

	if ( gHUD.cl_viewbob && gHUD.cl_viewbob->value )
	{
		VectorCopy( view->origin, view->curstate.origin );
		VectorCopy( view->origin, view->latched.prevorigin );
		VectorCopy( view->angles, view->curstate.angles );
		VectorCopy( view->angles, view->latched.prevangles );
	}

	lasttime = pparams->time;

	v_origin = pparams->vieworg;
}

// Get the origin of the Observer based around the target's position and angles
void V_GetChaseOrigin( float * angles, float * origin, float distance, float * returnvec )
{
	Vector vecStart, vecEnd;
	pmtrace_t *trace;
	int maxLoops = 8;

	Vector forward, right, up;

	// trace back from the target using the player's view angles
	AngleVectors( angles, forward, right, up );
	forward = -forward;

	vecStart = origin;
	vecEnd = vecStart + forward * distance;

	int ignoreent = -1;	// first, ignore no entity
	cl_entity_t *ent = NULL;

	while( maxLoops > 0 )
	{
		trace = gEngfuncs.PM_TraceLine( vecStart, vecEnd, PM_TRACELINE_PHYSENTSONLY, 2, ignoreent );

		if( trace->ent <= 0 )
			break; // we hit the world or nothing, stop trace

		ent = gEngfuncs.GetEntityByIndex( PM_GetPhysEntInfo( trace->ent ));
		if( ent == NULL ) break;

		// hit non-player solid BSP, stop here
		if( ent->curstate.solid == SOLID_BSP && !ent->player )
			break;

		// if close enought to end pos, stop, otherwise continue trace
		if( trace->fraction < 1.0f )
		{
			break;
		}
		else
		{
			ignoreent = trace->ent;	// ignore last hit entity
			vecStart = trace->endpos;
		}
		maxLoops--;
	}

	VectorMA( trace->endpos, 8, trace->plane.normal, returnvec );
	v_lastDistance = (trace->endpos - Vector(origin)).Length();	// real distance without offset
}

void V_GetDeathCam(cl_entity_t * ent1, cl_entity_t * ent2, float * angle, float * origin)
{
	float newAngle[3];
	float newOrigin[3];
	static vec3_t nonDestructedOrigin;
	float distance = 168.0f;

	v_lastDistance += v_frametime * 96.0f;	// move unit per seconds back

	if ( v_resetCamera )
		v_lastDistance = 64.0f;

	if ( distance > v_lastDistance )
		distance = v_lastDistance;

	if (ent1->origin.x == 0 && ent1->origin.y == 0 && ent1->origin.z == 0)
		nonDestructedOrigin.CopyToArray(newOrigin);
	else
	{
		nonDestructedOrigin = ent1->origin;
		VectorCopy(ent1->origin, newOrigin);
	}

	if ( ent1->player )
		newOrigin[2]+= 17; // head level of living player

	// get new angle towards second target
	if ( ent2 )
	{
		VectorSubtract(ent2->origin, nonDestructedOrigin, newAngle);
		VectorAngles( newAngle, newAngle );
		newAngle[0] = -newAngle[0];
	}
	else
	{
		// if no second target is given, look down to dead player
		newAngle[0] = 90.0f;
		newAngle[1] = 0.0f;
		newAngle[2] = 0;
	}

	// and smooth view
	V_SmoothInterpolateAngles( v_lastAngles, newAngle, angle, 120.0f );

	V_GetChaseOrigin( angle, newOrigin, distance, origin );

	VectorCopy(angle, v_lastAngles);
}

void V_GetSingleTargetCam(cl_entity_t * ent1, float * angle, float * origin)
{
	float newAngle[3]; float newOrigin[3];

	int flags 	   = gHUD.m_Spectator.m_iObserverFlags;

	// see is target is a dead player
	bool deadPlayer = ent1->player && (ent1->curstate.solid == SOLID_NOT);

	float dfactor   = ( flags & DRC_FLAG_DRAMATIC )? -1.0f : 1.0f;

	float distance = 112.0f + ( 16.0f * dfactor ); // get close if dramatic;

	// go away in final scenes or if player just died
	if ( flags & DRC_FLAG_FINAL )
		distance*=2.0f;
	else if ( deadPlayer )
		distance*=1.5f;

	// let v_lastDistance float smoothly away
	v_lastDistance+= v_frametime * 32.0f;	// move unit per seconds back

	if ( distance > v_lastDistance )
		distance = v_lastDistance;

	VectorCopy(ent1->origin, newOrigin);

	if ( ent1->player )
	{
		if ( deadPlayer )
			newOrigin[2]+= 2;	//laying on ground
		else
			newOrigin[2]+= 17; // head level of living player

	}
	else
		newOrigin[2]+= 8;	// object, tricky, must be above bomb in CS

	// we have no second target, choose view direction based on
	// show front of primary target
	VectorCopy(ent1->angles, newAngle);

	// show dead players from front, normal players back
	if ( flags & DRC_FLAG_FACEPLAYER )
		newAngle[1]+= 180.0f;


	newAngle[0]+= 12.5f * dfactor; // lower angle if dramatic

	// if final scene (bomb), show from real high pos
	if ( flags & DRC_FLAG_FINAL )
		newAngle[0] = 22.5f;

	// choose side of object/player
	if ( flags & DRC_FLAG_SIDE )
		newAngle[1]+=22.5f;
	else
		newAngle[1]-=22.5f;

	V_SmoothInterpolateAngles( v_lastAngles, newAngle, angle, 120.0f );

	// HACK, if player is dead don't clip against his dead body, can't check this
	V_GetChaseOrigin( angle, newOrigin, distance, origin );
}

float MaxAngleBetweenAngles(  float * a1, float * a2 )
{
	float d, maxd = 0.0f;

	NormalizeAngles( a1 );
	NormalizeAngles( a2 );

	for ( int i = 0 ; i < 3 ; i++ )
	{
		d = a2[i] - a1[i];
		if ( d > 180 )
		{
			d -= 360;
		}
		else if ( d < -180 )
		{
			d += 360;
		}

		d = fabs(d);

		if ( d > maxd )
			maxd=d;
	}

	return maxd;
}

void V_GetDoubleTargetsCam(cl_entity_t	 * ent1, cl_entity_t * ent2,float * angle, float * origin)
{
	float newAngle[3]; float newOrigin[3]; float tempVec[3];

	int flags 	   = gHUD.m_Spectator.m_iObserverFlags;

	float dfactor   = ( flags & DRC_FLAG_DRAMATIC )? -1.0f : 1.0f;

	float distance = 112.0f + ( 16.0f * dfactor ); // get close if dramatic;

	// go away in final scenes or if player just died
	if ( flags & DRC_FLAG_FINAL )
		distance*=2.0f;

	// let v_lastDistance float smoothly away
	v_lastDistance+= v_frametime * 32.0f;	// move unit per seconds back

	if ( distance > v_lastDistance )
		distance = v_lastDistance;

	VectorCopy(ent1->origin, newOrigin);

	if ( ent1->player )
		newOrigin[2]+= 17; // head level of living player
	else
		newOrigin[2]+= 8;	// object, tricky, must be above bomb in CS

	// get new angle towards second target
	VectorSubtract( ent2->origin, ent1->origin, newAngle );

	VectorAngles( newAngle, newAngle );
	newAngle[0] = -newAngle[0];

	// set angle different in Dramtaic scenes
	newAngle[0]+= 12.5f * dfactor; // lower angle if dramatic

	if ( flags & DRC_FLAG_SIDE )
		newAngle[1]+=22.5f;
	else
		newAngle[1]-=22.5f;

	float d = MaxAngleBetweenAngles( v_lastAngles, newAngle );

	if ( ( d < v_cameraFocusAngle) && ( v_cameraMode == CAM_MODE_RELAX ) )
	{
		// difference is to small and we are in relax camera mode, keep viewangles
		VectorCopy(v_lastAngles, newAngle );
	}
	else if ( (d < v_cameraRelaxAngle) && (v_cameraMode == CAM_MODE_FOCUS) )
	{
		// we catched up with our target, relax again
		v_cameraMode = CAM_MODE_RELAX;
	}
	else
	{
		// target move too far away, focus camera again
		v_cameraMode = CAM_MODE_FOCUS;
	}

	// and smooth view, if not a scene cut
	if ( v_resetCamera || (v_cameraMode == CAM_MODE_RELAX) )
	{
		VectorCopy( newAngle, angle );
	}
	else
	{
		V_SmoothInterpolateAngles( v_lastAngles, newAngle, angle, 180.0f );
	}

	V_GetChaseOrigin( newAngle, newOrigin, distance, origin );

	// move position up, if very close at target
	if ( v_lastDistance < 64.0f )
		origin[2]+= 16.0f*( 1.0f - (v_lastDistance / 64.0f ) );

	// calculate angle to second target
	VectorSubtract( ent2->origin, origin, tempVec );
	VectorAngles( tempVec, tempVec );
	tempVec[0] = -tempVec[0];

	/* take middle between two viewangles
	InterpolateAngles( newAngle, tempVec, newAngle, 0.5f); */



}

void V_GetDirectedChasePosition(cl_entity_t	 * ent1, cl_entity_t * ent2,float * angle, float * origin)
{

	if ( v_resetCamera )
	{
		v_lastDistance = 4096.0f;
		// v_cameraMode = CAM_MODE_FOCUS;
	}

	if ( ( ent2 == (cl_entity_t*)0xFFFFFFFF ) || ( ent1->player && (ent1->curstate.solid == SOLID_NOT) ) )
	{
		// we have no second target or player just died
		V_GetSingleTargetCam(ent1, angle, origin);
	}
	else if ( ent2 )
	{
		// keep both target in view
		V_GetDoubleTargetsCam( ent1, ent2, angle, origin );
	}
	else
	{
		// second target disappeard somehow (dead)

		// keep last good viewangle
		float newOrigin[3];

		int flags 	   = gHUD.m_Spectator.m_iObserverFlags;

		float dfactor   = ( flags & DRC_FLAG_DRAMATIC )? -1.0f : 1.0f;

		float distance = 112.0f + ( 16.0f * dfactor ); // get close if dramatic;

		// go away in final scenes or if player just died
		if ( flags & DRC_FLAG_FINAL )
			distance*=2.0f;

		// let v_lastDistance float smoothly away
		v_lastDistance+= v_frametime * 32.0f;	// move unit per seconds back

		if ( distance > v_lastDistance )
			distance = v_lastDistance;

		VectorCopy(ent1->origin, newOrigin);

		if ( ent1->player )
			newOrigin[2]+= 17; // head level of living player
		else
			newOrigin[2]+= 8;	// object, tricky, must be above bomb in CS

		V_GetChaseOrigin( angle, newOrigin, distance, origin );
	}

	VectorCopy(angle, v_lastAngles);
}

void V_GetChasePos(int target, float * cl_angles, float * origin, float * angles)
{
	cl_entity_t	 *	ent = NULL;
	cl_entity_t *local = gEngfuncs.GetLocalPlayer();

	if ( target )
	{
		ent = gEngfuncs.GetEntityByIndex( target );
	}

	if (!ent)
	{
		// just copy a save in-map position
		VectorCopy ( vJumpAngles, angles );
		VectorCopy ( vJumpOrigin, origin );
		return;
	}


	if( ent->index == local->index )
	{
		if ( g_iUser3 && g_iUser3 != 1 )
			V_GetDeathCam( ent, gEngfuncs.GetEntityByIndex( g_iUser3 ),
						   angles, origin );
		else
			V_GetDeathCam( ent, NULL,
						   angles, origin );
	}
	else if ( gHUD.m_Spectator.m_autoDirector->value )
	{
		if ( g_iUser3 && g_iUser3 != 1 )
			V_GetDirectedChasePosition( ent, gEngfuncs.GetEntityByIndex( g_iUser3 ),
										angles, origin );
		else
			V_GetDirectedChasePosition( ent, (cl_entity_t*)0xFFFFFFFF,
										angles, origin );
	}
	else
	{
		if ( cl_angles == NULL )	// no mouse angles given, use entity angles ( locked mode )
		{
			VectorCopy ( ent->angles, angles);
			angles[0]*=-1;
		}
		else
			VectorCopy ( cl_angles, angles);


		VectorCopy ( ent->origin, origin);

		origin[2]+= 28; // DEFAULT_VIEWHEIGHT - some offset

		V_GetChaseOrigin( angles, origin, cl_chasedist->value, origin );
	}

	v_resetCamera = false;
}

void V_ResetChaseCam()
{
	v_resetCamera = true;
}


void V_GetInEyePos(int target, float * origin, float * angles )
{
	if ( !target)
	{
		// just copy a save in-map position
		VectorCopy ( vJumpAngles, angles );
		VectorCopy ( vJumpOrigin, origin );
		return;
	};


	cl_entity_t	 * ent = gEngfuncs.GetEntityByIndex( target );

	if ( !ent )
		return;

	VectorCopy ( ent->origin, origin );
	VectorCopy ( ent->angles, angles );

	angles[PITCH]*=-3.0f;	// see CL_ProcessEntityUpdate()

	if ( ent->curstate.solid == SOLID_NOT )
	{
		angles[ROLL] = 80;	// dead view angle
		origin[2]+= -8 ; // PM_DEAD_VIEWHEIGHT
	}
	else if (ent->curstate.usehull == 1 )
		origin[2]+= 12; // VEC_DUCK_VIEW;
	else
		// exacty eye position can't be calculated since it depends on
		// client values like cl_bobcycle, this offset matches the default values
		origin[2]+= 28; // DEFAULT_VIEWHEIGHT
}

void V_GetMapFreePosition( float * cl_angles, float * origin, float * angles )
{
	vec3_t forward;
	vec3_t zScaledTarget;

	VectorCopy(cl_angles, angles);

	// modify angles since we don't wanna see map's bottom
	angles[0] = 51.25f + 38.75f*(angles[0]/90.0f);

	zScaledTarget[0] = gHUD.m_Spectator.m_mapOrigin[0];
	zScaledTarget[1] = gHUD.m_Spectator.m_mapOrigin[1];
	zScaledTarget[2] = gHUD.m_Spectator.m_mapOrigin[2] * (( 90.0f - angles[0] ) / 90.0f );


	AngleVectors(angles, forward, NULL, NULL);

	VectorNormalize(forward);

	VectorMA(zScaledTarget, -( 4096.0f / gHUD.m_Spectator.m_mapZoom ), forward , origin);
}

void V_GetMapChasePosition(int target, float * cl_angles, float * origin, float * angles)
{
	vec3_t forward;

	if ( target )
	{
		cl_entity_t	 *	ent = gEngfuncs.GetEntityByIndex( target );

		if ( gHUD.m_Spectator.m_autoDirector->value )
		{
			// this is done to get the angles made by director mode
			V_GetChasePos(target, cl_angles, origin, angles);
			VectorCopy(ent->origin, origin);

			// keep fix chase angle horizontal
			angles[0] = 45.0f;
		}
		else
		{
			VectorCopy(cl_angles, angles);
			VectorCopy(ent->origin, origin);

			// modify angles since we don't wanna see map's bottom
			angles[0] = 51.25f + 38.75f*(angles[0]/90.0f);
		}
	}
	else
	{
		// keep out roaming position, but modify angles
		VectorCopy(cl_angles, angles);
		angles[0] = 51.25f + 38.75f*(angles[0]/90.0f);
	}

	origin[2] *= (( 90.0f - angles[0] ) / 90.0f );
	angles[2] = 0.0f;	// don't roll angle (if chased player is dead)

	AngleVectors(angles, forward, NULL, NULL);

	VectorNormalize(forward);

	VectorMA(origin, -1536, forward, origin);
}

int V_FindViewModelByWeaponModel( int iWeaponIndex )
{
	model_t *pWeaponModel = IEngineStudio.GetModelByIndex( iWeaponIndex );
	if ( pWeaponModel )
	{
		static char szViewModelName[MAX_MODEL_NAME];
		strncpy( szViewModelName, pWeaponModel->name, sizeof( szViewModelName ) );

		char *szSub = strstr( szViewModelName, "/p_" );
		if( szSub )
		{
			// szSub pointer is a part of szViewModelName
			szSub[1] = 'v';
			return gEngfuncs.pEventAPI->EV_FindModelIndex(szViewModelName);
		}
		return 0;
	}
	else
		return 0;

}


/*
==================
V_CalcSpectatorRefdef

==================
*/
void V_CalcSpectatorRefdef ( struct ref_params_s * pparams )
{
	static vec3_t			velocity ( 0.0f, 0.0f, 0.0f);

	static int lastWeaponModelIndex = 0;
	static int lastViewModelIndex = 0;

	cl_entity_t	 * ent = gEngfuncs.GetEntityByIndex( g_iUser2 );

	pparams->onlyClientDraw = false;

	// refresh position
	VectorCopy ( pparams->simorg, v_sim_org );

	// get old values
	VectorCopy ( pparams->cl_viewangles, v_cl_angles );
	VectorCopy ( pparams->viewangles, v_angles );
	VectorCopy ( pparams->vieworg, v_origin );

	if ( ( g_iUser1 == OBS_IN_EYE || gHUD.m_Spectator.m_pip->value == INSET_IN_EYE ) && ent )
	{
		// calculate player velocity
		float timeDiff = ent->curstate.msg_time - ent->prevstate.msg_time;

		if ( timeDiff > 0 )
		{
			vec3_t distance;
			VectorSubtract(ent->prevstate.origin, ent->curstate.origin, distance);
			VectorScale(distance, 1/timeDiff, distance );

			velocity[0] = velocity[0]*0.9f + distance[0]*0.1f;
			velocity[1] = velocity[1]*0.9f + distance[1]*0.1f;
			velocity[2] = velocity[2]*0.9f + distance[2]*0.1f;

			VectorCopy(velocity, pparams->simvel);
		}

		// predict missing client data and set weapon model ( in HLTV mode or inset in eye mode )
		if ( gEngfuncs.IsSpectateOnly() )
		{
			V_GetInEyePos( g_iUser2, pparams->simorg, pparams->cl_viewangles );

			pparams->health = 1;

			cl_entity_t	*gunModel = gEngfuncs.GetViewModel();

			if ( lastWeaponModelIndex != ent->curstate.weaponmodel )
			{
				// weapon model changed

				lastWeaponModelIndex = ent->curstate.weaponmodel;
				lastViewModelIndex = V_FindViewModelByWeaponModel( lastWeaponModelIndex );
				if ( lastViewModelIndex )
				{
					gEngfuncs.pfnWeaponAnim(0,0);	// reset weapon animation
				}
				else
				{
					// model not found
					gunModel->model = NULL;	// disable weapon model
					lastWeaponModelIndex = lastViewModelIndex = 0;
				}
			}

			if ( lastViewModelIndex )
			{
				gunModel->model = IEngineStudio.GetModelByIndex( lastViewModelIndex );
				gunModel->curstate.modelindex = lastViewModelIndex;
				gunModel->curstate.frame = 0;
				gunModel->curstate.colormap = 0;
				gunModel->index = g_iUser2;
			}
			else
			{
				gunModel->model = NULL;	// disable weaopn model
			}
		}
		else
		{
			// only get viewangles from entity
			VectorCopy ( ent->angles, pparams->cl_viewangles );
			pparams->cl_viewangles[PITCH]*=-3.0f;	// see CL_ProcessEntityUpdate()
		}
	}

	v_frametime = pparams->frametime;

	if ( pparams->nextView == 0 )
	{
		// first renderer cycle, full screen

		switch ( g_iUser1 )
		{
		case OBS_CHASE_LOCKED:
			V_GetChasePos( g_iUser2, NULL, v_origin, v_angles );
			break;

		case OBS_CHASE_FREE:
			V_GetChasePos( g_iUser2, v_cl_angles, v_origin, v_angles );
			break;

		case OBS_ROAMING:
			VectorCopy (v_cl_angles, v_angles);
			VectorCopy (v_sim_org, v_origin);
			break;

		case OBS_IN_EYE:
			V_CalcNormalRefdef ( pparams );
			break;

		case OBS_MAP_FREE:
			pparams->onlyClientDraw = true;
			V_GetMapFreePosition( v_cl_angles, v_origin, v_angles );
			break;

		case OBS_MAP_CHASE:
			pparams->onlyClientDraw = true;
			V_GetMapChasePosition( g_iUser2, v_cl_angles, v_origin, v_angles );
			break;
		}

		if ( gHUD.m_Spectator.m_pip->value )
			pparams->nextView = 1;	// force a second renderer view

		gHUD.m_Spectator.m_iDrawCycle = 0;

	}
	else
	{
		// second renderer cycle, inset window

		// set inset parameters
		pparams->viewport[0] = XRES(gHUD.m_Spectator.m_OverviewData.insetWindowX);	// change viewport to inset window
		pparams->viewport[1] = YRES(gHUD.m_Spectator.m_OverviewData.insetWindowY);
		pparams->viewport[2] = XRES(gHUD.m_Spectator.m_OverviewData.insetWindowWidth);
		pparams->viewport[3] = YRES(gHUD.m_Spectator.m_OverviewData.insetWindowHeight);
		pparams->nextView	 = 0;	// on further view

		// override some settings in certain modes
		switch ( (int)gHUD.m_Spectator.m_pip->value )
		{
		case INSET_CHASE_LOCKED:
			V_GetChasePos( g_iUser2, NULL, v_origin, v_angles );
			break;
		
		case INSET_CHASE_FREE:
			V_GetChasePos( g_iUser2, v_cl_angles, v_origin, v_angles );
			break;

		case INSET_IN_EYE:
			V_CalcNormalRefdef ( pparams );
			break;

		case INSET_MAP_FREE:
			pparams->onlyClientDraw = true;
			V_GetMapFreePosition( v_cl_angles, v_origin, v_angles );
			break;

		case INSET_MAP_CHASE:
			pparams->onlyClientDraw = true;

			if ( g_iUser1 == OBS_ROAMING )
				V_GetMapChasePosition( 0, v_cl_angles, v_origin, v_angles );
			else
				V_GetMapChasePosition( g_iUser2, v_cl_angles, v_origin, v_angles );

			break;
		}

		gHUD.m_Spectator.m_iDrawCycle = 1;
	}

	// write back new values into pparams
	VectorCopy ( v_cl_angles, pparams->cl_viewangles );
	VectorCopy ( v_angles, pparams->viewangles )
	VectorCopy ( v_origin, pparams->vieworg );
}

void V_CalcThirdPersonRefdef( ref_params_t *pparams )
{
	static float lasttime, oldz = 0;

	pparams->vieworg = pparams->simorg;
	pparams->vieworg = pparams->vieworg + pparams->viewheight;
	pparams->viewangles = pparams->cl_viewangles + pparams->punchangle + ev_punchangle;
	pparams->vieworg[2] += g_flGiantEyeOfs; // GIANT

	v_angles = pparams->viewangles;
	v_lastAngles = pparams->viewangles;

	// never let view origin sit exactly on a node line, because a water plane can
	// disappear when viewed with the eye exactly on it.
	// FIXME, we send origin at 1/128 now, change this?
	// the server protocol only specifies to 1/16 pixel, so add 1/32 in each axis
	pparams->vieworg[0] += 1.0f / 32;
	pparams->vieworg[1] += 1.0f / 32;
	pparams->vieworg[2] += 1.0f / 32;

	// this is smooth stair climbing in thirdperson mode but not affected for client model :(
	if( !pparams->smoothing && pparams->onground && pparams->simorg[2] - oldz > 0.0f )
	{
		float steptime;

		steptime = pparams->time - lasttime;
		if( steptime < 0 ) steptime = 0;

		oldz += steptime * 150.0f;

		if( oldz > pparams->simorg[2] )
			oldz = pparams->simorg[2];
		if( pparams->simorg[2] - oldz > pparams->movevars->stepsize )
			oldz = pparams->simorg[2] - pparams->movevars->stepsize;

		pparams->vieworg[2] += oldz - pparams->simorg[2];
	}
	else
	{
		oldz = pparams->simorg[2];
	}

	lasttime = pparams->time;

	vec3_t ofs, camAngles, camForward, camRight, camUp;

	ofs[0] = ofs[1] = ofs[2] = 0.0;

	CL_CameraOffset( (float *)&ofs );

	VectorCopy( ofs, camAngles );
	camAngles[ ROLL ]	= 0;

	AngleVectors( camAngles, camForward, camRight, camUp );

	for ( int i = 0; i < 3; i++ )
	{
		pparams->vieworg[ i ] += -ofs[2] * camForward[ i ];
	}

	VectorCopy( camAngles, pparams->viewangles);

	V_GetChaseOrigin( pparams->viewangles, pparams->vieworg, cl_chasedist->value * g_flGiantCur, pparams->vieworg ); // GIANT: camera further back

	float pitch = pparams->viewangles[PITCH];

	// normalize angles
	if( pitch > 180.0f )
		pitch -= 360.0f;
	else if( pitch < -180.0f )
		pitch += 360.0f;

	// player pitch is inverted
	pitch /= -3.0;

	cl_entity_t *ent = gEngfuncs.GetLocalPlayer();

	// slam local player's pitch value
	ent->angles[PITCH] = pitch;
	ent->curstate.angles[PITCH] = pitch;
	ent->prevstate.angles[PITCH] = pitch;
	ent->latched.prevangles[PITCH] = pitch;
}

// PORTAL2: renamed, the exported V_CalcRefdef is in portal2.cpp (extra render passes, then calls this)
void V_CalcRefdef_Base( struct ref_params_s *pparams )
{
	Giant_Update( pparams );

	// intermission / finale rendering
	if ( pparams->intermission )
	{
		V_CalcIntermissionRefdef ( pparams );
	}
	else if ( g_iUser1 )	// g_iUser true if in spectator mode
	{
		V_CalcSpectatorRefdef ( pparams );
	}
	else if ( CL_IsThirdPerson() )
	{
		V_CalcThirdPersonRefdef ( pparams );
	}
	else
	{
		V_CalcNormalRefdef ( pparams );
	}
}

/*
=============
V_Init
=============
*/
void V_Init (void)
{
	//gEngfuncs.pfnAddCommand ("centerview", V_StartPitchDrift );

	scr_ofsx			= gEngfuncs.pfnRegisterVariable( "scr_ofsx","0", 0 );
	scr_ofsy			= gEngfuncs.pfnRegisterVariable( "scr_ofsy","0", 0 );
	scr_ofsz			= gEngfuncs.pfnRegisterVariable( "scr_ofsz","0", 0 );

	v_centermove		= gEngfuncs.pfnRegisterVariable( "v_centermove", "0.15", 0 );
	v_centerspeed		= gEngfuncs.pfnRegisterVariable( "v_centerspeed","500", 0 );

	cl_bobcycle			= gEngfuncs.pfnRegisterVariable( "cl_bobcycle","0.8", 0 );// best default for my experimental gun wag (sjb)
	cl_bob				= gEngfuncs.pfnRegisterVariable( "cl_bob","0.01", FCVAR_ARCHIVE );// best default for my experimental gun wag (sjb)
	cl_bobup			= gEngfuncs.pfnRegisterVariable( "cl_bobup","0.5", 0 );
	cl_waterdist		= gEngfuncs.pfnRegisterVariable( "cl_waterdist","4", 0 );
	cl_chasedist		= gEngfuncs.pfnRegisterVariable( "cl_chasedist","112", 0 );

	cl_quakeguns		= gEngfuncs.pfnRegisterVariable( "cl_quakeguns", "0", FCVAR_ARCHIVE );
	cl_weaponlag		= gEngfuncs.pfnRegisterVariable( "cl_weaponlag", "0", FCVAR_ARCHIVE );

	// view model offset, applied in StudioSetUpTransform: x forward (- closer), y right, z up
	cl_vm_x				= gEngfuncs.pfnRegisterVariable( "cl_vm_x", "0", FCVAR_ARCHIVE );
	cl_vm_y				= gEngfuncs.pfnRegisterVariable( "cl_vm_y", "0", FCVAR_ARCHIVE );
	cl_vm_z				= gEngfuncs.pfnRegisterVariable( "cl_vm_z", "0", FCVAR_ARCHIVE );
	cl_vm_alpha			= gEngfuncs.pfnRegisterVariable( "cl_vm_alpha", "255", FCVAR_ARCHIVE );
	cl_vm_bob			= gEngfuncs.pfnRegisterVariable( "cl_vm_bob", "1", FCVAR_ARCHIVE );
	cl_vm_bob_scale		= gEngfuncs.pfnRegisterVariable( "cl_vm_bob_scale", "1", FCVAR_ARCHIVE );
	cl_vm_sway			= gEngfuncs.pfnRegisterVariable( "cl_vm_sway", "1", FCVAR_ARCHIVE );
	cl_vm_sway_scale	= gEngfuncs.pfnRegisterVariable( "cl_vm_sway_scale", "1", FCVAR_ARCHIVE );

	Giant_Init();
	IronSight_Init(); // [ironsight]
}
