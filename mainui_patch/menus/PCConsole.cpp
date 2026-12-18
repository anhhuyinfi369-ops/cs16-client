/*
PCConsole.cpp -- [cs16-console] console window in the CS 1.6 PC (VGUI) style

The engine console can't be reskinned, so this window shows a copy of its text
and sends the typed commands to the engine. Dark window like the Create Server
dialog: filter tabs (all / errors + warnings / chat / typed commands), search,
time of each line, colors by kind, text size, copy / clear, command suggestions
while typing (names come from "cvarlist" + "cmdlist", read once from the console
text), and the window can be made taller / wider by dragging its bottom edge
or bottom right corner (size kept in ui_console_w / ui_console_h).

Where the text comes from (the menu API has no way to read the console):
  Android  - the engine writes every console line to the system log (tag "Xash"),
             a "logcat" process started by the menu reads the lines of this game
  Linux    - the engine writes every line to stdout, the menu puts a pipe there
             (the text still goes to the old stdout too)
  Windows  - engine.log, only when the game is started with -log

Commands / cvars:
  ui_console          open the window (bind a key or a touch button to it)
  ui_console_native   1 = the "Console" button of the main menu opens the old console
  ui_console_clear    clear the window
  ui_console_time, ui_console_colors, ui_console_scroll, ui_console_fontsize   options of the window

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "PCWindow.h"
#include "keydefs.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <time.h>

#if defined( _WIN32 )
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <pthread.h>
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#include <errno.h>
#include <sys/types.h>
#include <sys/wait.h>
#if defined( __ANDROID__ )
#include <dlfcn.h>
#endif
#endif

void UI_Main_Menu( void );

#define CON_MAX_LINES 1500
#define CON_LINE_LEN  384
#define CON_HISTORY   32

enum
{
	CONL_NORMAL = 0,
	CONL_WARN,
	CONL_ERROR,
	CONL_ECHO,  // "] command" typed in the window
	CONL_INFO,  // notes of this window
	CONL_CHAT   // "name : text"
};

#define CON_MAX_NAMES 4096
#define CON_NAME_LEN  40
#define CON_MARK_BEGIN "@@uicon_names_begin"
#define CON_MARK_END   "@@uicon_names_end"

// ===========================================================================
// line store (written by the reader thread, read by the menu)
// ===========================================================================
struct conLine_t
{
	char text[CON_LINE_LEN];
	char time[10];   // "12:34:56"
	unsigned char type;
};

static conLine_t s_lines[CON_MAX_LINES];
static int s_iFirst = 0;           // oldest line in the ring
static int s_iCount = 0;
static unsigned int s_iAdded = 0;  // lines added since the start (or the last clear)
static unsigned int s_iCleared = 0; // changes each clear

#if defined( _WIN32 )
static CRITICAL_SECTION s_lock;
static void Con_Lock( void )   { EnterCriticalSection( &s_lock ); }
static void Con_Unlock( void ) { LeaveCriticalSection( &s_lock ); }
#else
static pthread_mutex_t s_lock = PTHREAD_MUTEX_INITIALIZER;
static void Con_Lock( void )   { pthread_mutex_lock( &s_lock ); }
static void Con_Unlock( void ) { pthread_mutex_unlock( &s_lock ); }
#endif

static int Con_LineType( const char *s )
{
	if( s[0] == ']' ) return CONL_ECHO;
	// the engine colors these with ^1 / ^3, the system log has no colors: look at the words
	if( !strncmp( s, "Error", 5 ) || !strncmp( s, "ERROR", 5 ) || strstr( s, "error:" ) || strstr( s, "Error:" ) || strstr( s, "FATAL" ))
		return CONL_ERROR;
	if( !strncmp( s, "Warning", 7 ) || !strncmp( s, "WARNING", 7 ) || strstr( s, "warning:" ) || strstr( s, "Warning:" ))
		return CONL_WARN;
	// chat of CS: "Name : text", "*DEAD* Name : text", "(Counter-Terrorist) Name : text"
	if( strstr( s, " : " ))
		return CONL_CHAT;
	return CONL_NORMAL;
}

// adds one line (no '\n' in it), called with or without the lock held (locked = true when held)
static void Con_AddLineLocked( const char *s, int len, int type )
{
	if( len >= CON_LINE_LEN ) len = CON_LINE_LEN - 1;

	int idx;
	if( s_iCount < CON_MAX_LINES )
	{
		idx = ( s_iFirst + s_iCount ) % CON_MAX_LINES;
		s_iCount++;
	}
	else
	{
		idx = s_iFirst;
		s_iFirst = ( s_iFirst + 1 ) % CON_MAX_LINES;
	}

	memcpy( s_lines[idx].text, s, len );
	s_lines[idx].text[len] = 0;

	time_t now = time( NULL );
	struct tm tmv;
#if defined( _WIN32 )
	localtime_s( &tmv, &now );
#else
	localtime_r( &now, &tmv );
#endif
	strftime( s_lines[idx].time, sizeof( s_lines[idx].time ), "%H:%M:%S", &tmv );
	s_lines[idx].type = (unsigned char)( type < 0 ? Con_LineType( s_lines[idx].text ) : type );
	s_iAdded++;
}

static void Con_AddLine( const char *s, int type )
{
	Con_Lock();
	Con_AddLineLocked( s, (int)strlen( s ), type );
	Con_Unlock();
}

// cleans one line from the source: ANSI color sequences, "^1" colors, "[12:34:56] " time, '\r'
static int Con_CleanLine( const char *in, int len, char *out, int outSize )
{
	int o = 0;
	for( int i = 0; i < len && o < outSize - 1; i++ )
	{
		unsigned char c = (unsigned char)in[i];
		if( c == 0x1b ) // ESC [ ... letter
		{
			if( i + 1 < len && in[i + 1] == '[' )
			{
				i += 2;
				while( i < len && !isalpha( (unsigned char)in[i] )) i++;
			}
			continue;
		}
		if( c == '^' && i + 1 < len && in[i + 1] >= '0' && in[i + 1] <= '9' )
		{
			i++;
			continue;
		}
		if( c == '\r' ) continue;
		if( c == '\t' ) c = ' ';
		if( c < 32 && c != ' ' ) continue;
		out[o++] = (char)c;
	}
	out[o] = 0;

	// time at the start of the line (stdout of the engine)
	if( o >= 11 && out[0] == '[' && out[3] == ':' && out[6] == ':' && out[9] == ']' && out[10] == ' '
		&& isdigit( (unsigned char)out[1] ) && isdigit( (unsigned char)out[8] ))
	{
		memmove( out, out + 11, o - 11 + 1 );
		o -= 11;
	}
	return o;
}

// ---- names of cvars and commands (for the suggestions) -------------------
static char s_names[CON_MAX_NAMES][CON_NAME_LEN];
static int s_iNumNames = 0;
static bool s_bInNames = false;    // between the two markers (reader thread)
static bool s_bNamesAsked = false; // cvarlist + cmdlist sent
static bool s_bNamesDone = false;  // end marker seen
static time_t s_namesStart = 0;    // when the begin marker came
static int s_iNamesLines = 0;

static void Con_AddName( const char *line )
{
	while( *line == ' ' ) line++;
	char tok[CON_NAME_LEN];
	int n = 0;
	while( *line && *line != ' ' && n < CON_NAME_LEN - 1 )
		tok[n++] = *line++;
	tok[n] = 0;
	if( n < 2 ) return;
	// "1024 cvars", "512 commands", headers
	if( isdigit( (unsigned char)tok[0] ) || !( isalpha( (unsigned char)tok[0] ) || tok[0] == '_' || tok[0] == '+' || tok[0] == '-' || tok[0] == '@' ))
		return;
	for( int i = 0; i < n; i++ )
		if( !( isalnum( (unsigned char)tok[i] ) || strchr( "_+-.@", tok[i] )))
			return;
	if( tok[0] == '@' ) return;

	for( int i = 0; i < s_iNumNames; i++ )
		if( !stricmp( s_names[i], tok )) return;
	if( s_iNumNames < CON_MAX_NAMES )
		Q_strncpy( s_names[s_iNumNames++], tok, CON_NAME_LEN );
}

// the line of a source, with the lock held: names between the markers, other lines to the window
static void Con_SourceLineLocked( const char *s, int len )
{
	if( strstr( s, CON_MARK_BEGIN ))
	{
		s_bInNames = true;
		s_namesStart = time( NULL );
		s_iNamesLines = 0;
		return;
	}
	if( strstr( s, CON_MARK_END ))
	{
		s_bInNames = false;
		s_bNamesDone = true;
		return;
	}
	if( s_bInNames )
	{
		// the system log can drop lines when a lot comes at once: if the end marker
		// is lost, the names part must still end, or every next line would be hidden
		// ("cmdlist" ends with "<N> commands", the lists take less than a second)
		bool last = false;
		if( isdigit( (unsigned char)s[0] ) && strstr( s, " commands" ))
			last = true;
		if( time( NULL ) - s_namesStart > 2 || ++s_iNamesLines > 8000 )
			s_bInNames = false; // this line is a normal one
		else
		{
			Con_AddName( s );
			if( last )
			{
				s_bInNames = false;
				s_bNamesDone = true;
			}
			return;
		}
	}
	Con_AddLineLocked( s, len, -1 );
}

// text from a source: split into lines, keeps a part line until its end comes
struct conSplitter_t
{
	char part[CON_LINE_LEN];
	int partLen;

	conSplitter_t() : partLen( 0 ) { part[0] = 0; }

	void Feed( const char *data, int len )
	{
		for( int i = 0; i < len; i++ )
		{
			char c = data[i];
			if( c == '\n' )
			{
				Flush();
				continue;
			}
			if( partLen < CON_LINE_LEN - 1 )
				part[partLen++] = c;
			else
			{
				Flush(); // very long line: cut it
				part[partLen++] = c;
			}
		}
	}

	void Flush( void )
	{
		char clean[CON_LINE_LEN];
		int n = Con_CleanLine( part, partLen, clean, sizeof( clean ));
		partLen = 0;
		Con_Lock();
		Con_SourceLineLocked( clean, n );
		Con_Unlock();
	}
};

// ===========================================================================
// sources
// ===========================================================================
static volatile bool s_bStop = false;
static bool s_bStarted = false;
static char s_szSource[128] = "";

#if defined( __ANDROID__ )
// ---- Android: logcat of this process ------------------------------------
static pid_t s_logcatPid = -1;
static int s_logcatFd = -1;
static pthread_t s_thread;

static bool Logcat_Spawn( bool withPid )
{
	int fds[2];
	if( pipe( fds ) != 0 )
		return false;

	char pidArg[32];
	snprintf( pidArg, sizeof( pidArg ), "--pid=%d", (int)getpid( ));

	pid_t p = fork();
	if( p < 0 )
	{
		close( fds[0] );
		close( fds[1] );
		return false;
	}
	if( p == 0 )
	{
		// child: only async-signal-safe calls here
		dup2( fds[1], 1 );
		dup2( fds[1], 2 );
		close( fds[0] );
		close( fds[1] );
		if( withPid )
			execl( "/system/bin/logcat", "logcat", "-v", "tag", pidArg, NULL );
		else
			execl( "/system/bin/logcat", "logcat", "-v", "tag", NULL );
		_exit( 127 );
	}

	close( fds[1] );
	s_logcatPid = p;
	s_logcatFd = fds[0];
	return true;
}

static void Logcat_Kill( void )
{
	if( s_logcatPid > 0 )
	{
		kill( s_logcatPid, SIGTERM );
		waitpid( s_logcatPid, NULL, 0 );
		s_logcatPid = -1;
	}
	if( s_logcatFd >= 0 )
	{
		close( s_logcatFd );
		s_logcatFd = -1;
	}
}

// "I/Xash    ( 1234): text" or "I/Xash: text" -> text, only for the engine's tag
static void Logcat_Line( const char *line, int len, conSplitter_t &out )
{
	if( len < 3 || line[1] != '/' )
		return;
	const char *tag = line + 2;
	if( strncmp( tag, "Xash", 4 )) // "Xash", "Xash3D"...
		return;
	const char *colon = (const char *)memchr( tag, ':', len - 2 );
	if( !colon )
		return;
	const char *text = colon + 1;
	if( *text == ' ' ) text++;
	int n = len - (int)( text - line );
	if( n < 0 ) n = 0;
	out.Feed( text, n );
	out.Feed( "\n", 1 );
}

static void *Logcat_Thread( void * )
{
	conSplitter_t out;
	char buf[4096];
	char line[CON_LINE_LEN * 2];
	int lineLen = 0;

	for( int attempt = 0; attempt < 2 && !s_bStop; attempt++ )
	{
		// old Android versions have no --pid: try again without it
		if( !Logcat_Spawn( attempt == 0 ))
			break;

		int got = 0;
		while( !s_bStop )
		{
			ssize_t n = read( s_logcatFd, buf, sizeof( buf ));
			if( n < 0 && errno == EINTR ) continue;
			if( n <= 0 ) break;
			got += (int)n;
			for( ssize_t i = 0; i < n; i++ )
			{
				if( buf[i] == '\n' )
				{
					Logcat_Line( line, lineLen, out );
					lineLen = 0;
				}
				else if( lineLen < (int)sizeof( line ) - 1 )
					line[lineLen++] = buf[i];
			}
		}

		bool quick = got < 200; // logcat stopped at once: --pid is not known
		if( s_bStop ) break;
		pid_t p = s_logcatPid;
		s_logcatPid = -1;
		if( p > 0 ) waitpid( p, NULL, 0 );
		close( s_logcatFd );
		s_logcatFd = -1;
		if( !quick ) break;
	}
	return NULL;
}

static void Source_Start( void )
{
	Q_strncpy( s_szSource, "logcat", sizeof( s_szSource ));
	if( pthread_create( &s_thread, NULL, Logcat_Thread, NULL ) != 0 )
	{
		Con_AddLine( "Console window: can't read the engine console on this device", CONL_INFO );
		s_bStarted = false;
		return;
	}
	s_bStarted = true;
}

static void Source_Stop( void )
{
	if( !s_bStarted ) return;
	s_bStop = true;
	Logcat_Kill(); // read() in the thread returns
	pthread_join( s_thread, NULL );
	s_bStarted = false;
}

#elif !defined( _WIN32 )
// ---- Linux / other POSIX: pipe on stdout --------------------------------
static int s_oldStdout = -1;
static int s_pipeRead = -1;
static pthread_t s_thread;

static void *Stdout_Thread( void * )
{
	conSplitter_t out;
	char buf[4096];
	while( true )
	{
		ssize_t n = read( s_pipeRead, buf, sizeof( buf ));
		if( n < 0 && errno == EINTR ) continue;
		if( n <= 0 ) break;
		// the text still goes to the terminal
		if( s_oldStdout >= 0 && write( s_oldStdout, buf, n ) < 0 ) { }
		out.Feed( buf, (int)n );
	}
	return NULL;
}

static void Source_Start( void )
{
	int fds[2];
	fflush( stdout );
	if( pipe( fds ) != 0 )
		return;
	s_oldStdout = dup( 1 );
	if( s_oldStdout < 0 || dup2( fds[1], 1 ) < 0 )
	{
		close( fds[0] );
		close( fds[1] );
		if( s_oldStdout >= 0 ) close( s_oldStdout );
		s_oldStdout = -1;
		return;
	}
	close( fds[1] );
	s_pipeRead = fds[0];
	if( pthread_create( &s_thread, NULL, Stdout_Thread, NULL ) != 0 )
	{
		dup2( s_oldStdout, 1 );
		close( s_oldStdout );
		close( s_pipeRead );
		s_oldStdout = s_pipeRead = -1;
		return;
	}
	Q_strncpy( s_szSource, "stdout", sizeof( s_szSource ));
	s_bStarted = true;
}

static void Source_Stop( void )
{
	if( !s_bStarted ) return;
	fflush( stdout );
	dup2( s_oldStdout, 1 ); // the pipe has no writer now: read() returns 0
	pthread_join( s_thread, NULL );
	close( s_oldStdout );
	close( s_pipeRead );
	s_oldStdout = s_pipeRead = -1;
	s_bStarted = false;
}

#else
// ---- Windows: engine.log (game started with -log) ------------------------
static HANDLE s_thread = NULL;

static DWORD WINAPI Log_Thread( LPVOID )
{
	conSplitter_t out;
	char buf[4096];
	FILE *f = NULL;
	long pos = 0;

	while( !s_bStop )
	{
		if( !f )
		{
			f = fopen( "engine.log", "rb" );
			if( !f ) { Sleep( 1000 ); continue; }
			pos = 0;
		}
		fseek( f, 0, SEEK_END );
		long end = ftell( f );
		if( end < pos ) pos = 0; // new log
		if( end > pos )
		{
			fseek( f, pos, SEEK_SET );
			while( pos < end && !s_bStop )
			{
				long want = end - pos;
				if( want > (long)sizeof( buf )) want = sizeof( buf );
				size_t n = fread( buf, 1, want, f );
				if( n == 0 ) break;
				out.Feed( buf, (int)n );
				pos += (long)n;
			}
		}
		Sleep( 100 );
	}
	if( f ) fclose( f );
	return 0;
}

static void Source_Start( void )
{
	InitializeCriticalSection( &s_lock );
	s_thread = CreateThread( NULL, 0, Log_Thread, NULL, 0, NULL );
	if( !s_thread ) return;
	Q_strncpy( s_szSource, "engine.log", sizeof( s_szSource ));
	s_bStarted = true;
}

static void Source_Stop( void )
{
	if( !s_bStarted ) return;
	s_bStop = true;
	WaitForSingleObject( s_thread, 3000 );
	CloseHandle( s_thread );
	s_thread = NULL;
	s_bStarted = false;
}
#endif

// ===========================================================================
// clipboard (the menu API can only read it)
// ===========================================================================
#if !defined( _WIN32 ) && !defined( __ANDROID__ )
extern "C" int SDL_SetClipboardText( const char *text ) __attribute__(( weak ));
#endif

static bool Con_SetClipboard( const char *text )
{
#if defined( _WIN32 )
	int wlen = MultiByteToWideChar( CP_UTF8, 0, text, -1, NULL, 0 );
	if( wlen <= 0 || !OpenClipboard( NULL ))
		return false;
	EmptyClipboard();
	HGLOBAL mem = GlobalAlloc( GMEM_MOVEABLE, wlen * sizeof( WCHAR ));
	bool ok = false;
	if( mem )
	{
		WCHAR *w = (WCHAR *)GlobalLock( mem );
		MultiByteToWideChar( CP_UTF8, 0, text, -1, w, wlen );
		GlobalUnlock( mem );
		ok = SetClipboardData( CF_UNICODETEXT, mem ) != NULL;
		if( !ok ) GlobalFree( mem );
	}
	CloseClipboard();
	return ok;
#elif defined( __ANDROID__ )
	// the engine runs on SDL2: its clipboard goes to the Android clipboard
	typedef int (*pfnSetClip)( const char * );
	static pfnSetClip fn = NULL;
	if( !fn )
	{
		void *h = dlopen( "libSDL2.so", RTLD_NOW | RTLD_NOLOAD );
		if( h ) fn = (pfnSetClip)dlsym( h, "SDL_SetClipboardText" );
		if( !fn ) fn = (pfnSetClip)dlsym( RTLD_DEFAULT, "SDL_SetClipboardText" );
	}
	return fn && fn( text ) == 0;
#else
	return SDL_SetClipboardText && SDL_SetClipboardText( text ) == 0;
#endif
}

// ===========================================================================
// window
// ===========================================================================
struct conRow_t
{
	int line;  // index in m_lines
	short ofs, len;
	bool first; // first row of the line (time is drawn there)
};

#define CON_MAX_ROWS ( CON_MAX_LINES * 3 )
#define CON_MAX_SUG  8

// design units (the scale comes from CON_SCALE_H, so resizing does not change it)
#define CON_SCALE_H  440.0f
#define CON_DEF_W    540.0f
#define CON_DEF_H    340.0f
#define CON_MIN_W    470.0f
#define CON_MIN_H    230.0f

#define CON_ID_RESIZE_V  -300
#define CON_ID_RESIZE_VH -301

enum { CONF_ALL = 0, CONF_PROBLEMS, CONF_CHAT, CONF_TYPED, CONF_COUNT };

// colors of the dark window (same as the Create Server dialog)
static unsigned int C_BG( void )      { return PackRGBA( 30, 30, 30, 250 ); }
static unsigned int C_BORDER( void )  { return PackRGBA( 64, 64, 64, 255 ); }
static unsigned int C_LOGBG( void )   { return PackRGBA( 16, 16, 16, 255 ); }
static unsigned int C_TAB( void )     { return PackRGBA( 70, 70, 70, 255 ); }
static unsigned int C_BTN( void )     { return PackRGBA( 42, 42, 42, 255 ); }
static unsigned int C_BTNHOT( void )  { return PackRGBA( 60, 60, 60, 255 ); }
static unsigned int C_RED( void )     { return PackRGBA( 205, 45, 35, 255 ); }
static unsigned int C_REDHOT( void )  { return PackRGBA( 235, 60, 45, 255 ); }
static unsigned int C_TEXT( void )    { return PackRGBA( 225, 225, 225, 255 ); }
static unsigned int C_DIM( void )     { return PackRGBA( 150, 150, 150, 255 ); }
static unsigned int C_DARKTXT( void ) { return PackRGBA( 110, 110, 110, 255 ); }

class CMenuPCConsole : public CPCWindow
{
public:
	typedef CPCWindow BaseClass;
	CMenuPCConsole() : CPCWindow( "CMenuPCConsole", "Console", CON_DEF_W, CON_DEF_H )
	{
		m_fScaleRefH = CON_SCALE_H;
		m_iNumRows = 0;
		m_iNumLines = 0;
		m_iSeenAdded = 0;
		m_iSeenCleared = 0;
		m_iWrapW = -1;
		m_hWrapFont = 0;
		m_bStick = true;
		m_iHistCount = 0;
		m_iHistPos = -1;
		m_bDirect = false;
		m_iFilter = CONF_ALL;
		m_szSearch[0] = 0;
		m_bShowTime = true;
		m_iSel = -1;
		m_szNote[0] = 0;
		m_flNoteTime = 0;
		m_iNumSug = 0;
		m_iSugSel = -1;
		m_bSugNav = false;
		m_bSugHidden = false;
		m_szSugFor[0] = 0;
		m_bSugDown = false;
		memset( m_sugRect, 0, sizeof( m_sugRect ));
		m_fResizeH = m_fResizeW = 0;
		m_iResizeDragX = m_iResizeDragY = 0;
		m_iTimeW = 0;
		m_bRaised = false;
		m_fRaiseSavedH = 0;
		m_iRaiseSavedDragX = m_iRaiseSavedDragY = 0;
	}

	void Show() override;
	void Hide() override;
	void DrawContents( void ) override;
	void DrawListRow( int listId, int row, int x, int y, int w, int h, bool selected ) override;
	bool OnKey( int key, bool down ) override;
	bool KeyUp( int key ) override
	{
		if( OnKey( key, false )) return true;
		return BaseClass::KeyUp( key );
	}

	bool m_bDirect; // opened while playing: close goes back to the game

private:
	void InitWindow( void ) override;
	void Submit( void );
	void Rebuild( int width, HFont f );
	bool LineVisible( const conLine_t &l ) const;
	void AddRows( int line, int width, HFont f );
	void Note( const char *s );
	void CopyText( void );
	void Resize( void );
	void UpdateSuggestions( void );
	void ApplySuggestion( int i );
	void LoadSize( void );

	// small widgets of the dark style (design units)
	bool DButton( int id, float x, float y, float w, float h, const char *label, bool red = false );
	bool DCheck( float x, float y, const char *label, const char *cvar );
	void DText( HFont f, int x, int y, int w, int h, const char *s, unsigned int col, unsigned int justify );

	HFont LogFont( void );
	HFont SmallFont( void );
	float FontScale( void ) const;

	// copy of the lines for drawing (the thread may change s_lines while we draw)
	conLine_t m_lines[CON_MAX_LINES];
	int m_iNumLines;
	conRow_t m_rows[CON_MAX_ROWS];
	int m_iNumRows;
	unsigned int m_iSeenAdded, m_iSeenCleared;
	int m_iWrapW, m_iTimeW;
	HFont m_hWrapFont;
	bool m_bStick;    // follows new text (scrolled to the bottom)
	pcListState_t m_list;
	int m_iSel;       // selected row (copy)

	int m_iFilter;
	char m_szSearch[64];
	bool m_bShowTime;

	char m_hist[CON_HISTORY][256];
	int m_iHistCount, m_iHistPos;

	char m_szNote[96];
	float m_flNoteTime;

	// suggestions
	char m_sug[CON_MAX_SUG][CON_NAME_LEN];
	int m_iNumSug, m_iSugSel;
	bool m_bSugNav, m_bSugHidden, m_bSugDown;
	char m_szSugFor[256];
	int m_sugRect[4];

	// raised above the on-screen keyboard while the input line has the focus
	bool m_bRaised;
	float m_fRaiseSavedH;
	int m_iRaiseSavedDragX, m_iRaiseSavedDragY;
	void UpdateRaise( void );

	// resize
	float m_fResizeH, m_fResizeW;
	int m_iResizeDragX, m_iResizeDragY;

	pcFont_t m_fLog, m_fSmall, m_fTab;
};

static float Con_CvarF( const char *name, float def )
{
	const char *v = EngFuncs::GetCvarString( name );
	if( !v || !v[0] ) return def;
	return (float)atof( v );
}

float CMenuPCConsole::FontScale( void ) const
{
	float fs = Con_CvarF( "ui_console_fontsize", 1.0f );
	if( fs < 0.7f ) fs = 0.7f;
	if( fs > 1.8f ) fs = 1.8f;
	return fs;
}

HFont CMenuPCConsole::LogFont( void )
{
	return m_fLog.GetPx( g_pcScheme.font, U( 11.0f * FontScale( )));
}

HFont CMenuPCConsole::SmallFont( void )
{
	return m_fSmall.GetPx( g_pcScheme.font, U( 10.0f ));
}

void CMenuPCConsole::InitWindow( void )
{
	m_iNumFields = 2;
	fields[0].iMaxLength = 255;
	fields[0].bAllowColorstrings = true;
	fields[1].iMaxLength = 60;
}

void CMenuPCConsole::LoadSize( void )
{
	float w = Con_CvarF( "ui_console_w", CON_DEF_W );
	float h = Con_CvarF( "ui_console_h", CON_DEF_H );
	m_dw = w;
	m_dh = h;
	Resize(); // clamp
}

// keeps the size between the minimum and the screen
void CMenuPCConsole::Resize( void )
{
	float user = PCWin_Scale();
	float kRef = ScreenHeight / ( CON_SCALE_H + 140.0f ) * user;
	if( kRef <= 0.0f ) kRef = 1.0f;
	float maxW = ScreenWidth * 0.98f / kRef;
	float maxH = ScreenHeight * 0.98f / kRef;
	if( m_dw > maxW ) m_dw = maxW;
	if( m_dh > maxH ) m_dh = maxH;
	if( m_dw < CON_MIN_W ) m_dw = CON_MIN_W;
	if( m_dh < CON_MIN_H ) m_dh = CON_MIN_H;
}

void CMenuPCConsole::Show( void )
{
	LoadSize();
	BaseClass::Show();
	m_bStick = true;
	m_iWrapW = -1; // wrap again (size may have changed)
	m_iSel = -1;
	m_bSugHidden = false;
	m_bRaised = false;
#if !defined( __ANDROID__ )
	SetCursorToItem( fields[0] ); // with a keyboard: type at once
#endif

	// names for the suggestions: asked once, read from the console text
	if( !s_bNamesAsked && s_bStarted )
	{
		s_bNamesAsked = true;
		EngFuncs::ClientCmd( false, "echo " CON_MARK_BEGIN "\ncvarlist\ncmdlist\necho " CON_MARK_END "\n" );
	}
}

void CMenuPCConsole::Hide( void )
{
	if( m_bRaised )
	{
		m_bRaised = false;
		m_dh = m_fRaiseSavedH;
		m_iDragX = m_iRaiseSavedDragX;
		m_iDragY = m_iRaiseSavedDragY;
	}
	BaseClass::Hide();
	if( m_bDirect )
	{
		m_bDirect = false;
		if( CL_IsActive( ))
			UI_SetActiveMenu( false );
	}
}

void CMenuPCConsole::Note( const char *s )
{
	Q_strncpy( m_szNote, s, sizeof( m_szNote ));
	m_flNoteTime = uiStatic.realTime / 1000.0f + 3.0f;
}

static bool Con_ContainsNoCase( const char *hay, const char *needle )
{
	if( !needle[0] ) return true;
	size_t n = strlen( needle );
	for( ; *hay; hay++ )
		if( !strnicmp( hay, needle, n )) return true;
	return false;
}

bool CMenuPCConsole::LineVisible( const conLine_t &l ) const
{
	switch( m_iFilter )
	{
	case CONF_PROBLEMS: if( l.type != CONL_WARN && l.type != CONL_ERROR ) return false; break;
	case CONF_CHAT:     if( l.type != CONL_CHAT ) return false; break;
	case CONF_TYPED:    if( l.type != CONL_ECHO ) return false; break;
	default: break;
	}
	return Con_ContainsNoCase( l.text, m_szSearch );
}

void CMenuPCConsole::AddRows( int i, int width, HFont f )
{
	if( !LineVisible( m_lines[i] ))
		return;

	const char *s = m_lines[i].text;
	int len = (int)strlen( s );
	int ch = PC_FontH( f );
	int ofs = 0;
	bool first = true;

	if( len == 0 )
	{
		if( m_iNumRows < CON_MAX_ROWS )
		{
			conRow_t &r = m_rows[m_iNumRows++];
			r.line = i; r.ofs = 0; r.len = 0; r.first = true;
		}
		return;
	}

	while( ofs < len && m_iNumRows < CON_MAX_ROWS )
	{
		int n = g_FontMgr->CutText( f, s + ofs, ch, width, false, false );
		if( n <= 0 ) n = 1;
		if( ofs + n < len )
		{
			// don't cut inside a UTF-8 letter, prefer a space
			int k = n;
			while( k > 1 && ((unsigned char)s[ofs + k] & 0xC0 ) == 0x80 ) k--;
			n = k;
			for( k = n; k > n / 2; k-- )
				if( s[ofs + k - 1] == ' ' ) { n = k; break; }
		}
		if( ofs + n > len ) n = len - ofs;
		conRow_t &r = m_rows[m_iNumRows++];
		r.line = i; r.ofs = (short)ofs; r.len = (short)n; r.first = first;
		first = false;
		ofs += n;
	}
}

void CMenuPCConsole::Rebuild( int width, HFont f )
{
	m_iNumRows = 0;
	m_iSel = -1;
	for( int i = 0; i < m_iNumLines; i++ )
		AddRows( i, width, f );
	m_iWrapW = width;
	m_hWrapFont = f;
}

void CMenuPCConsole::DText( HFont f, int x, int y, int w, int h, const char *s, unsigned int col, unsigned int justify )
{
	int ch = PC_FontH( f );
	if( ch > 0 && s && s[0] )
		UI_DrawString( f, x, y, w, h, s, col, ch, justify, ETF_NO_WRAP | ETF_NOSIZELIMIT | ETF_FORCECOL );
}

void CMenuPCConsole::DrawListRow( int listId, int row, int x, int y, int w, int h, bool selected )
{
	if( row < 0 || row >= m_iNumRows )
		return;
	const conRow_t &r = m_rows[row];
	const conLine_t &l = m_lines[r.line];

	char buf[CON_LINE_LEN];
	memcpy( buf, l.text + r.ofs, r.len );
	buf[r.len] = 0;

	unsigned int col = PackRGBA( 205, 205, 205, 255 );
	if( Con_CvarF( "ui_console_colors", 1.0f ) != 0.0f )
	{
		switch( l.type )
		{
		case CONL_WARN:  col = PackRGBA( 235, 190, 60, 255 ); break;
		case CONL_ERROR: col = PackRGBA( 240, 80, 70, 255 ); break;
		case CONL_ECHO:  col = PackRGBA( 120, 200, 255, 255 ); break;
		case CONL_CHAT:  col = PackRGBA( 120, 220, 120, 255 ); break;
		case CONL_INFO:  col = C_DIM(); break;
		default: break;
		}
	}

	HFont f = LogFont();
	int tx = x + U( 5 );
	if( m_bShowTime )
	{
		if( r.first )
		{
			char t[16];
			snprintf( t, sizeof( t ), "[%s]", l.time );
			DText( f, tx, y, m_iTimeW, h, t, C_DARKTXT(), QM_LEFT );
		}
		tx += m_iTimeW;
	}
	DText( f, tx, y, w - ( tx - x ) - U( 4 ), h, buf, col, QM_LEFT );
}

bool CMenuPCConsole::DButton( int id, float fx, float fy, float fw, float fh, const char *label, bool red )
{
	int x = X( fx ), y = Y( fy ), w = U( fw ), h = U( fh );
	if( m_iActive == 0 && PressedIn( x, y, w, h )) m_iActive = id;
	bool held = m_iActive == id && in.down && InRect( x, y, w, h );

	unsigned int fill = red ? ( held ? C_REDHOT() : C_RED()) : ( held ? C_BTNHOT() : C_BTN());
	UI_FillRect( x, y, w, h, fill );
	if( !red ) UI_DrawRectangleExt( x, y, w, h, PackRGBA( 85, 85, 85, 255 ), 1 );
	PC_Text( red ? m_fTab.GetPx( g_pcScheme.font, U( 12.5f ), true ) : Font(), x, y, w, h, label, red ? PackRGBA( 255, 255, 255, 255 ) : C_TEXT(), QM_CENTER );

	if( m_iActive == id && ClickedIn( x, y, w, h ))
	{
		in.released = false;
		m_iActive = 0;
		EngFuncs::PlayLocalSound( uiStatic.sounds[SND_LAUNCH] );
		return true;
	}
	if( m_iActive == id && !in.down ) m_iActive = 0;
	return false;
}

bool CMenuPCConsole::DCheck( float fx, float fy, const char *label, const char *cvar )
{
	bool value = Con_CvarF( cvar, 1.0f ) != 0.0f;
	int x = X( fx ), y = Y( fy ), box = U( 13 );
	HFont f = Font();
	int hitW = U( 22 ) + PC_TextW( f, label ), hitH = U( 20 );

	UI_FillRect( x, y, box, box, PackRGBA( 60, 60, 60, 255 ));
	if( value )
	{
		int t = box / 6 + 1;
		unsigned int c = PackRGBA( 225, 40, 40, 255 );
		for( int i = 0; i <= box / 4; i++ )
			UI_FillRect( x + box / 5 + i, y + box / 2 + i - t / 2, t, t, c );
		for( int i = 0; i <= box / 2; i++ )
			UI_FillRect( x + box / 5 + box / 4 + i, y + box / 2 + box / 4 - i - t / 2, t, t, c );
	}
	PC_Text( f, x + box + U( 6 ), y - U( 2 ), U( 200 ), box + U( 4 ), label, C_TEXT(), QM_LEFT );

	if( ClickedIn( x - U( 4 ), y - U( 4 ), hitW, hitH ) && m_iActive == 0 )
	{
		in.released = false;
		EngFuncs::CvarSetValue( cvar, value ? 0.0f : 1.0f );
		EngFuncs::PlayLocalSound( uiStatic.sounds[SND_LAUNCH] );
		return true;
	}
	return false;
}

void CMenuPCConsole::CopyText( void )
{
	// the selected line, or every line shown (filter + search)
	static char buf[65536];
	int n = 0;
	int count = 0;
	if( m_iSel >= 0 && m_iSel < m_iNumRows )
	{
		const conLine_t &l = m_lines[m_rows[m_iSel].line];
		n = snprintf( buf, sizeof( buf ), "%s", l.text );
		count = 1;
	}
	else
	{
		// newest lines first fit, so start where the rest still fits
		int start = 0, total = 0;
		for( int i = m_iNumLines - 1; i >= 0; i-- )
		{
			if( !LineVisible( m_lines[i] )) continue;
			int len = (int)strlen( m_lines[i].text ) + 12;
			if( total + len >= (int)sizeof( buf ) - 1 ) { start = i + 1; break; }
			total += len;
		}
		for( int i = start; i < m_iNumLines && n < (int)sizeof( buf ) - 1; i++ )
		{
			if( !LineVisible( m_lines[i] )) continue;
			if( m_bShowTime )
				n += snprintf( buf + n, sizeof( buf ) - n, "[%s] %s\n", m_lines[i].time, m_lines[i].text );
			else
				n += snprintf( buf + n, sizeof( buf ) - n, "%s\n", m_lines[i].text );
			count++;
		}
	}
	if( n <= 0 ) { Note( "Không có gì để sao chép" ); return; }

	char msg[96];
	if( Con_SetClipboard( buf ))
		snprintf( msg, sizeof( msg ), "Đã sao chép %d dòng", count );
	else
		snprintf( msg, sizeof( msg ), "Thiết bị này không cho sao chép" );
	Note( msg );
}

void CMenuPCConsole::UpdateSuggestions( void )
{
	const char *buf = fields[0].GetBuffer();
	if( strcmp( buf, m_szSugFor ))
	{
		Q_strncpy( m_szSugFor, buf, sizeof( m_szSugFor ));
		m_bSugHidden = false;
		m_bSugNav = false;
		m_iSugSel = -1;
		m_iNumSug = 0;

		// first word only, while it is typed
		int len = (int)strlen( buf );
		if( len < 1 || strchr( buf, ' ' ) || strchr( buf, ';' ))
			return;

		// names that start with the text, shortest first (the exact name comes on top)
		Con_Lock();
		for( int i = 0; i < s_iNumNames; i++ )
		{
			if( strnicmp( s_names[i], buf, len )) continue;
			int nl = (int)strlen( s_names[i] );
			int pos = m_iNumSug;
			while( pos > 0 )
			{
				int pl = (int)strlen( m_sug[pos - 1] );
				if( pl < nl || ( pl == nl && stricmp( m_sug[pos - 1], s_names[i] ) < 0 )) break;
				pos--;
			}
			if( pos >= CON_MAX_SUG ) continue;
			int last = m_iNumSug < CON_MAX_SUG ? m_iNumSug : CON_MAX_SUG - 1;
			for( int j = last; j > pos; j-- )
				memcpy( m_sug[j], m_sug[j - 1], CON_NAME_LEN );
			Q_strncpy( m_sug[pos], s_names[i], CON_NAME_LEN );
			if( m_iNumSug < CON_MAX_SUG ) m_iNumSug++;
		}
		Con_Unlock();

		// typed exactly and nothing longer: nothing to suggest
		if( m_iNumSug == 1 && !stricmp( m_sug[0], buf ))
			m_iNumSug = 0;
	}
}

void CMenuPCConsole::ApplySuggestion( int i )
{
	if( i < 0 || i >= m_iNumSug ) return;
	char b[CON_NAME_LEN + 2];
	snprintf( b, sizeof( b ), "%s ", m_sug[i] );
	fields[0].SetBuffer( b );
	m_iNumSug = 0;
	m_iSugSel = -1;
	m_bSugNav = false;
	Q_strncpy( m_szSugFor, b, sizeof( m_szSugFor ));
	SetCursorToItem( fields[0] );
}

// Android: the on-screen keyboard covers the lower half of the screen. While the
// input line has the focus, the window goes to the top of the screen and, if it is
// too tall, gets shorter, so the input line stays above the keyboard. When the
// focus goes away (tap on the log, keyboard closed) it comes back. ui_console_kbraise 0 = off
void CMenuPCConsole::UpdateRaise( void )
{
	bool want = Con_CvarF( "ui_console_kbraise",
#if defined( __ANDROID__ )
		1.0f
#else
		0.0f
#endif
		) != 0.0f && ItemAtCursor() == &fields[0] && m_iActive != CON_ID_RESIZE_V && m_iActive != CON_ID_RESIZE_VH;

	if( want == m_bRaised )
		return;

	if( want )
	{
		m_bRaised = true;
		m_fRaiseSavedH = m_dh;
		m_iRaiseSavedDragX = m_iDragX;
		m_iRaiseSavedDragY = m_iDragY;

		// bottom of the window at 42% of the screen (the keyboard is under it)
		float avail = ( ScreenHeight * 0.42f - ScreenHeight * 0.01f ) / k;
		if( m_dh > avail ) m_dh = avail < 150.0f ? 150.0f : avail;
		int top = (int)( ScreenHeight * 0.01f );
		m_iDragY = top - ( (int)ScreenHeight - U( m_dh )) / 2;
	}
	else
	{
		m_bRaised = false;
		m_dh = m_fRaiseSavedH;
		m_iDragX = m_iRaiseSavedDragX;
		m_iDragY = m_iRaiseSavedDragY;
	}
	m_iWrapW = -1;
	m_bStick = true;
	Layout();
}

void CMenuPCConsole::DrawContents( void )
{
	UpdateRaise();

	const float W = m_dw, H = m_dh;

	// ---- resize by the bottom edge / bottom right corner --------------------
	{
		int bx = wx, by = wy + wh - U( 6 ), bw = ww, bh = U( 14 );
		int cx = wx + ww - U( 18 ), cy = wy + wh - U( 18 ), cs = U( 26 );
		if( !m_bRaised && m_iActive == 0 && PressedIn( cx, cy, cs, cs ))
			m_iActive = CON_ID_RESIZE_VH;
		else if( !m_bRaised && m_iActive == 0 && PressedIn( bx, by, bw, bh ))
			m_iActive = CON_ID_RESIZE_V;
		if( m_iActive == CON_ID_RESIZE_V || m_iActive == CON_ID_RESIZE_VH )
		{
			if( in.pressed )
			{
				m_fResizeW = m_dw; m_fResizeH = m_dh;
				m_iResizeDragX = m_iDragX; m_iResizeDragY = m_iDragY;
			}
			float oldW = m_dw, oldH = m_dh;
			m_dh = m_fResizeH + ( uiStatic.cursorY - in.py ) / k;
			if( m_iActive == CON_ID_RESIZE_VH )
				m_dw = m_fResizeW + ( uiStatic.cursorX - in.px ) / k;
			Resize();
			// the window is centered: move it so the top left corner stays
			m_iDragY = m_iResizeDragY + ( U( m_dh ) - U( m_fResizeH )) / 2;
			m_iDragX = m_iResizeDragX + ( U( m_dw ) - U( m_fResizeW )) / 2;
			if( oldW != m_dw || oldH != m_dh ) m_iWrapW = -1;
			if( !in.down )
			{
				m_iActive = 0;
				char v[32];
				snprintf( v, sizeof( v ), "%d", (int)m_dw ); EngFuncs::CvarSetString( "ui_console_w", v );
				snprintf( v, sizeof( v ), "%d", (int)m_dh ); EngFuncs::CvarSetString( "ui_console_h", v );
			}
			Layout();
		}
	}

	// ---- frame (drawn over the VGUI frame of CPCWindow) ----------------------
	UI_FillRect( wx - 1, wy - 1, ww + 2, wh + 2, C_BORDER( ));
	UI_FillRect( wx, wy, ww, wh, C_BG( ));
	UI_FillRect( X( 10 ), Y( 9 ), U( 10 ), U( 10 ), C_RED( ));
	HFont tf = TitleFont();
	PC_Text( tf, X( 26 ), Y( 0 ), U( 120 ), U( 28 ), "Console", C_TEXT(), QM_LEFT );
	{
		// close button: the window's own (CPCWindow) is at the same place
		int cx = X( W - 24 ), cy = Y( 5 ), cs = U( 16 );
		UI_DrawRectangleExt( cx - 1, cy - 1, cs + 2, cs + 2, PackRGBA( 140, 140, 140, 255 ), 1 );
		UI_FillRect( cx, cy, cs, cs, C_BG( ));
		int c = cs / 4, t = U( 1.6f ) < 1 ? 1 : U( 1.6f );
		for( int i = c; i < cs - c; i++ )
		{
			UI_FillRect( cx + i, cy + i, t, t, C_TEXT( ));
			UI_FillRect( cx + cs - 1 - i, cy + i, t, t, C_TEXT( ));
		}
	}

	// ---- tabs ---------------------------------------------------------------
	static const char *tabs[CONF_COUNT] = { "Tất cả", "Lỗi / Cảnh báo", "Chat", "Lệnh đã gõ" };
	HFont f = Font();
	{
		int x = X( 10 ), ty = Y( 31 ), th = U( 25 );
		for( int i = 0; i < CONF_COUNT; i++ )
		{
			int tw = PC_TextW( f, tabs[i] ) + U( 24 );
			bool on = i == m_iFilter;
			UI_FillRect( x, ty, tw, th + ( on ? 1 : 0 ), on ? C_BG() : C_TAB( ));
			UI_DrawRectangleExt( x, ty, tw, th, PackRGBA( 80, 80, 80, 255 ), 1 );
			if( on ) UI_FillRect( x + 1, ty + th - 1, tw - 2, 2, C_BG( ));
			PC_Text( f, x, ty, tw, th, tabs[i], on ? PackRGBA( 240, 240, 240, 255 ) : PackRGBA( 165, 165, 165, 255 ), QM_CENTER );
			if( m_iActive == 0 && ClickedIn( x, ty, tw, th ) && !on )
			{
				in.released = false;
				m_iFilter = i;
				m_iWrapW = -1;
				m_bStick = true;
				EngFuncs::PlayLocalSound( uiStatic.sounds[SND_LAUNCH] );
			}
			x += tw + U( 3 );
		}
	}

	// ---- search -------------------------------------------------------------
	{
		float sw = 150;
		Field( 1, W - 10 - sw, 34, sw, 19 );
		int sx = X( W - 10 - sw ), sy = Y( 34 );
		UI_FillRect( sx, sy, U( sw ), U( 19 ), C_LOGBG( ));
		UI_DrawRectangleExt( sx, sy, U( sw ), U( 19 ), PackRGBA( 80, 80, 80, 255 ), 1 );
		const char *q = fields[1].GetBuffer();
		if( !q[0] )
			PC_Text( SmallFont(), sx + U( 6 ), sy, U( sw - 8 ), U( 19 ), "Tìm trong log...", C_DARKTXT(), QM_LEFT );
		if( strcmp( q, m_szSearch ))
		{
			Q_strncpy( m_szSearch, q, sizeof( m_szSearch ));
			m_iWrapW = -1;
			m_bStick = true;
		}
	}

	// ---- log ------------------------------------------------------------------
	const float lx = 10, ly = 56, lw = W - 20, lh = H - 56 - 88;
	HFont lf = LogFont();
	float fs = FontScale();
	const float rowH = 11.0f * fs + 4.0f;
	bool showTime = Con_CvarF( "ui_console_time", 1.0f ) != 0.0f;
	if( showTime != m_bShowTime ) { m_bShowTime = showTime; m_iWrapW = -1; }
	m_iTimeW = m_bShowTime ? PC_TextW( lf, "[00:00:00]" ) + U( 8 ) : 0;
	int textW = U( lw ) - U( 16 ) - 2 - U( 10 ) - m_iTimeW;

	// new lines from the reader
	Con_Lock();
	bool changed = false;
	if( m_iSeenCleared != s_iCleared )
	{
		m_iSeenCleared = s_iCleared;
		m_iNumLines = 0;
		m_iNumRows = 0;
		m_iSeenAdded = 0;
		m_iSel = -1;
		changed = true;
	}
	if( m_iSeenAdded != s_iAdded )
	{
		unsigned int fresh = s_iAdded - m_iSeenAdded;
		bool full = fresh >= (unsigned int)s_iCount || m_iNumLines + (int)fresh > CON_MAX_LINES;
		if( full )
		{
			for( int i = 0; i < s_iCount; i++ )
				m_lines[i] = s_lines[( s_iFirst + i ) % CON_MAX_LINES];
			m_iNumLines = s_iCount;
			m_iWrapW = -1;
		}
		else
		{
			for( unsigned int j = 0; j < fresh; j++ )
			{
				int src = ( s_iFirst + s_iCount - (int)fresh + (int)j ) % CON_MAX_LINES;
				m_lines[m_iNumLines] = s_lines[src];
				if( m_iWrapW == textW && m_hWrapFont == lf )
					AddRows( m_iNumLines, textW, lf );
				m_iNumLines++;
			}
		}
		m_iSeenAdded = s_iAdded;
		changed = true;
	}
	Con_Unlock();

	if( m_iWrapW != textW || m_hWrapFont != lf )
	{
		Rebuild( textW, lf );
		changed = true;
	}

	int rh = U( rowH );
	float maxScroll = m_iNumRows * rh - U( lh ) + 2;
	if( maxScroll < 0 ) maxScroll = 0;
	if( changed && m_bStick && Con_CvarF( "ui_console_scroll", 1.0f ) != 0.0f )
		m_list.scroll = maxScroll;

	// suggestions: placed above the input line, over the log
	UpdateSuggestions();
	bool sugShow = m_iNumSug > 0 && !m_bSugHidden;
	const float sugRowH = 18.0f;
	if( sugShow )
	{
		m_sugRect[2] = U( 300 );
		m_sugRect[3] = U( sugRowH * m_iNumSug + 4 );
		m_sugRect[0] = X( lx + 18 );
		m_sugRect[1] = Y( ly + lh ) - m_sugRect[3] + U( 2 );
		int *r = m_sugRect;
		// a tap on the list must not reach the log under it
		if( in.pressed && in.px >= r[0] && in.px < r[0] + r[2] && in.py >= r[1] && in.py < r[1] + r[3] )
		{
			m_bSugDown = true;
			in.pressed = false;
		}
		if( m_bSugDown && in.released )
		{
			m_bSugDown = false;
			in.released = false;
			if( in.rx >= r[0] && in.rx < r[0] + r[2] && in.ry >= r[1] && in.ry < r[1] + r[3] )
			{
				int i = ( in.ry - r[1] - U( 2 )) / U( sugRowH );
				if( i >= 0 && i < m_iNumSug )
				{
					ApplySuggestion( i );
					sugShow = false;
					EngFuncs::PlayLocalSound( uiStatic.sounds[SND_LAUNCH] );
				}
			}
		}
	}

	// the log list in the dark colors (the list widget takes them from the scheme)
	{
		pcScheme_t keep = g_pcScheme;
		g_pcScheme.bgDark = C_LOGBG();
		g_pcScheme.bg = PackRGBA( 34, 34, 34, 255 );
		g_pcScheme.borderLight = PackRGBA( 70, 70, 70, 255 );
		g_pcScheme.borderDark = PackRGBA( 50, 50, 50, 255 );
		g_pcScheme.selBg = PackRGBA( 80, 32, 30, 255 );
		bool dbl;
		int clicked = List( 1, lx, ly, lw, lh, m_iNumRows, rowH, m_iSel, m_list, dbl );
		g_pcScheme = keep;

		if( clicked >= 0 )
		{
			if( dbl )
			{
				// double tap: the line goes to the input (typed commands without "] ")
				const char *t = m_lines[m_rows[clicked].line].text;
				if( t[0] == ']' ) { t++; while( *t == ' ' ) t++; }
				fields[0].SetBuffer( t );
				m_iSel = -1;
			}
			else
				m_iSel = ( m_iSel == clicked ) ? -1 : clicked;
		}
	}
	m_bStick = m_list.scroll >= maxScroll - rh / 2;

	if( m_iNumRows == 0 )
	{
		const char *empty = m_iNumLines ? "Không có dòng nào khớp" : ( s_bStarted ? "Đang chờ chữ từ console..." : "Không đọc được console gốc trên máy này" );
		PC_Text( Font(), X( lx ), Y( ly ), U( lw ), U( lh ), empty, C_DARKTXT(), QM_CENTER );
	}

	if( sugShow )
	{
		int *r = m_sugRect;
		UI_FillRect( r[0], r[1], r[2], r[3], PackRGBA( 42, 42, 42, 250 ));
		UI_DrawRectangleExt( r[0], r[1], r[2], r[3], C_RED(), 2 );
		HFont sf = LogFont();
		for( int i = 0; i < m_iNumSug; i++ )
		{
			int ry = r[1] + U( 2 ) + i * U( sugRowH );
			bool sel = i == m_iSugSel || ( m_iSugSel < 0 && i == 0 );
			if( sel ) UI_FillRect( r[0] + U( 2 ), ry, r[2] - U( 4 ), U( sugRowH ), PackRGBA( 80, 32, 30, 255 ));
			DText( sf, r[0] + U( 8 ), ry, r[2] - U( 90 ), U( sugRowH ), m_sug[i], C_TEXT(), QM_LEFT );
			const char *v = EngFuncs::GetCvarString( m_sug[i] );
			if( v && v[0] )
			{
				char q[48];
				snprintf( q, sizeof( q ), "\"%s\"", v );
				DText( sf, r[0] + r[2] - U( 88 ), ry, U( 80 ), U( sugRowH ), q, C_DIM(), QM_RIGHT );
			}
		}
	}

	// ---- input line + Send -------------------------------------------------
	{
		float iy = H - 82, ih = 26, bw = 70;
		Field( 0, lx, iy, lw - bw - 8, ih );
		int x = X( lx ), y = Y( iy ), w = U( lw - bw - 8 ), h = U( ih );
		UI_FillRect( x, y, w, h, C_LOGBG( ));
		UI_DrawRectangleExt( x, y, w, h, C_RED(), 2 );
		if( !fields[0].GetBuffer()[0] )
			PC_Text( Font(), x + U( 6 ), y, w - U( 10 ), h, "Nhập lệnh... (Tab: gợi ý, ↑ ↓: lệnh đã gõ)", C_DARKTXT(), QM_LEFT );
		if( DButton( 10, W - 10 - bw, iy, bw, ih, "Gửi", true ))
			Submit();
	}

	// ---- options -----------------------------------------------------------
	{
		float oy = H - 48;
		float x = 10;
		const char *names[3] = { "Tự cuộn", "Hiện giờ", "Màu theo loại" };
		const char *cvars[3] = { "ui_console_scroll", "ui_console_time", "ui_console_colors" };
		for( int i = 0; i < 3; i++ )
		{
			if( DCheck( x, oy, names[i], cvars[i] ))
				m_iWrapW = -1;
			x += 13 + 6 + PC_TextW( f, names[i] ) / k + 16;
		}

		// text size: tap the small / big A
		PC_Text( f, X( x ), Y( oy - 2 ), U( 60 ), U( 17 ), "Cỡ chữ", C_TEXT(), QM_LEFT );
		x += PC_TextW( f, "Cỡ chữ" ) / k + 8;
		float nfs = fs;
		if( DButton( 20, x, oy - 3, 20, 19, "A-" )) nfs = fs - 0.1f;
		char pct[16];
		snprintf( pct, sizeof( pct ), "%d%%", (int)( fs * 100.0f + 0.5f ));
		PC_Text( SmallFont(), X( x + 22 ), Y( oy - 3 ), U( 36 ), U( 19 ), pct, C_DIM(), QM_CENTER );
		if( DButton( 21, x + 60, oy - 3, 20, 19, "A+" )) nfs = fs + 0.1f;
		if( nfs != fs )
		{
			if( nfs < 0.7f ) nfs = 0.7f;
			if( nfs > 1.8f ) nfs = 1.8f;
			char v[16];
			snprintf( v, sizeof( v ), "%.1f", nfs );
			EngFuncs::CvarSetString( "ui_console_fontsize", v );
			m_iWrapW = -1;
		}
	}

	// ---- status + buttons --------------------------------------------------
	{
		float by = H - 28, bh = 20, bw = 66;
		// only short notes ("copied..."), for a few seconds
		float now = uiStatic.realTime / 1000.0f;
		if( m_szNote[0] && now < m_flNoteTime )
			PC_Text( SmallFont(), X( 10 ), Y( by ), U( W - 36 - 3 * ( bw + 6 )), U( bh ), m_szNote, C_DIM(), QM_LEFT );

		float bx = W - 26 - bw;
		if( DButton( 32, bx, by, bw, bh, "Đóng" )) { Hide(); return; }
		bx -= bw + 6;
		if( DButton( 31, bx, by, bw, bh, "Xóa log" ))
		{
			Con_Lock();
			s_iFirst = s_iCount = 0;
			s_iAdded = 0;
			s_iCleared++;
			Con_Unlock();
		}
		bx -= bw + 6;
		if( DButton( 30, bx, by, bw, bh, m_iSel >= 0 ? "Chép dòng" : "Sao chép" ))
			CopyText();
	}

	// ---- resize grips -------------------------------------------------------
	{
		unsigned int gc = ( m_iActive == CON_ID_RESIZE_V || m_iActive == CON_ID_RESIZE_VH ) ? C_RED() : PackRGBA( 110, 110, 110, 255 );
		int hw = U( 46 ), hh = U( 3 ) < 2 ? 2 : U( 3 );
		UI_FillRect( wx + ( ww - hw ) / 2, wy + wh - hh - U( 2 ), hw, hh, gc );
		int cx = wx + ww - U( 3 ), cy = wy + wh - U( 3 );
		int t = U( 1.4f ) < 1 ? 1 : U( 1.4f );
		for( int d = 1; d <= 3; d++ )
		{
			int len = U( 4.0f * d );
			for( int i = 0; i < len; i++ )
				UI_FillRect( cx - len + i, cy - i, t, t, gc );
		}
	}
}

void CMenuPCConsole::Submit( void )
{
	const char *text = fields[0].GetBuffer();
	while( *text == ' ' ) text++;
	if( !text[0] )
		return;

	char echo[300];
	snprintf( echo, sizeof( echo ), "] %s", text );
	Con_AddLine( echo, CONL_ECHO );

	// history (newest first, no doubles in a row)
	if( m_iHistCount == 0 || strcmp( m_hist[0], text ))
	{
		int n = m_iHistCount < CON_HISTORY ? m_iHistCount : CON_HISTORY - 1;
		for( int i = n; i > 0; i-- )
			memcpy( m_hist[i], m_hist[i - 1], sizeof( m_hist[0] ));
		Q_strncpy( m_hist[0], text, sizeof( m_hist[0] ));
		if( m_iHistCount < CON_HISTORY ) m_iHistCount++;
	}
	m_iHistPos = -1;

	char cmd[300];
	snprintf( cmd, sizeof( cmd ), "%s\n", text );
	fields[0].Clear();
	m_bStick = true;
	m_iNumSug = 0;

#if defined( __ANDROID__ )
	// the "Send" button took the focus: give it back, the keyboard stays for the next command
	SetCursorToItem( fields[0] );
#endif

	// the window may be closed by the command (disconnect, map...): send it last
	EngFuncs::ClientCmd( false, cmd );
}

bool CMenuPCConsole::OnKey( int key, bool down )
{
	if( !down )
		return false;

	bool sugShow = m_iNumSug > 0 && !m_bSugHidden;

	if( key == K_TAB && sugShow )
	{
		ApplySuggestion( m_iSugSel >= 0 ? m_iSugSel : 0 );
		return true;
	}
	if( key == K_ENTER || key == K_KP_ENTER )
	{
		if( sugShow && m_bSugNav && m_iSugSel >= 0 )
			ApplySuggestion( m_iSugSel );
		else
			Submit();
		return true;
	}
	if( key == K_ESCAPE && sugShow )
	{
		m_bSugHidden = true;
		return true;
	}
	if( key == K_UPARROW || key == K_DOWNARROW )
	{
		if( sugShow )
		{
			// the list is above the line: up = farther from the line
			if( key == K_UPARROW ) m_iSugSel = m_iSugSel < 0 ? m_iNumSug - 1 : ( m_iSugSel > 0 ? m_iSugSel - 1 : 0 );
			else m_iSugSel = m_iSugSel < 0 ? 0 : ( m_iSugSel + 1 < m_iNumSug ? m_iSugSel + 1 : m_iNumSug - 1 );
			m_bSugNav = true;
			return true;
		}
		if( !m_iHistCount ) return true;
		if( key == K_UPARROW ) m_iHistPos = m_iHistPos + 1 < m_iHistCount ? m_iHistPos + 1 : m_iHistCount - 1;
		else m_iHistPos--;
		if( m_iHistPos < 0 ) { m_iHistPos = -1; fields[0].Clear(); }
		else fields[0].SetBuffer( m_hist[m_iHistPos] );
		Q_strncpy( m_szSugFor, fields[0].GetBuffer(), sizeof( m_szSugFor )); // no list for history
		m_iNumSug = 0;
		return true;
	}
	if( key == K_PGUP || key == K_PGDN )
	{
		m_list.scroll += ( key == K_PGUP ? -1 : 1 ) * U( 15 ) * 10;
		return true;
	}
	// the console key closes the window like the old console
	if( key == '`' || key == '~' )
	{
		Hide();
		return true;
	}
	return false;
}

// ===========================================================================
static CMenuPCConsole *s_pConsole = NULL;
static bool s_bTriedStart = false;
static bool s_bCmdAdded = false;

static void PCConsole_Clear( void )
{
	Con_Lock();
	s_iFirst = s_iCount = 0;
	s_iAdded = 0;
	s_iCleared++;
	Con_Unlock();
}

static void Con_RegisterCvar( const char *name, const char *def )
{
	const char *v = EngFuncs::GetCvarString( name ); // NULL on some engines when missing
	if( !v || !v[0] )
		EngFuncs::CvarRegister( name, def, FCVAR_ARCHIVE );
}

static void PCConsole_Precache( void )
{
	// reading starts at once, so the window has the text from the start of the game
	if( !s_bStarted && !s_bTriedStart )
	{
		s_bTriedStart = true;
		s_bStop = false;
		Source_Start();
		if( !s_bStarted )
			Con_AddLine( "This window can't read the engine console here, commands still work.", CONL_INFO );
#if defined( _WIN32 )
		if( s_bStarted && !EngFuncs::FileExists( "engine.log", 0 ))
			Con_AddLine( "Start the game with -log to see the console text here.", CONL_INFO );
#endif
	}
	if( !s_bCmdAdded )
	{
		s_bCmdAdded = true;
		EngFuncs::Cmd_AddCommand( "ui_console_clear", PCConsole_Clear );
	}
	Con_RegisterCvar( "ui_console_native", "0" );
	Con_RegisterCvar( "ui_console_w", "540" );
	Con_RegisterCvar( "ui_console_h", "340" );
	Con_RegisterCvar( "ui_console_time", "1" );
	Con_RegisterCvar( "ui_console_colors", "1" );
	Con_RegisterCvar( "ui_console_scroll", "1" );
	Con_RegisterCvar( "ui_console_fontsize", "1.0" );

	delete s_pConsole;
	s_pConsole = new CMenuPCConsole();
}

static void PCConsole_Shutdown( void )
{
	delete s_pConsole;
	s_pConsole = NULL;

	// the menu library is unloaded after this: the reader thread must stop first
	Source_Stop();
	s_bTriedStart = false;
}

// console command "ui_console": main menu button, a key or a touch button while playing
ADD_MENU4( ui_console, PCConsole_Precache, UI_PCConsole_Menu, PCConsole_Shutdown );
void UI_PCConsole_Menu( void )
{
	if( !s_pConsole )
		return;

	bool direct = false;
	if( !UI_IsVisible( ))
	{
		UI_Main_Menu();
		EngFuncs::KEY_SetDest( KEY_MENU );
		direct = true;
	}
	if( s_pConsole->IsVisible( ))
		return;
	s_pConsole->Show();
	s_pConsole->m_bDirect = direct;
}

// main menu "Console" button: the new window unless ui_console_native is 1
bool UI_PCConsole_Open( void )
{
	if( !s_pConsole || EngFuncs::GetCvarFloat( "ui_console_native" ) != 0.0f )
		return false;
	UI_PCConsole_Menu();
	return true;
}
