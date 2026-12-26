/*
bsp_minimap.h - makes the overview picture of a map from its .bsp file
*/
#pragma once
#ifndef BSP_MINIMAP_H
#define BSP_MINIMAP_H

#include <atomic>
#include <string>
#include <vector>

// Has nothing to do with the engine, so Make() can run on its own thread. Everything that needs
// the engine (files of the map and of the wads) is given to it before.
class CBspMinimap
{
public:
	enum { WIDTH = 1024, HEIGHT = 768 }; // size of the pictures of the game
	enum { VERSION = 1 };                // raise it when the pictures change: they are made again

	CBspMinimap() : m_flZoom( 1.0f ), m_bRotated( true ), m_bStop( false ) { m_flOrigin[0] = m_flOrigin[1] = 0.0f; }

	// textures which are not inside the .bsp but in a .wad
	static void ExternalTextures( const unsigned char *bsp, size_t len, std::vector<std::string> &names );
	// a number that changes when the map changes
	static unsigned Checksum( const unsigned char *bsp, size_t len );

	void AddTexture( const std::string &name, const unsigned char *miptex, size_t len );
	bool Make( const unsigned char *bsp, size_t len );
	void Stop() { m_bStop = true; }

	// result
	std::vector<unsigned char> m_Bmp;  // 8 bit .bmp, pure green = empty
	float m_flZoom, m_flOrigin[2];
	bool  m_bRotated;

private:
	std::atomic<bool> m_bStop;
	std::vector<std::pair<std::string, std::vector<unsigned char> > > m_Wad;

	void WriteBmp( const std::vector<unsigned char> &rgba );
};

#endif // BSP_MINIMAP_H
