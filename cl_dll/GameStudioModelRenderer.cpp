/***
*
*	Copyright (c) 1996-2002, Valve LLC. All rights reserved.
*
*	This product contains software technology licensed from Id
*	Software, Inc. ("Id Technology").  Id Technology (c) 1996 Id Software, Inc.
*	All Rights Reserved.
*
*   Use, distribution, and modification of this source code and/or resulting
*   object code is restricted to non-commercial enhancements to products from
*   Valve LLC.  All other use, distribution, or modification is prohibited
*   without written permission from Valve LLC.
*
****/

// Big thanks to Chicken Fortress developers
// for this code.
#include <assert.h>
#include "hud.h"
#include "cl_util.h"
#include "const.h"
#include "com_model.h"
#include "studio.h"
#include "entity_state.h"
#include "cl_entity.h"
#include "dlight.h"
#include "triangleapi.h"

#include <stdio.h>
#include <string.h>
#include <memory.h>
#include <math.h>

#include "studio_util.h"
#include "r_studioint.h"

#include "StudioModelRenderer.h"
#include "GameStudioModelRenderer.h"
#include "pm_defs.h"
#include "camera.h"
#include "eventscripts.h"
#include "ragdoll.h"
#include "parsemsg.h"
extern int g_iPlayerFlags; // GIANT (cs_wpn/cs_weapons.cpp)

#define ANIM_WALK_SEQUENCE 3
#define ANIM_JUMP_SEQUENCE 6
#define ANIM_SWIM_1 8
#define ANIM_SWIM_2 9
#define ANIM_FIRST_DEATH_SEQUENCE 101
#define ANIM_LAST_DEATH_SEQUENCE 159
#define ANIM_FIRST_EMOTION_SEQUENCE 198
#define ANIM_LAST_EMOTION_SEQUENCE 207

CGameStudioModelRenderer g_StudioRenderer;

int g_rseq;
int g_gaitseq;
vec3_t g_clorg;
vec3_t g_clang;

void CounterStrike_GetSequence(int *seq, int *gaitseq)
{
	*seq = g_rseq;
	*gaitseq = g_gaitseq;
}

void CounterStrike_GetOrientation(float *o, float *a)
{
	VectorCopy(g_clorg, o);
	VectorCopy(g_clang, a);
}

float g_flStartScaleTime;
int iPrevRenderState;
int iRenderStateChanged;

engine_studio_api_t IEngineStudio;

static client_anim_state_t g_state;
static client_anim_state_t g_clientstate;

CGameStudioModelRenderer::CGameStudioModelRenderer(void)
{
	m_bLocal = false;
	m_pForcedEntity = NULL;
}

mstudioanim_t *CGameStudioModelRenderer::LookupAnimation(mstudioseqdesc_t *pseqdesc, int index)
{
	mstudioanim_t *panim = NULL;

	panim = StudioGetAnim(m_pRenderModel, pseqdesc);

	if (index < 0)
		return panim;

	if (index > (pseqdesc->numblends - 1))
		return panim;

	panim += index * m_pStudioHeader->numbones;
	return panim;
}

// KICK: 0..1 how much the legs stand still while this player kicks (defined in the EMOTES block)
float Emote_KickLegWeight(int player, bool *pCrouch);
static bool Emote_NameEq(const char *a, const char *b);

// [zanim] the model whose sequence numbers the server uses (defined before _StudioDrawPlayer)
static studiohdr_t *ZAnim_ServerHeader(cl_entity_t *ent);

// PRONE: the body lies where the player looks (defined in the PRONE block)
static float Prone_Yaw(int player, float look, float legs);

void CGameStudioModelRenderer::StudioSetupBones(void)
{
	int i;
	double f;

	mstudiobone_t *pbones;
	mstudioseqdesc_t *pseqdesc;
	mstudioanim_t *panim;

	static float pos[MAXSTUDIOBONES][3];
	static vec4_t q[MAXSTUDIOBONES];
	float bonematrix[3][4];

	static float pos2[MAXSTUDIOBONES][3];
	static vec4_t q2[MAXSTUDIOBONES];
	static float pos3[MAXSTUDIOBONES][3];
	static vec4_t q3[MAXSTUDIOBONES];
	static float pos4[MAXSTUDIOBONES][3];
	static vec4_t q4[MAXSTUDIOBONES];

	if (!m_pCurrentEntity->player)
	{
		CStudioModelRenderer::StudioSetupBones();
		return;
	}

	if (m_pCurrentEntity->curstate.sequence >= m_pStudioHeader->numseq)
		m_pCurrentEntity->curstate.sequence = 0;

	pseqdesc = (mstudioseqdesc_t *)((byte *)m_pStudioHeader + m_pStudioHeader->seqindex) + m_pCurrentEntity->curstate.sequence;
	panim = StudioGetAnim(m_pRenderModel, pseqdesc);

	f = StudioEstimateFrame(pseqdesc);

	if (m_pPlayerInfo->gaitsequence == ANIM_WALK_SEQUENCE)
	{
		if (m_pCurrentEntity->curstate.blending[0] <= 26)
		{
			m_pCurrentEntity->curstate.blending[0] = 0;
			m_pCurrentEntity->latched.prevseqblending[0] = m_pCurrentEntity->curstate.blending[0];
		}
		else
		{
			m_pCurrentEntity->curstate.blending[0] -= 26;
			m_pCurrentEntity->latched.prevseqblending[0] = m_pCurrentEntity->curstate.blending[0];
		}
	}

	if (pseqdesc->numblends == 9)
	{
		float s = m_pCurrentEntity->curstate.blending[0];
		float t = m_pCurrentEntity->curstate.blending[1];

		if (s <= 127.0)
		{
			s = (s * 2.0);

			if (t <= 127.0)
			{
				t = (t * 2.0);

				StudioCalcRotations(pos, q, pseqdesc, panim, f);
				panim = LookupAnimation(pseqdesc, 1);
				StudioCalcRotations(pos2, q2, pseqdesc, panim, f);
				panim = LookupAnimation(pseqdesc, 3);
				StudioCalcRotations(pos3, q3, pseqdesc, panim, f);
				panim = LookupAnimation(pseqdesc, 4);
				StudioCalcRotations(pos4, q4, pseqdesc, panim, f);
			}
			else
			{
				t = 2.0 * (t - 127.0);

				panim = LookupAnimation(pseqdesc, 3);
				StudioCalcRotations(pos, q, pseqdesc, panim, f);
				panim = LookupAnimation(pseqdesc, 4);
				StudioCalcRotations(pos2, q2, pseqdesc, panim, f);
				panim = LookupAnimation(pseqdesc, 6);
				StudioCalcRotations(pos3, q3, pseqdesc, panim, f);
				panim = LookupAnimation(pseqdesc, 7);
				StudioCalcRotations(pos4, q4, pseqdesc, panim, f);
			}
		}
		else
		{
			s = 2.0 * (s - 127.0);

			if (t <= 127.0)
			{
				t = (t * 2.0);

				panim = LookupAnimation(pseqdesc, 1);
				StudioCalcRotations(pos, q, pseqdesc, panim, f);
				panim = LookupAnimation(pseqdesc, 2);
				StudioCalcRotations(pos2, q2, pseqdesc, panim, f);
				panim = LookupAnimation(pseqdesc, 4);
				StudioCalcRotations(pos3, q3, pseqdesc, panim, f);
				panim = LookupAnimation(pseqdesc, 5);
				StudioCalcRotations(pos4, q4, pseqdesc, panim, f);
			}
			else
			{
				t = 2.0 * (t - 127.0);

				panim = LookupAnimation(pseqdesc, 4);
				StudioCalcRotations(pos, q, pseqdesc, panim, f);
				panim = LookupAnimation(pseqdesc, 5);
				StudioCalcRotations(pos2, q2, pseqdesc, panim, f);
				panim = LookupAnimation(pseqdesc, 7);
				StudioCalcRotations(pos3, q3, pseqdesc, panim, f);
				panim = LookupAnimation(pseqdesc, 8);
				StudioCalcRotations(pos4, q4, pseqdesc, panim, f);
			}
		}

		s /= 255.0;
		t /= 255.0;

		StudioSlerpBones(q, pos, q2, pos2, s);
		StudioSlerpBones(q3, pos3, q4, pos4, s);
		StudioSlerpBones(q, pos, q3, pos3, t);
	}
	else
	{
		StudioCalcRotations(pos, q, pseqdesc, panim, f);
	}

	if (m_fDoInterp && m_pCurrentEntity->latched.sequencetime && (m_pCurrentEntity->latched.sequencetime + 0.2 > m_clTime) && (m_pCurrentEntity->latched.prevsequence < m_pStudioHeader->numseq))
	{
		static float pos1b[MAXSTUDIOBONES][3];
		static vec4_t q1b[MAXSTUDIOBONES];
		float s = m_pCurrentEntity->latched.prevseqblending[0];
		float t = m_pCurrentEntity->latched.prevseqblending[1];

		pseqdesc = (mstudioseqdesc_t *)((byte *)m_pStudioHeader + m_pStudioHeader->seqindex) + m_pCurrentEntity->latched.prevsequence;
		panim = StudioGetAnim(m_pRenderModel, pseqdesc);

		if (pseqdesc->numblends == 9)
		{
			if (s <= 127.0)
			{
				s = (s * 2.0);

				if (t <= 127.0)
				{
					t = (t * 2.0);

					StudioCalcRotations(pos1b, q1b, pseqdesc, panim, m_pCurrentEntity->latched.prevframe);
					panim = LookupAnimation(pseqdesc, 1);
					StudioCalcRotations(pos2, q2, pseqdesc, panim, m_pCurrentEntity->latched.prevframe);
					panim = LookupAnimation(pseqdesc, 3);
					StudioCalcRotations(pos3, q3, pseqdesc, panim, m_pCurrentEntity->latched.prevframe);
					panim = LookupAnimation(pseqdesc, 4);
					StudioCalcRotations(pos4, q4, pseqdesc, panim, m_pCurrentEntity->latched.prevframe);
				}
				else
				{
					t = 2.0 * (t - 127.0);

					panim = LookupAnimation(pseqdesc, 3);
					StudioCalcRotations(pos1b, q1b, pseqdesc, panim, m_pCurrentEntity->latched.prevframe);
					panim = LookupAnimation(pseqdesc, 4);
					StudioCalcRotations(pos2, q2, pseqdesc, panim, m_pCurrentEntity->latched.prevframe);
					panim = LookupAnimation(pseqdesc, 6);
					StudioCalcRotations(pos3, q3, pseqdesc, panim, m_pCurrentEntity->latched.prevframe);
					panim = LookupAnimation(pseqdesc, 7);
					StudioCalcRotations(pos4, q4, pseqdesc, panim, m_pCurrentEntity->latched.prevframe);
				}
			}
			else
			{
				s = 2.0 * (s - 127.0);

				if (t <= 127.0)
				{
					t = (t * 2.0);

					panim = LookupAnimation(pseqdesc, 1);
					StudioCalcRotations(pos1b, q1b, pseqdesc, panim, m_pCurrentEntity->latched.prevframe);
					panim = LookupAnimation(pseqdesc, 2);
					StudioCalcRotations(pos2, q2, pseqdesc, panim, m_pCurrentEntity->latched.prevframe);
					panim = LookupAnimation(pseqdesc, 4);
					StudioCalcRotations(pos3, q3, pseqdesc, panim, m_pCurrentEntity->latched.prevframe);
					panim = LookupAnimation(pseqdesc, 5);
					StudioCalcRotations(pos4, q4, pseqdesc, panim, m_pCurrentEntity->latched.prevframe);
				}
				else
				{
					t = 2.0 * (t - 127.0);

					panim = LookupAnimation(pseqdesc, 4);
					StudioCalcRotations(pos1b, q1b, pseqdesc, panim, m_pCurrentEntity->latched.prevframe);
					panim = LookupAnimation(pseqdesc, 5);
					StudioCalcRotations(pos2, q2, pseqdesc, panim, m_pCurrentEntity->latched.prevframe);
					panim = LookupAnimation(pseqdesc, 7);
					StudioCalcRotations(pos3, q3, pseqdesc, panim, m_pCurrentEntity->latched.prevframe);
					panim = LookupAnimation(pseqdesc, 8);
					StudioCalcRotations(pos4, q4, pseqdesc, panim, m_pCurrentEntity->latched.prevframe);
				}
			}

			s /= 255.0;
			t /= 255.0;

			StudioSlerpBones(q1b, pos1b, q2, pos2, s);
			StudioSlerpBones(q3, pos3, q4, pos4, s);
			StudioSlerpBones(q1b, pos1b, q3, pos3, t);
		}
		else
		{
			StudioCalcRotations(pos1b, q1b, pseqdesc, panim, m_pCurrentEntity->latched.prevframe);
		}

		s = 1.0 - (m_clTime - m_pCurrentEntity->latched.sequencetime) / 0.2;
		StudioSlerpBones(q, pos, q1b, pos1b, s);
	}
	else
	{
		m_pCurrentEntity->latched.prevframe = f;
	}

	pbones = (mstudiobone_t *)((byte *)m_pStudioHeader + m_pStudioHeader->boneindex);

	// [zanim] a model with its own order: ask by name, the fixed numbers below are for CS models
	studiohdr_t *zanimFrom = ZAnim_ServerHeader(m_pCurrentEntity);
	const bool zanimOther = zanimFrom && zanimFrom != m_pStudioHeader && zanimFrom->numseq != m_pStudioHeader->numseq;
	const bool deathSeq = zanimOther ? StudioIsDeathSequence(m_pCurrentEntity->curstate.sequence) :
		(m_pCurrentEntity->curstate.sequence >= ANIM_FIRST_DEATH_SEQUENCE && m_pCurrentEntity->curstate.sequence <= ANIM_LAST_DEATH_SEQUENCE);

	if (m_pPlayerInfo && !deathSeq && (m_pCurrentEntity->curstate.sequence < ANIM_FIRST_EMOTION_SEQUENCE || m_pCurrentEntity->curstate.sequence > ANIM_LAST_EMOTION_SEQUENCE) && m_pCurrentEntity->curstate.sequence != ANIM_SWIM_1 && m_pCurrentEntity->curstate.sequence != ANIM_SWIM_2)
	{
		int copy = 1;

		if (m_pPlayerInfo->gaitsequence >= m_pStudioHeader->numseq)
			m_pPlayerInfo->gaitsequence = 0;

		pseqdesc = (mstudioseqdesc_t *)((byte *)m_pStudioHeader + m_pStudioHeader->seqindex ) + m_pPlayerInfo->gaitsequence;

		panim = StudioGetAnim(m_pRenderModel, pseqdesc);
		StudioCalcRotations(pos2, q2, pseqdesc, panim, m_pPlayerInfo->gaitframe);

		// KICK: no run / walk legs while kicking (also when the player keeps moving):
		// the legs take the standing idle pose, so only the kick motion is seen
		bool kickCrouch = false;
		float kickW = Emote_KickLegWeight(m_pCurrentEntity->index, &kickCrouch);

		if (kickW > 0.0f)
		{
			const char *want = kickCrouch ? "crouch_idle" : "idle1";
			mstudioseqdesc_t *pidle = NULL;
			mstudioseqdesc_t *pall = (mstudioseqdesc_t *)((byte *)m_pStudioHeader + m_pStudioHeader->seqindex);

			for (i = 0; i < m_pStudioHeader->numseq; i++)
			{
				if (Emote_NameEq(pall[i].label, want))
				{
					pidle = &pall[i];
					break;
				}
			}

			if (pidle && pidle != pseqdesc)
			{
				StudioCalcRotations(pos3, q3, pidle, StudioGetAnim(m_pRenderModel, pidle), 0);
				StudioSlerpBones(q2, pos2, q3, pos3, kickW);
			}
		}

		for (i = 0; i < m_pStudioHeader->numbones; i++)
		{
			if (!strcmp(pbones[i].name, "Bip01 Spine"))
				copy = 0;
			else if (!strcmp(pbones[pbones[i].parent].name, "Bip01 Pelvis"))
				copy = 1;

			if (copy)
			{
				memcpy(pos[i], pos2[i], sizeof(pos[i]));
				memcpy(q[i], q2[i], sizeof(q[i]));
			}
		}

		// SLIDE: run + duck = slide, the legs / hips take the slide pose
		StudioSlidePose(m_pCurrentEntity->index, pos, q);
	}

	// emote from the animation model (models/player/emotes.mdl)
	StudioEmoteExternal(m_pCurrentEntity->index, pos, q);

	// PRONE: lying / crawling body
	const bool prone = m_pPlayerInfo && StudioPronePose(m_pCurrentEntity->index, pos, q);

	for (i = 0; i < m_pStudioHeader->numbones; i++)
	{
		QuaternionMatrix(q[i], bonematrix);

		bonematrix[0][3] = pos[i][0];
		bonematrix[1][3] = pos[i][1];
		bonematrix[2][3] = pos[i][2];

		if (pbones[i].parent == -1)
		{
			if (IEngineStudio.IsHardware())
			{
				ConcatTransforms((*m_protationmatrix), bonematrix, (*m_pbonetransform)[i]);
				MatrixCopy((*m_pbonetransform)[i], (*m_plighttransform)[i]);
			}
			else
			{
				ConcatTransforms((*m_paliastransform), bonematrix, (*m_pbonetransform)[i]);
				ConcatTransforms((*m_protationmatrix), bonematrix, (*m_plighttransform)[i]);
			}

			StudioFxTransform(m_pCurrentEntity, (*m_pbonetransform)[i]);
		}
		else
		{
			ConcatTransforms((*m_pbonetransform)[pbones[i].parent], bonematrix, (*m_pbonetransform)[i]);
			ConcatTransforms((*m_plighttransform)[pbones[i].parent], bonematrix, (*m_plighttransform)[i]);
		}
	}

	// PRONE: the lying body follows the slope of the floor
	if (prone)
	{
		StudioProneTilt(m_pCurrentEntity->index);
		return;
	}

	// built-in emote motion (kick / dance / slide) when there is no animation model
	StudioEmoteProcedural(m_pCurrentEntity->index);
}

void CGameStudioModelRenderer::StudioEstimateGait(entity_state_t *pplayer)
{
	float dt;
	vec3_t est_velocity;

	dt = (m_clTime - m_clOldTime);
	dt = max(0.0, dt);
	dt = min(1.0, dt);

	if (dt == 0 || m_pPlayerInfo->renderframe == m_nFrameCount)
	{
		m_flGaitMovement = 0;
		return;
	}

	if (m_fGaitEstimation)
	{
		VectorSubtract(m_pCurrentEntity->origin, m_pPlayerInfo->prevgaitorigin, est_velocity);
		VectorCopy(m_pCurrentEntity->origin, m_pPlayerInfo->prevgaitorigin);
		m_flGaitMovement = est_velocity.Length();

		if (dt <= 0 || m_flGaitMovement / dt < 5)
		{
			m_flGaitMovement = 0;
			est_velocity[0] = 0;
			est_velocity[1] = 0;
		}
	}
	else
	{
		VectorCopy(pplayer->velocity, est_velocity);
		m_flGaitMovement = est_velocity.Length() * dt;
	}

	if (est_velocity[1] == 0 && est_velocity[0] == 0)
	{
		float flYawDiff = m_pCurrentEntity->angles[YAW] - m_pPlayerInfo->gaityaw;
		flYawDiff = flYawDiff - (int)(flYawDiff / 360) * 360;

		if (flYawDiff > 180)
			flYawDiff -= 360;

		if (flYawDiff < -180)
			flYawDiff += 360;

		if (dt < 0.25)
			flYawDiff *= dt * 4;
		else
			flYawDiff *= dt;

		m_pPlayerInfo->gaityaw += flYawDiff;
		m_pPlayerInfo->gaityaw = m_pPlayerInfo->gaityaw - (int)(m_pPlayerInfo->gaityaw / 360) * 360;

		m_flGaitMovement = 0;
	}
	else
	{
		m_pPlayerInfo->gaityaw = (atan2(est_velocity[1], est_velocity[0]) * 180 / M_PI);

		if (m_pPlayerInfo->gaityaw > 180)
			m_pPlayerInfo->gaityaw = 180;

		if (m_pPlayerInfo->gaityaw < -180)
			m_pPlayerInfo->gaityaw = -180;
	}
}

void CGameStudioModelRenderer::StudioPlayerBlend(mstudioseqdesc_t *pseqdesc, int *pBlend, float *pPitch)
{
	float range = 45.0;

	*pBlend = (*pPitch * 3);

	if (*pBlend <= -range)
		*pBlend = 255;
	else if (*pBlend >= range)
		*pBlend = 0;
	else
		*pBlend = 255 * (range - *pBlend) / (2 * range);

	*pPitch = 0;
}

void CGameStudioModelRenderer::CalculatePitchBlend(entity_state_t *pplayer)
{
	mstudioseqdesc_t *pseqdesc;
	int iBlend;

	pseqdesc = (mstudioseqdesc_t *)((byte *)m_pStudioHeader + m_pStudioHeader->seqindex) + m_pCurrentEntity->curstate.sequence;

	StudioPlayerBlend(pseqdesc, &iBlend, &m_pCurrentEntity->angles[PITCH]);

	m_pCurrentEntity->latched.prevangles[PITCH] = m_pCurrentEntity->angles[PITCH];
	m_pCurrentEntity->curstate.blending[1] = iBlend;
	m_pCurrentEntity->latched.prevblending[1] = m_pCurrentEntity->curstate.blending[1];
	m_pCurrentEntity->latched.prevseqblending[1] = m_pCurrentEntity->curstate.blending[1];
}

void CGameStudioModelRenderer::CalculateYawBlend(entity_state_t *pplayer)
{
	float flYaw;
	const float lookYaw = m_pCurrentEntity->angles[YAW]; // PRONE

	StudioEstimateGait(pplayer);

	flYaw = m_pCurrentEntity->angles[YAW] - m_pPlayerInfo->gaityaw;
	flYaw = fmod(flYaw, 360.0f);

	if (flYaw < -180)
		flYaw = flYaw + 360;
	else if (flYaw > 180)
		flYaw = flYaw - 360;

	float maxyaw = 120.0;

	if (flYaw > maxyaw)
	{
		m_pPlayerInfo->gaityaw = m_pPlayerInfo->gaityaw - 180;
		m_flGaitMovement = -m_flGaitMovement;
		flYaw = flYaw - 180;
	}
	else if (flYaw < -maxyaw)
	{
		m_pPlayerInfo->gaityaw = m_pPlayerInfo->gaityaw + 180;
		m_flGaitMovement = -m_flGaitMovement;
		flYaw = flYaw + 180;
	}

	float blend_yaw = (flYaw / 90.0) * 128.0 + 127.0;

	blend_yaw = 255.0 - bound( 0.0, blend_yaw, 255.0 );

	m_pCurrentEntity->curstate.blending[0] = (int)(blend_yaw);
	m_pCurrentEntity->latched.prevblending[0] = m_pCurrentEntity->curstate.blending[0];
	m_pCurrentEntity->latched.prevseqblending[0] = m_pCurrentEntity->curstate.blending[0];

	m_pCurrentEntity->angles[YAW] = Prone_Yaw(m_pCurrentEntity->index, lookYaw, m_pPlayerInfo->gaityaw); // PRONE

	if (m_pCurrentEntity->angles[YAW] < -0)
		m_pCurrentEntity->angles[YAW] += 360;

	m_pCurrentEntity->latched.prevangles[YAW] = m_pCurrentEntity->angles[YAW];
}

void CGameStudioModelRenderer::StudioProcessGait(entity_state_t *pplayer)
{
	mstudioseqdesc_t *pseqdesc;

	CalculateYawBlend(pplayer);
	CalculatePitchBlend(pplayer);


	pseqdesc = (mstudioseqdesc_t *)((byte *)m_pStudioHeader + m_pStudioHeader->seqindex) + pplayer->gaitsequence;

	if (pseqdesc->linearmovement[0] > 0)
		m_pPlayerInfo->gaitframe += (m_flGaitMovement / pseqdesc->linearmovement[0]) * pseqdesc->numframes;
	else
	{
		float dt = bound( 0.0, (m_clTime - m_clOldTime), 1.0 );
		m_pPlayerInfo->gaitframe += pseqdesc->fps * dt * m_pCurrentEntity->curstate.framerate;
	}

	m_pPlayerInfo->gaitframe = m_pPlayerInfo->gaitframe - (int)(m_pPlayerInfo->gaitframe / pseqdesc->numframes) * pseqdesc->numframes;

	if (m_pPlayerInfo->gaitframe < 0)
		m_pPlayerInfo->gaitframe += pseqdesc->numframes;
}

void CGameStudioModelRenderer::SavePlayerState(entity_state_t *pplayer)
{
	client_anim_state_t *st;
	cl_entity_t *ent = IEngineStudio.GetCurrentEntity();

	if (!ent)
		return;

	st = &g_state;

	st->angles = ent->curstate.angles;
	st->origin = ent->curstate.origin;

	st->realangles = ent->angles;

	st->sequence = ent->curstate.sequence;
	st->gaitsequence = pplayer->gaitsequence;
	st->animtime = ent->curstate.animtime;
	st->frame = ent->curstate.frame;
	st->framerate = ent->curstate.framerate;

	memcpy(st->blending, ent->curstate.blending, 2);
	memcpy(st->controller, ent->curstate.controller, 4);

	st->lv = ent->latched;
}

void GetSequenceInfo(void *pmodel, client_anim_state_t *pev, float *pflFrameRate, float *pflGroundSpeed)
{
	studiohdr_t *pstudiohdr;
	pstudiohdr = (studiohdr_t *)pmodel;

	if (!pstudiohdr)
		return;

	mstudioseqdesc_t *pseqdesc;

	if (pev->sequence >= pstudiohdr->numseq)
	{
		*pflFrameRate = 0.0;
		*pflGroundSpeed = 0.0;
		return;
	}

	pseqdesc = (mstudioseqdesc_t *)((byte *)pstudiohdr + pstudiohdr->seqindex) + (int)pev->sequence;

	if (pseqdesc->numframes > 1)
	{
		*pflFrameRate = 256 * pseqdesc->fps / (pseqdesc->numframes - 1);
		*pflGroundSpeed = sqrt(pseqdesc->linearmovement[0] * pseqdesc->linearmovement[0] + pseqdesc->linearmovement[1] * pseqdesc->linearmovement[1] + pseqdesc->linearmovement[2] * pseqdesc->linearmovement[2]);
		*pflGroundSpeed = *pflGroundSpeed * pseqdesc->fps / (pseqdesc->numframes - 1);
	}
	else
	{
		*pflFrameRate = 256.0;
		*pflGroundSpeed = 0.0;
	}
}

int GetSequenceFlags(void *pmodel, client_anim_state_t *pev)
{
	studiohdr_t *pstudiohdr;
	pstudiohdr = (studiohdr_t *)pmodel;

	if (!pstudiohdr || pev->sequence >= pstudiohdr->numseq)
		return 0;

	mstudioseqdesc_t *pseqdesc;
	pseqdesc = (mstudioseqdesc_t *)((byte *)pstudiohdr + pstudiohdr->seqindex) + (int)pev->sequence;

	return pseqdesc->flags;
}

float StudioFrameAdvance(client_anim_state_t *st, float framerate, float flInterval)
{
	if (flInterval == 0.0)
	{
		flInterval = (gEngfuncs.GetClientTime() - st->animtime);

		if (flInterval <= 0.001)
		{
			st->animtime = gEngfuncs.GetClientTime();
			return 0.0;
		}
	}

	if (!st->animtime)
		flInterval = 0.0;

	st->frame += flInterval * framerate * st->framerate;
	st->animtime = gEngfuncs.GetClientTime();

	if (st->frame < 0.0 || st->frame >= 256.0)
	{
		if (st->m_fSequenceLoops)
			st->frame -= (int)(st->frame / 256.0) * 256.0;
		else
			st->frame = (st->frame < 0.0) ? 0 : 255;

		st->m_fSequenceFinished = TRUE;
	}

	return flInterval;
}

void CGameStudioModelRenderer::SetupClientAnimation(entity_state_t *pplayer)
{
	static double oldtime;
	double curtime, dt;

	client_anim_state_t *st;
	float fr, gs;

	cl_entity_t *ent = IEngineStudio.GetCurrentEntity();

	if (!ent)
		return;

	curtime = gEngfuncs.GetClientTime();
	dt = bound( 0.0, (curtime - oldtime), 1.0 );

	oldtime = curtime;
	st = &g_clientstate;

	st->framerate = 1.0;

	int oldseq = st->sequence;
	CounterStrike_GetSequence(&st->sequence, &st->gaitsequence);
	CounterStrike_GetOrientation((float *)&st->origin, (float *)&st->angles);
	VectorCopy(st->angles, st->realangles);

	if (st->sequence != oldseq)
	{
		st->frame = 0.0;
		st->lv.prevsequence = oldseq;
		st->lv.sequencetime = st->animtime;

		memcpy(st->lv.prevseqblending, st->blending, 2);
		memcpy(st->lv.prevcontroller, st->controller, 4);
	}

	void *pmodel = (studiohdr_t *)IEngineStudio.Mod_Extradata(ent->model);

	if( !pmodel )
		return;


	GetSequenceInfo(pmodel, st, &fr, &gs);
	st->m_fSequenceLoops = ((GetSequenceFlags(pmodel, st) & STUDIO_LOOPING) != 0);
	StudioFrameAdvance(st, fr, dt);

	ent->angles = st->realangles;

	ent->curstate.angles = st->angles;
	ent->curstate.origin = st->origin;

	ent->curstate.sequence = st->sequence;
	pplayer->gaitsequence = st->gaitsequence;
	ent->curstate.animtime = st->animtime;
	ent->curstate.frame = st->frame;
	ent->curstate.framerate = st->framerate;

	memcpy(ent->curstate.blending, st->blending, 2);
	memcpy(ent->curstate.controller, st->controller, 4);

	ent->latched = st->lv;
}

void CGameStudioModelRenderer::RestorePlayerState(entity_state_t *pplayer)
{
	client_anim_state_t *st;
	cl_entity_t *ent = IEngineStudio.GetCurrentEntity();

	if (!ent)
		return;

	st = &g_clientstate;

	st->angles = ent->curstate.angles;
	st->origin = ent->curstate.origin;

	st->realangles = ent->angles;

	st->sequence = ent->curstate.sequence;
	st->gaitsequence = pplayer->gaitsequence;
	st->animtime = ent->curstate.animtime;
	st->frame = ent->curstate.frame;
	st->framerate = ent->curstate.framerate;

	memcpy(st->blending, ent->curstate.blending, 2);
	memcpy(st->controller, ent->curstate.controller, 4);

	st->lv = ent->latched;

	st = &g_state;

	ent->angles = st->realangles;

	ent->curstate.angles = st->angles;
	ent->curstate.origin = st->origin;

	ent->curstate.sequence = st->sequence;
	pplayer->gaitsequence = st->gaitsequence;
	ent->curstate.animtime = st->animtime;
	ent->curstate.frame = st->frame;
	ent->curstate.framerate = st->framerate;

	memcpy(ent->curstate.blending, st->blending, 2);
	memcpy(ent->curstate.controller, st->controller, 4);

	ent->latched = st->lv;
}

cl_entity_t *Portal2_SelfEntity(void); // PORTAL2 (portal2.cpp)

int CGameStudioModelRenderer::StudioDrawPlayer(int flags, entity_state_t *pplayer)
{
	int iret = 0;
	bool isLocalPlayer = false;

	// PORTAL2: the copy of the local player (view through a wall portal) is drawn as the local
	// player itself, exactly like in third person (slide / kick / emotes / giant included)
	cl_entity_t *p2self = Portal2_SelfEntity();
	const bool p2 = p2self && !m_pForcedEntity && IEngineStudio.GetCurrentEntity() == p2self;

	if (p2)
		m_pForcedEntity = gEngfuncs.GetLocalPlayer();

	m_pplayer = pplayer;

	if (m_bLocal && (m_pForcedEntity ? m_pForcedEntity : IEngineStudio.GetCurrentEntity()) == gEngfuncs.GetLocalPlayer())
		isLocalPlayer = true;

	if (isLocalPlayer)
	{
		SavePlayerState(pplayer);
		SetupClientAnimation(pplayer);
	}

	iret = _StudioDrawPlayer(flags, pplayer);

	if (isLocalPlayer)
		RestorePlayerState(pplayer);

	if( m_pCvarShadows->value >= 2.0f )
	{
		StudioDrawPlanarShadow( pplayer );
	}
	else if( m_pCvarShadows->value != 0.0f )
	{
		Vector chestpos;

		for( int i = 0; i < m_nCachedBones; i++ )
		{
			if( !strcmp(m_nCachedBoneNames[i], "Bip01 Spine3") )
			{
				chestpos.x = m_rgCachedBoneTransform[i][0][3];
				chestpos.y = m_rgCachedBoneTransform[i][1][3];
				chestpos.z = m_rgCachedBoneTransform[i][2][3];
				StudioDrawShadow(chestpos, 20.0f);
				break;
			}
		}
	}

	m_pplayer = NULL;

	if (p2)
		m_pForcedEntity = NULL; // PORTAL2

	return iret;
}

model_t *StudioPlayerWeaponModel( entity_state_t *pplayer ); // StudioModelRenderer.cpp, own knife skin

bool WeaponHasAttachments(entity_state_t *pplayer)
{
	studiohdr_t *modelheader = NULL;
	model_t *pweaponmodel;

	if (!pplayer)
		return false;

	pweaponmodel = StudioPlayerWeaponModel(pplayer);
	modelheader = (studiohdr_t *)IEngineStudio.Mod_Extradata(pweaponmodel);

	if( !modelheader )
		return false;

	return (modelheader->numattachments != 0);
}

// ============================================================================================
// [zanim] SEQUENCE NUMBERS OF THE SERVER -> SEQUENCES OF THE DRAWN MODEL
// Zombie Plague only changes the "model" key of the player, so the server still picks the
// animation NUMBER from the CS model it knows (death1 = 101 ...). The zombie models have more
// sequences in another order: number 101 is a standing shield pose there, so zombies died
// standing and the ragdoll (which looks for a death sequence) never started.
// The number is translated through the NAME of the sequence. Models with the same order as
// the server's model are not changed.
// ============================================================================================
static mstudioseqdesc_t *ZAnim_Seq(studiohdr_t *hdr, int seq)
{
	if (!hdr || seq < 0 || seq >= hdr->numseq)
		return NULL;

	return (mstudioseqdesc_t *)((byte *)hdr + hdr->seqindex) + seq;
}

static bool ZAnim_SameName(const char *a, const char *b)
{
	for (int i = 0; i < 32; i++)
	{
		const char ca = (a[i] >= 'A' && a[i] <= 'Z') ? a[i] + 32 : a[i];
		const char cb = (b[i] >= 'A' && b[i] <= 'Z') ? b[i] + 32 : b[i];

		if (ca != cb)
			return false;

		if (!ca)
			return true;
	}

	return true;
}

static int ZAnim_Find(studiohdr_t *hdr, const char *name)
{
	for (int i = 0; i < hdr->numseq; i++)
		if (ZAnim_SameName(ZAnim_Seq(hdr, i)->label, name))
			return i;

	return -1;
}

static int ZAnim_Translate(studiohdr_t *from, studiohdr_t *to, int seq)
{
	mstudioseqdesc_t *src = ZAnim_Seq(from, seq);

	if (!src || !to || from == to)
		return seq;

	mstudioseqdesc_t *dst = ZAnim_Seq(to, seq);

	if (dst && ZAnim_SameName(src->label, dst->label))
		return seq; // same place in both models

	int found = ZAnim_Find(to, src->label);

	// the model does not have it: the nearest one (a zombie only holds its claws)
	if (found < 0 && !strncmp(src->label, "crouch_", 7))
		found = ZAnim_Find(to, "crouch_aim_knife");

	if (found < 0 && !strncmp(src->label, "ref_", 4))
		found = ZAnim_Find(to, "ref_aim_knife");

	return found >= 0 ? found : seq;
}

static studiohdr_t *ZAnim_Header(model_t *mod)
{
	if (!mod || mod->type != mod_studio)
		return NULL;

	return (studiohdr_t *)IEngineStudio.Mod_Extradata(mod);
}

// the model whose numbers the server uses for this player (its networked model index)
static studiohdr_t *ZAnim_ServerHeader(cl_entity_t *ent)
{
	model_t *mod = ent ? ent->model : NULL;

	if (mod && !strncmp(mod->name, "models/player/", 14))
		return ZAnim_Header(mod);

	// not known (any more): all CS player models have the same order
	const int idx = gEngfuncs.pEventAPI->EV_FindModelIndex("models/player/urban/urban.mdl");

	return idx > 0 ? ZAnim_Header(gEngfuncs.hudGetModelByIndex(idx)) : NULL;
}

// the body that is left on the ground (ClCorpse message, health.cpp)
int ZAnim_CorpseSequence(int player, const char *modelname, int seq)
{
	const int idx = gEngfuncs.pEventAPI->EV_FindModelIndex(modelname);

	if (idx <= 0)
		return seq;

	return ZAnim_Translate(ZAnim_ServerHeader(gEngfuncs.GetEntityByIndex(player)),
		ZAnim_Header(gEngfuncs.hudGetModelByIndex(idx)), seq);
}

// The translated numbers are only used while the player is drawn. The numbers of the server
// are put back afterwards, or they would be translated again in the next frame.
struct ZAnimScope
{
	cl_entity_t *ent;
	entity_state_t *pl;
	bool on;
	int seq, gait, prev, plseq, plgait;

	ZAnimScope(cl_entity_t *e, entity_state_t *p, studiohdr_t *hdr) : ent(e), pl(p), on(false)
	{
		studiohdr_t *from = ZAnim_ServerHeader(e);

		if (!e || !from || !hdr || from == hdr)
			return;

		on = true;
		seq = e->curstate.sequence;
		gait = e->curstate.gaitsequence;
		prev = e->latched.prevsequence;
		plseq = p->sequence;
		plgait = p->gaitsequence;

		e->curstate.sequence = ZAnim_Translate(from, hdr, seq);
		e->curstate.gaitsequence = ZAnim_Translate(from, hdr, gait);
		e->latched.prevsequence = ZAnim_Translate(from, hdr, prev);
		p->sequence = ZAnim_Translate(from, hdr, plseq);
		p->gaitsequence = ZAnim_Translate(from, hdr, plgait);
	}

	~ZAnimScope()
	{
		if (!on)
			return;

		ent->curstate.sequence = seq;
		ent->curstate.gaitsequence = gait;
		ent->latched.prevsequence = prev;
		pl->sequence = plseq;
		pl->gaitsequence = plgait;
	}
};

int CGameStudioModelRenderer::_StudioDrawPlayer(int flags, entity_state_t *pplayer)
{
	m_pCurrentEntity = m_pForcedEntity ? m_pForcedEntity : IEngineStudio.GetCurrentEntity();

	IEngineStudio.GetTimes(&m_nFrameCount, &m_clTime, &m_clOldTime);
	IEngineStudio.GetViewInfo(m_vRenderOrigin, m_vUp, m_vRight, m_vNormal);
	IEngineStudio.GetAliasScale(&m_fSoftwareXScale, &m_fSoftwareYScale);

	m_nPlayerIndex = pplayer->number - 1;

	if (m_nPlayerIndex < 0 || m_nPlayerIndex >= gEngfuncs.GetMaxClients())
		return 0;

	/*m_pRenderModel = IEngineStudio.SetupPlayerModel(m_nPlayerIndex);

	if (m_pRenderModel == NULL)
		return 0;*/

	extra_player_info_t *pExtra = g_PlayerExtraInfo + pplayer->number;

	if( gHUD.cl_minmodels && gHUD.cl_minmodels->value )
	{
		int team = pExtra->teamnumber;
		if( team == TEAM_TERRORIST )
		{
			// set leet if model isn't valid
			int modelIdx = gHUD.cl_min_t && BIsValidTModelIndex(gHUD.cl_min_t->value) ? gHUD.cl_min_t->value : 1;

			m_pRenderModel = gEngfuncs.CL_LoadModel( sPlayerModelFiles[ modelIdx ], NULL );
		}
		else if( team == TEAM_CT )
		{
			if( pExtra->vip )
				m_pRenderModel = gEngfuncs.CL_LoadModel( sPlayerModelFiles[3], NULL );
			else
			{
				// set gign, if model isn't valud
				int modelIdx = gHUD.cl_min_ct && BIsValidCTModelIndex(gHUD.cl_min_ct->value) ? gHUD.cl_min_ct->value : 2;

				m_pRenderModel = gEngfuncs.CL_LoadModel( sPlayerModelFiles[ modelIdx ], NULL );
			}
		}
	}
	else
	{
		m_pRenderModel = IEngineStudio.SetupPlayerModel( m_nPlayerIndex );
	}

	if( !m_pRenderModel )
	{
		return 0;
	}

	m_pStudioHeader = (studiohdr_t *)IEngineStudio.Mod_Extradata(m_pRenderModel);

	if( !m_pStudioHeader )
		return 0;
	StudioCheckExternalTextures(m_pRenderModel, m_pStudioHeader);

	IEngineStudio.StudioSetHeader(m_pStudioHeader);
	IEngineStudio.SetRenderModel(m_pRenderModel);

	// [zanim] until the end of this function: numbers of the drawn model
	ZAnimScope zanim(m_pCurrentEntity, pplayer, m_pStudioHeader);

	if (m_pCurrentEntity->curstate.sequence >= m_pStudioHeader->numseq)
		m_pCurrentEntity->curstate.sequence = 0;

	if (pplayer->sequence >= m_pStudioHeader->numseq)
		pplayer->sequence = 0;

	if (m_pCurrentEntity->curstate.gaitsequence >= m_pStudioHeader->numseq)
		m_pCurrentEntity->curstate.gaitsequence = 0;

	if (pplayer->gaitsequence >= m_pStudioHeader->numseq)
		pplayer->gaitsequence = 0;

	if (pplayer->gaitsequence)
	{
		vec3_t orig_angles(m_pCurrentEntity->angles);
		m_pPlayerInfo = IEngineStudio.PlayerInfo(m_nPlayerIndex);

		StudioProcessGait(pplayer);

		m_pPlayerInfo->gaitsequence = pplayer->gaitsequence;
		m_pPlayerInfo = NULL;

		StudioSetUpTransform(0);
		m_pCurrentEntity->angles = orig_angles;
	}
	else
	{
		m_pCurrentEntity->curstate.controller[0] = 127;
		m_pCurrentEntity->curstate.controller[1] = 127;
		m_pCurrentEntity->curstate.controller[2] = 127;
		m_pCurrentEntity->curstate.controller[3] = 127;
		m_pCurrentEntity->latched.prevcontroller[0] = m_pCurrentEntity->curstate.controller[0];
		m_pCurrentEntity->latched.prevcontroller[1] = m_pCurrentEntity->curstate.controller[1];
		m_pCurrentEntity->latched.prevcontroller[2] = m_pCurrentEntity->curstate.controller[2];
		m_pCurrentEntity->latched.prevcontroller[3] = m_pCurrentEntity->curstate.controller[3];

		m_pPlayerInfo = IEngineStudio.PlayerInfo(m_nPlayerIndex);

		CalculatePitchBlend(pplayer);
		CalculateYawBlend(pplayer);

		m_pPlayerInfo->gaitsequence = 0;
		StudioSetUpTransform(0);
	}

	if (flags & STUDIO_RENDER)
	{
		(*m_pModelsDrawn)++;
		(*m_pStudioModelCount)++;

		if (m_pStudioHeader->numbodyparts == 0)
			return 1;
	}

	m_pPlayerInfo = IEngineStudio.PlayerInfo(m_nPlayerIndex);

	StudioSetupBones();

	// dying: no death animation, the body turns into a ragdoll at once
	if (StudioIsDeathSequence(pplayer->sequence) || Ragdoll_HasPlayer(m_pCurrentEntity, m_clTime))
		StudioRagdoll(pplayer->number);
	else
	{
		StudioRagdollRelease();
		StudioGiantScale(pplayer); // GIANT: cl_giant / cl_giant_scale
	}

	StudioSaveBones();

	m_pPlayerInfo->renderframe = m_nFrameCount;
	m_pPlayerInfo = NULL;

	if (flags & STUDIO_EVENTS && (!(flags & STUDIO_RENDER) || !pplayer->weaponmodel || !WeaponHasAttachments(pplayer)))
	{
		StudioCalcAttachments();
		IEngineStudio.StudioClientEvents();

		if (m_pCurrentEntity->index > 0)
		{
			cl_entity_t *ent = gEngfuncs.GetEntityByIndex(m_pCurrentEntity->index);
			memcpy(ent->attachment, m_pCurrentEntity->attachment, sizeof(vec3_t) * 4);
		}
	}

	if (flags & STUDIO_RENDER)
	{
		alight_t lighting;
		vec3_t dir;

		lighting.plightvec = dir;

		IEngineStudio.StudioDynamicLight(m_pCurrentEntity, &lighting);
		IEngineStudio.StudioEntityLight(&lighting);
		IEngineStudio.StudioSetupLighting(&lighting);

		m_pPlayerInfo = IEngineStudio.PlayerInfo(m_nPlayerIndex);
		m_nTopColor = m_pPlayerInfo->topcolor;

		if (m_nTopColor < 0)
			m_nTopColor = 0;

		if (m_nTopColor > 360)
			m_nTopColor = 360;

		m_nBottomColor = m_pPlayerInfo->bottomcolor;

		if (m_nBottomColor < 0)
			m_nBottomColor = 0;

		if (m_nBottomColor > 360)
			m_nBottomColor = 360;

		IEngineStudio.StudioSetRemapColors(m_nTopColor, m_nBottomColor);

		StudioRenderModel(dir);
		m_pPlayerInfo = NULL;

		if (pplayer->weaponmodel && !Emote_HideWeapon(pplayer->number))
		{
			studiohdr_t *saveheader = m_pStudioHeader;
			cl_entity_t saveent = *m_pCurrentEntity;

			model_t *pweaponmodel = StudioPlayerWeaponModel(pplayer);

			m_pStudioHeader = (studiohdr_t *)IEngineStudio.Mod_Extradata(pweaponmodel);
			if( !m_pStudioHeader )
				return 0;
			StudioCheckExternalTextures(pweaponmodel, m_pStudioHeader);

			IEngineStudio.StudioSetHeader(m_pStudioHeader);

			StudioMergeBones(pweaponmodel);

			IEngineStudio.StudioSetupLighting(&lighting);

			StudioRenderModel(dir);

			StudioCalcAttachments();

			if (m_pCurrentEntity->index > 0)
				memcpy(saveent.attachment, m_pCurrentEntity->attachment, sizeof(vec3_t) * m_pStudioHeader->numattachments);

			*m_pCurrentEntity = saveent;
			m_pStudioHeader = saveheader;
			IEngineStudio.StudioSetHeader(m_pStudioHeader);

			if (flags & STUDIO_EVENTS)
				IEngineStudio.StudioClientEvents();
		}
	}

	return 1;
}


// ============================================================================================
// GIANT MODE: scale the final bone matrices around the feet (see Giant_* in view.cpp).
// Only m_pbonetransform is scaled, m_plighttransform stays a pure rotation so lighting is
// unchanged. The weapon (p_ model) and the shadow follow through the cached bones.
// ============================================================================================
float Giant_PlayerScale(int entindex, bool local);
float Giant_FeetOffset(int ducked);

void CGameStudioModelRenderer::StudioGiantScale(entity_state_t *pplayer)
{
	cl_entity_t *localPlayer = gEngfuncs.GetLocalPlayer();
	const bool local = localPlayer && localPlayer->index == pplayer->number;
	const float s = Giant_PlayerScale(pplayer->number, local);

	if (fabs(s - 1.0f) < 0.001f)
		return;

	int ducked;

	if (local)
		ducked = (g_iPlayerFlags & FL_DUCKING) ? 1 : 0;
	else
		ducked = (m_pCurrentEntity->curstate.usehull == 1) ? 1 : 0;

	// pivot = point under the feet
	float pivot[3] =
	{
		(*m_protationmatrix)[0][3],
		(*m_protationmatrix)[1][3],
		(*m_protationmatrix)[2][3] - Giant_FeetOffset(ducked)
	};

	for (int i = 0; i < m_pStudioHeader->numbones; i++)
	{
		float (*m)[4] = (*m_pbonetransform)[i];

		for (int r = 0; r < 3; r++)
		{
			m[r][0] *= s;
			m[r][1] *= s;
			m[r][2] *= s;
			m[r][3] = pivot[r] + (m[r][3] - pivot[r]) * s;
		}
	}
}

void CGameStudioModelRenderer::StudioFxTransform(cl_entity_t *ent, float transform[3][4])
{
	switch (ent->curstate.renderfx)
	{
	case kRenderFxDistort:
	case kRenderFxHologram:
	{
		if (Com_RandomLong(0, 49) == 0)
		{
			int axis = Com_RandomLong(0, 1);

			if (axis == 1)
				axis = 2;

			VectorScale( transform[axis], gEngfuncs.pfnRandomFloat( 1, 1.484 ), transform[axis] );
		}
		else if (Com_RandomLong(0, 49) == 0)
		{
			float offset;

			offset = gEngfuncs.pfnRandomFloat(-10, 10);
			transform[Com_RandomLong(0, 2)][3] += offset;
		}

		break;
	}

	case kRenderFxExplode:
	{
		if (iRenderStateChanged)
		{
			g_flStartScaleTime = m_clTime;
			iRenderStateChanged = FALSE;
		}

		float flTimeDelta = m_clTime - g_flStartScaleTime;

		if (flTimeDelta > 0)
		{
			float flScale = 0.001;

			if (flTimeDelta <= 2.0)
				flScale = 1.0 - (flTimeDelta / 2.0);

			for (int i = 0; i < 3; i++)
			{
				for (int j = 0; j < 3; j++)
					transform[i][j] *= flScale;
			}
		}

		break;
	}
	}
}

// ============================================================================================
// EMOTES: kick / dance / slide ... played on the player model, client side.
//
//   emote <name>     play an emote on yourself (same name again = stop)
//   emote_stop       stop the current emote
//   emote_list       list the emotes that can be played
//   emote_kick, emote_dance, emote_slide   shortcuts (for touch buttons / binds)
//
// Where the motion comes from (first match wins):
//   1. an animation model, cl_emote_model (default models/player/emotes.mdl): any player model
//      with the CS 1.6 skeleton (Bip01 ...). A sequence named like the emote ("kick", "dance",
//      "slide", or "emote_kick" ...) is played on the player, bones matched BY NAME, so the
//      player .mdl files are not changed. Every other sequence in that file can be played too:
//      "emote <sequence name>". A looping sequence loops until emote_stop.
//   2. built-in procedural motion (no file needed): kick, dance, slide. It turns bones of the
//      current pose in code, so it is rougher than a real animation.
//
//   cl_emote_camera     1 = third person camera while an emote plays (also in multiplayer)
//   cl_emote_cam_yaw    camera angle around the player, 180 = in front (default 180)
//   cl_emote_cam_dist   camera distance (default 90)
//   cl_emote_hideweapon 0 never, 1 only for looping emotes such as dance (default), 2 always
//   cl_emote_fade       blend in/out time in seconds (default 0.15)
//
// NOTE: client side only. Other players see it only if the server sends it to them, and a kick
// does no damage / a slide does not move you faster: that needs server code (ReGameDLL).
// ============================================================================================

enum { EMO_KICK = 0, EMO_DANCE, EMO_SLIDE, EMO_SHOVE, EMO_BUILTIN_COUNT };

struct emote_builtin_t
{
	const char *name;
	const char *alias;	// Vietnamese name
	float duration;		// seconds (one cycle for a looping emote)
	bool loop;
	bool hideWeapon;
};

static const emote_builtin_t s_emoBuiltin[EMO_BUILTIN_COUNT] =
{
	{ "kick",  "da",    1.0f, false, false },
	{ "dance", "mua",   1.6f, true,  true  },
	{ "slide", "truot", 1.1f, false, false },
	{ "shove", "vay",   0.6f, false, false },	// SHOVE: gun bash (third person)
};

struct emote_state_t
{
	bool active;
	bool stopping;
	int builtin;		// EMO_* or -1 = a sequence of the emote model
	int extSeq;
	bool loop;
	bool hideWeapon;
	float start;
	float duration;
	float stopTime;
	bool noCam;	// KICK: started by the kick skill, no emote camera
	char name[32];
};

static emote_state_t s_emo[MAX_CLIENTS + 1];

static cvar_t *cl_emote_camera, *cl_emote_cam_yaw, *cl_emote_cam_dist;
static cvar_t *cl_emote_hideweapon, *cl_emote_model, *cl_emote_fade;

static char s_emoModelName[128];
static int s_emoModelExists = -1; // -1 unknown, 0 missing, 1 exists
static float s_emoLastTime;

void CAM_EmoteCamera(int on, float yaw, float dist); // in_camera.cpp

static bool Emote_NameEq(const char *a, const char *b)
{
	for (; *a && *b; a++, b++)
	{
		char ca = (*a >= 'A' && *a <= 'Z') ? *a + 32 : *a;
		char cb = (*b >= 'A' && *b <= 'Z') ? *b + 32 : *b;

		if (ca != cb)
			return false;
	}

	return *a == *b;
}

static float Emote_Now(void)
{
	return gEngfuncs.GetClientTime();
}

// the animation model, or NULL when the file does not exist
static studiohdr_t *Emote_Model(model_t **pmod)
{
	const char *name = cl_emote_model ? cl_emote_model->string : "models/player/emotes.mdl";

	if (!name || !name[0])
		return NULL;

	if (strcmp(name, s_emoModelName))
	{
		strncpy(s_emoModelName, name, sizeof(s_emoModelName) - 1);
		s_emoModelName[sizeof(s_emoModelName) - 1] = 0;
		s_emoModelExists = -1;
	}

	if (s_emoModelExists < 0)
	{
		byte *file = (byte *)gEngfuncs.COM_LoadFile(s_emoModelName, 5, NULL);

		s_emoModelExists = file ? 1 : 0;

		if (file)
			gEngfuncs.COM_FreeFile(file);
	}

	if (s_emoModelExists != 1)
		return NULL;

	model_t *mod = gEngfuncs.CL_LoadModel(s_emoModelName, NULL);

	if (!mod)
		return NULL;

	studiohdr_t *hdr = (studiohdr_t *)IEngineStudio.Mod_Extradata(mod);

	if (!hdr || hdr->numbones <= 0 || hdr->numbones > MAXSTUDIOBONES || hdr->numseq <= 0)
		return NULL;

	if (pmod)
		*pmod = mod;

	return hdr;
}

static int Emote_FindSeq(studiohdr_t *hdr, const char *name)
{
	char prefixed[64];
	mstudioseqdesc_t *seq = (mstudioseqdesc_t *)((byte *)hdr + hdr->seqindex);

	snprintf(prefixed, sizeof(prefixed), "emote_%s", name);

	for (int i = 0; i < hdr->numseq; i++)
	{
		if (Emote_NameEq(seq[i].label, name) || Emote_NameEq(seq[i].label, prefixed))
			return i;
	}

	return -1;
}

static int Emote_FindBuiltin(const char *name)
{
	for (int i = 0; i < EMO_BUILTIN_COUNT; i++)
	{
		if (Emote_NameEq(name, s_emoBuiltin[i].name) || Emote_NameEq(name, s_emoBuiltin[i].alias))
			return i;
	}

	return -1;
}

static void Emote_Stop(int player)
{
	if (player < 1 || player > MAX_CLIENTS)
		return;

	emote_state_t &e = s_emo[player];

	if (e.active && !e.stopping)
	{
		e.stopping = true;
		e.stopTime = Emote_Now();
	}
}

// toggle: the same emote again stops it; noCam: no third person camera (kick skill)
static void Emote_StartEx(int player, const char *name, bool toggle, bool noCam)
{
	if (player < 1 || player > MAX_CLIENTS || !name || !name[0])
		return;

	// PRONE: no kick, dance ... while lying
	if (Prone_Phase(player) > 0.0f)
		return;

	emote_state_t &e = s_emo[player];

	// the same emote again stops it (toggle for touch buttons)
	if (toggle && e.active && !e.stopping && Emote_NameEq(e.name, name))
	{
		Emote_Stop(player);
		return;
	}

	emote_state_t n;
	memset(&n, 0, sizeof(n));

	model_t *amod = NULL;
	studiohdr_t *ahdr = Emote_Model(&amod);
	int seq = -1;

	// the Vietnamese names also find the English sequence names
	if (ahdr)
	{
		seq = Emote_FindSeq(ahdr, name);

		int b = Emote_FindBuiltin(name);

		if (seq < 0 && b >= 0)
			seq = Emote_FindSeq(ahdr, s_emoBuiltin[b].name);
	}

	if (seq >= 0)
	{
		mstudioseqdesc_t *sd = (mstudioseqdesc_t *)((byte *)ahdr + ahdr->seqindex) + seq;

		n.builtin = -1;
		n.extSeq = seq;
		n.loop = (sd->flags & STUDIO_LOOPING) != 0;
		n.duration = (sd->numframes > 1 && sd->fps > 0) ? (sd->numframes - 1) / sd->fps : 0.5f;
		// a looping sequence hides the weapon only when it is a dance (a standing pose keeps the gun)
		n.hideWeapon = n.loop && (strstr(sd->label, "dance") || strstr(sd->label, "Dance"));
	}
	else
	{
		int b = Emote_FindBuiltin(name);

		if (b < 0)
		{
			gEngfuncs.Con_Printf("emote: \"%s\" not found (type emote_list)\n", name);
			return;
		}

		n.builtin = b;
		n.extSeq = -1;
		n.loop = s_emoBuiltin[b].loop;
		n.duration = s_emoBuiltin[b].duration;
		n.hideWeapon = s_emoBuiltin[b].hideWeapon;
	}

	if (n.duration < 0.1f)
		n.duration = 0.1f;

	n.active = true;
	n.noCam = noCam;
	n.start = Emote_Now();
	strncpy(n.name, name, sizeof(n.name) - 1);
	e = n;
}

static void Emote_Start(int player, const char *name)
{
	Emote_StartEx(player, name, true, false);
}

// ---- KICK skill ------------------------------------------------------------------------------
//   kick_attack / da_chan   kick (the server does the damage: ReGameDLL patch_kick.py)
// The server answers with the user message "KickAnim" (player index) to everybody, and every
// client plays the kick motion on that player (emotes.mdl "kick" sequence or the built-in one).
static int Emote_LocalIndex(void);

static void Cmd_KickAttack(void)
{
	if (Prone_Phase(Emote_LocalIndex()) > 0.0f) // PRONE: not from the floor
		return;

	gEngfuncs.pfnServerCmd("kick_sv");
}

static int MsgFunc_KickAnim(const char *pszName, int iSize, void *pbuf)
{
	BufferReader reader(pszName, pbuf, iSize);
	int idx = reader.ReadByte();

	if (idx >= 1 && idx <= MAX_CLIENTS)
		Emote_StartEx(idx, "kick", false, true);

	return 1;
}

// ---- SHOVE: gun bash like Left 4 Dead 2 ------------------------------------------------------
//   shove / vay_sung   the weapon in first person swings out butt first; the server does the
//                      damage and the push (ReGameDLL patch_kick.py, "shove_sv")
// The server answers with "ShoveAnim" (player index) to everybody: third person body motion.
#define SHOVE_VIEW_TIME 0.45f
static float s_shoveViewStart = -100.0f;	// first person weapon swing start (client time)
static float s_shoveNext = 0.0f;
static float s_shoveCooldown = 0.7f;	// mp_shove_cooldown, the server sends it in "ShoveAnim"

static int Emote_LocalIndex(void);

static void Shove_StartView(void)
{
	s_shoveViewStart = Emote_Now();
}

static void Cmd_Shove(void)
{
	float now = Emote_Now();

	// client time starts again on a new map
	if (s_shoveNext - now > 5.0f)
		s_shoveNext = 0.0f;

	if (now < s_shoveNext || gHUD.m_Health.m_iHealth <= 0 || g_iUser1 || Prone_Phase(Emote_LocalIndex()) > 0.0f)
		return;

	s_shoveNext = now + s_shoveCooldown; // = mp_shove_cooldown
	Shove_StartView();	// swing at once, the server message comes later
	gEngfuncs.pfnServerCmd("shove_sv");
}

static int MsgFunc_ShoveAnim(const char *pszName, int iSize, void *pbuf)
{
	BufferReader reader(pszName, pbuf, iSize);
	int idx = reader.ReadByte();
	float cd = (iSize >= 2) ? reader.ReadByte() / 20.0f : -1.0f;	// older servers send 1 byte

	if (idx >= 1 && idx <= MAX_CLIENTS)
	{
		Emote_StartEx(idx, "shove", false, true);

		if (idx == Emote_LocalIndex() && cd >= 0.0f)
		{
			s_shoveCooldown = max(0.2f, cd);
			s_shoveNext = Emote_Now() + s_shoveCooldown - 0.1f; // the message comes a little late
		}

		// our own shove started by somebody else (a bind to shove_sv): swing the weapon too
		if (idx == Emote_LocalIndex() && Emote_Now() - s_shoveViewStart > 0.3f)
			Shove_StartView();
	}

	return 1;
}

static float Emote_Key(float u, const float *k, int n);

// ---- HOLD: keep the button pressed = kick / shove again as soon as the cooldown ends --------
// +kick / -kick (+da_chan), +shove / -shove (+vay_sung). The server keeps the cooldown
// (mp_kick_cooldown / mp_shove_cooldown): while held the client asks again every 0.1 s and
// the server answers only when the cooldown is over.
#define HOLD_RETRY 0.1f
static bool s_kickHeld, s_shoveHeld;
static float s_kickRetry;

static void Cmd_KickHoldDown(void)
{
	s_kickHeld = true;
	s_kickRetry = Emote_Now() + HOLD_RETRY;
	Cmd_KickAttack();	// the first kick at once
}

static void Cmd_KickHoldUp(void) { s_kickHeld = false; }

static void Cmd_ShoveHoldDown(void)
{
	s_shoveHeld = true;
	Cmd_Shove();
}

static void Cmd_ShoveHoldUp(void) { s_shoveHeld = false; }

// every frame (Emote_Frame)
static void Hold_Frame(float now)
{
	// dead / spectating: let go
	if (gHUD.m_Health.m_iHealth <= 0 || g_iUser1)
	{
		s_kickHeld = s_shoveHeld = false;
		return;
	}

	if (s_kickHeld)
	{
		if (s_kickRetry - now > 5.0f)	// the clock went back (new map)
			s_kickRetry = now;

		if (now >= s_kickRetry)
		{
			s_kickRetry = now + HOLD_RETRY;
			Cmd_KickAttack();
		}
	}

	if (s_shoveHeld)
		Cmd_Shove();	// it waits for its own cooldown (s_shoveNext)
}

// first person weapon offset while shoving; false = no shove going on
static bool Shove_ViewOffset(float *fwd, float *right, float *up, float *ang)
{
	float t = Emote_Now() - s_shoveViewStart;

	if (t < 0.0f || t > SHOVE_VIEW_TIME)
		return false;

	float u = t / SHOVE_VIEW_TIME;

	// a SHORT sweep from right to left (turned and tilted left, a little down): v_ models only
	// have hands / forearms, a big swing would show where the arms are cut off.
	// cl_shove_view scales the swing (0 = no weapon motion, 1 = default)
	static const float kFwd[]   = { 0.0f, 0, 0.18f, -1, 0.36f, 1.5f, 0.52f, 1.2f, 1.0f, 0 };
	static const float kRight[] = { 0.0f, 0, 0.18f, 2.5f, 0.36f, -3.5f, 0.52f, -3, 1.0f, 0 };
	static const float kUp[]    = { 0.0f, 0, 0.18f, -0.5f, 0.36f, -1.5f, 0.52f, -1.2f, 1.0f, 0 };
	static const float kPitch[] = { 0.0f, 0, 0.18f, -2, 0.36f, 3, 0.52f, 2.5f, 1.0f, 0 };	// + = muzzle up
	static const float kYaw[]   = { 0.0f, 0, 0.18f, -8, 0.36f, 14, 0.52f, 12, 1.0f, 0 };
	static const float kRoll[]  = { 0.0f, 0, 0.18f, 6, 0.36f, -16, 0.52f, -14, 1.0f, 0 };

	static cvar_t *pScale = NULL;

	if (!pScale)
		pScale = CVAR_CREATE("cl_shove_view", "1", FCVAR_ARCHIVE);

	const float k = pScale ? pScale->value : 1.0f;

	if (k <= 0.0f)
		return false;

	*fwd = k * Emote_Key(u, kFwd, 5);
	*right = k * Emote_Key(u, kRight, 5);
	*up = k * Emote_Key(u, kUp, 5);
	ang[0] = k * Emote_Key(u, kPitch, 5);
	ang[1] = k * Emote_Key(u, kYaw, 5);
	ang[2] = k * Emote_Key(u, kRoll, 5);
	return true;
}

// 0..1 how much of the emote is shown; *pT = seconds since it started
static float Emote_Weight(const emote_state_t &e, float now, float *pT)
{
	float fade = cl_emote_fade ? cl_emote_fade->value : 0.15f;
	float t = now - e.start;
	float w;

	if (fade < 0.05f)
		fade = 0.05f;

	if (pT)
		*pT = t;

	if (!e.active || t < 0)
		return 0.0f;

	w = t / fade;

	if (!e.loop)
		w = min(w, (e.duration - t) / fade);

	if (e.stopping)
		w = min(w, 1.0f - (now - e.stopTime) / fade);

	if (w < 0.0f)
		w = 0.0f;
	else if (w > 1.0f)
		w = 1.0f;

	return w;
}

static int Emote_LocalIndex(void)
{
	cl_entity_t *lp = gEngfuncs.GetLocalPlayer();

	return lp ? lp->index : 0;
}

// KICK: 0..1 how much the legs drop the run / walk animation for the standing pose
// (StudioSetupBones). cl_kick_legs_idle 0 = keep the run legs (old behaviour).
float Emote_KickLegWeight(int player, bool *pCrouch)
{
	static cvar_t *pIdle = NULL;

	if (player < 1 || player > MAX_CLIENTS)
		return 0.0f;

	const emote_state_t &e = s_emo[player];

	if (!e.active || e.builtin == EMO_DANCE || e.builtin == EMO_SHOVE || !Emote_NameEq(e.name, "kick"))
		return 0.0f;

	if (!pIdle)
		pIdle = CVAR_CREATE("cl_kick_legs_idle", "1", FCVAR_ARCHIVE);

	if (pIdle && pIdle->value <= 0.0f)
		return 0.0f;

	cl_entity_t *ent = gEngfuncs.GetEntityByIndex(player);

	if (pCrouch)
		*pCrouch = ent && ent->curstate.usehull == 1;

	return Emote_Weight(e, Emote_Now(), NULL);
}

static void Cmd_Emote(void)
{
	if (gEngfuncs.Cmd_Argc() < 2)
	{
		gEngfuncs.Con_Printf("usage: emote <name>   (emote_list shows the names)\n");
		return;
	}

	Emote_Start(Emote_LocalIndex(), gEngfuncs.Cmd_Argv(1));
}

static void Cmd_EmoteStop(void) { Emote_Stop(Emote_LocalIndex()); }
static void Cmd_EmoteKick(void) { Emote_Start(Emote_LocalIndex(), "kick"); }
static void Cmd_EmoteDance(void) { Emote_Start(Emote_LocalIndex(), "dance"); }
static void Cmd_EmoteSlide(void) { Emote_Start(Emote_LocalIndex(), "slide"); }

static void Cmd_EmoteList(void)
{
	studiohdr_t *ahdr = Emote_Model(NULL);

	gEngfuncs.Con_Printf("built-in: kick (da), dance (mua), slide (truot), shove (vay)\n");

	if (!ahdr)
	{
		gEngfuncs.Con_Printf("animation model %s: not found (built-in motion is used)\n", s_emoModelName);
		return;
	}

	mstudioseqdesc_t *seq = (mstudioseqdesc_t *)((byte *)ahdr + ahdr->seqindex);

	gEngfuncs.Con_Printf("%s: %d sequences\n", s_emoModelName, ahdr->numseq);

	for (int i = 0; i < ahdr->numseq; i++)
	{
		gEngfuncs.Con_Printf("  %-24s %3d frames %5.1f fps%s\n", seq[i].label, seq[i].numframes, seq[i].fps,
			(seq[i].flags & STUDIO_LOOPING) ? "  loop" : "");
	}
}

static void Cmd_EmoteReload(void)
{
	s_emoModelExists = -1;
	Cmd_EmoteList();
}

void Portal_Init(void); // PORTAL (portal_skill.cpp)
void Portal_Frame(void);
void Portal_ViewModelAlpha(cl_entity_t *e);
void Portal2_Init(void); // PORTAL2 (portal2.cpp)
void Portal2_ViewModel(cl_entity_t *e);
bool Portal2_InPass(void);
cl_entity_t *Portal2_SelfEntity(void);

static void Prone_Init(void); // PRONE (below)

void Emote_Init(void)
{
	Portal_Init(); // PORTAL
	Portal2_Init(); // PORTAL2

	static bool done = false;

	if (done)
		return;

	done = true;

	cl_emote_camera = CVAR_CREATE("cl_emote_camera", "1", FCVAR_ARCHIVE);
	cl_emote_cam_yaw = CVAR_CREATE("cl_emote_cam_yaw", "180", FCVAR_ARCHIVE);
	cl_emote_cam_dist = CVAR_CREATE("cl_emote_cam_dist", "90", FCVAR_ARCHIVE);
	cl_emote_hideweapon = CVAR_CREATE("cl_emote_hideweapon", "1", FCVAR_ARCHIVE);
	cl_emote_model = CVAR_CREATE("cl_emote_model", "models/player/emotes.mdl", FCVAR_ARCHIVE);
	cl_emote_fade = CVAR_CREATE("cl_emote_fade", "0.15", FCVAR_ARCHIVE);

	gEngfuncs.pfnAddCommand("emote", Cmd_Emote);
	gEngfuncs.pfnAddCommand("emote_stop", Cmd_EmoteStop);
	gEngfuncs.pfnAddCommand("emote_list", Cmd_EmoteList);
	gEngfuncs.pfnAddCommand("emote_reload", Cmd_EmoteReload);
	gEngfuncs.pfnAddCommand("emote_kick", Cmd_EmoteKick);
	gEngfuncs.pfnAddCommand("emote_dance", Cmd_EmoteDance);
	gEngfuncs.pfnAddCommand("emote_slide", Cmd_EmoteSlide);
	gEngfuncs.pfnAddCommand("kick_attack", Cmd_KickAttack); // KICK
	gEngfuncs.pfnAddCommand("da_chan", Cmd_KickAttack);
	gEngfuncs.pfnHookUserMsg("KickAnim", MsgFunc_KickAnim);
	gEngfuncs.pfnAddCommand("shove", Cmd_Shove); // SHOVE
	gEngfuncs.pfnAddCommand("vay_sung", Cmd_Shove);
	gEngfuncs.pfnHookUserMsg("ShoveAnim", MsgFunc_ShoveAnim);
	Prone_Init(); // PRONE
	// HOLD: hold the button = kick / shove again and again (touch buttons +kick / +shove)
	gEngfuncs.pfnAddCommand("+kick", Cmd_KickHoldDown);
	gEngfuncs.pfnAddCommand("-kick", Cmd_KickHoldUp);
	gEngfuncs.pfnAddCommand("+da_chan", Cmd_KickHoldDown);
	gEngfuncs.pfnAddCommand("-da_chan", Cmd_KickHoldUp);
	gEngfuncs.pfnAddCommand("+shove", Cmd_ShoveHoldDown);
	gEngfuncs.pfnAddCommand("-shove", Cmd_ShoveHoldUp);
	gEngfuncs.pfnAddCommand("+vay_sung", Cmd_ShoveHoldDown);
	gEngfuncs.pfnAddCommand("-vay_sung", Cmd_ShoveHoldUp);
}

struct emote_bonemap_t
{
	studiohdr_t *player;
	studiohdr_t *anim;
	short map[MAXSTUDIOBONES];
};

static emote_bonemap_t s_emoMaps[8];
static int s_emoMapNext;

static void Slide_Frame(float now); // SLIDE (below)
static void Prone_Frame(float now, bool newmap); // PRONE (below)

// called every frame (from CAM_Think): ends emotes, drives the camera
void Emote_Frame(void)
{
	Portal_Frame(); // PORTAL

	float now = Emote_Now();
	int local = Emote_LocalIndex();

	Hold_Frame(now); // HOLD

	// map change / reconnect: the clock went back
	const bool newmap = now + 1.0f < s_emoLastTime;

	if (newmap)
	{
		memset(s_emo, 0, sizeof(s_emo));
		memset(s_emoMaps, 0, sizeof(s_emoMaps));
		s_emoModelExists = -1;
	}

	s_emoLastTime = now;

	Slide_Frame(now); // SLIDE
	Prone_Frame(now, newmap); // PRONE

	// a dead or spectating local player stops
	if (local >= 1 && local <= MAX_CLIENTS && s_emo[local].active && (gHUD.m_Health.m_iHealth <= 0 || g_iUser1))
		Emote_Stop(local);

	for (int i = 1; i <= MAX_CLIENTS; i++)
	{
		emote_state_t &e = s_emo[i];
		float fade = cl_emote_fade ? max(0.05f, cl_emote_fade->value) : 0.15f;
		float t = now - e.start;

		if (!e.active)
			continue;

		if (t < 0 || (!e.loop && t >= e.duration) || (e.stopping && now - e.stopTime >= fade))
			e.active = false;
	}

	bool camOn = local >= 1 && local <= MAX_CLIENTS && s_emo[local].active && !s_emo[local].noCam && cl_emote_camera && cl_emote_camera->value > 0;

	CAM_EmoteCamera(camOn ? 1 : 0, cl_emote_cam_yaw ? cl_emote_cam_yaw->value : 180.0f, cl_emote_cam_dist ? cl_emote_cam_dist->value : 90.0f);
}

bool Emote_HideWeapon(int player)
{
	if (player < 1 || player > MAX_CLIENTS || !cl_emote_hideweapon)
		return false;

	const emote_state_t &e = s_emo[player];

	if (!e.active || cl_emote_hideweapon->value <= 0)
		return false;

	if (cl_emote_hideweapon->value >= 2)
		return true;

	return e.hideWeapon;
}

static const short *Emote_BoneMap(studiohdr_t *ph, studiohdr_t *ah)
{
	for (int i = 0; i < 8; i++)
	{
		if (s_emoMaps[i].player == ph && s_emoMaps[i].anim == ah)
			return s_emoMaps[i].map;
	}

	emote_bonemap_t &m = s_emoMaps[s_emoMapNext];
	s_emoMapNext = (s_emoMapNext + 1) & 7;

	mstudiobone_t *pb = (mstudiobone_t *)((byte *)ph + ph->boneindex);
	mstudiobone_t *ab = (mstudiobone_t *)((byte *)ah + ah->boneindex);

	m.player = ph;
	m.anim = ah;

	for (int i = 0; i < ph->numbones && i < MAXSTUDIOBONES; i++)
	{
		m.map[i] = -1;

		for (int j = 0; j < ah->numbones; j++)
		{
			if (Emote_NameEq(pb[i].name, ab[j].name))
			{
				m.map[i] = j;
				break;
			}
		}
	}

	return m.map;
}

// emote from the animation model: replaces the local bone pose (pos/q) before the matrices
bool CGameStudioModelRenderer::StudioEmoteExternal(int player, float pos[][3], vec4_t *q)
{
	if (player < 1 || player > MAX_CLIENTS)
		return false;

	emote_state_t &e = s_emo[player];

	if (!e.active || e.builtin >= 0)
		return false;

	float t;
	float w = Emote_Weight(e, m_clTime, &t);

	if (w <= 0.0f)
		return false;

	model_t *amod = NULL;
	studiohdr_t *ahdr = Emote_Model(&amod);

	if (!ahdr || e.extSeq < 0 || e.extSeq >= ahdr->numseq)
		return false;

	mstudioseqdesc_t *sd = (mstudioseqdesc_t *)((byte *)ahdr + ahdr->seqindex) + e.extSeq;
	float f = 0.0f;

	if (sd->numframes > 1)
	{
		f = t * sd->fps;

		if (e.loop)
			f = fmod(f, (float)(sd->numframes - 1));
		else if (f > sd->numframes - 1.001f)
			f = sd->numframes - 1.001f;

		if (f < 0.0f)
			f = 0.0f;
	}

	static float apos[MAXSTUDIOBONES][3];
	static vec4_t aq[MAXSTUDIOBONES];
	static float epos[MAXSTUDIOBONES][3];
	static vec4_t eq[MAXSTUDIOBONES];

	studiohdr_t *playerHdr = m_pStudioHeader;
	model_t *playerMod = m_pRenderModel;

	// StudioCalcRotations / StudioGetAnim work on m_pStudioHeader / m_pRenderModel
	m_pStudioHeader = ahdr;
	m_pRenderModel = amod;
	mstudioanim_t *panim = StudioGetAnim(amod, sd);
	StudioCalcRotations(apos, aq, sd, panim, f);
	m_pStudioHeader = playerHdr;
	m_pRenderModel = playerMod;

	const short *map = Emote_BoneMap(playerHdr, ahdr);
	mstudiobone_t *pb = (mstudiobone_t *)((byte *)playerHdr + playerHdr->boneindex);

	for (int i = 0; i < playerHdr->numbones; i++)
	{
		int j = map[i];

		if (j < 0)
		{
			VectorCopy(pos[i], epos[i]);
			memcpy(eq[i], q[i], sizeof(vec4_t));
			continue;
		}

		memcpy(eq[i], aq[j], sizeof(vec4_t));

		// root bone: take the animated position (crouch, slide down ...); other bones keep the
		// player model's own lengths, so a different body size still fits
		if (pb[i].parent == -1)
		{
			VectorCopy(apos[j], epos[i]);
		}
		else
		{
			VectorCopy(pos[i], epos[i]);
		}
	}

	StudioSlerpBones(q, pos, eq, epos, w);
	return true;
}

static int Emote_Bone(studiohdr_t *hdr, const char *name)
{
	mstudiobone_t *pb = (mstudiobone_t *)((byte *)hdr + hdr->boneindex);

	for (int i = 0; i < hdr->numbones; i++)
	{
		if (Emote_NameEq(pb[i].name, name))
			return i;
	}

	return -1;
}

// keyframes {time0, value0, time1, value1, ...}, smooth between them
static float Emote_Key(float u, const float *k, int n)
{
	if (u <= k[0])
		return k[1];

	for (int i = 0; i < n - 1; i++)
	{
		float t0 = k[i * 2], t1 = k[i * 2 + 2];

		if (u <= t1)
		{
			float s = (t1 > t0) ? (u - t0) / (t1 - t0) : 1.0f;

			s = s * s * (3.0f - 2.0f * s);
			return k[i * 2 + 1] + (k[i * 2 + 3] - k[i * 2 + 1]) * s;
		}
	}

	return k[n * 2 - 1];
}

// turn a bone and everything below it, around an axis given in the player's own space
// (x forward, y left, z up), about the bone's current position. Works on the final matrices.
void CGameStudioModelRenderer::StudioEmoteRotate(int bone, const float *axis, float deg)
{
	static bool affected[MAXSTUDIOBONES];

	if (bone < 0 || bone >= m_pStudioHeader->numbones || fabs(deg) < 0.01f)
		return;

	float a[3];

	for (int r = 0; r < 3; r++)
		a[r] = axis[0] * (*m_protationmatrix)[r][0] + axis[1] * (*m_protationmatrix)[r][1] + axis[2] * (*m_protationmatrix)[r][2];

	float len = sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);

	if (len < 0.0001f)
		return;

	a[0] /= len; a[1] /= len; a[2] /= len;

	float rad = deg * (M_PI / 180.0);
	float c = cos(rad), s = sin(rad), C = 1.0f - c;
	float R[3][3] =
	{
		{ a[0] * a[0] * C + c,        a[0] * a[1] * C - a[2] * s, a[0] * a[2] * C + a[1] * s },
		{ a[1] * a[0] * C + a[2] * s, a[1] * a[1] * C + c,        a[1] * a[2] * C - a[0] * s },
		{ a[2] * a[0] * C - a[1] * s, a[2] * a[1] * C + a[0] * s, a[2] * a[2] * C + c        },
	};

	mstudiobone_t *pb = (mstudiobone_t *)((byte *)m_pStudioHeader + m_pStudioHeader->boneindex);
	float p[3] = { (*m_pbonetransform)[bone][0][3], (*m_pbonetransform)[bone][1][3], (*m_pbonetransform)[bone][2][3] };

	for (int i = 0; i < m_pStudioHeader->numbones; i++)
	{
		if (i < bone)
			affected[i] = false;
		else if (i == bone)
			affected[i] = true;
		else
			affected[i] = pb[i].parent >= 0 && affected[pb[i].parent];

		if (!affected[i])
			continue;

		float (*m)[4] = (*m_pbonetransform)[i];
		float out[3][4];

		for (int r = 0; r < 3; r++)
		{
			for (int k = 0; k < 3; k++)
				out[r][k] = R[r][0] * m[0][k] + R[r][1] * m[1][k] + R[r][2] * m[2][k];

			out[r][3] = R[r][0] * (m[0][3] - p[0]) + R[r][1] * (m[1][3] - p[1]) + R[r][2] * (m[2][3] - p[2]) + p[r];
		}

		memcpy(m, out, sizeof(out));
	}
}

// move the whole body, direction in the player's own space
void CGameStudioModelRenderer::StudioEmoteMove(const float *dir, float dist)
{
	float d[3];

	for (int r = 0; r < 3; r++)
		d[r] = dist * (dir[0] * (*m_protationmatrix)[r][0] + dir[1] * (*m_protationmatrix)[r][1] + dir[2] * (*m_protationmatrix)[r][2]);

	for (int i = 0; i < m_pStudioHeader->numbones; i++)
	{
		(*m_pbonetransform)[i][0][3] += d[0];
		(*m_pbonetransform)[i][1][3] += d[1];
		(*m_pbonetransform)[i][2][3] += d[2];
	}
}

// built-in motion: applied to the final bone matrices
void CGameStudioModelRenderer::StudioEmoteProcedural(int player)
{
	static const float FWD[3] = { 1, 0, 0 };
	static const float LEFT[3] = { 0, 1, 0 };
	static const float UP[3] = { 0, 0, 1 };
	// turning around RIGHT by +deg: a bone pointing up leans back, a bone pointing down swings forward
	static const float RIGHT[3] = { 0, -1, 0 };

	if (player < 1 || player > MAX_CLIENTS || !IEngineStudio.IsHardware())
		return;

	emote_state_t &e = s_emo[player];

	if (!e.active || e.builtin < 0)
		return;

	float t;
	float w = Emote_Weight(e, m_clTime, &t);

	if (w <= 0.0f)
		return;

	float u = e.loop ? fmod(t, e.duration) / e.duration : t / e.duration;

	if (u < 0.0f) u = 0.0f;
	if (u > 1.0f) u = 1.0f;

	studiohdr_t *h = m_pStudioHeader;
	int root   = Emote_Bone(h, "Bip01");
	int pelvis = Emote_Bone(h, "Bip01 Pelvis");
	int spine  = Emote_Bone(h, "Bip01 Spine1");
	int head   = Emote_Bone(h, "Bip01 Head");
	int lthigh = Emote_Bone(h, "Bip01 L Thigh");
	int lcalf  = Emote_Bone(h, "Bip01 L Calf");
	int rthigh = Emote_Bone(h, "Bip01 R Thigh");
	int rcalf  = Emote_Bone(h, "Bip01 R Calf");
	int lupper = Emote_Bone(h, "Bip01 L UpperArm");
	int rupper = Emote_Bone(h, "Bip01 R UpperArm");
	int lfore  = Emote_Bone(h, "Bip01 L Forearm");
	int rfore  = Emote_Bone(h, "Bip01 R Forearm");

	if (spine < 0)
		spine = Emote_Bone(h, "Bip01 Spine");

	if (root < 0)
		root = pelvis;

	switch (e.builtin)
	{
	case EMO_KICK:
	{
		// karate SIDE KICK (1.0 s, hit at u 0.34 = 0.34 s = server mp_kick_delay):
		// 1. knee up in front, calf folded, body starts turning (0.20-0.26)
		// 2. body turned ~85 deg (right side to the target), leg snaps out FULLY STRAIGHT to the
		//    side above hip height, upper body leans far away, head stays upright (0.34-0.48)
		// 3. leg folds back to the knee-up pose (0.62), then the foot goes down, body turns back
		static const float kYaw[]      = { 0.0f, 0, 0.20f, 55, 0.26f, 65, 0.34f, 85, 0.48f, 85, 0.62f, 60, 1.0f, 0 };
		static const float kLift[]     = { 0.0f, 0, 0.20f, 95, 0.26f, 100, 0.34f, 10, 0.48f, 10, 0.62f, 95, 1.0f, 0 };
		static const float kCalf[]     = { 0.0f, 0, 0.20f, -110, 0.26f, -115, 0.34f, 0, 0.48f, 0, 0.62f, -110, 1.0f, 0 };
		static const float kSide[]     = { 0.0f, 0, 0.20f, -30, 0.26f, -40, 0.34f, -118, 0.48f, -115, 0.62f, -40, 1.0f, 0 };
		static const float kStraight[] = { 0.0f, 0, 0.20f, 0, 0.26f, 0, 0.34f, 1, 0.48f, 1, 0.62f, 0, 1.0f, 0 };
		static const float kLean[]     = { 0.0f, 0, 0.20f, -12, 0.26f, -18, 0.34f, -60, 0.48f, -58, 0.62f, -18, 1.0f, 0 };
		static const float kHead[]     = { 0.0f, 0, 0.20f, 6, 0.26f, 10, 0.34f, 40, 0.48f, 38, 0.62f, 10, 1.0f, 0 };
		static const float kLStraight[] = { 0.0f, 0, 0.20f, 0.5f, 0.34f, 0.85f, 0.62f, 0.5f, 1.0f, 0 };
		int spine0 = Emote_Bone(h, "Bip01 Spine");
		int lfoot = Emote_Bone(h, "Bip01 L Foot");
		int rfoot = Emote_Bone(h, "Bip01 R Foot");

		if (spine0 < 0)
			spine0 = spine;

		// straighten a knee: the standing pose of the model keeps it bent
		auto straighten = [&](int thigh, int calf, int foot, float frac)
		{
			if (frac <= 0.0f || thigh < 0 || calf < 0 || foot < 0)
				return;

			float a[3], b[3], ax[3];

			for (int r = 0; r < 3; r++)
			{
				a[r] = (*m_pbonetransform)[calf][r][3] - (*m_pbonetransform)[thigh][r][3];
				b[r] = (*m_pbonetransform)[foot][r][3] - (*m_pbonetransform)[calf][r][3];
			}

			ax[0] = b[1] * a[2] - b[2] * a[1];
			ax[1] = b[2] * a[0] - b[0] * a[2];
			ax[2] = b[0] * a[1] - b[1] * a[0];

			float n = sqrt(ax[0] * ax[0] + ax[1] * ax[1] + ax[2] * ax[2]);
			float d = a[0] * b[0] + a[1] * b[1] + a[2] * b[2];

			if (n > 0.0001f)
			{
				// world axis -> the player's own space (StudioEmoteRotate turns it back)
				float axis[3];

				for (int c = 0; c < 3; c++)
					axis[c] = (ax[0] * (*m_protationmatrix)[0][c] + ax[1] * (*m_protationmatrix)[1][c] + ax[2] * (*m_protationmatrix)[2][c]) / n;

				StudioEmoteRotate(calf, axis, frac * atan2(n, d) * (180.0f / M_PI));
			}
		};

		straighten(lthigh, lcalf, lfoot, w * Emote_Key(u, kLStraight, 5));
		StudioEmoteRotate(spine0, FWD, w * Emote_Key(u, kLean, 7));
		StudioEmoteRotate(head, FWD, w * Emote_Key(u, kHead, 7));
		straighten(rthigh, rcalf, rfoot, w * Emote_Key(u, kStraight, 7));
		StudioEmoteRotate(rcalf, RIGHT, w * Emote_Key(u, kCalf, 7));
		StudioEmoteRotate(rthigh, RIGHT, w * Emote_Key(u, kLift, 7));
		StudioEmoteRotate(rthigh, FWD, w * Emote_Key(u, kSide, 7));
		StudioEmoteRotate(root, UP, w * Emote_Key(u, kYaw, 7));
		break;
	}
	case EMO_SHOVE:
	{
		// gun bash: the upper body winds up to the right, then swings hard to the left and
		// leans in; the head keeps looking ahead
		static const float kTwist[] = { 0.0f, 0, 0.25f, -25, 0.45f, 35, 0.6f, 30, 1.0f, 0 };
		static const float kLean[]  = { 0.0f, 0, 0.25f, 4, 0.45f, -15, 0.6f, -12, 1.0f, 0 };
		float twist = w * Emote_Key(u, kTwist, 5);

		StudioEmoteRotate(spine, UP, twist);
		StudioEmoteRotate(spine, RIGHT, w * Emote_Key(u, kLean, 5));
		StudioEmoteRotate(head, UP, -0.7f * twist);
		break;
	}
	case EMO_DANCE:
	{
		float ph = u * 2.0f * M_PI;
		float s1 = sin(ph), s2 = sin(2.0f * ph);
		float bend = (1.0f - cos(2.0f * ph)) * 0.5f; // 0..1, two bounces per loop

		// knees bounce, hips sway
		StudioEmoteRotate(lthigh, RIGHT, w * 25.0f * bend);
		StudioEmoteRotate(lcalf, RIGHT, w * -50.0f * bend);
		StudioEmoteRotate(rthigh, RIGHT, w * 25.0f * bend);
		StudioEmoteRotate(rcalf, RIGHT, w * -50.0f * bend);
		StudioEmoteMove(UP, w * -4.0f * bend);
		StudioEmoteMove(LEFT, w * 3.0f * s1);

		// upper body twists, arms up and waving
		StudioEmoteRotate(spine, UP, w * 18.0f * s1);
		StudioEmoteRotate(rupper, UP, w * -50.0f);
		StudioEmoteRotate(rupper, FWD, w * -(70.0f + 30.0f * s2));
		StudioEmoteRotate(lupper, UP, w * 50.0f);
		StudioEmoteRotate(lupper, FWD, w * (70.0f - 30.0f * s2));
		StudioEmoteRotate(rfore, FWD, w * -35.0f * s2);
		StudioEmoteRotate(lfore, FWD, w * -35.0f * s2);
		StudioEmoteRotate(head, RIGHT, w * -10.0f * s2);
		break;
	}
	case EMO_SLIDE:
	{
		// drop down and lean back, legs forward, left knee tucked
		static const float kA[] = { 0.0f, 0, 0.15f, 1, 0.75f, 1, 1.0f, 0 };
		float a = w * Emote_Key(u, kA, 4);

		StudioEmoteRotate(root, RIGHT, 55.0f * a);
		StudioEmoteRotate(spine, RIGHT, -25.0f * a);
		StudioEmoteRotate(head, RIGHT, -15.0f * a);
		StudioEmoteRotate(lthigh, RIGHT, 30.0f * a);
		StudioEmoteRotate(lcalf, RIGHT, -80.0f * a);
		StudioEmoteMove(UP, -16.0f * a);
		break;
	}
	}

	// hardware: the light transforms are the same matrices
	for (int i = 0; i < h->numbones; i++)
		MatrixCopy((*m_pbonetransform)[i], (*m_plighttransform)[i]);
}

// ---- SLIDE: run + duck = slide (movement in pm_shared.cpp, server ReGameDLL patch_slide.py) ----
// The player model shows the slide pose (hips on the floor, right leg straight forward, left leg
// folded under, body leaning back) while the player slides. The arms keep the weapon animation.
//   local player : the predicted movement state (pmove fuser1, from HUD_PostRunCmd)
//   other players: ducked (usehull 1) and moving faster than a ducked player can walk
// Cvar: cl_slide_anim 1/0 (default 1)
// The pose was made on urban.mdl (crouch hull, floor at z = -18); every CS player model uses the
// same "Bip01" skeleton, bones are found by name, so other models (also *_w) work too.

extern float g_flSlideCooldownPM;	// pm_shared.cpp: fuser1 > SLIDE_COOLDOWN = sliding (server cvar mp_slide_cooldown)
#define SLIDE_ACTIVE_ABOVE	g_flSlideCooldownPM
#define SLIDE_FADE_IN		0.12f
#define SLIDE_FADE_OUT		0.22f
#define SLIDE_SPEED_ON		140.0f	// other players: ducked + faster than this = sliding
#define SLIDE_SPEED_OFF		100.0f

struct slide_bone_t
{
	const char *name;
	float pos[3];	// only used for the root bone (Bip01)
	float q[4];	// local rotation x, y, z, w
};

static const slide_bone_t s_slideBones[] =
{
	{ "Bip01", { -7.126f, 1.127f, -6.367f }, { 0.14623f, -0.18684f, -0.35348f, 0.90485f } },
	{ "Bip01 Pelvis", { -2.277f, 0.000f, -1.238f }, { -0.50008f, -0.49992f, -0.49991f, 0.50009f } },
	{ "Bip01 L Thigh", { -0.000f, 0.000f, 3.619f }, { 0.15333f, 0.73559f, 0.59123f, -0.29298f } },
	{ "Bip01 L Calf", { 16.574f, -0.000f, -0.000f }, { 0.25011f, 0.15169f, 0.92795f, -0.23094f } },
	{ "Bip01 L Foot", { 15.128f, 0.000f, 0.000f }, { 0.02643f, -0.00008f, -0.39310f, 0.91911f } },
	{ "Bip01 L Toe0", { 5.759f, 4.245f, -0.000f }, { -0.00000f, -0.00000f, 0.85035f, 0.52622f } },
	{ "Bip01 R Thigh", { 0.000f, -0.000f, -3.619f }, { 0.49634f, 0.81611f, 0.08093f, -0.28471f } },
	{ "Bip01 R Calf", { 16.574f, -0.000f, -0.000f }, { -0.12515f, -0.12244f, -0.23491f, 0.95612f } },
	{ "Bip01 R Foot", { 15.128f, 0.000f, -0.000f }, { 0.12438f, -0.01200f, 0.33828f, 0.93271f } },
	{ "Bip01 R Toe0", { 5.759f, 4.245f, 0.000f }, { 0.00000f, 0.00000f, 0.67560f, 0.73727f } },
};

// extra rotation of "Bip01 Spine" (in the pelvis frame): the chest comes back up, so the weapon
// points forward and not at the sky
static const float s_slideSpineCorr[4] = { -0.02647f, -0.13842f, 0.14102f, 0.97992f };

static float s_slideW[MAX_CLIENTS + 1];		// 0..1 how much of the pose is shown
static bool s_slideOn[MAX_CLIENTS + 1];
static float s_slideSpeed[MAX_CLIENTS + 1];	// estimated ground speed (other players)
static vec3_t s_slideLastOrg[MAX_CLIENTS + 1];
static float s_slideLastT[MAX_CLIENTS + 1];
static float s_slideFrameT;
static cvar_t *cl_slide_anim;

float g_flSlidePredTimer;			// pmove fuser1 of the newest prediction, written by HUD_PostRunCmd (cs_weapons.cpp)
float g_flSlidePredClock = -100.0f;	// client time when it was written

static void Slide_Reset(void)
{
	memset(s_slideW, 0, sizeof(s_slideW));
	memset(s_slideOn, 0, sizeof(s_slideOn));
	memset(s_slideSpeed, 0, sizeof(s_slideSpeed));
	memset(s_slideLastOrg, 0, sizeof(s_slideLastOrg));
	memset(s_slideLastT, 0, sizeof(s_slideLastT));
	g_flSlidePredTimer = 0.0f;
	g_flSlidePredClock = -100.0f;
}

// called every frame from Emote_Frame
static void Slide_Frame(float now)
{
	if (!cl_slide_anim)
		cl_slide_anim = CVAR_CREATE("cl_slide_anim", "1", FCVAR_ARCHIVE);

	float dt = now - s_slideFrameT;

	// map change / reconnect: the clock went back
	if (dt < -0.5f)
		Slide_Reset();

	s_slideFrameT = now;
	dt = max(0.0f, min(dt, 0.1f));

	cl_entity_t *lp = gEngfuncs.GetLocalPlayer();
	int local = lp ? lp->index : 0;
	bool on = cl_slide_anim->value > 0.0f;

	for (int i = 1; i <= MAX_CLIENTS; i++)
	{
		cl_entity_t *e = gEngfuncs.GetEntityByIndex(i);
		bool want = false;

		if (on && e && e->player && e->model && lp && e->curstate.messagenum == lp->curstate.messagenum)
		{
			// ground speed from the drawn position (velocity of other players is not sent)
			float since = now - s_slideLastT[i];

			if (since < 0.0f || since > 0.5f)
			{
				VectorCopy(e->origin, s_slideLastOrg[i]);
				s_slideLastT[i] = now;
				s_slideSpeed[i] = 0.0f;
			}
			else if (since >= 0.05f)
			{
				float dx = e->origin[0] - s_slideLastOrg[i][0];
				float dy = e->origin[1] - s_slideLastOrg[i][1];
				float spd = sqrt(dx * dx + dy * dy) / since;

				s_slideSpeed[i] = (spd > 1500.0f) ? 0.0f : spd; // teleport / respawn
				VectorCopy(e->origin, s_slideLastOrg[i]);
				s_slideLastT[i] = now;
			}

			if (i == local && now - g_flSlidePredClock < 0.25f && now >= g_flSlidePredClock)
			{
				// own player: the predicted movement knows exactly when the slide starts / ends
				want = g_flSlidePredTimer > SLIDE_ACTIVE_ABOVE && gHUD.m_Health.m_iHealth > 0 && !g_iUser1;
			}
			else
			{
				bool ducked = e->curstate.usehull == 1;
				want = ducked && s_slideSpeed[i] > (s_slideOn[i] ? SLIDE_SPEED_OFF : SLIDE_SPEED_ON);
			}
		}
		else
		{
			s_slideLastT[i] = -100.0f;
		}

		s_slideOn[i] = want;

		if (want)
			s_slideW[i] = min(1.0f, s_slideW[i] + dt / SLIDE_FADE_IN);
		else
			s_slideW[i] = max(0.0f, s_slideW[i] - dt / SLIDE_FADE_OUT);
	}
}

static void Slide_QuatMul(const float *a, const float *b, float *out)
{
	out[0] = a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1];
	out[1] = a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0];
	out[2] = a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3];
	out[3] = a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2];
}

// the slide pose on the legs / hips (after the gait animation, before the bone matrices)
void CGameStudioModelRenderer::StudioSlidePose(int player, float pos[][3], vec4_t *q)
{
	if (player < 1 || player > MAX_CLIENTS)
		return;

	float w = s_slideW[player];

	if (w <= 0.001f)
		return;

	w = w * w * (3.0f - 2.0f * w); // smooth in / out

	studiohdr_t *h = m_pStudioHeader;
	mstudiobone_t *pb = (mstudiobone_t *)((byte *)h + h->boneindex);

	for (size_t k = 0; k < sizeof(s_slideBones) / sizeof(s_slideBones[0]); k++)
	{
		int b = Emote_Bone(h, s_slideBones[k].name);

		if (b < 0)
			continue;

		vec4_t target, out;
		memcpy(target, s_slideBones[k].q, sizeof(vec4_t));
		QuaternionSlerp(q[b], target, w, out);
		memcpy(q[b], out, sizeof(vec4_t));

		if (pb[b].parent == -1)
		{
			for (int j = 0; j < 3; j++)
				pos[b][j] += (s_slideBones[k].pos[j] - pos[b][j]) * w;
		}
	}

	int spine = Emote_Bone(h, "Bip01 Spine");

	if (spine >= 0)
	{
		vec4_t corr, out;

		Slide_QuatMul(s_slideSpineCorr, q[spine], corr);
		QuaternionSlerp(q[spine], corr, w, out);
		memcpy(q[spine], out, sizeof(vec4_t));
	}
}

// ---- PRONE: lie down and crawl (movement in pm_shared.cpp, server ReGameDLL patch_prone.py) ----
// The poses are sequences of the animation model (cl_emote_model, models/player/emotes.mdl):
//   nam (lying), bo (crawling), nam_xuong (getting down, played backwards to get up)
// They are put on any player model by bone name. The server uses the same lying pose for the
// hitboxes (patch_prone.py): the head is above the origin, where the eye is, the legs lie behind.
//   own player     : the predicted movement knows when it lies
//   other players  : user message "Prone" (player, on/off), repeated every 2 s while lying
// Cvar: cl_prone_anim 1/0 (0 = the crouch animation is shown instead)
#define PRONE_DOWN_TIME		0.7f	// 0.4 s ducking + 0.3 s until the eye is down
#define PRONE_UP_TIME		0.6f
#define PRONE_SHIFT			-11.0f	// the body is moved back: head above the origin (server: PRONE_ROOT_X)
#define PRONE_THIGH			16.574f	// thigh of the usual player models; bigger models are lifted
#define PRONE_STAND_Z		36.0f	// the sequences are made for the standing origin
#define PRONE_CRAWL_LEN		40.0f	// units per crawl cycle
#define PRONE_TILT_LEN		45.0f

extern int g_iPronePM;					// pm_shared.cpp
extern unsigned int g_uiPronePMRuns;

struct prone_state_t
{
	bool on;			// what the server says
	float onTime;		// ... and when
	float phase;		// 0 = normal, 1 = lies
	float crawl;		// 0..1 crawling
	float cycle;		// 0..1 of the crawl
	float feet;			// origin above the floor (36 standing, 18 crouch hull)
	float tilt;			// degrees, slope of the floor
	float yaw;			// last yaw of the body
	vec3_t org;
	float orgTime;
	float speed;		// along the body, + = forward
};

static prone_state_t s_prone[MAX_CLIENTS + 1];
static float s_proneFrameT, s_pronePMTime = -100.0f;
static unsigned int s_pronePMRuns;
static cvar_t *cl_prone_anim;

static int MsgFunc_Prone(const char *pszName, int iSize, void *pbuf)
{
	BufferReader reader(pszName, pbuf, iSize);
	int idx = reader.ReadByte();
	int on = reader.ReadByte();

	if (idx >= 1 && idx <= MAX_CLIENTS)
	{
		s_prone[idx].on = on != 0;
		s_prone[idx].onTime = Emote_Now();
	}

	return 1;
}

static void Prone_Init(void)
{
	cl_prone_anim = CVAR_CREATE("cl_prone_anim", "1", FCVAR_ARCHIVE);
	gEngfuncs.pfnHookUserMsg("Prone", MsgFunc_Prone);
}

float Prone_Phase(int player)
{
	if (player < 1 || player > MAX_CLIENTS)
		return 0.0f;

	return s_prone[player].phase;
}

static float Prone_Smooth(float u)
{
	return u * u * (3.0f - 2.0f * u);
}

static float Prone_AngleDiff(float a, float b)
{
	float d = fmod(a - b, 360.0f);

	if (d > 180.0f)
		d -= 360.0f;
	else if (d < -180.0f)
		d += 360.0f;

	return d;
}

static float Prone_Yaw(int player, float look, float legs)
{
	float p = Prone_Phase(player);

	if (p <= 0.0f)
		return legs;

	return legs + Prone_AngleDiff(look, legs) * Prone_Smooth(p);
}

static bool Prone_Trace(const float *from, const float *to, float *end)
{
	pmtrace_t tr;

	gEngfuncs.pEventAPI->EV_PlayerTrace((float *)from, (float *)to, PM_WORLD_ONLY, -1, &tr);
	VectorCopy(tr.endpos, end);
	return !tr.startsolid && !tr.allsolid && tr.fraction < 1.0f;
}

// slope of the floor under the body, the same as Prone_FloorTilt in patch_prone.py
static float Prone_FloorTilt(const float *org, float yaw)
{
	const float rad = yaw * (M_PI / 180.0);
	float a[3], b[3], top[3], floor0[3], floor1[3];

	VectorCopy(org, a);
	VectorCopy(org, b);
	b[2] -= 36.0f;

	if (!Prone_Trace(a, b, floor0))
		return 0.0f;

	b[0] = org[0] - cos(rad) * PRONE_TILT_LEN;
	b[1] = org[1] - sin(rad) * PRONE_TILT_LEN;
	b[2] = org[2];

	if (Prone_Trace(a, b, top))
	{
		// the legs side goes up: look from higher
		a[2] += 16.0f;
		b[2] += 24.0f;

		if (Prone_Trace(a, b, top))
			return 0.0f;
	}

	VectorCopy(top, a);
	VectorCopy(top, b);
	b[2] -= 60.0f;

	if (!Prone_Trace(a, b, floor1))
		return 0.0f; // over an edge

	float t = atan2(floor0[2] - floor1[2], PRONE_TILT_LEN) * (180.0 / M_PI);
	return (t > 40.0f || t < -40.0f) ? 0.0f : t;
}

static void Prone_Frame(float now, bool newmap)
{
	if (newmap)
	{
		memset(s_prone, 0, sizeof(s_prone));
		s_pronePMTime = -100.0f;
	}

	float dt = now - s_proneFrameT;
	s_proneFrameT = now;

	if (dt < 0.0f || dt > 0.5f)
		dt = 0.0f;

	if (s_pronePMRuns != g_uiPronePMRuns)
	{
		s_pronePMRuns = g_uiPronePMRuns;
		s_pronePMTime = now;
	}

	const int local = Emote_LocalIndex();
	const bool enabled = !cl_prone_anim || cl_prone_anim->value > 0.0f;
	bool traceReady = false;

	for (int i = 1; i <= MAX_CLIENTS; i++)
	{
		prone_state_t &p = s_prone[i];

		// the message comes again every 2 s: none for a long time = the player has left
		if (p.on && now - p.onTime > 5.0f)
			p.on = false;

		bool want = p.on, dead = false;
		cl_entity_t *e = gEngfuncs.GetEntityByIndex(i);

		if (i == local)
		{
			if (now - s_pronePMTime < 0.25f)
				want = g_iPronePM != 0;

			if (gHUD.m_Health.m_iHealth <= 0 || g_iUser1)
				dead = true;
		}
		else if (e && e->curstate.sequence >= ANIM_FIRST_DEATH_SEQUENCE && e->curstate.sequence <= ANIM_LAST_DEATH_SEQUENCE)
			dead = true;

		if (dead || !enabled || !e)
			want = false;

		if (!want && p.phase <= 0.0f)
		{
			p.orgTime = 0.0f;
			continue;
		}

		if (want)
			p.phase = min(1.0f, p.phase + dt / PRONE_DOWN_TIME);
		else
			p.phase = max(0.0f, p.phase - dt / (dead ? 0.15f : PRONE_UP_TIME));

		if (!e)
		{
			p.phase = 0.0f;
			continue;
		}

		const bool ducked = (i == local && !dead) ? (gEngfuncs.pEventAPI->EV_LocalPlayerDucking() != 0) : (e->curstate.usehull == 1);
		const float feet = ducked ? 18.0f : 36.0f;

		if (p.orgTime <= 0.0f)
		{
			p.feet = feet;
			p.crawl = p.speed = p.tilt = 0.0f;
			p.yaw = e->angles[YAW];
			VectorCopy(e->origin, p.org);
			p.orgTime = now;
			continue;
		}

		// the origin of the other players moves in 0.1 s (interpolation), the own one at once
		if (i == local)
			p.feet = feet;
		else if (p.feet < feet)
			p.feet = min(feet, p.feet + dt * 180.0f);
		else
			p.feet = max(feet, p.feet - dt * 180.0f);

		if (dt > 0.0f)
		{
			const float rad = p.yaw * (M_PI / 180.0);
			const float dx = (e->origin[0] - p.org[0]) / dt, dy = (e->origin[1] - p.org[1]) / dt;
			const float all = sqrt(dx * dx + dy * dy);
			float along = dx * cos(rad) + dy * sin(rad);

			if (all > 400.0f)
				along = 0.0f; // teleport
			else
				along = (along < -all * 0.3f) ? -all : all; // sideways: crawl forward

			p.speed += (along - p.speed) * min(1.0f, dt * 8.0f);
			VectorCopy(e->origin, p.org);
			p.orgTime = now;

			const bool moving = fabs(p.speed) > 6.0f;

			p.crawl = moving ? min(1.0f, p.crawl + dt * 4.0f) : max(0.0f, p.crawl - dt * 4.0f);
			p.cycle += bound(-100.0f, p.speed, 100.0f) * dt / PRONE_CRAWL_LEN;
			p.cycle -= floor(p.cycle);

			if (!traceReady)
			{
				traceReady = true;
				gEngfuncs.pEventAPI->EV_SetTraceHull(2); // a point
			}

			const float d = Prone_FloorTilt(e->origin, p.yaw) - p.tilt;
			const float step = 120.0f * dt;

			p.tilt += bound(-step, d, step);
		}
	}
}

// an old emotes.mdl: say it once, the crouch animation is shown
static bool Prone_Missing(const char *name)
{
	static bool told = false;

	if (!told)
	{
		told = true;
		gEngfuncs.Con_Printf("prone: models/player/emotes.mdl has no sequence \"%s\", install the new emotes.mdl\n", name);
	}

	return false;
}

// replaces the local bone pose (pos/q) by the lying pose; false = this player does not lie
bool CGameStudioModelRenderer::StudioPronePose(int player, float pos[][3], vec4_t *q)
{
	const float phase = Prone_Phase(player);

	if (phase <= 0.0f)
		return false;

	prone_state_t &p = s_prone[player];
	model_t *amod = NULL;
	studiohdr_t *ahdr = Emote_Model(&amod);

	if (!ahdr)
		return Prone_Missing("nam");

	const int seqLie = Emote_FindSeq(ahdr, "nam"), seqCrawl = Emote_FindSeq(ahdr, "bo"), seqDown = Emote_FindSeq(ahdr, "nam_xuong");

	if (seqLie < 0 || seqCrawl < 0 || seqDown < 0)
		return Prone_Missing(seqLie < 0 ? "nam" : seqCrawl < 0 ? "bo" : "nam_xuong");

	static float apos[MAXSTUDIOBONES][3], bpos[MAXSTUDIOBONES][3], epos[MAXSTUDIOBONES][3];
	static vec4_t aq[MAXSTUDIOBONES], bq[MAXSTUDIOBONES], eq[MAXSTUDIOBONES];

	studiohdr_t *playerHdr = m_pStudioHeader;
	model_t *playerMod = m_pRenderModel;
	mstudioseqdesc_t *all = (mstudioseqdesc_t *)((byte *)ahdr + ahdr->seqindex);

	// StudioCalcRotations / StudioSlerpBones work on m_pStudioHeader / m_pRenderModel
	m_pStudioHeader = ahdr;
	m_pRenderModel = amod;

	if (phase < 1.0f)
	{
		mstudioseqdesc_t *sd = all + seqDown;

		StudioCalcRotations(apos, aq, sd, StudioGetAnim(amod, sd), phase * (sd->numframes - 1.001f));
	}
	else
	{
		mstudioseqdesc_t *sd = all + seqLie;

		StudioCalcRotations(apos, aq, sd, StudioGetAnim(amod, sd), fmod((float)m_clTime * sd->fps, sd->numframes - 1.001f));

		if (p.crawl > 0.0f)
		{
			sd = all + seqCrawl;
			StudioCalcRotations(bpos, bq, sd, StudioGetAnim(amod, sd), p.cycle * (sd->numframes - 1.001f));
			StudioSlerpBones(aq, apos, bq, bpos, Prone_Smooth(p.crawl));
		}
	}

	m_pStudioHeader = playerHdr;
	m_pRenderModel = playerMod;

	const short *map = Emote_BoneMap(playerHdr, ahdr);
	mstudiobone_t *pb = (mstudiobone_t *)((byte *)playerHdr + playerHdr->boneindex);
	const int calf = Emote_Bone(playerHdr, "Bip01 L Calf");
	float size = (calf >= 0) ? pb[calf].value[0] / PRONE_THIGH : 1.0f;

	if (!(size > 0.3f && size < 3.0f))
		size = 1.0f;

	for (int i = 0; i < playerHdr->numbones; i++)
	{
		const int j = map[i];

		VectorCopy(pos[i], epos[i]);

		if (j < 0)
		{
			memcpy(eq[i], q[i], sizeof(vec4_t));
			continue;
		}

		memcpy(eq[i], aq[j], sizeof(vec4_t));

		if (pb[i].parent == -1)
		{
			epos[i][0] = apos[j][0] + PRONE_SHIFT * Prone_Smooth(phase);
			epos[i][1] = apos[j][1];
			epos[i][2] = (apos[j][2] + PRONE_STAND_Z) * size - p.feet;
		}
	}

	// into and out of the normal animation
	StudioSlerpBones(q, pos, eq, epos, min(1.0f, phase / 0.15f));
	p.yaw = m_pCurrentEntity->angles[YAW];
	return true;
}

// slope: turn the finished skeleton around the point of the floor under the origin
void CGameStudioModelRenderer::StudioProneTilt(int player)
{
	prone_state_t &p = s_prone[player];
	const float a = p.tilt * Prone_Smooth(p.phase) * (M_PI / 180.0);

	if (fabs(a) < 0.01f || !IEngineStudio.IsHardware())
		return;

	const float y = m_pCurrentEntity->angles[YAW] * (M_PI / 180.0);
	const float fx = cos(y), fy = sin(y), c = cos(a), s = sin(a);
	const float pivot[3] = { m_pCurrentEntity->origin[0], m_pCurrentEntity->origin[1], m_pCurrentEntity->origin[2] - p.feet };

	for (int i = 0; i < m_pStudioHeader->numbones; i++)
	{
		float (*m)[4] = (*m_pbonetransform)[i];

		for (int k = 0; k < 4; k++)
		{
			float v[3] = { m[0][k], m[1][k], m[2][k] };

			if (k == 3)
				VectorSubtract(v, pivot, v);

			const float f = v[0] * fx + v[1] * fy; // along the body
			const float df = f * c - v[2] * s - f;

			m[0][k] = v[0] + fx * df;
			m[1][k] = v[1] + fy * df;
			m[2][k] = v[2] * c + f * s;

			if (k == 3)
			{
				m[0][k] += pivot[0];
				m[1][k] += pivot[1];
				m[2][k] += pivot[2];
			}
		}

		MatrixCopy((*m_pbonetransform)[i], (*m_plighttransform)[i]);
	}
}

// ---- first person: shadow and lower body of the local player ----
//   cl_legs        - 0/1 draw the legs in first person (default 1)
//   cl_legs_offset - how far the body is moved back, units (default 8)
static bool LegNameHas(const char *name, const char *part)
{
	char low[40];
	int i = 0;

	for (; name[i] && i < 39; i++)
		low[i] = (name[i] >= 'A' && name[i] <= 'Z') ? name[i] + 32 : name[i];

	low[i] = 0;
	return strstr(low, part) != NULL;
}

static float s_legsKickW = 0.0f; // KICK / SLIDE: 0..1, the local player kicks or slides

void CGameStudioModelRenderer::StudioDrawLocalBody(void)
{
	static cvar_t *pLegs = NULL;

	if (!pLegs)
	{
		pLegs = CVAR_CREATE("cl_legs", "1", FCVAR_ARCHIVE);
		CVAR_CREATE("cl_legs_offset", "10", FCVAR_ARCHIVE);
		CVAR_CREATE("cl_legs_body", "1", FCVAR_ARCHIVE);
		CVAR_CREATE("cl_legs_kick", "1", FCVAR_ARCHIVE);
		CVAR_CREATE("cl_legs_slide", "1", FCVAR_ARCHIVE);
	}

	if (!g_iXash || !IEngineStudio.IsHardware() || !m_pCvarShadows)
		return;

	// third person and spectating: the engine draws the player itself
	if (CL_IsThirdPerson() || g_iUser1)
		return;

	// KICK: while the kick skill plays the legs are drawn even with cl_legs 0, and the body is
	// not moved back (cl_legs_offset counts as 0) so the kick is seen best; afterwards it goes
	// back to the settings by itself (the cvars are never changed). cl_legs_kick 0 = off
	static cvar_t *pLegsKick = NULL;

	if (!pLegsKick)
		pLegsKick = gEngfuncs.pfnGetCvarPointer("cl_legs_kick");

	s_legsKickW = 0.0f;

	if (!pLegsKick || pLegsKick->value > 0.0f)
	{
		const int li = Emote_LocalIndex();

		if (li >= 1 && li <= MAX_CLIENTS && s_emo[li].active && Emote_NameEq(s_emo[li].name, "kick"))
			s_legsKickW = Emote_Weight(s_emo[li], Emote_Now(), NULL);
	}

	// SLIDE: the same while sliding (cl_legs_slide 0 = off)
	static cvar_t *pLegsSlide = NULL;

	if (!pLegsSlide)
		pLegsSlide = gEngfuncs.pfnGetCvarPointer("cl_legs_slide");

	if (!pLegsSlide || pLegsSlide->value > 0.0f)
	{
		const int li = Emote_LocalIndex();

		if (li >= 1 && li <= MAX_CLIENTS && s_slideW[li] > s_legsKickW)
			s_legsKickW = s_slideW[li];
	}

	// PRONE: the legs lie behind the camera, not under it
	const bool lying = Prone_Phase(Emote_LocalIndex()) > 0.0f;
	const bool wantLegs = !lying && (pLegs->value > 0.0f || s_legsKickW > 0.0f);
	const bool wantShadow = m_pCvarShadows->value >= 2.0f;

	if (!wantLegs && !wantShadow)
		return;

	cl_entity_t *lp = gEngfuncs.GetLocalPlayer();

	if (!lp || !lp->model || lp->index <= 0 || gHUD.m_Health.m_iHealth <= 0)
		return;

	entity_state_t *st = IEngineStudio.GetPlayerState(lp->index - 1);

	if (!st)
		return;

	entity_state_t state = *st;
	state.number = lp->index;

	// The view pitch drives the "aim up/down" pose of the torso. Looking down would bend the
	// whole body over, so the body is posed as if looking straight ahead.
	const float savedAng = lp->angles[0], savedCur = lp->curstate.angles[0], savedPrev = lp->latched.prevangles[0];
	const unsigned char savedBlend = lp->curstate.blending[1];

	lp->angles[0] = 0.0f;
	lp->curstate.angles[0] = 0.0f;
	lp->latched.prevangles[0] = 0.0f;
	state.angles[0] = 0.0f;

	m_pForcedEntity = lp;
	const int ok = StudioDrawPlayer(0, &state); // bones only (no STUDIO_RENDER), plus the shadow
	m_pForcedEntity = NULL;

	lp->angles[0] = savedAng;
	lp->curstate.angles[0] = savedCur;
	lp->latched.prevangles[0] = savedPrev;
	lp->curstate.blending[1] = savedBlend;

	if (ok && wantLegs)
		StudioDrawLegs(&state, lp);
}

void CGameStudioModelRenderer::StudioDrawLegs(entity_state_t *pplayer, cl_entity_t *lp)
{
	static cvar_t *pOfs = NULL;
	studiohdr_t *hdr = m_pStudioHeader;

	if (!pOfs)
		pOfs = gEngfuncs.pfnGetCvarPointer("cl_legs_offset");

	if (!hdr || hdr->numbodyparts == 0 || m_nCachedBones < hdr->numbones || hdr->numbones > MAXSTUDIOBONES)
		return;

	// which bones belong to the lower body: pelvis, belly and everything below the thighs
	static cvar_t *pBody = NULL;

	if (!pBody)
		pBody = gEngfuncs.pfnGetCvarPointer("cl_legs_body");

	const int bodyLevel = pBody ? (int)pBody->value : 1;
	bool chain[MAXSTUDIOBONES], leg[MAXSTUDIOBONES];
	mstudiobone_t *pbones = (mstudiobone_t *)((byte *)hdr + hdr->boneindex);

	for (int i = 0; i < hdr->numbones; i++)
	{
		const int p = pbones[i].parent;

		chain[i] = LegNameHas(pbones[i].name, "thigh") || (p >= 0 && chain[p]);
		leg[i] = chain[i] || LegNameHas(pbones[i].name, "pelvis");

		// the belly: cl_legs_body 1 adds the lower spine, 2 the whole spine (chest)
		if (bodyLevel >= 1 && LegNameHas(pbones[i].name, "spine"))
		{
			const bool upper = LegNameHas(pbones[i].name, "spine2") || LegNameHas(pbones[i].name, "spine3");

			if (!upper || bodyLevel >= 2)
				leg[i] = true;
		}
	}

	mstudiotexture_t *ptex = hdr->textureindex ? (mstudiotexture_t *)((byte *)hdr + hdr->textureindex) : NULL;
	const short *pskinref = hdr->skinindex ? (const short *)((const byte *)hdr + hdr->skinindex) : NULL;

	// light at the player's feet
	float light[3] = { 1.0f, 1.0f, 1.0f };
	Vector org = lp->origin;

	gEngfuncs.pTriAPI->LightAtPoint(org, light);

	float mx = max(light[0], max(light[1], light[2]));

	if (mx > 1.5f)
	{
		light[0] /= 255.0f; light[1] /= 255.0f; light[2] /= 255.0f;
	}

	for (int i = 0; i < 3; i++)
		light[i] = max(0.25f, min(1.0f, light[i]));

	// body moved back along the view direction so the thighs are not in the camera
	const float yaw = lp->angles[1] * (M_PI / 180.0f);
	const float back = (pOfs ? pOfs->value : 8.0f) * (1.0f - s_legsKickW); // KICK / SLIDE: 0 while kicking or sliding
	const Vector shift = Vector(-cos(yaw) * back, -sin(yaw) * back, 0.0f);

	static Vector world[4096];

	gEngfuncs.pTriAPI->RenderMode(kRenderNormal);
	gEngfuncs.pTriAPI->CullFace(TRI_NONE);

	mstudiobodyparts_t *pbodyparts = (mstudiobodyparts_t *)((byte *)hdr + hdr->bodypartindex);

	for (int bp = 0; bp < hdr->numbodyparts; bp++)
	{
		if (pbodyparts[bp].nummodels <= 0 || pbodyparts[bp].base <= 0)
			continue;

		const int sel = (pplayer->body / pbodyparts[bp].base) % pbodyparts[bp].nummodels;
		mstudiomodel_t *psub = (mstudiomodel_t *)((byte *)hdr + pbodyparts[bp].modelindex) + sel;

		if (psub->numverts <= 0 || psub->numverts > 4096)
			continue;

		const byte *pvertbone = (const byte *)hdr + psub->vertinfoindex;
		const vec3_t *pverts = (const vec3_t *)((const byte *)hdr + psub->vertindex);

		for (int v = 0; v < psub->numverts; v++)
		{
			Vector w;
			const int bone = pvertbone[v];

			if (bone >= hdr->numbones)
			{
				world[v] = Vector(0.0f, 0.0f, 0.0f);
				continue;
			}

			VectorTransform(pverts[v], m_rgCachedBoneTransform[bone], w);
			world[v] = w + shift;
		}

		mstudiomesh_t *pmesh = (mstudiomesh_t *)((byte *)hdr + psub->meshindex);

		for (int m = 0; m < psub->nummesh; m++, pmesh++)
		{
			float sscale = 1.0f / 256.0f, tscale = 1.0f / 256.0f;
			unsigned int texnum = gHUD.m_WhiteTex;

			if (ptex && pskinref)
			{
				mstudiotexture_t *pt = &ptex[pskinref[pmesh->skinref]];

				if (pt->width > 0 && pt->height > 0 && pt->index > 0)
				{
					sscale = 1.0f / pt->width;
					tscale = 1.0f / pt->height;
					texnum = pt->index;
				}
			}

			gRenderAPI.GL_Bind(0, texnum);
			gEngfuncs.pTriAPI->Color4f(light[0], light[1], light[2], 1.0f);
			gEngfuncs.pTriAPI->Begin(TRI_TRIANGLES);

			const short *ptricmds = (const short *)((const byte *)hdr + pmesh->triindex);
			int count;

			while ((count = *(ptricmds++)) != 0)
			{
				const bool fan = count < 0;

				if (fan)
					count = -count;

				const short *first = ptricmds, *p1 = NULL, *p2 = NULL;

				for (int k = 0; k < count; k++, ptricmds += 4)
				{
					if (k == 0)
					{
						p1 = ptricmds;
						continue;
					}

					if (k == 1)
					{
						p2 = ptricmds;
						continue;
					}

					const short *a, *b, *c = ptricmds;

					if (fan)
					{
						a = first; b = p2;
						p2 = c;
					}
					else
					{
						a = p1; b = p2;
						p1 = p2;
						p2 = c;
					}

					const short *tri[3] = { a, b, c };
					bool draw = true;

					for (int t = 0; t < 3; t++)
					{
						const int idx = tri[t][0];

						if (idx < 0 || idx >= psub->numverts || pvertbone[idx] >= hdr->numbones || !leg[pvertbone[idx]])
						{
							draw = false;
							break;
						}
					}

					if (!draw)
						continue;

					for (int t = 0; t < 3; t++)
					{
						gEngfuncs.pTriAPI->TexCoord2f(tri[t][2] * sscale, tri[t][3] * tscale);
						gEngfuncs.pTriAPI->Vertex3fv(world[tri[t][0]]);
					}
				}
			}

			gEngfuncs.pTriAPI->End();
		}
	}
}

void R_StudioInit(void)
{
	g_StudioRenderer.Init();
	Emote_Init();
}

int R_StudioDrawPlayer(int flags, entity_state_t *pplayer)
{
#ifndef NDEBUG
	if( g_StudioRenderer.m_pCvarDebug->value >= 8 )
	{
			cl_entity_t *pCurrentEntity = IEngineStudio.GetCurrentEntity();
			int ret = 0;

			if( pCurrentEntity )
			{
					cvar_t *drawEntites = g_StudioRenderer.m_pCvarDrawEntities;
					g_StudioRenderer.m_pCvarDebug->value -= 8;
					g_StudioRenderer.m_pCvarDrawEntities = g_StudioRenderer.m_pCvarDebug;

					// first draw interpolated
					ret = g_StudioRenderer.StudioDrawPlayer( flags, pplayer );

					// then draw non-interpolated
					/*{
						Vector saveOrigin = pCurrentEntity->origin;
						int savefx = pCurrentEntity->curstate.renderfx;
						int saveamt = pCurrentEntity->curstate.renderamt;
						color24 savecolor = pCurrentEntity->curstate.rendercolor;

						pCurrentEntity->curstate.renderfx = kRenderFxGlowShell;
						pCurrentEntity->curstate.rendercolor.r = 0;
						pCurrentEntity->curstate.rendercolor.g = 0;
						pCurrentEntity->curstate.rendercolor.b = 255;
						pCurrentEntity->curstate.renderamt = 255;
						pCurrentEntity->origin = pCurrentEntity->curstate.origin;

						g_StudioRenderer.StudioDrawPlayer( flags, pplayer );
						pCurrentEntity->origin = saveOrigin;
						pCurrentEntity->curstate.renderfx = savefx;
						pCurrentEntity->curstate.renderamt   = saveamt;
						pCurrentEntity->curstate.rendercolor = savecolor;
					}

					// then draw non-interpolated
					{
						Vector saveOrigin = pCurrentEntity->origin;
						int savefx = pCurrentEntity->curstate.renderfx;
						int saveamt = pCurrentEntity->curstate.renderamt;
						color24 savecolor = pCurrentEntity->curstate.rendercolor;

						pCurrentEntity->curstate.renderfx = kRenderFxGlowShell;
						pCurrentEntity->curstate.rendercolor.r = 255;
						pCurrentEntity->curstate.rendercolor.g = 0;
						pCurrentEntity->curstate.rendercolor.b = 0;
						pCurrentEntity->curstate.renderamt = 255;
						pCurrentEntity->origin = pCurrentEntity->prevstate.origin;

						g_StudioRenderer.StudioDrawPlayer( flags, pplayer );
						pCurrentEntity->origin = saveOrigin;
						pCurrentEntity->curstate.renderfx    = savefx;
						pCurrentEntity->curstate.renderamt   = saveamt;
						pCurrentEntity->curstate.rendercolor = savecolor;
					}*/


					g_StudioRenderer.m_pCvarDrawEntities = drawEntites;
					g_StudioRenderer.m_pCvarDebug->value += 8;
			}

			return ret;
	}
	else
#endif
	return g_StudioRenderer.StudioDrawPlayer(flags, pplayer);
}

int R_StudioDrawModel(int flags)
{
	// SHOVE: the weapon in first person swings out
	cl_entity_t *e = IEngineStudio.GetCurrentEntity();
	float sf, sr, su, sa[3];

	if (e && e == gEngfuncs.GetViewModel() && Portal2_InPass())
		return 0; // PORTAL2: no weapon in the hands in the view through a gate

	if (e && e == Portal2_SelfEntity())
	{
		// PORTAL2: copy of the local player (first person), drawn like in third person but only
		// in the view through a wall portal
		if (!Portal2_InPass() || e->index < 1)
			return 0;

		entity_state_t *st = IEngineStudio.GetPlayerState(e->index - 1);

		if (!st)
			return 0;

		entity_state_t state = *st;
		state.number = e->index;
		state.effects &= EF_NODRAW;

		e->player = 1; // drawn as a player (gait, weapon), never seen by the engine as one
		const int ret = R_StudioDrawPlayer(flags & STUDIO_RENDER, &state);
		e->player = 0;
		return ret;
	}

	Portal2_ViewModel(e); // PORTAL2: the portal gun instead of the weapon
	Portal_ViewModelAlpha(e); // PORTAL: weapon in the hands see-through while the skill is active

	if (e && e == gEngfuncs.GetViewModel() && Shove_ViewOffset(&sf, &sr, &su, sa))
	{
		vec3_t saveOrg, saveAng, saveCurAng, fwd, right, up;

		VectorCopy(e->origin, saveOrg);
		VectorCopy(e->angles, saveAng);
		VectorCopy(e->curstate.angles, saveCurAng);
		// the view model keeps its pitch inverted (V_CalcGunAngle): turn it back for the directions
		vec3_t viewAng = { -e->curstate.angles[0], e->curstate.angles[1], e->curstate.angles[2] };

		gEngfuncs.pfnAngleVectors(viewAng, fwd, right, up);

		for (int i = 0; i < 3; i++)
		{
			e->origin[i] += fwd[i] * sf + right[i] * sr + up[i] * su;
			e->angles[i] += sa[i];
			e->curstate.angles[i] += sa[i];
		}

		int ret = g_StudioRenderer.StudioDrawModel(flags);

		VectorCopy(saveOrg, e->origin);
		VectorCopy(saveAng, e->angles);
		VectorCopy(saveCurAng, e->curstate.angles);
		return ret;
	}

	return g_StudioRenderer.StudioDrawModel(flags);
}
// The simple drawing interface we'll pass back to the engine
r_studio_interface_t studio =
{
	STUDIO_INTERFACE_VERSION,
	R_StudioDrawModel,
	R_StudioDrawPlayer,
};

/*
====================
HUD_GetStudioModelInterface
Export this function for the engine to use the studio renderer class to render objects.
====================
*/
int DLLEXPORT HUD_GetStudioModelInterface( int version, struct r_studio_interface_s **ppinterface, struct engine_studio_api_s *pstudio )
{
	if ( version != STUDIO_INTERFACE_VERSION )
		return 0;

	// Point the engine to our callbacks
	*ppinterface = &studio;

	// Copy in engine helper functions
	IEngineStudio = *pstudio;

	// Initialize local variables, etc.
	R_StudioInit();

	// Success
	return 1;
}

