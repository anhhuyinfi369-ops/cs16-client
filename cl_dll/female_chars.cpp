/*
female_chars.cpp -- female characters (models whose name ends with "_w", e.g. sas_w)

A player whose model name ends with "_w" (models/player/sas_w/sas_w.mdl) is a female
character. The server gives the model (see regamedll_patch/), the client uses it for:
  - female hands in the view models (cl_hand_auto 1, see StudioModelRenderer.cpp)
  - models/v_knife_w.mdl instead of models/v_knife.mdl (StudioModelRenderer.cpp)
  - radio messages from radio_w/ instead of radio/ (hud/radio.cpp)
  - footsteps from player_w/ instead of player/ (pm_shared.cpp, the server sends
    the physinfo key "fm" 1 for female players)

This program is free software; you can redistribute it and/or modify it
under the terms of the GNU General Public License as published by the
Free Software Foundation; either version 2 of the License, or (at
your option) any later version.
*/
#include "hud.h"
#include "cl_util.h"
#include "pm_shared.h"
#include "com_model.h"
#include "event_api.h"
#include <string.h>
#include <stdio.h>
#include <ctype.h>

bool CL_ModelIsFemale( const char *model )
{
	if( !model )
		return false;

	size_t len = strlen( model );

	if( len >= 4 && !stricmp( model + len - 4, ".mdl" )) // in case a path is given
		len -= 4;

	return len > 2 && model[len - 2] == '_' && ( model[len - 1] == 'w' || model[len - 1] == 'W' );
}

bool CL_IsFemalePlayer( int index )
{
	if( index < 1 || index > MAX_PLAYERS || index > gEngfuncs.GetMaxClients() )
		return false;

	return CL_ModelIsFemale( gEngfuncs.PlayerInfo_ValueForKey( index, "model" ));
}

// player whose eyes we look through (us, or the one we spectate in first person)
int CL_ViewPlayerIndex( void )
{
	if( g_iUser1 == OBS_IN_EYE && g_iUser2 > 0 )
		return g_iUser2;

	cl_entity_t *local = gEngfuncs.GetLocalPlayer();
	return local ? local->index : 0;
}

bool CL_ViewPlayerIsFemale( void )
{
	return CL_IsFemalePlayer( CL_ViewPlayerIndex( ));
}

// ---- radio_w/ for radio messages of female players ----
// The server sends a sentence name ("%!MRAD_GO"), sound/sentences.txt says which file it
// is ("MRAD_GO radio/com_go"). For a female sender radio/ is changed to radio_w/.
// If the radio_w/ file is missing, the normal radio/ sound is played.

static bool SoundFileExists( const char *sample )
{
	struct cacheEntry_t { char name[64]; bool exists; };
	static cacheEntry_t cache[256];
	static int numCache = 0;

	for( int i = 0; i < numCache; i++ )
	{
		if( !stricmp( cache[i].name, sample ))
			return cache[i].exists;
	}

	char path[96];
	snprintf( path, sizeof( path ), "sound/%s", sample );

	byte *file = gEngfuncs.COM_LoadFile( path, 5, NULL );
	bool exists = file != NULL;
	if( file )
		gEngfuncs.COM_FreeFile( file );

	if( numCache < (int)( sizeof( cache ) / sizeof( cache[0] )))
	{
		strncpy( cache[numCache].name, sample, sizeof( cache[0].name ) - 1 );
		cache[numCache].name[sizeof( cache[0].name ) - 1] = 0;
		cache[numCache].exists = exists;
		numCache++;
	}

	return exists;
}

// finds "name" in sound/sentences.txt and writes its first sound (with .wav) to out
static bool SentenceFirstSound( const char *name, char *out, size_t size )
{
	static char *s_pSentences = NULL;
	static bool s_bTried = false;

	if( !s_bTried )
	{
		s_bTried = true;

		int len = 0;
		byte *file = gEngfuncs.COM_LoadFile( "sound/sentences.txt", 5, &len );
		if( file && len > 0 )
		{
			s_pSentences = new char[len + 1];
			memcpy( s_pSentences, file, len );
			s_pSentences[len] = 0;
		}
		if( file )
			gEngfuncs.COM_FreeFile( file );
	}

	if( !s_pSentences )
		return false;

	const size_t namelen = strlen( name );
	const char *p = s_pSentences;

	while( *p )
	{
		while( *p == ' ' || *p == '\t' || *p == '\r' || *p == '\n' )
			p++;

		const char *line = p;
		while( *p && *p != '\n' )
			p++;

		if( line[0] == '/' && line[1] == '/' )
			continue;

		if( strnicmp( line, name, namelen ) || ( line[namelen] != ' ' && line[namelen] != '\t' ))
			continue;

		// first word after the name, without (options) and the comma / period at the end
		const char *w = line + namelen;
		while( w < p && ( *w == ' ' || *w == '\t' ))
			w++;

		if( w < p && *w == '(' ) // options before the word
		{
			while( w < p && *w != ')' )
				w++;
			if( w < p ) w++;
			while( w < p && ( *w == ' ' || *w == '\t' ))
				w++;
		}

		size_t n = 0;
		while( w + n < p && !isspace( (unsigned char)w[n] ) && w[n] != '(' && w[n] != ',' && w[n] != '.' )
			n++;

		if( !n || n + 5 > size )
			return false;

		memcpy( out, w, n );
		out[n] = 0;
		strncat( out, ".wav", size - n - 1 );
		return true;
	}

	return false;
}

// msg: sentence from SendAudio ("%!MRAD_GO" or a file name like "radio/go.wav")
bool CL_PlayFemaleRadio( const char *msg, int pitch )
{
	char sample[96];

	if( msg[0] == '%' )
		msg++;

	if( msg[0] == '!' )
	{
		if( !SentenceFirstSound( msg + 1, sample, sizeof( sample )))
			return false;
	}
	else
	{
		strncpy( sample, msg, sizeof( sample ) - 1 );
		sample[sizeof( sample ) - 1] = 0;
	}

	if( strnicmp( sample, "radio/", 6 ))
		return false;

	char female[104];
	snprintf( female, sizeof( female ), "radio_w/%s", sample + 6 );

	if( !SoundFileExists( female ))
		return false;

	gEngfuncs.pfnPlaySoundVoiceByName( female, 1.0f, pitch );
	return true;
}

// ---- player_w/ footsteps (pm_shared.cpp) ----
// "player/pl_step1.wav" -> "player_w/pl_step1.wav" if that file exists
const char *PM_FemalePlayerSound( const char *sample )
{
	static char buf[4][96];
	static int idx = 0;

	if( strnicmp( sample, "player/", 7 ))
		return sample;

	char *out = buf[idx];
	idx = ( idx + 1 ) & 3;

	snprintf( out, sizeof( buf[0] ), "player_w/%s", sample + 7 );

	return SoundFileExists( out ) ? out : sample;
}

// pm_shared.cpp: is the player that moves (pmove->player_index + 1) a female character?
// Used when the server did not send the physinfo key "fm".
bool PM_IsFemalePlayer( int playerIndex )
{
	return CL_IsFemalePlayer( playerIndex );
}

// ---- female_info: console check of the female character feature ----
// Shows if we are seen as a female character and which radio_w/ / player_w/ files
// the game finds (a missing file = the normal male sound is played).
static void FemaleInfoCheck( const char *sample )
{
	char path[128];
	snprintf( path, sizeof( path ), "sound/%s", sample );

	byte *file = gEngfuncs.COM_LoadFile( path, 5, NULL );
	if( file )
		gEngfuncs.COM_FreeFile( file );

	gEngfuncs.Con_Printf( "  %-36s %s\n", path, file ? "OK" : "MISSING (male sound is used)" );
}

static void Cmd_FemaleInfo( void )
{
	const int index = CL_ViewPlayerIndex();
	const char *model = gEngfuncs.PlayerInfo_ValueForKey( index, "model" );
	const char *fm = gEngfuncs.PhysInfo_ValueForKey( "fm" );

	gEngfuncs.Con_Printf( "female characters:\n" );
	gEngfuncs.Con_Printf( "  player %d, model \"%s\" -> %s\n", index, model ? model : "",
		CL_IsFemalePlayer( index ) ? "FEMALE" : "male (model name must end with _w)" );
	gEngfuncs.Con_Printf( "  physinfo fm = \"%s\" (1 = server knows it is female)\n", fm ? fm : "" );

	cvar_t *pAuto = gEngfuncs.pfnGetCvarPointer( "cl_hand_auto" );
	cvar_t *pFemale = gEngfuncs.pfnGetCvarPointer( "cl_hand_female" );
	gEngfuncs.Con_Printf( "  cl_hand_auto %g, cl_hand_female %g\n", pAuto ? pAuto->value : -1.0f, pFemale ? pFemale->value : -1.0f );

	gEngfuncs.Con_Printf( "radio (sound/sentences.txt -> radio_w/):\n" );
	static const char *s_radio[] = { "MRAD_GO", "MRAD_AFFIRM", "MRAD_FIREINHOLE", "MRAD_ENEMYDOWN" };
	for( size_t i = 0; i < sizeof( s_radio ) / sizeof( s_radio[0] ); i++ )
	{
		char sample[96];
		if( !SentenceFirstSound( s_radio[i], sample, sizeof( sample )))
		{
			gEngfuncs.Con_Printf( "  %s: not in sound/sentences.txt\n", s_radio[i] );
			continue;
		}
		if( strnicmp( sample, "radio/", 6 ))
		{
			gEngfuncs.Con_Printf( "  %s -> %s (not in radio/, no female version)\n", s_radio[i], sample );
			continue;
		}
		char female[104];
		snprintf( female, sizeof( female ), "radio_w/%s", sample + 6 );
		FemaleInfoCheck( female );
	}

	gEngfuncs.Con_Printf( "footsteps (player_w/):\n" );
	FemaleInfoCheck( "player_w/pl_step1.wav" );
	FemaleInfoCheck( "player_w/pl_step2.wav" );
	FemaleInfoCheck( "player_w/pl_metal1.wav" );
	FemaleInfoCheck( "player_w/pl_dirt1.wav" );
}

void CL_FemaleCharsInit( void )
{
	static bool bDone = false;
	if( bDone )
		return;
	bDone = true;

	gEngfuncs.pfnAddCommand( "female_info", Cmd_FemaleInfo );
}

// ---- class menu: the preview model holds a rifle ----
// The engine draws the menu preview itself. To get the rifle (models/p_m4a1.mdl /
// p_ak47.mdl) the menu draws the preview as a player with a weapon model, like a player
// in the game. For that it needs, from us:
//   _cl_menu_slot  a free player slot (number 1..maxclients) whose player info is empty,
//                  so the engine keeps the preview model instead of a player's model
//   _cl_menu_m4a1  model index of models/p_m4a1.mdl (0 = not loaded)
//   _cl_menu_ak47  model index of models/p_ak47.mdl
static void SetMenuCvar( cvar_t *&cv, const char *name, int value )
{
	if( !cv )
		cv = CVAR_CREATE( name, "0", 0 );
	if( cv && (int)cv->value != value )
		gEngfuncs.Cvar_SetValue( name, value );
}

void CL_UpdateMenuFollowIndex( void )
{
	static cvar_t *pSlot, *pM4, *pAk;
	static float lastTime = -100.0f;

	// once a second is enough (the time goes back on a new map: then at once)
	float now = gEngfuncs.GetClientTime();
	if( now >= lastTime && now - lastTime < 1.0f )
		return;
	lastTime = now;

	int slot = 0;
	for( int i = gEngfuncs.GetMaxClients(); i >= 1 && i <= MAX_PLAYERS; i-- )
	{
		const char *model = gEngfuncs.PlayerInfo_ValueForKey( i, "model" );
		const char *name = gEngfuncs.PlayerInfo_ValueForKey( i, "name" );
		if(( !model || !model[0] ) && ( !name || !name[0] ))
		{
			slot = i;
			break;
		}
	}

	SetMenuCvar( pSlot, "_cl_menu_slot", slot );
	SetMenuCvar( pM4, "_cl_menu_m4a1", gEngfuncs.pEventAPI->EV_FindModelIndex( "models/p_m4a1.mdl" ));
	SetMenuCvar( pAk, "_cl_menu_ak47", gEngfuncs.pEventAPI->EV_FindModelIndex( "models/p_ak47.mdl" ));
}
