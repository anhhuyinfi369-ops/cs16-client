/*
PCSkinStage.cpp -- [cs16-gunskin] files and the live picture of the gun skin designer, see PCSkin.h

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include <algorithm>
#include <chrono>
#include <ctype.h>
#include <map>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "PCSkin.h"

static double Now( void ) // seconds
{
	return std::chrono::duration<double>( std::chrono::steady_clock::now().time_since_epoch( )).count();
}

// ---------------------------------------------------------------------------
// pictures
// ---------------------------------------------------------------------------
static std::map<std::string, HIMAGE> s_pics;

// Files that are still .tga, see Skin_FindOld. Everything here asks for the .png.
static std::vector<std::string> s_old;
static bool s_bPacking = false;   // the last one of s_old is being packed
static std::string OldName( const std::string &png )
{
	return png.size() > 4 && png[0] != '#' ? png.substr( 0, png.size() - 4 ) + ".tga" : std::string();
}
static bool IsOld( const std::string &tga ) { return std::find( s_old.begin(), s_old.end(), tga ) != s_old.end(); }
static std::string Real( const char *path ) // the file that is there
{
	const std::string tga = s_old.empty() ? std::string() : OldName( path );
	return !tga.empty() && IsOld( tga ) ? tga : std::string( path );
}
static void ForgetOld( const std::string &tga )
{
	const std::vector<std::string>::iterator it = std::find( s_old.begin(), s_old.end(), tga );
	if( it == s_old.end( )) return;
	s_bPacking = s_bPacking && it != s_old.end() - 1;
	s_old.erase( it );
}

static bool SaveFile( const char *png, const std::vector<skByte> &data )
{
	if( !EngFuncs::COM_SaveFile( png, &data[0], (int)data.size( ))) return false;
	const std::string tga = OldName( png );
	if( IsOld( tga ))
	{
		EngFuncs::DeleteFile( tga.c_str( ));
		ForgetOld( tga );
	}
	return true;
}

HIMAGE Skin_Pic( const char *path )
{
	std::map<std::string, HIMAGE>::iterator it = s_pics.find( path );
	if( it != s_pics.end( )) return it->second;
	return s_pics[path] = EngFuncs::PIC_Load( Real( path ).c_str( ));
}

void Skin_FreePic( const char *path )
{
	std::map<std::string, HIMAGE>::iterator it = s_pics.find( path );
	if( it == s_pics.end( )) return;
	if( it->second ) EngFuncs::PIC_Free( Real( path ).c_str( ));
	s_pics.erase( it );
}

bool Skin_PicReady( const char *path ) { return s_pics.count( path ) != 0; }

void Skin_FreePics( void )
{
	for( std::map<std::string, HIMAGE>::iterator it = s_pics.begin(); it != s_pics.end(); ++it )
		if( it->second ) EngFuncs::PIC_Free( Real( it->first.c_str( )).c_str( ));
	s_pics.clear();
}

HIMAGE Skin_Upload( const char *name, const skByte *rgba, int w, int h )
{
	std::vector<skByte> tga;
	Sk_WriteTGA( rgba, w, h, true, false, tga );
	EngFuncs::PIC_Free( name );
	return EngFuncs::PIC_Load( name, &tga[0], (int)tga.size( ));
}

// blue grey, lighter in the lower middle
void Skin_Background( int x, int y, int w, int h )
{
	static const char *name = "#skin_back.tga";
	HIMAGE &pic = s_pics[name];
	if( !pic )
	{
		std::vector<skByte> px( 64 * 32 * 4 );
		for( int i = 0; i < 64 * 32; i++ )
		{
			const float dx = ( i % 64 - 31.5f ) / 32, dy = ( i / 64 - 20 ) / 20.0f;
			const float k = std::max( 0.0f, 1 - ( dx * dx * .8f + dy * dy ) * .75f );
			px[i * 4] = (skByte)( 58 + 36 * k );
			px[i * 4 + 1] = (skByte)( 62 + 39 * k );
			px[i * 4 + 2] = (skByte)( 73 + 42 * k );
			px[i * 4 + 3] = 255;
		}
		pic = Skin_Upload( name, &px[0], 64, 32 );
	}
	if( !pic ) { UI_FillRect( x, y, w, h, PackRGBA( 70, 74, 86, 255 )); return; }
	EngFuncs::PIC_Set( pic, 255, 255, 255 );
	EngFuncs::PIC_Draw( x, y, w, h );
}

static bool SavePicture( CSkinGun &gun, const char *path, bool card )
{
	const int w = card ? 320 : 1280, h = card ? 124 : 408;
	std::vector<skByte> px, png;
	gun.Picture( skView_t(), w, h, 2, true, px );
	Sk_WritePNG( &px[0], w, h, png );
	Skin_FreePic( path );
	EngFuncs::PIC_Free( path );
	return SaveFile( path, png );
}

void Skin_PicName( const char *key, const char *model, const char *id, bool card, char *out, int size )
{
	if( id ) snprintf( out, size, DESIGN_DIR "%s_%s.png", id, card ? "card" : "pic" );
	else if( strcmp( model, "0" )) snprintf( out, size, SKINPIC_DIR "%s_%s.png", model, card ? "card" : "pic" );
	else snprintf( out, size, SKINPIC_DIR "gun_%s_%s.png", key, card ? "card" : "pic" );
}

static bool Listed( const char *dir, const char *file )
{
	char mask[96];
	int n = 0;
	snprintf( mask, sizeof( mask ), "%s*", dir );
	char **files = EngFuncs::GetFilesList( mask, &n, false );
	for( int i = 0; files && i < n; i++ )
	{
		const char *s = strrchr( files[i], '/' );
		if( !stricmp( s ? s + 1 : files[i], file )) return true;
	}
	return false;
}

bool Skin_ModelPics( const char *key, const char *model, bool make )
{
	char pic[128], card[128];
	Skin_PicName( key, model, NULL, false, pic, sizeof( pic ));
	Skin_PicName( key, model, NULL, true, card, sizeof( card ));
	if( !make ) return IsOld( OldName( card )) || Listed( SKINPIC_DIR, strrchr( card, '/' ) + 1 );
	CSkinGun gun;
	if( !Skin_LoadGun( gun, key, model, NULL, true )) return false;
	return SavePicture( gun, pic, false ) && SavePicture( gun, card, true );
}

// ---------------------------------------------------------------------------
// files
// ---------------------------------------------------------------------------
static bool ReadPicture( const char *path, skPic_t &out )
{
	int size = 0;
	byte *file = EngFuncs::COM_LoadFile( path, &size );
	if( !file ) return false;
	const bool ok = Sk_Decode( file, size, out );
	EngFuncs::COM_FreeFile( file );
	return ok;
}

// ---- .tga files of the first versions ----
void Skin_FindOld( void )
{
	s_old.clear();
	s_bPacking = false;
	const char *dirs[2] = { SKINPIC_DIR, DESIGN_DIR };
	for( int k = 0; k < 2; k++ )
	{
		int n = 0;
		char **files = EngFuncs::GetFilesList(( std::string( dirs[k] ) + "*" ).c_str(), &n, false );
		for( int i = 0; files && i < n; i++ )
		{
			const char *s = strrchr( files[i], '/' );
			const std::string f( s ? s + 1 : files[i] );
			if( f.size() > 4 && f.size() < 80 && !strcmp( f.c_str() + f.size() - 4, ".tga" )) s_old.push_back( dirs[k] + f );
		}
	}
	std::sort( s_old.begin(), s_old.end( ));
	s_old.erase( std::unique( s_old.begin(), s_old.end( )), s_old.end( ));
}

// The .tga is deleted only when the .png is on the disk, byte for byte.
int Skin_PackOld( void )
{
	static skPng_t png;
	if( s_old.empty( )) return 0;
	const std::string tga = s_old.back(), name = tga.substr( 0, tga.size() - 4 ) + ".png";
	if( !s_bPacking )
	{
		skPic_t p;
		if( !ReadPicture( tga.c_str(), p ))
		{
			s_old.pop_back(); // not one of ours
			return (int)s_old.size();
		}
		png.Begin( &p.rgba[0], p.w, p.h );
		s_bPacking = true;
		return (int)s_old.size();
	}
	const double end = Now() + .005;
	bool done = false;
	while( !done && Now() < end ) done = png.Step();
	if( !done ) return (int)s_old.size();

	s_bPacking = false;
	bool ok = EngFuncs::COM_SaveFile( name.c_str(), &png.out[0], (int)png.out.size( )) != 0;
	int size = 0;
	byte *file = ok ? EngFuncs::COM_LoadFile( name.c_str(), &size ) : NULL;
	ok = file && size == (int)png.out.size() && !memcmp( file, &png.out[0], size );
	if( file ) EngFuncs::COM_FreeFile( file );
	if( !ok ) // the disk is full?
	{
		EngFuncs::DeleteFile( name.c_str( ));
		s_old.clear();
		return 0;
	}
	Skin_FreePic( name.c_str( )); // while it is still known by its old name
	EngFuncs::DeleteFile( tga.c_str( ));
	s_old.pop_back();
	return (int)s_old.size();
}

// a texture "#name" of a model is a picture in models/texture/, see the client library
static std::string s_modelBase;

static bool FindOutside( const char *name, skPic_t &out )
{
	std::string base( name );
	const size_t dot = base.rfind( '.' );
	if( dot != std::string::npos ) base.erase( dot );
	static const char *exts[] = { ".bmp", ".tga", ".png" };
	for( int shorter = 0; shorter < 2; shorter++ )
	{
		if( shorter )
		{
			if( base.size() < 8 || base[0] != '#' || !isdigit( (skByte)base[1] )) break;
			base.erase( 0, 7 );
		}
		for( int i = 0; i < 6; i++ )
		{
			const std::string path = "models/texture/" + ( i < 3 ? s_modelBase + "/" : std::string( )) + base + exts[i % 3];
			if( EngFuncs::FileExists( path.c_str( )) && ReadPicture( path.c_str(), out )) return true;
		}
	}
	return false;
}

struct designFile_t
{
	skinInfo_t info;
	skDesign_t design;
	bool paintOver; // strokes were saved
};

static bool ReadDesign( const char *id, designFile_t &d )
{
	char path[128];
	int size = 0;
	memset( &d.info, 0, sizeof( d.info ));
	d.design.Reset();
	d.paintOver = false;
	Q_strncpy( d.info.id, id, sizeof( d.info.id ));
	Q_strncpy( d.info.model, "0", sizeof( d.info.model ));
	snprintf( path, sizeof( path ), DESIGN_DIR "%s.txt", id );
	byte *file = EngFuncs::COM_LoadFile( path, &size );
	if( !file ) return false;
	const std::string text( (const char *)file, size );
	EngFuncs::COM_FreeFile( file );
	for( size_t p = 0; p < text.size(); )
	{
		size_t e = text.find( '\n', p );
		if( e == std::string::npos ) e = text.size();
		std::string line = text.substr( p, e - p );
		p = e + 1;
		while( !line.empty() && ( line[line.size() - 1] == '\r' || line[line.size() - 1] == ' ' )) line.erase( line.size() - 1 );
		const size_t sp = line.find( ' ' );
		if( sp == std::string::npos ) continue;
		const std::string word = line.substr( 0, sp ), rest = line.substr( sp + 1 );
		const char *r = rest.c_str();
		if( word == "name" ) Q_strncpy( d.info.name, r, sizeof( d.info.name ));
		else if( word == "gun" ) Q_strncpy( d.info.gun, r, sizeof( d.info.gun ));
		else if( word == "model" ) Q_strncpy( d.info.model, r, sizeof( d.info.model ));
		else if( word == "pattern" )
		{
			d.design.pattern = 0;
			for( int i = 0; i < SKP_COUNT; i++ ) if( rest == g_skPatternNames[i] ) d.design.pattern = i;
		}
		else if( word == "solid" ) d.design.solid = (unsigned int)strtoul( r, NULL, 16 ) | 0xFF000000u;
		else if( word == "colors" )
		{
			float v[5];
			if( sscanf( r, "%f %f %f %f %f", v, v + 1, v + 2, v + 3, v + 4 ) != 5 ) continue;
			d.design.hue = v[0]; d.design.sat = v[1]; d.design.val = v[2]; d.design.scale = v[3]; d.design.keep = v[4];
		}
		else if( word == "sticker" && d.design.layers.size() < 64 )
		{
			skLayer_t l;
			int flip, show, n = 0;
			if( sscanf( r, "%f %f %f %f %f %d %d %n", &l.x, &l.z, &l.size, &l.rot, &l.alpha, &flip, &show, &n ) < 7 || !n ) continue;
			l.flip = flip != 0;
			l.show = show != 0;
			l.src = rest.substr( n );
			d.design.layers.push_back( l );
		}
		else if( word == "paint" )
		{
			skLayer_t l;
			l.type = SKL_PAINT;
			l.show = atoi( r ) != 0;
			d.design.layers.push_back( l );
			d.paintOver = true;
		}
	}
	return d.info.gun[0] != 0;
}

void Skin_List( std::vector<skinInfo_t> &out )
{
	std::vector<std::pair<std::string, int> > ids;
	int n = 0;
	out.clear();
	char **files = EngFuncs::GetFilesList( DESIGN_DIR "*", &n, false );
	for( int i = 0; files && i < n; i++ )
	{
		const char *s = strrchr( files[i], '/' );
		std::string f( s ? s + 1 : files[i] );
		if( f.size() < 5 || f.size() > 30 || stricmp( f.c_str() + f.size() - 4, ".txt" )) continue;
		f.erase( f.size() - 4 );
		const size_t bar = f.rfind( '_' );
		ids.push_back( std::make_pair( f, bar == std::string::npos ? 0 : atoi( f.c_str() + bar + 1 )));
	}
	std::sort( ids.begin(), ids.end( ));
	ids.erase( std::unique( ids.begin(), ids.end( )), ids.end( ));
	std::sort( ids.begin(), ids.end(), []( const std::pair<std::string, int> &a, const std::pair<std::string, int> &b ) { return a.second != b.second ? a.second < b.second : a.first < b.first; } );
	for( size_t i = 0; i < ids.size(); i++ )
	{
		designFile_t d;
		if( ReadDesign( ids[i].first.c_str(), d )) out.push_back( d.info );
	}
}

static void TellClient( void );

void Skin_Delete( const char *id )
{
	int n = 0;
	std::vector<std::string> gone;
	char **files = EngFuncs::GetFilesList( DESIGN_DIR "*", &n, false );
	const size_t len = strlen( id );
	for( int i = 0; files && i < n; i++ )
	{
		const char *s = strrchr( files[i], '/' );
		s = s ? s + 1 : files[i];
		if( !strnicmp( s, id, len ) && ( s[len] == '_' || !stricmp( s + len, ".txt" ))) gone.push_back( s );
	}
	for( size_t i = 0; i < gone.size(); i++ )
	{
		const std::string path = DESIGN_DIR + gone[i];
		if( path.size() > 4 && !stricmp( path.c_str() + path.size() - 4, ".tga" )) Skin_FreePic(( path.substr( 0, path.size() - 4 ) + ".png" ).c_str( ));
		else Skin_FreePic( path.c_str( ));
		ForgetOld( path );
		EngFuncs::DeleteFile( path.c_str( ));
	}
	TellClient();
}

// A model, also one that keeps its pictures in a second file <name>t.mdl: put together the way
// the engine does it.
static bool ReadModel( const char *path, std::vector<skByte> &out )
{
	int size = 0;
	byte *file = EngFuncs::COM_LoadFile( path, &size );
	if( !file ) return false;
	out.assign( file, file + size );
	EngFuncs::COM_FreeFile( file );
	int numTex = 1;
	if( size >= 244 ) memcpy( &numTex, &out[180], 4 );
	if( numTex ) return true;

	std::string t( path );
	t.insert( t.size() - 4, "T" );
	file = EngFuncs::COM_LoadFile( t.c_str(), &size );
	if( !file )
	{
		t[t.size() - 5] = 't';
		file = EngFuncs::COM_LoadFile( t.c_str(), &size );
	}
	if( !file ) return true;
	int head[6] = { 0 }; // numtextures, textureindex, texturedataindex, numskinref, numskinfamilies, skinindex
	if( size >= 244 && !memcmp( file, "IDST", 4 )) memcpy( head, file + 180, sizeof( head ));
	if( head[0] > 0 && head[0] <= 256 && head[1] >= 0 && head[1] <= size - head[0] * 80 && head[5] >= 0 && head[5] <= size )
	{
		while( out.size() & 3 ) out.push_back( 0 );
		const int at = (int)out.size();
		out.insert( out.end(), file, file + size );
		for( int i = 0; i < head[0]; i++ )
		{
			int ofs;
			skByte *p = &out[at + head[1] + i * 80 + 76];
			memcpy( &ofs, p, 4 );
			if( ofs >= 0 && ofs <= size ) ofs += at;
			memcpy( p, &ofs, 4 );
		}
		head[1] += at;
		head[2] += at;
		head[5] += at;
		memcpy( &out[180], head, sizeof( head ));
	}
	EngFuncs::COM_FreeFile( file );
	return true;
}

bool Skin_LoadGun( CSkinGun &gun, const char *key, const char *model, const char *id, bool onlyLook )
{
	char path[128];
	int size = 0;
	designFile_t d;
	const bool have = id && ReadDesign( id, d );
	if( have ) model = d.info.model;
	const bool knife = !strcmp( key, SKIN_KNIFE );
	if( strcmp( model, "0" )) snprintf( path, sizeof( path ), "%s%s.mdl", knife ? "models/knife/" : SKIN_DIR, model );
	else snprintf( path, sizeof( path ), "models/v_%s.mdl", key );

	std::vector<skByte> mdl;
	byte *file;
	if( !ReadModel( path, mdl ))
	{
		gun.Clear();
		gun.szError = "The model of this gun was not found";
		return false;
	}
	s_modelBase = strrchr( path, '/' ) + 1;
	s_modelBase.erase( s_modelBase.size() - 4 );
	const bool ok = gun.Load( mdl.empty() ? NULL : &mdl[0], (int)mdl.size(), FindOutside, knife ? CSkinGun::KNIFE : CSkinGun::GUN, onlyLook );
	if( !ok || !have ) return ok;

	gun.design = d.design;
	if( d.paintOver )
	{
		snprintf( path, sizeof( path ), DESIGN_DIR "%s_paint.png", id );
		file = EngFuncs::COM_LoadFile( Real( path ).c_str(), &size );
		if( file )
		{
			gun.LoadPaint( file, size );
			EngFuncs::COM_FreeFile( file );
		}
	}
	for( size_t i = 0; i < gun.design.layers.size(); i++ )
	{
		skLayer_t &l = gun.design.layers[i];
		if( l.type == SKL_STICKER ) l.pic = Skin_StickerPic( gun, l.src.c_str( ));
	}
	gun.Changed();
	return true;
}

// The pictures of the design for the model in the hands of the player seen from outside (p_) and
// for the one on the ground (w_). Their lines for the .txt are added to txt.
static bool SaveOuter( CSkinGun &gun, const skinInfo_t &info, std::string &txt )
{
	const bool knife = !strcmp( info.gun, SKIN_KNIFE ), usual = !strcmp( info.model, "0" );
	bool ok = true;
	for( int k = 0; k < 2; k++ )
	{
		const char kind = k ? 'w' : 'p';
		char path[128];
		std::vector<skByte> mdl;
		// a skin from outside may bring its own ones: v_name.mdl, p_name.mdl, w_name.mdl
		bool have = false;
		if( !usual && !strnicmp( info.model, "v_", 2 ))
		{
			snprintf( path, sizeof( path ), "%s%c_%s.mdl", knife ? "models/knife/" : SKIN_DIR, kind, info.model + 2 );
			have = ReadModel( path, mdl );
		}
		if( !have )
		{
			snprintf( path, sizeof( path ), "models/%c_%s.mdl", kind, info.gun );
			have = ReadModel( path, mdl );
		}
		CSkinGun outer;
		s_modelBase = strrchr( path, '/' ) + 1;
		s_modelBase.erase( s_modelBase.size() - 4 );
		if( !have || mdl.empty() || !outer.Load( &mdl[0], (int)mdl.size(), FindOutside, CSkinGun::OUTER, false, 512 * 512 ))
		{
			txt += std::string( 1, kind ) + "_model -\n"; // looked for, not there
			continue;
		}
		outer.Follow( gun );
		txt += std::string( 1, kind ) + "_model " + path + "\n" + kind + "_textures";
		for( size_t i = 0; i < outer.tex.size(); i++ )
		{
			std::vector<skByte> png;
			snprintf( path, sizeof( path ), " %d", outer.tex[i].number );
			txt += path;
			snprintf( path, sizeof( path ), DESIGN_DIR "%s_%c%d.png", info.id, kind, outer.tex[i].number );
			outer.BakeTexture( (int)i, png );
			ok &= SaveFile( path, png );
		}
		txt += "\n";
	}
	return ok;
}

// The client library cannot look into a folder: the names of the designs, for the guns of the bots.
bool Skin_WriteList( const char *models )
{
	static std::string s_models;
	if( models ) s_models = models;
	int n = 0, size = 0;
	std::string txt;
	std::vector<std::string> ids;
	char **files = EngFuncs::GetFilesList( DESIGN_DIR "*", &n, false );
	for( int i = 0; files && i < n; i++ )
	{
		const char *s = strrchr( files[i], '/' );
		std::string f( s ? s + 1 : files[i] );
		if( f.size() < 5 || f.size() > 30 || stricmp( f.c_str() + f.size() - 4, ".txt" )) continue;
		ids.push_back( f.substr( 0, f.size() - 4 ));
	}
	std::sort( ids.begin(), ids.end( ));
	for( size_t i = 0; i < ids.size(); i++ )
		if( !i || ids[i] != ids[i - 1] ) txt += ids[i] + "\n";
	txt += s_models;
	byte *old = EngFuncs::COM_LoadFile( DESIGN_LIST, &size );
	const bool same = old ? size == (int)txt.size() && !memcmp( old, txt.data(), size ) : txt.empty();
	if( old ) EngFuncs::COM_FreeFile( old );
	if( !same ) EngFuncs::COM_SaveFile( DESIGN_LIST, txt.c_str(), (int)txt.size( ));
	return !same;
}

static void TellClient( void ) // it reads the pictures again
{
	Skin_WriteList();
	EngFuncs::CvarSetValue( "_cl_skin_rev", EngFuncs::GetCvarFloat( "_cl_skin_rev" ) + 1 );
}

static bool ReadText( const char *id, std::string &txt )
{
	char path[128];
	int size = 0;
	snprintf( path, sizeof( path ), DESIGN_DIR "%s.txt", id );
	byte *file = EngFuncs::COM_LoadFile( path, &size );
	if( !file ) return false;
	txt.assign( (const char *)file, size );
	EngFuncs::COM_FreeFile( file );
	return true;
}

bool Skin_NeedsOuter( const char *id )
{
	std::string txt;
	return ReadText( id, txt ) && txt.find( "\nw_model " ) == std::string::npos;
}

bool Skin_MakeOuter( const char *id )
{
	char path[128];
	std::string txt;
	skinInfo_t info;
	CSkinGun gun;
	if( !ReadText( id, txt ) || !Skin_Info( id, info ) || !Skin_LoadGun( gun, info.gun, "0", id )) return false;
	if( txt.empty() || txt[txt.size() - 1] != '\n' ) txt += "\n";
	SaveOuter( gun, info, txt );
	snprintf( path, sizeof( path ), DESIGN_DIR "%s.txt", id );
	const bool ok = EngFuncs::COM_SaveFile( path, txt.c_str(), (int)txt.size( )) != 0;
	TellClient();
	return ok;
}

bool Skin_Save( CSkinGun &gun, skinInfo_t &info )
{
	char path[128];
	if( !info.id[0] )
	{
		// first number that is free
		std::vector<int> used;
		int n = 0;
		char **files = EngFuncs::GetFilesList( DESIGN_DIR "*", &n, false );
		const size_t len = strlen( info.gun );
		for( int i = 0; files && i < n; i++ )
		{
			const char *s = strrchr( files[i], '/' );
			s = s ? s + 1 : files[i];
			if( !strnicmp( s, info.gun, len ) && s[len] == '_' ) used.push_back( atoi( s + len + 1 ));
		}
		int k = 1;
		while( std::find( used.begin(), used.end(), k ) != used.end( )) k++;
		snprintf( info.id, sizeof( info.id ), "%s_%d", info.gun, k );
	}

	std::string txt = "// gun skin made in the game, Inventory -> Guns\n";
	char line[256];
	const skDesign_t &d = gun.design;
	const bool paint = gun.HasPaint();
	txt += std::string( "name " ) + info.name + "\ngun " + info.gun + "\nmodel " + info.model + "\ntextures";
	std::vector<skByte> png;
	bool ok = true;
	for( size_t i = 0; i < gun.tex.size(); i++ )
	{
		snprintf( line, sizeof( line ), " %d", gun.tex[i].number );
		txt += line;
		snprintf( path, sizeof( path ), DESIGN_DIR "%s_t%d.png", info.id, gun.tex[i].number );
		gun.BakeTexture( (int)i, png );
		ok &= SaveFile( path, png );
	}
	// the names too: the female knife may have the same pictures in another order
	txt += "\nnames";
	for( size_t i = 0; i < gun.tex.size(); i++ ) txt += ( i ? "|" : " " ) + gun.tex[i].name;
	snprintf( line, sizeof( line ), "\npattern %s\nsolid %06X\ncolors %.1f %.3f %.3f %.3f %.3f\n", g_skPatternNames[d.pattern], d.solid & 0xFFFFFF, d.hue, d.sat, d.val, d.scale, d.keep );
	txt += line;
	for( size_t i = 0; i < d.layers.size(); i++ )
	{
		const skLayer_t &l = d.layers[i];
		if( l.type == SKL_PAINT )
		{
			if( paint ) txt += l.show ? "paint 1\n" : "paint 0\n";
			continue;
		}
		snprintf( line, sizeof( line ), "sticker %.4f %.4f %.4f %.1f %.3f %d %d ", l.x, l.z, l.size, l.rot, l.alpha, l.flip, l.show );
		txt += line + l.src + "\n";
	}
	if( paint )
	{
		snprintf( path, sizeof( path ), DESIGN_DIR "%s_paint.png", info.id );
		gun.SavePaint( png );
		ok &= SaveFile( path, png );
	}
	for( int card = 0; card < 2; card++ )
	{
		Skin_PicName( info.gun, info.model, info.id, card != 0, path, sizeof( path ));
		ok &= SavePicture( gun, path, card != 0 );
	}
	ok &= SaveOuter( gun, info, txt );
	snprintf( path, sizeof( path ), DESIGN_DIR "%s.txt", info.id );
	ok &= EngFuncs::COM_SaveFile( path, txt.c_str(), (int)txt.size( )) != 0;
	TellClient();
	return ok;
}

bool Skin_Info( const char *id, skinInfo_t &info )
{
	designFile_t d;
	if( !ReadDesign( id, d )) return false;
	info = d.info;
	return true;
}

int Skin_StickerPic( CSkinGun &gun, const char *src )
{
	int n = gun.FindPic( src );
	if( n >= 0 ) return n;
	skPic_t p;
	bool ok;
	if( !strncmp( src, "file:", 5 ))
	{
		ok = !strstr( src, ".." ) && ReadPicture(( std::string( STICKER_DIR ) + ( src + 5 )).c_str(), p );
		if( ok ) Sk_Shrink( p, 512 );
	}
	else if( !strncmp( src, "text:", 5 )) ok = Skin_TextPic( src + 5, p );
	else ok = Sk_Sticker( src, p );
	if( !ok ) return -1;
	p.src = src;
	gun.pics.push_back( p );
	return (int)gun.pics.size() - 1;
}

// ---------------------------------------------------------------------------
// words as a sticker: "RRGGBB:words"
// ---------------------------------------------------------------------------
#include "FontManager.h"
#include "BaseFontBackend.h"
#include "FreeTypeFont.h"
#include "StbFont.h"
#include "BitmapFont.h"

#define TEXT_TALL 96

static CBaseFont *TextFont( void )
{
	static CBaseFont *font = NULL;
	if( font ) return font;
	const char *names[2] = { "Tahoma", "Trebuchet MS" };
	for( int i = 0; i < 2 && !font; i++ )
	{
#if defined(MAINUI_USE_FREETYPE)
		font = new CFreeTypeFont();
#elif defined(MAINUI_USE_STB)
		font = new CStbFont();
#else
		font = new CBitmapFont();
#endif
		if( font->Create( names[i], TEXT_TALL, 700, 0, 1.0f, 0, 0, 0, 0 )) break;
		delete font;
		font = NULL;
	}
	return font;
}

bool Skin_TextPic( const char *what, skPic_t &out )
{
	const unsigned int rgb = (unsigned int)strtoul( what, NULL, 16 );
	const char *s = strchr( what, ':' );
	CBaseFont *font = TextFont();
	if( !s || !font ) return false;
	std::vector<int> letters;
	for( s++; *s && letters.size() < 24; )
	{
		const unsigned char c = *s++;
		int ch = c, more = c >= 0xF0 ? 3 : ( c >= 0xE0 ? 2 : ( c >= 0xC0 ? 1 : 0 ));
		if( more ) ch = c & ( 0x3F >> more );
		while( more-- && ( *s & 0xC0 ) == 0x80 ) ch = ch << 6 | ( *s++ & 0x3F );
		if( ch >= 32 ) letters.push_back( ch );
	}
	const int pad = 14, cell = TEXT_TALL * 2, h = font->GetHeight() + 2 * pad;
	int w = 2 * pad;
	for( size_t i = 0; i < letters.size(); i++ )
	{
		int a, b, c;
		font->GetCharABCWidthsNoCache( letters[i], a, b, c );
		w += std::max( 0, a + b + c );
	}
	if( letters.empty() || w > 4096 ) return false;
	skPic_t p;
	p.w = w;
	p.h = h;
	p.rgba.assign( (size_t)w * h * 4, 0 );
	int pen = pad;
	const skByte col[3] = { (skByte)( rgb >> 16 ), (skByte)( rgb >> 8 ), (skByte)rgb };
	for( size_t i = 0; i < letters.size(); i++ )
	{
		int a, b, c;
		std::vector<skByte> g( cell * cell * 4, 0 );
		Size sz( cell, cell ), drawn;
		font->GetCharABCWidthsNoCache( letters[i], a, b, c );
		if( letters[i] != ' ' ) font->GetCharRGBA( letters[i], Point( 0, 0 ), sz, &g[0], drawn );
		// the font has only one thickness: drawn a few times side by side it gets bold
		for( int y = 0; y < cell; y++ )
			for( int x = 0; x < cell; x++ )
			{
				const skByte al = g[( y * cell + x ) * 4 + 3];
				if( !al ) continue;
				for( int k = -2; k <= 2; k++ )
				{
					const int X = pen + a + x + k, Y = pad + y;
					if( X < 0 || X >= w || Y >= h ) continue;
					skByte *o = &p.rgba[( (size_t)Y * w + X ) * 4];
					memcpy( o, col, 3 );
					o[3] = std::max( o[3], al );
				}
			}
		pen += std::max( 0, a + b + c );
	}
	// cut off the empty lines above and below
	int y0 = 0, y1 = h - 1;
	for( ; y0 < h; y0++ ) { bool any = false; for( int x = 0; x < w; x++ ) any |= p.rgba[( (size_t)y0 * w + x ) * 4 + 3] > 60; if( any ) break; }
	for( ; y1 > y0; y1-- ) { bool any = false; for( int x = 0; x < w; x++ ) any |= p.rgba[( (size_t)y1 * w + x ) * 4 + 3] > 60; if( any ) break; }
	if( y0 >= h ) return false;
	y0 = std::max( 0, y0 - pad + 2 );
	y1 = std::min( h - 1, y1 + pad - 2 );
	out.w = w;
	out.h = y1 - y0 + 1;
	out.rgba.assign( p.rgba.begin() + (size_t)y0 * w * 4, p.rgba.begin() + (size_t)( y1 + 1 ) * w * 4 );
	// white letters get a dark red border, dark ones a white one
	Sk_Outline( out, 9, col[0] * 3 + col[1] * 6 + col[2] > 2200 ? SK_RGB( 200, 30, 40 ) : ( col[0] + col[1] + col[2] < 200 ? SK_RGB( 255, 255, 255 ) : SK_RGB( 20, 20, 24 )));
	return true;
}

// ---------------------------------------------------------------------------
// live picture
// ---------------------------------------------------------------------------
CSkinStage::CSkinStage( const char *picName ) : m_szPic( picName ), m_hPic( 0 ), m_x( 0 ), m_y( 0 ), m_w( 1 ), m_h( 1 ), m_iRow( -1 ), m_bDirty( true ), m_flChanged( 0 )
{
}

void CSkinStage::Close( void )
{
	if( m_hPic ) EngFuncs::PIC_Free( m_szPic );
	m_hPic = 0;
	gun.Clear();
	view.Reset();
	m_fast = m_fine = skFrame_t();
	std::vector<skByte>().swap( m_px );
	std::vector<skByte>().swap( m_finePx );
	m_iRow = -1;
	m_bDirty = true;
}

void CSkinStage::Draw( int x, int y, int w, int h )
{
	if( w != m_w || h != m_h ) m_bDirty = true;
	m_x = x;
	m_y = y;
	m_w = std::max( 1, w );
	m_h = std::max( 1, h );
	if( !gun.Loaded( )) return;

	if( m_bDirty )
	{
		const int fw = std::min( w, 720 ), fh = std::max( 1, h * fw / m_w );
		gun.Raster( view, fw, fh, m_fast );
		gun.Shade( m_fast, 0, fh, m_px );
		m_hPic = Skin_Upload( m_szPic, &m_px[0], fw, fh );
		m_bDirty = false;
		m_iRow = -1;
		m_flChanged = Now();
	}
	else if( m_iRow != -2 && Now() - m_flChanged > .15 )
	{
		const int fw = std::min( w, 1200 ), fh = std::max( 1, h * fw / m_w );
		if( m_iRow < 0 )
		{
			gun.Raster( view, fw * 2, fh * 2, m_fine );
			m_finePx.assign( (size_t)m_fine.w * m_fine.h * 4, 0 );
			m_iRow = 0;
		}
		else if( m_iRow < m_fine.h )
		{
			for( const double end = Now() + .006; m_iRow < m_fine.h && Now() < end; m_iRow += 8 )
				gun.Shade( m_fine, m_iRow, m_iRow + 8, m_finePx );
		}
		else
		{
			Sk_Finish( m_finePx, m_fine.w / 2, m_fine.h / 2, 2, true, m_px );
			m_hPic = Skin_Upload( m_szPic, &m_px[0], m_fine.w / 2, m_fine.h / 2 );
			m_iRow = -2;
			std::vector<skByte>().swap( m_finePx );
			m_fine = skFrame_t();
		}
	}
	if( !m_hPic ) return;
	EngFuncs::PIC_Set( m_hPic, 255, 255, 255, 255 );
	EngFuncs::PIC_DrawTrans( x, y, w, h );
}

int CSkinStage::Pick( int sx, int sy ) const
{
	if( !m_fast.w || sx < m_x || sy < m_y || sx >= m_x + m_w || sy >= m_y + m_h ) return -1;
	const int x = ( sx - m_x ) * m_fast.w / m_w, y = ( sy - m_y ) * m_fast.h / m_h;
	return m_fast.texel[std::min( y, m_fast.h - 1 ) * m_fast.w + std::min( x, m_fast.w - 1 )];
}

bool CSkinStage::Place( int sx, int sy, float &gx, float &gz ) const
{
	return gun.Unproject( view, m_w, m_h, (float)( sx - m_x ), (float)( sy - m_y ), gx, gz );
}

bool CSkinStage::ToScreen( const float p[3], float &sx, float &sy ) const
{
	if( !gun.Project( view, m_w, m_h, p, sx, sy )) return false;
	sx += m_x;
	sy += m_y;
	return true;
}

void CSkinStage::Turn( int dx, int dy )
{
	if( view.hand || ( !dx && !dy )) return;
	view.yaw += dx * 200.0f / m_w; // the side that is seen goes with the finger
	view.pitch += dy * 160.0f / m_h;
	while( view.yaw > 180 ) view.yaw -= 360;
	while( view.yaw < -180 ) view.yaw += 360;
	view.pitch = view.pitch < -80 ? -80 : ( view.pitch > 80 ? 80 : view.pitch );
	m_bDirty = true;
}

void CSkinStage::Pan( int dx, int dy )
{
	if( view.hand || ( !dx && !dy )) return;
	float ax, ay, bx, by;
	// how many pixels one gun length is
	const float mid[3] = { 0, 0, 0 };
	skView_t v;
	v.zoom = view.zoom;
	const float to[3] = { mid[0] - gun.Length(), 0, 0 };
	if( !gun.Project( v, m_w, m_h, mid, ax, ay ) || !gun.Project( v, m_w, m_h, to, bx, by )) return;
	const float px = std::max( 1.0f, (float)fabs( bx - ax ));
	view.panX = std::max( -.6f, std::min( .6f, view.panX + dx / px ));
	view.panY = std::max( -.4f, std::min( .4f, view.panY - dy / px ));
	m_bDirty = true;
}

void CSkinStage::Zoom( float k )
{
	if( view.hand ) return;
	view.zoom = std::max( 1.0f, std::min( 8.0f, view.zoom * k ));
	if( view.zoom < 1.01f ) { view.zoom = 1; view.panX = view.panY = 0; }
	m_bDirty = true;
}

// ---------------------------------------------------------------------------
// parts of both windows
// ---------------------------------------------------------------------------
CSkinWindow::CSkinWindow( const char *name, const char *title ) : CPCWindow( name, title, 1000, 450 )
{
	m_fScaleRefH = 316;
	m_iPopup = m_iPopCount = m_popX = m_popY = 0;
	m_iPopHeld = -1;
	Unclip();
}

void CSkinWindow::Clip( int x, int y, int w, int h )
{
	m_clip[0] = x;
	m_clip[1] = y;
	m_clip[2] = x + w;
	m_clip[3] = y + h;
	EngFuncs::PIC_EnableScissor( x, y, w, h );
}

void CSkinWindow::Unclip( void )
{
	m_clip[0] = m_clip[1] = -99999;
	m_clip[2] = m_clip[3] = 99999;
	EngFuncs::PIC_DisableScissor();
}

// the scissor of the engine does not hold for filled boxes
void CSkinWindow::Box( int x, int y, int w, int h, unsigned int color ) const
{
	const int a = std::max( x, m_clip[0] ), b = std::max( y, m_clip[1] ), c = std::min( x + w, m_clip[2] ), d = std::min( y + h, m_clip[3] );
	if( c > a && d > b ) UI_FillRect( a, b, c - a, d - b, color );
}

void CSkinWindow::Edge( int x, int y, int w, int h ) const
{
	const int t = std::max( 2, U( 2 ));
	const unsigned int c = g_pcScheme.accent;
	Box( x, y, w, t, c );
	Box( x, y + h - t, w, t, c );
	Box( x, y, t, h, c );
	Box( x + w - t, y, t, h, c );
}

void CSkinWindow::Back( int x, int y, int w, int h ) const
{
	if( x >= m_clip[0] && y >= m_clip[1] && x + w <= m_clip[2] && y + h <= m_clip[3] ) Skin_Background( x, y, w, h );
	else Box( x, y, w, h, SKC_STAGE );
}

bool CSkinWindow::Flat( float fx, float fy, float fw, float fh, const char *label, bool on, bool enabled )
{
	const pcScheme_t &s = g_pcScheme;
	const int x = X( fx ), y = Y( fy ), w = U( fw ), h = U( fh );
	UI_FillRect( x, y, w, h, on ? s.selBg : SKC_FLAT );
	PC_Text( Font(), x, y, w, h, label, !enabled ? s.textDisabled : ( on ? s.textBright : s.text ), QM_CENTER );
	if( !enabled || Modal() || !ClickedIn( x, y, w, h )) return false;
	in.released = false;
	EngFuncs::PlayLocalSound( uiStatic.sounds[SND_LAUNCH] );
	return true;
}

bool CSkinWindow::Word( float fx, float fy, float fw, float fh, const char *label, bool on )
{
	const pcScheme_t &s = g_pcScheme;
	const int x = X( fx ), y = Y( fy ), w = U( fw ), h = U( fh );
	PC_Text( Font(), x, y, w, h, label, on ? s.accent : s.text, QM_CENTER );
	if( on ) UI_FillRect( x + w / 6, y + h - U( 2 ), w - w / 3, U( 2 ), s.accent );
	if( Modal() || !ClickedIn( x, y, w, h )) return false;
	in.released = false;
	EngFuncs::PlayLocalSound( uiStatic.sounds[SND_LAUNCH] );
	return true;
}

bool CSkinWindow::Scroll( int id, int x, int y, int w, int h, int total, skScroll_t &s, bool sideways, int &tx, int &ty )
{
	const float most = std::max( 0, total - ( sideways ? w : h )) / k;
	bool tap = false;
	if( !Modal() && m_iActive == 0 && PressedIn( x, y, w, h ))
	{
		m_iActive = id;
		s.from = s.pos;
		s.moved = false;
	}
	if( m_iActive == id )
	{
		const int d = sideways ? uiStatic.cursorX - in.px : uiStatic.cursorY - in.py;
		if( abs( d ) > U( 6 )) s.moved = true;
		if( s.moved ) s.pos = s.from - d / k;
		if( !in.down )
		{
			tap = !s.moved;
			m_iActive = 0;
			in.released = false;
		}
	}
	s.pos = std::max( 0.0f, std::min( most, s.pos ));
	if( !tap ) return false;
	tx = in.px - x + ( sideways ? (int)( s.pos * k ) : 0 );
	ty = in.py - y + ( sideways ? 0 : (int)( s.pos * k ));
	return true;
}

void CSkinWindow::Bar( int x, int y, int w, int h, int seen, int total, const skScroll_t &s, bool sideways )
{
	if( total <= seen ) return;
	const int size = sideways ? w : h, len = std::max( U( 16 ), (int)( (float)size * seen / total ));
	const int at = (int)(( size - len ) * std::min( 1.0f, s.pos * k / ( total - seen )));
	UI_FillRect( x, y, w, h, PackRGBA( 42, 47, 40, 255 ));
	if( sideways ) UI_FillRect( x + at, y, len, h, g_pcScheme.borderLight );
	else UI_FillRect( x, y + at, w, len, g_pcScheme.borderLight );
}

void CSkinWindow::Card( int x, int y, int w, int h, const char *name, const char *sub, bool on, int pic[4] )
{
	const pcScheme_t &s = g_pcScheme;
	const int nh = sub ? U( 31 ) : U( 19 );
	Back( x, y, w, h - nh );
	Box( x, y + h - nh, w, nh, SKC_NAME );
	if( sub )
	{
		PC_Text( Font(), x + U( 5 ), y + h - nh - U( 1 ), w - U( 7 ), U( 15 ), sub, s.textDim, QM_LEFT );
		PC_Text( Font(), x + U( 5 ), y + h - U( 18 ), w - U( 7 ), U( 16 ), name, on ? s.textBright : s.text, QM_LEFT );
	}
	else PC_Text( Font(), x + U( 2 ), y + h - nh - U( 1 ), w - U( 4 ), nh - U( 1 ), name, on ? s.textBright : s.text, PC_TextW( Font(), L( name )) > w - U( 4 ) ? QM_LEFT : QM_CENTER );
	pic[0] = x + U( 4 );
	pic[1] = y + U( 3 );
	pic[2] = w - U( 8 );
	pic[3] = h - nh - U( 6 );
}

void CSkinWindow::CardEnd( int x, int y, int w, int h, bool on, bool used )
{
	if( on ) Edge( x, y, w, h );
	if( !used ) return;
	const int z = U( 8 );
	Box( x + w - z - U( 5 ), y + U( 5 ), z, z, g_pcScheme.borderDark );
	Box( x + w - z - U( 5 ) + 1, y + U( 5 ) + 1, z - 2, z - 2, g_pcScheme.accent );
}

#define POP_W 142
#define POP_H 34

void CSkinWindow::OpenPopup( int id, int x, int y, const char *const *names, int count )
{
	m_iPopup = id;
	m_iPopCount = std::min( 8, count );
	for( int i = 0; i < m_iPopCount; i++ ) m_popNames[i] = names[i];
	m_popX = std::max( X( 4 ), std::min( x, X( m_dw - 4 ) - U( POP_W )));
	m_popY = std::max( Y( 30 ), std::min( y, Y( m_dh - 4 ) - U( POP_H ) * m_iPopCount ));
	m_iPopHeld = -1;
}

int CSkinWindow::PopupRow( int x, int y ) const
{
	if( x < m_popX || x >= m_popX + U( POP_W ) || y < m_popY || y >= m_popY + U( POP_H ) * m_iPopCount ) return -1;
	return ( y - m_popY ) / U( POP_H );
}

int CSkinWindow::Popup( void )
{
	int hit = -1;
	if( !m_iPopup || Modal( )) return -1;
	if( in.down ) m_iPopHeld = PopupRow( uiStatic.cursorX, uiStatic.cursorY );
	if( in.released && m_iActive == 0 )
	{
		const int from = PopupRow( in.px, in.py );
		if( from >= 0 && from == PopupRow( in.rx, in.ry )) hit = from;
		m_iPopHeld = -1;
		// a tap next to it closes it as well
		if( hit >= 0 || from < 0 ) EngFuncs::PlayLocalSound( uiStatic.sounds[SND_LAUNCH] );
	}
	const bool closed = in.released && m_iActive == 0 && ( hit >= 0 || PopupRow( in.px, in.py ) < 0 );
	in.pressed = in.released = false; // the page below gets nothing
	if( closed ) m_iPopup = 0;
	return hit;
}

void CSkinWindow::DrawPopup( void )
{
	if( !m_iPopup ) return;
	const pcScheme_t &s = g_pcScheme;
	const int w = U( POP_W ), h = U( POP_H );
	UI_FillRect( m_popX + U( 4 ), m_popY + U( 4 ), w, h * m_iPopCount, PackRGBA( 0, 0, 0, 110 ));
	PC_Box( m_popX, m_popY, w, h * m_iPopCount, s.bg, false );
	for( int i = 0; i < m_iPopCount; i++ )
	{
		if( i == m_iPopHeld ) UI_FillRect( m_popX + 1, m_popY + h * i + 1, w - 2, h - 2, s.selBg );
		else if( i ) UI_FillRect( m_popX + U( 8 ), m_popY + h * i, w - U( 16 ), 1, s.borderDark );
		PC_Text( Font(), m_popX + U( 12 ), m_popY + h * i, w - U( 16 ), h, m_popNames[i], i == m_iPopHeld ? s.textBright : s.text, QM_LEFT );
	}
}
