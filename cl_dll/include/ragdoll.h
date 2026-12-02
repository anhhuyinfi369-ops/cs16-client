#ifndef RAGDOLL_H
#define RAGDOLL_H

#include "studio.h"
#include "cl_entity.h"

// Rigid-body ragdoll for player corpses (see ragdoll.cpp).
//   cl_ragdoll         0/1   (default 1)
//   cl_ragdoll_spin    random start spin, 0 = none (default 1)
//   cl_ragdoll_fric    ground friction 0..1 (default 0.35)
//   cl_ragdoll_power   strength of bullets and explosions (default 1, 0 = off)

// Replaces the bone matrices of a dying player (isPlayer) or of a corpse entity with the
// matrices of the ragdoll. Returns true when they were replaced.
bool Ragdoll_Process(cl_entity_t *ent, bool isPlayer, studiohdr_t *hdr,
					 float (*bones)[MAXSTUDIOBONES][3][4], float (*light)[MAXSTUDIOBONES][3][4],
					 double now, int frame);

// True while the player entity still has a ragdoll (keeps it a ragdoll even if the sequence changes).
bool Ragdoll_HasPlayer(cl_entity_t *ent, double now);

// The player came back to life / is not dead: forget his ragdoll.
void Ragdoll_Release(cl_entity_t *ent);

// A bullet flies from start along dir for length units.
void Ragdoll_Shot(const float *start, const float *dir, float length, float power);

// An explosion at origin.
void Ragdoll_Explosion(const float *origin, float radius, float power);

// Called from HUD_AddEntity for every entity; finds out where HE grenades explode.
void Ragdoll_NoteEntity(cl_entity_t *ent, const char *modelname);

// Called once per frame.
void Ragdoll_FrameEnd(void);

#endif
