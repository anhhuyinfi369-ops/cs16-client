/*
PCStudio.h -- [cs16-studio] map builder: shared by the window, the build screen and the main menu

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#pragma once
#ifndef PCSTUDIO_H
#define PCSTUDIO_H

#include "BaseMenu.h"
#include "PCStudioMap.h"

// --- map files (PCStudio.cpp) ---------------------------------------------------
bool Studio_LoadMap( const char *id, CStudioMap &map );
bool Studio_SaveMap( const char *id, const CStudioMap &map );   // also throws away the old .bsp and bot files
void Studio_DeleteFiles( const char *id, bool mapToo );
bool Studio_LoadFile( const char *path, CStudioMap &map );
const char *Studio_SkyName( int sky );                          // a sky that is installed
HIMAGE Studio_MakePicture( const char *name, const uint8_t *rgba, int w, int h );
// compiles the map when needed and starts it with the mode and bots of the window
bool Studio_Play( const char *id, const CStudioMap *map );

void UI_PCStudio_Open( void );                                  // window "Build a map"

// --- build screen (PCStudioBuild.cpp) ---------------------------------------------
bool UI_PCStudio_Build( const char *id );                       // starts the builder with this map
bool UI_PCStudio_Building( void );
void UI_PCStudio_Frame( void );                                 // every frame, from UI_UpdateMenu

// --- Create Server (PCCreateServer.cpp) ---------------------------------------------
// drop down lists of the mode (group 0) and of players / bots (group 1); false = no such row
bool UI_PCServer_Option( int group, int row, const char **cvar, const char **label, const char *const **labels, const char *const **values, int *count );
bool UI_PCServer_StartMap( const char *mapName );
void UI_PCLoading_StartMap( const char *cmd );                  // ConnectionProgress.cpp (patch_mainui.py)

// --- main menu tiles (PCStudio.cpp) ---------------------------------------------------
// extra modes at the bottom right of the main menu, one row of the table = one tile
void PCModes_Draw( bool active );                               // active: hover and press are shown
bool PCModes_Key( bool down );                                  // K_MOUSE1, true = used

#endif // PCSTUDIO_H
