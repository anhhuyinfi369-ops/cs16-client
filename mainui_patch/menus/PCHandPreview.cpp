/*
PCHandPreview.cpp -- picture preview for the "CSO hands" tab of Advanced Settings

Shows the hand texture that goes with the current choice:
  tattoo chosen : models/texture/hands/<tattoo>_<Man|Girl>_Short_512x512.bmp
  no tattoo     : models/texture/#512512cso_highq_hand_512.bmp (male)
                  models/texture/#512512cso_girl_hand.bmp      (female)
Male or female follows cl_hand_female, the tattoo cl_hand_tattoo_m / cl_hand_tattoo_f.
*/

#include "extdll_menu.h"
#include "BaseMenu.h"
#include <stdio.h>
#include <string.h>

static char s_szPicPath[256] = "";
static HIMAGE s_hPic = 0;

// tattoo file name from a cvar ("" / "0" / bad characters = no tattoo)
static void TattooName( const char *cvar, char *out, size_t size )
{
	const char *v = EngFuncs::GetCvarString( cvar );
	out[0] = 0;
	if( !v || !v[0] || !strcmp( v, "0" ))
		return;
	size_t k = 0;
	for( const char *c = v; *c && k < size - 1; c++ )
	{
		if(( *c >= 'a' && *c <= 'z' ) || ( *c >= 'A' && *c <= 'Z' ) || ( *c >= '0' && *c <= '9' ) || *c == '_' || *c == '-' )
			out[k++] = *c;
		else
		{
			k = 0;
			break;
		}
	}
	out[k] = 0;
}

// path of the picture for the current choice
const char *PC_HandPreviewPath( void )
{
	static char path[256];
	const bool female = EngFuncs::GetCvarFloat( "cl_hand_female" ) > 0.0f;
	char tat[64];
	TattooName( female ? "cl_hand_tattoo_f" : "cl_hand_tattoo_m", tat, sizeof( tat ));
	if( tat[0] )
		snprintf( path, sizeof( path ), "models/texture/hands/%s_%s_Short_512x512.bmp", tat, female ? "Girl" : "Man" );
	else
		snprintf( path, sizeof( path ), female ? "models/texture/#512512cso_girl_hand.bmp" : "models/texture/#512512cso_highq_hand_512.bmp" );
	return path;
}

// x, y, w, h: screen pixels (square works best). Returns false when the picture is missing.
bool PC_DrawHandPreview( int x, int y, int w, int h )
{
	const char *path = PC_HandPreviewPath();

	if( strcmp( path, s_szPicPath ) || !s_hPic )
	{
		strncpy( s_szPicPath, path, sizeof( s_szPicPath ) - 1 );
		s_szPicPath[sizeof( s_szPicPath ) - 1] = 0;
		s_hPic = EngFuncs::FileExists( s_szPicPath ) ? EngFuncs::PIC_Load( s_szPicPath ) : 0;
	}

	if( !s_hPic )
	{
		s_szPicPath[0] = 0; // look again next frame (the file may be added later)
		return false;
	}

	// keep the picture's shape inside the box
	int pw = EngFuncs::PIC_Width( s_hPic ), ph = EngFuncs::PIC_Height( s_hPic );
	if( pw > 0 && ph > 0 )
	{
		int dw = w, dh = w * ph / pw;
		if( dh > h ) { dh = h; dw = h * pw / ph; }
		x += ( w - dw ) / 2;
		y += ( h - dh ) / 2;
		w = dw;
		h = dh;
	}

	EngFuncs::PIC_Set( s_hPic, 255, 255, 255, 255 );
	EngFuncs::PIC_Draw( x, y, w, h );
	return true;
}
