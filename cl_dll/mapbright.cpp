// Brightness of the map light, done with the engine's own light: the light styles.
//
// Every light of a map belongs to a light style (style 0 is the normal light, other styles are
// lights that blink or can be switched). The engine multiplies the lightmaps of the map with the
// value of their style, so scaling these values makes the whole map brighter or darker, walls and
// models alike, without any shader. (Plugins do the same with set_lights.)
//   cl_map_brightness - 1 normal, below 1 darker (0.3 very dark), above 1 brighter (2-3 glaring)
#include "hud.h"
#include "cl_util.h"
#include "render_api.h"
#include "lightstyle.h"
#include "mapbright.h"

#include <string.h>

extern render_api_t gRenderAPI;

#define MB_STYLES 64

struct SavedStyle
{
	char pattern[256];
	float base[256];
	int length;
};

static SavedStyle g_Saved[MB_STYLES];
static cvar_t *g_pBright = NULL;
static float g_flApplied = 1.0f;

void MapBrightness_Update(void)
{
	if (!g_pBright)
		g_pBright = CVAR_CREATE("cl_map_brightness", "1", FCVAR_ARCHIVE);

	if (!gRenderAPI.GetLightStyle)
		return;

	float scale = g_pBright->value;

	if (scale < 0.0f) scale = 0.0f;
	if (scale > 4.0f) scale = 4.0f;

	for (int i = 0; i < MB_STYLES; i++)
	{
		lightstyle_t *ls = gRenderAPI.GetLightStyle(i);

		if (!ls)
			continue;

		SavedStyle &sv = g_Saved[i];
		const int length = (ls->length >= 0 && ls->length <= 256) ? ls->length : 0;

		// a new pattern from the server (new map, a light switched on or off): its values
		// were just made by the engine, keep them as the base
		if (length != sv.length || strncmp(ls->pattern, sv.pattern, sizeof(sv.pattern)) != 0)
		{
			strncpy(sv.pattern, ls->pattern, sizeof(sv.pattern) - 1);
			sv.pattern[sizeof(sv.pattern) - 1] = 0;
			sv.length = length;

			for (int j = 0; j < length; j++)
				sv.base[j] = ls->map[j];
		}

		if (scale == 1.0f && g_flApplied == 1.0f)
			continue; // nothing to change

		// the same pattern sent again resets the values: they are simply set again here
		for (int j = 0; j < length; j++)
			ls->map[j] = sv.base[j] * scale;
	}

	g_flApplied = scale;
}
