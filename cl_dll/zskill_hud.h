// zskill_hud.cpp: zombie skills, for zclass_hud.cpp
#pragma once

enum
{
	ZSKILL_NONE = 0, ZSKILL_SPRINT, ZSKILL_STEALTH, ZSKILL_JUMP, ZSKILL_SMOKE,
	ZSKILL_WHIP, ZSKILL_SHIELD, ZSKILL_HEAL, ZSKILL_DRAG, ZSKILL_PORTAL, ZSKILL_COUNT
};

bool ZSkill_Ready( void );                          // the server has the plugin
int  ZSkill_Get( int cls, int slot );               // class from 0, -1 = Zombie Lord; slot 0 or 1
void ZSkill_Set( int cls, int slot, int skill );
const char *ZSkill_Name( int skill );
const char *ZSkill_Text( int skill );
void ZSkill_Icon( int skill, float cx, float cy, float size, int r, int g, int b, float alpha ); // units of the HUD
bool ZSkill_ChangeUsed( void ); // this zombie has changed his skills already, the next life counts
void ZSkill_Picked( int slot ); // this box just got a new skill: it is the chosen one
bool ZSkill_Touch( int type, int id, float x, float y );
void ZSkillHud_World( void );
