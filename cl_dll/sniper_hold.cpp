// sniper_hold.cpp - [sniperhold] giu nut ban (+attack) de ngam, tha ra de ban. Chi cho sung ngam ban
// tung phat: AWP, Scout. Sung khac (ca G3SG1, SG550) ban binh thuong.
//
//   cl_sniper_hold   0 tat (mac dinh), 1 bat. Cong tac nam trong menu nhanh.
//
//   giu nut ban      mo ong ngam (neu chua mo), chua ban; dang len dan thi doi xong moi mo
//   tha ra           ban 1 vien roi dong ong ngam
//   dang giu, bam nut ngam (+attack2): phong to hon; bam toi khi ong ngam dong = huy, tha ra khong ban
//   sniper_hold_info  in trang thai ra console (khi khong chay thi chup lai man hinh)
//   doi sung, nap dan khi dang giu: cung huy
//
// Client tu bam +attack2 thay nguoi choi nen chay duoc o moi server. Server da va bang
// regamedll_patch/patch_sniper_hold.py doc cvar nay (userinfo) va tu dong ong ngam ngay sau phat ban.
// Server khac tu mo lai ong ngam sau khi len dan: client bam +attack2 de dong, thay nhay 1 lan.

#include "hud.h"
#include "cl_util.h"
#include "in_defs.h"
#include "cdll_dll.h"
#include "com_weapons.h"
#include "ammohistory.h"
#include "sniper_hold.h"

bool CL_IsDead( void );
int HUD_ServerWeapon( void ); // ammo.cpp
extern WEAPON *gpActiveSel; // ammo.cpp: bang chon sung dang mo

enum { HOLD_OFF, HOLD_AIM, HOLD_FIRE, HOLD_UNSCOPE, HOLD_WAITUP };

static cvar_t *cl_sniper_hold;
static int s_state, s_weapon;
static bool s_seen;         // ong ngam da mo trong lan giu nay
static bool s_own;          // ong ngam do minh mo, ban xong thi dong
static double s_shot;       // luc ban phat truoc
static int s_clip;          // so dan luc do
static double s_pulse;      // luc bam +attack2 gan nhat
static int s_pulseFov;
static double s_until;      // het han cho dong ong ngam

#define PRESS_TIME 0.05 // giu nut gia bao lau: du de 1 goi tin bi mat cung khong sao

static int Weapon( void );
static int Clip( int id );

static void SniperHold_Info( void )
{
	gEngfuncs.Con_Printf( "sniper hold: on %d, weapon %d (predicted %d, server %d), clip %d, fov %d, state %d, dead %d, spectator %d, menu %d\n",
		SniperHold_On(), Weapon(), HUD_GetWeapon(), HUD_ServerWeapon(), Clip( Weapon( )), gHUD.m_iFOV, s_state, CL_IsDead(), g_iUser1, gpActiveSel != NULL );
}

void SniperHold_Init( void )
{
	gEngfuncs.pfnAddCommand( "sniper_hold_info", SniperHold_Info );
	CVAR_CREATE( "_cl_sniper_ready", "1", 0 ); // menu nhanh xem client nay da co tinh nang chua
	cl_sniper_hold = CVAR_CREATE( "cl_sniper_hold", "0", FCVAR_ARCHIVE | FCVAR_USERINFO );
}

bool SniperHold_On( void )
{
	return cl_sniper_hold && cl_sniper_hold->value != 0.0f;
}

// thoi gian giua 2 phat, 0 = khong phai sung ngam ban tung phat
static double Cycle( int id )
{
	switch( id )
	{
	case WEAPON_AWP: return 1.45;
	case WEAPON_SCOUT: return 1.25;
	}
	return 0;
}

// so cua server dung ca khi client khong doan truoc (cl_nopred 1) hay plugin dua sung
static int Weapon( void )
{
	// da biet sung that thi khong xem so du doan nua: so do co the con la AWP sau khi doi sang SG550
	const int id = HUD_ServerWeapon();
	return id > 0 ? id : HUD_GetWeapon();
}

static int Clip( int id )
{
	WEAPON *w = gWR.GetWeapon( id );
	return w ? w->iClip : -1;
}

static void Pulse( double now )
{
	s_pulse = now;
	s_pulseFov = gHUD.m_iFOV;
}

int SniperHold_Buttons( int buttons )
{
	const double now = gEngfuncs.GetAbsoluteTime();
	const int id = Weapon();
	const double cycle = Cycle( id );

	if( !SniperHold_On() || cycle <= 0 || CL_IsDead() || gHUD.m_iIntermission || g_iUser1 )
	{
		s_state = HOLD_OFF;
		s_weapon = id;
		return buttons;
	}

	const bool down = ( buttons & IN_ATTACK ) != 0;
	const bool scoped = gHUD.m_iFOV > 0 && gHUD.m_iFOV <= 40;
	if( id != s_weapon ) // vua doi sung: phai tha nut ra roi bam lai
	{
		s_weapon = id;
		s_state = down ? HOLD_WAITUP : HOLD_OFF;
		s_shot = s_pulse = 0;
	}

	// phat truoc da xong chua; dan khong giam = khong ban duoc, khoi cho
	const double since = now - s_shot;
	const bool ready = since >= cycle || ( since > 0.5 && Clip( id ) == s_clip );

	if( down && ( s_state == HOLD_OFF || s_state == HOLD_UNSCOPE ))
	{
		// bang chon sung dang mo thi nut ban la de chon; het dan thi de server nap dan
		if( gpActiveSel || Clip( id ) == 0 )
			return buttons;
		s_own = s_state == HOLD_UNSCOPE || !scoped;
		s_seen = false;
		s_state = HOLD_AIM;
	}

	switch( s_state )
	{
	case HOLD_AIM:
		buttons &= ~IN_ATTACK;
		if( !down )
		{
			if( ready )
			{
				s_shot = now;
				s_clip = Clip( id );
				s_state = HOLD_FIRE;
				break;
			}
			s_state = s_own ? HOLD_UNSCOPE : HOLD_OFF;
			s_until = now + cycle + 0.8;
			break;
		}
		if( !ready )
			break;
		if( scoped )
			s_seen = true;
		else if( s_seen ) // nguoi choi da dong ong ngam, hoac dang nap dan
			s_state = HOLD_WAITUP;
		else if( now - s_pulse > 0.5 )
			Pulse( now );
		break;

	case HOLD_UNSCOPE: // chi khi server khong tu dong
		if( now > s_until || ( buttons & IN_ATTACK2 ))
			s_state = HOLD_OFF;
		else if( scoped && since > 0.3 && now - s_pulse > ( gHUD.m_iFOV != s_pulseFov ? 0.35 : 0.8 ))
			Pulse( now );
		break;

	case HOLD_WAITUP:
		buttons &= ~IN_ATTACK;
		if( !down ) s_state = HOLD_OFF;
		break;
	}

	if( s_state == HOLD_FIRE )
	{
		buttons = ( buttons & ~IN_ATTACK2 ) | IN_ATTACK;
		if( now - s_shot >= PRESS_TIME )
		{
			s_state = s_own ? HOLD_UNSCOPE : HOLD_OFF;
			s_until = now + cycle + 0.8;
			s_pulse = 0;
		}
	}
	else if( s_state != HOLD_OFF && now - s_pulse < PRESS_TIME )
		buttons |= IN_ATTACK2;
	return buttons;
}
