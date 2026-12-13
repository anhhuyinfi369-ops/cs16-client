/*
PCConsole.cpp -- [cs16-console] console window in the CS 1.6 PC (VGUI) style

The engine console can't be reskinned, so this window shows a copy of its text
and sends the typed commands to the engine, like the console of the PC version:
a text area, a line to type in and a "Submit" button.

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
	CONL_INFO   // notes of this window
};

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
		Con_AddLineLocked( clean, n, -1 );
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
// window
// ===========================================================================
struct conRow_t
{
	int line;  // index in s_lines
	short ofs, len;
};

#define CON_MAX_ROWS ( CON_MAX_LINES * 3 )

class CMenuPCConsole : public CPCWindow
{
public:
	typedef CPCWindow BaseClass;
	CMenuPCConsole() : CPCWindow( "CMenuPCConsole", "Console", 600.0f, 440.0f )
	{
		m_iNumRows = 0;
		m_iSeenAdded = 0;
		m_iSeenCleared = 0;
		m_iWrapW = -1;
		m_bStick = true;
		m_iHistCount = 0;
		m_iHistPos = -1;
		m_bDirect = false;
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
	void Rewrap( int width, HFont f );
	void AddRows( int line, int width, HFont f );

	// copy of the lines for drawing (the thread may change s_lines while we draw)
	conLine_t m_lines[CON_MAX_LINES];
	int m_iNumLines;
	conRow_t m_rows[CON_MAX_ROWS];
	int m_iNumRows;
	unsigned int m_iSeenAdded, m_iSeenCleared;
	int m_iWrapW;
	HFont m_hWrapFont;
	bool m_bStick;    // follows new text (scrolled to the bottom)
	pcListState_t m_list;

	char m_hist[CON_HISTORY][256];
	int m_iHistCount, m_iHistPos;
};

void CMenuPCConsole::InitWindow( void )
{
	m_iNumFields = 1;
	fields[0].iMaxLength = 255;
	fields[0].bAllowColorstrings = true;
	m_iNumLines = 0;
	m_hWrapFont = 0;
}

void CMenuPCConsole::Show( void )
{
	BaseClass::Show();
	m_bStick = true;
	m_iWrapW = -1; // wrap again (size may have changed)
	SetCursorToItem( fields[0] );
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

void CMenuPCConsole::AddRows( int i, int width, HFont f )
{
	const char *s = m_lines[i].text;
	int len = (int)strlen( s );
	int ch = PC_FontH( f );
	int ofs = 0;

	if( len == 0 )
	{
		if( m_iNumRows < CON_MAX_ROWS )
		{
			m_rows[m_iNumRows].line = i;
			m_rows[m_iNumRows].ofs = 0;
			m_rows[m_iNumRows].len = 0;
			m_iNumRows++;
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
		m_rows[m_iNumRows].line = i;
		m_rows[m_iNumRows].ofs = (short)ofs;
		m_rows[m_iNumRows].len = (short)n;
		m_iNumRows++;
		ofs += n;
	}
}

void CMenuPCConsole::Rewrap( int width, HFont f )
{
	m_iNumRows = 0;
	for( int i = 0; i < m_iNumLines; i++ )
		AddRows( i, width, f );
	m_iWrapW = width;
	m_hWrapFont = f;
}

void CMenuPCConsole::DrawListRow( int listId, int row, int x, int y, int w, int h, bool selected )
{
	if( row < 0 || row >= m_iNumRows )
		return;
	const pcScheme_t &s = g_pcScheme;
	const conRow_t &r = m_rows[row];
	const conLine_t &l = m_lines[r.line];

	char buf[CON_LINE_LEN];
	memcpy( buf, l.text + r.ofs, r.len );
	buf[r.len] = 0;

	unsigned int col;
	switch( l.type )
	{
	case CONL_WARN:  col = PackRGBA( 235, 200, 90, 255 ); break;
	case CONL_ERROR: col = PackRGBA( 240, 110, 90, 255 ); break;
	case CONL_ECHO:  col = s.textBright; break;
	case CONL_INFO:  col = s.textDim; break;
	default:         col = s.text; break;
	}

	HFont f = Font();
	int ch = PC_FontH( f );
	if( ch > 0 && buf[0] )
		UI_DrawString( f, x + U( 4 ), y, w - U( 6 ), h, buf, col, ch, QM_LEFT, ETF_NO_WRAP | ETF_NOSIZELIMIT | ETF_FORCECOL );
}

void CMenuPCConsole::DrawContents( void )
{
	HFont f = Font();

	// list area
	const float lx = 10, ly = 34, lw = m_dw - 20, lh = m_dh - 34 - 46;
	const float rowH = 15.0f;
	int textW = U( lw ) - U( 16 ) - 2 - U( 10 ); // minus scroll bar and margins

	// new lines from the reader
	Con_Lock();
	bool changed = false;
	if( m_iSeenCleared != s_iCleared )
	{
		m_iSeenCleared = s_iCleared;
		m_iNumLines = 0;
		m_iNumRows = 0;
		m_iSeenAdded = 0;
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
				if( m_iWrapW == textW && m_hWrapFont == f )
					AddRows( m_iNumLines, textW, f );
				m_iNumLines++;
			}
		}
		m_iSeenAdded = s_iAdded;
		changed = true;
	}
	Con_Unlock();

	if( m_iWrapW != textW || m_hWrapFont != f )
		Rewrap( textW, f );

	// stay at the bottom while the user did not scroll up
	int rh = U( rowH );
	float maxScroll = m_iNumRows * rh - U( lh ) + 2;
	if( maxScroll < 0 ) maxScroll = 0;
	if( changed && m_bStick )
		m_list.scroll = maxScroll;

	bool dbl;
	int clicked = List( 1, lx, ly, lw, lh, m_iNumRows, rowH, -1, m_list, dbl );
	m_bStick = m_list.scroll >= maxScroll - rh / 2;

	// a tap on a line puts it in the field (commands typed before: without "] ")
	if( clicked >= 0 && dbl )
	{
		const conLine_t &l = m_lines[m_rows[clicked].line];
		const char *t = l.text;
		if( t[0] == ']' ) { t++; while( *t == ' ' ) t++; }
		fields[0].SetBuffer( t );
	}

	// input line + Submit
	Field( 0, lx, m_dh - 36, lw - 92, 24 );
	if( Button( 2, m_dw - 10 - 84, m_dh - 36, 84, 24, "Submit", true ))
		Submit();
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

	// the window may be closed by the command (disconnect, map...): send it last
	EngFuncs::ClientCmd( false, cmd );
}

bool CMenuPCConsole::OnKey( int key, bool down )
{
	if( !down )
		return false;

	if( key == K_ENTER || key == K_KP_ENTER )
	{
		Submit();
		return true;
	}
	if( key == K_UPARROW || key == K_DOWNARROW )
	{
		if( !m_iHistCount ) return true;
		if( key == K_UPARROW ) m_iHistPos = m_iHistPos + 1 < m_iHistCount ? m_iHistPos + 1 : m_iHistCount - 1;
		else m_iHistPos--;
		if( m_iHistPos < 0 ) { m_iHistPos = -1; fields[0].Clear(); }
		else fields[0].SetBuffer( m_hist[m_iHistPos] );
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
	const char *v = EngFuncs::GetCvarString( "ui_console_native" );
	if( !v || !v[0] )
		EngFuncs::CvarRegister( "ui_console_native", "0", FCVAR_ARCHIVE );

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
