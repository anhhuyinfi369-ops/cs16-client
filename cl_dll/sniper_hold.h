// sniper_hold.h - [sniperhold] giu nut ban de ngam, tha de ban (AWP, Scout), xem sniper_hold.cpp
#pragma once

void SniperHold_Init( void );           // input.cpp InitInput
int SniperHold_Buttons( int buttons );  // input.cpp CL_CreateMove: nut that su gui len server
bool SniperHold_On( void );             // cs_weapons.cpp: sau khi ban khong tu ngam lai
