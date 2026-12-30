// tracer.cpp: tia dan bay tu nong sung toi cho trung (cl_tracer)
#pragma once

void Tracer_Init( void );   // hud.cpp, CHud::Init
void Tracer_Reset( void );  // hud.cpp, CHud::VidInit
void Tracer_Add( int shooter, const Vector &src, const Vector &end, bool pellet ); // ev_cs16.cpp
void Tracer_Draw( void );   // tri.cpp, HUD_DrawTransparentTriangles
