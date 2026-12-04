/*
radar.h
Copyright (C) 2015 a1batross
*/
#pragma once
#ifndef RADAR_H
#define RADAR_H

class CClientSprite;

class CHudRadar: public CHudBase
{
public:
	virtual int Init();
	virtual int VidInit();
	virtual int Draw( float flTime );
	virtual void InitHUDData();
	virtual void Reset();
	virtual void Shutdown();

	int MsgFunc_Radar(const char *pszName,  int iSize, void *pbuf);

	void UserCmd_ShowRadar();
	void UserCmd_HideRadar();
	void UserCmd_ToggleMinimap();      // minimap <-> original radar
	void UserCmd_ToggleMinimapShape(); // square <-> round

	// width (in HUD units) of whatever is drawn in the radar's place
	int GetWidth();
	CClientSprite m_hRadar;
	CClientSprite m_hRadarOpaque;

	int MsgFunc_BombDrop(const char *pszName, int iSize, void *pbuf);
	int MsgFunc_BombPickup(const char *pszName, int iSize, void *pbuf);
	int MsgFunc_HostagePos(const char *pszName, int iSize, void *pbuf);
	int MsgFunc_HostageK(const char *pszName, int iSize, void *pbuf);
	int MsgFunc_Location(const char *pszName, int iSize, void *pbuf);
private:

	cvar_t *cl_radartype;

	int InitBuiltinTextures();
	void DrawPlayerLocation(int y);
	void DrawRadarDot(int x, int y, int r, int g, int b, int a);
	void DrawCross(int x, int y, int r, int g, int b, int a );

	// Call DrawT, DrawFlippedT or DrawRadarDot considering z value
	inline void DrawZAxis( Vector pos, int r, int g, int b, int a );

	void DrawT( int x, int y, int r, int g, int b, int a );
	void DrawFlippedT( int x, int y, int r, int g, int b, int a );
	bool HostageFlashTime( float flTime, struct hostage_info_t *pplayer );
	bool FlashTime( float flTime, struct extra_player_info_t *pplayer );
	Vector WorldToRadar(const Vector vPlayerOrigin, const Vector vObjectOrigin, const Vector vAngles );
	inline void DrawColoredTexture( int x, int y, int size, byte r, byte g, byte b, byte a, int texHandle );

	bool bUseRenderAPI, bTexturesInitialized;
	int hCross, hT, hFlippedT;
	int iMaxRadius;

	// ---- minimap (overview image of the current map) ----
	cvar_t *cl_minimap;        // 1 = minimap, 0 = original radar
	cvar_t *cl_minimap_shape;  // 0 = square, 1 = round
	cvar_t *cl_minimap_size;   // size in HUD units, 0 = same as original radar
	cvar_t *cl_minimap_range;  // world units from the center to the edge
	cvar_t *cl_minimap_color;  // tint of the map image: "r g b"
	cvar_t *cl_minimap_alpha;  // opacity of the map image: 0..255
	cvar_t *cl_minimap_bgcolor;// backdrop: "r g b a"
	cvar_t *cl_minimap_border; // border: "r g b a" (a = 0 hides it)

	int   m_iMapTex;           // GL texture handle, 0 = not loaded
	int   m_iMapW, m_iMapH;    // size of the overview image (without padding)
	float m_flMapZoom;
	float m_flMapOrigin[2];
	bool  m_bMapRotated;
	char  m_szMapLoaded[64];   // level name we tried to load an image for

	// per-frame view setup
	bool  m_bMinimapDraw;
	bool  m_bCircle;
	float m_flHalf;            // half of the minimap size, HUD units
	float m_flK;               // HUD units per world unit
	float m_flFwd[2], m_flRight[2];

	bool MinimapReady();
	bool IsMinimapActive();
	void LoadMinimap( const char *level );
	void FreeMinimap();
	bool ParseOverviewTxt( const char *name, char *image, size_t imageSize );
	bool LoadOverviewBMP( const char *path );
	int  GetMinimapSize();
	void SetupMinimapView();
	void MinimapUV( float sx, float sy, float &u, float &v );
	void DrawMinimapShape( float cx, float cy, bool textured );
	void DrawMinimapBorder( float cx, float cy, float thickness );
	void DrawMinimapBackground();
	Vector ProjectPos( const Vector &vObjectOrigin );
};

#endif // RADAR_H
