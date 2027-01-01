// [mapdetail] mapdetail.cpp: grain on the walls of every map, 4:3 and 16:9
#ifndef MAPDETAIL_H
#define MAPDETAIL_H

struct ref_params_s;

void MapDetail_Init( void );
void MapDetail_Frame( void );
void MapDetail_HookTriAPI( void );

float Aspect_Begin( void );
float Aspect_Wide( void ); // the picture is this much wider than the screen, 1 = the same
void Aspect_View( struct ref_params_s *pp );
void Aspect_DrawBars( void );

#endif
