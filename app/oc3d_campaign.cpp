/* oc3d_campaign.cpp -- part of the program in opencnc3d.cpp.
 *  The campaign: where it stands, its movies, the score at its end, and the Red Alert missions. */
#include "oc3d_internal.h"

namespace oc3d {

/* ---------------------------------------------------------------------------------- *
 *  The campaign (init.cpp SEL_START_NEW_GAME onward, transcribed).
 *
 *  side/scenario/dir/var are ScenPlayer/Scen.Scenario/ScenDir/ScenVar; the name
 *  builder is Set_Scenario_Name's single-player arm. The per-mission movie names
 *  come from the scenario INI's [Basic] section, exactly where Read_Scenario gets
 *  them; the win/lose movie arrives pre-resolved in the engine's game-over event.
 * ---------------------------------------------------------------------------------- */
CampaignPlace g_camp;

/* THE FUNPARK CHAIN. 1995's "funpark" switch put its side plate in front of SCJ01EA and
   then played the five dinosaur missions in order, with no score screen and no map
   between them (scenario.cpp Do_Win), and the program ended after the fifth. A Funpark
   row of the Special Ops list starts the same chain from its own mission, through the
   same side plate, and the fifth win returns to the menu. g_funparkStart is the mission
   a picked row asked for, held across the side plate; 0 when none is waiting. */
int g_funparkStart = 0;

/* THE MATCH DEBRIEF, or nothing at all. Answers 1 to carry on and 0 only when the window
   was closed, so both call sites read the same way; a campaign abort leaves the table
   empty and falls straight through. */
int match_debrief(Camp* camp, const MatchStats* ms);   /* below shell_automated */
int debrief_enhanced(void);

int app_match_score(Camp* camp, const MatchStats* ms)
{
    CampMatch cm;
    int i;
    if (!ms || !ms->valid || ms->nrows <= 0) return 1;
    /* EVERY MATCH ENDS ON THE DEBRIEF, the multiplayer score screen both games had, drawn in
       the game's own Enhanced kit, Red Alert's always (its notice when the old menus are
       asked for). Tiberian Dawn's older match plate below is drawn only when the old menus
       are, for the gates that photograph it. */
    if (g_ra3dPreview || debrief_enhanced()) return match_debrief(camp, ms);
    memset(&cm, 0, sizeof cm);
    cm.nrows = ms->nrows > 8 ? 8 : ms->nrows;
    cm.win = ms->win;
    cm.seconds = ms->seconds;
    cm.net = ms->net;
    snprintf(cm.map, sizeof cm.map, "%s", ms->map);
    snprintf(cm.ended, sizeof cm.ended, "%s", ms->ended);
    for (i = 0; i < cm.nrows; i++) {
        const MatchStatRow* r = &ms->row[i];
        snprintf(cm.row[i].name, sizeof cm.row[i].name, "%s", r->name);
        cm.row[i].colour = r->colour;
        cm.row[i].killed = r->killed;
        cm.row[i].razed = r->razed;
        cm.row[i].lost = r->lost;
        cm.row[i].harvested = r->harvested;
        cm.row[i].score = r->score;
        cm.row[i].defeated = r->defeated;
        cm.row[i].is_local = r->is_local;
    }
    /* THE EMBLEM AND THE MUSIC FOLLOW THE FACTION THE PLAYER PLAYED, which in a match is
       not g_camp.side: that is the CAMPAIGN's side and is whatever the last campaign left
       behind, or zero. A commander who joined a game as Nod gets the Nod medallion
       turning in the corner and the Nod score theme, which is the track 1995 pressed and
       never played. */
    if (camp_match_score(camp, &cm, ms->side) < 0) return 0;
    /* And CONTINUE takes a network player back to the list of games rather than to the
       main menu, which is where they were when they chose this one. */
    if (ms->net) g_backToBrowser = 1;
    return 1;
}

/* The footer Red Alert's Enhanced main menu prints, where Tiberian Dawn prints
   DM_COPYRIGHT_DEFAULT. */
#include "ra_expansions.h"
static bool ra_expansions_installed(void)
{
    ra_expansions_scan();
    return !g_specopsRows.empty();
}
/* Red Alert's Enhanced main menu greys Special Ops while no expansion is installed, and the
   highlight then starts on Start New Game rather than on a button that cannot be pressed. */
void ra_menu_flags(DMS* menu)
{
    if (!g_ra3dPreview) return;
    menu->cfg.ants_available = ra_ants_installed();
    menu->st.special_missing = dms_enhanced_menu(menu) && !ra_expansions_installed();
    if (menu->st.special_missing && menu->st.selected == DM_SPECIAL) menu->st.selected = DM_START;
}
int g_raHarnessSide = 0;
int g_raFlowStart = 1;
int g_raFlowRealWin = 0;
/* --flowstart N: the Tiberian Dawn flow begins at campaign mission N (1..15 GDI, 1..13
   Nod) rather than at 1, so a gate can reach the last mission and its ending without
   walking every mission before it. A variant letter may follow (--flowstart 4B), for
   the missions only a map choice reaches. --flowrealwin asks the engine for its own verdict
   (OpenCNC3D_Force_Verdict) instead of the synthetic one, in either game, so the movie
   names the run plays are the engine's, endings included. */
int g_tdFlowStart = 1;
char g_tdFlowVar = 'A';  /* --flowstart 4B: the variant letter, A by default */
char g_raScen[12];           /* --rascen: boot this scenario once, by name */

void camp_scen_name(char* out, size_t n)
{
    snprintf(out, n, "SC%c%02d%c%c", g_ra3dPreview ? (g_camp.ants ? 'A' : g_camp.side ? 'U' : 'G') :
             (g_camp.ants ? 'J' : g_camp.side ? 'B' : 'G'), g_camp.scenario,
             g_camp.dir, g_camp.var);
}

/* [Basic] key reader, the three movie fields only. "x" and "" both mean none,
   which is exactly how the INIs spell "no movie". */
void camp_ini_movies(const char* dir, const char* scen,
                            char* intro, char* brief, char* action, size_t n)
{
    intro[0] = brief[0] = action[0] = 0;
    char path[512];
    snprintf(path, sizeof path, "%s%s.INI", dir ? dir : "missions/", scen);
    FILE* f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "campaign: cannot read %s\n", path);
        return;
    }
    char line[256];
    while (fgets(line, sizeof line, f)) {
        char* nl = strpbrk(line, "\r\n");
        if (nl) *nl = 0;
        if (!strncmp(line, "Intro=", 6))  snprintf(intro, n, "%s", line + 6);
        if (!strncmp(line, "Brief=", 6))  snprintf(brief, n, "%s", line + 6);
        if (!strncmp(line, "Action=", 7)) snprintf(action, n, "%s", line + 7);
    }
    fclose(f);
}


RaCampaignFlags ra_campaign_flags(const char* dir, const char* scen)
{
    RaCampaignFlags flags = {0, 0, 0, 0};
    char path[512], line[256];
    snprintf(path, sizeof path, "%s%s.INI", dir ? dir : "ra3d/missions/", scen);
    FILE* f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "campaign: cannot read %s\n", path);
        return flags;
    }
    int basic = 0;
    while (fgets(line, sizeof line, f)) {
        char* nl = strpbrk(line, "\r\n");
        if (nl) *nl = 0;
        if (line[0] == '[') { basic = !strcasecmp(line, "[Basic]"); continue; }
        if (!basic) continue;
        if (!strcasecmp(line, "SkipScore=yes")) flags.skip_score = 1;
        else if (!strcasecmp(line, "SkipMapSelect=yes")) flags.skip_map = 1;
        else if (!strcasecmp(line, "OneTimeOnly=yes")) flags.one_time = 1;
        else if (!strcasecmp(line, "EndOfGame=yes")) flags.end_game = 1;
    }
    fclose(f);
    return flags;
}

/* One flow movie: dosdata/movies/NAME.VQA through the same player and audio sink
   the menu's logo uses. Skips honestly on "x"/empty/missing file. Returns 0 only
   when the window was closed. */
int camp_movie(SDL_Window* win, CncAudio* au, const char* name);

/* THE SAME PLAYER, LENT TO THE MISSION for Restate's Video button (game_set_movie_player
   in cnc_game.h). The window and the sound engine outlive every mission, so the pair is
   kept here for the length of the process and the callback reads them rather than
   being handed them. */
LentPlayer g_lentPlayer;
int shell_play_movie(void* user, const char* name)
{
    (void)user;
    if (!g_lentPlayer.win) return 1;
    return camp_movie(g_lentPlayer.win, g_lentPlayer.au, name);
}

int camp_movie(SDL_Window* win, CncAudio* au, const char* name)
{
    if (!name || !name[0] || !strcmp(name, "x") || !strcmp(name, "X") ||
        !strcmp(name, "<none>"))
        return 1;
    /* Movies play with no pointer at all in 1995, and game_shutdown hands the HOST
       arrow back just before the post-mission movies run -- without this a macOS or
       Windows arrow sits on top of a full-screen VQA. Every campaign screen
       re-asserts DISABLE for itself the same way (camp_show_mouse). */
    SDL_ShowCursor(SDL_DISABLE);
    char path[700];
    snprintf(path, sizeof path, "%s/movies/%s.VQA",
             g_ra3dPreview ? "ra3d" : "dosdata", name);
    /* in the chosen language where its pack carries the movie (game/lang_mod.h) */
    {
        const char* lang = game_lang_movie(path);
        if (lang != path) snprintf(path, sizeof path, "%s", lang);
    }
    MOV_Opts o;
    MOV_Audio a;
    MOV_Sink sink;
    memset(&o, 0, sizeof o);
    o.plate_w = 320;
    o.plate_h = 200;
    o.stop_after = g_movieBound;
    movsnd_init(&sink, au);
    /* moviesnd.c ms_open ducks MIX_BUS_MUSIC to 0 for the movie (theme.cpp
       ThemeClass::Fade_Out) and ms_close only ramps it back when this is set. The menu
       shell can leave it at 0 because dms_run/dms_logo ramp the score back themselves;
       nothing on the campaign path does. With it at 0 every mission after a briefing ran
       with the music bus silent for the rest of the process, so the tactical score was
       mixed and never heard. */
    sink.restore_music = 1;
    movsnd_bind(&sink, &a);
    const int diagnosticPreviousPhase=game_diagnostics_current_phase();
    game_diagnostics_phase(3,0);
    const int r = mov_play(win, path, &o, &a, NULL);
    game_diagnostics_phase(diagnosticPreviousPhase,r);
    printf("CAMPAIGN|movie|%s|%s\n", name,
           r == MOV_DONE ? "played" : r == MOV_SKIPPED ? "skipped"
           : r == MOV_QUIT ? "quit" : "missing");
    fflush(stdout);
    return r != MOV_QUIT;
}

}  // namespace oc3d
