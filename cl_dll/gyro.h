// gyro.h - [gyro] ngam bang con quay hoi chuyen, xem gyro.cpp
#pragma once

void Gyro_Init( void );                                      // input.cpp InitInput
void Gyro_AdjustAngles( float frametime, float *viewangles ); // input.cpp CL_CreateMove
