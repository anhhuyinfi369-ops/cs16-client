#ifndef HL2FLASHLIGHT_H
#define HL2FLASHLIGHT_H

struct cl_entity_s;

// Flashlight like Half-Life 2 (see hl2flashlight.cpp)
void HL2Flashlight_CreateEntities(void);			// from HUD_CreateEntities: lights
void HL2Flashlight_DrawTransparent(void);			// from HUD_DrawTransparentTriangles: light spot
void HL2Flashlight_StripEngineLight(struct cl_entity_s *ent);	// from HUD_AddEntity

#endif
