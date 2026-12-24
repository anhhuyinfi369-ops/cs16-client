/*
IStudioBuild.h -- [cs16-studio] map builder: what the client asks from the menu library

The builder (grid, tools, buttons) lives in the menu library, which has the fonts and the window
style. The client only passes fingers and keys to it, puts the camera where it says and draws
its triangles. The client gets this interface from the menu's factory, so an older menu simply
does not have it and nothing changes.

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#ifndef ISTUDIOBUILD_H
#define ISTUDIOBUILD_H

#include "interface.h"

struct studioVert_t
{
	float pos[3];
	float uv[2];
	unsigned char color[4];
	unsigned char side;       // axis * 2 + (normal is negative), 6 = seen from both sides
};

struct studioBatch_t          // quads, 4 vertices each
{
	const studioVert_t *verts;
	int numVerts;
	int texture;              // GetTexture index, -1 = white
	bool blend;               // draw after the world, with alpha
	float mins[3], maxs[3];
};

class IStudioBuild : public IBaseInterface
{
public:
	// true while the level of the builder runs and the builder has the screen
	virtual bool Running( const char *levelName ) = 0;

	// touch: 0 down, 1 up, 2 motion; positions 0..1 of the screen. y comes in the units of the
	// touch profile, see Touch() in PCStudioBuild.cpp
	virtual void Touch( int type, int finger, float x, float y, float dx, float dy ) = 0;
	virtual bool Key( int key, bool down ) = 0; // true = used

	virtual void Camera( float origin[3], float angles[3] ) = 0;      // called once per frame
	virtual int  Batches( const studioBatch_t **list ) = 0;
	virtual int  NumTextures( void ) = 0;
	virtual const unsigned char *GetTexture( int index, int *width, int *height ) = 0; // RGBA
};

#define STUDIOBUILD_INTERFACE_VERSION "PCStudioBuild001"

#endif // ISTUDIOBUILD_H
