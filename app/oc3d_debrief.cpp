/* oc3d_debrief.cpp -- part of the program in opencnc3d.cpp.
 *  The end of a match: the score table and its screen. */
#include "oc3d_internal.h"

namespace oc3d {

/* ==== THE MATCH DEBRIEF: the data and the route ==============================================
 *
 * A skirmish or network match ends on the multiplayer score screen, in both games. The 1995
 * and 1996 screens are the same one (score.cpp, Multi_Score_Presentation): MLTIPLYR.WSA over
 * the score palette, and per commander in their colour the battles won in this session and
 * the kills in each of the session's last four games. A kill is a unit or a structure
 * destroyed (house.cpp's tally adds both); a battle is won by every house still standing at
 * the end. match_score_build makes exactly that table, keeping the session across matches in
 * this process as MPlayerScore and Session.Score do, and adds this match's own numbers beside
 * it. The Enhanced menu draws it (em_match_debrief) in the game's own kit. Without the
 * Enhanced menus, which only gates that drive the old screens ask for, Red Alert shows the
 * table in a notice and Tiberian Dawn draws its older match plate (camp_match_score).
 * -------------------------------------------------------------------------------------------- */
/* The debrief's graph reads the match timeline row for row and series for series. */
static_assert(EM_SERIES == MATCH_SERIES && EM_SAMPLES == MATCH_SAMPLES,
              "the debrief's graph and the match timeline must hold the same table");
#define MATCH_SCORE_GAMES 4
typedef struct MatchScoreRow {
    char name[16];
    int country;                 /* Red Alert 0..7, RA_SK_COUNTRY; Tiberian Dawn the side, 0 GDI 1 Nod */
    int colour;                  /* 0..7, the player colours                                */
    int soviet;                  /* 1 the Soviet side (Red Alert) or Nod (Tiberian Dawn)    */
    int wins;                    /* battles won this session                                */
    int kills[MATCH_SCORE_GAMES];   /* kills in each of the session's last games, oldest first; -1 not played */
    int killed, razed, lost, harvested;   /* this match: units, structures, own losses, credits */
    int defeated;                /* beaten in this match                                    */
    int is_local;                /* the commander at this machine                           */
} MatchScoreRow;
typedef struct MatchScore {
    MatchScoreRow row[8];
    int nrows;
    int games;                   /* how many kills[] columns hold a game, 1..4              */
    int win;                     /* the commander at this machine won                       */
    int decided;                 /* somebody was beaten (or this machine won); 0 when it was left */
    int seconds;                 /* the match's length, game time                           */
    int net;                     /* a network match                                         */
    char scen[24];               /* SCM10EA, or the label the match was started under       */
    char mapname[48];            /* First Come First Serve (4)                              */
    char ended[96];              /* why it ended, when it broke rather than finished        */
    const char* background;      /* "MLTIPLYR.WSA", in CONQUER.MIX                          */
} MatchScore;

/* THE SESSION, as the score keeps it: a commander is known by name and by what they played
   (the computers are all called COMPUTER), and every match moves the columns along. */
/* Set for a scripted run, which has no hand to press Continue: the screen is drawn once. */
int g_debriefNoWait = 0;
/* The menu, for the Enhanced debrief screen, which draws in its kit on its window. */
DMS* g_debriefMenu = NULL;
static MatchScoreRow g_matchSession[16];
static int g_matchSessionN = 0;
static int g_matchSessionGames = 0;

/* The debrief's log lines are tagged by game, so a gate reading one game's run cannot be
   satisfied by the other's. */
static const char* debrief_tag(void) { return g_ra3dPreview ? "radebrief" : "debrief"; }
/* Whether the debrief is drawn in the Enhanced kit, which every player sees (the old
   menus are only for gates that drive them). */
int debrief_enhanced(void) { return g_debriefMenu && dms_enhanced_menu(g_debriefMenu); }

static int match_score_build(MatchScore* out, const MatchStats* ms)
{
    memset(out, 0, sizeof *out);
    if (!ms || !ms->valid || ms->nrows <= 0) return 0;
    const int col = g_matchSessionGames < MATCH_SCORE_GAMES ? g_matchSessionGames : MATCH_SCORE_GAMES - 1;
    if (g_matchSessionGames >= MATCH_SCORE_GAMES)
        for (int i = 0; i < g_matchSessionN; i++)
            for (int k = 0; k < MATCH_SCORE_GAMES - 1; k++)
                g_matchSession[i].kills[k] = g_matchSession[i].kills[k + 1];
    for (int i = 0; i < g_matchSessionN; i++) g_matchSession[i].kills[col] = -1;
    /* A BATTLE IS WON BY EVERY HOUSE STILL STANDING when the match was decided, which is
       when somebody was beaten or this machine won; a match left before that wins nobody
       anything. */
    int decided = ms->win;
    for (int r = 0; r < ms->nrows && r < 8; r++) if (ms->row[r].defeated) decided = 1;
    for (int r = 0; r < ms->nrows && r < 8; r++) {
        const MatchStatRow* m = &ms->row[r];
        /* What the seat played: Red Alert's country, or Tiberian Dawn's side. */
        const int played = g_ra3dPreview ? m->country : (m->faction ? 1 : 0);
        int at = -1;
        /* Tiberian Dawn's commanders are told apart by name and colour. 1995 matched
           its MPlayerScore rows by name alone (house.cpp), which held because its rooms
           seated only people; here every computer is called COMPUTER and there are only
           two sides, so name and side made all of one side's computers a single row.
           Red Alert's are told apart by name and country. */
        for (int i = 0; i < g_matchSessionN; i++)
            if (!strcmp(g_matchSession[i].name, m->name) && g_matchSession[i].country == played
                && (g_ra3dPreview || g_matchSession[i].colour == m->colour)) { at = i; break; }
        if (at < 0 && g_matchSessionN < 16) {
            at = g_matchSessionN++;
            memset(&g_matchSession[at], 0, sizeof g_matchSession[at]);
            snprintf(g_matchSession[at].name, sizeof g_matchSession[at].name, "%s", m->name);
            g_matchSession[at].country = played;
            g_matchSession[at].colour = m->colour;
            for (int k = 0; k < MATCH_SCORE_GAMES; k++) g_matchSession[at].kills[k] = -1;
        }
        if (at < 0) continue;
        MatchScoreRow* s = &g_matchSession[at];
        s->colour = m->colour;
        s->soviet = g_ra3dPreview ? ra_sk_country_soviet(m->country) : played;
        s->kills[col] = m->killed + m->razed;
        if (decided && !m->defeated) s->wins++;
        s->killed = m->killed;
        s->razed = m->razed;
        s->lost = m->lost;
        s->harvested = m->harvested;
        s->defeated = m->defeated;
        s->is_local = m->is_local;
        out->row[out->nrows++] = *s;
    }
    g_matchSessionGames++;
    out->games = col + 1;
    out->win = ms->win;
    out->decided = decided;
    out->seconds = ms->seconds;
    out->net = ms->net;
    snprintf(out->scen, sizeof out->scen, "%s", ms->map);
    /* The map's own name, as the lobby listed it. */
    if (g_ra3dPreview) {
        for (size_t i = 0; i < g_raSkMaps.size(); i++)
            if (g_raSkMaps[i].scen == ms->map) snprintf(out->mapname, sizeof out->mapname, "%s", g_raSkMaps[i].name.c_str());
    } else {
        for (size_t i = 0; i < g_skirmish.size(); i++)
            if (!g_skirmish[i].header && g_skirmish[i].scen == ms->map) snprintf(out->mapname, sizeof out->mapname, "%s", g_skirmish[i].name.c_str());
    }
    snprintf(out->ended, sizeof out->ended, "%s", ms->ended);
    out->background = "MLTIPLYR.WSA";
    printf("APP|%s|%s|%s|win=%d|decided=%d|seconds=%d|net=%d|games=%d|rows=%d\n", debrief_tag(),
           out->scen, out->mapname[0] ? out->mapname : "-", out->win, out->decided,
           out->seconds, out->net, out->games, out->nrows);
    for (int r = 0; r < out->nrows; r++) {
        const MatchScoreRow* s = &out->row[r];
        if (g_ra3dPreview)
            printf("APP|radebrief|row=%d|%s|country=%s|colour=%s|wins=%d|kills=%d,%d,%d,%d|"
                   "killed=%d|razed=%d|lost=%d|harvested=%d|defeated=%d|me=%d\n", r, s->name,
                   RA_SK_COUNTRY[s->country & 7], RA_SK_COLOUR[s->colour & 7], s->wins,
                   s->kills[0], s->kills[1], s->kills[2], s->kills[3], s->killed, s->razed,
                   s->lost, s->harvested, s->defeated, s->is_local);
        else
            printf("APP|debrief|row=%d|%s|side=%s|colour=%d|wins=%d|kills=%d,%d,%d,%d|"
                   "killed=%d|razed=%d|lost=%d|harvested=%d|defeated=%d|me=%d\n", r, s->name,
                   s->country ? "Nod" : "GDI", s->colour & 7, s->wins,
                   s->kills[0], s->kills[1], s->kills[2], s->kills[3], s->killed, s->razed,
                   s->lost, s->harvested, s->defeated, s->is_local);
    }
    fflush(stdout);
    return out->nrows;
}

/* THE ROUTE: the table, then the screen. Answers 1 to carry on, 0 when the window closed.
   Automated runs draw the screen once (into the shot folder) and go on. */
int match_debrief(Camp* camp, const MatchStats* ms)
{
    MatchScore sc;
    if (!match_score_build(&sc, ms)) return 1;
    char text[1200];
    int n = snprintf(text, sizeof text, "%s, %d:%02d. ", sc.mapname[0] ? sc.mapname : sc.scen,
                     sc.seconds / 60, sc.seconds % 60);
    if (sc.ended[0]) n += snprintf(text + n, sizeof text - n, "%s. ", sc.ended);
    /* THIS MACHINE'S SCORE AND PLACE, by the match table's own rule (camp_match_standing):
       the commanders still standing first, then by score, where a score is units destroyed
       x2 + structures x5 + the credits harvested / 10. Neither old screen printed a score
       under its TOP SCORES title; this is the figure that title promises. */
    CampMatchRow standing[8];
    int place = 0, me = -1;
    {
        const int nr = ms->nrows < 8 ? ms->nrows : 8;
        memset(standing, 0, sizeof standing);
        for (int r = 0; r < nr; r++) {
            standing[r].score = ms->row[r].score;
            standing[r].defeated = ms->row[r].defeated;
            standing[r].is_local = ms->row[r].is_local;
        }
        me = camp_match_standing(standing, nr, &place);
        if (me >= 0) {
            char ord[8];
            camp_match_ordinal(place, 0, ord, sizeof ord);
            n += snprintf(text + n, sizeof text - n, "Your score %d, %s of %d. ",
                          standing[me].score, ord, nr);
        }
        printf("APP|%s|score=%d|place=%d|of=%d\n", debrief_tag(), me >= 0 ? standing[me].score : 0,
               place, nr);
        fflush(stdout);
    }
    for (int r = 0; r < sc.nrows && n < (int)sizeof text - 80; r++) {
        const MatchScoreRow* s = &sc.row[r];
        n += snprintf(text + n, sizeof text - n, "%s (%s): %d won, %d kills%s. ", s->name,
                      g_ra3dPreview ? RA_SK_COUNTRY[s->country & 7] : (s->country ? "Nod" : "GDI"),
                      s->wins, s->kills[sc.games - 1], s->defeated ? ", beaten" : "");
    }
    char shot[1024];
    const char* shotp = NULL;
    if (shell_automated() || g_debriefNoWait) {
        snprintf(shot, sizeof shot, "%s/%s", g_shotDir ? g_shotDir : ".",
                 g_ra3dPreview ? "ra_debrief.png" : "debrief.png");
        shotp = shot;
    }
    if (ms->net) g_backToBrowser = 1;
    /* UNDER ENHANCED, THE DEBRIEF SCREEN in the game's own kit (em_match_debrief): the
       session's table, the result and this machine's numbers. */
    if (g_debriefMenu && dms_enhanced_menu(g_debriefMenu)) {
        /* Static: with the match's timeline the table is too large for a thread's stack. */
        static EM_Debrief d;
        memset(&d, 0, sizeof d);
        d.nrows = sc.nrows < 8 ? sc.nrows : 8;
        d.games = sc.games;
        d.win = sc.win;
        d.decided = sc.decided;
        d.seconds = sc.seconds;
        d.net = sc.net;
        snprintf(d.mapname, sizeof d.mapname, "%s", sc.mapname[0] ? sc.mapname : sc.scen);
        snprintf(d.ended, sizeof d.ended, "%s", sc.ended);
        if (me >= 0) {
            d.score = standing[me].score;
            d.place = place;
            d.places = ms->nrows < 8 ? ms->nrows : 8;
        }
        for (int r = 0; r < d.nrows; r++) {
            const MatchScoreRow* s = &sc.row[r];
            EM_DebriefRow* o = &d.row[r];
            snprintf(o->name, sizeof o->name, "%s", s->name);
            o->country = s->country & 7;
            o->colour = s->colour & 7;
            o->wins = s->wins;
            for (int k = 0; k < 4; k++) o->kills[k] = s->kills[k];
            o->defeated = s->defeated;
            o->is_local = s->is_local;
            /* THIS MATCH'S FIGURES, from the match row the session row was built from
               (match_score_build keeps their order), for the Score, Units, Structures and
               Economy pages, and the row's line on the graph. */
            {
                const MatchStatRow* m = &ms->row[r];
                o->killed = m->killed; o->razed = m->razed;
                o->units_lost = m->units_lost; o->structures_lost = m->structures_lost;
                o->harvested = m->harvested; o->score = m->score;
                o->units_built = m->units_built; o->structures_built = m->structures_built;
                o->army_peak = m->army_peak; o->army_end = m->army_end;
                o->structures_end = m->structures_end;
                o->credits_start = m->credits_start; o->credits_end = m->credits_end;
                o->spent = m->spent; o->leadership = m->leadership; o->efficiency = m->efficiency;
                memcpy(d.timeline[r], ms->timeline.v[r], sizeof d.timeline[r]);
            }
            if (s->is_local) {
                d.killed = s->killed; d.razed = s->razed; d.lost = s->lost;
                d.harvested = s->harvested;
            }
        }
        d.samples = ms->timeline.count < EM_SAMPLES ? ms->timeline.count : EM_SAMPLES;
        d.sample_ticks = ms->timeline.interval;
        printf("APP|%s|pages=%d|samples=%d|interval=%d\n", debrief_tag(), (int)EM_PAGES,
               d.samples, d.sample_ticks);
        /* THE LINES AS DRAWN, for a log to read: the result line under the table (this
           machine's score and place, why a broken match ended, or the plain title), and
           whether the line saying how the score is added up stands under it, which it does
           exactly when there is a score of this machine's to explain. */
        {
            char line[160];
            em_match_debrief_result(&d, line, (int)sizeof line);
            printf("APP|%s|result=%s|formula=%d\n", debrief_tag(), line,
                   (!d.ended[0] && d.place > 0) ? 1 : 0);
            fflush(stdout);
        }
        /* TIBERIAN DAWN'S SCORE THEME plays under its debrief, as it did under the 1995
           screen (Theme.Queue_Song(THEME_WIN1)) and under the match plate before this one;
           the player's own faction picks it, so Nod gets the track 1995 pressed and never
           played. Red Alert's debrief has always been drawn without a change of music. */
        const int score_theme = !g_ra3dPreview && camp && camp->au;
        if (score_theme) {
            cnc_music_stop(camp->au);
            cnc_music_play_theme(camp->au, ms->side ? "NOD_WIN1" : "WIN1", 1);
        }
        const int r = dms_match_debrief(g_debriefMenu, &d, shotp, shotp != NULL);
        if (score_theme) cnc_music_stop(camp->au);
        return r == DMS_QUIT ? 0 : 1;
    }
    if (!camp || !camp->win) return 1;
    const int r = game_notice_open(camp->win, "ra3d/sidebar-snow.pack",
                                   sc.win ? "Mission accomplished"
                                          : sc.decided ? "Mission failed" : "Match ended",
                                   text, shotp);
    return r == -2 ? 0 : 1;
}

}  // namespace oc3d
