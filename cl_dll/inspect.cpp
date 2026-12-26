/*
inspect.cpp -- [inspect] look at the weapon in your hands

Console command:
  inspect          plays the inspect animation of the view model (v_*.mdl). When the model has
                   several of them, calling it again plays the next one.
  inspect list     prints all animations of the view model
  inspect <n>      plays animation number n of the view model

The animation is found by its name in the .mdl: "inspect", "lookat", "look_at" or "look".
Everything happens on this client only, nothing is sent to the server. The animation stops
by itself when the player fires, reloads, zooms, switches weapon or dies.
*/

#include <stdlib.h>
#include <string.h>
#include "hud.h"
#include "cl_util.h"
#include "const.h"
#include "com_model.h"
#include "studio.h"
#include "in_defs.h"
#include "inspect.h"

int CL_ButtonBits( int bResetState );            // input.cpp
float IronSight_GetFrac( void );                 // iron_sight.cpp
studiohdr_t *StudioViewModelHeader( void );      // StudioModelRenderer.cpp

static struct
{
	bool active;
	bool seen;             // the engine has started our animation
	bool again;            // started a second time after an idle animation of the server
	struct model_s *model; // view model it was started for
	studiohdr_t *hdr;      // the same as it is drawn (another knife skin = another one)
	int seq;
	int back;              // animation to go back to at the end
	float start, length;
} s_insp;

static struct model_s *s_lastModel = NULL; // for "the next one"
static int s_lastSeq = -1;

// part of a name, upper and lower case are the same
static bool Has( const char *s, const char *sub )
{
	const size_t n = strlen( sub );
	for( ; *s; s++ )
		if( !strnicmp( s, sub, n ))
			return true;
	return false;
}

static mstudioseqdesc_t *Seq( studiohdr_t *hdr, int i )
{
	if( !hdr || i < 0 || i >= hdr->numseq )
		return NULL;
	return (mstudioseqdesc_t *)( (byte *)hdr + hdr->seqindex ) + i;
}

static float SeqLength( const mstudioseqdesc_t *s )
{
	return s && s->fps > 0.0f && s->numframes > 1 ? ( s->numframes - 1 ) / s->fps : 0.0f;
}

static bool IsIdle( studiohdr_t *hdr, int i )
{
	const mstudioseqdesc_t *s = Seq( hdr, i );
	return i == 0 || ( s && Has( s->label, "idle" ));
}

static bool IsInspect( const mstudioseqdesc_t *s )
{
	return Has( s->label, "inspect" ) || Has( s->label, "look" );
}

// the idle animation that belongs to the one shown now (silencer on or off, last pistol empty)
static int FindIdle( studiohdr_t *hdr, int now )
{
	if( IsIdle( hdr, now ))
		return now;

	const mstudioseqdesc_t *cur = Seq( hdr, now );
	const bool unsil = cur && Has( cur->label, "unsil" );
	for( int i = 0; i < hdr->numseq; i++ )
	{
		const mstudioseqdesc_t *s = Seq( hdr, i );
		if( Has( s->label, "idle" ) && Has( s->label, "unsil" ) == unsil )
			return i;
	}
	return 0;
}

// animations that must not be cut: the gun would look ready while it is not
static bool IsBusy( const mstudioseqdesc_t *s )
{
	static const char *words[] = { "reload", "insert", "draw", "deploy", "silencer", "pin", "throw" };
	for( size_t i = 0; i < sizeof( words ) / sizeof( words[0] ); i++ )
		if( Has( s->label, words[i] ))
			return true;
	return false;
}

static bool HandsBusy( void )
{
	if( gHUD.m_Health.m_iHealth <= 0 || g_iUser1 || gHUD.m_iIntermission )
		return true;
	if( gHUD.m_iFOV > 0 && gHUD.m_iFOV < 90 )
		return true;
	if( IronSight_GetFrac() > 0.05f )
		return true;
	return ( CL_ButtonBits( 0 ) & ( IN_ATTACK | IN_ATTACK2 | IN_RELOAD )) != 0;
}

static void Play( int seq )
{
	cl_entity_t *view = gEngfuncs.GetViewModel();
	gEngfuncs.pfnWeaponAnim( seq, view ? view->curstate.body : 0 );
}

static void PrintList( studiohdr_t *hdr )
{
	gEngfuncs.Con_Printf( "%s: %d animations\n", hdr->name, hdr->numseq );
	for( int i = 0; i < hdr->numseq; i++ )
	{
		const mstudioseqdesc_t *s = Seq( hdr, i );
		gEngfuncs.Con_Printf( "%3d  %-24s %.1f s%s\n", i, s->label, SeqLength( s ), IsInspect( s ) ? "  <- inspect" : "" );
	}
}

static void Cmd_Inspect( void )
{
	cl_entity_t *view = gEngfuncs.GetViewModel();
	studiohdr_t *hdr = view && view->model ? StudioViewModelHeader() : NULL;
	if( !hdr || hdr->numseq <= 0 )
	{
		gEngfuncs.Con_Printf( "inspect: no weapon in your hands\n" );
		return;
	}

	const char *arg = gEngfuncs.Cmd_Argc() > 1 ? gEngfuncs.Cmd_Argv( 1 ) : "";
	if( !stricmp( arg, "list" ))
	{
		PrintList( hdr );
		return;
	}

	if( HandsBusy() )
		return;

	const float now = gEngfuncs.GetClientTime();
	const int shown = view->curstate.sequence;
	const mstudioseqdesc_t *cur = Seq( hdr, shown );
	const bool again = s_insp.active && s_insp.model == view->model;

	if( !again && cur && IsBusy( cur ))
	{
		const float t = now - view->curstate.animtime;
		if( t >= 0.0f && t < SeqLength( cur ))
			return;
	}

	int seq = -1;
	if( arg[0] )
	{
		seq = atoi( arg );
		if( !Seq( hdr, seq ) || arg[0] < '0' || arg[0] > '9' )
		{
			gEngfuncs.Con_Printf( "inspect: this model has animations 0 to %d, see \"inspect list\"\n", hdr->numseq - 1 );
			return;
		}
	}
	else
	{
		// the next inspect animation after the last one, else the first
		const int last = s_lastModel == view->model ? s_lastSeq : -1;
		int first = -1;
		for( int i = 0; i < hdr->numseq; i++ )
		{
			if( !IsInspect( Seq( hdr, i )))
				continue;
			if( first < 0 )
				first = i;
			if( i > last && seq < 0 )
				seq = i;
		}
		if( seq < 0 )
			seq = first;
	}

	if( seq < 0 )
	{
		gEngfuncs.Con_Printf( "inspect: %s has no inspect animation (see \"inspect list\")\n", hdr->name );
		// menu language; plain letters, the HUD font may lack the Vietnamese ones
		const bool vi = gEngfuncs.pfnGetCvarFloat( "ui_vietnamese" ) == 1.0f;
		gHUD.m_Message.CenterPrintSet( vi ? "Vu khi nay khong co dong tac xem" : "This weapon has no inspect animation" );
		return;
	}

	if( !again )
		s_insp.back = FindIdle( hdr, shown );
	s_insp.active = true;
	s_insp.seen = false;
	s_insp.again = false;
	s_insp.model = view->model;
	s_insp.hdr = hdr;
	s_insp.seq = seq;
	s_insp.start = now;
	s_insp.length = SeqLength( Seq( hdr, seq ));
	s_lastModel = view->model;
	s_lastSeq = seq;
	Play( seq );
}

bool Inspect_KeepOver( int iAnim )
{
	if( !s_insp.active )
		return false;

	cl_entity_t *view = gEngfuncs.GetViewModel();
	if( !view || view->model != s_insp.model )
		return false;

	studiohdr_t *hdr = StudioViewModelHeader();
	if( !hdr || !IsIdle( hdr, iAnim ))
	{
		s_insp.active = false; // fire, reload...: the weapon goes first
		return false;
	}

	s_insp.back = iAnim;
	return true;
}

void Inspect_Frame( void )
{
	if( !s_insp.active )
		return;

	cl_entity_t *view = gEngfuncs.GetViewModel();
	const float t = gEngfuncs.GetClientTime() - s_insp.start;

	// another weapon or another map
	if( !view || view->model != s_insp.model || t < 0.0f )
	{
		s_insp.active = false;
		return;
	}

	// another knife skin was chosen meanwhile
	if( StudioViewModelHeader() != s_insp.hdr )
	{
		s_insp.active = false;
		Play( 0 );
		return;
	}

	if( view->curstate.sequence == s_insp.seq )
		s_insp.seen = true;
	else if( s_insp.seen || t > 0.5f )
	{
		// without weapon prediction (cl_lw 0) the server sends an idle animation some time
		// after the last shot: start once more. Anything else: the game plays something now.
		if( s_insp.seen && !s_insp.again && !HandsBusy() && IsIdle( StudioViewModelHeader(), view->curstate.sequence ))
		{
			s_insp.back = view->curstate.sequence;
			s_insp.again = true;
			s_insp.seen = false;
			s_insp.start = gEngfuncs.GetClientTime();
			Play( s_insp.seq );
			return;
		}
		s_insp.active = false;
		return;
	}

	if( t >= s_insp.length || HandsBusy() )
	{
		s_insp.active = false;
		Play( s_insp.back );
	}
}

void Inspect_Init( void )
{
	static bool done = false;
	if( done )
		return;
	done = true;
	gEngfuncs.pfnAddCommand( "inspect", Cmd_Inspect );
}
