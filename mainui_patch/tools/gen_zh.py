#!/usr/bin/env python3
# Builds mainui_patch/menus/PCLang.cpp with the Simplified Chinese tables
# usage: gen_zh.py <PCLang.cpp> <zh_strings.py> <out PCLang.cpp> <out chars.txt>
# then: make_zh_font.py NotoSansSC[wght].ttf <chars.txt> 3rdparty/cs16client-extras/gfx/fonts/chinese.ttf
import re, sys, json

src, zhfile, out, chars_out = sys.argv[1:5]
ns = {}
exec(open(zhfile, encoding='utf-8').read(), ns)
ZH, ZH_ADV = ns['ZH'], ns['ZH_ADV']

def cunesc(s):
    return json.loads('"' + s.replace('\t', '\\t') + '"')

def cesc(s):
    return '"' + s.replace('\\', '\\\\').replace('"', '\\"').replace('\n', '\\n') + '"'

old = open(src, encoding='utf-8').read()
m = re.search(r'static const pcLangPair_t s_pcLangVi\[\] =\n\{\n(.*?)\n\};', old, re.S)
vi_rows = m.group(1)
if '{ "Chinese", ' not in vi_rows:
    vi_rows += '\n\t{ "Chinese", "Tiếng Trung" }, // [cs16-zh] language list'

keys = [cunesc(k) for k in re.findall(r'^\t\{ "((?:[^"\\]|\\.)*)", ', vi_rows, re.M)]
missing = [k for k in keys if k not in ZH]
assert not missing, missing

zh_rows = '\n'.join('\t{ %s, %s },' % (cesc(k), cesc(ZH[k])) for k in keys)
adv = {}
for k, v in ZH_ADV.items():
    adv[cunesc(k)] = v
adv_rows = '\n'.join('\t{ %s, %s },' % (cesc(k), cesc(v)) for k, v in adv.items())

# every letter outside the ranges the menu fonts already load
def loaded(c):
    return (0x21 <= c <= 0x7E or 0xC0 <= c <= 0x17F or 0x400 <= c <= 0x45F
            or 0x1A0 <= c <= 0x1B0 or 0x1EA0 <= c <= 0x1EF9 or c <= 0x20)
chars = set()
for v in list(ZH.values()) + list(adv.values()):
    for ch in v:
        if not loaded(ord(ch)):
            chars.add(ord(ch))
# common CJK punctuation, also when the strings do not use them yet
for ch in '，。：；？！、（）“”《》【】…·－～':
    chars.add(ord(ch))
chars = sorted(chars)
open(chars_out, 'w', encoding='utf-8').write(''.join(chr(c) for c in chars))
char_rows = ''
for i in range(0, len(chars), 12):
    char_rows += '\t' + ' '.join('0x%04X,' % c for c in chars[i:i + 12]) + '\n'

head = '''/*
PCLang.cpp -- [cs16-pcmenu] built-in strings for mainui in Vietnamese and
[cs16-zh] Simplified Chinese.

ui_vietnamese is the menu language (Options -> Video -> Language):
  0 = English, 1 = Tieng Viet, 2 = Simplified Chinese (简体中文)
The strings are put into mainui's dictionary after the normal language files,
so every L( "..." ) and every text drawn by the PC windows is translated.
Key = English text or localization token.

Chinese needs a font with the Chinese letters: gfx/fonts/chinese.ttf
(cs16client-extras). While the menu is in Chinese every menu font uses it, and
the letters of s_pcZhChars are added to the font textures (the menu fonts only
render the letters they are given, see CFontManager::UploadTextureForFont).
The Chinese tables and s_pcZhChars are generated (mainui_patch/tools/gen_zh.py):
when a Chinese string gets a letter that is not in s_pcZhChars, add it there
and to the font (the font is a subset of Noto Sans SC).

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/

#include "extdll_menu.h"
#include "BaseMenu.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

struct pcLangPair_t { const char *key, *vi; };

static const pcLangPair_t s_pcLangVi[] =
{
'''

tail = '''
// ---------------------------------------------------------------------------
// [cs16-zh] Simplified Chinese
// ---------------------------------------------------------------------------
static const pcLangPair_t s_pcLangZh[] =
{
%s
};

// Advanced Settings window: English text -> Chinese (the window has its own
// Vietnamese / English texts, Chinese is looked up from the English one)
static const pcLangPair_t s_pcLangZhAdv[] =
{
%s
};

// letters put into the menu fonts while the menu is in Chinese (sorted)
static const uint32_t s_pcZhChars[] =
{
%s};

#define PCZH_FONT "gfx/fonts/chinese.ttf"
#define PCLANG_COUNT( a ) ( sizeof( a ) / sizeof( a[0] ))

static bool s_bZhDictionary = false;

// Is this session in Chinese? Decided once: the menu fonts are made before
// config.cfg is executed, so config.cfg is read here when the cvar is not set yet.
bool PCLang_ZhSession( void )
{
	static int s_zh = -1;
	if( s_zh >= 0 )
		return s_zh != 0;

	s_zh = EngFuncs::GetCvarFloat( "ui_vietnamese" ) == 2.0f ? 1 : 0;
	if( !s_zh )
	{
		int len = 0;
		char *cfg = (char *)EngFuncs::COM_LoadFile( "config.cfg", &len );
		if( cfg )
		{
			const char *name = "ui_vietnamese";
			const size_t nl = strlen( name );
			for( int i = 0; i + (int)nl < len; i++ )
			{
				if(( i == 0 || cfg[i - 1] == '\\n' ) && !strncmp( cfg + i, name, nl ) && ( cfg[i + nl] == ' ' || cfg[i + nl] == '\\t' ))
				{
					const char *p = cfg + i + nl;
					while( p < cfg + len && ( *p == ' ' || *p == '\\t' || *p == '"' )) p++;
					if( p < cfg + len && atoi( p ) == 2 )
						s_zh = 1;
					break;
				}
			}
			EngFuncs::COM_FreeFile( cfg );
		}
	}
	return s_zh != 0;
}

// font file for every menu font while the menu is in Chinese (NULL = normal fonts)
const char *PCLang_ZhFontFile( void )
{
	static int s_have = -1;
	if( !PCLang_ZhSession( ))
		return NULL;
	if( s_have < 0 )
	{
		s_have = EngFuncs::FileExists( PCZH_FONT, false ) ? 1 : 0;
		if( !s_have )
			Con_Printf( "^1Chinese menu: " PCZH_FONT " not found, Chinese letters will be empty\\n" );
	}
	return s_have ? PCZH_FONT : NULL;
}

// Chinese letters for the font textures (NULL when the menu is not in Chinese)
const uint32_t *PCLang_ZhChars( size_t *count )
{
	if( !PCLang_ZhSession( ))
	{
		*count = 0;
		return NULL;
	}
	*count = PCLANG_COUNT( s_pcZhChars );
	return s_pcZhChars;
}

// the Chinese strings are in the dictionary and the fonts have the letters
bool PCLang_ZhActive( void )
{
	return s_bZhDictionary && PCLang_ZhSession();
}

// Chinese text of an English text of the Advanced Settings window (or the English text)
const char *PCLang_ZhText( const char *en )
{
	if( !en || !en[0] )
		return en;
	for( size_t i = 0; i < PCLANG_COUNT( s_pcLangZhAdv ); i++ )
		if( !strcmp( s_pcLangZhAdv[i].key, en ))
			return s_pcLangZhAdv[i].vi;
	for( size_t i = 0; i < PCLANG_COUNT( s_pcLangZh ); i++ )
		if( !strcmp( s_pcLangZh[i].key, en ))
			return s_pcLangZh[i].vi;
	return en;
}

void PCLang_InsertBuiltin( void (*insert)( const char *key, const char *value ))
{
	if( EngFuncs::GetCvarFloat( "ui_vietnamese" ) == 2.0f )
	{
		for( size_t i = 0; i < PCLANG_COUNT( s_pcLangZh ); i++ )
			insert( s_pcLangZh[i].key, s_pcLangZh[i].vi );
		s_bZhDictionary = true;
		return;
	}

	for( size_t i = 0; i < PCLANG_COUNT( s_pcLangVi ); i++ )
		insert( s_pcLangVi[i].key, s_pcLangVi[i].vi );
}
''' % (zh_rows, adv_rows, char_rows)

open(out, 'w', encoding='utf-8', newline='\n').write(head + vi_rows + '\n};\n' + tail)
print('strings:', len(keys), 'adv:', len(adv), 'chinese letters:', len(chars))
