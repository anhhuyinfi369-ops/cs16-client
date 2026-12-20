// iron_sight.h - ngam tam ruoi (iron sight / ADS), xem iron_sight.cpp
#pragma once

struct ref_params_s;
struct cl_entity_s;
struct client_data_s;

void IronSight_Init( void );                                  // view.cpp V_Init
void IronSight_ViewModel( struct ref_params_s *pparams, struct cl_entity_s *view, float *ofs, float *ang ); // view.cpp
float IronSight_UpdateClientData( struct client_data_s *cdata ); // hud_update.cpp, tra ve he so do nhay
void IronSight_Draw( void );                                  // hud_redraw.cpp
float IronSight_GetFrac( void );                              // [gyro] 0 = ban hong, 1 = dang ngam
