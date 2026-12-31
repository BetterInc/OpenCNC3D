/* ====================================================================================
 *  brief_mod.h -- the mission briefing, read the way the 1995 engine reads it, for the
 *  pause dialog's Restate button.
 *
 *  scenarioini.cpp:472-483 fills Scen.BriefingText from two places, in this order:
 *
 *      ini.Get_TextBlock("Briefing", Scen.BriefingText, sizeof(Scen.BriefingText));
 *      if (Scen.BriefingText[0] == '\0') {
 *          INIClass mini; CCFileClass missionIniFile("MISSION.INI"); mini.Load(...);
 *          mini.Get_TextBlock(root, Scen.BriefingText, sizeof(Scen.BriefingText));
 *      }
 *
 *  i.e. the mission INI's own [Briefing] block, and when that is empty the block named
 *  after the scenario ("[SCG01EA]") in MISSION.INI, which lives in the disc's
 *  GENERAL.MIX. The Covert Operations and console-side INIs carry their own block; the
 *  36 campaign missions carry none and read MISSION.INI. Get_TextBlock (ini.cpp:696)
 *  joins the block's entries with one space between them, in file order, and stops when
 *  the 512 byte buffer is full.
 *
 *  The engine has that text in Scen.BriefingText the whole mission, but nothing exports
 *  it, and the brain is patched rather than forked, so the host reads the same two
 *  places itself. Both are plain files: the INI beside the other mission files, and
 *  MISSION.INI through the MIX reader the sound engine already links. Nothing here
 *  needs GL or SDL.
 *
 *  Also read here, from the same INI's [Basic] block: the requirement= and Action= movie
 *  names, which are what goptions.cpp:375-381 plays when the player asks for the video
 *  (the requirement if its file exists, otherwise the action movie), and Theme=, the score a
 *  Red Alert mission opens on (scenario.cpp Start_Scenario).
 * ==================================================================================== */

#ifndef BRIEF_MOD_H
#define BRIEF_MOD_H

#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include "mixfile.h"

#define BRIEF_TEXT_MAX 512   /* Scen.BriefingText, scenario.h:86 */

extern char g_briefText[BRIEF_TEXT_MAX];
extern char g_briefMovie[16];    /* [Basic] Brief=  ("x" or empty means none) */
extern char g_actionMovie[16];   /* [Basic] Action= */
extern char g_scenTheme[24];     /* [Basic] Theme=  ("No theme" or empty means none) */
extern char g_briefFrom[32];     /* "INI", "MISSION.INI" or "" for the log line */

void brief_trim(char* s);

int brief_text_block(const char* ini, size_t len, const char* section,
                            char* out, int cap);

void brief_basic_key(const char* ini, size_t len, const char* key, char* out, int cap);

char* brief_slurp(const char* path, size_t* len);

char* brief_mission_ini(const char* dosdata, size_t* len);

void brief_load(const char* dir, const char* scen, const char* dosdata);

const char* brief_video_name(void);

#endif /* BRIEF_MOD_H */
