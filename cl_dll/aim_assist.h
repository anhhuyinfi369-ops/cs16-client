// aim_assist.h - [aimassist] ho tro ngam ban, xem aim_assist.cpp
#pragma once

void AimAssist_Init( void );                                                              // input.cpp InitInput
void AimAssist_Apply( float frametime, float *viewangles, float &relYaw, float &relPitch ); // input_xash3d.cpp IN_Move
void AimAssist_Draw( void );                                                              // hud_redraw.cpp
