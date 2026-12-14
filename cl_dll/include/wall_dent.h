#ifndef WALL_DENT_H
#define WALL_DENT_H

struct pmtrace_s;

// Bullet dents on walls that grow and punch through (see wall_dent.cpp)
void WallDent_AddHit(struct pmtrace_s *pTrace, int iBulletType);	// from EV_HLDM_DecalGunshot (bsp hits only)
void WallDent_DrawNormal(void);						// from HUD_DrawNormalTriangles (opaque)
void WallDent_Reset(void);						// new round / new map

#endif
