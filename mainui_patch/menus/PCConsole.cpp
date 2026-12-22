/*
PCConsole.cpp -- [cs16-console] console

The engine console can't be reskinned, so this one shows a copy of its text and
sends the typed commands to the engine: colors by kind, text size, copy / clear,
command suggestions while typing (names come from "cvarlist" + "cmdlist", read once
from the console text). Three styles, changed with the "Style" button (ui_console_style):
  A  window with round corners, buttons in the title row
  B  comes down from the top edge over the whole width, like the engine console. The
     tab under it closes it (tap) or changes its height (drag, kept in ui_console_drop)
  C  window with the buttons in a bar at the right side, tinted warnings / errors
A and C are moved by the title row and resized by the bottom edge / bottom right corner
(size kept in ui_console_w / ui_console_h).

Where the text comes from (the menu API has no way to read the console):
  Android  - the engine writes every console line to the system log (tag "Xash"),
             a "logcat" process started by the menu reads the lines of this game
  Linux    - the engine writes every line to stdout, the menu puts a pipe there
             (the text still goes to the old stdout too)
  Windows  - engine.log, only when the game is started with -log

Commands / cvars:
  ui_console          open the console (bind a key or a touch button to it)
  ui_console_native   1 = the "Console" button of the main menu opens the old console
  ui_console_clear    clear the window
  ui_console_fontsize text size, 0.7 ... 1.8 (also: A- and A+ at the bottom)
  ui_console_style    0 = A, 1 = B, 2 = C
  ui_console_drop     style B: height of the panel, 0.3 ... 0.92 of the screen
  ui_console_colors, ui_console_scroll   options of the window

Texts of the window are English here, PC_Text / L() translate them (PCLang.cpp).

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
#include <math.h>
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
};

#define CON_MAX_ROWS ( CON_MAX_LINES * 3 )
#define CON_MAX_SUG  8

// design units: the scale comes from the screen height only
#define CON_SCALE_H  580.0f
#define CON_DROP_W   700.0f // narrow screens: smaller scale, so the buttons fit
#define CON_PAD      20.0f
#define CON_BAR_H    42.0f  // input line + buttons
#define CON_TAB_W    64.0f
#define CON_TAB_H    18.0f
#define CON_DROP_MIN 0.30f
#define CON_DROP_MAX 0.92f
#define CON_DROP_DEF 0.55f
#define CON_OPEN_MS  160    // time to come down

// windows (styles A and C)
#define CON_REF_H    ( CON_SCALE_H - 140.0f ) // CPCWindow adds 140: same scale as style B
#define CON_DEF_W    540.0f
#define CON_DEF_H    340.0f
#define CON_MIN_W    470.0f
#define CON_MIN_H    280.0f
#define CON_HEAD_H   36.0f  // title row
#define CON_SIDE_W   48.0f  // button bar of style C

#define CON_ID_TAB       -300
#define CON_ID_MOVE      -301
#define CON_ID_RESIZE_V  -302
#define CON_ID_RESIZE_VH -303

enum { CONS_ROUND = 0, CONS_DROP, CONS_SIDE, CONS_COUNT };
enum { ICON_X = 0, ICON_COPY, ICON_TRASH, ICON_STYLE, ICON_SEND };
enum { BTN_NORMAL = 0, BTN_MAIN, BTN_FLAT };

static int s_iStyle = CONS_DROP; // style drawn now

enum { CONF_ALL = 0, CONF_PROBLEMS, CONF_CHAT, CONF_TYPED, CONF_COUNT };

static unsigned int C_PANEL( void )
{
	if( s_iStyle == CONS_ROUND ) return PackRGBA( 20, 22, 26, 238 );
	if( s_iStyle == CONS_SIDE ) return PackRGBA( 27, 30, 35, 250 );
	return PackRGBA( 12, 14, 17, 226 );
}
static unsigned int C_POPUP( void )   { return PackRGBA( 44, 48, 56, 250 ); }
static unsigned int C_LINE( void )    { return PackRGBA( 255, 255, 255, 36 ); }
static unsigned int C_BTN( void )     { return PackRGBA( 255, 255, 255, 24 ); }
static unsigned int C_BTNHOT( void )  { return PackRGBA( 255, 255, 255, 60 ); }
static unsigned int C_ACCENT( int a = 255 )
{
	if( s_iStyle == CONS_ROUND ) return PackRGBA( 240, 102, 44, a );
	if( s_iStyle == CONS_SIDE ) return PackRGBA( 74, 144, 226, a );
	return PackRGBA( 222, 155, 53, a );
}
static unsigned int C_ACCENTHOT( void )
{
	if( s_iStyle == CONS_ROUND ) return PackRGBA( 255, 140, 90, 255 );
	if( s_iStyle == CONS_SIDE ) return PackRGBA( 120, 178, 245, 255 );
	return PackRGBA( 245, 185, 85, 255 );
}
static unsigned int C_SEL( void )      { return C_ACCENT( 60 ); }
static unsigned int C_ONACCENT( void ) { return s_iStyle == CONS_DROP ? PackRGBA( 20, 18, 14, 255 ) : PackRGBA( 255, 255, 255, 255 ); }
static unsigned int C_TEXT( void )    { return PackRGBA( 225, 228, 232, 255 ); }
static unsigned int C_DIM( void )     { return PackRGBA( 150, 154, 160, 255 ); }
static unsigned int C_DARKTXT( void ) { return PackRGBA( 125, 130, 137, 255 ); }

class CMenuPCConsole : public CPCWindow
{
public:
	typedef CPCWindow BaseClass;
	CMenuPCConsole() : CPCWindow( "CMenuPCConsole", "Console", CON_DEF_W, CON_DEF_H )
	{
		m_iNumRows = 0;
		m_iNumLines = 0;
		m_iSeenAdded = 0;
		m_iSeenCleared = 0;
		m_iWrapW = -1;
		m_iLogH = 0;
		m_hWrapFont = 0;
		m_bStick = true;
		m_iHistCount = 0;
		m_iHistPos = -1;
		m_bDirect = false;
		m_iFilter = CONF_ALL;
		m_szSearch[0] = 0;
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
		m_fScaleRefH = CON_REF_H;
		m_iLastStyle = -1;
		m_bPlaced = false;
		m_fRowPad = 0;
		m_fResizeW = m_fResizeH = 0;
		m_iResizeDragX = m_iResizeDragY = 0;
		m_fDrop = m_fDragDrop = CON_DROP_DEF;
		m_bTabMoved = false;
		m_iOpenTime = 0;
	}

	void Show() override;
	void Hide() override;
	bool DrawFrame( void ) override;
	void DrawContents( void ) override;
	void DrawListRow( int listId, int row, int x, int y, int w, int h, bool selected ) override;
	bool OnKey( int key, bool down ) override;
	bool KeyUp( int key ) override
	{
		if( OnKey( key, false )) return true;
		return BaseClass::KeyUp( key );
	}

	bool m_bDirect; // opened while playing: close goes back to the game

	// not a root window: the window under it (main menu) is still drawn behind the console
	bool IsRoot() const override { return false; }

private:
	void InitWindow( void ) override;
	void Layout( void ) override;
	void Submit( void );
	void Rebuild( int width, HFont f );
	bool LineVisible( const conLine_t &l ) const;
	void AddRows( int line, int width, HFont f );
	void Note( const char *s );
	void CopyText( void );
	void DrawRound( void );
	void DrawDrop( void );
	void DrawSide( void );
	void DrawLog( float lx, float ly, float lw, float lh, float pad );
	void DrawInput( float x, float y, float w, float h );
	void InputTap( float x, float y, float w, float h );
	void MoveAndResize( float headW );
	void ClampSize( void );
	void NextStyle( void );
	void ClearLog( void );
	void StepFont( int step );
	void DrawTab( void );
	void SetDrop( float v );
	void UpdateSuggestions( void );
	void ApplySuggestion( int i );

	// small widgets of this style (design units)
	bool HitButton( int id, float x, float y, float w, float h, bool &held );
	bool DButton( int id, float x, float y, float w, float h, const char *label, int kind = BTN_NORMAL );
	bool IconButton( int id, float x, float y, float w, float h, int icon, const char *label = NULL );
	HFont BoldFont( void );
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
	int m_iWrapW, m_iLogH;
	HFont m_hWrapFont;
	bool m_bStick;    // follows new text (scrolled to the bottom)
	pcListState_t m_list;
	int m_iSel;       // selected row (copy)

	int m_iFilter;
	char m_szSearch[64];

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

	int m_iLastStyle;
	float m_fRowPad;    // space left of the text of a log row
	bool m_bPlaced;     // the window got its first place
	float m_fResizeW, m_fResizeH;
	int m_iResizeDragX, m_iResizeDragY;

	// style B: height of the panel (part of the screen) and the tab under it
	float m_fDrop, m_fDragDrop;
	bool m_bTabMoved;
	int m_iOpenTime;

	pcFont_t m_fLog, m_fSmall, m_fBold;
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
	m_iNumFields = 1; // input line only (the search field was removed)
	fields[0].bNoBack = true;
	fields[0].iMaxLength = 255;
	fields[0].bAllowColorstrings = true;
}

void CMenuPCConsole::SetDrop( float v )
{
	if( v < CON_DROP_MIN ) v = CON_DROP_MIN;
	if( v > CON_DROP_MAX ) v = CON_DROP_MAX;
	m_fDrop = v;
}

void CMenuPCConsole::ClampSize( void )
{
	float kRef = ScreenHeight / CON_SCALE_H * PCWin_Scale();
	if( kRef <= 0.0f ) kRef = 1.0f;
	float maxW = ScreenWidth * 0.98f / kRef, maxH = ScreenHeight * 0.98f / kRef;
	if( m_dw > maxW ) m_dw = maxW;
	if( m_dh > maxH ) m_dh = maxH;
	if( m_dw < CON_MIN_W ) m_dw = CON_MIN_W;
	if( m_dh < CON_MIN_H ) m_dh = CON_MIN_H;
}

void CMenuPCConsole::Layout( void )
{
	int style = (int)Con_CvarF( "ui_console_style", CONS_DROP );
	if( style < 0 || style >= CONS_COUNT ) style = CONS_DROP;
	s_iStyle = style;
	if( style != m_iLastStyle )
	{
		m_iLastStyle = style;
		m_iActive = 0;
		m_iWrapW = -1;
		if( style != CONS_DROP )
		{
			m_dw = Con_CvarF( "ui_console_w", CON_DEF_W );
			m_dh = Con_CvarF( "ui_console_h", CON_DEF_H );
			ClampSize();
		}
	}

	if( style != CONS_DROP )
	{
		CPCWindow::Layout();
		if( !m_bPlaced )
		{
			// first time: near the top edge, more room for the on-screen keyboard
			m_bPlaced = true;
			m_iDragY = U( 12 ) - ( (int)ScreenHeight - wh ) / 2;
			CPCWindow::Layout();
		}
		return;
	}

	// style B: the whole width of the screen, at its top edge
	k = ScreenHeight / CON_SCALE_H * PCWin_Scale();
	if( k > ScreenWidth / CON_DROP_W ) k = ScreenWidth / CON_DROP_W;
	if( k <= 0.0f ) k = 1.0f;

	ww = (int)ScreenWidth;
	wh = (int)( ScreenHeight * m_fDrop );
	m_dw = ww / k;
	m_dh = wh / k;
	wx = 0;
	wy = 0;

	int t = uiStatic.realTime - m_iOpenTime;
	if( t >= 0 && t < CON_OPEN_MS )
	{
		float left = 1.0f - (float)t / CON_OPEN_MS;
		wy = -(int)( wh * left * left );
	}
}

void CMenuPCConsole::Show( void )
{
	SetDrop( Con_CvarF( "ui_console_drop", CON_DROP_DEF ));
	m_iOpenTime = uiStatic.realTime;
	BaseClass::Show();
	m_bStick = true;
	m_iWrapW = -1; // wrap again (size may have changed)
	m_iSel = -1;
	m_bSugHidden = false;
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

	if( len == 0 )
	{
		if( m_iNumRows < CON_MAX_ROWS )
		{
			conRow_t &r = m_rows[m_iNumRows++];
			r.line = i; r.ofs = 0; r.len = 0;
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
		r.line = i; r.ofs = (short)ofs; r.len = (short)n;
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
	if( l.type == CONL_ECHO && r.ofs == 0 && buf[0] == ']' )
		buf[0] = '>'; // same sign as the input line

	unsigned int col = PackRGBA( 200, 204, 208, 255 );
	if( Con_CvarF( "ui_console_colors", 1.0f ) != 0.0f )
	{
		switch( l.type )
		{
		case CONL_WARN:  col = PackRGBA( 240, 200, 90, 255 ); break;
		case CONL_ERROR: col = PackRGBA( 255, 110, 100, 255 ); break;
		case CONL_ECHO:  col = C_ACCENT(); break;
		case CONL_CHAT:  col = PackRGBA( 130, 215, 135, 255 ); break;
		case CONL_INFO:  col = C_DIM(); break;
		default: break;
		}
	}

	if( s_iStyle == CONS_SIDE && l.type != CONL_INFO && l.type != CONL_NORMAL )
	{
		// tinted row with a bar in the color of the text
		int cr, cg, cb, ca;
		UnpackRGBA( cr, cg, cb, ca, col );
		if( !selected ) UI_FillRect( x, y, w, h, PackRGBA( cr, cg, cb, 30 ));
		UI_FillRect( x, y, U( 2 ), h, col );
	}
	DText( LogFont(), x + U( m_fRowPad ), y, w - U( m_fRowPad ), h, buf, col, QM_LEFT );
}

// filled rectangle with round corners
static void Con_RoundRect( int x, int y, int w, int h, int r, unsigned int col )
{
	if( r * 2 > h ) r = h / 2;
	for( int i = 0; i < r; i++ )
	{
		float dy = r - i - 0.5f;
		int cut = r - (int)( sqrt( (float)r * r - dy * dy ) + 0.5f );
		UI_FillRect( x + cut, y + i, w - cut * 2, 1, col );
		UI_FillRect( x + cut, y + h - 1 - i, w - cut * 2, 1, col );
	}
	UI_FillRect( x, y + r, w, h - r * 2, col );
}

// outline of the same shape
static void Con_RoundFrame( int x, int y, int w, int h, int r, int t, unsigned int col )
{
	if( r * 2 > h ) r = h / 2;
	int prev = r;
	for( int i = 0; i < r; i++ )
	{
		float dy = r - i - 0.5f;
		int cut = r - (int)( sqrt( (float)r * r - dy * dy ) + 0.5f );
		int len = prev - cut > t ? prev - cut : t;
		if( i > 0 )
		{
			UI_FillRect( x + cut, y + i, len, 1, col );
			UI_FillRect( x + w - cut - len, y + i, len, 1, col );
			UI_FillRect( x + cut, y + h - 1 - i, len, 1, col );
			UI_FillRect( x + w - cut - len, y + h - 1 - i, len, 1, col );
		}
		else
		{
			UI_FillRect( x + cut, y, w - cut * 2, t, col );
			UI_FillRect( x + cut, y + h - t, w - cut * 2, t, col );
		}
		prev = cut;
	}
	UI_FillRect( x, y + r, t, h - r * 2, col );
	UI_FillRect( x + w - t, y + r, t, h - r * 2, col );
}

// icon in a box of s x s pixels around cx, cy
static void Con_Icon( int icon, int cx, int cy, int s, int t, unsigned int col )
{
	int x = cx - s / 2, y = cy - s / 2;
	#define CON_BOX( bx, by, bw, bh ) UI_DrawRectangleExt( bx, by, bw, bh, col, t )
	switch( icon )
	{
	case ICON_X:
		for( int i = s / 8; i < s - s / 8; i++ )
		{
			UI_FillRect( x + i, y + i, t, t, col );
			UI_FillRect( x + s - 1 - i, y + i, t, t, col );
		}
		break;
	case ICON_COPY:
	{
		int w = s * 6 / 10, h = s * 7 / 10, ox = s - w, oy = s - h;
		CON_BOX( x + ox, y + oy, w, h );
		// the sheet behind it: only the part that is seen
		UI_FillRect( x, y, w, t, col );
		UI_FillRect( x, y, t, h, col );
		UI_FillRect( x, y + h - t, ox - t, t, col );
		UI_FillRect( x + w - t, y, t, oy - t, col );
		break;
	}
	case ICON_TRASH:
	{
		int in = s / 7;
		UI_FillRect( x, y + s / 5, s, t, col );
		UI_FillRect( x + s / 3, y, s - s / 3 * 2, t, col );
		UI_FillRect( x + s / 3, y, t, s / 5, col );
		UI_FillRect( x + s - s / 3 - t, y, t, s / 5, col );
		UI_FillRect( x + in, y + s / 5, t, s - s / 5, col );
		UI_FillRect( x + s - in - t, y + s / 5, t, s - s / 5, col );
		UI_FillRect( x + in, y + s - t, s - in * 2, t, col );
		UI_FillRect( x + s * 2 / 5 - t / 2, y + s * 2 / 5, t, s * 2 / 5, col );
		UI_FillRect( x + s * 3 / 5 - t / 2, y + s * 2 / 5, t, s * 2 / 5, col );
		break;
	}
	case ICON_STYLE:
		CON_BOX( x, y + s / 10, s, s - s / 10 * 2 );
		UI_FillRect( x, y + s * 4 / 10, s, t, col );
		UI_FillRect( x + s * 6 / 10, y + s * 4 / 10, t, s / 2 - t, col );
		break;
	case ICON_SEND:
		for( int i = 0; i < s; i++ )
		{
			float a = 1.0f - fabs( i + 0.5f - s * 0.5f ) / ( s * 0.5f ); // 0 at the ends, 1 in the middle
			int x0 = (int)( s * 0.22f * a ), x1 = (int)( s * a );
			UI_FillRect( x + x0, y + i, x1 - x0, 1, col );
		}
		break;
	}
	#undef CON_BOX
}

HFont CMenuPCConsole::BoldFont( void )
{
	return m_fBold.GetPx( g_pcScheme.font, U( 12.5f ), true );
}

bool CMenuPCConsole::HitButton( int id, float fx, float fy, float fw, float fh, bool &held )
{
	int x = X( fx ), y = Y( fy ), w = U( fw ), h = U( fh );
	if( m_iActive == 0 && PressedIn( x, y, w, h )) m_iActive = id;
	held = m_iActive == id && in.down && InRect( x, y, w, h );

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

bool CMenuPCConsole::DButton( int id, float fx, float fy, float fw, float fh, const char *label, int kind )
{
	int x = X( fx ), y = Y( fy ), w = U( fw ), h = U( fh );
	bool held;
	bool click = HitButton( id, fx, fy, fw, fh, held );

	if( kind == BTN_MAIN ) Con_RoundRect( x, y, w, h, U( 3 ), held ? C_ACCENTHOT() : C_ACCENT( ));
	else if( kind == BTN_NORMAL || held ) Con_RoundRect( x, y, w, h, U( 3 ), held ? C_BTNHOT() : C_BTN( ));
	PC_Text( kind == BTN_MAIN ? BoldFont() : Font(), x, y, w, h, label, kind == BTN_MAIN ? C_ONACCENT() : C_TEXT(), QM_CENTER );
	return click;
}

// flat button with an icon, small text under it when there is a label
bool CMenuPCConsole::IconButton( int id, float fx, float fy, float fw, float fh, int icon, const char *label )
{
	int x = X( fx ), y = Y( fy ), w = U( fw ), h = U( fh );
	bool held;
	bool click = HitButton( id, fx, fy, fw, fh, held );
	int t = U( 1.3f ) < 1 ? 1 : U( 1.3f );

	if( icon == ICON_SEND )
	{
		Con_RoundRect( x, y, w, h, h / 2, held ? C_ACCENTHOT() : C_ACCENT( ));
		Con_Icon( icon, x + w / 2 + U( 1 ), y + h / 2, U( 12 ), t, C_ONACCENT( ));
		return click;
	}
	if( held ) Con_RoundRect( x, y, w, h, U( 4 ), C_BTNHOT( ));
	int textH = label ? U( 13 ) : 0;
	Con_Icon( icon, x + w / 2, y + ( h - textH ) / 2, U( 12 ), t, C_TEXT( ));
	if( label )
		PC_Text( SmallFont(), x, y + h - textH - U( 2 ), w, textH, label, C_DIM(), QM_CENTER );
	return click;
}

void CMenuPCConsole::NextStyle( void )
{
	static const char *const names[CONS_COUNT] = { "Style A: rounded window", "Style B: drop-down", "Style C: side buttons" };
	int next = ( s_iStyle + 1 ) % CONS_COUNT;
	EngFuncs::CvarSetValue( "ui_console_style", (float)next );
	Note( names[next] );
}

void CMenuPCConsole::ClearLog( void )
{
	Con_Lock();
	s_iFirst = s_iCount = 0;
	s_iAdded = 0;
	s_iCleared++;
	Con_Unlock();
}

void CMenuPCConsole::StepFont( int step )
{
	int tenths = (int)( FontScale() * 10.0f + 0.5f ) + step;
	if( tenths < 7 ) tenths = 7;
	if( tenths > 18 ) tenths = 18;
	char v[16];
	snprintf( v, sizeof( v ), "%d.%d", tenths / 10, tenths % 10 );
	EngFuncs::CvarSetString( "ui_console_fontsize", v );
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
			int len = (int)strlen( m_lines[i].text ) + 1;
			if( total + len >= (int)sizeof( buf ) - 1 ) { start = i + 1; break; }
			total += len;
		}
		for( int i = start; i < m_iNumLines && n < (int)sizeof( buf ) - 1; i++ )
		{
			if( !LineVisible( m_lines[i] )) continue;
			n += snprintf( buf + n, sizeof( buf ) - n, "%s\n", m_lines[i].text );
			count++;
		}
	}
	if( n <= 0 ) { Note( "Nothing to copy" ); return; }

	char msg[96];
	if( Con_SetClipboard( buf ))
		snprintf( msg, sizeof( msg ), L( "Lines copied: %d" ), count );
	else
		Q_strncpy( msg, "This device does not allow copying", sizeof( msg ));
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

// tab under the panel: tap = close, drag = height of the panel
void CMenuPCConsole::DrawTab( void )
{
	int w = U( CON_TAB_W ), h = U( CON_TAB_H );
	int x = ( ww - w ) / 2, y = wy + wh;
	int m = U( 10 ); // the finger may miss it a little

	if( m_iActive == 0 && PressedIn( x - m, y, w + m * 2, h + m ))
	{
		m_iActive = CON_ID_TAB;
		m_bTabMoved = false;
		m_fDragDrop = m_fDrop;
	}
	bool held = m_iActive == CON_ID_TAB;

	Con_RoundRect( x, y - U( 4 ), w, h + U( 4 ), U( 4 ), C_PANEL( ));
	unsigned int col = held ? C_ACCENTHOT() : C_ACCENT();
	int s = U( 5 ), t = U( 1.6f ) < 1 ? 1 : U( 1.6f );
	int cx = x + w / 2, cy = y + h / 2 - s / 2;
	for( int i = 0; i <= s; i++ )
	{
		UI_FillRect( cx - i, cy + i, t, t, col );
		UI_FillRect( cx + i, cy + i, t, t, col );
	}

	if( !held )
		return;

	int dy = uiStatic.cursorY - in.py;
	if( abs( dy ) > U( 6 )) m_bTabMoved = true;
	if( m_bTabMoved )
		SetDrop( m_fDragDrop + (float)dy / ScreenHeight );
	if( !in.down )
	{
		m_iActive = 0;
		in.released = false;
		if( m_bTabMoved )
		{
			char v[16];
			snprintf( v, sizeof( v ), "%.2f", m_fDrop );
			EngFuncs::CvarSetString( "ui_console_drop", v );
		}
		else
		{
			EngFuncs::PlayLocalSound( uiStatic.sounds[SND_LAUNCH] );
			Hide();
		}
	}
}

bool CMenuPCConsole::DrawFrame( void )
{
	if( s_iStyle != CONS_DROP )
	{
		int r = U( s_iStyle == CONS_ROUND ? 10 : 4 );
		Con_RoundRect( wx, wy, ww, wh, r, C_PANEL( ));
		Con_RoundFrame( wx, wy, ww, wh, r, 1, s_iStyle == CONS_ROUND ? C_LINE() : PackRGBA( 62, 68, 77, 255 ));
		return true;
	}

	UI_FillRect( wx, wy, ww, wh, C_PANEL( ));
	// shadow under the panel
	int step = U( 2 ) < 1 ? 1 : U( 2 );
	for( int i = 0; i < 6; i++ )
		UI_FillRect( wx, wy + wh + i * step, ww, step, PackRGBA( 0, 0, 0, 96 - i * 16 ));
	int line = U( 1.5f ) < 1 ? 1 : U( 1.5f );
	UI_FillRect( wx, wy + wh - line, ww, line, C_ACCENT( ));
	return true;
}

void CMenuPCConsole::DrawContents( void )
{
	switch( s_iStyle )
	{
	case CONS_ROUND: DrawRound(); break;
	case CONS_SIDE:  DrawSide(); break;
	default:         DrawDrop(); break;
	}
}

// text of the console with suggestions and notes over it; pad = space left of the text
void CMenuPCConsole::DrawLog( float lx, float ly, float lw, float lh, float pad )
{
	m_fRowPad = pad;
	HFont lf = LogFont();
	float fs = FontScale();
	const float rowH = 11.0f * fs + 4.0f;
	int textW = U( lw ) - U( 16 ) - 2 - U( 6 + pad );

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

	if( m_iLogH != U( lh ))
	{
		m_iLogH = U( lh ); // height changed: stay at the newest line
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
	const float sugRowH = rowH + 3.0f > 18.0f ? rowH + 3.0f : 18.0f;
	if( sugShow )
	{
		m_sugRect[2] = U( 300 );
		m_sugRect[3] = U( sugRowH * m_iNumSug + 4 );
		m_sugRect[0] = X( lx + 12 );
		m_sugRect[1] = Y( ly + lh ) - m_sugRect[3];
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

	// the list widget takes its colors from the scheme: only the text is wanted here
	{
		pcScheme_t keep = g_pcScheme;
		g_pcScheme.bgDark = g_pcScheme.bg = PackRGBA( 0, 0, 0, 0 );
		g_pcScheme.borderLight = g_pcScheme.borderDark = PackRGBA( 0, 0, 0, 0 );
		g_pcScheme.selBg = C_SEL();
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

	// thin scroll bar
	if( maxScroll > 0 )
	{
		int h = U( lh ), th = (int)( (float)h * h / ( m_iNumRows * rh ));
		if( th < U( 24 )) th = U( 24 );
		int bx = X( lx + lw ) - U( 8 ), bw = U( 3 ) < 2 ? 2 : U( 3 );
		UI_FillRect( bx, Y( ly ), bw, h, C_BTN( ));
		UI_FillRect( bx, Y( ly ) + (int)(( h - th ) * ( m_list.scroll / maxScroll )), bw, th, m_bStick ? PackRGBA( 255, 255, 255, 90 ) : C_ACCENT( ));
	}

	if( m_iNumRows == 0 )
	{
		const char *empty = m_iNumLines ? "No matching lines" : ( s_bStarted ? "Waiting for console text..." : "The game console can't be read on this device" );
		PC_Text( Font(), X( lx ), Y( ly ), U( lw ), U( lh ), empty, C_DARKTXT(), QM_CENTER );
	}

	if( sugShow )
	{
		int *r = m_sugRect;
		Con_RoundRect( r[0], r[1], r[2], r[3], U( 3 ), C_POPUP( ));
		HFont sf = LogFont();
		for( int i = 0; i < m_iNumSug; i++ )
		{
			int ry = r[1] + U( 2 ) + i * U( sugRowH );
			bool sel = i == m_iSugSel || ( m_iSugSel < 0 && i == 0 );
			if( sel ) UI_FillRect( r[0] + U( 2 ), ry, r[2] - U( 4 ), U( sugRowH ), C_SEL( ));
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

	// short notes ("copied..."), for a few seconds
	if( m_szNote[0] && uiStatic.realTime / 1000.0f < m_flNoteTime )
	{
		HFont f = SmallFont();
		int w = PC_TextW( f, m_szNote ) + U( 20 ), h = U( 20 );
		int x = X( lx + lw - 12 ) - w, y = Y( ly + lh ) - h - U( 2 );
		Con_RoundRect( x, y, w, h, U( 3 ), C_POPUP( ));
		PC_Text( f, x, y, w, h, m_szNote, C_TEXT(), QM_CENTER );
	}
}

// text field without a box, the styles draw what is around it
void CMenuPCConsole::DrawInput( float x, float y, float w, float h )
{
	pcScheme_t keep = g_pcScheme;
	g_pcScheme.bgDark = g_pcScheme.borderLight = g_pcScheme.borderDark = PackRGBA( 0, 0, 0, 0 );
	Field( 0, x, y, w, h );
	g_pcScheme = keep;
	if( !fields[0].GetBuffer()[0] )
		PC_Text( Font(), X( x + 5 ), Y( y ), U( w - 10 ), U( h ), "Type a command...", C_DARKTXT(), QM_LEFT );
}

// place next to the field (the ">" sign): same as a tap on the field
void CMenuPCConsole::InputTap( float x, float y, float w, float h )
{
	if( m_iActive == 0 && ClickedIn( X( x ), Y( y ), U( w ), U( h )))
	{
		in.released = false;
		SetCursorToItem( fields[0] );
		fields[0].ShowKeyboard();
	}
}

// styles A and C: drag by the title row, resize by the bottom edge / corner.
// Called after the buttons, so they get the finger first
void CMenuPCConsole::MoveAndResize( float headW )
{
	if( m_iActive == 0 )
	{
		int id = 0;
		if( PressedIn( wx + ww - U( 16 ), wy + wh - U( 16 ), U( 28 ), U( 28 ))) id = CON_ID_RESIZE_VH;
		else if( PressedIn( wx, wy + wh - U( 5 ), ww, U( 17 ))) id = CON_ID_RESIZE_V;
		else if( PressedIn( wx, wy, U( headW ), U( CON_HEAD_H ))) id = CON_ID_MOVE;
		if( id )
		{
			m_iActive = id;
			m_fResizeW = m_dw; m_fResizeH = m_dh;
			m_iResizeDragX = m_iDragX; m_iResizeDragY = m_iDragY;
		}
	}

	bool resize = m_iActive == CON_ID_RESIZE_V || m_iActive == CON_ID_RESIZE_VH;
	if( m_iActive == CON_ID_MOVE )
	{
		m_iDragX = m_iResizeDragX + ( uiStatic.cursorX - in.px );
		m_iDragY = m_iResizeDragY + ( uiStatic.cursorY - in.py );
		if( !in.down ) { m_iActive = 0; in.released = false; }
	}
	else if( resize )
	{
		m_dh = m_fResizeH + ( uiStatic.cursorY - in.py ) / k;
		if( m_iActive == CON_ID_RESIZE_VH )
			m_dw = m_fResizeW + ( uiStatic.cursorX - in.px ) / k;
		ClampSize();
		// the window is centered: move it so the top left corner stays
		m_iDragX = m_iResizeDragX + ( U( m_dw ) - U( m_fResizeW )) / 2;
		m_iDragY = m_iResizeDragY + ( U( m_dh ) - U( m_fResizeH )) / 2;
		if( !in.down )
		{
			m_iActive = 0;
			in.released = false;
			EngFuncs::CvarSetValue( "ui_console_w", (float)(int)m_dw );
			EngFuncs::CvarSetValue( "ui_console_h", (float)(int)m_dh );
		}
	}

	// grips
	unsigned int gc = resize ? C_ACCENT() : PackRGBA( 110, 117, 126, 255 );
	int hw = U( 40 ), hh = U( 2 ) < 2 ? 2 : U( 2 );
	UI_FillRect( wx + ( ww - hw ) / 2, wy + wh - hh - U( 2 ), hw, hh, gc );
	if( s_iStyle == CONS_SIDE )
	{
		int cx = wx + ww - U( 5 ), cy = wy + wh - U( 5 ), t = U( 1.2f ) < 1 ? 1 : U( 1.2f );
		for( int d = 1; d <= 3; d++ )
			for( int i = 0, len = U( 3.5f * d ); i < len; i++ )
				UI_FillRect( cx - len + i, cy - i, t, t, gc );
	}
}

// style A: round corners, icons in the title row, round input line
void CMenuPCConsole::DrawRound( void )
{
	const float W = m_dw, H = m_dh;
	const float ih = 34, iy = H - ih - 10;

	DrawLog( 6, CON_HEAD_H + 2, W - 10, iy - 8 - CON_HEAD_H - 2, 10 );

	PC_Text( BoldFont(), X( 16 ), Y( 2 ), U( 120 ), U( CON_HEAD_H - 2 ), "Console", C_TEXT(), QM_LEFT );

	float bx = W - 8 - 32;
	const float by = 4, bh = 30;
	if( IconButton( 32, bx, by, 32, bh, ICON_X )) { Hide(); return; }
	if( IconButton( 31, bx -= 34, by, 32, bh, ICON_TRASH )) ClearLog();
	if( IconButton( 30, bx -= 34, by, 32, bh, ICON_COPY )) CopyText();
	if( IconButton( 33, bx -= 34, by, 32, bh, ICON_STYLE )) NextStyle();
	bx -= 112;
	Con_RoundRect( X( bx ), Y( by + 3 ), U( 104 ), U( bh - 6 ), U( 12 ), C_BTN( ));
	char pct[16];
	snprintf( pct, sizeof( pct ), "%d%%", (int)( FontScale() * 100.0f + 0.5f ));
	PC_Text( Font(), X( bx + 32 ), Y( by ), U( 40 ), U( bh ), pct, C_DIM(), QM_CENTER );
	if( DButton( 40, bx, by + 3, 32, bh - 6, "A-", BTN_FLAT )) StepFont( -1 );
	if( DButton( 41, bx + 72, by + 3, 32, bh - 6, "A+", BTN_FLAT )) StepFont( 1 );

	int x = X( 12 ), y = Y( iy ), w = U( W - 24 ), h = U( ih );
	Con_RoundRect( x, y, w, h, h / 2, PackRGBA( 8, 9, 11, 230 ));
	Con_RoundFrame( x, y, w, h, h / 2, 1, C_LINE( ));
	bool send = IconButton( 10, W - 12 - 45, iy + 3, 42, ih - 6, ICON_SEND );
	DText( BoldFont(), X( 27 ), y, U( 12 ), h, ">", C_ACCENT(), QM_LEFT );
	DrawInput( 38, iy, W - 38 - 62, ih );
	InputTap( 12, iy, 26, ih );
	if( send ) Submit();

	MoveAndResize( W );
}

// style C: bar with the buttons at the right side
void CMenuPCConsole::DrawSide( void )
{
	const float W = m_dw, H = m_dh;
	const float M = W - CON_SIDE_W; // width of the main part
	const float hh = 32, ih = 32, iy = H - ih - 11;

	Con_RoundRect( X( M ), wy + 1, wx + ww - 1 - X( M ), wh - 2, U( 4 ), PackRGBA( 38, 42, 49, 255 ));
	UI_FillRect( X( M ), wy + 1, 1, wh - 2, PackRGBA( 62, 68, 77, 255 ));
	UI_FillRect( wx + 1, Y( hh ), X( M ) - wx - 1, 1, PackRGBA( 52, 57, 65, 255 ));
	PC_Text( BoldFont(), X( 14 ), wy, U( 160 ), U( hh ), "Console", C_DIM(), QM_LEFT );

	DrawLog( 0.5f, hh + 3, M - 2, iy - 8 - hh - 3, 13 );

	const float sx = M + 3, sw = CON_SIDE_W - 6;
	if( IconButton( 32, sx, 3, sw, 30, ICON_X )) { Hide(); return; }
	if( IconButton( 33, sx, 38, sw, 38, ICON_STYLE, "Style" )) NextStyle();
	if( IconButton( 30, sx, 80, sw, 38, ICON_COPY, "Copy" )) CopyText();
	if( IconButton( 31, sx, 122, sw, 38, ICON_TRASH, "Clear" )) ClearLog();
	Con_RoundRect( X( sx + 3 ), Y( 166 ), U( sw - 6 ), U( 78 ), U( 4 ), PackRGBA( 24, 27, 31, 255 ));
	if( DButton( 41, sx + 3, 166, sw - 6, 29, "A+", BTN_FLAT )) StepFont( 1 );
	char pct[16];
	snprintf( pct, sizeof( pct ), "%d%%", (int)( FontScale() * 100.0f + 0.5f ));
	PC_Text( SmallFont(), X( sx ), Y( 195 ), U( sw ), U( 20 ), pct, C_DIM(), QM_CENTER );
	if( DButton( 40, sx + 3, 215, sw - 6, 29, "A-", BTN_FLAT )) StepFont( -1 );

	const float bw = 58;
	int x = X( 12 ), y = Y( iy ), w = U( M - 12 - bw - 16 ), h = U( ih );
	Con_RoundRect( x, y, w, h, U( 3 ), PackRGBA( 16, 18, 21, 255 ));
	Con_RoundFrame( x, y, w, h, U( 3 ), U( 1 ) < 1 ? 1 : U( 1 ), C_ACCENT( ));
	bool send = DButton( 10, M - 10 - bw, iy, bw, ih, "Send", BTN_MAIN );
	DrawInput( 15, iy, M - 12 - bw - 22, ih );
	if( send ) Submit();

	MoveAndResize( M );
}

// style B: drop-down
void CMenuPCConsole::DrawDrop( void )
{
	const float W = m_dw, H = m_dh;

	DrawTab();
	if( !IsVisible( ))
		return; // closed by the tab

	DrawLog( CON_PAD, 8, W - CON_PAD - 6, H - CON_BAR_H - 14, 0 );

	const float bh = 28, by = H - CON_BAR_H + ( CON_BAR_H - bh ) / 2;
	UI_FillRect( wx, Y( H - CON_BAR_H ), ww, 1, C_LINE( ));

	// from the right side
	float bx = W - CON_PAD + 4 - 58;
	if( DButton( 32, bx, by, 58, bh, "Close" )) { Hide(); return; }
	if( DButton( 33, bx -= 50 + 6, by, 50, bh, "Style" )) NextStyle();
	if( DButton( 31, bx -= 74 + 6, by, 74, bh, "Clear log" )) ClearLog();
	if( DButton( 30, bx -= 74 + 6, by, 74, bh, m_iSel >= 0 ? "Copy line" : "Copy text" )) CopyText();

	// text size of the log
	if( DButton( 41, bx -= 34 + 12, by, 34, bh, "A+" )) StepFont( 1 );
	char pct[16];
	snprintf( pct, sizeof( pct ), "%d%%", (int)( FontScale() * 100.0f + 0.5f ));
	bx -= 42;
	PC_Text( Font(), X( bx ), Y( by ), U( 42 ), U( bh ), pct, C_DIM(), QM_CENTER );
	if( DButton( 40, bx -= 34, by, 34, bh, "A-" )) StepFont( -1 );

	bool send = DButton( 10, bx -= 64 + 12, by, 64, bh, "Send", BTN_MAIN );

	// the whole row is the field: easy to hit with a finger
	const float iy = H - CON_BAR_H + 1, ih = CON_BAR_H - 3;
	DText( BoldFont(), X( CON_PAD ), Y( iy ), U( 12 ), U( ih ), ">", C_ACCENT(), QM_LEFT );
	DrawInput( CON_PAD + 10, iy, bx - CON_PAD - 14, ih );
	InputTap( 0, iy, CON_PAD + 15, ih );
	if( send ) Submit();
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
	Con_RegisterCvar( "ui_console_style", "1" );
	Con_RegisterCvar( "ui_console_drop", "0.55" );
	Con_RegisterCvar( "ui_console_w", "540" );
	Con_RegisterCvar( "ui_console_h", "340" );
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
