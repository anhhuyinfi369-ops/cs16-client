// inspect.h -- [inspect] look at the weapon in your hands (inspect.cpp)
#pragma once
#ifndef INSPECT_H
#define INSPECT_H

void Inspect_Init( void );
void Inspect_Frame( void );

// The weapon code wants to play iAnim. True: it is only an idle animation, keep the inspect
// animation running (iAnim is shown after it).
bool Inspect_KeepOver( int iAnim );

#endif
